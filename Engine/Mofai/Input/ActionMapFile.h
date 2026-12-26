#pragma once

#include <Input/ActionMap.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace Mofai
{
    [[nodiscard]] inline std::string_view ActionValueTypeToString(ActionValueType type) noexcept
    {
        switch (type)
        {
            case ActionValueType::Bool: return "bool";
            case ActionValueType::Axis1D: return "axis1d";
            case ActionValueType::Axis2D: return "axis2d";
            case ActionValueType::Axis3D: return "axis3d";
        }
        return "bool";
    }

    [[nodiscard]] inline std::optional<ActionValueType> ParseActionValueType(std::string_view value) noexcept
    {
        if (value == "bool" || value == "boolean") return ActionValueType::Bool;
        if (value == "axis1d" || value == "axis" || value == "1d") return ActionValueType::Axis1D;
        if (value == "axis2d" || value == "vector2" || value == "2d") return ActionValueType::Axis2D;
        if (value == "axis3d" || value == "vector3" || value == "3d") return ActionValueType::Axis3D;
        return std::nullopt;
    }

    [[nodiscard]] inline std::string_view ControlSchemeToString(InputControlScheme scheme) noexcept
    {
        switch (scheme)
        {
            case InputControlScheme::Any: return "any";
            case InputControlScheme::KeyboardMouse: return "keyboard_mouse";
            case InputControlScheme::Gamepad: return "gamepad";
        }
        return "any";
    }

    [[nodiscard]] inline std::optional<InputControlScheme> ParseControlScheme(std::string_view value) noexcept
    {
        if (value == "any" || value == "all") return InputControlScheme::Any;
        if (value == "keyboard_mouse" || value == "keyboard" || value == "mouse") return InputControlScheme::KeyboardMouse;
        if (value == "gamepad" || value == "controller") return InputControlScheme::Gamepad;
        return std::nullopt;
    }

    [[nodiscard]] inline std::string_view BindingSourceToString(ActionBindingSource source) noexcept
    {
        switch (source)
        {
            case ActionBindingSource::Key: return "key";
            case ActionBindingSource::MouseButton: return "mouse_button";
            case ActionBindingSource::MouseDeltaX: return "mouse_delta_x";
            case ActionBindingSource::MouseDeltaY: return "mouse_delta_y";
            case ActionBindingSource::MouseScrollX: return "mouse_scroll_x";
            case ActionBindingSource::MouseScrollY: return "mouse_scroll_y";
            case ActionBindingSource::GamepadButton: return "gamepad_button";
            case ActionBindingSource::GamepadAxis: return "gamepad_axis";
        }
        return "key";
    }

    [[nodiscard]] inline std::optional<ActionBindingSource> ParseBindingSource(std::string_view value) noexcept
    {
        for (ActionBindingSource source : {ActionBindingSource::Key, ActionBindingSource::MouseButton,
                 ActionBindingSource::MouseDeltaX, ActionBindingSource::MouseDeltaY,
                 ActionBindingSource::MouseScrollX, ActionBindingSource::MouseScrollY,
                 ActionBindingSource::GamepadButton, ActionBindingSource::GamepadAxis})
        {
            if (value == BindingSourceToString(source))
                return source;
        }
        return std::nullopt;
    }

    [[nodiscard]] inline std::string_view KeyCodeToString(KeyCode key) noexcept
    {
        if (key >= KeyCode::A && key <= KeyCode::Z)
        {
            static constexpr const char* names[] = {
                "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m",
                "n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z"
            };
            return names[static_cast<std::size_t>(key) - static_cast<std::size_t>(KeyCode::A)];
        }
        if (key >= KeyCode::Num0 && key <= KeyCode::Num9)
        {
            static constexpr const char* names[] = {
                "num0", "num1", "num2", "num3", "num4", "num5", "num6", "num7", "num8", "num9"
            };
            return names[static_cast<std::size_t>(key) - static_cast<std::size_t>(KeyCode::Num0)];
        }
        if (key >= KeyCode::F1 && key <= KeyCode::F12)
        {
            static constexpr const char* names[] = {
                "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12"
            };
            return names[static_cast<std::size_t>(key) - static_cast<std::size_t>(KeyCode::F1)];
        }
        switch (key)
        {
            case KeyCode::Escape: return "escape";
            case KeyCode::Enter: return "enter";
            case KeyCode::Tab: return "tab";
            case KeyCode::Backspace: return "backspace";
            case KeyCode::Space: return "space";
            case KeyCode::Left: return "left";
            case KeyCode::Right: return "right";
            case KeyCode::Up: return "up";
            case KeyCode::Down: return "down";
            case KeyCode::Shift: return "shift";
            case KeyCode::Control: return "control";
            case KeyCode::Alt: return "alt";
            default: return "unknown";
        }
    }

    [[nodiscard]] inline std::optional<KeyCode> ParseKeyCode(std::string_view value) noexcept
    {
        if (value.size() == 1 && value[0] >= 'a' && value[0] <= 'z')
            return static_cast<KeyCode>(static_cast<std::uint16_t>(KeyCode::A) + (value[0] - 'a'));
        for (std::uint16_t offset = 0; offset < 26; ++offset)
        {
            const auto key = static_cast<KeyCode>(static_cast<std::uint16_t>(KeyCode::A) + offset);
            if (value == KeyCodeToString(key))
                return key;
        }
        for (std::uint16_t offset = 0; offset < 10; ++offset)
        {
            const auto key = static_cast<KeyCode>(static_cast<std::uint16_t>(KeyCode::Num0) + offset);
            if (value == KeyCodeToString(key))
                return key;
        }
        for (std::uint16_t offset = 0; offset < 12; ++offset)
        {
            const auto key = static_cast<KeyCode>(static_cast<std::uint16_t>(KeyCode::F1) + offset);
            if (value == KeyCodeToString(key))
                return key;
        }
        for (KeyCode key : {KeyCode::Escape, KeyCode::Enter, KeyCode::Tab, KeyCode::Backspace,
                 KeyCode::Space, KeyCode::Left, KeyCode::Right, KeyCode::Up, KeyCode::Down,
                 KeyCode::Shift, KeyCode::Control, KeyCode::Alt})
        {
            if (value == KeyCodeToString(key))
                return key;
        }
        return std::nullopt;
    }

    [[nodiscard]] inline std::string_view MouseButtonToString(MouseButton button) noexcept
    {
        switch (button)
        {
            case MouseButton::Left: return "left";
            case MouseButton::Middle: return "middle";
            case MouseButton::Right: return "right";
            case MouseButton::Extra1: return "extra1";
            case MouseButton::Extra2: return "extra2";
            default: return "unknown";
        }
    }

    [[nodiscard]] inline std::optional<MouseButton> ParseMouseButton(std::string_view value) noexcept
    {
        for (MouseButton button : {MouseButton::Left, MouseButton::Middle, MouseButton::Right,
                 MouseButton::Extra1, MouseButton::Extra2})
        {
            if (value == MouseButtonToString(button))
                return button;
        }
        return std::nullopt;
    }

    [[nodiscard]] inline std::string_view GamepadButtonToString(GamepadButton button) noexcept
    {
        switch (button)
        {
            case GamepadButton::A: return "a";
            case GamepadButton::B: return "b";
            case GamepadButton::X: return "x";
            case GamepadButton::Y: return "y";
            case GamepadButton::Back: return "back";
            case GamepadButton::Guide: return "guide";
            case GamepadButton::Start: return "start";
            case GamepadButton::LeftStick: return "left_stick";
            case GamepadButton::RightStick: return "right_stick";
            case GamepadButton::LeftShoulder: return "left_shoulder";
            case GamepadButton::RightShoulder: return "right_shoulder";
            case GamepadButton::DpadUp: return "dpad_up";
            case GamepadButton::DpadDown: return "dpad_down";
            case GamepadButton::DpadLeft: return "dpad_left";
            case GamepadButton::DpadRight: return "dpad_right";
            default: return "unknown";
        }
    }

    [[nodiscard]] inline std::optional<GamepadButton> ParseGamepadButton(std::string_view value) noexcept
    {
        for (GamepadButton button : {GamepadButton::A, GamepadButton::B, GamepadButton::X, GamepadButton::Y,
                 GamepadButton::Back, GamepadButton::Guide, GamepadButton::Start, GamepadButton::LeftStick,
                 GamepadButton::RightStick, GamepadButton::LeftShoulder, GamepadButton::RightShoulder,
                 GamepadButton::DpadUp, GamepadButton::DpadDown, GamepadButton::DpadLeft, GamepadButton::DpadRight})
        {
            if (value == GamepadButtonToString(button))
                return button;
        }
        return std::nullopt;
    }

    [[nodiscard]] inline std::string_view GamepadAxisToString(GamepadAxis axis) noexcept
    {
        switch (axis)
        {
            case GamepadAxis::LeftX: return "left_x";
            case GamepadAxis::LeftY: return "left_y";
            case GamepadAxis::RightX: return "right_x";
            case GamepadAxis::RightY: return "right_y";
            case GamepadAxis::LeftTrigger: return "left_trigger";
            case GamepadAxis::RightTrigger: return "right_trigger";
        }
        return "left_x";
    }

    [[nodiscard]] inline std::optional<GamepadAxis> ParseGamepadAxis(std::string_view value) noexcept
    {
        for (GamepadAxis axis : {GamepadAxis::LeftX, GamepadAxis::LeftY, GamepadAxis::RightX,
                 GamepadAxis::RightY, GamepadAxis::LeftTrigger, GamepadAxis::RightTrigger})
        {
            if (value == GamepadAxisToString(axis))
                return axis;
        }
        return std::nullopt;
    }

    namespace ActionMapFileDetail
    {
        inline std::string Trim(std::string_view value)
        {
            const auto first = value.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos)
                return {};
            const auto last = value.find_last_not_of(" \t\r\n");
            return std::string{value.substr(first, last - first + 1)};
        }

        inline std::string Lower(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            return value;
        }

        inline bool ParseFloat(std::string_view text, float& out)
        {
            std::string value{text};
            std::istringstream stream(value);
            float parsed = 0.0f;
            std::string trailing;
            if (!(stream >> parsed) || (stream >> trailing) || !std::isfinite(parsed))
                return false;
            out = parsed;
            return true;
        }

        inline bool ParseVector3(std::string value, Math::Vector3& out)
        {
            std::replace(value.begin(), value.end(), ',', ' ');
            std::istringstream stream(value);
            float components[3]{};
            for (float& component : components)
            {
                if (!(stream >> component) || !std::isfinite(component))
                    return false;
            }
            std::string trailing;
            if (stream >> trailing)
                return false;
            out = {components[0], components[1], components[2]};
            return true;
        }

        inline bool ParseBool(std::string_view text, bool& out)
        {
            const std::string value = Lower(Trim(text));
            if (value == "1" || value == "true" || value == "yes" || value == "on") { out = true; return true; }
            if (value == "0" || value == "false" || value == "no" || value == "off") { out = false; return true; }
            return false;
        }

        inline bool ParseBindingSourceValue(
            std::string_view sourceText,
            std::string_view valueText,
            ActionBinding& binding,
            std::string& error)
        {
            const std::string sourceName = Lower(Trim(sourceText));
            const std::string value = Lower(Trim(valueText));
            const auto source = ParseBindingSource(sourceName);
            if (!source)
            {
                error = "Unknown binding source '" + std::string{sourceText} + "'.";
                return false;
            }
            binding.Source = *source;
            switch (*source)
            {
                case ActionBindingSource::Key:
                {
                    const auto key = ParseKeyCode(value);
                    if (!key) { error = "Unknown key name '" + value + "'."; return false; }
                    binding.KeyValue = *key;
                    return true;
                }
                case ActionBindingSource::MouseButton:
                {
                    const auto button = ParseMouseButton(value);
                    if (!button) { error = "Unknown mouse button '" + value + "'."; return false; }
                    binding.MouseButtonValue = *button;
                    return true;
                }
                case ActionBindingSource::GamepadButton:
                {
                    const auto button = ParseGamepadButton(value);
                    if (!button) { error = "Unknown gamepad button '" + value + "'."; return false; }
                    binding.GamepadButtonValue = *button;
                    return true;
                }
                case ActionBindingSource::GamepadAxis:
                {
                    const auto axis = ParseGamepadAxis(value);
                    if (!axis) { error = "Unknown gamepad axis '" + value + "'."; return false; }
                    binding.GamepadAxisValue = *axis;
                    return true;
                }
                case ActionBindingSource::MouseDeltaX:
                case ActionBindingSource::MouseDeltaY:
                case ActionBindingSource::MouseScrollX:
                case ActionBindingSource::MouseScrollY:
                    if (!value.empty() && value != "mouse" && value != "axis")
                    {
                        error = "Mouse axis bindings do not take a value; use '" + sourceName + "'.";
                        return false;
                    }
                    return true;
            }
            return false;
        }
    }

    // Parses the line-oriented .actionmap text format. The format is versioned with a leading
    // "version = 1" line and uses [action:<name>] / [binding:<action>] sections.
    inline bool ParseActionMapText(
        std::string_view contents,
        ActionMapDefinition& map,
        std::string* error = nullptr,
        std::string_view sourceName = {})
    {
        using namespace ActionMapFileDetail;
        map = {};
        bool hasVersion = false;
        bool hasName = false;
        ActionDefinition* currentAction = nullptr;
        ActionBinding* currentBinding = nullptr;
        ActionBinding* nextBinding = nullptr;
        std::string source{sourceName};
        auto fail = [&](std::size_t line, const std::string& message) {
            if (error)
                *error = source + ":" + std::to_string(line) + ": " + message;
            return false;
        };

        std::size_t lineNumber = 0;
        std::size_t start = 0;
        while (start <= contents.size())
        {
            const std::size_t end = contents.find('\n', start);
            std::string line = Trim(contents.substr(start, end == std::string_view::npos
                ? std::string_view::npos : end - start));
            ++lineNumber;
            start = end == std::string_view::npos ? contents.size() + 1 : end + 1;
            if (line.empty() || line[0] == '#' || line[0] == ';')
                continue;
            if (line.front() == '[')
            {
                if (line.back() != ']')
                    return fail(lineNumber, "Unterminated section header.");
                const std::string header = Trim(std::string_view(line).substr(1, line.size() - 2));
                const auto separator = header.find(':');
                if (separator == std::string::npos)
                    return fail(lineNumber, "Section header must be [action:<name>] or [binding:<action>].");
                const std::string kind = Lower(Trim(header.substr(0, separator)));
                const std::string name = Trim(header.substr(separator + 1));
                if (name.empty())
                    return fail(lineNumber, "Section names cannot be empty.");
                currentAction = nullptr;
                currentBinding = nullptr;
                nextBinding = nullptr;
                if (kind == "action")
                {
                    if (map.FindAction(name))
                        return fail(lineNumber, "Duplicate action '" + name + "'.");
                    ActionDefinition action;
                    action.Name = name;
                    map.Actions.push_back(std::move(action));
                    currentAction = &map.Actions.back();
                }
                else if (kind == "binding")
                {
                    ActionDefinition* action = map.FindAction(name);
                    if (!action)
                        return fail(lineNumber, "Binding section references unknown action '" + name + "'.");
                    action->Bindings.push_back({});
                    nextBinding = &action->Bindings.back();
                }
                else
                {
                    return fail(lineNumber, "Unknown section '" + kind + "'.");
                }
                continue;
            }

            const auto equals = line.find('=');
            if (equals == std::string::npos)
                return fail(lineNumber, "Expected key = value.");
            const std::string key = Lower(Trim(line.substr(0, equals)));
            const std::string value = Trim(line.substr(equals + 1));
            if (value.empty())
                return fail(lineNumber, "Empty value for key '" + key + "'.");

            if (!currentAction && !nextBinding)
            {
                if (key == "version")
                {
                    if (hasVersion)
                        return fail(lineNumber, "Duplicate version key.");
                    if (value != "1")
                        return fail(lineNumber, "Unsupported action map version '" + value + "'.");
                    hasVersion = true;
                }
                else if (key == "name")
                {
                    if (hasName)
                        return fail(lineNumber, "Duplicate name key.");
                    map.Name = value;
                    hasName = true;
                }
                else
                {
                    return fail(lineNumber, "Unknown action map property '" + key + "'.");
                }
                continue;
            }

            if (currentAction)
            {
                if (key == "type")
                {
                    const auto type = ParseActionValueType(Lower(value));
                    if (!type)
                        return fail(lineNumber, "Unknown action value type '" + value + "'.");
                    currentAction->Type = *type;
                }
                else if (key == "consume")
                {
                    bool consume = false;
                    if (!ParseBool(value, consume))
                        return fail(lineNumber, "Invalid consume value '" + value + "'.");
                    currentAction->ConsumeInput = consume;
                }
                else
                {
                    return fail(lineNumber, "Unknown action property '" + key + "'.");
                }
                continue;
            }

            // Binding section: each key edits the newest binding in that action.
            if (!nextBinding)
                return fail(lineNumber, "Binding section is missing an action.");
            if (key == "source")
            {
                currentBinding = nextBinding;
                const auto colon = value.find(':');
                if (colon == std::string::npos)
                    return fail(lineNumber, "Source must use source:value syntax (for example key:W).");
                std::string bindingError;
                if (!ParseBindingSourceValue(value.substr(0, colon), value.substr(colon + 1), *currentBinding, bindingError))
                    return fail(lineNumber, bindingError);
            }
            else if (key == "scale")
            {
                if (!ParseVector3(value, nextBinding->Scale))
                    return fail(lineNumber, "Scale must contain three finite numbers.");
            }
            else if (key == "deadzone")
            {
                if (!ParseFloat(value, nextBinding->Deadzone) ||
                    nextBinding->Deadzone < 0.0f || nextBinding->Deadzone >= 1.0f)
                    return fail(lineNumber, "Deadzone must be a finite number in [0, 1).");
            }
            else if (key == "scheme")
            {
                const auto scheme = ParseControlScheme(Lower(value));
                if (!scheme)
                    return fail(lineNumber, "Unknown control scheme '" + value + "'.");
                nextBinding->Scheme = *scheme;
            }
            else
            {
                return fail(lineNumber, "Unknown binding property '" + key + "'.");
            }
        }

        if (!hasVersion)
        {
            if (error)
                *error = source + ": Missing required 'version = 1' entry.";
            return false;
        }
        if (!hasName)
        {
            if (error)
                *error = source + ": Missing required 'name' entry.";
            return false;
        }
        for (const ActionDefinition& action : map.Actions)
        {
            for (const ActionBinding& binding : action.Bindings)
            {
                if (binding.Source == ActionBindingSource::Key && binding.KeyValue == KeyCode::Unknown)
                {
                    if (error) *error = source + ": Action '" + action.Name + "' has a binding without a key.";
                    return false;
                }
                if (binding.Source == ActionBindingSource::MouseButton &&
                    binding.MouseButtonValue == MouseButton::Unknown)
                {
                    if (error) *error = source + ": Action '" + action.Name + "' has a binding without a mouse button.";
                    return false;
                }
                if (binding.Source == ActionBindingSource::GamepadButton &&
                    binding.GamepadButtonValue == GamepadButton::Unknown)
                {
                    if (error) *error = source + ": Action '" + action.Name + "' has a binding without a gamepad button.";
                    return false;
                }
            }
        }
        std::string validationError;
        if (!map.IsValid(&validationError))
        {
            if (error) *error = source + ": " + validationError;
            return false;
        }
        if (error) error->clear();
        return true;
    }

    inline std::string SerializeActionMapText(const ActionMapDefinition& map)
    {
        std::ostringstream output;
        output << "# Mofai action map\n";
        output << "version = 1\n";
        output << "name = " << map.Name << '\n';
        output << std::setprecision(9);
        for (const ActionDefinition& action : map.Actions)
        {
            output << "\n[action:" << action.Name << "]\n";
            output << "type = " << ActionValueTypeToString(action.Type) << '\n';
            output << "consume = " << (action.ConsumeInput ? "true" : "false") << '\n';
            for (const ActionBinding& binding : action.Bindings)
            {
                output << "\n[binding:" << action.Name << "]\n";
                output << "source = " << BindingSourceToString(binding.Source) << ':';
                switch (binding.Source)
                {
                    case ActionBindingSource::Key:
                        output << KeyCodeToString(binding.KeyValue);
                        break;
                    case ActionBindingSource::MouseButton:
                        output << MouseButtonToString(binding.MouseButtonValue);
                        break;
                    case ActionBindingSource::GamepadButton:
                        output << GamepadButtonToString(binding.GamepadButtonValue);
                        break;
                    case ActionBindingSource::GamepadAxis:
                        output << GamepadAxisToString(binding.GamepadAxisValue);
                        break;
                    case ActionBindingSource::MouseDeltaX:
                    case ActionBindingSource::MouseDeltaY:
                    case ActionBindingSource::MouseScrollX:
                    case ActionBindingSource::MouseScrollY:
                        output << "axis";
                        break;
                }
                output << '\n';
                output << "scale = " << binding.Scale.x << ", " << binding.Scale.y << ", " << binding.Scale.z << '\n';
                output << "deadzone = " << binding.Deadzone << '\n';
                output << "scheme = " << ControlSchemeToString(binding.Scheme) << '\n';
            }
        }
        return output.str();
    }

    inline bool ReadActionMapFile(
        const std::filesystem::path& path,
        ActionMapDefinition& map,
        std::string* error = nullptr)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            if (error) *error = "Could not open action map file: " + path.string();
            return false;
        }
        std::ostringstream contents;
        contents << file.rdbuf();
        if (!file.good() && !file.eof())
        {
            if (error) *error = "Could not read action map file: " + path.string();
            return false;
        }
        return ParseActionMapText(contents.str(), map, error, path.string());
    }

    inline bool WriteActionMapFile(
        const std::filesystem::path& path,
        const ActionMapDefinition& map,
        std::string* error = nullptr)
    {
        std::string validationError;
        if (!map.IsValid(&validationError))
        {
            if (error) *error = validationError;
            return false;
        }
        std::error_code filesystemError;
        if (!path.parent_path().empty())
        {
            std::filesystem::create_directories(path.parent_path(), filesystemError);
            if (filesystemError)
            {
                if (error) *error = "Could not create action map directory: " + filesystemError.message();
                return false;
            }
        }
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file)
        {
            if (error) *error = "Could not write action map file: " + path.string();
            return false;
        }
        const std::string text = SerializeActionMapText(map);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        file.flush();
        if (!file.good())
        {
            if (error) *error = "Failed while writing action map file: " + path.string();
            return false;
        }
        if (error) error->clear();
        return true;
    }
}
