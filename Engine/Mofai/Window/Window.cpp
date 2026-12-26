#include "Window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <limits>
#include <map>
#include <utility>

namespace Mofai
{
    namespace
    {
        KeyCode TranslateKey(SDL_Keycode key) noexcept
        {
            if ((key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z'))
            {
                const auto letter = key >= 'a' ? key - 'a' : key - 'A';
                return static_cast<KeyCode>(static_cast<std::uint16_t>(KeyCode::A) + letter);
            }

            if (key >= '0' && key <= '9')
            {
                return static_cast<KeyCode>(static_cast<std::uint16_t>(KeyCode::Num0) + (key - '0'));
            }

            if (key >= SDLK_F1 && key <= SDLK_F12)
            {
                return static_cast<KeyCode>(static_cast<std::uint16_t>(KeyCode::F1) + (key - SDLK_F1));
            }

            switch (key)
            {
                case SDLK_ESCAPE: return KeyCode::Escape;
                case SDLK_RETURN:
                case SDLK_KP_ENTER: return KeyCode::Enter;
                case SDLK_TAB: return KeyCode::Tab;
                case SDLK_BACKSPACE: return KeyCode::Backspace;
                case SDLK_SPACE: return KeyCode::Space;
                case SDLK_LEFT: return KeyCode::Left;
                case SDLK_RIGHT: return KeyCode::Right;
                case SDLK_UP: return KeyCode::Up;
                case SDLK_DOWN: return KeyCode::Down;
                case SDLK_LSHIFT:
                case SDLK_RSHIFT: return KeyCode::Shift;
                case SDLK_LCTRL:
                case SDLK_RCTRL: return KeyCode::Control;
                case SDLK_LALT:
                case SDLK_RALT: return KeyCode::Alt;
                default: return KeyCode::Unknown;
            }
        }

        MouseButton TranslateMouseButton(std::uint8_t button) noexcept
        {
            switch (button)
            {
                case SDL_BUTTON_LEFT: return MouseButton::Left;
                case SDL_BUTTON_MIDDLE: return MouseButton::Middle;
                case SDL_BUTTON_RIGHT: return MouseButton::Right;
                case SDL_BUTTON_X1: return MouseButton::Extra1;
                case SDL_BUTTON_X2: return MouseButton::Extra2;
                default: return MouseButton::Unknown;
            }
        }

        GamepadButton TranslateGamepadButton(std::uint8_t button) noexcept
        {
            switch (button)
            {
                case SDL_GAMEPAD_BUTTON_SOUTH: return GamepadButton::A;
                case SDL_GAMEPAD_BUTTON_EAST: return GamepadButton::B;
                case SDL_GAMEPAD_BUTTON_WEST: return GamepadButton::X;
                case SDL_GAMEPAD_BUTTON_NORTH: return GamepadButton::Y;
                case SDL_GAMEPAD_BUTTON_BACK: return GamepadButton::Back;
                case SDL_GAMEPAD_BUTTON_GUIDE: return GamepadButton::Guide;
                case SDL_GAMEPAD_BUTTON_START: return GamepadButton::Start;
                case SDL_GAMEPAD_BUTTON_LEFT_STICK: return GamepadButton::LeftStick;
                case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return GamepadButton::RightStick;
                case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return GamepadButton::LeftShoulder;
                case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return GamepadButton::RightShoulder;
                case SDL_GAMEPAD_BUTTON_DPAD_UP: return GamepadButton::DpadUp;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return GamepadButton::DpadDown;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return GamepadButton::DpadLeft;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return GamepadButton::DpadRight;
                default: return GamepadButton::Unknown;
            }
        }

        bool TranslateGamepadAxis(std::uint8_t axis, std::int16_t raw, GamepadAxis& outAxis, float& outValue) noexcept
        {
            switch (axis)
            {
                case SDL_GAMEPAD_AXIS_LEFTX: outAxis = GamepadAxis::LeftX; break;
                case SDL_GAMEPAD_AXIS_LEFTY: outAxis = GamepadAxis::LeftY; break;
                case SDL_GAMEPAD_AXIS_RIGHTX: outAxis = GamepadAxis::RightX; break;
                case SDL_GAMEPAD_AXIS_RIGHTY: outAxis = GamepadAxis::RightY; break;
                case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: outAxis = GamepadAxis::LeftTrigger; break;
                case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: outAxis = GamepadAxis::RightTrigger; break;
                default: return false;
            }
            if (outAxis == GamepadAxis::LeftTrigger || outAxis == GamepadAxis::RightTrigger)
                outValue = std::clamp(static_cast<float>(raw) / 32767.0f, 0.0f, 1.0f);
            else
                outValue = std::clamp(static_cast<float>(raw) / 32767.0f, -1.0f, 1.0f);
            return true;
        }
    }

    struct Window::Impl
    {
        struct GamepadState
        {
            SDL_Gamepad* Handle = nullptr;
        };
        SDL_Window* NativeWindow = nullptr;
        bool TextInputActive = false;
        bool GamepadSubsystem = false;
        // All opened gamepads feed one logical gamepad input state.
        std::map<SDL_JoystickID, GamepadState> Gamepads;

        void CloseGamepads() noexcept
        {
            for (auto& [id, state] : Gamepads)
            {
                (void)id;
                if (state.Handle)
                    SDL_CloseGamepad(state.Handle);
            }
            Gamepads.clear();
        }
    };

    Window::Window() = default;

    Window::~Window()
    {
        Destroy();
    }

    Window::Window(Window&& other) noexcept = default;

    Window& Window::operator=(Window&& other) noexcept
    {
        if (this != &other)
        {
            Destroy();
            m_Impl = std::move(other.m_Impl);
        }
        return *this;
    }

    bool Window::Create(const WindowProperties& properties, std::string* error)
    {
        if (error)
            error->clear();

        if (IsOpen())
        {
            if (error)
                *error = "Window is already open.";
            return false;
        }

        if (properties.Width == 0 || properties.Height == 0)
        {
            if (error)
                *error = "Window dimensions must be greater than zero.";
            return false;
        }

        if (properties.Width > static_cast<std::uint32_t>(std::numeric_limits<int>::max()) ||
            properties.Height > static_cast<std::uint32_t>(std::numeric_limits<int>::max()))
        {
            if (error)
                *error = "Window dimensions exceed the supported range.";
            return false;
        }

        auto implementation = std::make_unique<Impl>();

        if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
        {
            if (error)
                *error = SDL_GetError();
            return false;
        }

        // Gamepad support is optional: a machine without a joystick subsystem still runs.
        implementation->GamepadSubsystem = SDL_InitSubSystem(SDL_INIT_GAMEPAD);

        SDL_WindowFlags flags = 0;
        if (properties.Resizable)
            flags |= SDL_WINDOW_RESIZABLE;
        if (properties.OpenGL)
        {
            if (!SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3) ||
                !SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3) ||
                !SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE) ||
                !SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1) ||
                !SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24))
            {
                if (error)
                    *error = SDL_GetError();
                SDL_QuitSubSystem(SDL_INIT_VIDEO);
                return false;
            }
            flags |= SDL_WINDOW_OPENGL;
        }

        SDL_Window* nativeWindow = SDL_CreateWindow(
            properties.Title.c_str(),
            static_cast<int>(properties.Width),
            static_cast<int>(properties.Height),
            flags);

        if (!nativeWindow)
        {
            if (error)
                *error = SDL_GetError();
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
            return false;
        }

        implementation->NativeWindow = nativeWindow;
        m_Impl = std::move(implementation);
        return true;
    }

    void Window::Destroy() noexcept
    {
        if (!m_Impl)
            return;

        if (m_Impl->NativeWindow)
        {
            if (m_Impl->TextInputActive)
                SDL_StopTextInput(m_Impl->NativeWindow);
            m_Impl->CloseGamepads();
            if (m_Impl->GamepadSubsystem)
            {
                SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
                m_Impl->GamepadSubsystem = false;
            }
            SDL_DestroyWindow(m_Impl->NativeWindow);
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }

        m_Impl.reset();
    }

    bool Window::IsOpen() const noexcept
    {
        return m_Impl && m_Impl->NativeWindow;
    }

    bool Window::StartTextInput()
    {
        if (!IsOpen())
            return false;
        if (m_Impl->TextInputActive)
            return true;

        if (!SDL_StartTextInput(m_Impl->NativeWindow))
            return false;

        m_Impl->TextInputActive = true;
        return true;
    }

    void Window::StopTextInput() noexcept
    {
        if (!IsOpen() || !m_Impl->TextInputActive)
            return;

        SDL_StopTextInput(m_Impl->NativeWindow);
        m_Impl->TextInputActive = false;
    }

    void* Window::GetNativeHandle() noexcept
    {
        return IsOpen() ? static_cast<void*>(m_Impl->NativeWindow) : nullptr;
    }

    void Window::PollEvents(
        EventQueue& eventQueue,
        NativeWindowEventCallback nativeEventCallback,
        void* userData)
    {
        SDL_Event event{};
        while (SDL_PollEvent(&event))
        {
            const bool handledByNativeListener = nativeEventCallback &&
                nativeEventCallback(NativeWindowEvent{&event}, userData);
            const auto enqueueTranslatedEvent = [&eventQueue, handledByNativeListener](std::unique_ptr<Event> translatedEvent) {
                translatedEvent->Handled = handledByNativeListener;
                eventQueue.Enqueue(std::move(translatedEvent));
            };

            switch (event.type)
            {
                case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                    enqueueTranslatedEvent(std::make_unique<WindowCloseEvent>());
                    break;

                case SDL_EVENT_WINDOW_RESIZED:
                    if (event.window.data1 > 0 && event.window.data2 > 0)
                    {
                        enqueueTranslatedEvent(std::make_unique<WindowResizeEvent>(
                            static_cast<std::uint32_t>(event.window.data1),
                            static_cast<std::uint32_t>(event.window.data2)));
                    }
                    break;

                case SDL_EVENT_WINDOW_FOCUS_LOST:
                    enqueueTranslatedEvent(std::make_unique<WindowFocusLostEvent>());
                    break;

                case SDL_EVENT_KEY_DOWN:
                    enqueueTranslatedEvent(std::make_unique<KeyPressedEvent>(
                        TranslateKey(event.key.key), event.key.repeat));
                    break;

                case SDL_EVENT_KEY_UP:
                    enqueueTranslatedEvent(std::make_unique<KeyReleasedEvent>(
                        TranslateKey(event.key.key)));
                    break;

                case SDL_EVENT_TEXT_INPUT:
                    enqueueTranslatedEvent(std::make_unique<TextInputEvent>(event.text.text));
                    break;

                case SDL_EVENT_MOUSE_MOTION:
                    enqueueTranslatedEvent(std::make_unique<MouseMovedEvent>(
                        event.motion.x, event.motion.y));
                    break;

                case SDL_EVENT_MOUSE_WHEEL:
                {
                    const float direction = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
                    enqueueTranslatedEvent(std::make_unique<MouseScrolledEvent>(
                        event.wheel.x * direction, event.wheel.y * direction));
                    break;
                }

                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    enqueueTranslatedEvent(std::make_unique<MouseButtonPressedEvent>(
                        TranslateMouseButton(event.button.button), event.button.x, event.button.y));
                    break;

                case SDL_EVENT_MOUSE_BUTTON_UP:
                    enqueueTranslatedEvent(std::make_unique<MouseButtonReleasedEvent>(
                        TranslateMouseButton(event.button.button), event.button.x, event.button.y));
                    break;

                case SDL_EVENT_GAMEPAD_ADDED:
                    if (IsOpen() && m_Impl && !m_Impl->Gamepads.contains(event.gdevice.which))
                    {
                        if (SDL_Gamepad* gamepad = SDL_OpenGamepad(event.gdevice.which))
                            m_Impl->Gamepads.emplace(event.gdevice.which, Impl::GamepadState{gamepad});
                    }
                    break;

                case SDL_EVENT_GAMEPAD_REMOVED:
                    if (m_Impl)
                    {
                        const auto found = m_Impl->Gamepads.find(event.gdevice.which);
                        if (found != m_Impl->Gamepads.end())
                        {
                            if (found->second.Handle)
                                SDL_CloseGamepad(found->second.Handle);
                            m_Impl->Gamepads.erase(found);
                        }
                    }
                    break;

                case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                case SDL_EVENT_GAMEPAD_BUTTON_UP:
                    if (m_Impl && m_Impl->Gamepads.contains(event.gbutton.which))
                    {
                        const GamepadButton button = TranslateGamepadButton(event.gbutton.button);
                        if (button != GamepadButton::Unknown)
                        {
                            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
                                enqueueTranslatedEvent(std::make_unique<GamepadButtonPressedEvent>(button));
                            else
                                enqueueTranslatedEvent(std::make_unique<GamepadButtonReleasedEvent>(button));
                        }
                    }
                    break;

                case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                    if (m_Impl && m_Impl->Gamepads.contains(event.gaxis.which))
                    {
                        GamepadAxis axis = GamepadAxis::LeftX;
                        float value = 0.0f;
                        if (TranslateGamepadAxis(event.gaxis.axis, event.gaxis.value, axis, value))
                            enqueueTranslatedEvent(std::make_unique<GamepadAxisEvent>(axis, value));
                    }
                    break;

                default:
                    break;
            }
        }
    }
}
