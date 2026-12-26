#include "PhysicsWorld.h"
#include "PhysicsBackend.h"
#include "CharacterController.h"

#include <Scene/ComponentRegistry.h>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <set>
#include <utility>

namespace Mofai
{
    namespace
    {
        std::uint64_t Key(Entity e) { return (std::uint64_t(e.GetGeneration()) << 32) | e.GetIndex(); }
        bool Finite(Math::Vector3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
        bool Finite(Math::Quaternion q)
        {
            return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && std::isfinite(q.w);
        }
        Math::Vector3 Normalized(Math::Vector3 value)
        {
            const float length = std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
            if (!std::isfinite(length) || length <= 1.0e-6f)
                return {};
            return value / length;
        }
        bool ValidFactor(Math::Vector3 factor)
        {
            return Finite(factor) && factor.x >= 0.0f && factor.y >= 0.0f && factor.z >= 0.0f;
        }
        bool Decompose(const Math::Matrix4& matrix, Math::Vector3& scale, Math::Quaternion& rotation, Math::Vector3& position)
        {
            Math::Vector3 skew;
            Math::Vector4 perspective;
            return glm::decompose(matrix, scale, rotation, position, skew, perspective) &&
                Finite(scale) && Finite(position) && glm::dot(rotation, rotation) > 0.0f;
        }

        bool Valid(const RigidBodyComponent& body)
        {
            if (!Finite(body.HalfExtents) || !(body.HalfExtents.x > 0.0f) ||
                !(body.HalfExtents.y > 0.0f) || !(body.HalfExtents.z > 0.0f) ||
                !std::isfinite(body.Radius) || !(body.Radius > 0.0f) ||
                !std::isfinite(body.Height) || !(body.Height > 0.0f) ||
                !std::isfinite(body.Mass) || !(body.Mass >= 0.0f) ||
                !std::isfinite(body.Friction) || !(body.Friction >= 0.0f) ||
                !std::isfinite(body.Restitution) || !(body.Restitution >= 0.0f) ||
                !(body.Restitution <= 1.0f) ||
                !std::isfinite(body.LinearDamping) || !(body.LinearDamping >= 0.0f) ||
                !std::isfinite(body.AngularDamping) || !(body.AngularDamping >= 0.0f) ||
                !ValidFactor(body.LinearFactor) || !ValidFactor(body.AngularFactor))
                return false;
            if (body.Shape == ColliderShape::Plane)
                return body.Mass == 0.0f || body.Kinematic;
            if (body.Shape == ColliderShape::Mesh)
                return body.MeshAsset.IsValid() && body.MeshIndex >= 0 &&
                    (body.Mass == 0.0f || body.Kinematic);
            return true;
        }

        bool ValidOverlapQuery(const ShapeQuery& query)
        {
            return Finite(query.Position) && Finite(query.Rotation) &&
                std::isfinite(query.Radius) && std::isfinite(query.Height) &&
                Finite(query.HalfExtents);
        }

        bool ValidCastQuery(const ShapeCastRequest& request)
        {
            return Finite(request.Origin) && Finite(request.Displacement) &&
                Finite(request.Rotation) && std::isfinite(request.Radius) &&
                std::isfinite(request.Height) && Finite(request.HalfExtents);
        }
    }

    struct PhysicsWorld::Impl
    {
        struct Body
        {
            Entity EntityId;
            bool IsCharacter = false;
            RigidBodyComponent Settings;
            CharacterControllerComponent CharacterSettings;
            Math::Vector3 Scale{1.0f};
        };
        struct ContactInfo
        {
            Math::Vector3 Point{0.0f};
            Math::Vector3 Normal{0.0f};
        };
        std::unique_ptr<PhysicsBackend> Backend;
        MeshColliderProvider MeshProvider;
        std::map<std::uint64_t, Body> Bodies;
        std::map<std::pair<std::uint64_t, std::uint64_t>, ContactInfo> Contacts;
        std::vector<CollisionEvent> Events;
    };

    PhysicsWorld::PhysicsWorld() = default;
    PhysicsWorld::~PhysicsWorld() { Shutdown(); }

