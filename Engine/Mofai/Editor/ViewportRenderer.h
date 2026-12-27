#pragma once

#include <Renderer/Renderer.h>
#include <ECS/ECS.h>

#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Mofai
{
    class Scene;
}

namespace Mofai::Editor
{
    class ViewportController;

    enum class ViewportRenderMode : std::uint8_t
    {
        Lit,
        Unlit,
        Wireframe
    };

    // Snapshot of the GPU handles owned by ViewportRenderer. Exposed for lifecycle
    // diagnostics and tests that verify resources remain stable across frames/resizes.
    struct ViewportEnvironmentResourceHandles
    {
        ShaderHandle SkyShader;
        ShaderHandle GroundShader;
        ShaderHandle GridShader;
        MaterialHandle SkyMaterial;
        MaterialHandle GroundMaterial;
        MaterialHandle GridMaterial;
        MeshHandle FullscreenMesh;
        MeshHandle GroundMesh;

        [[nodiscard]] std::size_t Count() const noexcept;
        [[nodiscard]] bool IsComplete() const noexcept;
        friend bool operator==(
            const ViewportEnvironmentResourceHandles&,
            const ViewportEnvironmentResourceHandles&) noexcept = default;
    };

    // Test seam for simulating shader initialization failures without altering Renderer.
    using ViewportShaderCreationCallback = std::function<bool(
        Renderer& renderer,
        std::string_view vertexSource,
        std::string_view fragmentSource,
        ShaderHandle& shader,
        std::string* error)>;

    // Editor viewport environment appearance and grid configuration.
    // The helper methods mirror the shader math and are covered by headless tests.
    struct ViewportEnvironmentSettings
    {
        RenderColor SkyZenithColor{0.10f, 0.28f, 0.55f, 1.0f};
        RenderColor SkyHorizonColor{0.72f, 0.80f, 0.88f, 1.0f};
        RenderColor SkyBelowHorizonColor{0.10f, 0.12f, 0.15f, 1.0f};

        RenderColor GroundColor{0.20f, 0.23f, 0.26f, 0.55f};
        float GroundHalfExtent = 120.0f;
        float GroundFadeStart = 80.0f;

        RenderColor GridMinorColor{0.55f, 0.60f, 0.65f, 0.50f};
        RenderColor GridMajorColor{0.82f, 0.86f, 0.90f, 0.75f};
        RenderColor AxisXColor{0.90f, 0.20f, 0.20f, 0.95f};
        RenderColor AxisZColor{0.15f, 0.40f, 0.95f, 0.95f};
        float GridMinorSpacing = 1.0f;
        float GridMajorSpacing = 10.0f;
        float GridFadeStart = 25.0f;
        float GridFadeEnd = 100.0f;

        Math::Vector3 SunDirection{-0.4f, -1.0f, -0.3f};
        Math::Vector3 SunColor{0.65f, 0.62f, 0.57f};
        Math::Vector3 AmbientColor{0.35f, 0.37f, 0.40f};
        int ShadowMapSize = 1024;
        float ShadowExtent = 25.0f;
        float ShadowBias = 0.0015f;
        float ShadowStrength = 1.0f;
        PostProcessSettings PostProcess;

        [[nodiscard]] bool IsValid() const noexcept;
        [[nodiscard]] float ComputeGridFade(float distance) const noexcept;
        [[nodiscard]] float ComputeGroundFade(float radialDistance) const noexcept;
    };

    // Editor viewport renderer: sky/horizon, scene draw, ground reference, and world grid.
    class ViewportRenderer
    {
    public:
        ViewportRenderer() = default;

        // Environment resource failure is reported through `error`; the renderer still
        // enters the safe clear+scene fallback path (`IsInitialized()` true,
        // `IsEnvironmentReady()` false) until Shutdown is called.
        [[nodiscard]] bool Initialize(Renderer& renderer, std::string* error = nullptr);
        [[nodiscard]] bool Initialize(
            Renderer& renderer,
            const ViewportEnvironmentSettings& settings,
            std::string* error = nullptr);
        void Shutdown(Renderer& renderer) noexcept;

        [[nodiscard]] bool IsInitialized() const noexcept { return m_Initialized; }
        [[nodiscard]] bool IsEnvironmentReady() const noexcept { return m_EnvironmentReady; }
        [[nodiscard]] const ViewportEnvironmentSettings& GetEnvironmentSettings() const noexcept
        {
            return m_Settings;
        }
        [[nodiscard]] ViewportEnvironmentResourceHandles GetEnvironmentResourceHandles() const noexcept;

        void SetShaderCreationCallbackForTesting(ViewportShaderCreationCallback callback)
        {
            m_ShaderCreationCallback = std::move(callback);
        }

