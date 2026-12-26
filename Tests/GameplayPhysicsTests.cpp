#include <Physics/Physics.h>
#include <Scene/Scene.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace Mofai;

namespace
{
    Entity AddStaticBox(Scene& scene, const char* name, Math::Vector3 position,
        Math::Vector3 halfExtents, std::uint16_t group = 1, std::uint16_t mask = 0xffff)
    {
        const Entity entity = scene.CreateEntity(name);
        auto& registry = scene.GetRegistry();
        registry.Get<Transform>(entity).Position = position;
        auto& body = registry.Emplace<RigidBodyComponent>(entity);
        body.Shape = ColliderShape::Box;
        body.HalfExtents = halfExtents;
        body.Mass = 0.0f;
        body.Group = group;
        body.Mask = mask;
        return entity;
    }

    bool HasEventFor(const std::vector<CollisionEvent>& events, Entity first, Entity second,
        CollisionPhase phase)
    {
        return std::any_of(events.begin(), events.end(), [&](const CollisionEvent& event) {
            const bool samePair = (event.First == first && event.Second == second) ||
                (event.First == second && event.Second == first);
            return samePair && event.Phase == phase;
        });
    }
}

TEST_CASE("Physics queries return ordered, filtered raycasts overlaps and shape casts")
{
    Scene scene;
    const Entity boxA = AddStaticBox(scene, "BoxA", {0, 0, 0}, {0.5f, 0.5f, 0.5f}, 1);
    const Entity boxB = AddStaticBox(scene, "BoxB", {4, 0, 0}, {1.0f, 1.0f, 1.0f}, 2);

    PhysicsWorld physics;
    std::string error;
    REQUIRE(physics.Initialize({0, 0, 0}, &error));
    REQUIRE(physics.Sync(scene, &error));
    REQUIRE(physics.GetBodyCount() == 2);
    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));

    RaycastRequest ray;
    ray.Origin = {-5, 0, 0};
    ray.Direction = {1, 0, 0};
    ray.MaxDistance = 10.0f;
    RaycastHit hit;
    REQUIRE(physics.Raycast(ray, hit));
    REQUIRE(hit.EntityId == boxA);
    REQUIRE(hit.Distance == Catch::Approx(4.5f).margin(0.03f));
    REQUIRE(hit.Point.x == Catch::Approx(-0.5f).margin(0.03f));
    REQUIRE(hit.Point.y == Catch::Approx(0.0f).margin(0.03f));
    REQUIRE(hit.Normal.x == Catch::Approx(-1.0f).margin(0.05f));

    const auto all = physics.RaycastAll(ray);
    REQUIRE(all.size() == 2);
    REQUIRE(all[0].EntityId == boxA);
    REQUIRE(all[1].EntityId == boxB);
    REQUIRE(all[0].Distance < all[1].Distance);
    REQUIRE(all[1].Distance == Catch::Approx(8.0f).margin(0.05f));

    RaycastRequest filtered = ray;
    filtered.Filter.LayerMask = 2;
    REQUIRE(physics.Raycast(filtered, hit));
    REQUIRE(hit.EntityId == boxB);
    REQUIRE(physics.RaycastAll(filtered).size() == 1);

    RaycastRequest ignored = ray;
    ignored.Filter.IgnoreEntity = boxA;
    REQUIRE(physics.Raycast(ignored, hit));
    REQUIRE(hit.EntityId == boxB);

    RaycastRequest shortRay = ray;
    shortRay.MaxDistance = 2.0f;
    REQUIRE_FALSE(physics.Raycast(shortRay, hit));
    RaycastRequest degenerate = ray;
    degenerate.Direction = {0, 0, 0};
    REQUIRE_FALSE(physics.Raycast(degenerate, hit));

    ShapeQuery overlap;
    overlap.Shape = PhysicsQueryShape::Sphere;
    overlap.Position = {0, 0, 0};
    overlap.Radius = 0.6f;
    const auto firstOverlap = physics.Overlap(overlap);
    REQUIRE(firstOverlap.size() == 1);
    REQUIRE(firstOverlap[0] == boxA);

    overlap.Radius = 10.0f;
    const auto bothOverlap = physics.Overlap(overlap);
    REQUIRE(bothOverlap.size() == 2);
    REQUIRE(std::find(bothOverlap.begin(), bothOverlap.end(), boxA) != bothOverlap.end());
    REQUIRE(std::find(bothOverlap.begin(), bothOverlap.end(), boxB) != bothOverlap.end());
    overlap.Filter.LayerMask = 2;
    const auto filteredOverlap = physics.Overlap(overlap);
    REQUIRE(filteredOverlap.size() == 1);
    REQUIRE(filteredOverlap[0] == boxB);
    overlap.Filter.IgnoreEntity = boxB;
    REQUIRE(physics.Overlap(overlap).empty());

    ShapeCastRequest cast;
    cast.Shape = PhysicsQueryShape::Sphere;
    cast.Origin = {-4, 0, 0};
    cast.Displacement = {8, 0, 0};
    cast.Radius = 0.25f;
    const auto hits = physics.ShapeCast(cast);
    REQUIRE(hits.size() == 2);
    REQUIRE(hits[0].EntityId == boxA);
    REQUIRE(hits[0].Distance == Catch::Approx(3.25f).margin(0.06f));
    REQUIRE(hits[0].Normal.x == Catch::Approx(-1.0f).margin(0.08f));
    REQUIRE(hits[0].Point.x == Catch::Approx(-0.5f).margin(0.08f));
    REQUIRE(hits[1].EntityId == boxB);
    REQUIRE(hits[1].Distance == Catch::Approx(6.75f).margin(0.08f));

    cast.Filter.IgnoreEntity = boxA;
    const auto ignoredHits = physics.ShapeCast(cast);
    REQUIRE(ignoredHits.size() == 1);
    REQUIRE(ignoredHits[0].EntityId == boxB);

    cast.Filter = {};
    cast.Filter.LayerMask = 2;
    const auto maskedHits = physics.ShapeCast(cast);
    REQUIRE(maskedHits.size() == 1);
    REQUIRE(maskedHits[0].EntityId == boxB);

    ShapeCastRequest boxCast = cast;
    boxCast.Filter = {};
    boxCast.Shape = PhysicsQueryShape::Box;
    boxCast.HalfExtents = {0.5f, 0.5f, 0.5f};
    const auto boxHits = physics.ShapeCast(boxCast);
    REQUIRE_FALSE(boxHits.empty());
    REQUIRE(boxHits.front().EntityId == boxA);
    REQUIRE(boxHits.front().Distance == Catch::Approx(3.0f).margin(0.08f));

    physics.Shutdown();
}