    bool PhysicsWorld::Initialize(Math::Vector3 gravity, std::string* error)
    {
        if (error) error->clear();
        if (m_Impl || !Finite(gravity))
        {
            if (error) *error = "Physics is already initialized or gravity is invalid.";
            return false;
        }
        auto impl = std::make_unique<Impl>();
        impl->Backend = CreateBulletPhysicsBackend();
        if (!impl->Backend || !impl->Backend->Initialize(gravity, error))
            return false;
        m_Impl = std::move(impl);
        RegisterSerializers();
        return true;
    }

    void PhysicsWorld::Shutdown() noexcept
    {
        if (!m_Impl) return;
        if (m_Impl->Backend)
            m_Impl->Backend->Shutdown();
        m_Impl.reset();
    }

    bool PhysicsWorld::IsInitialized() const noexcept
    {
        return m_Impl && m_Impl->Backend && m_Impl->Backend->IsInitialized();
    }

    void PhysicsWorld::SetGravity(Math::Vector3 gravity)
    {
        if (m_Impl && Finite(gravity)) m_Impl->Backend->SetGravity(gravity);
    }

    Math::Vector3 PhysicsWorld::GetGravity() const noexcept
    {
        return m_Impl ? m_Impl->Backend->GetGravity() : Math::Vector3{0.0f};
    }

    void PhysicsWorld::SetMeshProvider(MeshColliderProvider provider)
    {
        if (m_Impl)
            m_Impl->MeshProvider = std::move(provider);
    }

    bool PhysicsWorld::SetLinearVelocity(Entity entity, Math::Vector3 velocity) noexcept
    {
        if (!m_Impl || !Finite(velocity)) return false;
        const auto found = m_Impl->Bodies.find(Key(entity));
        if (found == m_Impl->Bodies.end() || found->second.IsCharacter ||
            found->second.Settings.Mass <= 0.0f || found->second.Settings.Kinematic)
            return false;
        // Bullet's linear factor scales forces but not directly assigned velocities,
        // so mask locked axes here to honour the constraint immediately.
        velocity = velocity * found->second.Settings.LinearFactor;
        return m_Impl->Backend->SetLinearVelocity(Key(entity), velocity);
    }

    bool PhysicsWorld::GetLinearVelocity(Entity entity, Math::Vector3& velocity) const noexcept
    {
        if (!m_Impl) return false;
        const auto found = m_Impl->Bodies.find(Key(entity));
        if (found == m_Impl->Bodies.end()) return false;
        return m_Impl->Backend->GetLinearVelocity(Key(entity), velocity);
    }

    bool PhysicsWorld::SetAngularVelocity(Entity entity, Math::Vector3 velocity) noexcept
    {
        if (!m_Impl || !Finite(velocity)) return false;
        const auto found = m_Impl->Bodies.find(Key(entity));
        if (found == m_Impl->Bodies.end() || found->second.IsCharacter ||
            found->second.Settings.Mass <= 0.0f || found->second.Settings.Kinematic)
            return false;
        velocity = velocity * found->second.Settings.AngularFactor;
        return m_Impl->Backend->SetAngularVelocity(Key(entity), velocity);
    }

    bool PhysicsWorld::GetAngularVelocity(Entity entity, Math::Vector3& velocity) const noexcept
    {
        if (!m_Impl) return false;
        const auto found = m_Impl->Bodies.find(Key(entity));
        if (found == m_Impl->Bodies.end()) return false;
        return m_Impl->Backend->GetAngularVelocity(Key(entity), velocity);
    }

    std::size_t PhysicsWorld::GetBodyCount() const noexcept
    {
        return m_Impl ? m_Impl->Bodies.size() : 0;
    }

    const std::vector<CollisionEvent>& PhysicsWorld::GetCollisionEvents() const noexcept
    {
        static const std::vector<CollisionEvent> empty;
        return m_Impl ? m_Impl->Events : empty;
    }

    bool PhysicsWorld::IsValidRigidBody(const RigidBodyComponent& body) noexcept
    {
        return Valid(body);
    }

