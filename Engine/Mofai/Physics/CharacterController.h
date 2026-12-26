#pragma once

#include <Physics/PhysicsWorld.h>
#include <Scene/Scene.h>

#include <cstdint>
#include <string>
#include <vector>

namespace Mofai
{
    // Serialized configuration for a kinematic capsule character. The controller is distinct
    // from RigidBodyComponent: it resolves movement with shape casts instead of dynamic forces.
    // The entity Transform is the capsule center; capsule total height is Height + 2 * Radius.
    struct CharacterControllerComponent
    {
        float Radius = 0.35f;
        // Cylindrical section length between the hemisphere centers.
        float Height = 1.1f;
        float StepHeight = 0.3f;
        float SkinWidth = 0.02f;
        float SlopeLimitDegrees = 50.0f;
        std::uint16_t Group = 1;
        std::uint16_t Mask = 0xffff;
        bool Enabled = true;

        friend bool operator==(const CharacterControllerComponent&, const CharacterControllerComponent&) = default;
    };

    struct CharacterMoveResult
    {
        Math::Vector3 AppliedMovement{0.0f};
        bool Collided = false;
        bool HitWall = false;
        bool HitCeiling = false;
        bool Grounded = false;
        std::vector<Entity> Contacts;
    };

    // Moves a CharacterControllerComponent entity through the physics world using collide-and-slide
    // sweeps and updates its scene Transform. Create one around a Scene and PhysicsWorld and reuse it.
    class CharacterController
    {
    public:
        CharacterController(PhysicsWorld& physics, Scene& scene);

        bool Move(
            Entity entity,
            Math::Vector3 desiredMovement,
            CharacterMoveResult* result = nullptr,
            std::string* error = nullptr);
        [[nodiscard]] bool IsGrounded(Entity entity, float probeDistance = 0.05f) const;

        [[nodiscard]] static bool IsValid(const CharacterControllerComponent& component) noexcept;

    private:
        PhysicsWorld* m_Physics = nullptr;
        Scene* m_Scene = nullptr;
    };
}
