#pragma once

#include <Math/Math.h>
#include <Window/Window.h>

#include <cstdint>
#include <memory>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace Mofai
{
    struct GraphicsColor
    {
        float R = 0.0f;
        float G = 0.0f;
        float B = 0.0f;
        float A = 1.0f;
    };

    struct GraphicsVertex
    {
        Math::Vector3 Position{0.0f};
        GraphicsColor Color{};
        Math::Vector2 TexCoord{0.0f};
        Math::Vector3 Normal{0.0f};
        Math::Vector3 Tangent{0.0f};
        Math::Vector3 Bitangent{0.0f};
    };

    struct DrawState
    {
        bool DepthTest = true;
        bool DepthWrite = true;
        bool Blend = false;
        bool CullBackFace = false;
        bool PolygonOffset = false;
        float PolygonOffsetFactor = 0.0f;
        float PolygonOffsetUnits = 0.0f;
        bool Wireframe = false;
    };

    struct MeshBounds
    {
        Math::Vector3 Min{0.0f};
        Math::Vector3 Max{0.0f};
    };

    enum class MeshPrimitive : std::uint8_t
    {
        Triangles,
        Lines
    };

    struct MeshHandle
    {
        std::uint64_t Value = 0;
        [[nodiscard]] explicit operator bool() const noexcept { return Value != 0; }
        friend bool operator==(MeshHandle, MeshHandle) noexcept = default;
    };

    struct ShaderHandle
    {
        std::uint64_t Value = 0;
        [[nodiscard]] explicit operator bool() const noexcept { return Value != 0; }
        friend bool operator==(ShaderHandle, ShaderHandle) noexcept = default;
    };

    struct TextureHandle
    {
        std::uint64_t Value = 0;
        [[nodiscard]] explicit operator bool() const noexcept { return Value != 0; }
        friend bool operator==(TextureHandle, TextureHandle) noexcept = default;
    };

    struct RenderTargetHandle
    {
        std::uint64_t Value = 0;
        [[nodiscard]] explicit operator bool() const noexcept { return Value != 0; }
        friend bool operator==(RenderTargetHandle, RenderTargetHandle) noexcept = default;
    };

    // Opaque texture token for displaying a Renderer-owned target in a UI backend.
    struct RenderTargetView
    {
        std::uintptr_t Texture = 0;
        int Width = 0;
        int Height = 0;
        [[nodiscard]] explicit operator bool() const noexcept { return Texture != 0; }
    };

    // Opaque token for displaying a Renderer-owned 2D texture in a UI backend.
    struct TextureView
    {
        std::uintptr_t Texture = 0;
        int Width = 0;
        int Height = 0;
        [[nodiscard]] explicit operator bool() const noexcept { return Texture != 0; }
    };

    // Complete material state uploaded for a draw. Unlit/custom shaders may omit any of the
    // optional material uniforms; missing uniform locations are ignored.
    struct GraphicsMaterial
    {
        GraphicsColor Tint{1.0f, 1.0f, 1.0f, 1.0f};
        TextureHandle Texture;
        TextureHandle NormalMap;
        GraphicsColor Emissive{0.0f, 0.0f, 0.0f, 1.0f};
        float Metallic = 0.0f;
        float Roughness = 1.0f;
        float Opacity = 1.0f;
    };

    // Direction points along the light rays in world space.
    struct GraphicsLighting
    {
        bool Enabled = false;
        Math::Vector3 AmbientColor{0.2f};
        Math::Vector3 DirectionalDirection{-0.4f, -1.0f, -0.3f};
        Math::Vector3 DirectionalColor{0.8f};
        Math::Matrix4 ShadowMatrix{1.0f};
        RenderTargetHandle ShadowMap;
        float ShadowBias = 0.0015f;
        float ShadowStrength = 1.0f;
    };

    enum class GraphicsToneMapping : std::uint8_t
    {
        None,
        Reinhard,
        ACES
    };

    struct GraphicsPostProcessSettings
    {
        float Exposure = 1.0f;
        float Gamma = 2.2f;
        GraphicsToneMapping ToneMapping = GraphicsToneMapping::ACES;
        float Saturation = 1.0f;
        float VignetteStrength = 0.0f;
    };

    class GraphicsDevice
    {
    public:
        GraphicsDevice();
        ~GraphicsDevice();

        GraphicsDevice(const GraphicsDevice&) = delete;
        GraphicsDevice& operator=(const GraphicsDevice&) = delete;

        // The Window is borrowed and must outlive the device; destroy the device first.
        [[nodiscard]] bool Create(Window& window, std::string* error = nullptr);
        void Destroy() noexcept;
        [[nodiscard]] bool IsReady() const noexcept;
        [[nodiscard]] bool GetDrawableSize(int& width, int& height) const noexcept;
        [[nodiscard]] bool BeginFrame(GraphicsColor clearColor) noexcept;
        [[nodiscard]] bool Present() noexcept;

        [[nodiscard]] bool CreateRenderTarget(
            int width, int height, RenderTargetHandle& target, std::string* error = nullptr);
        [[nodiscard]] bool ResizeRenderTarget(
            RenderTargetHandle target, int width, int height, std::string* error = nullptr);
        void DestroyRenderTarget(RenderTargetHandle target) noexcept;
        [[nodiscard]] bool HasRenderTarget(RenderTargetHandle target) const noexcept;
        [[nodiscard]] bool BeginRenderTarget(RenderTargetHandle target, GraphicsColor clearColor) noexcept;
        [[nodiscard]] bool EndRenderTarget() noexcept;
        [[nodiscard]] bool GetRenderTargetView(RenderTargetHandle target, RenderTargetView& view) const noexcept;
        [[nodiscard]] bool CreateShadowMap(int width, int height, RenderTargetHandle& target, std::string* error = nullptr);
        [[nodiscard]] bool GetShadowMapView(RenderTargetHandle target, RenderTargetView& view) const noexcept;
        // Tone-maps and gamma-encodes a color render target into another color render target.
        [[nodiscard]] bool PostProcess(
            RenderTargetHandle source,
            RenderTargetHandle destination,
            const GraphicsPostProcessSettings& settings,
            std::string* error = nullptr) noexcept;

        [[nodiscard]] bool CreateMesh(
            std::span<const GraphicsVertex> vertices,
            std::span<const std::uint32_t> indices,
            MeshHandle& mesh,
            std::string* error = nullptr);
        [[nodiscard]] bool CreateMesh(
            std::span<const GraphicsVertex> vertices,
            std::span<const std::uint32_t> indices,
            MeshHandle& mesh,
            MeshPrimitive primitive,
            std::string* error = nullptr);
        void DestroyMesh(MeshHandle mesh) noexcept;
        [[nodiscard]] bool HasMesh(MeshHandle mesh) const noexcept;
        [[nodiscard]] bool GetMeshBounds(MeshHandle mesh, MeshBounds& bounds) const noexcept;
        [[nodiscard]] bool UpdateMeshVertices(MeshHandle mesh, std::span<const GraphicsVertex> vertices) noexcept;

        [[nodiscard]] bool CreateShader(
            std::string_view vertexSource,
            std::string_view fragmentSource,
            ShaderHandle& shader,
            std::string* error = nullptr);
        void DestroyShader(ShaderHandle shader) noexcept;
        [[nodiscard]] bool HasShader(ShaderHandle shader) const noexcept;

        [[nodiscard]] bool CreateTexture2D(
            int width,
            int height,
            std::span<const std::uint8_t> rgbaPixels,
            TextureHandle& texture,
            std::string* error = nullptr);
        void DestroyTexture(TextureHandle texture) noexcept;
        [[nodiscard]] bool HasTexture(TextureHandle texture) const noexcept;
        [[nodiscard]] bool GetTextureView(TextureHandle texture, TextureView& view) const noexcept;

        [[nodiscard]] bool DrawMesh(
            MeshHandle mesh,
            ShaderHandle shader,
            TextureHandle texture,
            GraphicsColor tint,
            const Math::Matrix4& model,
            const Math::Matrix4& view,
            const Math::Matrix4& projection) noexcept;
        [[nodiscard]] bool DrawMesh(
            MeshHandle mesh,
            ShaderHandle shader,
            TextureHandle texture,
            GraphicsColor tint,
            const Math::Matrix4& model,
            const Math::Matrix4& view,
            const Math::Matrix4& projection,
            const DrawState& state) noexcept;
        [[nodiscard]] bool DrawMesh(
            MeshHandle mesh, ShaderHandle shader, TextureHandle texture, GraphicsColor tint,
            const Math::Matrix4& model, const Math::Matrix4& view, const Math::Matrix4& projection,
            const DrawState& state, const GraphicsLighting& lighting) noexcept;
        [[nodiscard]] bool DrawMesh(
            MeshHandle mesh, ShaderHandle shader, const GraphicsMaterial& material,
            const Math::Matrix4& model, const Math::Matrix4& view, const Math::Matrix4& projection,
            const DrawState& state, const GraphicsLighting& lighting) noexcept;

    private:
        struct Impl;
        std::unique_ptr<Impl> m_Impl;
    };
}