    bool PhysicsWorld::Sync(Scene& scene, std::string* error)
    {
        if (error) error->clear();
        if (!m_Impl || !m_Impl->Backend)
        {
            if (error) *error = "Physics sync requires an initialized world.";
            return false;
        }
        auto& state = *m_Impl;
        auto& registry = scene.GetRegistry();
        auto& backend = *state.Backend;

        for (auto it = state.Bodies.begin(); it != state.Bodies.end();)
        {
            const bool alive = registry.IsAlive(it->second.EntityId);
            const bool missing = it->second.IsCharacter
                ? (!alive || !registry.Has<CharacterControllerComponent>(it->second.EntityId) ||
                    !registry.Get<CharacterControllerComponent>(it->second.EntityId).Enabled)
                : (!alive || !registry.Has<RigidBodyComponent>(it->second.EntityId));
            if (missing)
            {
                backend.RemoveBody(it->first);
                it = state.Bodies.erase(it);
            }
            else
            {
                ++it;
            }
        }

        bool valid = true;
        std::string failure;
        registry.Each<Transform, RigidBodyComponent>(
            [&](Entity entity, const Transform&, const RigidBodyComponent& settings) {
                if (!valid)
                    return;
                Math::Vector3 scale, position;
                Math::Quaternion rotation;
                if (registry.Has<CharacterControllerComponent>(entity))
                {
                    valid = false;
                    failure = "An entity cannot have both RigidBody and CharacterController components.";
                    return;
                }
                if (!Valid(settings) ||
                    !Decompose(scene.GetWorldTransform(entity), scale, rotation, position) ||
                    !(scale.x > 0.0f) || !(scale.y > 0.0f) || !(scale.z > 0.0f))
                {
                    valid = false;
                    failure = "Invalid rigid body settings or world transform.";
                    return;
                }
                const auto key = Key(entity);
                auto it = state.Bodies.find(key);
                if (it != state.Bodies.end() &&
                    (it->second.IsCharacter || it->second.Settings != settings ||
                        glm::length(it->second.Scale - scale) > 0.0001f))
                {
                    backend.RemoveBody(key);
                    it = state.Bodies.erase(it);
                }
                if (it == state.Bodies.end())
                {
                    Impl::Body body;
                    body.EntityId = entity;
                    body.IsCharacter = false;
                    body.Settings = settings;
                    body.Scale = scale;
                    PhysicsBodyDescriptor description;
                    description.Shape = settings.Shape;
                    description.HalfExtents = settings.HalfExtents;
                    description.Radius = settings.Radius;
                    description.Height = settings.Height;
                    description.Scale = scale;
                    description.Position = position;
                    description.Rotation = glm::normalize(rotation);
                    description.Mass = settings.Mass;
                    description.Friction = settings.Friction;
                    description.Restitution = settings.Restitution;
                    description.LinearDamping = settings.LinearDamping;
                    description.AngularDamping = settings.AngularDamping;
                    description.Group = settings.Group;
                    description.Mask = settings.Mask;
                    description.Kinematic = settings.Kinematic;
                    description.LinearFactor = settings.LinearFactor;
                    description.AngularFactor = settings.AngularFactor;
                    if (settings.Shape == ColliderShape::Mesh)
                    {
                        if (!state.MeshProvider)
                        {
                            valid = false;
                            failure = "Mesh collider '" + std::string{scene.GetName(entity)} +
                                "' requires a mesh collider provider.";
                            return;
                        }
                        MeshColliderData mesh;
                        std::string meshError;
                        if (!state.MeshProvider(settings.MeshAsset, settings.MeshIndex, mesh, &meshError))
                        {
                            valid = false;
                            failure = meshError.empty()
                                ? "Could not resolve mesh collider geometry."
                                : meshError;
                            return;
                        }
                        description.MeshVertices = std::move(mesh.Vertices);
                        description.MeshIndices = std::move(mesh.Indices);
                    }
                    std::string addError;
                    if (!backend.AddBody(key, entity, description, &addError))
                    {
                        valid = false;
                        failure = addError.empty() ? "Could not create physics body." : addError;
                        return;
                    }
                    it = state.Bodies.emplace(key, std::move(body)).first;
                }
                if (settings.Mass == 0.0f || settings.Kinematic)
                    backend.SetBodyTransform(key, position, glm::normalize(rotation));
            });
        if (!valid)
        {
            if (error) *error = failure.empty()
                ? "Invalid rigid body settings or world transform." : failure;
            return false;
        }

        registry.Each<Transform, CharacterControllerComponent>(
            [&](Entity entity, const Transform&, const CharacterControllerComponent& settings) {
                if (!valid || !settings.Enabled)
                    return;
                Math::Vector3 scale, position;
                Math::Quaternion rotation;
                if (!CharacterController::IsValid(settings) ||
                    !Decompose(scene.GetWorldTransform(entity), scale, rotation, position) ||
                    !(scale.x > 0.0f) || !(scale.y > 0.0f) || !(scale.z > 0.0f))
                {
                    valid = false;
                    failure = "Invalid character controller settings or world transform.";
                    return;
                }
                const auto key = Key(entity);
                auto it = state.Bodies.find(key);
                if (it != state.Bodies.end() &&
                    (!it->second.IsCharacter || it->second.CharacterSettings != settings ||
                        glm::length(it->second.Scale - scale) > 0.0001f))
                {
                    backend.RemoveBody(key);
                    it = state.Bodies.erase(it);
                }
                if (it == state.Bodies.end())
                {
                    Impl::Body body;
                    body.EntityId = entity;
                    body.IsCharacter = true;
                    body.CharacterSettings = settings;
                    body.Scale = scale;
                    PhysicsBodyDescriptor description;
                    description.Shape = ColliderShape::Capsule;
                    description.Radius = settings.Radius;
                    description.Height = settings.Height;
                    description.Scale = scale;
                    description.Position = position;
                    description.Rotation = glm::normalize(rotation);
                    description.Mass = 0.0f;
                    description.Friction = 0.0f;
                    description.Restitution = 0.0f;
                    description.Group = settings.Group;
                    description.Mask = settings.Mask;
                    description.Kinematic = true;
                    std::string addError;
                    if (!backend.AddBody(key, entity, description, &addError))
                    {
                        valid = false;
                        failure = addError.empty() ? "Could not create character physics body." : addError;
                        return;
                    }
                    it = state.Bodies.emplace(key, std::move(body)).first;
                }
                backend.SetBodyTransform(key, position, glm::normalize(rotation));
            });
        if (!valid)
        {
            if (error) *error = failure.empty()
                ? "Invalid character controller settings or world transform." : failure;
            return false;
        }

        return true;
    }

