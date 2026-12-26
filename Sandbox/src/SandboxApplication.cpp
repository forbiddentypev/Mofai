#include <Mofai/Mofai.h>
#include <Runtime/Runtime.h>

#include <utility>

namespace
{
    class SandboxApplication final : public Mofai::Application
    {
    public:
        explicit SandboxApplication(std::filesystem::path startupProjectFile = {})
            : Application(Mofai::WindowProperties{
                .Title = "Mofai Sandbox",
                .Width = 1280,
                .Height = 720,
                .Resizable = true,
                .OpenGL = true
            }),
              m_StartupProjectFile(std::move(startupProjectFile))
        {
            GetInputMapping().BindKey("Exit", Mofai::KeyCode::Escape);
            m_CameraTransform.Position = {0.0f, 0.0f, 3.5f};
            m_Camera.SetPerspective(45.0f, 16.0f / 9.0f, 0.1f, 100.0f);
        }

    protected:
        bool OnNativeEvent(const Mofai::NativeWindowEvent& event) override
        {
            return m_UI.ProcessEvent(event);
        }

        void OnShutdown() noexcept override
        {
            m_Editor.ShutdownViewportRenderer(m_Renderer);
            m_UI.Shutdown();
            m_Renderer.DestroyRenderTarget(m_GameTarget);
            m_Renderer.DestroyRenderTarget(m_ViewportTarget);
            m_Renderer.Destroy();
        }

        void OnUpdate(Mofai::TimeStep deltaTime) override
        {
            m_Editor.SetInput(&GetInput());
            if (!m_Renderer.IsReady())
            {
                std::string error;
                if (!m_Renderer.Create(GetWindow(), &error))
                {
                    MF_CORE_ERROR("Failed to initialize renderer: {}", error);
                    Close();
                    return;
                }
                m_Editor.SetActiveScene(&m_Scene);
                m_Editor.SetNativeWindowHandle(GetWindow().GetNativeHandle());
                if (!m_UI.Initialize(GetWindow(), {}, &error))
                {
                    MF_CORE_ERROR("Failed to initialize UI: {}", error);
                    Close();
                    return;
                }
                if (!m_Editor.InitializeViewportRenderer(m_Renderer, &error))
                {
                    MF_CORE_ERROR("Failed to initialize viewport renderer: {}", error);
                    if (!m_Editor.IsViewportRendererInitialized())
                    {
                        Close();
                        return;
                    }
                }
                if (!m_Editor.SetLayoutFile(Mofai::Editor::Editor::GetDefaultLayoutFilePath(), &error))
                {
                    MF_CORE_ERROR("Failed to configure editor layout persistence: {}", error);
                    Close();
                    return;
                }
                if (!m_StartupProjectFile.empty())
                {
                    std::string projectError;
                    if (!m_Editor.OpenProject(m_StartupProjectFile, &projectError))
                    {
                        MF_CORE_ERROR("Failed to open project '{}': {}",
                            m_StartupProjectFile.string(), projectError);
                        m_Editor.AddConsoleMessage("Failed to open project: " + projectError);
                        m_Editor.GetOrCreateProjectHub().SetOpenProjectPath(m_StartupProjectFile);
                        m_Editor.ShowProjectHub(true);
                    }
                    else
                    {
                        m_Editor.ShowProjectHub(false);
                    }
                }
                else
                {
                    m_Editor.ShowProjectHub(true);
                }
            }

            if (!m_UI.BeginFrame())
            {
                Close();
                return;
            }

            if (!m_Renderer.BeginFrame({0.035f, 0.055f, 0.09f, 1.0f}))
            {
                Close();
                return;
            }

            m_Editor.TickPlay(deltaTime.GetSeconds());
            m_Editor.PrepareFrame(m_UI);

            Mofai::RenderTargetView gameImage;
            Mofai::RenderTargetView viewportImage;
            const std::pair<int, int> gameSize = m_Editor.GetGameRenderSize();
            const std::pair<int, int> viewportSize = m_Editor.GetViewportRenderSize();
            if (!EnsureRenderTarget(m_GameTarget, gameSize, gameImage) ||
                !EnsureRenderTarget(m_ViewportTarget, viewportSize, viewportImage))
            {
                Close();
                return;
            }

            m_Editor.Render(m_UI, viewportImage, gameImage, deltaTime.GetSeconds());

            if (!RenderViewportTarget(viewportSize) || !RenderGameTarget(gameSize))
            {
                Close();
                return;
            }

            if (!m_UI.EndFrame())
                Close();
            if (!m_Renderer.EndFrame())
                Close();
            if (GetInputMapping().WasActionPressedThisFrame(GetInput(), "Exit") &&
                !m_UI.WantCaptureKeyboard() &&
                !m_Editor.WasViewportEscapeConsumed())
            {
                Close();
            }
        }

