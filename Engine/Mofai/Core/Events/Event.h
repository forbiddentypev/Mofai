#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace Mofai
{
    enum class KeyCode : std::uint16_t
    {
        Unknown = 0,
        A, B, C, D, E, F, G, H, I, J, K, L, M,
        N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
        Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
        Escape, Enter, Tab, Backspace, Space,
        Left, Right, Up, Down,
        Shift, Control, Alt,
        F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12
    };

    enum class MouseButton : std::uint8_t
    {
        Unknown = 0,
        Left,
        Middle,
        Right,
        Extra1,
        Extra2
    };

    // Standard gamepad layout mapped from the first connected joystick/gamepad.
    enum class GamepadButton : std::uint8_t
    {
        Unknown = 0,
        A,
        B,
        X,
        Y,
        Back,
        Guide,
        Start,
        LeftStick,
        RightStick,
        LeftShoulder,
        RightShoulder,
        DpadUp,
        DpadDown,
        DpadLeft,
        DpadRight
    };

    enum class GamepadAxis : std::uint8_t
    {
        LeftX = 0,
        LeftY,
        RightX,
        RightY,
        LeftTrigger,
        RightTrigger
    };

    enum class EventType : std::uint8_t
    {
        None = 0,
        WindowClose,
        WindowResize,
        WindowFocusLost,
        KeyPressed,
        KeyReleased,
        TextInput,
        MouseMoved,
        MouseScrolled,
        MouseButtonPressed,
        MouseButtonReleased,
        GamepadButtonPressed,
        GamepadButtonReleased,
        GamepadAxisMoved
    };

    enum class EventCategory : std::uint32_t
    {
        None = 0,
        Application = 1u << 0,
        Input = 1u << 1,
        Keyboard = 1u << 2,
        Mouse = 1u << 3,
        MouseButton = 1u << 4,
        Window = 1u << 5,
        Gamepad = 1u << 6
    };

    constexpr EventCategory operator|(EventCategory left, EventCategory right) noexcept
    {
        return static_cast<EventCategory>(static_cast<std::uint32_t>(left) |
            static_cast<std::uint32_t>(right));
    }

    class Event
    {
    public:
        virtual ~Event() = default;

        [[nodiscard]] virtual EventType GetEventType() const noexcept = 0;
        [[nodiscard]] virtual std::string_view GetName() const noexcept = 0;
        [[nodiscard]] virtual EventCategory GetCategoryFlags() const noexcept = 0;

        [[nodiscard]] bool IsInCategory(EventCategory category) const noexcept;

        bool Handled = false;
    };

    class WindowCloseEvent final : public Event
    {
    public:
        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::WindowClose; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "WindowClose"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Application | EventCategory::Window;
        }
    };

    class WindowResizeEvent final : public Event
    {
    public:
        WindowResizeEvent(std::uint32_t width, std::uint32_t height) noexcept
            : m_Width(width), m_Height(height) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::WindowResize; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "WindowResize"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Application | EventCategory::Window;
        }
        [[nodiscard]] std::uint32_t GetWidth() const noexcept { return m_Width; }
        [[nodiscard]] std::uint32_t GetHeight() const noexcept { return m_Height; }

    private:
        std::uint32_t m_Width;
        std::uint32_t m_Height;
    };

    class WindowFocusLostEvent final : public Event
    {
    public:
        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::WindowFocusLost; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "WindowFocusLost"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Application | EventCategory::Window;
        }
    };

    class KeyPressedEvent final : public Event
    {
    public:
        explicit KeyPressedEvent(KeyCode keyCode, bool isRepeat = false) noexcept
            : m_KeyCode(keyCode), m_IsRepeat(isRepeat) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::KeyPressed; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "KeyPressed"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Keyboard;
        }
        [[nodiscard]] KeyCode GetKeyCode() const noexcept { return m_KeyCode; }
        [[nodiscard]] bool IsRepeat() const noexcept { return m_IsRepeat; }

    private:
        KeyCode m_KeyCode;
        bool m_IsRepeat;
    };

    class KeyReleasedEvent final : public Event
    {
    public:
        explicit KeyReleasedEvent(KeyCode keyCode) noexcept : m_KeyCode(keyCode) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::KeyReleased; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "KeyReleased"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Keyboard;
        }
        [[nodiscard]] KeyCode GetKeyCode() const noexcept { return m_KeyCode; }

    private:
        KeyCode m_KeyCode;
    };

    class TextInputEvent final : public Event
    {
    public:
        explicit TextInputEvent(std::string text)
            : m_Text(std::move(text)) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::TextInput; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "TextInput"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Keyboard;
        }
        [[nodiscard]] std::string_view GetText() const noexcept { return m_Text; }

    private:
        std::string m_Text;
    };

    class MouseMovedEvent final : public Event
    {
    public:
        MouseMovedEvent(float x, float y) noexcept : m_X(x), m_Y(y) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::MouseMoved; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "MouseMoved"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Mouse;
        }
        [[nodiscard]] float GetX() const noexcept { return m_X; }
        [[nodiscard]] float GetY() const noexcept { return m_Y; }

    private:
        float m_X;
        float m_Y;
    };

    class MouseScrolledEvent final : public Event
    {
    public:
        MouseScrolledEvent(float xOffset, float yOffset) noexcept
            : m_XOffset(xOffset), m_YOffset(yOffset) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::MouseScrolled; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "MouseScrolled"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Mouse;
        }
        [[nodiscard]] float GetXOffset() const noexcept { return m_XOffset; }
        [[nodiscard]] float GetYOffset() const noexcept { return m_YOffset; }

    private:
        float m_XOffset;
        float m_YOffset;
    };

    class MouseButtonPressedEvent final : public Event
    {
    public:
        MouseButtonPressedEvent(MouseButton button, float x, float y) noexcept
            : m_Button(button), m_X(x), m_Y(y) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::MouseButtonPressed; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "MouseButtonPressed"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Mouse | EventCategory::MouseButton;
        }
        [[nodiscard]] MouseButton GetButton() const noexcept { return m_Button; }
        [[nodiscard]] float GetX() const noexcept { return m_X; }
        [[nodiscard]] float GetY() const noexcept { return m_Y; }

    private:
        MouseButton m_Button;
        float m_X;
        float m_Y;
    };

    class MouseButtonReleasedEvent final : public Event
    {
    public:
        MouseButtonReleasedEvent(MouseButton button, float x, float y) noexcept
            : m_Button(button), m_X(x), m_Y(y) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::MouseButtonReleased; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "MouseButtonReleased"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Mouse | EventCategory::MouseButton;
        }
        [[nodiscard]] MouseButton GetButton() const noexcept { return m_Button; }
        [[nodiscard]] float GetX() const noexcept { return m_X; }
        [[nodiscard]] float GetY() const noexcept { return m_Y; }

    private:
        MouseButton m_Button;
        float m_X;
        float m_Y;
    };

    class GamepadButtonPressedEvent final : public Event
    {
    public:
        explicit GamepadButtonPressedEvent(GamepadButton button) noexcept : m_Button(button) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept
        {
            return EventType::GamepadButtonPressed;
        }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override
        {
            return "GamepadButtonPressed";
        }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Gamepad;
        }
        [[nodiscard]] GamepadButton GetButton() const noexcept { return m_Button; }

    private:
        GamepadButton m_Button;
    };

    class GamepadButtonReleasedEvent final : public Event
    {
    public:
        explicit GamepadButtonReleasedEvent(GamepadButton button) noexcept : m_Button(button) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept
        {
            return EventType::GamepadButtonReleased;
        }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override
        {
            return "GamepadButtonReleased";
        }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Gamepad;
        }
        [[nodiscard]] GamepadButton GetButton() const noexcept { return m_Button; }

    private:
        GamepadButton m_Button;
    };

    class GamepadAxisEvent final : public Event
    {
    public:
        GamepadAxisEvent(GamepadAxis axis, float value) noexcept
            : m_Axis(axis), m_Value(value) {}

        [[nodiscard]] static constexpr EventType GetStaticType() noexcept { return EventType::GamepadAxisMoved; }
        [[nodiscard]] EventType GetEventType() const noexcept override { return GetStaticType(); }
        [[nodiscard]] std::string_view GetName() const noexcept override { return "GamepadAxis"; }
        [[nodiscard]] EventCategory GetCategoryFlags() const noexcept override
        {
            return EventCategory::Input | EventCategory::Gamepad;
        }
        [[nodiscard]] GamepadAxis GetAxis() const noexcept { return m_Axis; }
        [[nodiscard]] float GetValue() const noexcept { return m_Value; }

    private:
        GamepadAxis m_Axis;
        float m_Value;
    };
}
