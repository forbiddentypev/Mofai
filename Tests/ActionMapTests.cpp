#include <Assets/ActionMapAsset.h>
#include <Assets/AssetRegistry.h>
#include <Input/ActionMap.h>
#include <Input/ActionMapFile.h>
#include <Input/Input.h>
#include <Renderer/Renderer.h>
#include <Runtime/Runtime.h>
#include <Scene/Scene.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <string>
#include <system_error>

using namespace Mofai;

namespace
{
    ActionBinding KeyBinding(KeyCode key, Math::Vector3 scale = {1.0f, 0.0f, 0.0f},
        InputControlScheme scheme = InputControlScheme::Any)
    {
        ActionBinding binding;
        binding.Source = ActionBindingSource::Key;
        binding.KeyValue = key;
        binding.Scale = scale;
        binding.Scheme = scheme;
        return binding;
    }

    ActionBinding GamepadButtonBinding(GamepadButton button,
        Math::Vector3 scale = {1.0f, 0.0f, 0.0f},
        InputControlScheme scheme = InputControlScheme::Gamepad)
    {
        ActionBinding binding;
        binding.Source = ActionBindingSource::GamepadButton;
        binding.GamepadButtonValue = button;
        binding.Scale = scale;
        binding.Scheme = scheme;
        return binding;
    }

    ActionBinding GamepadAxisBinding(GamepadAxis axis, Math::Vector3 scale,
        float deadzone = 0.15f, InputControlScheme scheme = InputControlScheme::Gamepad)
    {
        ActionBinding binding;
        binding.Source = ActionBindingSource::GamepadAxis;
        binding.GamepadAxisValue = axis;
        binding.Scale = scale;
        binding.Deadzone = deadzone;
        binding.Scheme = scheme;
        return binding;
    }

    void PressKey(Input& input, KeyCode key)
    {
        KeyPressedEvent event(key);
        input.ProcessEvent(event);
    }

    void ReleaseKey(Input& input, KeyCode key)
    {
        KeyReleasedEvent event(key);
        input.ProcessEvent(event);
    }

    void PressGamepad(Input& input, GamepadButton button)
    {
        GamepadButtonPressedEvent event(button);
        input.ProcessEvent(event);
    }

    void ReleaseGamepad(Input& input, GamepadButton button)
    {
        GamepadButtonReleasedEvent event(button);
        input.ProcessEvent(event);
    }

    void MoveGamepadAxis(Input& input, GamepadAxis axis, float value)
    {
        GamepadAxisEvent event(axis, value);
        input.ProcessEvent(event);
    }

    void MoveMouse(Input& input, float x, float y)
    {
        MouseMovedEvent event(x, y);
        input.ProcessEvent(event);
    }

    ActionMapDefinition MakePlayerMap()
    {
        ActionMapDefinition map;
        map.Name = "Player";

        ActionDefinition move;
        move.Name = "Move";
        move.Type = ActionValueType::Axis2D;
        move.Bindings.push_back(KeyBinding(KeyCode::W, {0, 1, 0}, InputControlScheme::KeyboardMouse));
        move.Bindings.push_back(KeyBinding(KeyCode::S, {0, -1, 0}, InputControlScheme::KeyboardMouse));
        move.Bindings.push_back(KeyBinding(KeyCode::D, {1, 0, 0}, InputControlScheme::KeyboardMouse));
        move.Bindings.push_back(KeyBinding(KeyCode::A, {-1, 0, 0}, InputControlScheme::KeyboardMouse));
        move.Bindings.push_back(GamepadAxisBinding(GamepadAxis::LeftX, {1, 0, 0}, 0.2f));
        move.Bindings.push_back(GamepadAxisBinding(GamepadAxis::LeftY, {0, 1, 0}, 0.2f));
        map.Actions.push_back(move);

        ActionDefinition jump;
        jump.Name = "Jump";
        jump.Type = ActionValueType::Bool;
        jump.Bindings.push_back(KeyBinding(KeyCode::Space, {1, 0, 0}, InputControlScheme::KeyboardMouse));
        jump.Bindings.push_back(GamepadButtonBinding(GamepadButton::A));
        map.Actions.push_back(jump);

        ActionDefinition look;
        look.Name = "Look";
        look.Type = ActionValueType::Axis2D;
        ActionBinding mouseX;
        mouseX.Source = ActionBindingSource::MouseDeltaX;
        mouseX.Scale = {0.05f, 0.0f, 0.0f};
        mouseX.Deadzone = 0.0f;
        mouseX.Scheme = InputControlScheme::KeyboardMouse;
        ActionBinding mouseY;
        mouseY.Source = ActionBindingSource::MouseDeltaY;
        mouseY.Scale = {0.0f, 0.05f, 0.0f};
        mouseY.Deadzone = 0.0f;
        mouseY.Scheme = InputControlScheme::KeyboardMouse;
        look.Bindings.push_back(mouseX);
        look.Bindings.push_back(mouseY);
        map.Actions.push_back(look);

        return map;
    }

