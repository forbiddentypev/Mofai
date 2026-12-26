#include <Editor/AssetsBrowserPanel.h>
#include <Editor/Editor.h>
#include <Editor/InspectorPanel.h>
#include <Editor/SceneHierarchyPanel.h>
#include <Editor/TransformGizmo.h>
#include <Editor/UndoHistory.h>
#include <Editor/ViewportController.h>
#include <Math/Math.h>
#include <Physics/Physics.h>
#include <Runtime/RuntimeComponents.h>
#include <Scene/Scene.h>

#include <glm/gtc/quaternion.hpp>
#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    using namespace Mofai;
    namespace Ed = Mofai::Editor;

    Math::Vector2 ProjectPoint(const Ed::EditorCamera& camera, const Math::Vector3& point)
    {
        Math::Vector2 screen;
        REQUIRE(camera.WorldToScreen(point, screen));
        return screen;
    }

    float QuaternionAngle(const Math::Quaternion& rotation) noexcept
    {
        const float clamped = std::clamp(std::abs(rotation.w), 0.0f, 1.0f);
        return 2.0f * std::acos(clamped);
    }

    struct ScopedHeadlessImGui
    {
        ScopedHeadlessImGui()
        {
            Context = ImGui::CreateContext();
            ImGui::SetCurrentContext(Context);
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = ImVec2(1280.0f, 720.0f);
            io.DeltaTime = 1.0f / 60.0f;
            io.IniFilename = nullptr;
            io.LogFilename = nullptr;
            io.Fonts->AddFontDefault();
            unsigned char* pixels = nullptr;
            int width = 0;
            int height = 0;
            io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
            io.Fonts->SetTexID(ImTextureID{1});
        }
        ~ScopedHeadlessImGui()
        {
            if (Context)
                ImGui::DestroyContext(Context);
        }
        ImGuiContext* Context = nullptr;
    };
}

TEST_CASE("Undo history records labels selections capacity and truncates redo")
{
    Ed::UndoHistory history;
    REQUIRE_FALSE(history.CanUndo());
    REQUIRE_FALSE(history.CanRedo());
    REQUIRE(history.GetUndoLabel().empty());
    REQUIRE(history.GetRedoLabel().empty());

    REQUIRE_FALSE(history.Push("No-op", "same", "same", {0}, {0}));
    REQUIRE(history.Push("First", "a0", "a1", {0}, {1}));
    REQUIRE(history.Push("Second", "a1", "a2", {1}, {2}));
    REQUIRE(history.GetUndoCount() == 2);
    REQUIRE(history.GetRedoCount() == 0);
    REQUIRE(history.GetUndoLabel() == "Second");

    std::string snapshot;
    std::vector<std::uint32_t> selection;
    REQUIRE(history.Undo(snapshot, selection));
    REQUIRE(snapshot == "a1");
    REQUIRE(selection == std::vector<std::uint32_t>{1});
    REQUIRE(history.GetRedoLabel() == "Second");

    // A new action after Undo drops the redo tail.
    REQUIRE(history.Push("Branch", "a1", "b1", {1}, {3}));
    REQUIRE_FALSE(history.CanRedo());
    REQUIRE(history.GetUndoLabel() == "Branch");

    history.SetCapacity(2);
    REQUIRE(history.Push("Third", "b1", "b2", {3}, {4}));
    REQUIRE(history.GetUndoCount() == 2);
    REQUIRE(history.GetUndoLabel() == "Third");
    REQUIRE(history.Undo(snapshot, selection));
    REQUIRE(snapshot == "b1");
    REQUIRE(history.GetUndoLabel() == "Branch");
}