    bool PhysicsWorld::Step(Scene& scene, float seconds, std::string* error)
    {
        if (error) error->clear();
        if (!m_Impl || !m_Impl->Backend || !std::isfinite(seconds) || seconds <= 0)
        {
            if (error) *error = "Physics step requires an initialized world and positive timestep.";
            return false;
        }
        if (!Sync(scene, error))
            return false;
        auto& state = *m_Impl;
        auto& registry = scene.GetRegistry();
        auto& backend = *state.Backend;

        backend.Step(seconds);
        for (auto& [key, body] : state.Bodies)
        {
            if (body.IsCharacter || body.Settings.Mass == 0.0f || body.Settings.Kinematic)
                continue;
            Math::Vector3 position;
            Math::Quaternion rotation;
            if (!backend.GetBodyTransform(key, position, rotation))
                continue;
            auto& local = registry.Get<Transform>(body.EntityId);
            Math::Vector3 scale;
            Math::Matrix4 matrix = glm::translate(Math::Matrix4{1.0f}, position);
            matrix *= glm::mat4_cast(glm::normalize(rotation));
            const Entity parent = scene.GetParent(body.EntityId);
            if (parent) matrix = glm::inverse(scene.GetWorldTransform(parent)) * matrix;
            if (Decompose(matrix, scale, rotation, position))
            {
                local.Position = position;
                local.Rotation = glm::normalize(rotation);
            }
        }

        std::vector<PhysicsBackendContact> rawContacts;
        backend.CollectContacts(rawContacts);
        std::map<std::pair<std::uint64_t, std::uint64_t>, Impl::ContactInfo> contacts;
        for (const PhysicsBackendContact& contact : rawContacts)
        {
            if (contact.BodyA == contact.BodyB)
                continue;
            const auto pair = std::minmax(contact.BodyA, contact.BodyB);
            Impl::ContactInfo info;
            info.Point = contact.Point;
            info.Normal = contact.BodyA == pair.first
                ? contact.NormalFromAToB : -contact.NormalFromAToB;
            contacts[pair] = info;
        }

        state.Events.clear();
        auto emit = [&](std::uint64_t firstKey, std::uint64_t secondKey,
            bool began, const Impl::ContactInfo& contact, CollisionPhase phase) {
            const auto a = state.Bodies.find(firstKey);
            const auto b = state.Bodies.find(secondKey);
            if (a != state.Bodies.end() && b != state.Bodies.end())
                state.Events.push_back({a->second.EntityId, b->second.EntityId, began,
                    contact.Point, contact.Normal, phase});
        };
        for (const auto& [pair, contact] : contacts)
        {
            if (!state.Contacts.contains(pair))
                emit(pair.first, pair.second, true, contact, CollisionPhase::Started);
            else
                emit(pair.first, pair.second, false, contact, CollisionPhase::Persisted);
        }
        for (const auto& [pair, contact] : state.Contacts)
        {
            if (!contacts.contains(pair))
                emit(pair.first, pair.second, false, contact, CollisionPhase::Ended);
        }
        state.Contacts = std::move(contacts);
        return true;
    }

