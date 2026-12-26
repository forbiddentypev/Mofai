#pragma once

#include <Scene/Scene.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Mofai
{
    enum class ColliderShape { Box, Sphere, Capsule, Plane, Mesh };

    struct RigidBodyComponent
    {
        ColliderShape Shape = ColliderShape::Box;
        Math::Vector3 HalfExtents{0.5f};
        float Radius = 0.5f;
        float Height = 1.0f;
        float Mass = 1.0f;
        float Friction = 0.5f;
        // Bitmask of the collision layer this body belongs to. Bodies collide only when both
        // directions of the Group/Mask test pass.
        std::uint16_t Group = 1;
        std::uint16_t Mask = 0xffff;
        bool Kinematic = false;
        // Colliding bodies use the larger of their two restitution values.
        float Restitution = 0.0f;
        float LinearDamping = 0.0f;
        float AngularDamping = 0.0f;
        // Per-axis factors. Zero locks the axis; one leaves it free.
        Math::Vector3 LinearFactor{1.0f, 1.0f, 1.0f};
        Math::Vector3 AngularFactor{1.0f, 1.0f, 1.0f};
        // Mesh colliders reference a registered model asset and one of its static meshes.
        // Mesh colliders must be static or kinematic.
        AssetId MeshAsset;
        int MeshIndex = 0;
        friend bool operator==(const RigidBodyComponent&, const RigidBodyComponent&) = default;
    };

    enum class CollisionPhase
    {
        Started,
        Persisted,
        Ended
    };

    struct CollisionEvent
    {
        Entity First;
        Entity Second;
        // Legacy flag retained for compatibility: true only for Started contacts.
        bool Began = true;
        // World-space contact position and unit normal pointing from First toward Second.
        Math::Vector3 Point{0.0f};
        Math::Vector3 Normal{0.0f};
        CollisionPhase Phase = CollisionPhase::Started;

        [[nodiscard]] bool IsStarted() const noexcept { return Phase == CollisionPhase::Started; }
        [[nodiscard]] bool IsPersisted() const noexcept { return Phase == CollisionPhase::Persisted; }
        [[nodiscard]] bool IsEnded() const noexcept { return Phase == CollisionPhase::Ended; }
    };

    // Filters shared by physics queries. LayerMask tests against a body's Group mask.
    struct PhysicsQueryFilter
    {
        std::uint16_t LayerMask = 0xffff;
        Entity IgnoreEntity;

        friend bool operator==(const PhysicsQueryFilter&, const PhysicsQueryFilter&) = default;
    };

    struct RaycastRequest
    {
        Math::Vector3 Origin{0.0f};
        Math::Vector3 Direction{0.0f, 0.0f, -1.0f};
        float MaxDistance = 100.0f;
        PhysicsQueryFilter Filter;

        friend bool operator==(const RaycastRequest&, const RaycastRequest&) = default;
    };

    struct RaycastHit
    {
        Entity EntityId;
        Math::Vector3 Point{0.0f};
        // Surface normal facing against the ray direction.
        Math::Vector3 Normal{0.0f};
        float Distance = 0.0f;
    };

    enum class PhysicsQueryShape
    {
        Sphere,
        Box,
        Capsule
    };

    struct ShapeQuery
    {
        PhysicsQueryShape Shape = PhysicsQueryShape::Sphere;
        Math::Vector3 Position{0.0f};
        Math::Quaternion Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        Math::Vector3 HalfExtents{0.5f};
        float Radius = 0.5f;
        // Capsule cylindrical section length between hemisphere centers.
        float Height = 1.0f;
        PhysicsQueryFilter Filter;

        friend bool operator==(const ShapeQuery&, const ShapeQuery&) = default;
    };

    struct ShapeCastRequest
    {
        PhysicsQueryShape Shape = PhysicsQueryShape::Sphere;
        Math::Vector3 Origin{0.0f};
        Math::Quaternion Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        Math::Vector3 Displacement{0.0f};
        Math::Vector3 HalfExtents{0.5f};
        float Radius = 0.5f;
        // Capsule cylindrical section length between hemisphere centers.
        float Height = 1.0f;
        PhysicsQueryFilter Filter;

        friend bool operator==(const ShapeCastRequest&, const ShapeCastRequest&) = default;
    };

    struct ShapeCastHit
    {
        Entity EntityId;
        // Distance along Displacement where the cast touches (0..|Displacement|).
        float Distance = 0.0f;
        Math::Vector3 Point{0.0f};
        Math::Vector3 Normal{0.0f};
    };

    struct MeshColliderData
    {
        std::vector<Math::Vector3> Vertices;
        std::vector<std::uint32_t> Indices;
    };

    // Resolves a mesh collider's asset reference into render-independent collision triangles.
    using MeshColliderProvider = std::function<bool(
        const AssetId& asset, int meshIndex, MeshColliderData& out, std::string* error)>;

    // Owns the physics world. Bullet-specific details live behind an internal backend.
    // Step synchronizes scene transforms and emits Started/Persisted/Ended contact events.
    class PhysicsWorld
    {
    public:
        PhysicsWorld();
        ~PhysicsWorld();
        PhysicsWorld(const PhysicsWorld&) = delete;
        PhysicsWorld& operator=(const PhysicsWorld&) = delete;
        bool Initialize(Math::Vector3 gravity = {0, -9.81f, 0}, std::string* error = nullptr);
        void Shutdown() noexcept;
        [[nodiscard]] bool IsInitialized() const noexcept;
        void SetGravity(Math::Vector3 gravity);
        [[nodiscard]] Math::Vector3 GetGravity() const noexcept;
        // Supplies triangle data for ColliderShape::Mesh bodies. The runtime wires this to
        // ResourceManager; tools and tests can provide their own geometry.
        void SetMeshProvider(MeshColliderProvider provider);
        // Adds, removes and updates physics bodies to match the scene without advancing
        // simulation. Call before queries or character movement if scene topology changed.
        bool Sync(Scene& scene, std::string* error = nullptr);
        bool Step(Scene& scene, float seconds, std::string* error = nullptr);
        bool SetLinearVelocity(Entity entity, Math::Vector3 velocity) noexcept;
        bool GetLinearVelocity(Entity entity, Math::Vector3& velocity) const noexcept;
        bool SetAngularVelocity(Entity entity, Math::Vector3 velocity) noexcept;
        bool GetAngularVelocity(Entity entity, Math::Vector3& velocity) const noexcept;
        [[nodiscard]] std::size_t GetBodyCount() const noexcept;
        [[nodiscard]] const std::vector<CollisionEvent>& GetCollisionEvents() const noexcept;

        // World-space physics queries. Results skip the ignored entity and respect LayerMask.
        [[nodiscard]] bool Raycast(const RaycastRequest& request, RaycastHit& out) const;
        [[nodiscard]] std::vector<RaycastHit> RaycastAll(const RaycastRequest& request) const;
        [[nodiscard]] std::vector<Entity> Overlap(const ShapeQuery& query) const;
        [[nodiscard]] std::vector<ShapeCastHit> ShapeCast(const ShapeCastRequest& request) const;

        [[nodiscard]] static bool IsValidRigidBody(const RigidBodyComponent& body) noexcept;
        static void RegisterSerializers();
    private:
        struct Impl;
        std::unique_ptr<Impl> m_Impl;
    };
}