TEST_CASE("Editor undo and redo restore create rename transform reparent and delete")
{
    Scene scene;
    Ed::Editor editor;
    editor.SetActiveScene(&scene);
    REQUIRE_FALSE(editor.CanUndo());
    REQUIRE_FALSE(editor.Undo());
    REQUIRE_FALSE(editor.Redo());

    REQUIRE(editor.CreateEmptyEntity());
    const Entity parent = editor.GetSelection();
    REQUIRE(parent);
    REQUIRE(editor.CanUndo());
    REQUIRE(editor.GetUndoLabel() == "Create Empty Entity");

    scene.SetName(parent, "Parent");
    editor.NotifySceneChanged("Rename Entity");
    REQUIRE(editor.GetUndoLabel() == "Rename Entity");
    scene.GetRegistry().Get<Transform>(parent).Position = {1.0f, 2.0f, 3.0f};
    editor.NotifySceneChanged("Edit Parent");
    REQUIRE(editor.CanUndo());
    REQUIRE(editor.GetUndoLabel() == "Edit Parent");

    REQUIRE(editor.CreateEmptyEntity());
    const Entity child = editor.GetSelection();
    REQUIRE(child != parent);
    scene.SetName(child, "Child");
    REQUIRE(scene.SetParent(child, parent));
    editor.NotifySceneChanged("Reparent Child");

    REQUIRE(editor.DeleteSelected());
    REQUIRE_FALSE(scene.GetRegistry().IsAlive(child));
    REQUIRE(scene.GetRegistry().IsAlive(parent));
    REQUIRE(editor.GetUndoLabel() == "Delete Selection");

    std::string error;
    REQUIRE(editor.Undo(&error));
    REQUIRE(error.empty());
    REQUIRE(scene.GetEntities().size() == 2);
    const auto restoredChild = scene.FindEntityByName("Child");
    const auto restoredParent = scene.FindEntityByName("Parent");
    REQUIRE(restoredChild.has_value());
    REQUIRE(restoredParent.has_value());
    REQUIRE(scene.GetParent(*restoredChild) == *restoredParent);
    REQUIRE(scene.GetRegistry().Get<Transform>(*restoredParent).Position == Math::Vector3{1.0f, 2.0f, 3.0f});
    // Selection snapshot restored the deleted child as the primary selection.
    REQUIRE(editor.GetSelection());
    REQUIRE(editor.GetSelection().GetIndex() == restoredChild->GetIndex());

    // Undo reparenting, then child creation, then the transform/rename edits.
    REQUIRE(editor.Undo(&error));
    REQUIRE(scene.GetEntities().size() == 2);
    REQUIRE_FALSE(scene.FindEntityByName("Child").has_value());
    REQUIRE(editor.GetUndoLabel() == "Create Empty Entity");
    REQUIRE(editor.Undo(&error));
    REQUIRE(scene.GetEntities().size() == 1);
    REQUIRE(editor.GetUndoLabel() == "Edit Parent");
    REQUIRE(editor.Undo(&error));
    const auto editedParent = scene.FindEntityByName("Parent");
    REQUIRE(editedParent.has_value());
    REQUIRE(scene.GetRegistry().Get<Transform>(*editedParent).Position == Math::Vector3{0.0f});
    REQUIRE(editor.GetUndoLabel() == "Rename Entity");

    // Redo walks forward without losing snapshots.
    REQUIRE(editor.Redo(&error));
    REQUIRE(scene.GetRegistry().Get<Transform>(*scene.FindEntityByName("Parent")).Position ==
        Math::Vector3{1.0f, 2.0f, 3.0f});
    REQUIRE(editor.Redo(&error));
    REQUIRE(scene.GetEntities().size() == 2);
    REQUIRE(editor.Redo(&error));
    const auto redoneChild = scene.FindEntityByName("Child");
    const auto redoneParent = scene.FindEntityByName("Parent");
    REQUIRE(redoneChild.has_value());
    REQUIRE(redoneParent.has_value());
    REQUIRE(scene.GetParent(*redoneChild) == *redoneParent);

    // Creating a new action after undo discards the redo tail.
    REQUIRE(editor.SetSelection(*redoneParent));
    scene.SetName(editor.GetSelection(), "Renamed Parent");
    editor.NotifySceneChanged("Rename Entity");
    REQUIRE_FALSE(editor.CanRedo());

    editor.ClearUndoHistory();
    REQUIRE_FALSE(editor.CanUndo());
    REQUIRE_FALSE(editor.CanRedo());
}

