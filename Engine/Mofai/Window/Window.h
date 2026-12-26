#pragma once

#include <Core/Events/EventQueue.h>

#include <cstdint>
#include <memory>
#include <string>

namespace Mofai
{
    struct NativeWindowEvent
    {
        // Opaque SDL event pointer, valid only while the native event callback runs.
        const void* Data = nullptr;
    };

    using NativeWindowEventCallback = bool (*)(const NativeWindowEvent&, void* userData);

    struct WindowProperties
    {
        std::string Title = "Mofai";
        std::uint32_t Width = 1280;
        std::uint32_t Height = 720;
        bool Resizable = true;
        bool OpenGL = false;
    };

    class Window
    {
    public:
        Window();
        ~Window();

        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        Window(Window&& other) noexcept;
        Window& operator=(Window&& other) noexcept;

        [[nodiscard]] bool Create(const WindowProperties& properties, std::string* error = nullptr);
        void Destroy() noexcept;
        [[nodiscard]] bool IsOpen() const noexcept;
        [[nodiscard]] bool StartTextInput();
        void StopTextInput() noexcept;
        // Opaque SDL window handle for backend interop; ownership stays with Window.
        [[nodiscard]] void* GetNativeHandle() noexcept;

        // Poll once per frame; events from SDL are placed in the shared engine queue.
        void PollEvents(
            EventQueue& eventQueue,
            NativeWindowEventCallback nativeEventCallback = nullptr,
            void* userData = nullptr);

    private:
        struct Impl;
        std::unique_ptr<Impl> m_Impl;
    };
}