    struct ActionMapTempDir
    {
        std::filesystem::path Root = std::filesystem::temp_directory_path() /
            ("mofai-actionmap-" + AssetId::Generate().ToString());
        ActionMapTempDir() { std::filesystem::create_directories(Root); }
        ~ActionMapTempDir()
        {
            std::error_code ignored;
            std::filesystem::remove_all(Root, ignored);
        }
    };
}

TEST_CASE("Action map files round trip and reject malformed definitions")
{
    const ActionMapDefinition original = MakePlayerMap();
    const std::string text = SerializeActionMapText(original);
    REQUIRE(text.find("version = 1") != std::string::npos);
    REQUIRE(text.find("name = Player") != std::string::npos);
    REQUIRE(text.find("[action:Move]") != std::string::npos);
    REQUIRE(text.find("source = key:w") != std::string::npos);
    REQUIRE(text.find("scheme = keyboard_mouse") != std::string::npos);
    REQUIRE(text.find("source = gamepad_axis:left_x") != std::string::npos);

    ActionMapDefinition parsed;
    std::string error;
    REQUIRE(ParseActionMapText(text, parsed, &error, "Player.actionmap"));
    REQUIRE(error.empty());
    REQUIRE(parsed == original);

    ActionMapDefinition minimal;
    REQUIRE(ParseActionMapText(
        "version = 1\n"
        "name = Minimal\n"
        "[action:Jump]\n"
        "type = bool\n"
        "[binding:Jump]\n"
        "source = key:space\n",
        minimal, &error));
    REQUIRE(minimal.Name == "Minimal");
    REQUIRE(minimal.Actions.size() == 1);
    REQUIRE(minimal.Actions[0].Bindings.size() == 1);
    REQUIRE(minimal.Actions[0].Bindings[0].Scale == Math::Vector3{1, 0, 0});
    REQUIRE(minimal.Actions[0].Bindings[0].Deadzone == Catch::Approx(0.15f));
    REQUIRE(minimal.Actions[0].Bindings[0].Scheme == InputControlScheme::Any);

    auto expectFailure = [](std::string_view contents, std::string_view expectedFragment) {
        ActionMapDefinition map;
        std::string parseError;
        const bool ok = ParseActionMapText(contents, map, &parseError, "bad.actionmap");
        INFO("input: " << contents);
        REQUIRE_FALSE(ok);
        REQUIRE_FALSE(parseError.empty());
        REQUIRE(parseError.find(expectedFragment) != std::string::npos);
    };
    expectFailure("name = MissingVersion\n", "version");
    expectFailure("version = 2\nname = Future\n", "Unsupported");
    expectFailure("version = 1\n", "name");
    expectFailure("version = 1\nname = Duplicate\n[action:Jump]\n[action:Jump]\n", "Duplicate action");
    expectFailure("version = 1\nname = Orphan\n[binding:Jump]\nsource = key:space\n", "unknown action");
    expectFailure("version = 1\nname = BadSource\n[action:Jump]\n[binding:Jump]\nsource = key\n", "source:value");
    expectFailure("version = 1\nname = BadKey\n[action:Jump]\n[binding:Jump]\nsource = key:notakey\n", "Unknown key");
    expectFailure("version = 1\nname = BadType\n[action:Jump]\ntype = quaternion\n", "Unknown action value type");
    expectFailure("version = 1\nname = BadDeadzone\n[action:Jump]\n[binding:Jump]\n"
        "source = gamepad_axis:left_x\ndeadzone = 1\n", "Deadzone");
    expectFailure("version = 1\nname = BadScale\n[action:Jump]\n[binding:Jump]\n"
        "source = key:w\nscale = 1, 2\n", "Scale");
    expectFailure("version = 1\nname = BadProperty\n[action:Jump]\ncolor = red\n", "Unknown action property");
    expectFailure("version = 1\nname = BadSection\n[weapon:Sword]\n", "Unknown section");

    ActionMapTempDir temp;
    const auto file = temp.Root / "assets/actionmaps/Player.actionmap";
    REQUIRE(WriteActionMapFile(file, original, &error));
    ActionMapDefinition fromFile;
    REQUIRE(ReadActionMapFile(file, fromFile, &error));
    REQUIRE(fromFile == original);
    REQUIRE_FALSE(ReadActionMapFile(temp.Root / "missing.actionmap", fromFile, &error));
    REQUIRE_FALSE(error.empty());
}

