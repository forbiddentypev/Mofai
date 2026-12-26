#include "PhysicsBackend.h"

#include <btBulletDynamicsCommon.h>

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
        btVector3 ToBullet(Math::Vector3 v) { return {v.x, v.y, v.z}; }
        Math::Vector3 FromBullet(const btVector3& v) { return {v.x(), v.y(), v.z()}; }

        bool Finite(Math::Vector3 v)
        {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
        }

        Math::Vector3 Normalized(Math::Vector3 value)
        {
            const float length = std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
            if (!std::isfinite(length) || length <= 1.0e-6f)
                return {};
            return value / length;
        }

        btQuaternion ToBullet(Math::Quaternion q)
        {
            const float lengthSquared = q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z;
            if (!std::isfinite(lengthSquared) || lengthSquared <= 1.0e-12f)
                return {0.0f, 0.0f, 0.0f, 1.0f};
            return btQuaternion(q.x, q.y, q.z, q.w).normalized();
        }

        btTransform ToTransform(Math::Vector3 position, Math::Quaternion rotation)
        {
            return btTransform(ToBullet(rotation), ToBullet(position));
        }

        bool ValidConvexShape(PhysicsQueryShape shape, Math::Vector3 halfExtents, float radius, float height) noexcept
        {
            if (!Finite(halfExtents) || !std::isfinite(radius) || !std::isfinite(height))
                return false;
            if (shape == PhysicsQueryShape::Box)
                return halfExtents.x > 0.0f && halfExtents.y > 0.0f && halfExtents.z > 0.0f;
            if (shape == PhysicsQueryShape::Sphere)
                return radius > 0.0f;
            return radius > 0.0f && height >= 0.0f;
        }

        std::unique_ptr<btConvexShape> BuildQueryShape(
            PhysicsQueryShape shape, Math::Vector3 halfExtents, float radius, float height)
        {
            if (!ValidConvexShape(shape, halfExtents, radius, height))
                return nullptr;
            switch (shape)
            {
                case PhysicsQueryShape::Box:
                    return std::make_unique<btBoxShape>(ToBullet(halfExtents));
                case PhysicsQueryShape::Sphere:
                    return std::make_unique<btSphereShape>(radius);
                case PhysicsQueryShape::Capsule:
                    return std::make_unique<btCapsuleShape>(radius, height);
            }
            return nullptr;
        }

        // Bullet multiplies restitution by default, which makes it impossible for a bouncy
        // body to bounce off a non-bouncy floor. Use the most bouncy body instead.
        btScalar CombineRestitution(const btCollisionObject* body0, const btCollisionObject* body1)
        {
            return std::max(body0->getRestitution(), body1->getRestitution());
        }

        std::uint64_t BodyKey(const btCollisionObject* object) noexcept
        {
            return static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(object->getUserPointer()));
        }
    }

    class BulletPhysicsBackend final : public PhysicsBackend
    {
    public:
        bool Initialize(Math::Vector3 gravity, std::string* error) override
        {
            if (error) error->clear();
            if (!Finite(gravity))
            {
                if (error) *error = "Gravity must be finite.";
                return false;
            }
            if (m_World)
            {
                if (error) *error = "Physics backend is already initialized.";
                return false;
            }
            static std::once_flag callbacksOnce;
            std::call_once(callbacksOnce, [] {
                gCalculateCombinedRestitutionCallback = &CombineRestitution;
            });
            m_Config = std::make_unique<btDefaultCollisionConfiguration>();
            m_Dispatcher = std::make_unique<btCollisionDispatcher>(m_Config.get());
            m_Broadphase = std::make_unique<btDbvtBroadphase>();
            m_Solver = std::make_unique<btSequentialImpulseConstraintSolver>();
            m_World = std::make_unique<btDiscreteDynamicsWorld>(
                m_Dispatcher.get(), m_Broadphase.get(), m_Solver.get(), m_Config.get());
            m_World->setGravity(ToBullet(gravity));
            return true;
        }

        void Shutdown() noexcept override
        {
            if (!m_World)
                return;
            for (auto& [id, body] : m_Bodies)
            {
                (void)id;
                if (body.Rigid)
                    m_World->removeRigidBody(body.Rigid.get());
            }
            m_Bodies.clear();
            m_World.reset();
            m_Solver.reset();
            m_Broadphase.reset();
            m_Dispatcher.reset();
            m_Config.reset();
        }

        [[nodiscard]] bool IsInitialized() const noexcept override { return m_World != nullptr; }

        void SetGravity(Math::Vector3 gravity) override
        {
            if (m_World && Finite(gravity))
                m_World->setGravity(ToBullet(gravity));
        }

        [[nodiscard]] Math::Vector3 GetGravity() const noexcept override
        {
            return m_World ? FromBullet(m_World->getGravity()) : Math::Vector3{0.0f};
        }

        bool AddBody(
            std::uint64_t id,
            Entity entity,
            const PhysicsBodyDescriptor& description,
            std::string* error) override
        {
            if (!m_World)
            {
                if (error) *error = "Physics backend is not initialized.";
                return false;
            }
            if (m_Bodies.contains(id))
            {
                if (error) *error = "Physics body already exists.";
                return false;
            }
            Body body;
            body.EntityId = entity;
            switch (description.Shape)
            {
                case ColliderShape::Box:
                    body.Shape = std::make_unique<btBoxShape>(ToBullet(description.HalfExtents));
                    body.Shape->setLocalScaling(ToBullet(description.Scale));
                    break;
                case ColliderShape::Sphere:
                    body.Shape = std::make_unique<btSphereShape>(description.Radius);
                    body.Shape->setLocalScaling(ToBullet(description.Scale));
                    break;
                case ColliderShape::Capsule:
                    body.Shape = std::make_unique<btCapsuleShape>(description.Radius, description.Height);
                    body.Shape->setLocalScaling(ToBullet(description.Scale));
                    break;
                case ColliderShape::Plane:
                    body.Shape = std::make_unique<btStaticPlaneShape>(btVector3(0.0f, 1.0f, 0.0f), 0.0f);
                    break;
                case ColliderShape::Mesh:
                {
                    if (description.MeshVertices.empty() || description.MeshIndices.size() < 3 ||
                        description.MeshIndices.size() % 3 != 0)
                    {
                        if (error) *error = "Mesh collider geometry is empty or malformed.";
                        return false;
                    }
                    const auto invalidIndex = std::find_if(description.MeshIndices.begin(),
                        description.MeshIndices.end(), [&description](std::uint32_t index) {
                            return static_cast<std::size_t>(index) >= description.MeshVertices.size();
                        });
                    if (invalidIndex != description.MeshIndices.end())
                    {
                        if (error) *error = "Mesh collider contains an out-of-range triangle index.";
                        return false;
                    }
                    body.Mesh = std::make_unique<btTriangleMesh>(true, false);
                    body.Mesh->preallocateVertices(static_cast<int>(description.MeshVertices.size()));
                    body.Mesh->preallocateIndices(static_cast<int>(description.MeshIndices.size()));
                    for (std::size_t i = 0; i + 2 < description.MeshIndices.size(); i += 3)
                    {
                        const Math::Vector3& a = description.MeshVertices[description.MeshIndices[i]];
                        const Math::Vector3& b = description.MeshVertices[description.MeshIndices[i + 1]];
                        const Math::Vector3& c = description.MeshVertices[description.MeshIndices[i + 2]];
                        body.Mesh->addTriangle(ToBullet(a), ToBullet(b), ToBullet(c), false);
                    }
                    body.Shape = std::make_unique<btBvhTriangleMeshShape>(body.Mesh.get(), true, true);
                    body.Shape->setLocalScaling(ToBullet(description.Scale));
                    break;
                }
                default:
                    if (error) *error = "Unsupported collider shape.";
                    return false;
            }
            if (!body.Shape)
            {
                if (error) *error = "Could not create collider shape.";
                return false;
            }
            body.Motion = std::make_unique<btDefaultMotionState>(
                ToTransform(description.Position, description.Rotation));
            const float mass = description.Kinematic ? 0.0f : description.Mass;
            btVector3 inertia(0.0f, 0.0f, 0.0f);
            if (mass > 0.0f)
                body.Shape->calculateLocalInertia(mass, inertia);
            btRigidBody::btRigidBodyConstructionInfo info(
                mass, body.Motion.get(), body.Shape.get(), inertia);
            info.m_friction = description.Friction;
            info.m_restitution = description.Restitution;
            body.Rigid = std::make_unique<btRigidBody>(info);
            body.Rigid->setUserPointer(reinterpret_cast<void*>(static_cast<std::uintptr_t>(id)));
            body.Rigid->setRestitution(description.Restitution);
            body.Rigid->setDamping(description.LinearDamping, description.AngularDamping);
            body.Rigid->setLinearFactor(ToBullet(description.LinearFactor));
            body.Rigid->setAngularFactor(ToBullet(description.AngularFactor));
            if (description.Kinematic)
            {
                body.Rigid->setCollisionFlags(
                    body.Rigid->getCollisionFlags() | btCollisionObject::CF_KINEMATIC_OBJECT);
                body.Rigid->setActivationState(DISABLE_DEACTIVATION);
            }
            m_World->addRigidBody(body.Rigid.get(),
                static_cast<int>(description.Group), static_cast<int>(description.Mask));
            m_Bodies.emplace(id, std::move(body));
            return true;
        }

        void RemoveBody(std::uint64_t id) noexcept override
        {
            if (!m_World)
                return;
            const auto iterator = m_Bodies.find(id);
            if (iterator == m_Bodies.end())
                return;
            m_World->removeRigidBody(iterator->second.Rigid.get());
            m_Bodies.erase(iterator);
        }

        [[nodiscard]] bool HasBody(std::uint64_t id) const noexcept override
        {
            return m_Bodies.contains(id);
        }

        void SetBodyTransform(
            std::uint64_t id, Math::Vector3 position, Math::Quaternion rotation) noexcept override
        {
            if (!m_World)
                return;
            const auto iterator = m_Bodies.find(id);
            if (iterator == m_Bodies.end())
                return;
            const btTransform transform = ToTransform(position, rotation);
            iterator->second.Rigid->setWorldTransform(transform);
            iterator->second.Rigid->setInterpolationWorldTransform(transform);
            if (iterator->second.Motion)
                iterator->second.Motion->setWorldTransform(transform);
            m_World->updateSingleAabb(iterator->second.Rigid.get());
        }

        [[nodiscard]] bool GetBodyTransform(
            std::uint64_t id, Math::Vector3& position, Math::Quaternion& rotation) const noexcept override
        {
            const auto iterator = m_Bodies.find(id);
            if (iterator == m_Bodies.end() || !iterator->second.Rigid)
                return false;
            const btTransform transform = iterator->second.Rigid->getWorldTransform();
            position = FromBullet(transform.getOrigin());
            const btQuaternion q = transform.getRotation();
            rotation = Math::Quaternion{q.w(), q.x(), q.y(), q.z()};
            return true;
        }

        bool SetLinearVelocity(std::uint64_t id, Math::Vector3 velocity) noexcept override
        {
            const auto iterator = m_Bodies.find(id);
            if (iterator == m_Bodies.end())
                return false;
            iterator->second.Rigid->setLinearVelocity(ToBullet(velocity));
            iterator->second.Rigid->activate(true);
            return true;
        }

        [[nodiscard]] bool GetLinearVelocity(
            std::uint64_t id, Math::Vector3& velocity) const noexcept override
        {
            const auto iterator = m_Bodies.find(id);
            if (iterator == m_Bodies.end())
                return false;
            velocity = FromBullet(iterator->second.Rigid->getLinearVelocity());
            return true;
        }

        bool SetAngularVelocity(std::uint64_t id, Math::Vector3 velocity) noexcept override
        {
            const auto iterator = m_Bodies.find(id);
            if (iterator == m_Bodies.end())
                return false;
            iterator->second.Rigid->setAngularVelocity(ToBullet(velocity));
            iterator->second.Rigid->activate(true);
            return true;
        }

        [[nodiscard]] bool GetAngularVelocity(
            std::uint64_t id, Math::Vector3& velocity) const noexcept override
        {
            const auto iterator = m_Bodies.find(id);
            if (iterator == m_Bodies.end())
                return false;
            velocity = FromBullet(iterator->second.Rigid->getAngularVelocity());
            return true;
        }

        void Step(float seconds) override
        {
            if (m_World)
                m_World->stepSimulation(seconds, 0);
        }

        void CollectContacts(std::vector<PhysicsBackendContact>& out) const override
        {
            out.clear();
            if (!m_World)
                return;
            btDispatcher* dispatcher = m_World->getDispatcher();
            struct Aggregate
            {
                Math::Vector3 Point{0.0f};
                Math::Vector3 Normal{0.0f};
                int Count = 0;
            };
            std::map<std::pair<std::uint64_t, std::uint64_t>, Aggregate> contacts;
            for (int i = 0; i < dispatcher->getNumManifolds(); ++i)
            {
                const btPersistentManifold* manifold = dispatcher->getManifoldByIndexInternal(i);
                const std::uint64_t keyA = BodyKey(manifold->getBody0());
                const std::uint64_t keyB = BodyKey(manifold->getBody1());
                if (keyA == keyB)
                    continue;
                const auto pair = std::minmax(keyA, keyB);
                Aggregate& aggregate = contacts[pair];
                for (int j = 0; j < manifold->getNumContacts(); ++j)
                {
                    const btManifoldPoint& contact = manifold->getContactPoint(j);
                    if (contact.getDistance() > 0.0f)
                        continue;
                    aggregate.Point += (FromBullet(contact.getPositionWorldOnA()) +
                        FromBullet(contact.getPositionWorldOnB())) * 0.5f;
                    // Bullet stores the normal pointing from body B to body A. Convert it into
                    // canonical low-key -> high-key order where the pair is minmax(keyA, keyB).
                    const Math::Vector3 normalBtoA = FromBullet(contact.m_normalWorldOnB);
                    aggregate.Normal += keyA == pair.first ? -normalBtoA : normalBtoA;
                    ++aggregate.Count;
                }
            }
            out.reserve(contacts.size());
            for (const auto& [pair, aggregate] : contacts)
            {
                if (aggregate.Count == 0)
                    continue;
                PhysicsBackendContact contact;
                contact.BodyA = pair.first;
                contact.BodyB = pair.second;
                contact.Point = aggregate.Point / static_cast<float>(aggregate.Count);
                contact.NormalFromAToB = Normalized(aggregate.Normal);
                out.push_back(contact);
            }
        }

        [[nodiscard]] std::vector<RaycastHit> RaycastAll(const RaycastRequest& request) const override
        {
            std::vector<RaycastHit> hits;
            if (!m_World || !Finite(request.Origin) || !Finite(request.Direction) ||
                !std::isfinite(request.MaxDistance) || request.MaxDistance <= 0.0f)
                return hits;
            const float directionLength = std::sqrt(
                request.Direction.x * request.Direction.x +
                request.Direction.y * request.Direction.y +
                request.Direction.z * request.Direction.z);
            if (!std::isfinite(directionLength) || directionLength <= 1.0e-6f)
                return hits;
            const Math::Vector3 direction = request.Direction / directionLength;
            const Math::Vector3 end = request.Origin + direction * request.MaxDistance;
            struct Callback final : btCollisionWorld::AllHitsRayResultCallback
            {
                Callback(const btVector3& from, const btVector3& to, std::uint16_t layerMask)
                    : AllHitsRayResultCallback(from, to), LayerMask(layerMask) {}
                std::uint16_t LayerMask = 0xffff;
                bool needsCollision(btBroadphaseProxy* proxy0) const override
                {
                    return (proxy0->m_collisionFilterGroup & LayerMask) != 0;
                }
            } callback(ToBullet(request.Origin), ToBullet(end), request.Filter.LayerMask);
            m_World->rayTest(ToBullet(request.Origin), ToBullet(end), callback);
            std::map<std::uint64_t, RaycastHit> nearest;
            for (int i = 0; i < callback.m_collisionObjects.size(); ++i)
            {
                const btCollisionObject* object = callback.m_collisionObjects[i];
                if (!object)
                    continue;
                const std::uint64_t key = BodyKey(object);
                const auto body = m_Bodies.find(key);
                if (body == m_Bodies.end() || body->second.EntityId == request.Filter.IgnoreEntity)
                    continue;
                const float fraction = std::clamp(
                    static_cast<float>(callback.m_hitFractions[i]), 0.0f, 1.0f);
                RaycastHit hit;
                hit.EntityId = body->second.EntityId;
                hit.Point = FromBullet(callback.m_hitPointWorld[i]);
                hit.Normal = Normalized(FromBullet(callback.m_hitNormalWorld[i]));
                hit.Distance = fraction * request.MaxDistance;
                const auto existing = nearest.find(key);
                if (existing == nearest.end() || hit.Distance < existing->second.Distance)
                    nearest[key] = hit;
            }
            hits.reserve(nearest.size());
            for (auto& [key, hit] : nearest)
            {
                (void)key;
                hits.push_back(hit);
            }
            std::sort(hits.begin(), hits.end(), [](const RaycastHit& left, const RaycastHit& right) {
                return left.Distance < right.Distance;
            });
            return hits;
        }

        [[nodiscard]] std::vector<Entity> Overlap(const ShapeQuery& query) const override
        {
            std::vector<Entity> result;
            if (!m_World || !Finite(query.Position))
                return result;
            std::unique_ptr<btConvexShape> shape = BuildQueryShape(
                query.Shape, query.HalfExtents, query.Radius, query.Height);
            if (!shape)
                return result;
            btCollisionObject queryObject;
            queryObject.setCollisionShape(shape.get());
            queryObject.setWorldTransform(ToTransform(query.Position, query.Rotation));
            struct Callback final : btCollisionWorld::ContactResultCallback
            {
                const BulletPhysicsBackend* Backend = nullptr;
                const btCollisionObject* QueryObject = nullptr;
                const ShapeQuery* Query = nullptr;
                std::vector<Entity>* Result = nullptr;
                bool needsCollision(btBroadphaseProxy* proxy0) const override
                {
                    return (proxy0->m_collisionFilterGroup & Query->Filter.LayerMask) != 0;
                }
                btScalar addSingleResult(btManifoldPoint&, const btCollisionObjectWrapper* wrap0,
                    int, int, const btCollisionObjectWrapper* wrap1, int, int) override
                {
                    const btCollisionObject* other =
                        wrap0 && wrap0->getCollisionObject() != QueryObject
                            ? wrap0->getCollisionObject()
                            : wrap1 ? wrap1->getCollisionObject() : nullptr;
                    if (!other || other == QueryObject)
                        return 0.0f;
                    Entity entity;
                    if (!Backend->FindEntity(other, entity) || entity == Query->Filter.IgnoreEntity)
                        return 0.0f;
                    if (std::find(Result->begin(), Result->end(), entity) == Result->end())
                        Result->push_back(entity);
                    return 0.0f;
                }
            } callback;
            callback.Backend = this;
            callback.QueryObject = &queryObject;
            callback.Query = &query;
            callback.Result = &result;
            m_World->contactTest(&queryObject, callback);
            return result;
        }

        [[nodiscard]] std::vector<ShapeCastHit> ShapeCast(const ShapeCastRequest& request) const override
        {
            std::vector<ShapeCastHit> result;
            if (!m_World || !Finite(request.Origin) || !Finite(request.Displacement))
                return result;
            const float distance = std::sqrt(
                request.Displacement.x * request.Displacement.x +
                request.Displacement.y * request.Displacement.y +
                request.Displacement.z * request.Displacement.z);
            if (!std::isfinite(distance) || distance <= 1.0e-6f)
                return result;
            std::unique_ptr<btConvexShape> shape = BuildQueryShape(
                request.Shape, request.HalfExtents, request.Radius, request.Height);
            if (!shape)
                return result;
            const Math::Vector3 end = request.Origin + request.Displacement;
            const btTransform from = ToTransform(request.Origin, request.Rotation);
            const btTransform to = ToTransform(end, request.Rotation);
            struct Callback final : btCollisionWorld::ConvexResultCallback
            {
                const BulletPhysicsBackend* Backend = nullptr;
                const ShapeCastRequest* Request = nullptr;
                float Distance = 1.0f;
                std::map<std::uint64_t, ShapeCastHit> Nearest;
                bool needsCollision(btBroadphaseProxy* proxy0) const override
                {
                    return (proxy0->m_collisionFilterGroup & Request->Filter.LayerMask) != 0;
                }
                btScalar addSingleResult(btCollisionWorld::LocalConvexResult& convexResult,
                    bool normalInWorldSpace) override
                {
                    const btCollisionObject* object = convexResult.m_hitCollisionObject;
                    if (!object)
                        return m_closestHitFraction;
                    Entity entity;
                    if (!Backend->FindEntity(object, entity) ||
                        entity == Request->Filter.IgnoreEntity)
                        return m_closestHitFraction;
                    Math::Vector3 normal = FromBullet(convexResult.m_hitNormalLocal);
                    if (!normalInWorldSpace)
                        normal = FromBullet(
                            object->getWorldTransform().getBasis() * ToBullet(normal));
                    normal = Normalized(normal);
                    ShapeCastHit hit;
                    hit.EntityId = entity;
                    hit.Distance = std::clamp(
                        static_cast<float>(convexResult.m_hitFraction), 0.0f, 1.0f) * Distance;
                    hit.Point = FromBullet(convexResult.m_hitPointLocal);
                    hit.Normal = normal;
                    const std::uint64_t key = BodyKey(object);
                    const auto existing = Nearest.find(key);
                    if (existing == Nearest.end() || hit.Distance < existing->second.Distance)
                        Nearest[key] = hit;
                    // Keep collecting so callers can inspect every collider along the sweep.
                    return m_closestHitFraction;
                }
            } callback;
            callback.Backend = this;
            callback.Request = &request;
            callback.Distance = distance;
            m_World->convexSweepTest(shape.get(), from, to, callback);
            result.reserve(callback.Nearest.size());
            for (const auto& [key, hit] : callback.Nearest)
            {
                (void)key;
                result.push_back(hit);
            }
            std::sort(result.begin(), result.end(), [](const ShapeCastHit& left, const ShapeCastHit& right) {
                return left.Distance < right.Distance;
            });
            return result;
        }

        [[nodiscard]] bool FindEntity(const btCollisionObject* object, Entity& entity) const noexcept
        {
            if (!object)
                return false;
            const auto iterator = m_Bodies.find(BodyKey(object));
            if (iterator == m_Bodies.end())
                return false;
            entity = iterator->second.EntityId;
            return true;
        }

    private:
        struct Body
        {
            Entity EntityId;
            // Declared before Shape so the shape is destroyed before the mesh it references.
            std::unique_ptr<btTriangleMesh> Mesh;
            std::unique_ptr<btCollisionShape> Shape;
            std::unique_ptr<btDefaultMotionState> Motion;
            std::unique_ptr<btRigidBody> Rigid;
        };

        std::unique_ptr<btDefaultCollisionConfiguration> m_Config;
        std::unique_ptr<btCollisionDispatcher> m_Dispatcher;
        std::unique_ptr<btDbvtBroadphase> m_Broadphase;
        std::unique_ptr<btSequentialImpulseConstraintSolver> m_Solver;
        std::unique_ptr<btDiscreteDynamicsWorld> m_World;
        std::map<std::uint64_t, Body> m_Bodies;
    };

    std::unique_ptr<PhysicsBackend> CreateBulletPhysicsBackend()
    {
        return std::make_unique<BulletPhysicsBackend>();
    }
}