TEST_CASE("Plane and mesh colliders are simulated and validated")
{
    Scene scene;
    auto& registry = scene.GetRegistry();
    const Entity plane = scene.CreateEntity("Ground");
    auto& planeBody = registry.Emplace<RigidBodyComponent>(plane);
    planeBody.Shape = ColliderShape::Plane;
    planeBody.Mass = 0.0f;

    const AssetId meshAsset = AssetId::Generate();
    const Entity mesh = scene.CreateEntity("Ramp");
    registry.Get<Transform>(mesh).Position = {10, 2, 0};
    auto& meshBody = registry.Emplace<RigidBodyComponent>(mesh);
    meshBody.Shape = ColliderShape::Mesh;
    meshBody.MeshAsset = meshAsset;
    meshBody.MeshIndex = 0;
    meshBody.Mass = 0.0f;

    MeshColliderData quad;
    quad.Vertices = {
        {-1, 0, -1}, {-1, 0, 1}, {1, 0, 1}, {1, 0, -1}
    };
    quad.Indices = {0, 1, 2, 0, 2, 3};

    PhysicsWorld physics;
    std::string error;
    REQUIRE(physics.Initialize({0, -9.81f, 0}, &error));

    // Mesh colliders require an explicit provider.
    REQUIRE_FALSE(physics.Step(scene, 1.0f / 60.0f, &error));
    REQUIRE(error.find("provider") != std::string::npos);

    int providerCalls = 0;
    physics.SetMeshProvider([&](const AssetId& asset, int meshIndex,
        MeshColliderData& out, std::string* providerError) {
        ++providerCalls;
        if (asset != meshAsset || meshIndex != 0)
        {
            if (providerError) *providerError = "Unknown mesh collider asset.";
            return false;
        }
        out = quad;
        return true;
    });
    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));
    REQUIRE(providerCalls == 1);

    RaycastRequest down;
    down.Origin = {0, 5, 0};
    down.Direction = {0, -1, 0};
    down.MaxDistance = 20.0f;
    RaycastHit hit;
    REQUIRE(physics.Raycast(down, hit));
    REQUIRE(hit.EntityId == plane);
    REQUIRE(hit.Distance == Catch::Approx(5.0f).margin(0.03f));
    REQUIRE(hit.Normal.y == Catch::Approx(1.0f).margin(0.03f));

    down.Origin = {10, 5, 0};
    REQUIRE(physics.Raycast(down, hit));
    REQUIRE(hit.EntityId == mesh);
    REQUIRE(hit.Distance == Catch::Approx(3.0f).margin(0.05f));
    REQUIRE(hit.Normal.y == Catch::Approx(1.0f).margin(0.05f));

    RigidBodyComponent invalid;
    invalid.Shape = ColliderShape::Plane;
    invalid.Mass = 1.0f;
    REQUIRE_FALSE(PhysicsWorld::IsValidRigidBody(invalid));
    invalid.Kinematic = true;
    REQUIRE(PhysicsWorld::IsValidRigidBody(invalid));
    invalid.Shape = ColliderShape::Mesh;
    invalid.Kinematic = false;
    invalid.Mass = 0.0f;
    invalid.MeshAsset = {};
    REQUIRE_FALSE(PhysicsWorld::IsValidRigidBody(invalid));
    invalid.MeshAsset = meshAsset;
    REQUIRE(PhysicsWorld::IsValidRigidBody(invalid));

    physics.Shutdown();
}