TEST_CASE("Action map evaluation produces Bool, 1D, 2D, and 3D values")
{
    ActionMapDefinition map;
    map.Name = "Values";

    ActionDefinition move;
    move.Name = "Move";
    move.Type = ActionValueType::Axis2D;
    move.Bindings.push_back(KeyBinding(KeyCode::D, {1, 0, 0}));
    move.Bindings.push_back(KeyBinding(KeyCode::A, {-1, 0, 0}));
    move.Bindings.push_back(KeyBinding(KeyCode::W, {0, 1, 0}));
    map.Actions.push_back(move);

    ActionDefinition throttle;
    throttle.Name = "Throttle";
    throttle.Type = ActionValueType::Axis1D;
    throttle.Bindings.push_back(KeyBinding(KeyCode::E, {1, 0, 0}));
    throttle.Bindings.push_back(KeyBinding(KeyCode::Q, {-1, 0, 0}));
    map.Actions.push_back(throttle);

    ActionDefinition direction;
    direction.Name = "Direction";
    direction.Type = ActionValueType::Axis3D;
    direction.Bindings.push_back(KeyBinding(KeyCode::X, {1, 0, 0}));
    direction.Bindings.push_back(KeyBinding(KeyCode::C, {0, 1, 0}));
    direction.Bindings.push_back(KeyBinding(KeyCode::V, {0, 0, 1}));
    map.Actions.push_back(direction);

    ActionDefinition jump;
    jump.Name = "Jump";
    jump.Type = ActionValueType::Bool;
    jump.Bindings.push_back(KeyBinding(KeyCode::Space, {1, 0, 0}));
    map.Actions.push_back(jump);

    ActionMapRuntime runtime;
    REQUIRE(runtime.AddMap(map));
    REQUIRE(runtime.HasMap("Values"));
    REQUIRE(runtime.GetMap("Values") != nullptr);
    REQUIRE(runtime.GetMapNames() == std::vector<std::string>{"Values"});

    Input input;
    input.BeginFrame();
    PressKey(input, KeyCode::D);
    PressKey(input, KeyCode::W);
    PressKey(input, KeyCode::E);
    PressKey(input, KeyCode::X);
    PressKey(input, KeyCode::C);
    PressKey(input, KeyCode::Space);
    runtime.Evaluate(input);
    REQUIRE(runtime.GetActionAxis2D("Values", "Move").x == Catch::Approx(1.0f));
    REQUIRE(runtime.GetActionAxis2D("Values", "Move").y == Catch::Approx(1.0f));
    REQUIRE(runtime.GetActionAxis1D("Values", "Throttle") == Catch::Approx(1.0f));
    const Math::Vector3 directionValue = runtime.GetActionAxis3D("Values", "Direction");
    REQUIRE(directionValue.x == Catch::Approx(1.0f));
    REQUIRE(directionValue.y == Catch::Approx(1.0f));
    REQUIRE(directionValue.z == Catch::Approx(0.0f));
    REQUIRE(runtime.GetActionBool("Values", "Jump"));
    REQUIRE(runtime.IsActionTriggered("Values", "Jump"));
    REQUIRE(runtime.FindState("Values", "Jump")->GetBool());

    // Opposing bindings cancel out and action values clamp to [-1, 1].
    input.BeginFrame();
    PressKey(input, KeyCode::A);
    ReleaseKey(input, KeyCode::W);
    PressKey(input, KeyCode::Q);
    runtime.Evaluate(input);
    REQUIRE(runtime.GetActionAxis2D("Values", "Move").x == Catch::Approx(0.0f));
    REQUIRE(runtime.GetActionAxis2D("Values", "Move").y == Catch::Approx(0.0f));
    REQUIRE_FALSE(runtime.GetActionBool("Values", "Move"));
    REQUIRE(runtime.GetActionAxis1D("Values", "Throttle") == Catch::Approx(0.0f));
    REQUIRE_FALSE(runtime.IsActionTriggered("Values", "Throttle"));

    // Unknown action or map queries return zero/false.
    REQUIRE_FALSE(runtime.GetActionBool("Missing", "Jump"));
    REQUIRE(runtime.GetActionAxis1D("Values", "Missing") == Catch::Approx(0.0f));
    REQUIRE(runtime.FindState("Missing", "Jump") == nullptr);
}