    bool PhysicsWorld::Raycast(const RaycastRequest& request, RaycastHit& out) const
    {
        if (!m_Impl || !Finite(request.Origin) || !Finite(request.Direction) ||
            !std::isfinite(request.MaxDistance) || request.MaxDistance <= 0.0f)
            return false;
        const auto hits = m_Impl->Backend->RaycastAll(request);
        if (hits.empty())
            return false;
        out = hits.front();
        return true;
    }

    std::vector<RaycastHit> PhysicsWorld::RaycastAll(const RaycastRequest& request) const
    {
        if (!m_Impl || !Finite(request.Origin) || !Finite(request.Direction) ||
            !std::isfinite(request.MaxDistance) || request.MaxDistance <= 0.0f)
            return {};
        return m_Impl->Backend->RaycastAll(request);
    }

    std::vector<Entity> PhysicsWorld::Overlap(const ShapeQuery& query) const
    {
        if (!m_Impl || !ValidOverlapQuery(query))
            return {};
        return m_Impl->Backend->Overlap(query);
    }

    std::vector<ShapeCastHit> PhysicsWorld::ShapeCast(const ShapeCastRequest& request) const
    {
        if (!m_Impl || !ValidCastQuery(request))
            return {};
        return m_Impl->Backend->ShapeCast(request);
    }

    void PhysicsWorld::RegisterSerializers()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            RegisterComponentSerializer(MakeComponentSerializer<RigidBodyComponent>("RigidBody", 1,
                [](const auto& b, ComponentWriter& w, std::string&) {
                    w.Int("shape", static_cast<int>(b.Shape)); w.Vector3("extents", b.HalfExtents);
                    w.Float("radius", b.Radius); w.Float("height", b.Height); w.Float("mass", b.Mass);
                    w.Float("friction", b.Friction); w.Int("group", b.Group); w.Int("mask", b.Mask);
                    w.Bool("kinematic", b.Kinematic);
                    w.Float("restitution", b.Restitution);
                    w.Float("linearDamping", b.LinearDamping);
                    w.Float("angularDamping", b.AngularDamping);
                    w.Vector3("linearFactor", b.LinearFactor);
                    w.Vector3("angularFactor", b.AngularFactor);
                    w.AssetId("mesh", b.MeshAsset);
                    w.Int("meshIndex", b.MeshIndex);
                    return true;
                },
                [](auto& b, const ComponentReader& r, std::string& error) {
                    int shape;
                    if (!r.Int("shape", shape) || shape < 0 || shape > 4 || !r.Vector3("extents", b.HalfExtents) ||
                        !r.Float("radius", b.Radius) || !r.Float("height", b.Height) || !r.Float("mass", b.Mass) ||
                        !r.Float("friction", b.Friction) || !r.Int("group", b.Group) || !r.Int("mask", b.Mask) ||
                        !r.Bool("kinematic", b.Kinematic))
                        return false;
                    // Fields appended after the original rigid body format are optional so
                    // scenes authored before they existed still load with sensible defaults.
                    if (r.Has("restitution") && !r.Float("restitution", b.Restitution)) return false;
                    if (r.Has("linearDamping") && !r.Float("linearDamping", b.LinearDamping)) return false;
                    if (r.Has("angularDamping") && !r.Float("angularDamping", b.AngularDamping)) return false;
                    if (r.Has("linearFactor") && !r.Vector3("linearFactor", b.LinearFactor)) return false;
                    if (r.Has("angularFactor") && !r.Vector3("angularFactor", b.AngularFactor)) return false;
                    if (r.Has("mesh") && !r.AssetId("mesh", b.MeshAsset)) return false;
                    if (r.Has("meshIndex") && !r.Int("meshIndex", b.MeshIndex)) return false;
                    if (!r.Finish(error)) return false;
                    b.Shape = static_cast<ColliderShape>(shape);
                    if (!Valid(b)) { error = "Invalid rigid body parameters."; return false; }
                    return true;
                }));
            RegisterComponentSerializer(MakeComponentSerializer<CharacterControllerComponent>(
                "CharacterController", 1,
                [](const auto& c, ComponentWriter& w, std::string&) {
                    w.Float("radius", c.Radius);
                    w.Float("height", c.Height);
                    w.Float("stepHeight", c.StepHeight);
                    w.Float("skinWidth", c.SkinWidth);
                    w.Float("slopeLimit", c.SlopeLimitDegrees);
                    w.Int("group", c.Group);
                    w.Int("mask", c.Mask);
                    w.Bool("enabled", c.Enabled);
                    return true;
                },
                [](auto& c, const ComponentReader& r, std::string& error) {
                    if (!r.Float("radius", c.Radius) || !r.Float("height", c.Height) ||
                        !r.Float("stepHeight", c.StepHeight) || !r.Float("skinWidth", c.SkinWidth) ||
                        !r.Float("slopeLimit", c.SlopeLimitDegrees) || !r.Int("group", c.Group) ||
                        !r.Int("mask", c.Mask))
                        return false;
                    if (r.Has("enabled") && !r.Bool("enabled", c.Enabled))
                        return false;
                    if (!r.Finish(error))
                        return false;
                    if (!CharacterController::IsValid(c))
                    {
                        error = "Invalid character controller parameters.";
                        return false;
                    }
                    return true;
                }));