TEST_CASE("Collision events transition from Started to Persisted to Ended")
{
    Scene scene;
    const Entity floor = AddStaticBox(scene, "Floor", {0, -0.5f, 0}, {5, 0.5f, 5});
    const Entity block = scene.CreateEntity("Block");
    auto& registry = scene.GetRegistry();
    registry.Get<Transform>(block).Position = {0, 0.45f, 0};
    auto& blockBody = registry.Emplace<RigidBodyComponent>(block);
    blockBody.Shape = ColliderShape::Box;
    blockBody.HalfExtents = {0.5f, 0.5f, 0.5f};
    blockBody.Mass = 0.0f;
    blockBody.Kinematic = true;

    PhysicsWorld physics;
    std::string error;
    REQUIRE(physics.Initialize({0, 0, 0}, &error));

    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));
    const auto first = physics.GetCollisionEvents();
    REQUIRE(HasEventFor(first, floor, block, CollisionPhase::Started));
    const auto started = std::find_if(first.begin(), first.end(), [&](const CollisionEvent& event) {
        return event.Phase == CollisionPhase::Started;
    });
    REQUIRE(started != first.end());
    REQUIRE(started->Began);
    REQUIRE(started->IsStarted());
    REQUIRE_FALSE(started->IsPersisted());
    REQUIRE_FALSE(started->IsEnded());
    REQUIRE(started->First == floor);
    REQUIRE(started->Second == block);
    REQUIRE(started->Normal.y > 0.9f);
    REQUIRE(std::abs(started->Point.y) < 0.15f);

    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));
    const auto second = physics.GetCollisionEvents();
    REQUIRE(HasEventFor(second, floor, block, CollisionPhase::Persisted));
    REQUIRE_FALSE(HasEventFor(second, floor, block, CollisionPhase::Started));
    const auto persisted = std::find_if(second.begin(), second.end(), [&](const CollisionEvent& event) {
        return event.Phase == CollisionPhase::Persisted;
    });
    REQUIRE(persisted != second.end());
    REQUIRE_FALSE(persisted->Began);
    REQUIRE(persisted->IsPersisted());

    registry.Get<Transform>(block).Position = {0, 2.0f, 0};
    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));
    const auto third = physics.GetCollisionEvents();
    REQUIRE(HasEventFor(third, floor, block, CollisionPhase::Ended));
    const auto ended = std::find_if(third.begin(), third.end(), [&](const CollisionEvent& event) {
        return event.Phase == CollisionPhase::Ended;
    });
    REQUIRE(ended != third.end());
    REQUIRE_FALSE(ended->Began);
    REQUIRE(ended->IsEnded());
    REQUIRE(std::abs(ended->Normal.y) == Catch::Approx(1.0f).margin(0.05f));

    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));
    const auto fourth = physics.GetCollisionEvents();
    REQUIRE_FALSE(HasEventFor(fourth, floor, block, CollisionPhase::Started));
    REQUIRE_FALSE(HasEventFor(fourth, floor, block, CollisionPhase::Persisted));
    REQUIRE_FALSE(HasEventFor(fourth, floor, block, CollisionPhase::Ended));

    physics.Shutdown();
}