TEST_CASE("Action map lifecycle reports Started, Triggered, and Completed")
{
    ActionMapDefinition map;
    map.Name = "Lifecycle";
    ActionDefinition jump;
    jump.Name = "Jump";
    jump.Type = ActionValueType::Bool;
    jump.Bindings.push_back(KeyBinding(KeyCode::Space));
    map.Actions.push_back(jump);

    ActionMapRuntime runtime;
    REQUIRE(runtime.AddMap(map));

    Input input;
    input.BeginFrame();
    PressKey(input, KeyCode::Space);
    runtime.Evaluate(input);
    REQUIRE(runtime.IsActionStarted("Lifecycle", "Jump"));
    REQUIRE(runtime.IsActionTriggered("Lifecycle", "Jump"));
    REQUIRE_FALSE(runtime.IsActionCompleted("Lifecycle", "Jump"));
    REQUIRE(runtime.GetEvents().size() == 2);
    REQUIRE(runtime.GetEvents()[0].Phase == ActionPhase::Started);
    REQUIRE(runtime.GetEvents()[0].Action == "Jump");
    REQUIRE(runtime.GetEvents()[1].Phase == ActionPhase::Triggered);
    REQUIRE(runtime.GetEvents()[1].Value.x == Catch::Approx(1.0f));

    input.BeginFrame();
    runtime.Evaluate(input);
    REQUIRE_FALSE(runtime.IsActionStarted("Lifecycle", "Jump"));
    REQUIRE(runtime.IsActionTriggered("Lifecycle", "Jump"));
    REQUIRE_FALSE(runtime.IsActionCompleted("Lifecycle", "Jump"));
    REQUIRE(runtime.GetEvents().size() == 1);
    REQUIRE(runtime.GetEvents()[0].Phase == ActionPhase::Triggered);

    input.BeginFrame();
    ReleaseKey(input, KeyCode::Space);
    runtime.Evaluate(input);
    REQUIRE_FALSE(runtime.IsActionStarted("Lifecycle", "Jump"));
    REQUIRE_FALSE(runtime.IsActionTriggered("Lifecycle", "Jump"));
    REQUIRE(runtime.IsActionCompleted("Lifecycle", "Jump"));
    REQUIRE(runtime.GetEvents().size() == 1);
    REQUIRE(runtime.GetEvents()[0].Phase == ActionPhase::Completed);
    REQUIRE(runtime.GetEvents()[0].Value.x == Catch::Approx(0.0f));

    input.BeginFrame();
    runtime.Evaluate(input);
    REQUIRE_FALSE(runtime.IsActionCompleted("Lifecycle", "Jump"));
    REQUIRE(runtime.GetEvents().empty());

    // Replacing a definition keeps evaluated state by action name.
    input.BeginFrame();
    PressKey(input, KeyCode::Space);
    runtime.Evaluate(input);
    REQUIRE(runtime.IsActionStarted("Lifecycle", "Jump"));
    ActionMapDefinition replacement = map;
    replacement.Actions[0].Name = "Jump";
    REQUIRE(runtime.AddMap(replacement, 5));
    input.BeginFrame();
    runtime.Evaluate(input);
    REQUIRE_FALSE(runtime.IsActionStarted("Lifecycle", "Jump"));
    REQUIRE(runtime.IsActionTriggered("Lifecycle", "Jump"));
    REQUIRE(runtime.RemoveMap("Lifecycle"));
    REQUIRE_FALSE(runtime.HasMap("Lifecycle"));
    REQUIRE_FALSE(runtime.RemoveMap("Lifecycle"));
}

