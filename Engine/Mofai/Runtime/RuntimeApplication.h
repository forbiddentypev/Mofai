#pragma once

#include "RuntimeComponents.h"
#include "SceneRuntime.h"

#include <Animation/Animation.h>
#include <Audio/Audio.h>
#include <Core/Application/Application.h>
#include <Physics/Physics.h>
#include <Project/Project.h>
#include <Renderer/Renderer.h>
#include <Resources/ResourceManager.h>
#include <Scene/Scene.h>

#include <filesystem>
#include <memory>
#include <string>

namespace Mofai
{
    // Native games subclass this application. Runtime services are available during the hooks.
    class RuntimeApplication : public Application
    {
    public:
        RuntimeApplication(std::filesystem::path projectFile, WindowProperties window = {.OpenGL = true}, RuntimeOptions options = {});
        ~RuntimeApplication() override;
        [[nodiscard]] bool IsSuccessful() const noexcept { return m_Success; }
        [[nodiscard]] Scene& GetScene() noexcept;
        [[nodiscard]] ResourceManager& GetResources() noexcept;
        [[nodiscard]] Renderer& GetRenderer() noexcept;
        [[nodiscard]] PhysicsWorld& GetPhysics() noexcept;
        [[nodiscard]] ActionMapRuntime& GetActionMaps() noexcept;
        [[nodiscard]] const ActionMapRuntime& GetActionMaps() const noexcept;
        [[nodiscard]] CharacterController& GetCharacterController() noexcept;
        [[nodiscard]] const CharacterController& GetCharacterController() const noexcept;
        [[nodiscard]] bool AddActionMapFromAsset(
            const AssetId& actionMapAsset,
            int priority = 0,
            bool enabled = true,
            std::string* error = nullptr);
        [[nodiscard]] const Project* GetProject() const noexcept;
        bool LoadScene(const std::filesystem::path& relativePath, std::string* error = nullptr);
    protected:
        virtual bool OnGameStart(std::string& error) { (void)error; return true; }
        virtual void OnGameUpdate(float seconds) { (void)seconds; }
        virtual void OnGameFixedUpdate(float seconds) { (void)seconds; }
        virtual void OnCollision(const CollisionEvent& event) { (void)event; }
        virtual void OnGameUI() {}
        virtual void OnGameStop() noexcept {}
    private:
        void OnUpdate(TimeStep delta) final;
        void OnShutdown() noexcept final;
        bool Initialize(std::string& error);
        void Fail(const std::string& error);
        struct Impl;
        std::unique_ptr<Impl> m_Impl;
        bool m_Success = true;
    };
}
