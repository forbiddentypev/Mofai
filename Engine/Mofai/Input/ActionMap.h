#pragma once

#include <Core/Events/Event.h>
#include <Math/Math.h>

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai
{
    class Input;

    // Logical value type of an input action.
    enum class ActionValueType : std::uint8_t
    {
        Bool,
        Axis1D,
        Axis2D,
        Axis3D
    };

    // Input family a binding belongs to. Any applies to every scheme.
    enum class InputControlScheme : std::uint8_t
    {
        Any,
        KeyboardMouse,
        Gamepad
    };

    enum class ActionBindingSource : std::uint8_t
    {
        Key,
        MouseButton,
        MouseDeltaX,
        MouseDeltaY,
        MouseScrollX,
        MouseScrollY,
        GamepadButton,
        GamepadAxis
    };

    // One physical input mapped into an action. Scale selects the action component
    // and direction the source contributes to (for example W -> (0, 1, 0)).
    struct ActionBinding
    {
        ActionBindingSource Source = ActionBindingSource::Key;
        KeyCode KeyValue = KeyCode::Unknown;
        MouseButton MouseButtonValue = MouseButton::Unknown;
        GamepadButton GamepadButtonValue = GamepadButton::Unknown;
        GamepadAxis GamepadAxisValue = GamepadAxis::LeftX;
        Math::Vector3 Scale{1.0f, 0.0f, 0.0f};
        float Deadzone = 0.15f;
        InputControlScheme Scheme = InputControlScheme::Any;

        friend bool operator==(const ActionBinding&, const ActionBinding&) = default;
    };

    struct ActionDefinition
    {
        std::string Name;
        ActionValueType Type = ActionValueType::Bool;
        // When true, an active action consumes its bound sources from lower priority maps.
        bool ConsumeInput = false;
        std::vector<ActionBinding> Bindings;

        friend bool operator==(const ActionDefinition&, const ActionDefinition&) = default;
    };

    // Serialized definition of a named collection of actions. This is pure data shared by
    // the asset, editor and runtime; evaluated state lives in ActionMapRuntime.
    struct ActionMapDefinition
    {
        std::string Name = "NewActionMap";
        std::vector<ActionDefinition> Actions;

        [[nodiscard]] const ActionDefinition* FindAction(std::string_view name) const noexcept;
        [[nodiscard]] ActionDefinition* FindAction(std::string_view name) noexcept;
        [[nodiscard]] bool IsValid(std::string* error = nullptr) const;
        friend bool operator==(const ActionMapDefinition&, const ActionMapDefinition&) = default;
    };

    // Static value conversion helpers used by game code.
    [[nodiscard]] inline bool AsBool(const Math::Vector3& value) noexcept { return value.x != 0.0f; }
    [[nodiscard]] inline float AsAxis1D(const Math::Vector3& value) noexcept { return value.x; }
    [[nodiscard]] inline Math::Vector2 AsAxis2D(const Math::Vector3& value) noexcept { return {value.x, value.y}; }
    [[nodiscard]] inline Math::Vector3 AsAxis3D(const Math::Vector3& value) noexcept { return value; }

    enum class ActionPhase : std::uint8_t
    {
        Started,
        Triggered,
        Completed
    };

    struct ActionEvent
    {
        std::string Map;
        std::string Action;
        ActionPhase Phase = ActionPhase::Triggered;
        Math::Vector3 Value{0.0f};
    };

    // Evaluated state for one action. Kept separate from ActionDefinition.
    struct ActionState
    {
        bool Active = false;
        bool Started = false;
        bool Triggered = false;
        bool Completed = false;
        bool Consumed = false;
        Math::Vector3 Value{0.0f};

        [[nodiscard]] bool GetBool() const noexcept { return Active; }
        [[nodiscard]] float GetAxis1D() const noexcept { return Value.x; }
        [[nodiscard]] Math::Vector2 GetAxis2D() const noexcept { return {Value.x, Value.y}; }
        [[nodiscard]] Math::Vector3 GetAxis3D() const noexcept { return Value; }
    };

    // Evaluates one or more action map definitions against the frame's Input state.
    // Maps evaluate in descending priority order. Actions with ConsumeInput suppress their
    // physical sources from lower priority maps. Definitions are copied, so assets can be
    // reloaded without invalidating runtime evaluation.
    class ActionMapRuntime
    {
    public:
        ActionMapRuntime();
        ~ActionMapRuntime();
        ActionMapRuntime(const ActionMapRuntime&) = delete;
        ActionMapRuntime& operator=(const ActionMapRuntime&) = delete;
        ActionMapRuntime(ActionMapRuntime&&) noexcept;
        ActionMapRuntime& operator=(ActionMapRuntime&&) noexcept;

        // Adds or replaces a map by name and preserves its evaluated state on replacement.
        bool AddMap(ActionMapDefinition map, int priority = 0, bool enabled = true);
        bool RemoveMap(std::string_view mapName);
        void ClearMaps() noexcept;
        [[nodiscard]] bool HasMap(std::string_view mapName) const noexcept;
        [[nodiscard]] const ActionMapDefinition* GetMap(std::string_view mapName) const noexcept;
        [[nodiscard]] std::vector<std::string> GetMapNames() const;

        bool SetMapEnabled(std::string_view mapName, bool enabled);
        [[nodiscard]] bool IsMapEnabled(std::string_view mapName) const noexcept;
        bool SetMapPriority(std::string_view mapName, int priority);

        void SetControlScheme(InputControlScheme scheme) noexcept;
        [[nodiscard]] InputControlScheme GetControlScheme() const noexcept;

        // Evaluates all enabled maps from the supplied input state. Call once per frame before
        // gameplay reads action state. Begins a new evaluation and clears previous events.
        void Evaluate(const Input& input);

        [[nodiscard]] const ActionState* FindState(
            std::string_view mapName, std::string_view actionName) const noexcept;
        [[nodiscard]] bool IsActionTriggered(std::string_view mapName, std::string_view actionName) const noexcept;
        [[nodiscard]] bool IsActionStarted(std::string_view mapName, std::string_view actionName) const noexcept;
        [[nodiscard]] bool IsActionCompleted(std::string_view mapName, std::string_view actionName) const noexcept;
        [[nodiscard]] bool WasActionConsumed(std::string_view mapName, std::string_view actionName) const noexcept;
        [[nodiscard]] bool GetActionBool(std::string_view mapName, std::string_view actionName) const noexcept;
        [[nodiscard]] float GetActionAxis1D(std::string_view mapName, std::string_view actionName) const noexcept;
        [[nodiscard]] Math::Vector2 GetActionAxis2D(std::string_view mapName, std::string_view actionName) const noexcept;
        [[nodiscard]] Math::Vector3 GetActionAxis3D(std::string_view mapName, std::string_view actionName) const noexcept;

        [[nodiscard]] const std::vector<ActionEvent>& GetEvents() const noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_Impl;
    };
}