TEST_CASE("Action maps honor deadzones, control schemes, priority, and consumption")
{
    ActionMapDefinition controls;
    controls.Name = "Controls";
    ActionDefinition jump;
    jump.Name = "Jump";
    jump.Type = ActionValueType::Bool;
    jump.Bindings.push_back(KeyBinding(KeyCode::W, {1, 0, 0}, InputControlScheme::KeyboardMouse));
    jump.Bindings.push_back(GamepadButtonBinding(GamepadButton::A));
    controls.Actions.push_back(jump);
    ActionDefinition tilt;
    tilt.Name = "Tilt";
    tilt.Type = ActionValueType::Axis1D;
    tilt.Bindings.push_back(GamepadAxisBinding(GamepadAxis::LeftX, {1, 0, 0}, 0.2f));
    controls.Actions.push_back(tilt);
    ActionDefinition look;
    look.Name = "Look";
    look.Type = ActionValueType::Axis1D;
    ActionBinding mouseX;
    mouseX.Source = ActionBindingSource::MouseDeltaX;
    mouseX.Scale = {0.05f, 0.0f, 0.0f};
    mouseX.Deadzone = 0.0f;
    mouseX.Scheme = InputControlScheme::KeyboardMouse;
    look.Bindings.push_back(mouseX);
    controls.Actions.push_back(look);

    ActionMapRuntime runtime;
    REQUIRE(runtime.AddMap(controls));
    REQUIRE(runtime.GetControlScheme() == InputControlScheme::Any);

    Input input;
    runtime.SetControlScheme(InputControlScheme::KeyboardMouse);
    input.BeginFrame();
    PressKey(input, KeyCode::W);
    PressGamepad(input, GamepadButton::A);
    MoveGamepadAxis(input, GamepadAxis::LeftX, 0.6f);
    MoveMouse(input, 100.0f, 100.0f);
    runtime.Evaluate(input);
    REQUIRE(runtime.GetActionBool("Controls", "Jump"));
    // Gamepad axis bindings are filtered out for KeyboardMouse.
    REQUIRE(runtime.GetActionAxis1D("Controls", "Tilt") == Catch::Approx(0.0f));
    REQUIRE(runtime.GetActionAxis1D("Controls", "Look") == Catch::Approx(0.0f));

    runtime.SetControlScheme(InputControlScheme::Gamepad);
    input.BeginFrame();
    ReleaseKey(input, KeyCode::W);
    MoveGamepadAxis(input, GamepadAxis::LeftX, 0.6f);
    MoveMouse(input, 120.0f, 90.0f);
    runtime.Evaluate(input);
    REQUIRE(runtime.GetActionBool("Controls", "Jump"));
    REQUIRE(runtime.GetActionAxis1D("Controls", "Tilt") == Catch::Approx(0.5f).margin(0.01f));
    REQUIRE(runtime.GetActionAxis1D("Controls", "Look") == Catch::Approx(0.0f));

    input.BeginFrame();
    MoveGamepadAxis(input, GamepadAxis::LeftX, 0.1f);
    runtime.Evaluate(input);
    REQUIRE(runtime.GetActionAxis1D("Controls", "Tilt") == Catch::Approx(0.0f));

    input.BeginFrame();
    MoveGamepadAxis(input, GamepadAxis::LeftX, 0.0f);
    ReleaseGamepad(input, GamepadButton::A);
    runtime.Evaluate(input);
    REQUIRE_FALSE(runtime.GetActionBool("Controls", "Jump"));

    // Priority and consumption: the high priority action owns the shared source.
    ActionMapDefinition low;
    low.Name = "Low";
    ActionDefinition lowAction;
    lowAction.Name = "Use";
    lowAction.Type = ActionValueType::Bool;
    lowAction.ConsumeInput = true;
    lowAction.Bindings.push_back(KeyBinding(KeyCode::Space));
    low.Actions.push_back(lowAction);
    ActionMapDefinition high;
    high.Name = "High";
    ActionDefinition highAction;
    highAction.Name = "Submit";
    highAction.Type = ActionValueType::Bool;
    highAction.ConsumeInput = true;
    highAction.Bindings.push_back(KeyBinding(KeyCode::Space));
    high.Actions.push_back(highAction);

    ActionMapRuntime layered;
    REQUIRE(layered.AddMap(low, 0));
    REQUIRE(layered.AddMap(high, 10));
    input.BeginFrame();
    PressKey(input, KeyCode::Space);
    layered.Evaluate(input);
    REQUIRE(layered.GetActionBool("High", "Submit"));
    REQUIRE(layered.WasActionConsumed("High", "Submit"));
    REQUIRE_FALSE(layered.GetActionBool("Low", "Use"));
    REQUIRE_FALSE(layered.IsActionStarted("Low", "Use"));

    REQUIRE(layered.SetMapEnabled("High", false));
    REQUIRE_FALSE(layered.IsMapEnabled("High"));
    input.BeginFrame();
    layered.Evaluate(input);
    REQUIRE_FALSE(layered.GetActionBool("High", "Submit"));
    REQUIRE(layered.GetActionBool("Low", "Use"));
    REQUIRE(layered.IsActionStarted("Low", "Use"));

    // Raising Low above High lets Low own the held source; Submit is suppressed.
    REQUIRE(layered.SetMapEnabled("High", true));
    REQUIRE(layered.SetMapPriority("Low", 20));
    input.BeginFrame();
    layered.Evaluate(input);
    REQUIRE(layered.GetActionBool("Low", "Use"));
    REQUIRE(layered.WasActionConsumed("Low", "Use"));
    REQUIRE_FALSE(layered.GetActionBool("High", "Submit"));

    // Lowering Low again restores High's ownership of the held source.
    REQUIRE(layered.SetMapPriority("Low", 5));
    input.BeginFrame();
    layered.Evaluate(input);
    REQUIRE(layered.GetActionBool("High", "Submit"));
    REQUIRE(layered.WasActionConsumed("High", "Submit"));
    REQUIRE_FALSE(layered.GetActionBool("Low", "Use"));
    REQUIRE(layered.IsActionCompleted("Low", "Use"));

    // Disabling a map while its action is active completes that action.
    input.BeginFrame();
    PressGamepad(input, GamepadButton::A);
    runtime.Evaluate(input);
    REQUIRE(runtime.GetActionBool("Controls", "Jump"));
    REQUIRE(runtime.SetMapEnabled("Controls", false));
    input.BeginFrame();
    runtime.Evaluate(input);
    REQUIRE_FALSE(runtime.GetActionBool("Controls", "Jump"));
    REQUIRE(runtime.IsActionCompleted("Controls", "Jump"));
    runtime.ClearMaps();
    REQUIRE(runtime.GetMapNames().empty());
    REQUIRE(runtime.GetEvents().empty());
}

