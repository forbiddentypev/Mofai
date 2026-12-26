#pragma once

#include <Input/ActionMap.h>
#include <Physics/Physics.h>
#include <Particles/Particles.h>
#include <Navigation/Navigation.h>
#include <Renderer/Renderer.h>
#include <Resources/Resources.h>
#include <Scene/Scene.h>
#include <Scripting/Script.h>

#include <filesystem>
#include <memory>
#include <string>

namespace Mofai
{
    struct RuntimeOptions
    {
        float FixedSeconds = 1.0f / 60.0f;
        bool Audio = true;
        bool RequireAudio = false;
        bool UI = false;
        bool Scripts = true;
    };

    // Owns runtime bindings and services for a borrowed scene and renderer.
    class SceneRuntime
    {
    public:
        SceneRuntime();
        ~SceneRuntime();
        SceneRuntime(const SceneRuntime&) = delete;
        SceneRuntime& operator=(const SceneRuntime&) = delete;
        bool Initialize(Scene& scene, Renderer& renderer, AssetRegistry& assets,
            const std::filesystem::path& root, RuntimeOptions options, std::string* error = nullptr);
        void Shutdown() noexcept;
        bool StepFixed(float seconds, std::string* error = nullptr);
        bool Update(float seconds, std::string* error = nullptr);
        void SetPaused(bool paused);
        void Draw(int width, int height);
        // Evaluates the runtime action maps from this frame's low-level Input.
        void EvaluateActionMaps(const Input& input);
        // Loads a registered .actionmap asset into the runtime action maps.
        bool AddActionMapFromAsset(
            const AssetId& actionMapAsset,
            int priority = 0,
            bool enabled = true,
            std::string* error = nullptr);
        [[nodiscard]] ActionMapRuntime& GetActionMaps() noexcept;
        [[nodiscard]] const ActionMapRuntime& GetActionMaps() const noexcept;
        [[nodiscard]] CharacterController& GetCharacterController() noexcept;
        [[nodiscard]] const CharacterController& GetCharacterController() const noexcept;
        [[nodiscard]] PhysicsWorld& GetPhysics() noexcept;
        [[nodiscard]] ParticleSystem& GetParticles() noexcept;
        [[nodiscard]] NavigationGrid& GetNavigation() noexcept;
        [[nodiscard]] ResourceManager& GetResources() noexcept;
        [[nodiscard]] ScriptRuntime& GetScripts() noexcept;
        [[nodiscard]] const ScriptRuntime& GetScripts() const noexcept;
    private:
        bool SyncRenderables(std::string& error);
        void ClearBindings() noexcept;
        struct Impl;
        std::unique_ptr<Impl> m_Impl;
    };
}
