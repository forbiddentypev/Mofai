#include "CharacterController.h"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace Mofai
{
    namespace
    {
        constexpr float Epsilon = 1.0e-5f;
        constexpr int SlideIterations = 4;

        bool Finite(const Math::Vector3& value) noexcept
        {
            return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
        }

        float Length(const Math::Vector3& value) noexcept
        {
            return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
        }

        Math::Vector3 Normalized(const Math::Vector3& value) noexcept
        {
            const float length = Length(value);
            if (!std::isfinite(length) || length <= Epsilon)
                return {};
            return value / length;
        }

        float Dot(const Math::Vector3& left, const Math::Vector3& right) noexcept
        {
            return left.x * right.x + left.y * right.y + left.z * right.z;
        }

        bool AllowedByScene(const Scene& scene, Entity self, Entity other,
            const CharacterControllerComponent& settings) noexcept
        {
            if (!other || other == self)
                return false;
            const auto& registry = scene.GetRegistry();
            std::uint16_t group = 1;
            std::uint16_t mask = 0xffff;
            if (registry.Has<RigidBodyComponent>(other))
            {
                const auto& body = registry.Get<RigidBodyComponent>(other);
                group = body.Group;
                mask = body.Mask;
            }
            else if (registry.Has<CharacterControllerComponent>(other))
            {
                const auto& character = registry.Get<CharacterControllerComponent>(other);
                if (!character.Enabled)
                    return false;
                group = character.Group;
                mask = character.Mask;
            }
            return (mask & settings.Group) != 0 && (settings.Mask & group) != 0;
        }

        struct SweepOutcome
        {
            Math::Vector3 EndPosition{0.0f};
            Math::Vector3 Applied{0.0f};
        };

        std::vector<ShapeCastHit> CastCapsule(
            const PhysicsWorld& physics,
            const Math::Vector3& origin,
            const Math::Quaternion& rotation,
            const Math::Vector3& displacement,
            const CharacterControllerComponent& settings,
            Entity entity,
            const Scene& scene)
        {
            ShapeCastRequest request;
            request.Shape = PhysicsQueryShape::Capsule;
            request.Origin = origin;
            request.Rotation = rotation;
            request.Displacement = displacement;
            request.Radius = settings.Radius;
            request.Height = settings.Height;
            request.Filter.LayerMask = settings.Mask;
            request.Filter.IgnoreEntity = entity;
            std::vector<ShapeCastHit> hits = physics.ShapeCast(request);
            hits.erase(std::remove_if(hits.begin(), hits.end(),
                [&](const ShapeCastHit& hit) {
                    return !AllowedByScene(scene, entity, hit.EntityId, settings);
                }), hits.end());
            return hits;
        }

        bool IsWalkable(const Math::Vector3& normal, float slopeCosine) noexcept
        {
            return normal.y >= slopeCosine;
        }

        SweepOutcome SweepMove(
            const PhysicsWorld& physics,
            Scene& scene,
            Entity entity,
            Math::Vector3 start,
            const Math::Quaternion& rotation,
            const Math::Vector3& desired,
            const CharacterControllerComponent& settings,
            float slopeCosine,
            CharacterMoveResult* result)
        {
            SweepOutcome outcome;
            outcome.EndPosition = start;
            Math::Vector3 remaining = desired;
            Math::Vector3 position = start;

            for (int iteration = 0; iteration < SlideIterations; ++iteration)
            {
                const float distance = Length(remaining);
                if (distance <= Epsilon)
                    break;
                const std::vector<ShapeCastHit> hits = CastCapsule(
                    physics, position, rotation, remaining, settings, entity, scene);
                if (hits.empty())
                {
                    position += remaining;
                    outcome.Applied += remaining;
                    break;
                }
                const ShapeCastHit& hit = hits.front();
                const Math::Vector3 direction = remaining / distance;
                const float travel = std::clamp(hit.Distance - settings.SkinWidth, 0.0f, distance);
                const Math::Vector3 step = direction * travel;
                position += step;
                outcome.Applied += step;
                remaining -= step;

                const Math::Vector3 normal = Normalized(hit.Normal);
                if (normal.x == 0.0f && normal.y == 0.0f && normal.z == 0.0f)
                    break;
                if (result)
                {
                    result->Collided = true;
                    if (std::find(result->Contacts.begin(), result->Contacts.end(), hit.EntityId) ==
                        result->Contacts.end())
                        result->Contacts.push_back(hit.EntityId);
                }
                const float intoSurface = Dot(remaining, normal);
                if (intoSurface >= 0.0f)
                    break;
                if (IsWalkable(normal, slopeCosine))
                {
                    // Walkable slopes redirect the remaining motion along the plane.
                    remaining -= normal * intoSurface;
                }
                else
                {
                    if (result)
                    {
                        if (normal.y < -0.5f)
                            result->HitCeiling = true;
                        else
                            result->HitWall = true;
                    }
                    remaining -= normal * intoSurface;
                    // Stop sliding when only a tiny fraction remains.
                    if (Length(remaining) <= Epsilon * 10.0f)
                        break;
                }
            }
            outcome.EndPosition = position;
            return outcome;
        }

        Math::Vector3 Horizontal(const Math::Vector3& value) noexcept
        {
            return {value.x, 0.0f, value.z};
        }
    }

    CharacterController::CharacterController(PhysicsWorld& physics, Scene& scene)
        : m_Physics(&physics), m_Scene(&scene)
    {
    }

    bool CharacterController::IsValid(const CharacterControllerComponent& component) noexcept
    {
        return std::isfinite(component.Radius) && component.Radius > 0.0f &&
            std::isfinite(component.Height) && component.Height >= 0.0f &&
            std::isfinite(component.StepHeight) && component.StepHeight >= 0.0f &&
            std::isfinite(component.SkinWidth) && component.SkinWidth >= 0.0f &&
            component.SkinWidth < component.Radius &&
            std::isfinite(component.SlopeLimitDegrees) &&
            component.SlopeLimitDegrees > 0.0f && component.SlopeLimitDegrees <= 90.0f;
    }

    bool CharacterController::Move(
        Entity entity,
        Math::Vector3 desiredMovement,
        CharacterMoveResult* result,
        std::string* error)
    {
        if (error)
            error->clear();
        if (result)
            *result = {};
        if (!m_Physics || !m_Scene || !m_Physics->IsInitialized())
        {
            if (error)
                *error = "Character controller requires an initialized physics world and scene.";
            return false;
        }
        if (!Finite(desiredMovement))
        {
            if (error)
                *error = "Character movement must be finite.";
            return false;
        }
        auto& registry = m_Scene->GetRegistry();
        if (!registry.IsAlive(entity) || !registry.Has<Transform>(entity) ||
            !registry.Has<CharacterControllerComponent>(entity))
        {
            if (error)
                *error = "Character controller entity is missing Transform or CharacterController.";
            return false;
        }
        CharacterControllerComponent settings = registry.Get<CharacterControllerComponent>(entity);
        if (!settings.Enabled || !IsValid(settings))
        {
            if (error)
                *error = "Character controller settings are disabled or invalid.";
            return false;
        }

        Math::Vector3 scale;
        Math::Quaternion rotation{1.0f, 0.0f, 0.0f, 0.0f};
        Math::Vector3 worldPosition;
        Math::Vector3 skew;
        Math::Vector4 perspective;
        if (!glm::decompose(m_Scene->GetWorldTransform(entity), scale, rotation,
                worldPosition, skew, perspective) ||
            !Finite(worldPosition) || !Finite(scale) ||
            !(scale.x > 0.0f) || !(scale.y > 0.0f) || !(scale.z > 0.0f))
        {
            if (error)
                *error = "Character controller has an invalid world transform.";
            return false;
        }
        rotation = glm::normalize(rotation);
        const float slopeRadians = glm::radians(settings.SlopeLimitDegrees);
        const float slopeCosine = std::cos(slopeRadians);

        CharacterMoveResult localResult;
        CharacterMoveResult& moveResult = result ? *result : localResult;

        const Math::Vector3 initial = worldPosition;
        SweepOutcome swept = SweepMove(*m_Physics, *m_Scene, entity, initial, rotation,
            desiredMovement, settings, slopeCosine, &moveResult);

        // Small step support: when a horizontal slide stalls against a low obstacle, lift,
        // advance at the raised height, and settle back down if a walkable surface is found.
        const Math::Vector3 horizontal = Horizontal(desiredMovement);
        const float horizontalLength = Length(horizontal);
        if (settings.StepHeight > 0.0f && horizontalLength > Epsilon &&
            moveResult.HitWall && Length(Horizontal(swept.Applied)) < horizontalLength * 0.9f)
        {
            const std::vector<ShapeCastHit> upHits = CastCapsule(*m_Physics,
                initial, rotation, {0.0f, settings.StepHeight, 0.0f}, settings, entity, *m_Scene);
            float upDistance = settings.StepHeight;
            if (!upHits.empty())
                upDistance = std::clamp(upHits.front().Distance - settings.SkinWidth,
                    0.0f, settings.StepHeight);
            if (upDistance > Epsilon)
            {
                const Math::Vector3 raised = initial + Math::Vector3{0.0f, upDistance, 0.0f};
                const std::vector<ShapeCastHit> acrossHits = CastCapsule(*m_Physics,
                    raised, rotation, horizontal, settings, entity, *m_Scene);
                if (acrossHits.empty())
                {
                    const Math::Vector3 advanced = raised + horizontal;
                    const float downProbe = upDistance + settings.StepHeight + settings.SkinWidth;
                    const std::vector<ShapeCastHit> downHits = CastCapsule(*m_Physics,
                        advanced, rotation, {0.0f, -downProbe, 0.0f}, settings, entity, *m_Scene);
                    if (!downHits.empty() && IsWalkable(Normalized(downHits.front().Normal), slopeCosine))
                    {
                        const float downTravel = std::clamp(
                            downHits.front().Distance - settings.SkinWidth, 0.0f, downProbe);
                        const Math::Vector3 landed = advanced + Math::Vector3{0.0f, -downTravel, 0.0f};
                        if (Length(Horizontal(landed - initial)) >
                            Length(Horizontal(swept.EndPosition - initial)))
                        {
                            moveResult.HitWall = false;
                            swept.EndPosition = landed;
                            swept.Applied = landed - initial;
                            if (std::find(moveResult.Contacts.begin(), moveResult.Contacts.end(),
                                    downHits.front().EntityId) == moveResult.Contacts.end())
                                moveResult.Contacts.push_back(downHits.front().EntityId);
                        }
                    }
                }
            }
        }

        // Write the world position back into the entity's local Transform, preserving any
        // parent hierarchy offset. Rotation and scale are owned by the Transform/scene.
        const Entity parent = m_Scene->GetParent(entity);
        Math::Matrix4 parentInverse{1.0f};
        if (parent)
            parentInverse = glm::inverse(m_Scene->GetWorldTransform(parent));
        const Math::Matrix4 localMatrix = parentInverse *
            glm::translate(Math::Matrix4{1.0f}, swept.EndPosition);
        Math::Vector3 localScale, localPosition;
        Math::Quaternion localRotation;
        if (!glm::decompose(localMatrix, localScale, localRotation, localPosition, skew, perspective) ||
            !Finite(localPosition))
        {
            if (error)
                *error = "Character controller could not update its scene transform.";
            return false;
        }
        registry.Get<Transform>(entity).Position = localPosition;

        moveResult.AppliedMovement = swept.Applied;
        moveResult.Grounded = IsGrounded(entity, std::max(settings.SkinWidth, 0.02f) + 0.03f);
        if (error)
            error->clear();
        return true;
    }

    bool CharacterController::IsGrounded(Entity entity, float probeDistance) const
    {
        if (!m_Physics || !m_Scene || !m_Physics->IsInitialized() ||
            !std::isfinite(probeDistance) || probeDistance <= 0.0f)
            return false;
        auto& registry = m_Scene->GetRegistry();
        if (!registry.IsAlive(entity) || !registry.Has<Transform>(entity) ||
            !registry.Has<CharacterControllerComponent>(entity))
            return false;
        const auto& settings = registry.Get<CharacterControllerComponent>(entity);
        if (!settings.Enabled || !IsValid(settings))
            return false;
        Math::Vector3 scale, position;
        Math::Quaternion rotation;
        Math::Vector3 skew;
        Math::Vector4 perspective;
        if (!glm::decompose(m_Scene->GetWorldTransform(entity), scale, rotation,
                position, skew, perspective) ||
            !Finite(position) || !Finite(scale) ||
            !(scale.x > 0.0f) || !(scale.y > 0.0f) || !(scale.z > 0.0f))
            return false;
        rotation = glm::normalize(rotation);
        const std::vector<ShapeCastHit> hits = CastCapsule(*m_Physics, position, rotation,
            {0.0f, -probeDistance, 0.0f}, settings, entity, *m_Scene);
        const float slopeCosine = std::cos(glm::radians(settings.SlopeLimitDegrees));
        for (const ShapeCastHit& hit : hits)
        {
            if (IsWalkable(Normalized(hit.Normal), slopeCosine))
                return true;
        }
        return false;
    }
}
