#include "RuntimeApplication.h"
#include "SceneRuntime.h"

#include <Core/Logging/Logger.h>
#include <UI/UI.h>
#include <algorithm>
#include <cmath>
#include <utility>

namespace Mofai
{
    struct RuntimeApplication::Impl
    {
        std::filesystem::path ProjectFile;
        RuntimeOptions Options;
        ProjectManager Projects;
        Scene World;
        Renderer Render;
        SceneRuntime Runtime;
        UI::ImGuiLayer UI;
        float Accumulator = 0;
        bool Initialized = false, Started = false, UIReady = false;
    };

    RuntimeApplication::RuntimeApplication(std::filesystem::path projectFile, WindowProperties window, RuntimeOptions options)
        : Application(std::move(window)), m_Impl(std::make_unique<Impl>())
    {
        m_Impl->ProjectFile = std::move(projectFile);
        m_Impl->Options = options;
    }

    RuntimeApplication::~RuntimeApplication() { Shutdown(); }
    Scene& RuntimeApplication::GetScene() noexcept { return m_Impl->World; }
    ResourceManager& RuntimeApplication::GetResources() noexcept { return m_Impl->Runtime.GetResources(); }
    Renderer& RuntimeApplication::GetRenderer() noexcept { return m_Impl->Render; }
    PhysicsWorld& RuntimeApplication::GetPhysics() noexcept { return m_Impl->Runtime.GetPhysics(); }
    ActionMapRuntime& RuntimeApplication::GetActionMaps() noexcept { return m_Impl->Runtime.GetActionMaps(); }
    const ActionMapRuntime& RuntimeApplication::GetActionMaps() const noexcept { return m_Impl->Runtime.GetActionMaps(); }
    CharacterController& RuntimeApplication::GetCharacterController() noexcept
    {
        return m_Impl->Runtime.GetCharacterController();
    }
    const CharacterController& RuntimeApplication::GetCharacterController() const noexcept
    {
        return m_Impl->Runtime.GetCharacterController();
    }
    bool RuntimeApplication::AddActionMapFromAsset(
        const AssetId& actionMapAsset, int priority, bool enabled, std::string* error)
    {
        return m_Impl->Runtime.AddActionMapFromAsset(actionMapAsset, priority, enabled, error);
    }
    const Project* RuntimeApplication::GetProject() const noexcept { return m_Impl->Projects.GetActiveProject(); }

    void RuntimeApplication::Fail(const std::string& error)
    {
        m_Success = false;
        MF_CORE_ERROR("Runtime: {}", error);
        Close();
    }

    bool RuntimeApplication::LoadScene(const std::filesystem::path& path, std::string* error)
    {
        auto& s = *m_Impl;
        auto* project = s.Projects.GetActiveProject();
        if (!project || path.empty()) { if (error) *error = "A project and scene path are required."; return false; }
        Scene replacement;
        if (!replacement.LoadFromFile(project->GetRoot() / path, error)) return false;
        s.Runtime.Shutdown();
        if (!s.World.LoadFromFile(project->GetRoot() / path, error)) return false;
        s.Accumulator = 0;
        return s.Runtime.Initialize(s.World, s.Render, project->GetAssetRegistry(), project->GetRoot(), s.Options, error);
    }

    bool RuntimeApplication::Initialize(std::string& error)
    {
        auto& s = *m_Impl;
        if (!std::isfinite(s.Options.FixedSeconds) || s.Options.FixedSeconds <= 0)
        { error = "Fixed timestep must be positive."; return false; }
        RegisterRuntimeComponents();
        if (!s.Projects.OpenProject(s.ProjectFile, &error)) return false;
        auto* project = s.Projects.GetActiveProject();
        if (!s.Render.Create(GetWindow(), &error)) return false;
        if (s.Options.UI)
        {
            if (!s.UI.Initialize(GetWindow(), {}, &error)) return false;
            s.UIReady = true;
        }
        const auto& startup = project->GetSettings().StartupScene;
        if (!startup.empty())
        {
            const std::filesystem::path startupFile = project->GetRoot() / startup;
            std::error_code filesystemError;
            if (!std::filesystem::is_regular_file(startupFile, filesystemError))
            {
                error = "Primary Scene file not found: " + startup.generic_string() +
                    ". Save a scene with Set as Primary Scene in the editor.";
                return false;
            }
            std::string sceneError;
            if (!s.World.LoadFromFile(startupFile, &sceneError))
            {
                error = "Could not load Primary Scene '" + startup.generic_string() + "': " + sceneError;
                return false;
            }
        }
        if (!s.Runtime.Initialize(s.World, s.Render, project->GetAssetRegistry(), project->GetRoot(), s.Options, &error)) return false;
        s.Initialized = true;
        if (!OnGameStart(error)) return false;
        if (!s.Runtime.GetPhysics().Sync(s.World, &error)) return false;
        s.Started = true;
        return true;
    }

    void RuntimeApplication::OnUpdate(TimeStep delta)
    {
        auto& s = *m_Impl;
        std::string error;
        if (!s.Initialized && !Initialize(error)) { Fail(error); return; }
        const float dt = std::clamp(delta.GetSeconds(), 0.0f, 0.25f);
        // Action maps observe this frame's low-level Input before gameplay hooks run, so
        // native game code can drive character controllers from the same public API.
        s.Runtime.EvaluateActionMaps(GetInput());
        OnGameUpdate(dt);
        s.Accumulator += dt;
        while (s.Accumulator >= s.Options.FixedSeconds)
        {
            OnGameFixedUpdate(s.Options.FixedSeconds);
            if (!s.Runtime.StepFixed(s.Options.FixedSeconds, &error)) { Fail(error); return; }
            for (const auto& event : s.Runtime.GetPhysics().GetCollisionEvents()) OnCollision(event);
            s.Accumulator -= s.Options.FixedSeconds;
        }
        if (!s.Runtime.Update(dt, &error)) { Fail(error); return; }
        int width = 0, height = 0;
        if (!s.Render.GetOutputSize(width, height) || width <= 0 || height <= 0) return;
        if (!s.Render.BeginFrame({0.035f,0.055f,0.09f,1})) { Fail("Could not begin frame."); return; }
        s.Runtime.Draw(width, height);
        if (s.UIReady)
        {
            if (!s.UI.BeginFrame()) { Fail("Could not begin runtime UI frame."); return; }
            OnGameUI();
            if (!s.UI.EndFrame()) { Fail("Could not end runtime UI frame."); return; }
        }
        if (!s.Render.EndFrame()) Fail("Could not present frame.");
    }

    void RuntimeApplication::OnShutdown() noexcept
    {
        if (!m_Impl) return;
        auto& s = *m_Impl;
        if (s.Started) { OnGameStop(); s.Started = false; }
        s.Runtime.Shutdown();
        s.World.Clear();
        s.UI.Shutdown();
        s.Render.Destroy();
        s.Projects.CloseProject();
        s.Initialized = false;
    }
}