TEST_CASE("Collision layers and masks filter both broadphase and simulation")
{
    Scene scene;
    const Entity a = AddStaticBox(scene, "A", {0, 0, 0}, {1, 1, 1}, 1, 2);
    const Entity b = AddStaticBox(scene, "B", {0.5f, 0, 0}, {1, 1, 1}, 2, 1);
    const Entity c = AddStaticBox(scene, "C", {0.25f, 0, 0}, {1, 1, 1}, 1, 1);
    // Static-static pairs do not generate solver manifolds in the Bullet backend;
    // use kinematic bodies for the filtered overlap test.
    scene.GetRegistry().Get<RigidBodyComponent>(b).Kinematic = true;
    scene.GetRegistry().Get<RigidBodyComponent>(c).Kinematic = true;

    PhysicsWorld physics;
    std::string error;
    REQUIRE(physics.Initialize({0, 0, 0}, &error));
    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));
    const auto events = physics.GetCollisionEvents();
    REQUIRE(HasEventFor(events, a, b, CollisionPhase::Started));
    REQUIRE_FALSE(HasEventFor(events, a, c, CollisionPhase::Started));
    REQUIRE_FALSE(HasEventFor(events, b, c, CollisionPhase::Started));

    // A dynamic body whose mask excludes the floor falls through instead of colliding.
    Scene fallingScene;
    AddStaticBox(fallingScene, "Floor", {0, -0.5f, 0}, {5, 0.5f, 5}, 2, 0xffff);
    const Entity ball = fallingScene.CreateEntity("Ball");
    auto& ballRegistry = fallingScene.GetRegistry();
    ballRegistry.Get<Transform>(ball).Position = {0, 2, 0};
    auto& ballBody = ballRegistry.Emplace<RigidBodyComponent>(ball);
    ballBody.Shape = ColliderShape::Sphere;
    ballBody.Radius = 0.5f;
    ballBody.Mass = 1.0f;
    ballBody.Group = 1;
    ballBody.Mask = 1;

    PhysicsWorld fallingPhysics;
    REQUIRE(fallingPhysics.Initialize({0, -9.81f, 0}, &error));
    for (int step = 0; step < 120; ++step)
        REQUIRE(fallingPhysics.Step(fallingScene, 1.0f / 60.0f, &error));
    REQUIRE(ballRegistry.Get<Transform>(ball).Position.y < -5.0f);
    REQUIRE(fallingPhysics.GetCollisionEvents().empty());
    fallingPhysics.Shutdown();
    physics.Shutdown();
}

