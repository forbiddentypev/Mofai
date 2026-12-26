#pragma once

#include <Core/Events/Event.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Mofai
{
    class Input
    {
    public:
        void BeginFrame();
        void ProcessEvent(Event& event);

        [[nodiscard]] bool IsKeyDown(KeyCode keyCode) const noexcept;
        [[nodiscard]] bool WasKeyPressedThisFrame(KeyCode keyCode) const noexcept;
        [[nodiscard]] bool WasKeyReleasedThisFrame(KeyCode keyCode) const noexcept;
        [[nodiscard]] bool IsMouseButtonDown(MouseButton button) const noexcept;
        [[nodiscard]] bool WasMouseButtonPressedThisFrame(MouseButton button) const noexcept;
        [[nodiscard]] bool WasMouseButtonReleasedThisFrame(MouseButton button) const noexcept;
        [[nodiscard]] bool WasGamepadButtonPressedThisFrame(GamepadButton button) const noexcept;
        [[nodiscard]] bool WasGamepadButtonReleasedThisFrame(GamepadButton button) const noexcept;
        [[nodiscard]] bool IsGamepadButtonDown(GamepadButton button) const noexcept;
        [[nodiscard]] float GetGamepadAxis(GamepadAxis axis) const noexcept;
        [[nodiscard]] float GetMouseX() const noexcept { return m_MouseX; }
        [[nodiscard]] float GetMouseY() const noexcept { return m_MouseY; }
        [[nodiscard]] float GetMouseDeltaX() const noexcept { return m_MouseDeltaX; }
        [[nodiscard]] float GetMouseDeltaY() const noexcept { return m_MouseDeltaY; }
        [[nodiscard]] float GetScrollXDelta() const noexcept { return m_ScrollXDelta; }
        [[nodiscard]] float GetScrollYDelta() const noexcept { return m_ScrollYDelta; }
        [[nodiscard]] const std::string& GetTextInput() const noexcept { return m_TextInput; }

    private:
        std::unordered_set<KeyCode> m_PressedKeys;
        std::unordered_set<KeyCode> m_KeysPressedThisFrame;
        std::unordered_set<KeyCode> m_KeysReleasedThisFrame;
        std::unordered_set<MouseButton> m_PressedMouseButtons;
        std::unordered_set<MouseButton> m_MouseButtonsPressedThisFrame;
        std::unordered_set<MouseButton> m_MouseButtonsReleasedThisFrame;
        std::unordered_set<GamepadButton> m_PressedGamepadButtons;
        std::unordered_set<GamepadButton> m_GamepadButtonsPressedThisFrame;
        std::unordered_set<GamepadButton> m_GamepadButtonsReleasedThisFrame;
        std::array<float, 6> m_GamepadAxes{};
        float m_MouseX = 0.0f;
        float m_MouseY = 0.0f;
        float m_MouseDeltaX = 0.0f;
        float m_MouseDeltaY = 0.0f;
        float m_ScrollXDelta = 0.0f;
        float m_ScrollYDelta = 0.0f;
        bool m_HasMousePosition = false;
        std::string m_TextInput;
    };

    class InputMapping
    {
    public:
        void BindKey(std::string actionName, KeyCode keyCode)
        {
            ValidateBinding(actionName, keyCode != KeyCode::Unknown);
            auto& keys = m_Actions[std::move(actionName)].Keys;
            if (std::find(keys.begin(), keys.end(), keyCode) == keys.end())
                keys.push_back(keyCode);
        }

        void BindMouseButton(std::string actionName, MouseButton button)
        {
            ValidateBinding(actionName, button != MouseButton::Unknown);
            auto& buttons = m_Actions[std::move(actionName)].MouseButtons;
            if (std::find(buttons.begin(), buttons.end(), button) == buttons.end())
                buttons.push_back(button);
        }

        void ClearAction(std::string_view actionName)
        {
            if (const auto iterator = m_Actions.find(actionName); iterator != m_Actions.end())
                m_Actions.erase(iterator);
        }

        void Clear() noexcept { m_Actions.clear(); }

        [[nodiscard]] bool IsActionDown(const Input& input, std::string_view actionName) const noexcept
        {
            return Matches(input, actionName, Query::Down);
        }

        [[nodiscard]] bool WasActionPressedThisFrame(const Input& input, std::string_view actionName) const noexcept
        {
            return Matches(input, actionName, Query::Pressed);
        }

        [[nodiscard]] bool WasActionReleasedThisFrame(const Input& input, std::string_view actionName) const noexcept
        {
            return Matches(input, actionName, Query::Released);
        }

    private:
        struct TransparentStringHash
        {
            using is_transparent = void;

            [[nodiscard]] std::size_t operator()(std::string_view value) const noexcept
            {
                return std::hash<std::string_view>{}(value);
            }
        };

        struct Bindings
        {
            std::vector<KeyCode> Keys;
            std::vector<MouseButton> MouseButtons;
        };

        enum class Query
        {
            Down,
            Pressed,
            Released
        };

        static void ValidateBinding(const std::string& actionName, bool validCode)
        {
            if (actionName.empty())
                throw std::invalid_argument("Input action names cannot be empty.");
            if (!validCode)
                throw std::invalid_argument("Unknown keys and mouse buttons cannot be bound.");
        }

        [[nodiscard]] bool Matches(
            const Input& input,
            std::string_view actionName,
            Query query) const noexcept
        {
            const auto iterator = m_Actions.find(actionName);
            if (iterator == m_Actions.end())
                return false;

            for (const auto key : iterator->second.Keys)
            {
                const bool matches = query == Query::Down
                    ? input.IsKeyDown(key)
                    : query == Query::Pressed
                        ? input.WasKeyPressedThisFrame(key)
                        : input.WasKeyReleasedThisFrame(key);
                if (matches)
                    return true;
            }

            for (const auto button : iterator->second.MouseButtons)
            {
                const bool matches = query == Query::Down
                    ? input.IsMouseButtonDown(button)
                    : query == Query::Pressed
                        ? input.WasMouseButtonPressedThisFrame(button)
                        : input.WasMouseButtonReleasedThisFrame(button);
                if (matches)
                    return true;
            }
            return false;
        }

        std::unordered_map<std::string, Bindings, TransparentStringHash, std::equal_to<>> m_Actions;
    };
}