TEST_CASE("Editor multi-selection APIs deduplicate filter and normalize primary selection")
{
    Scene scene;
    Ed::Editor editor;
    editor.SetActiveScene(&scene);
    const Entity first = scene.CreateEntity("First");
    const Entity second = scene.CreateEntity("Second");
    const Entity third = scene.CreateEntity("Third");
    const Entity stale = scene.CreateEntity("Stale");
    REQUIRE(scene.DestroyEntity(stale));

    REQUIRE(editor.SetSelection(first));
    REQUIRE(editor.GetSelection() == first);
    REQUIRE(editor.GetSelectedEntities() == std::vector<Entity>{first});

    REQUIRE(editor.AddToSelection(second));
    REQUIRE(editor.GetSelectedEntities() == std::vector<Entity>{first, second});
    REQUIRE(editor.GetSelection() == first);
    REQUIRE(editor.IsSelected(second));

    REQUIRE(editor.AddToSelection(third, true));
    REQUIRE(editor.GetSelectedEntities() == std::vector<Entity>{third, first, second});
    REQUIRE(editor.GetSelection() == third);

    REQUIRE(editor.ToggleSelection(first));
    REQUIRE_FALSE(editor.IsSelected(first));
    REQUIRE(editor.GetSelectedEntities() == std::vector<Entity>{third, second});
    REQUIRE(editor.GetSelection() == third);

    REQUIRE(editor.ToggleSelection(third));
    REQUIRE(editor.GetSelection() == second);
    REQUIRE(editor.GetSelectedEntities() == std::vector<Entity>{second});

    // Duplicate and invalid handles are removed while order and primary selection are preserved.
    REQUIRE(editor.SetSelectedEntities({third, stale, second, third, first}));
    REQUIRE(editor.GetSelectedEntities() == std::vector<Entity>{third, second, first});
    REQUIRE(editor.GetSelection() == third);

    REQUIRE_FALSE(editor.SetSelection(stale));
    REQUIRE(editor.GetSelection() == third);

    REQUIRE(editor.DeleteSelected());
    REQUIRE_FALSE(scene.GetRegistry().IsAlive(third));
    REQUIRE_FALSE(scene.GetRegistry().IsAlive(second));
    REQUIRE_FALSE(scene.GetRegistry().IsAlive(first));
    REQUIRE(editor.GetSelectedEntities().empty());
    REQUIRE_FALSE(editor.GetSelection());

    REQUIRE(editor.Undo());
    REQUIRE(scene.GetEntities().size() == 3);
    REQUIRE(editor.GetSelectedEntities().size() == 3);
    REQUIRE(editor.IsSelected(editor.GetSelectedEntities().front()));

    editor.ClearSelection();
    REQUIRE(editor.GetSelectedEntities().empty());
    REQUIRE_FALSE(editor.GetSelection());
}

TEST_CASE("Editor duplicates selected roots with descendants and serializes the result")
{
    Scene scene;
    Ed::Editor editor;
    editor.SetActiveScene(&scene);
    REQUIRE(editor.CreateEmptyEntity());
    const Entity root = editor.GetSelection();
    scene.SetName(root, "Root");
    scene.GetRegistry().Get<Transform>(root).Position = {2.0f, 0.0f, 0.0f};
    REQUIRE(editor.CreateEmptyEntity());
    const Entity child = editor.GetSelection();
    scene.SetName(child, "Child");
    scene.GetRegistry().Get<Transform>(child).Position = {0.0f, 1.0f, 0.0f};
    REQUIRE(scene.SetParent(child, root));

    // Selecting both the parent and its child must not duplicate the child twice.
    REQUIRE(editor.SetSelectedEntities({root, child}));
    std::string error;
    REQUIRE(editor.DuplicateSelected(&error));
    REQUIRE(error.empty());
    REQUIRE(scene.GetEntities().size() == 4);
    REQUIRE(editor.GetSelectedEntities().size() == 1);
    const Entity duplicateRoot = editor.GetSelection();
    REQUIRE(duplicateRoot != root);
    REQUIRE(scene.GetName(duplicateRoot) == "Root Copy");
    REQUIRE(scene.GetRegistry().Get<Transform>(duplicateRoot).Position == Math::Vector3{2.0f, 0.0f, 0.0f});
    const auto duplicateChildren = scene.GetChildren(duplicateRoot);
    REQUIRE(duplicateChildren.size() == 1);
    REQUIRE(scene.GetName(duplicateChildren.front()) == "Child Copy");
    REQUIRE(scene.GetRegistry().Get<Transform>(duplicateChildren.front()).Position == Math::Vector3{0.0f, 1.0f, 0.0f});
    REQUIRE(editor.GetUndoLabel() == "Duplicate Selection");

    // Persist through the normal scene serialization path and verify the copied hierarchy round trips.
    std::ostringstream saved;
    REQUIRE(scene.Save(saved, &error));
    REQUIRE(error.empty());
    Scene loaded;
    std::istringstream input(saved.str());
    REQUIRE(loaded.Load(input, &error));
    REQUIRE(error.empty());
    REQUIRE(loaded.GetEntities().size() == 4);
    const auto loadedRoot = loaded.FindEntityByName("Root");
    const auto loadedCopy = loaded.FindEntityByName("Root Copy");
    const auto loadedChild = loaded.FindEntityByName("Child");
    const auto loadedChildCopy = loaded.FindEntityByName("Child Copy");
    REQUIRE(loadedRoot.has_value());
    REQUIRE(loadedCopy.has_value());
    REQUIRE(loadedChild.has_value());
    REQUIRE(loadedChildCopy.has_value());
    REQUIRE(loaded.GetParent(*loadedChild) == *loadedRoot);
    REQUIRE(loaded.GetParent(*loadedChildCopy) == *loadedCopy);

    REQUIRE(editor.Undo(&error));
    REQUIRE(scene.GetEntities().size() == 2);
    REQUIRE_FALSE(scene.FindEntityByName("Root Copy").has_value());
    REQUIRE(editor.Redo(&error));
    REQUIRE(scene.GetEntities().size() == 4);
}