TEST_CASE("Character controller slides along walls, climbs steps, and respects slopes")
{
    Scene scene;
    auto& registry = scene.GetRegistry();
    const Entity floor = AddStaticBox(scene, "Floor", {0, -0.5f, 0}, {10, 0.5f, 10});
    const Entity wall = AddStaticBox(scene, "Wall", {2, 1, 0}, {0.5f, 2, 2});

    const Entity character = scene.CreateEntity("Character");
    registry.Get<Transform>(character).Position = {0, 1.0f, 0};
    auto& settings = registry.Emplace<CharacterControllerComponent>(character);
    settings.Radius = 0.3f;
    settings.Height = 1.0f;
    settings.StepHeight = 0.3f;
    settings.SkinWidth = 0.02f;

    PhysicsWorld physics;
    std::string error;
    REQUIRE(physics.Initialize({0, -9.81f, 0}, &error));
    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));

    CharacterController controller(physics, scene);
    CharacterMoveResult result;
    REQUIRE(controller.Move(character, {0, -0.5f, 0}, &result, &error));
    INFO(error);
    REQUIRE(result.Collided);
    REQUIRE(result.Grounded);
    REQUIRE(registry.Get<Transform>(character).Position.y == Catch::Approx(0.82f).margin(0.04f));
    REQUIRE(result.AppliedMovement.y == Catch::Approx(-0.18f).margin(0.04f));
    REQUIRE(controller.IsGrounded(character));
    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));

    // Slide into the wall and stop against it with the capsule radius and skin width.
    registry.Get<Transform>(character).Position = {0, 0.82f, 0};
    REQUIRE(controller.Move(character, {5, 0, 0}, &result, &error));
    REQUIRE(result.Collided);
    REQUIRE(result.HitWall);
    REQUIRE(std::find(result.Contacts.begin(), result.Contacts.end(), wall) != result.Contacts.end());
    REQUIRE(registry.Get<Transform>(character).Position.x == Catch::Approx(1.18f).margin(0.06f));
    REQUIRE(registry.Get<Transform>(character).Position.y == Catch::Approx(0.82f).margin(0.04f));

    // Low obstacle: step support lifts the capsule over it.
    Scene stepScene;
    AddStaticBox(stepScene, "Floor", {0, -0.5f, 0}, {10, 0.5f, 10});
    const Entity step = AddStaticBox(stepScene, "Step", {1, 0.1f, 0}, {0.5f, 0.1f, 1});
    const Entity walker = stepScene.CreateEntity("Walker");
    auto& stepRegistry = stepScene.GetRegistry();
    stepRegistry.Get<Transform>(walker).Position = {0, 0.82f, 0};
    stepRegistry.Emplace<CharacterControllerComponent>(walker, settings);
    PhysicsWorld stepPhysics;
    REQUIRE(stepPhysics.Initialize({0, -9.81f, 0}, &error));
    REQUIRE(stepPhysics.Step(stepScene, 1.0f / 60.0f, &error));
    CharacterController stepController(stepPhysics, stepScene);
    REQUIRE(stepController.Move(walker, {1.0f, 0, 0}, &result, &error));
    REQUIRE(result.Collided);
    REQUIRE_FALSE(result.HitWall);
    REQUIRE(stepRegistry.Get<Transform>(walker).Position.x == Catch::Approx(1.0f).margin(0.08f));
    REQUIRE(stepRegistry.Get<Transform>(walker).Position.y == Catch::Approx(1.02f).margin(0.08f));
    REQUIRE(result.Grounded);
    REQUIRE(std::find(result.Contacts.begin(), result.Contacts.end(), step) != result.Contacts.end());
    stepPhysics.Shutdown();

    // Slopes within the limit are walkable ground; steeper slopes are not grounded.
    auto testSlope = [&](float degrees) {
        Scene slopeScene;
        auto& slopeRegistry = slopeScene.GetRegistry();
        const Entity slope = slopeScene.CreateEntity("Slope");
        const float radians = degrees * 3.14159265f / 180.0f;
        const Math::Vector3 normal{-std::sin(radians), std::cos(radians), 0.0f};
        slopeRegistry.Get<Transform>(slope).Rotation =
            glm::angleAxis(radians, Math::Vector3{0, 0, 1});
        auto& slopeBody = slopeRegistry.Emplace<RigidBodyComponent>(slope);
        slopeBody.Shape = ColliderShape::Box;
        slopeBody.HalfExtents = {5, 0.1f, 5};
        slopeBody.Mass = 0.0f;

        const Entity slopeCharacter = slopeScene.CreateEntity("SlopeCharacter");
        CharacterControllerComponent slopeSettings = settings;
        slopeSettings.SlopeLimitDegrees = 50.0f;
        slopeRegistry.Emplace<CharacterControllerComponent>(slopeCharacter, slopeSettings);
        const Math::Vector3 surfacePoint = normal * 0.1f;
        slopeRegistry.Get<Transform>(slopeCharacter).Position =
            surfacePoint + normal * (settings.Radius + settings.Height * 0.5f + 0.15f);
        PhysicsWorld slopePhysics;
        REQUIRE(slopePhysics.Initialize({0, -9.81f, 0}, &error));
        REQUIRE(slopePhysics.Step(slopeScene, 1.0f / 60.0f, &error));
        CharacterController slopeController(slopePhysics, slopeScene);
        CharacterMoveResult slopeResult;
        REQUIRE(slopeController.Move(slopeCharacter, -normal * 0.5f, &slopeResult, &error));
        REQUIRE(slopeResult.Collided);
        slopePhysics.Shutdown();
        return std::make_pair(slopeResult.Grounded, slopeResult.HitWall);
    };
    const auto gentle = testSlope(20.0f);
    REQUIRE(gentle.first);
    REQUIRE_FALSE(gentle.second);
    const auto steep = testSlope(60.0f);
    REQUIRE_FALSE(steep.first);
    REQUIRE(steep.second);

    // Character masks are checked against scene colliders as well as the physics broadphase.
    Scene maskedScene;
    AddStaticBox(maskedScene, "MaskedFloor", {0, -0.5f, 0}, {5, 0.5f, 5}, 2, 0xffff);
    const Entity maskedCharacter = maskedScene.CreateEntity("MaskedCharacter");
    CharacterControllerComponent maskedSettings = settings;
    maskedSettings.Mask = 1;
    maskedScene.GetRegistry().Emplace<CharacterControllerComponent>(maskedCharacter, maskedSettings);
    maskedScene.GetRegistry().Get<Transform>(maskedCharacter).Position = {0, 1.0f, 0};
    PhysicsWorld maskedPhysics;
    REQUIRE(maskedPhysics.Initialize({0, -9.81f, 0}, &error));
    REQUIRE(maskedPhysics.Step(maskedScene, 1.0f / 60.0f, &error));
    CharacterController maskedController(maskedPhysics, maskedScene);
    REQUIRE(maskedController.Move(maskedCharacter, {0, -0.5f, 0}, &result, &error));
    REQUIRE_FALSE(result.Collided);
    REQUIRE_FALSE(result.Grounded);
    REQUIRE(maskedScene.GetRegistry().Get<Transform>(maskedCharacter).Position.y ==
        Catch::Approx(0.5f).margin(0.03f));
    maskedPhysics.Shutdown();

    // A character cannot share an entity with a rigid body.
    registry.Emplace<RigidBodyComponent>(character);
    REQUIRE_FALSE(physics.Step(scene, 1.0f / 60.0f, &error));
    REQUIRE(error.find("both RigidBody and CharacterController") != std::string::npos);
    physics.Shutdown();
}

