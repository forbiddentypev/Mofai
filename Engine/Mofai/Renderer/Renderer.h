#pragma once

#include "Camera.h"

#include <Graphics/Graphics.h>
#include <Math/Math.h>
#include <Window/Window.h>

#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace Mofai
{
    class Scene;
    class Entity;

    using RenderColor = GraphicsColor;

    using RenderVertex = GraphicsVertex;

    struct MaterialHandle
    {
        std::uint64_t Value = 0;
        [[nodiscard]] explicit operator bool() const noexcept { return Value != 0; }
        friend bool operator==(MaterialHandle, MaterialHandle) noexcept = default;
    };

    struct MaterialDescription
    {
        ShaderHandle Shader;
        RenderColor Tint{1.0f, 1.0f, 1.0f, 1.0f};
        TextureHandle Texture;
        TextureHandle NormalMap;
        RenderColor Emissive{0.0f, 0.0f, 0.0f, 1.0f};
        float Metallic = 0.0f;
        float Roughness = 1.0f;
        float Opacity = 1.0f;
    };

    // Runtime ECS component linking an entity to renderer GPU handles.
    // GPU handles are runtime-only and are not serialized by Scene::SaveToFile.
    struct MeshRenderer
    {
        MeshHandle Mesh;
        MaterialHandle Material;
        bool Visible = true;
        bool CastShadows = true;
    };

    // Lighting is opt-in. Materials participate by declaring the standard uniforms.
    using SceneDrawSettings = GraphicsLighting;

    enum class ToneMappingMode : std::uint8_t
    {
        None,
        Reinhard,
        ACES
    };

    struct PostProcessSettings
    {
        bool Enabled = false;
        float Exposure = 1.0f;
        float Gamma = 2.2f;
        ToneMappingMode ToneMapping = ToneMappingMode::ACES;
        float Saturation = 1.0f;
        float VignetteStrength = 0.0f;

        [[nodiscard]] bool IsValid() const noexcept;
    };

    // Counters for the current frame's scene rendering passes. They are reset by BeginFrame
    // or ResetRenderStatistics and cover renderer-level draws rather than GL calls.
    struct RenderStatistics
    {
        std::size_t ShadowCasters = 0;
        std::size_t OpaqueDraws = 0;
        std::size_t TransparentDraws = 0;
        std::size_t SkippedDraws = 0;

        friend bool operator==(const RenderStatistics&, const RenderStatistics&) noexcept = default;
    };

    class Renderer
    {
    public:
        Renderer();
        ~Renderer();

        Renderer(const Renderer&) = delete;
        Renderer& operator=(const Renderer&) = delete;

        [[nodiscard]] bool Create(Window& window, std::string* error = nullptr);
        void Destroy() noexcept;
        [[nodiscard]] bool IsReady() const noexcept;

        [[nodiscard]] bool GetOutputSize(int& width, int& height) const noexcept;
        [[nodiscard]] bool BeginFrame(RenderColor clearColor) noexcept;
        [[nodiscard]] bool CreateRenderTarget(
            int width, int height, RenderTargetHandle& target, std::string* error = nullptr);
        [[nodiscard]] bool ResizeRenderTarget(
            RenderTargetHandle target, int width, int height, std::string* error = nullptr);
        void DestroyRenderTarget(RenderTargetHandle target) noexcept;
        [[nodiscard]] bool HasRenderTarget(RenderTargetHandle target) const noexcept;
        [[nodiscard]] bool BeginRenderTarget(RenderTargetHandle target, RenderColor clearColor) noexcept;
        [[nodiscard]] bool EndRenderTarget() noexcept;
        [[nodiscard]] bool GetRenderTargetView(RenderTargetHandle target, RenderTargetView& view) const noexcept;
        [[nodiscard]] bool CreateShadowMap(int width, int height, RenderTargetHandle& target, std::string* error = nullptr);
        [[nodiscard]] bool GetShadowMapView(RenderTargetHandle target, RenderTargetView& view) const noexcept;
        // Executes a depth-only pass before any other render target is begun.
        [[nodiscard]] bool DrawDirectionalShadows(
            RenderTargetHandle target, const Scene& scene,
            const Math::Matrix4& lightView, const Math::Matrix4& lightProjection,
            const std::vector<Entity>* hiddenEntities = nullptr) noexcept;
        [[nodiscard]] bool CreateMesh(
            std::span<const RenderVertex> vertices,
            std::span<const std::uint32_t> indices,
            MeshHandle& mesh,
            std::string* error = nullptr);
        [[nodiscard]] bool CreateMesh(
            std::span<const RenderVertex> vertices,
            std::span<const std::uint32_t> indices,
            MeshHandle& mesh,
            MeshPrimitive primitive,
            std::string* error = nullptr);
        void DestroyMesh(MeshHandle mesh) noexcept;
        [[nodiscard]] bool UpdateMeshVertices(MeshHandle mesh, std::span<const RenderVertex> vertices) noexcept;
        [[nodiscard]] bool GetMeshBounds(MeshHandle mesh, MeshBounds& bounds) const noexcept;
        [[nodiscard]] bool CreateShader(
            std::string_view vertexSource,
            std::string_view fragmentSource,
            ShaderHandle& shader,
            std::string* error = nullptr);
        [[nodiscard]] bool CreateShaderFromFiles(
            const std::filesystem::path& vertexFile,
            const std::filesystem::path& fragmentFile,
            ShaderHandle& shader,
            std::string* error = nullptr);
        [[nodiscard]] bool DestroyShader(ShaderHandle shader, std::string* error = nullptr);
        [[nodiscard]] bool CreateTextureFromFile(
            const std::filesystem::path& imageFile,
            TextureHandle& texture,
            std::string* error = nullptr);
        [[nodiscard]] bool CreateTexture(
            int width,
            int height,
            std::span<const std::uint8_t> rgbaPixels,
            TextureHandle& texture,
            std::string* error = nullptr);
        [[nodiscard]] bool GetTextureView(TextureHandle texture, TextureView& view) const noexcept;
        [[nodiscard]] bool DestroyTexture(TextureHandle texture, std::string* error = nullptr);
        [[nodiscard]] bool CreateMaterial(
            const MaterialDescription& description,
            MaterialHandle& material,
            std::string* error = nullptr);
        [[nodiscard]] bool CreateMaterialFromFile(
            const std::filesystem::path& materialFile,
            MaterialHandle& material,
            std::string* error = nullptr);
        void DestroyMaterial(MaterialHandle material) noexcept;
        [[nodiscard]] bool DrawMesh(
            MeshHandle mesh,
            MaterialHandle material,
            const Math::Matrix4& model,
            const Math::Matrix4& view,
            const Math::Matrix4& projection) noexcept;
        [[nodiscard]] bool DrawMesh(
            MeshHandle mesh,
            MaterialHandle material,
            const Math::Matrix4& model,
            const Math::Matrix4& view,
            const Math::Matrix4& projection,
            const DrawState& state) noexcept;
        [[nodiscard]] bool DrawMesh(
            MeshHandle mesh, MaterialHandle material, const Math::Matrix4& model,
            const Math::Matrix4& view, const Math::Matrix4& projection,
            const DrawState& state, const SceneDrawSettings& settings) noexcept;
        // Draws visible MeshRenderer entities using their world transforms. Opaque meshes
        // draw front-to-back; translucent meshes (opacity/tint alpha) draw back-to-front with
        // blending and depth writes disabled. Returns the number of meshes drawn successfully.
        [[nodiscard]] std::size_t DrawScene(
            const Scene& scene,
            const Math::Matrix4& view,
            const Math::Matrix4& projection,
            const SceneDrawSettings& settings = {},
            bool wireframe = false,
            const std::vector<Entity>* hiddenEntities = nullptr) noexcept;
        // Applies exposure, tone mapping, saturation, vignette and gamma encoding from a color
        // render target to another render target. Both targets must be idle and distinct.
        [[nodiscard]] bool PostProcess(
            RenderTargetHandle source,
            RenderTargetHandle destination,
            const PostProcessSettings& settings,
            std::string* error = nullptr) noexcept;
        [[nodiscard]] RenderStatistics GetRenderStatistics() const noexcept;
        void ResetRenderStatistics() noexcept;
        [[nodiscard]] bool EndFrame() noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_Impl;
    };
}