TEST_CASE("Transform gizmo snaps multi-selection translation rotation and scale")
{
    Scene scene;
    const Entity first = scene.CreateEntity("First");
    const Entity second = scene.CreateEntity("Second");
    auto& registry = scene.GetRegistry();
    registry.Get<Transform>(first).Position = {0.0f, 0.0f, 0.0f};
    registry.Get<Transform>(second).Position = {2.0f, 0.0f, 0.0f};

    Ed::EditorCamera camera;
    camera.SetViewportSize(800, 600);
    Ed::GizmoFrame frame;
    REQUIRE(Ed::TransformGizmo::MakeFrame(scene, std::vector<Entity>{first, second},
        camera, Ed::GizmoSpace::World, frame));
    REQUIRE(frame.Pivot.x == Catch::Approx(1.0f));

    Ed::GizmoDrag drag;
    const auto start = ProjectPoint(camera, frame.Pivot + Math::Vector3{1.0f, 0.0f, 0.0f} * frame.Size * 0.6f);
    const auto end = ProjectPoint(camera, frame.Pivot + Math::Vector3{1.0f, 0.0f, 0.0f} * frame.Size * 2.0f);
    REQUIRE(Ed::TransformGizmo::BeginDrag(scene, std::vector<Entity>{first, second}, frame,
        Ed::GizmoTool::Translate, Ed::GizmoSpace::World, Ed::GizmoHandle::X, camera, start, drag));
    drag.Snap = {true, 1.0f, 15.0f, 0.25f};
    std::vector<Transform> results;
    REQUIRE(Ed::TransformGizmo::EvaluateDrag(drag, camera, end, results));
    REQUIRE(results.size() == 2);
    const float firstDelta = results[0].Position.x;
    const float secondDelta = results[1].Position.x - 2.0f;
    REQUIRE(firstDelta > 0.0f);
    REQUIRE(firstDelta == Catch::Approx(secondDelta).margin(1e-4f));
    REQUIRE(firstDelta == Catch::Approx(std::round(firstDelta)).margin(1e-4f));

    // Rotation snapping rounds a 30-degree gesture to the configured 45-degree step for every entity.
    registry.Get<Transform>(first).Position = {0.0f, 0.0f, 0.0f};
    registry.Get<Transform>(second).Position = {0.0f, 0.0f, 0.0f};
    REQUIRE(Ed::TransformGizmo::MakeFrame(scene, std::vector<Entity>{first, second},
        camera, Ed::GizmoSpace::World, frame));
    const Math::Vector3 rotationAxis{0.0f, 0.0f, 1.0f};
    const auto ringStart = ProjectPoint(camera, frame.Pivot + Math::Vector3{1.0f, 0.0f, 0.0f} * frame.Size);
    const float thirtyDegrees = glm::radians(30.0f);
    const Math::Vector3 rotatedStart = glm::angleAxis(thirtyDegrees, rotationAxis) * Math::Vector3{1.0f, 0.0f, 0.0f};
    const auto ringEnd = ProjectPoint(camera, frame.Pivot + rotatedStart * frame.Size);
    REQUIRE(Ed::TransformGizmo::BeginDrag(scene, std::vector<Entity>{first, second}, frame,
        Ed::GizmoTool::Rotate, Ed::GizmoSpace::World, Ed::GizmoHandle::Z, camera, ringStart, drag));
    drag.Snap = {true, 1.0f, 45.0f, 0.25f};
    REQUIRE(Ed::TransformGizmo::EvaluateDrag(drag, camera, ringEnd, results));
    REQUIRE(results.size() == 2);
    const float expectedAngle = glm::radians(45.0f);
    for (const Transform& result : results)
    {
        REQUIRE(QuaternionAngle(result.Rotation) == Catch::Approx(expectedAngle).margin(0.02f));
    }

    // Uniform scale snapping rounds a 1.425 gesture to the configured 0.25 step (1.5).
    registry.Get<Transform>(first).Position = {0.0f, 0.0f, 0.0f};
    registry.Get<Transform>(second).Position = {0.0f, 0.0f, 0.0f};
    REQUIRE(Ed::TransformGizmo::MakeFrame(scene, std::vector<Entity>{first, second},
        camera, Ed::GizmoSpace::World, frame));
    const auto center = ProjectPoint(camera, frame.Pivot);
    const auto scaleEnd = center + Math::Vector2{17.0f, -17.0f};
    REQUIRE(Ed::TransformGizmo::BeginDrag(scene, std::vector<Entity>{first, second}, frame,
        Ed::GizmoTool::Scale, Ed::GizmoSpace::Local, Ed::GizmoHandle::Center, camera, center, drag));
    drag.Snap.Enabled = false;
    REQUIRE(Ed::TransformGizmo::EvaluateDrag(drag, camera, scaleEnd, results));
    REQUIRE(results.front().Scale.x == Catch::Approx(1.425f).margin(0.01f));
    REQUIRE(Ed::TransformGizmo::BeginDrag(scene, std::vector<Entity>{first, second}, frame,
        Ed::GizmoTool::Scale, Ed::GizmoSpace::Local, Ed::GizmoHandle::Center, camera, center, drag));
    drag.Snap = {true, 1.0f, 15.0f, 0.25f};
    REQUIRE(Ed::TransformGizmo::EvaluateDrag(drag, camera, scaleEnd, results));
    REQUIRE(results.size() == 2);
    for (const Transform& result : results)
        REQUIRE(result.Scale.x == Catch::Approx(1.5f).margin(0.01f));
}

