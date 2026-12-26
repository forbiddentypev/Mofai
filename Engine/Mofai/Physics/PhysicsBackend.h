#pragma once

#include "PhysicsWorld.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Mofai
{
    // Internal physics backend boundary. PhysicsWorld and the public Physics API own all
    // gameplay-facing types; this interface is private to the engine implementation and is not
    // a stable third-party plugin API. Additional backends can implement it in-tree and are
    // instantiated by PhysicsWorld.cpp.
    struct PhysicsBodyDescriptor
    {
        ColliderShape Shape = ColliderShape::Box;
        Math::Vector3 HalfExtents{0.5f};
        float Radius = 0.5f;
        float Height = 1.0f;
        Math::Vector3 Scale{1.0f};
        Math::Vector3 Position{0.0f};
        Math::Quaternion Rotation{1.0f, 0.0f, 0.0f, 0.0f};
        float Mass = 1.0f;
        float Friction = 0.5f;
        float Restitution = 0.0f;
        float LinearDamping = 0.0f;
        float AngularDamping = 0.0f;
        std::uint16_t Group = 1;
        std::uint16_t Mask = 0xffff;
        bool Kinematic = false;
        Math::Vector3 LinearFactor{1.0f, 1.0f, 1.0f};
        Math::Vector3 AngularFactor{1.0f, 1.0f, 1.0f};
        std::vector<Math::Vector3> MeshVertices;
        std::vector<std::uint32_t> MeshIndices;
    };

    // Contact reported by a backend with BodyA/BodyB equal to the body ids supplied to AddBody.
    // NormalFromAToB is a world-space unit normal pointing from BodyA toward BodyB.
    struct PhysicsBackendContact
    {
        std::uint64_t BodyA = 0;
        std::uint64_t BodyB = 0;
        Math::Vector3 Point{0.0f};
        Math::Vector3 NormalFromAToB{0.0f};
    };

    class PhysicsBackend
    {
    public:
        virtual ~PhysicsBackend() = default;

        virtual bool Initialize(Math::Vector3 gravity, std::string* error) = 0;
        virtual void Shutdown() noexcept = 0;
        [[nodiscard]] virtual bool IsInitialized() const noexcept = 0;

        virtual void SetGravity(Math::Vector3 gravity) = 0;
        [[nodiscard]] virtual Math::Vector3 GetGravity() const noexcept = 0;

        virtual bool AddBody(
            std::uint64_t id,
            Entity entity,
            const PhysicsBodyDescriptor& description,
            std::string* error) = 0;
        virtual void RemoveBody(std::uint64_t id) noexcept = 0;
        [[nodiscard]] virtual bool HasBody(std::uint64_t id) const noexcept = 0;
        virtual void SetBodyTransform(
            std::uint64_t id, Math::Vector3 position, Math::Quaternion rotation) noexcept = 0;
        [[nodiscard]] virtual bool GetBodyTransform(
            std::uint64_t id, Math::Vector3& position, Math::Quaternion& rotation) const noexcept = 0;

        virtual bool SetLinearVelocity(std::uint64_t id, Math::Vector3 velocity) noexcept = 0;
        [[nodiscard]] virtual bool GetLinearVelocity(
            std::uint64_t id, Math::Vector3& velocity) const noexcept = 0;
        virtual bool SetAngularVelocity(std::uint64_t id, Math::Vector3 velocity) noexcept = 0;
        [[nodiscard]] virtual bool GetAngularVelocity(
            std::uint64_t id, Math::Vector3& velocity) const noexcept = 0;

        virtual void Step(float seconds) = 0;
        virtual void CollectContacts(std::vector<PhysicsBackendContact>& out) const = 0;

        [[nodiscard]] virtual std::vector<RaycastHit> RaycastAll(const RaycastRequest& request) const = 0;
        [[nodiscard]] virtual std::vector<Entity> Overlap(const ShapeQuery& query) const = 0;
        [[nodiscard]] virtual std::vector<ShapeCastHit> ShapeCast(const ShapeCastRequest& request) const = 0;
    };

    // In-tree factory implemented by BulletPhysicsBackend.cpp.
    [[nodiscard]] std::unique_ptr<PhysicsBackend> CreateBulletPhysicsBackend();
}