        [[nodiscard]] bool Render(
            Renderer& renderer,
            RenderTargetHandle target,
            const Scene* scene,
            const ViewportController& controller,
            std::string* error = nullptr,
            Entity selection = {},
            const std::vector<Entity>* selections = nullptr,
            bool physicsDebug = false,
            bool showCameraVisualization = true,
            float cameraAspectRatio = 16.0f / 9.0f,
            const std::vector<Entity>* hiddenEntities = nullptr) noexcept;
        [[nodiscard]] bool RenderCameraPreview(
            Renderer& renderer,
            const Scene& scene,
            Entity cameraEntity,
            int width,
            int height,
            std::string* error = nullptr) noexcept;
        [[nodiscard]] bool GetCameraPreviewView(Renderer& renderer, RenderTargetView& view) const noexcept;
        void ClearCameraPreview(Renderer& renderer) noexcept;
        [[nodiscard]] bool IsPhysicsDebugReady() const noexcept { return m_PhysicsDebugReady; }

        [[nodiscard]] ViewportRenderMode GetRenderMode() const noexcept { return m_RenderMode; }
        void SetRenderMode(ViewportRenderMode mode) noexcept { m_RenderMode = mode; }
        [[nodiscard]] bool AreShadowsEnabled() const noexcept { return m_ShadowsEnabled; }
        void SetShadowsEnabled(bool enabled) noexcept { m_ShadowsEnabled = enabled; }
        [[nodiscard]] bool IsGridVisible() const noexcept { return m_ShowGrid; }
        void SetShowGrid(bool visible) noexcept { m_ShowGrid = visible; }
        [[nodiscard]] bool IsSkyVisible() const noexcept { return m_ShowSky; }
        void SetShowSky(bool visible) noexcept { m_ShowSky = visible; }
        [[nodiscard]] bool IsGroundVisible() const noexcept { return m_ShowGround; }
        void SetShowGround(bool visible) noexcept { m_ShowGround = visible; }

    private:
        void TryDestroyResources(Renderer& renderer) noexcept;
        void DestroyGizmoResources(Renderer& renderer) noexcept;
        void DestroyPhysicsDebugResources(Renderer& renderer) noexcept;
        void DestroyCameraPreviewTarget(Renderer& renderer) noexcept;
        [[nodiscard]] bool InitializeGizmo(Renderer& renderer, std::string& error);
        [[nodiscard]] bool InitializePhysicsDebug(Renderer& renderer, std::string& error);
        [[nodiscard]] bool DrawDebugLines(
            Renderer& renderer, const std::vector<RenderVertex>& vertices,
            const Math::Matrix4& view, const Math::Matrix4& projection) noexcept;
        [[nodiscard]] bool DrawPhysicsDebug(
            Renderer& renderer, const Scene& scene,
            const Math::Matrix4& view, const Math::Matrix4& projection) noexcept;
        [[nodiscard]] bool DrawCameraDebug(
            Renderer& renderer, const Scene& scene, const std::vector<Entity>& selections,
            float aspectRatio, const Math::Matrix4& view, const Math::Matrix4& projection) noexcept;
        [[nodiscard]] bool DrawGizmo(
            Renderer& renderer, const Scene& scene, Entity selection, const ViewportController& controller) noexcept;
        [[nodiscard]] bool DrawGizmo(
            Renderer& renderer, const Scene& scene, const std::vector<Entity>& selections,
            const ViewportController& controller) noexcept;
        [[nodiscard]] bool CreateEnvironmentShader(
            Renderer& renderer,
            std::string_view vertexSource,
            std::string_view fragmentSource,
            ShaderHandle& shader,
            std::string& error);

        bool m_Initialized = false;
        bool m_EnvironmentReady = false;
        ViewportRenderMode m_RenderMode = ViewportRenderMode::Lit;
        bool m_ShadowsEnabled = true;
        bool m_ShowGrid = true;
        bool m_ShowSky = true;
        bool m_ShowGround = true;
        ViewportEnvironmentSettings m_Settings;
        ViewportShaderCreationCallback m_ShaderCreationCallback;

        ShaderHandle m_SkyShader;
        ShaderHandle m_GroundShader;
        ShaderHandle m_GridShader;
        MaterialHandle m_SkyMaterial;
        MaterialHandle m_GroundMaterial;
        MaterialHandle m_GridMaterial;
        MeshHandle m_FullscreenMesh;
        MeshHandle m_GroundMesh;
        RenderTargetHandle m_ShadowMap;
        RenderTargetHandle m_PostProcessSceneTarget;
        RenderTargetHandle m_CameraPreviewTarget;
        bool m_CameraPreviewValid = false;
        ShaderHandle m_GizmoShader;
        std::array<MaterialHandle, 9> m_GizmoMaterials{};
        std::array<MeshHandle, 4> m_GizmoMeshes{};
        bool m_GizmoReady = false;
        ShaderHandle m_PhysicsDebugShader;
        MaterialHandle m_PhysicsDebugMaterial;
        MeshHandle m_PhysicsDebugMesh;
        std::size_t m_PhysicsDebugCapacity = 0;
        bool m_PhysicsDebugReady = false;
    };
}