TEST_CASE("Viewport controller transforms a multi-selection with snapping and reports a single commit")
{
    using namespace Mofai;
    namespace Ed = Mofai::Editor;
    Scene scene;
    const Entity first = scene.CreateEntity("First");
    const Entity second = scene.CreateEntity("Second");
    auto& registry = scene.GetRegistry();
    registry.Get<Transform>(first).Position = {0.0f, 0.0f, 0.0f};
    registry.Get<Transform>(second).Position = {2.0f, 0.0f, 0.0f};
    std::vector<Entity> selection{first, second};
    Entity primary = first;
    Ed::ViewportController controller;
    controller.GetCamera().SetViewportSize(800, 600);
    controller.SetSnapSettings({true, 1.0f, 15.0f, 0.25f});
    REQUIRE(controller.IsSnapEnabled());

    Ed::GizmoFrame frame;
    REQUIRE(Ed::TransformGizmo::MakeFrame(scene, selection, controller.GetCamera(), Ed::GizmoSpace::World, frame));
    const auto start = ProjectPoint(controller.GetCamera(), frame.Pivot + Math::Vector3{1.0f, 0.0f, 0.0f} * frame.Size * 0.7f);
    const auto end = ProjectPoint(controller.GetCamera(), frame.Pivot + Math::Vector3{1.0f, 0.0f, 0.0f} * frame.Size * 4.0f);
    const auto makeInput = [](const Math::Vector2& pointer) {
        Ed::ViewportInput input;
        input.Valid = input.Hovered = input.WindowFocused = true;
        input.ViewportWidth = 800.0f;
        input.ViewportHeight = 600.0f;
        input.PointerPosition = pointer;
        return input;
    };
    controller.Update(makeInput(start), &scene, &selection, &primary);
    REQUIRE(controller.GetHoveredHandle() == Ed::GizmoHandle::X);
    auto press = makeInput(start);
    press.Left = {true, true, false};
    controller.Update(press, &scene, &selection, &primary);
    REQUIRE(controller.GetInteractionState() == Ed::ViewportInteractionState::GizmoDragTranslate);
    auto move = makeInput(end);
    move.Left.Down = true;
    controller.Update(move, &scene, &selection, &primary);
    const float firstMoved = registry.Get<Transform>(first).Position.x;
    const float secondMoved = registry.Get<Transform>(second).Position.x;
    REQUIRE(firstMoved > 0.0f);
    REQUIRE(firstMoved == Catch::Approx(std::round(firstMoved)).margin(1e-4f));
    REQUIRE(secondMoved - 2.0f == Catch::Approx(firstMoved).margin(1e-4f));
    REQUIRE_FALSE(controller.ConsumeGizmoCommit());
    auto release = makeInput(end);
    release.Hovered = false;
    release.Left.Released = true;
    controller.Update(release, &scene, &selection, &primary);
    REQUIRE_FALSE(controller.IsInteracting());
    REQUIRE(controller.ConsumeGizmoCommit());
    REQUIRE_FALSE(controller.ConsumeGizmoCommit());

    // A cancelled drag restores every snapshot and never reports a commit.
    const float beforeFirst = registry.Get<Transform>(first).Position.x;
    const float beforeSecond = registry.Get<Transform>(second).Position.x;
    REQUIRE(Ed::TransformGizmo::MakeFrame(scene, selection, controller.GetCamera(), Ed::GizmoSpace::World, frame));
    const auto restart = ProjectPoint(controller.GetCamera(), frame.Pivot + Math::Vector3{1.0f, 0.0f, 0.0f} * frame.Size * 0.7f);
    const auto dragEnd = ProjectPoint(controller.GetCamera(), frame.Pivot + Math::Vector3{1.0f, 0.0f, 0.0f} * frame.Size * 4.0f);
    auto hoverAgain = makeInput(restart);
    controller.Update(hoverAgain, &scene, &selection, &primary);
    REQUIRE(controller.GetHoveredHandle() == Ed::GizmoHandle::X);
    auto pressAgain = makeInput(restart);
    pressAgain.Left = {true, true, false};
    controller.Update(pressAgain, &scene, &selection, &primary);
    auto moveAgain = makeInput(dragEnd);
    moveAgain.Left.Down = true;
    controller.Update(moveAgain, &scene, &selection, &primary);
    REQUIRE(registry.Get<Transform>(first).Position.x != beforeFirst);
    auto escape = makeInput(dragEnd);
    escape.Escape.Pressed = true;
    controller.Update(escape, &scene, &selection, &primary);
    REQUIRE(controller.WasEscapeConsumed());
    REQUIRE(registry.Get<Transform>(first).Position.x == Catch::Approx(beforeFirst));
    REQUIRE(registry.Get<Transform>(second).Position.x == Catch::Approx(beforeSecond));
    REQUIRE_FALSE(controller.ConsumeGizmoCommit());
}