    private:
        bool EnsureRenderTarget(
            Mofai::RenderTargetHandle& target,
            std::pair<int, int> dimensions,
            Mofai::RenderTargetView& image)
        {
            image = {};
            if (dimensions.first <= 0 || dimensions.second <= 0)
            {
                // Release the GPU target when its panel is closed or not yet created.
                if (target)
                {
                    m_Renderer.DestroyRenderTarget(target);
                    target = {};
                }
                return true;
            }

            std::string error;
            if (!target)
            {
                if (!m_Renderer.CreateRenderTarget(dimensions.first, dimensions.second, target, &error))
                {
                    MF_CORE_ERROR("Failed to create editor render target: {}", error);
                    return false;
                }
            }
            else
            {
                Mofai::RenderTargetView current;
                if (!m_Renderer.GetRenderTargetView(target, current) ||
                    current.Width != dimensions.first || current.Height != dimensions.second)
                {
                    if (!m_Renderer.ResizeRenderTarget(target, dimensions.first, dimensions.second, &error))
                    {
                        MF_CORE_ERROR("Failed to resize editor render target: {}", error);
                        return false;
                    }
                }
            }

            if (!m_Renderer.GetRenderTargetView(target, image))
            {
                MF_CORE_ERROR("Failed to obtain editor render target view.");
                return false;
            }
            return true;
        }

        bool RenderViewportTarget(std::pair<int, int> dimensions)
        {
            if (dimensions.first <= 0 || dimensions.second <= 0)
                return true;

            std::string error;
            if (!m_Editor.RenderViewport(m_Renderer, m_ViewportTarget, &error))
            {
                MF_CORE_ERROR("Failed to render editor viewport: {}", error);
                return false;
            }
            return true;
        }

        bool RenderGameTarget(std::pair<int, int> dimensions)
        {
            if (dimensions.first <= 0 || dimensions.second <= 0)
                return true;

            if (!m_Renderer.BeginRenderTarget(m_GameTarget, {0.035f, 0.055f, 0.09f, 1.0f}))
                return false;
            if (m_Editor.GetPlayState() != Mofai::Editor::PlayState::Editing)
                m_Editor.DrawPlayScene(dimensions.first, dimensions.second);
            else if (auto* scene = m_Editor.GetActiveScene())
            {
                bool cameraFound = false;
                scene->GetRegistry().Each<Mofai::CameraComponent, Mofai::Transform>(
                    [&](Mofai::Entity entity, const auto& camera, const auto&) {
                        if (!camera.Primary || cameraFound) return;
                        cameraFound = true;
                        const float aspect = float(dimensions.first) / float(dimensions.second);
                        Mofai::Camera projection;
                        if (camera.Orthographic)
                            projection.SetOrthographic(camera.OrthographicHeight, aspect, camera.NearPlane, camera.FarPlane);
                        else projection.SetPerspective(camera.VerticalFovDegrees, aspect, camera.NearPlane, camera.FarPlane);
                        (void)m_Renderer.DrawScene(*scene, glm::inverse(scene->GetWorldTransform(entity)), projection.GetProjectionMatrix());
                    });
                if (!cameraFound)
                {
                    m_Camera.SetAspectRatio(float(dimensions.first) / float(dimensions.second));
                    (void)m_Renderer.DrawScene(*scene, m_Camera.GetViewMatrix(m_CameraTransform), m_Camera.GetProjectionMatrix());
                }
            }
            const bool endSucceeded = m_Renderer.EndRenderTarget();
            return endSucceeded;
        }

        Mofai::Renderer m_Renderer;
        Mofai::UI::ImGuiLayer m_UI;
        Mofai::Editor::Editor m_Editor;
        std::filesystem::path m_StartupProjectFile;
        Mofai::Camera m_Camera;
        Mofai::Transform m_CameraTransform;
        Mofai::RenderTargetHandle m_GameTarget;
        Mofai::RenderTargetHandle m_ViewportTarget;
        Mofai::Scene m_Scene;
    };
}