            const auto canAddPhysicsBody = [](const Registry& registry, Entity entity) {
                return registry.IsAlive(entity) &&
                    !registry.Has<RigidBodyComponent>(entity) &&
                    !registry.Has<CharacterControllerComponent>(entity);
            };
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Rigid Body",
                .Category = "Physics",
                .Order = 10,
                .CanAdd = canAddPhysicsBody,
                .Add = [](Registry& registry, Entity entity) {
                    registry.Emplace<RigidBodyComponent>(entity);
                },
            });
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Box Collider",
                .Category = "Physics",
                .Order = 20,
                .CanAdd = canAddPhysicsBody,
                .Add = [](Registry& registry, Entity entity) {
                    RigidBodyComponent body;
                    body.Shape = ColliderShape::Box;
                    body.Mass = 0.0f;
                    registry.Emplace<RigidBodyComponent>(entity, body);
                },
            });
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Sphere Collider",
                .Category = "Physics",
                .Order = 30,
                .CanAdd = canAddPhysicsBody,
                .Add = [](Registry& registry, Entity entity) {
                    RigidBodyComponent body;
                    body.Shape = ColliderShape::Sphere;
                    body.Mass = 0.0f;
                    registry.Emplace<RigidBodyComponent>(entity, body);
                },
            });
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Capsule Collider",
                .Category = "Physics",
                .Order = 40,
                .CanAdd = canAddPhysicsBody,
                .Add = [](Registry& registry, Entity entity) {
                    RigidBodyComponent body;
                    body.Shape = ColliderShape::Capsule;
                    body.Mass = 0.0f;
                    registry.Emplace<RigidBodyComponent>(entity, body);
                },
            });
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Plane Collider",
                .Category = "Physics",
                .Order = 50,
                .CanAdd = canAddPhysicsBody,
                .Add = [](Registry& registry, Entity entity) {
                    RigidBodyComponent body;
                    body.Shape = ColliderShape::Plane;
                    body.Mass = 0.0f;
                    registry.Emplace<RigidBodyComponent>(entity, body);
                },
            });
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Mesh Collider",
                .Category = "Physics",
                .Order = 60,
                .CanAdd = canAddPhysicsBody,
                .Add = [](Registry& registry, Entity entity) {
                    RigidBodyComponent body;
                    body.Shape = ColliderShape::Mesh;
                    body.Mass = 0.0f;
                    registry.Emplace<RigidBodyComponent>(entity, body);
                },
            });
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Character Controller",
                .Category = "Physics",
                .Order = 70,
                .CanAdd = canAddPhysicsBody,
                .Add = [](Registry& registry, Entity entity) {
                    registry.Emplace<CharacterControllerComponent>(entity);
                },
            });
        });
    }
}
