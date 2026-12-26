
#include "Application.h"

#include <Core/Events/EventDispatcher.h>
#include <Core/Logging/Logger.h>

#include <chrono>
#include <string>
#include <thread>
#include <utility>

namespace Mofai
{
    Application::Application(WindowProperties windowProperties)
        : m_WindowProperties(std::move(windowProperties))
    {
        Logger::Init();
        MF_CORE_INFO("Mofai Engine initialized.");
    }

    Application::~Application()
    {
        Shutdown();
    }

    bool Application::Run()
    {
        if (m_Running || m_Shutdown)
        {
            MF_CORE_ERROR("Application cannot be run in its current state.");
            return false;
        }

        std::string error;
        if (!m_Window.Create(m_WindowProperties, &error))
        {
            MF_CORE_ERROR("Failed to create application window: {}", error);
            return false;
        }

        m_Running = true;
        MF_CORE_INFO("Application started.");
        m_FrameClock.Reset();

        while (m_Running)
        {
            m_Input.BeginFrame();
            m_Window.PollEvents(m_EventQueue, [](const NativeWindowEvent& event, void* userData) {
                return static_cast<Application*>(userData)->OnNativeEvent(event);
            }, this);
            ProcessEvents();

            if (!m_Running)
                break;

            OnUpdate(m_FrameClock.Tick());
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        Shutdown();
        return true;
    }

    void Application::Close() noexcept
    {
        m_Running = false;
    }

    void Application::OnUpdate(TimeStep)
    {
    }

    void Application::OnEvent(Event&)
    {
    }

    bool Application::OnNativeEvent(const NativeWindowEvent&)
    {
        return false;
    }

    void Application::OnShutdown() noexcept
    {
    }

    void Application::ProcessEvents()
    {
        for (auto& event : m_EventQueue.Drain())
        {
            if (!event->Handled)
                m_Input.ProcessEvent(*event);
            OnEvent(*event);

            if (!m_Running)
                break;

            if (event->Handled)
                continue;

            EventDispatcher dispatcher(*event);
            dispatcher.Dispatch<WindowCloseEvent>([this](WindowCloseEvent&) {
                Close();
                return true;
            });

            if (!m_Running)
                break;
        }
    }

    void Application::Shutdown()
    {
        if (m_Shutdown)
            return;

        m_Shutdown = true;
        m_Running = false;
        OnShutdown();
        m_Window.Destroy();
        if (Logger::IsInitialized())
        {
            MF_CORE_INFO("Application shutting down.");
            Logger::Shutdown();
        }
    }
}

