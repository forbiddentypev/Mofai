#include "Renderer.h"

#include <Resources/MaterialFile.h>
#include <Scene/Scene.h>

#include <stb_image.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace Mofai
{
    namespace
    {
        std::uint64_t NextMaterialId() noexcept
        {
            static std::atomic<std::uint64_t> next{1};
            auto id = next.fetch_add(1, std::memory_order_relaxed);
            if (id == 0)
                id = next.fetch_add(1, std::memory_order_relaxed);
            return id;
        }

        bool ReadTextFile(const std::filesystem::path& path, std::string& contents, std::string* error)
        {
            std::ifstream file(path, std::ios::binary);
            if (!file)
            {
                if (error)
                    *error = "Could not open file: " + path.string();
                return false;
            }
            std::ostringstream stream;
            stream << file.rdbuf();
            if (!file.good() && !file.eof())
            {
                if (error)
                    *error = "Could not read file: " + path.string();
                return false;
            }
            contents = stream.str();
            return true;
        }

        bool IsTransparentColor(const RenderColor& tint, float opacity) noexcept
        {
            return opacity < 0.999f || tint.A < 0.999f;
        }
    }

    struct Renderer::Impl
    {
        struct Material
        {
            ShaderHandle Shader;
            TextureHandle Texture;
            TextureHandle NormalMap;
            RenderColor Tint;
            RenderColor Emissive;
            float Metallic = 0.0f;
            float Roughness = 1.0f;
            float Opacity = 1.0f;
            bool OwnsShader = false;
            bool OwnsTexture = false;
            bool OwnsNormalMap = false;

            [[nodiscard]] bool IsTransparent() const noexcept
            {
                return Mofai::IsTransparentColor(Tint, Opacity);
            }
        };

        GraphicsDevice Device;
        ShaderHandle ShadowShader;
        std::unordered_map<std::uint64_t, Material> Materials;
        RenderStatistics Statistics;
    };

    bool PostProcessSettings::IsValid() const noexcept
    {
        if (!std::isfinite(Exposure) || Exposure < 0.0f || Exposure > 16.0f ||
            !std::isfinite(Gamma) || Gamma < 0.1f || Gamma > 5.0f ||
            !std::isfinite(Saturation) || Saturation < 0.0f || Saturation > 4.0f ||
            !std::isfinite(VignetteStrength) || VignetteStrength < 0.0f ||
            VignetteStrength > 1.0f)
            return false;
        return ToneMapping == ToneMappingMode::None ||
            ToneMapping == ToneMappingMode::Reinhard ||
            ToneMapping == ToneMappingMode::ACES;
    }

    Renderer::Renderer() = default;
    Renderer::~Renderer() { Destroy(); }

    bool Renderer::Create(Window& window, std::string* error)
    {
        if (error)
            error->clear();
        if (IsReady())
        {
            if (error)
                *error = "Renderer is already initialized.";
            return false;
        }
        auto implementation = std::make_unique<Impl>();
        if (!implementation->Device.Create(window, error))
            return false;
        m_Impl = std::move(implementation);
        return true;
    }

    void Renderer::Destroy() noexcept
    {
        if (!m_Impl)
            return;
        m_Impl->Materials.clear();
        m_Impl->Device.Destroy();
        m_Impl.reset();
    }

    bool Renderer::IsReady() const noexcept
    {
        return m_Impl && m_Impl->Device.IsReady();
    }

    bool Renderer::GetOutputSize(int& width, int& height) const noexcept
    {
        return IsReady() && m_Impl->Device.GetDrawableSize(width, height);
    }

    bool Renderer::BeginFrame(RenderColor clearColor) noexcept
    {
        if (!IsReady())
            return false;
        m_Impl->Statistics = {};
        return m_Impl->Device.BeginFrame(clearColor);
    }

    bool Renderer::CreateRenderTarget(
        int width, int height, RenderTargetHandle& target, std::string* error)
    {
        return IsReady() && m_Impl->Device.CreateRenderTarget(width, height, target, error);
    }

    bool Renderer::ResizeRenderTarget(
        RenderTargetHandle target, int width, int height, std::string* error)
    {
        return IsReady() && m_Impl->Device.ResizeRenderTarget(target, width, height, error);
    }

    void Renderer::DestroyRenderTarget(RenderTargetHandle target) noexcept
    {
        if (IsReady())
            m_Impl->Device.DestroyRenderTarget(target);
    }

    bool Renderer::HasRenderTarget(RenderTargetHandle target) const noexcept
    {
        return IsReady() && m_Impl->Device.HasRenderTarget(target);
    }

    bool Renderer::BeginRenderTarget(RenderTargetHandle target, RenderColor clearColor) noexcept
    {
        return IsReady() && m_Impl->Device.BeginRenderTarget(target, clearColor);
    }

    bool Renderer::EndRenderTarget() noexcept
    {
        return IsReady() && m_Impl->Device.EndRenderTarget();
    }

    bool Renderer::GetRenderTargetView(RenderTargetHandle target, RenderTargetView& view) const noexcept
    {
        return IsReady() && m_Impl->Device.GetRenderTargetView(target, view);
    }

    bool Renderer::CreateShadowMap(int width, int height, RenderTargetHandle& target, std::string* error)
    {
        target = {};
        if (!IsReady())
        {
            if (error)
                *error = "Shadow maps require an initialized Renderer.";
            return false;
        }
        if (!m_Impl->ShadowShader)
        {
            constexpr std::string_view vertex = R"glsl(
#version 330 core
layout(location = 0) in vec3 a_Position;
uniform mat4 u_Model;
uniform mat4 u_View;
uniform mat4 u_Projection;
void main() { gl_Position = u_Projection * u_View * u_Model * vec4(a_Position, 1.0); }
)glsl";
            constexpr std::string_view fragment = R"glsl(
#version 330 core
void main() {}
)glsl";
            if (!m_Impl->Device.CreateShader(vertex, fragment, m_Impl->ShadowShader, error))
                return false;
        }
        return m_Impl->Device.CreateShadowMap(width, height, target, error);
    }

    bool Renderer::GetShadowMapView(RenderTargetHandle target, RenderTargetView& view) const noexcept
    {
        return IsReady() && m_Impl->Device.GetShadowMapView(target, view);
    }

    bool Renderer::DrawDirectionalShadows(
        RenderTargetHandle target, const Scene& scene,
        const Math::Matrix4& lightView, const Math::Matrix4& lightProjection,
        const std::vector<Entity>* hiddenEntities) noexcept
    {
        RenderTargetView view;
        if (!GetShadowMapView(target, view) || !m_Impl->ShadowShader ||
            !m_Impl->Device.BeginRenderTarget(target, {}))
            return false;
        bool succeeded = true;
        scene.GetRegistry().Each<Transform, MeshRenderer>(
            [&](Entity entity, const Transform&, const MeshRenderer& mesh) {
                if (hiddenEntities && std::find(hiddenEntities->begin(), hiddenEntities->end(), entity) != hiddenEntities->end())
                    return;
                if (!mesh.Visible || !mesh.CastShadows || !m_Impl->Device.HasMesh(mesh.Mesh))
                    return;
                if (mesh.Material)
                {
                    const auto found = m_Impl->Materials.find(mesh.Material.Value);
                    if (found != m_Impl->Materials.end() && found->second.IsTransparent())
                        return;
                }
                if (!m_Impl->Device.DrawMesh(mesh.Mesh, m_Impl->ShadowShader, {}, {},
                        scene.GetWorldTransform(entity), lightView, lightProjection, DrawState{}))
                    succeeded = false;
                else
                    ++m_Impl->Statistics.ShadowCasters;
            });
        const bool ended = m_Impl->Device.EndRenderTarget();
        return succeeded && ended;
    }

    bool Renderer::CreateMesh(
        std::span<const RenderVertex> vertices,
        std::span<const std::uint32_t> indices,
        MeshHandle& mesh,
        std::string* error)
    {
        return CreateMesh(vertices, indices, mesh, MeshPrimitive::Triangles, error);
    }

    bool Renderer::CreateMesh(
        std::span<const RenderVertex> vertices,
        std::span<const std::uint32_t> indices,
        MeshHandle& mesh,
        MeshPrimitive primitive,
        std::string* error)
    {
        mesh = {};
        if (!IsReady())
        {
            if (error)
                *error = "Renderer is not initialized.";
            return false;
        }
        return m_Impl->Device.CreateMesh(vertices, indices, mesh, primitive, error);
    }

    void Renderer::DestroyMesh(MeshHandle mesh) noexcept
    {
        if (IsReady())
            m_Impl->Device.DestroyMesh(mesh);
    }

    bool Renderer::UpdateMeshVertices(MeshHandle mesh, std::span<const RenderVertex> vertices) noexcept
    {
        return IsReady() && m_Impl->Device.UpdateMeshVertices(mesh, vertices);
    }

    bool Renderer::GetMeshBounds(MeshHandle mesh, MeshBounds& bounds) const noexcept
    {
        return IsReady() && m_Impl->Device.GetMeshBounds(mesh, bounds);
    }

    bool Renderer::CreateShader(
        std::string_view vertexSource,
        std::string_view fragmentSource,
        ShaderHandle& shader,
        std::string* error)
    {
        shader = {};
        if (!IsReady())
        {
            if (error)
                *error = "Renderer is not initialized.";
            return false;
        }
        return m_Impl->Device.CreateShader(vertexSource, fragmentSource, shader, error);
    }

    bool Renderer::CreateShaderFromFiles(
        const std::filesystem::path& vertexFile,
        const std::filesystem::path& fragmentFile,
        ShaderHandle& shader,
        std::string* error)
    {
        shader = {};
        std::string vertexSource;
        std::string fragmentSource;
        if (!ReadTextFile(vertexFile, vertexSource, error) ||
            !ReadTextFile(fragmentFile, fragmentSource, error))
            return false;
        return CreateShader(vertexSource, fragmentSource, shader, error);
    }

    bool Renderer::DestroyShader(ShaderHandle shader, std::string* error)
    {
        if (error)
            error->clear();
        if (!IsReady() || !m_Impl->Device.HasShader(shader))
        {
            if (error)
                *error = "Shader handle is invalid.";
            return false;
        }
        for (const auto& [id, material] : m_Impl->Materials)
        {
            (void)id;
            if (material.Shader == shader)
            {
                if (error)
                    *error = "Cannot destroy a shader while a material still references it.";
                return false;
            }
        }
        m_Impl->Device.DestroyShader(shader);
        return true;
    }

    bool Renderer::CreateTextureFromFile(
        const std::filesystem::path& imageFile,
        TextureHandle& texture,
        std::string* error)
    {
        texture = {};
        if (error)
            error->clear();
        const std::string imagePath = imageFile.string();
        int width = 0;
        int height = 0;
        stbi_set_flip_vertically_on_load_thread(1);
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load(imagePath.c_str(), &width, &height, nullptr, 4), stbi_image_free);
        stbi_set_flip_vertically_on_load_thread(0);
        if (!pixels)
        {
            if (error)
            {
                const char* reason = stbi_failure_reason();
                *error = "Could not decode image '" + imagePath + "': " +
                    (reason ? reason : "unknown image format");
            }
            return false;
        }
        const auto pixelWidth = static_cast<std::size_t>(width);
        const auto pixelHeight = static_cast<std::size_t>(height);
        if (width <= 0 || height <= 0 ||
            pixelWidth > std::numeric_limits<std::size_t>::max() / pixelHeight / 4)
        {
            if (error)
                *error = "Decoded image dimensions are invalid or too large: " + imagePath;
            return false;
        }
        const auto byteCount = pixelWidth * pixelHeight * 4;
        const std::span<const std::uint8_t> rgbaPixels(
            reinterpret_cast<const std::uint8_t*>(pixels.get()), byteCount);
        if (!IsReady())
        {
            if (error)
                *error = "Renderer is not initialized.";
            return false;
        }
        return m_Impl->Device.CreateTexture2D(width, height, rgbaPixels, texture, error);
    }

    bool Renderer::CreateTexture(
        int width,
        int height,
        std::span<const std::uint8_t> rgbaPixels,
        TextureHandle& texture,
        std::string* error)
    {
        texture = {};
        if (error)
            error->clear();
        if (!IsReady())
        {
            if (error)
                *error = "Renderer is not initialized.";
            return false;
        }
        return m_Impl->Device.CreateTexture2D(width, height, rgbaPixels, texture, error);
    }

    bool Renderer::GetTextureView(TextureHandle texture, TextureView& view) const noexcept
    {
        view = {};
        return IsReady() && m_Impl->Device.GetTextureView(texture, view);
    }

    bool Renderer::DestroyTexture(TextureHandle texture, std::string* error)
    {
        if (error)
            error->clear();
        if (!IsReady() || !m_Impl->Device.HasTexture(texture))
        {
            if (error)
                *error = "Texture handle is invalid.";
            return false;
        }
        for (const auto& [id, material] : m_Impl->Materials)
        {
            (void)id;
            if (material.Texture == texture || material.NormalMap == texture)
            {
                if (error)
                    *error = "Cannot destroy a texture while a material still references it.";
                return false;
            }
        }
        m_Impl->Device.DestroyTexture(texture);
        return true;
    }

    bool Renderer::CreateMaterial(
        const MaterialDescription& description,
        MaterialHandle& material,
        std::string* error)
    {
        material = {};
        if (error)
            error->clear();
        if (!IsReady() || !m_Impl->Device.HasShader(description.Shader) ||
            (description.Texture && !m_Impl->Device.HasTexture(description.Texture)) ||
            (description.NormalMap && !m_Impl->Device.HasTexture(description.NormalMap)))
        {
            if (error)
                *error = "Material references an invalid shader or texture.";
            return false;
        }
        Impl::Material resource;
        resource.Shader = description.Shader;
        resource.Texture = description.Texture;
        resource.NormalMap = description.NormalMap;
        resource.Tint = description.Tint;
        resource.Emissive = description.Emissive;
        resource.Metallic = description.Metallic;
        resource.Roughness = description.Roughness;
        resource.Opacity = description.Opacity;
        const auto id = NextMaterialId();
        m_Impl->Materials.emplace(id, std::move(resource));
        material.Value = id;
        return true;
    }

    bool Renderer::CreateMaterialFromFile(
        const std::filesystem::path& materialFile,
        MaterialHandle& material,
        std::string* error)
    {
        material = {};
        if (error)
            error->clear();
        MaterialFileData data;
        if (!ReadMaterialFileData(materialFile, data, error))
            return false;

        ShaderHandle shader;
        if (!CreateShaderFromFiles(
                ResolveMaterialFilePath(materialFile, data.VertexShader),
                ResolveMaterialFilePath(materialFile, data.FragmentShader),
                shader, error))
            return false;

        TextureHandle texture;
        if (!data.Texture.empty() &&
            !CreateTextureFromFile(ResolveMaterialFilePath(materialFile, data.Texture), texture, error))
        {
            (void)DestroyShader(shader);
            return false;
        }
        TextureHandle normalMap;
        if (!data.NormalMap.empty() &&
            !CreateTextureFromFile(ResolveMaterialFilePath(materialFile, data.NormalMap), normalMap, error))
        {
            if (texture)
                (void)DestroyTexture(texture);
            (void)DestroyShader(shader);
            return false;
        }

        MaterialDescription description;
        description.Shader = shader;
        description.Tint = {data.Tint.x, data.Tint.y, data.Tint.z, data.Tint.w};
        description.Texture = texture;
        description.NormalMap = normalMap;
        description.Emissive = {data.Emissive.x, data.Emissive.y, data.Emissive.z, data.Emissive.w};
        description.Metallic = data.Metallic;
        description.Roughness = data.Roughness;
        description.Opacity = data.Opacity;
        if (!CreateMaterial(description, material, error))
        {
            if (normalMap)
                (void)DestroyTexture(normalMap);
            if (texture)
                (void)DestroyTexture(texture);
            (void)DestroyShader(shader);
            return false;
        }

        auto& created = m_Impl->Materials.at(material.Value);
        created.OwnsShader = true;
        created.OwnsTexture = static_cast<bool>(texture);
        created.OwnsNormalMap = static_cast<bool>(normalMap);
        return true;
    }

    void Renderer::DestroyMaterial(MaterialHandle material) noexcept
    {
        if (!m_Impl || !material)
            return;
        const auto found = m_Impl->Materials.find(material.Value);
        if (found == m_Impl->Materials.end())
            return;
        const auto resource = found->second;
        m_Impl->Materials.erase(found);
        if (resource.OwnsNormalMap && resource.NormalMap && resource.NormalMap != resource.Texture)
            m_Impl->Device.DestroyTexture(resource.NormalMap);
        if (resource.OwnsTexture)
            m_Impl->Device.DestroyTexture(resource.Texture);
        if (resource.OwnsShader)
            m_Impl->Device.DestroyShader(resource.Shader);
    }

    bool Renderer::DrawMesh(
        MeshHandle mesh,
        MaterialHandle material,
        const Math::Matrix4& model,
        const Math::Matrix4& view,
        const Math::Matrix4& projection) noexcept
    {
        return DrawMesh(mesh, material, model, view, projection, DrawState{});
    }

    bool Renderer::DrawMesh(
        MeshHandle mesh,
        MaterialHandle material,
        const Math::Matrix4& model,
        const Math::Matrix4& view,
        const Math::Matrix4& projection,
        const DrawState& state) noexcept
    {
        return DrawMesh(mesh, material, model, view, projection, state, {});
    }

    bool Renderer::DrawMesh(
        MeshHandle mesh, MaterialHandle material, const Math::Matrix4& model,
        const Math::Matrix4& view, const Math::Matrix4& projection,
        const DrawState& state, const SceneDrawSettings& settings) noexcept
    {
        if (!IsReady() || !m_Impl->Device.HasMesh(mesh) || !material)
            return false;
        const auto found = m_Impl->Materials.find(material.Value);
        if (found == m_Impl->Materials.end())
            return false;
        const auto& resource = found->second;
        GraphicsMaterial materialState;
        materialState.Tint = resource.Tint;
        materialState.Texture = resource.Texture;
        materialState.NormalMap = resource.NormalMap;
        materialState.Emissive = resource.Emissive;
        materialState.Metallic = resource.Metallic;
        materialState.Roughness = resource.Roughness;
        materialState.Opacity = resource.Opacity;
        return m_Impl->Device.DrawMesh(
            mesh, resource.Shader, materialState, model, view, projection, state, settings);
    }

    std::size_t Renderer::DrawScene(
        const Scene& scene,
        const Math::Matrix4& view,
        const Math::Matrix4& projection,
        const SceneDrawSettings& settings,
        bool wireframe,
        const std::vector<Entity>* hiddenEntities) noexcept
    {
        if (!IsReady())
            return 0;
        const auto hidden = [hiddenEntities](Entity entity) {
            return hiddenEntities && std::find(hiddenEntities->begin(), hiddenEntities->end(), entity) != hiddenEntities->end();
        };
        struct DrawEntry
        {
            const Impl::Material* Resource = nullptr;
            MeshHandle Mesh;
            Math::Matrix4 Model{1.0f};
            float ViewDepth = 0.0f;
        };
        std::vector<DrawEntry> opaque;
        std::vector<DrawEntry> transparent;
        const auto& registry = scene.GetRegistry();
        registry.Each<Transform, MeshRenderer>([&](Entity entity, const Transform&, const MeshRenderer& renderer) {
            if (hidden(entity)) return;
            if (!renderer.Visible || !m_Impl->Device.HasMesh(renderer.Mesh) || !renderer.Material)
            {
                ++m_Impl->Statistics.SkippedDraws;
                return;
            }
            const auto found = m_Impl->Materials.find(renderer.Material.Value);
            if (found == m_Impl->Materials.end())
            {
                ++m_Impl->Statistics.SkippedDraws;
                return;
            }
            const Math::Matrix4 model = scene.GetWorldTransform(entity);
            const Math::Vector4 viewPosition = view * model * Math::Vector4{0.0f, 0.0f, 0.0f, 1.0f};
            DrawEntry entry{&found->second, renderer.Mesh, model, viewPosition.z};
            if (found->second.IsTransparent())
                transparent.push_back(entry);
            else
                opaque.push_back(entry);
        });

        // Nearer view-space points have larger z values (camera looks down -Z).
        std::sort(opaque.begin(), opaque.end(), [](const DrawEntry& left, const DrawEntry& right) {
            return left.ViewDepth > right.ViewDepth;
        });
        std::sort(transparent.begin(), transparent.end(), [](const DrawEntry& left, const DrawEntry& right) {
            return left.ViewDepth < right.ViewDepth;
        });

        auto draw = [&](const DrawEntry& entry, bool isTransparent) {
            const auto& resource = *entry.Resource;
            GraphicsMaterial materialState;
            materialState.Tint = resource.Tint;
            materialState.Texture = resource.Texture;
            materialState.NormalMap = resource.NormalMap;
            materialState.Emissive = resource.Emissive;
            materialState.Metallic = resource.Metallic;
            materialState.Roughness = resource.Roughness;
            materialState.Opacity = resource.Opacity;
            const DrawState state = isTransparent
                ? DrawState{
                    .DepthTest = true,
                    .DepthWrite = false,
                    .Blend = true,
                    .CullBackFace = false,
                    .PolygonOffset = false,
                    .PolygonOffsetFactor = 0.0f,
                    .PolygonOffsetUnits = 0.0f,
                    .Wireframe = wireframe
                }
                : DrawState{
                    .Wireframe = wireframe
                };
            if (m_Impl->Device.DrawMesh(
                    entry.Mesh, resource.Shader, materialState, entry.Model, view, projection,
                    state, settings))
            {
                if (isTransparent)
                    ++m_Impl->Statistics.TransparentDraws;
                else
                    ++m_Impl->Statistics.OpaqueDraws;
                return std::size_t{1};
            }
            ++m_Impl->Statistics.SkippedDraws;
            return std::size_t{0};
        };

        std::size_t drawn = 0;
        for (const DrawEntry& entry : opaque)
            drawn += draw(entry, false);
        for (const DrawEntry& entry : transparent)
            drawn += draw(entry, true);
        return drawn;
    }

    bool Renderer::PostProcess(
        RenderTargetHandle source,
        RenderTargetHandle destination,
        const PostProcessSettings& settings,
        std::string* error) noexcept
    {
        if (error)
            error->clear();
        if (!IsReady())
        {
            if (error)
                *error = "Renderer is not initialized.";
            return false;
        }
        if (!settings.IsValid())
        {
            if (error)
                *error = "Post-processing settings are invalid.";
            return false;
        }
        GraphicsPostProcessSettings graphicsSettings;
        graphicsSettings.Exposure = settings.Exposure;
        graphicsSettings.Gamma = settings.Gamma;
        graphicsSettings.ToneMapping = settings.ToneMapping == ToneMappingMode::None
            ? GraphicsToneMapping::None
            : settings.ToneMapping == ToneMappingMode::Reinhard
                ? GraphicsToneMapping::Reinhard
                : GraphicsToneMapping::ACES;
        graphicsSettings.Saturation = settings.Saturation;
        graphicsSettings.VignetteStrength = settings.VignetteStrength;
        return m_Impl->Device.PostProcess(source, destination, graphicsSettings, error);
    }

    RenderStatistics Renderer::GetRenderStatistics() const noexcept
    {
        return m_Impl ? m_Impl->Statistics : RenderStatistics{};
    }

    void Renderer::ResetRenderStatistics() noexcept
    {
        if (m_Impl)
            m_Impl->Statistics = {};
    }

    bool Renderer::EndFrame() noexcept
    {
        return IsReady() && m_Impl->Device.Present();
    }
}