TEST_CASE("Renamed Properties and Content Browser panels render headlessly with multi-selection")
{
    ScopedHeadlessImGui imguiContext;
    REQUIRE(imguiContext.Context != nullptr);

    Ed::InspectorPanel inspector;
    Ed::AssetsBrowserPanel browser;
    Ed::SceneHierarchyPanel hierarchy;
    REQUIRE(std::string{inspector.GetName()} == "Inspector");
    REQUIRE(std::string{browser.GetName()} == "Asset Browser");
    REQUIRE(std::string{hierarchy.GetName()} == "Hierarchy");

    Scene scene;
    const Entity first = scene.CreateEntity("First");
    const Entity second = scene.CreateEntity("Second");
    Entity selection = first;
    std::vector<Entity> selected{first, second};

    Ed::PanelContext context;
    context.ActiveScene = &scene;
    context.Selection = &selection;
    context.SelectedEntities = &selected;

    const auto renderFrame = [&]() {
        ImGui::NewFrame();
        hierarchy.Render(context);
        inspector.Render(context);
        ImGui::Render();
    };
    renderFrame();
    renderFrame();
    ImGuiWindow* properties = ImGui::FindWindowByName("Inspector");
    ImGuiWindow* hierarchyWindow = ImGui::FindWindowByName("Hierarchy");
    REQUIRE(properties != nullptr);
    REQUIRE(hierarchyWindow != nullptr);
    REQUIRE_FALSE(properties->Hidden);
    REQUIRE_FALSE(hierarchyWindow->Hidden);
    REQUIRE(properties->ContentSize.y > 0.0f);
    REQUIRE(hierarchyWindow->ContentSize.y > 0.0f);
}