TEST_CASE("Raw input tracks keys, mouse deltas, scroll, and gamepad buttons")
{
    Input input;
    input.BeginFrame();
    PressKey(input, KeyCode::A);
    REQUIRE(input.IsKeyDown(KeyCode::A));
    REQUIRE(input.WasKeyPressedThisFrame(KeyCode::A));

    input.BeginFrame();
    REQUIRE(input.IsKeyDown(KeyCode::A));
    REQUIRE_FALSE(input.WasKeyPressedThisFrame(KeyCode::A));
    PressKey(input, KeyCode::A);
    MoveMouse(input, 10.0f, 20.0f);
    REQUIRE(input.GetMouseDeltaX() == Catch::Approx(0.0f));
    REQUIRE(input.GetMouseDeltaY() == Catch::Approx(0.0f));

    input.BeginFrame();
    MoveMouse(input, 25.0f, 12.0f);
    REQUIRE(input.GetMouseDeltaX() == Catch::Approx(15.0f));
    REQUIRE(input.GetMouseDeltaY() == Catch::Approx(-8.0f));
    MouseScrolledEvent scroll(0.5f, -1.0f);
    input.ProcessEvent(scroll);
    REQUIRE(input.GetScrollXDelta() == Catch::Approx(0.5f));
    REQUIRE(input.GetScrollYDelta() == Catch::Approx(-1.0f));

    input.BeginFrame();
    PressGamepad(input, GamepadButton::A);
    REQUIRE(input.IsGamepadButtonDown(GamepadButton::A));
    REQUIRE(input.WasGamepadButtonPressedThisFrame(GamepadButton::A));
    input.BeginFrame();
    ReleaseGamepad(input, GamepadButton::A);
    REQUIRE_FALSE(input.IsGamepadButtonDown(GamepadButton::A));
    REQUIRE(input.WasGamepadButtonReleasedThisFrame(GamepadButton::A));

    input.BeginFrame();
    PressGamepad(input, GamepadButton::B);
    WindowFocusLostEvent focusLost;
    input.ProcessEvent(focusLost);
    REQUIRE_FALSE(input.IsGamepadButtonDown(GamepadButton::B));
    REQUIRE(input.WasGamepadButtonReleasedThisFrame(GamepadButton::B));
    REQUIRE(input.WasKeyReleasedThisFrame(KeyCode::A));
}

