#include "Input.h"

#include <Core/Events/EventDispatcher.h>

#include <cmath>

namespace Mofai
{
    void Input::BeginFrame()
    {
        m_KeysPressedThisFrame.clear();
        m_KeysReleasedThisFrame.clear();
        m_MouseButtonsPressedThisFrame.clear();
        m_MouseButtonsReleasedThisFrame.clear();
        m_GamepadButtonsPressedThisFrame.clear();
        m_GamepadButtonsReleasedThisFrame.clear();
        m_MouseDeltaX = 0.0f;
        m_MouseDeltaY = 0.0f;
        m_ScrollXDelta = 0.0f;
        m_ScrollYDelta = 0.0f;
        m_TextInput.clear();
    }

    void Input::ProcessEvent(Event& event)
    {
        EventDispatcher dispatcher(event);
        dispatcher.Dispatch<KeyPressedEvent>([this](KeyPressedEvent& keyEvent) {
            if (keyEvent.GetKeyCode() != KeyCode::Unknown)
            {
                if (m_PressedKeys.insert(keyEvent.GetKeyCode()).second && !keyEvent.IsRepeat())
                    m_KeysPressedThisFrame.insert(keyEvent.GetKeyCode());
            }
            return false;
        });
        dispatcher.Dispatch<KeyReleasedEvent>([this](KeyReleasedEvent& keyEvent) {
            if (m_PressedKeys.erase(keyEvent.GetKeyCode()) > 0)
                m_KeysReleasedThisFrame.insert(keyEvent.GetKeyCode());
            return false;
        });
        dispatcher.Dispatch<TextInputEvent>([this](TextInputEvent& textEvent) {
            m_TextInput += textEvent.GetText();
            return false;
        });
        dispatcher.Dispatch<MouseMovedEvent>([this](MouseMovedEvent& mouseEvent) {
            if (m_HasMousePosition)
            {
                m_MouseDeltaX += mouseEvent.GetX() - m_MouseX;
                m_MouseDeltaY += mouseEvent.GetY() - m_MouseY;
            }
            m_MouseX = mouseEvent.GetX();
            m_MouseY = mouseEvent.GetY();
            m_HasMousePosition = true;
            return false;
        });
        dispatcher.Dispatch<MouseScrolledEvent>([this](MouseScrolledEvent& mouseEvent) {
            m_ScrollXDelta += mouseEvent.GetXOffset();
            m_ScrollYDelta += mouseEvent.GetYOffset();
            return false;
        });
        dispatcher.Dispatch<MouseButtonPressedEvent>([this](MouseButtonPressedEvent& mouseEvent) {
            if (mouseEvent.GetButton() != MouseButton::Unknown)
            {
                if (m_PressedMouseButtons.insert(mouseEvent.GetButton()).second)
                    m_MouseButtonsPressedThisFrame.insert(mouseEvent.GetButton());
            }
            m_MouseX = mouseEvent.GetX();
            m_MouseY = mouseEvent.GetY();
            return false;
        });
        dispatcher.Dispatch<MouseButtonReleasedEvent>([this](MouseButtonReleasedEvent& mouseEvent) {
            if (m_PressedMouseButtons.erase(mouseEvent.GetButton()) > 0)
                m_MouseButtonsReleasedThisFrame.insert(mouseEvent.GetButton());
            m_MouseX = mouseEvent.GetX();
            m_MouseY = mouseEvent.GetY();
            return false;
        });
        dispatcher.Dispatch<GamepadButtonPressedEvent>([this](GamepadButtonPressedEvent& buttonEvent) {
            if (buttonEvent.GetButton() != GamepadButton::Unknown &&
                m_PressedGamepadButtons.insert(buttonEvent.GetButton()).second)
            {
                m_GamepadButtonsPressedThisFrame.insert(buttonEvent.GetButton());
            }
            return false;
        });
        dispatcher.Dispatch<GamepadButtonReleasedEvent>([this](GamepadButtonReleasedEvent& buttonEvent) {
            if (m_PressedGamepadButtons.erase(buttonEvent.GetButton()) > 0)
                m_GamepadButtonsReleasedThisFrame.insert(buttonEvent.GetButton());
            return false;
        });
        dispatcher.Dispatch<GamepadAxisEvent>([this](GamepadAxisEvent& axisEvent) {
            const auto index = static_cast<std::size_t>(axisEvent.GetAxis());
            if (index < m_GamepadAxes.size() && std::isfinite(axisEvent.GetValue()))
                m_GamepadAxes[index] = std::clamp(axisEvent.GetValue(), -1.0f, 1.0f);
            return false;
        });
        dispatcher.Dispatch<WindowFocusLostEvent>([this](WindowFocusLostEvent&) {
            m_KeysReleasedThisFrame.insert(m_PressedKeys.begin(), m_PressedKeys.end());
            m_MouseButtonsReleasedThisFrame.insert(
                m_PressedMouseButtons.begin(), m_PressedMouseButtons.end());
            m_GamepadButtonsReleasedThisFrame.insert(
                m_PressedGamepadButtons.begin(), m_PressedGamepadButtons.end());
            m_PressedKeys.clear();
            m_PressedMouseButtons.clear();
            m_PressedGamepadButtons.clear();
            return false;
        });
    }

    bool Input::IsKeyDown(KeyCode keyCode) const noexcept
    {
        return m_PressedKeys.contains(keyCode);
    }

    bool Input::WasKeyPressedThisFrame(KeyCode keyCode) const noexcept
    {
        return m_KeysPressedThisFrame.contains(keyCode);
    }

    bool Input::WasKeyReleasedThisFrame(KeyCode keyCode) const noexcept
    {
        return m_KeysReleasedThisFrame.contains(keyCode);
    }

    bool Input::IsMouseButtonDown(MouseButton button) const noexcept
    {
        return m_PressedMouseButtons.contains(button);
    }

    bool Input::WasMouseButtonPressedThisFrame(MouseButton button) const noexcept
    {
        return m_MouseButtonsPressedThisFrame.contains(button);
    }

    bool Input::WasMouseButtonReleasedThisFrame(MouseButton button) const noexcept
    {
        return m_MouseButtonsReleasedThisFrame.contains(button);
    }

    bool Input::WasGamepadButtonPressedThisFrame(GamepadButton button) const noexcept
    {
        return m_GamepadButtonsPressedThisFrame.contains(button);
    }

    bool Input::WasGamepadButtonReleasedThisFrame(GamepadButton button) const noexcept
    {
        return m_GamepadButtonsReleasedThisFrame.contains(button);
    }

    bool Input::IsGamepadButtonDown(GamepadButton button) const noexcept
    {
        return m_PressedGamepadButtons.contains(button);
    }

    float Input::GetGamepadAxis(GamepadAxis axis) const noexcept
    {
        const auto index = static_cast<std::size_t>(axis);
        return index < m_GamepadAxes.size() ? m_GamepadAxes[index] : 0.0f;
    }
}