TEST_CASE("Rigid body authoring renders in Properties and supports editor undo")
{
    ScopedHeadlessImGui imguiContext;
    REQUIRE(imguiContext.Context != nullptr);
    Mofai::RegisterRuntimeComponents();

    Ed::Editor editor;
    Scene scene;
    const Entity entity = scene.CreateEntity("Physics Body");
    editor.SetActiveScene(&scene);
    REQUIRE_FALSE(editor.IsPhysicsDebugVisible());
    editor.SetPhysicsDebugVisible(true);
    REQUIRE(editor.IsPhysicsDebugVisible());
    editor.SetPhysicsDebugVisible(false);

    Entity selection = entity;
    Ed::PanelContext context;
    context.Owner = &editor;
    context.ActiveScene = &scene;
    context.Selection = &selection;
    Ed::InspectorPanel inspector;
    const auto renderFrame = [&]() {
        ImGui::NewFrame();
        inspector.Render(context);
        ImGui::Render();
    };
    renderFrame();
    renderFrame();
    const float withoutBody = ImGui::FindWindowByName("Inspector")->ContentSize.y;
    REQUIRE(withoutBody > 0.0f);

    auto& body = scene.GetRegistry().Emplace<RigidBodyComponent>(entity);
    body.Shape = ColliderShape::Capsule;
    body.Radius = 0.4f;
    body.Height = 1.6f;
    body.Mass = 2.0f;
    body.Restitution = 0.65f;
    body.LinearDamping = 0.2f;
    body.AngularDamping = 0.3f;
    body.LinearFactor = {1.0f, 0.0f, 1.0f};
    body.AngularFactor = {0.0f, 1.0f, 0.0f};
    renderFrame();
    renderFrame();
    REQUIRE(ImGui::FindWindowByName("Inspector")->ContentSize.y > withoutBody + 20.0f);

    // Physics edits participate in editor undo/redo through scene snapshots.
    editor.NotifySceneChanged("Add Rigid Body");
    editor.ClearUndoHistory();
    const RigidBodyComponent original = body;
    body.Restitution = 0.1f;
    body.Height = 3.0f;
    editor.NotifySceneChanged("Edit Rigid Body");
    REQUIRE(editor.GetUndoLabel() == "Edit Rigid Body");
    REQUIRE(editor.Undo());
    REQUIRE(scene.GetEntities().size() == 1);
    auto& restoredRegistry = scene.GetRegistry();
    const Entity restoredEntity = scene.GetEntities().front();
    REQUIRE(restoredRegistry.Get<RigidBodyComponent>(restoredEntity) == original);
    REQUIRE(editor.Redo());
    REQUIRE(scene.GetEntities().size() == 1);
    const Entity redoneEntity = scene.GetEntities().front();
    REQUIRE(scene.GetRegistry().Get<RigidBodyComponent>(redoneEntity).Restitution ==
        Catch::Approx(0.1f));
    REQUIRE(scene.GetRegistry().Get<RigidBodyComponent>(redoneEntity).Height ==
        Catch::Approx(3.0f));
}