TEST_CASE("Action map assets are created, read, saved, and rejected safely")
{
    ActionMapTempDir temp;
    AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(temp.Root, ".mofai/assets.artdb", &error));
    REQUIRE(registry.IsInitialized());

    REQUIRE(NormalizeActionMapAssetPath("assets/actionmaps/Player") ==
        std::filesystem::path("assets/actionmaps/Player.actionmap"));
    REQUIRE(NormalizeActionMapAssetPath(" /assets/actionmaps\\Player.ACTIONMAP ") ==
        std::filesystem::path("assets/actionmaps/Player.ACTIONMAP"));
    REQUIRE(NormalizeActionMapAssetPath("../outside.actionmap").empty());
    REQUIRE(NormalizeActionMapAssetPath("assets/actionmaps/Player.txt").empty());
    REQUIRE(NormalizeActionMapAssetPath("   ").empty());

    const ActionMapDefinition definition = MakePlayerMap();
    AssetId asset;
    REQUIRE(CreateActionMapAsset(registry, "assets/actionmaps/Player", definition, asset, &error));
    INFO(error);
    REQUIRE(asset.IsValid());
    REQUIRE(std::filesystem::is_regular_file(temp.Root / "assets/actionmaps/Player.actionmap"));
    const AssetRecord* record = registry.Find(asset);
    REQUIRE(record != nullptr);
    REQUIRE(record->Type == AssetType::ActionMap);
    REQUIRE(record->RelativePath.generic_string() == "assets/actionmaps/Player.actionmap");

    ActionMapDefinition loaded;
    REQUIRE(ReadActionMapAsset(registry, asset, loaded, &error));
    REQUIRE(loaded == definition);

    // Existing files are never overwritten by create.
    AssetId duplicate;
    REQUIRE_FALSE(CreateActionMapAsset(registry, "assets/actionmaps/Player.actionmap", definition, duplicate, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(duplicate.IsValid());

    ActionMapDefinition edited = definition;
    edited.Actions[0].Bindings[0].Scale = {0, 2, 0};
    REQUIRE(SaveActionMapAsset(registry, asset, edited, &error));
    REQUIRE(ReadActionMapAsset(registry, asset, loaded, &error));
    REQUIRE(loaded == edited);

    ActionMapDefinition invalid;
    invalid.Name = "";
    REQUIRE_FALSE(SaveActionMapAsset(registry, asset, invalid, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(ReadActionMapAsset(registry, asset, loaded, &error));
    REQUIRE(loaded == edited);

    REQUIRE_FALSE(ReadActionMapAsset(registry, AssetId::Generate(), loaded, &error));
    REQUIRE_FALSE(CreateActionMapAsset(registry, "assets/actionmaps/bad.txt", definition, asset, &error));
}

TEST_CASE("Scene runtime connects action maps, character controller, physics, and transforms")
{
    ActionMapTempDir temp;
    AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(temp.Root, ".mofai/assets.artdb", &error));

    ActionMapDefinition definition = MakePlayerMap();
    AssetId mapAsset;
    REQUIRE(CreateActionMapAsset(registry, "assets/actionmaps/Player.actionmap", definition, mapAsset, &error));

    Scene scene;
    auto& sceneRegistry = scene.GetRegistry();
    const Entity floor = scene.CreateEntity("Floor");
    sceneRegistry.Get<Transform>(floor).Position = {0, -0.5f, 0};
    auto& floorBody = sceneRegistry.Emplace<RigidBodyComponent>(floor);
    floorBody.Shape = ColliderShape::Box;
    floorBody.HalfExtents = {10, 0.5f, 10};
    floorBody.Mass = 0.0f;

    const Entity player = scene.CreateEntity("Player");
    sceneRegistry.Get<Transform>(player).Position = {0, 1.0f, 0};
    auto& character = sceneRegistry.Emplace<CharacterControllerComponent>(player);
    character.Radius = 0.3f;
    character.Height = 1.0f;
    character.StepHeight = 0.3f;

    Renderer renderer;
    SceneRuntime runtime;
    RuntimeOptions options;
    options.Audio = false;
    REQUIRE(runtime.Initialize(scene, renderer, registry, temp.Root, options, &error));
    INFO(error);
    REQUIRE(runtime.AddActionMapFromAsset(mapAsset, 0, true, &error));
    REQUIRE(runtime.GetActionMaps().HasMap("Player"));
    // SceneRuntime syncs physics during Initialize so gameplay can move before the
    // first fixed step.
    CharacterMoveResult initialMove;
    REQUIRE(runtime.GetCharacterController().Move(player, {0, -0.5f, 0}, &initialMove, &error));
    REQUIRE(initialMove.Collided);
    REQUIRE(initialMove.Grounded);
    REQUIRE(sceneRegistry.Get<Transform>(player).Position.y == Catch::Approx(0.82f).margin(0.04f));
    REQUIRE(runtime.StepFixed(1.0f / 60.0f, &error));

    Input input;
    input.BeginFrame();
    PressKey(input, KeyCode::D);
    runtime.EvaluateActionMaps(input);
    REQUIRE(runtime.GetActionMaps().GetActionAxis2D("Player", "Move").x == Catch::Approx(1.0f));
    REQUIRE(runtime.GetActionMaps().GetActionAxis2D("Player", "Move").y == Catch::Approx(0.0f));

    CharacterMoveResult result;
    const float beforeX = sceneRegistry.Get<Transform>(player).Position.x;
    const Math::Vector2 move = runtime.GetActionMaps().GetActionAxis2D("Player", "Move");
    REQUIRE(runtime.GetCharacterController().Move(player, {move.x * 0.25f, 0, 0}, &result, &error));
    REQUIRE(result.Grounded);
    REQUIRE(sceneRegistry.Get<Transform>(player).Position.x == Catch::Approx(beforeX + 0.25f).margin(0.02f));
    REQUIRE(runtime.StepFixed(1.0f / 60.0f, &error));

    REQUIRE_FALSE(runtime.AddActionMapFromAsset(AssetId::Generate(), 0, true, &error));
    runtime.Shutdown();
}