TEST_CASE("Character controller preserves parent hierarchy transforms and serializes")
{
    Scene scene;
    auto& registry = scene.GetRegistry();
    const Entity parent = scene.CreateEntity("Parent");
    registry.Get<Transform>(parent).Position = {5, 0, 0};
    AddStaticBox(scene, "Floor", {5, -0.5f, 0}, {10, 0.5f, 10});

    const Entity child = scene.CreateEntity("Child");
    REQUIRE(scene.SetParent(child, parent));
    registry.Get<Transform>(child).Position = {0, 1.0f, 0};
    auto& settings = registry.Emplace<CharacterControllerComponent>(child);
    settings.Radius = 0.3f;
    settings.Height = 1.0f;
    settings.StepHeight = 0.3f;

    PhysicsWorld physics;
    std::string error;
    REQUIRE(physics.Initialize({0, -9.81f, 0}, &error));
    REQUIRE(physics.Step(scene, 1.0f / 60.0f, &error));
    CharacterController controller(physics, scene);
    REQUIRE(controller.Move(child, {0.5f, -0.5f, 0}, nullptr, &error));
    REQUIRE(registry.Get<Transform>(child).Position.x == Catch::Approx(0.5f).margin(0.03f));
    REQUIRE(registry.Get<Transform>(child).Position.y == Catch::Approx(0.82f).margin(0.04f));
    const Math::Matrix4 world = scene.GetWorldTransform(child);
    REQUIRE(world[3][0] == Catch::Approx(5.5f).margin(0.03f));
    REQUIRE(world[3][1] == Catch::Approx(0.82f).margin(0.04f));

    PhysicsWorld::RegisterSerializers();
    const ComponentSerializer* serializer = FindComponentSerializer("CharacterController");
    REQUIRE(serializer != nullptr);
    std::stringstream stream;
    REQUIRE(scene.Save(stream, &error));
    Scene loaded;
    REQUIRE(loaded.Load(stream, &error));
    const auto restoredEntity = loaded.FindEntityByName("Child");
    REQUIRE(restoredEntity);
    REQUIRE(loaded.GetRegistry().Get<CharacterControllerComponent>(*restoredEntity) == settings);
    REQUIRE(loaded.GetRegistry().Get<Transform>(*restoredEntity).Position.x ==
        Catch::Approx(0.5f).margin(0.03f));

    CharacterControllerComponent invalid = settings;
    invalid.Radius = 0.0f;
    REQUIRE_FALSE(CharacterController::IsValid(invalid));
    invalid = settings;
    invalid.SkinWidth = invalid.Radius;
    REQUIRE_FALSE(CharacterController::IsValid(invalid));
    invalid = settings;
    invalid.SlopeLimitDegrees = 0.0f;
    REQUIRE_FALSE(CharacterController::IsValid(invalid));
    physics.Shutdown();
}
