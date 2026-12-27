#include "ViewportRenderer.h"

#include "CameraDebug.h"
#include "ViewportController.h"
#include "TransformGizmo.h"

#include <Physics/Physics.h>
#include <Renderer/Camera.h>
#include <Scene/Scene.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <numeric>
#include <sstream>
#include <string>
#include <vector>

namespace Mofai::Editor
{
    namespace
    {
        constexpr RenderColor ViewportClearColor{0.035f, 0.055f, 0.09f, 1.0f};

        bool IsFiniteColor(const RenderColor& color) noexcept
        {
            return std::isfinite(color.R) && std::isfinite(color.G) &&
                std::isfinite(color.B) && std::isfinite(color.A);
        }

        bool IsValidColor(const RenderColor& color) noexcept
        {
            if (!IsFiniteColor(color))
                return false;
            return color.R >= 0.0f && color.R <= 1.0f &&
                color.G >= 0.0f && color.G <= 1.0f &&
                color.B >= 0.0f && color.B <= 1.0f &&
                color.A >= 0.0f && color.A <= 1.0f;
        }

        std::string FormatFloat(float value)
        {
            std::ostringstream out;
            out << std::fixed << std::setprecision(6) << value;
            return out.str();
        }

        std::string FormatVec3(const RenderColor& color)
        {
            return "vec3(" + FormatFloat(color.R) + ", " + FormatFloat(color.G) + ", " +
                FormatFloat(color.B) + ")";
        }

        std::string FormatVec4(const RenderColor& color)
        {
            return "vec4(" + FormatFloat(color.R) + ", " + FormatFloat(color.G) + ", " +
                FormatFloat(color.B) + ", " + FormatFloat(color.A) + ")";
        }

        const char* const SkyVertexShaderSource = R"glsl(
#version 330 core
layout (location = 0) in vec3 a_Position;
out vec2 v_Ndc;
void main()
{
    v_Ndc = a_Position.xy;
    gl_Position = vec4(a_Position.xy, 0.0, 1.0);
}
)glsl";

        std::string BuildSkyFragmentShader(const ViewportEnvironmentSettings& settings)
        {
            std::ostringstream source;
            source << "#version 330 core\n"
                << "in vec2 v_Ndc;\n"
                << "uniform mat4 u_View;\n"
                << "uniform mat4 u_Projection;\n"
                << "out vec4 FragColor;\n"
                << "const vec3 kZenith = " << FormatVec3(settings.SkyZenithColor) << ";\n"
                << "const vec3 kHorizon = " << FormatVec3(settings.SkyHorizonColor) << ";\n"
                << "const vec3 kBelow = " << FormatVec3(settings.SkyBelowHorizonColor) << ";\n"
                << R"glsl(
vec3 Unproject(vec2 ndc, float z)
{
    vec4 world = inverse(u_Projection * u_View) * vec4(ndc, z, 1.0);
    return world.xyz / world.w;
}

void main()
{
    vec3 nearPoint = Unproject(v_Ndc, -1.0);
    vec3 farPoint = Unproject(v_Ndc, 1.0);
    vec3 direction = normalize(farPoint - nearPoint);
    vec3 color;
    if (direction.y >= 0.0)
    {
        float gradient = pow(clamp(direction.y, 0.0, 1.0), 0.5);
        color = mix(kHorizon, kZenith, gradient);
    }
    else
    {
        float fall = smoothstep(0.0, 0.35, -direction.y);
        color = mix(kHorizon, kBelow, fall);
    }
    FragColor = vec4(color, 1.0);
}
)glsl";
            return source.str();
        }

        const char* const GroundVertexShaderSource = R"glsl(
#version 330 core
layout (location = 0) in vec3 a_Position;
uniform mat4 u_Model;
uniform mat4 u_View;
uniform mat4 u_Projection;
out vec3 v_World;
void main()
{
    vec4 world = u_Model * vec4(a_Position, 1.0);
    v_World = world.xyz;
    gl_Position = u_Projection * u_View * world;
}
)glsl";

        std::string BuildGroundFragmentShader(const ViewportEnvironmentSettings& settings)
        {
            std::ostringstream source;
            source << "#version 330 core\n"
                << "in vec3 v_World;\n"
                << "out vec4 FragColor;\n"
                << "const vec4 kGround = " << FormatVec4(settings.GroundColor) << ";\n"
                << "const float kFadeStart = " << FormatFloat(settings.GroundFadeStart) << ";\n"
                << "const float kHalfExtent = " << FormatFloat(settings.GroundHalfExtent) << ";\n"
                << R"glsl(
uniform vec3 u_AmbientColor;
uniform vec3 u_DirectionalLightDirection;
uniform vec3 u_DirectionalLightColor;
uniform mat4 u_ShadowMatrix;
uniform sampler2D u_ShadowMap;
uniform bool u_HasShadowMap;
uniform float u_ShadowBias;
uniform float u_ShadowStrength;
float shadowAmount(vec3 world, float bias)
{
    if (!u_HasShadowMap)
        return 0.0;
    vec4 clip = u_ShadowMatrix * vec4(world, 1.0);
    if (abs(clip.w) < 1e-6)
        return 0.0;
    vec3 p = clip.xyz / clip.w * 0.5 + 0.5;
    if (p.z <= 0.0 || p.z >= 1.0 || any(lessThan(p.xy, vec2(0.0))) ||
        any(greaterThan(p.xy, vec2(1.0))))
        return 0.0;
    vec2 texel = 1.0 / vec2(textureSize(u_ShadowMap, 0));
    float shadow = 0.0;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            shadow += p.z - bias > texture(u_ShadowMap, p.xy + vec2(x, y) * texel).r ? 1.0 : 0.0;
    return shadow / 9.0;
}
void main()
{
    float radial = length(v_World.xz);
    float fade = 1.0 - smoothstep(kFadeStart, kHalfExtent, radial);
    if (fade <= 0.001)
        discard;
    float diffuse = max(dot(vec3(0.0, 1.0, 0.0), normalize(-u_DirectionalLightDirection)), 0.0);
    float shadow = u_ShadowStrength > 0.0
        ? shadowAmount(v_World, max(u_ShadowBias * (1.0 - diffuse), 0.0004)) * clamp(u_ShadowStrength, 0.0, 1.0)
        : 0.0;
    vec3 light = u_AmbientColor + (1.0 - shadow) * diffuse * u_DirectionalLightColor;
    FragColor = vec4(kGround.rgb * light, kGround.a * fade);
}
)glsl";
            return source.str();
        }

        const char* const GridVertexShaderSource = R"glsl(
#version 330 core
layout (location = 0) in vec3 a_Position;
out vec2 v_Ndc;
void main()
{
    v_Ndc = a_Position.xy;
    gl_Position = vec4(a_Position.xy, 0.0, 1.0);
}
)glsl";

        std::string BuildGridFragmentShader(const ViewportEnvironmentSettings& settings)
        {
            std::ostringstream source;
            source << "#version 330 core\n"
                << "in vec2 v_Ndc;\n"
                << "uniform mat4 u_View;\n"
                << "uniform mat4 u_Projection;\n"
                << "out vec4 FragColor;\n"
                << "const vec4 kMinor = " << FormatVec4(settings.GridMinorColor) << ";\n"
                << "const vec4 kMajor = " << FormatVec4(settings.GridMajorColor) << ";\n"
                << "const vec3 kAxisX = " << FormatVec3(settings.AxisXColor) << ";\n"
                << "const vec3 kAxisZ = " << FormatVec3(settings.AxisZColor) << ";\n"
                << "const float kAxisXAlpha = " << FormatFloat(settings.AxisXColor.A) << ";\n"
                << "const float kAxisZAlpha = " << FormatFloat(settings.AxisZColor.A) << ";\n"
                << "const float kMinorSpacing = " << FormatFloat(settings.GridMinorSpacing) << ";\n"
                << "const float kMajorSpacing = " << FormatFloat(settings.GridMajorSpacing) << ";\n"
                << "const float kFadeStart = " << FormatFloat(settings.GridFadeStart) << ";\n"
                << "const float kFadeEnd = " << FormatFloat(settings.GridFadeEnd) << ";\n"
                << R"glsl(
vec3 Unproject(vec2 ndc, float z)
{
    vec4 world = inverse(u_Projection * u_View) * vec4(ndc, z, 1.0);
    return world.xyz / world.w;
}

float GridLine(vec2 coordinate, float widthPixels)
{
    vec2 derivative = max(fwidth(coordinate), vec2(1e-6));
    vec2 cell = abs(fract(coordinate - 0.5) - 0.5) / derivative;
    float distancePixels = min(cell.x, cell.y);
    return 1.0 - smoothstep(0.0, widthPixels, distancePixels);
}

void main()
{
    vec3 nearPoint = Unproject(v_Ndc, -1.0);
    vec3 farPoint = Unproject(v_Ndc, 1.0);
    vec3 direction = normalize(farPoint - nearPoint);
    if (direction.y >= -1e-6)
        discard;

    float travel = -nearPoint.y / direction.y;
    if (travel <= 0.0 || !(travel < 1.0e7))
        discard;

    vec3 hit = nearPoint + direction * travel;
    vec3 cameraPosition = (inverse(u_View) * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
    float viewDistance = length(hit - cameraPosition);
    float fade = 1.0 - smoothstep(kFadeStart, kFadeEnd, viewDistance);
    if (fade <= 0.001)
        discard;

    float minor = GridLine(hit.xz / kMinorSpacing, 1.1);
    float major = GridLine(hit.xz / kMajorSpacing, 1.8);
    float xAxis = 1.0 - smoothstep(0.0, 1.8, abs(hit.z) / max(fwidth(hit.z), 1e-6));
    float zAxis = 1.0 - smoothstep(0.0, 1.8, abs(hit.x) / max(fwidth(hit.x), 1e-6));

    vec3 color = kMinor.rgb;
    float alpha = minor * kMinor.a;
    if (major > 0.0)
    {
        color = mix(color, kMajor.rgb, major);
        alpha = max(alpha, major * kMajor.a);
    }
    if (xAxis > 0.0)
    {
        color = mix(color, kAxisX, xAxis);
        alpha = max(alpha, xAxis * kAxisXAlpha);
    }
    if (zAxis > 0.0)
    {
        color = mix(color, kAxisZ, zAxis);
        alpha = max(alpha, zAxis * kAxisZAlpha);
    }
    if (alpha <= 0.001)
        discard;

    vec4 clip = u_Projection * u_View * vec4(hit, 1.0);
    float depth = clamp((clip.z / clip.w) * 0.5 + 0.5, 0.0, 1.0);
    gl_FragDepth = depth;
    FragColor = vec4(color, alpha * fade);
}
)glsl";
            return source.str();
        }

        std::array<RenderVertex, 3> MakeFullscreenTriangle() noexcept
        {
            constexpr RenderColor white{1.0f, 1.0f, 1.0f, 1.0f};
            return {{
                {{-1.0f, -1.0f, 0.0f}, white, {0.0f, 0.0f}},
                {{ 3.0f, -1.0f, 0.0f}, white, {2.0f, 0.0f}},
                {{-1.0f,  3.0f, 0.0f}, white, {0.0f, 2.0f}}
            }};
        }

        std::array<RenderVertex, 4> MakeGroundQuad(float halfExtent) noexcept
        {
            constexpr RenderColor white{1.0f, 1.0f, 1.0f, 1.0f};
            return {{
                {{-halfExtent, 0.0f, -halfExtent}, white, {0.0f, 0.0f}},
                {{ halfExtent, 0.0f, -halfExtent}, white, {1.0f, 0.0f}},
                {{ halfExtent, 0.0f,  halfExtent}, white, {1.0f, 1.0f}},
                {{-halfExtent, 0.0f,  halfExtent}, white, {0.0f, 1.0f}}
            }};
        }

        void SetError(std::string* error, const std::string& message)
        {
            if (error)
                *error = message;
        }

        struct GizmoMeshData
        {
            std::vector<RenderVertex> Vertices;
            std::vector<std::uint32_t> Indices;

            void Triangle(const Math::Vector3& a, const Math::Vector3& b, const Math::Vector3& c)
            {
                constexpr RenderColor white{1, 1, 1, 1};
                for (const auto& p : {a, b, c})
                {
                    Indices.push_back(static_cast<std::uint32_t>(Vertices.size()));
                    Vertices.push_back({p, white, {0, 0}});
                }
            }

            void Quad(const Math::Vector3& a, const Math::Vector3& b,
                const Math::Vector3& c, const Math::Vector3& d)
            {
                Triangle(a, b, c);
                Triangle(a, c, d);
            }
        };

        constexpr float GizmoPi = 3.14159265358979323846f;

        void GizmoBox(GizmoMeshData& mesh, float start, float end, float radius)
        {
            const Math::Vector3 p[] = {
                {start,-radius,-radius}, {start,radius,-radius}, {start,radius,radius}, {start,-radius,radius},
                {end,-radius,-radius}, {end,radius,-radius}, {end,radius,radius}, {end,-radius,radius}
            };
            mesh.Quad(p[0],p[1],p[2],p[3]);
            mesh.Quad(p[4],p[7],p[6],p[5]);
            for (int i = 0; i < 4; ++i)
                mesh.Quad(p[i],p[(i+1)%4],p[(i+1)%4+4],p[i+4]);
        }

        Math::Vector3 ShaftPoint(float x, float radius, float angle)
        {
            return {x, radius * std::cos(angle), radius * std::sin(angle)};
        }

        GizmoMeshData MakeAxisMesh(bool arrow)
        {
            GizmoMeshData mesh;
            constexpr int segments = 12;
            for (int i = 0; i < segments; ++i)
            {
                const float a = 2 * GizmoPi * i / segments;
                const float b = 2 * GizmoPi * (i + 1) / segments;
                mesh.Quad(ShaftPoint(0.12f,0.018f,a), ShaftPoint(0.12f,0.018f,b),
                    ShaftPoint(0.78f,0.018f,b), ShaftPoint(0.78f,0.018f,a));
                if (arrow)
                {
                    mesh.Triangle(ShaftPoint(0.75f,0.085f,a), ShaftPoint(0.75f,0.085f,b), {1,0,0});
                    mesh.Triangle(ShaftPoint(0.75f,0.085f,b), ShaftPoint(0.75f,0.085f,a), {0.75f,0,0});
                }
            }
            if (!arrow)
                GizmoBox(mesh, 0.78f, 1.0f, 0.075f);
            return mesh;
        }

        GizmoMeshData MakeRingMesh()
        {
            GizmoMeshData mesh;
            auto point = [](float around, float tube) -> Math::Vector3 {
                const float radius = 1.0f + 0.018f * std::cos(tube);
                return {0.018f * std::sin(tube), radius * std::cos(around), radius * std::sin(around)};
            };
            for (int i = 0; i < 64; ++i)
                for (int j = 0; j < 8; ++j)
                {
                    const float a = 2 * GizmoPi * i / 64, b = 2 * GizmoPi * (i+1) / 64;
                    const float c = 2 * GizmoPi * j / 8, d = 2 * GizmoPi * (j+1) / 8;
                    mesh.Quad(point(a,c), point(b,c), point(b,d), point(a,d));
                }
            return mesh;
        }
    }

    std::size_t ViewportEnvironmentResourceHandles::Count() const noexcept
    {
        return (SkyShader ? 1u : 0u) + (GroundShader ? 1u : 0u) + (GridShader ? 1u : 0u) +
            (SkyMaterial ? 1u : 0u) + (GroundMaterial ? 1u : 0u) + (GridMaterial ? 1u : 0u) +
            (FullscreenMesh ? 1u : 0u) + (GroundMesh ? 1u : 0u);
    }

    bool ViewportEnvironmentResourceHandles::IsComplete() const noexcept
    {
        return Count() == 8;
    }

    ViewportEnvironmentResourceHandles ViewportRenderer::GetEnvironmentResourceHandles() const noexcept
    {
        return {
            .SkyShader = m_SkyShader,
            .GroundShader = m_GroundShader,
            .GridShader = m_GridShader,
            .SkyMaterial = m_SkyMaterial,
            .GroundMaterial = m_GroundMaterial,
            .GridMaterial = m_GridMaterial,
            .FullscreenMesh = m_FullscreenMesh,
            .GroundMesh = m_GroundMesh
        };
    }

    bool ViewportEnvironmentSettings::IsValid() const noexcept
    {
        if (!IsValidColor(SkyZenithColor) || !IsValidColor(SkyHorizonColor) ||
            !IsValidColor(SkyBelowHorizonColor) || !IsValidColor(GroundColor) ||
            !IsValidColor(GridMinorColor) || !IsValidColor(GridMajorColor) ||
            !IsValidColor(AxisXColor) || !IsValidColor(AxisZColor))
            return false;
        if (!std::isfinite(GroundHalfExtent) || GroundHalfExtent <= 0.0f ||
            !std::isfinite(GroundFadeStart) || GroundFadeStart < 0.0f ||
            GroundFadeStart >= GroundHalfExtent)
            return false;
        if (!std::isfinite(GridMinorSpacing) || GridMinorSpacing <= 0.0f ||
            !std::isfinite(GridMajorSpacing) || GridMajorSpacing < GridMinorSpacing)
            return false;
        if (!std::isfinite(GridFadeStart) || GridFadeStart < 0.0f ||
            !std::isfinite(GridFadeEnd) || GridFadeEnd <= GridFadeStart)
            return false;
        const auto finiteVector = [](const Math::Vector3& value) {
            return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
        };
        const float directionLengthSquared = glm::dot(SunDirection, SunDirection);
        if (!finiteVector(SunDirection) || !std::isfinite(directionLengthSquared) ||
            directionLengthSquared < 1e-8f ||
            !finiteVector(SunColor) || !finiteVector(AmbientColor) ||
            glm::any(glm::lessThan(SunColor, Math::Vector3{0.0f})) ||
            glm::any(glm::lessThan(AmbientColor, Math::Vector3{0.0f})) ||
            ShadowMapSize <= 0 || ShadowMapSize > 8192 ||
            !std::isfinite(4.0f * ShadowExtent) || ShadowExtent <= 0.1f)
            return false;
        if (!std::isfinite(ShadowBias) || ShadowBias < 0.0f || ShadowBias > 0.5f ||
            !std::isfinite(ShadowStrength) || ShadowStrength < 0.0f || ShadowStrength > 1.0f ||
            !PostProcess.IsValid())
            return false;
        return true;
    }

    float ViewportEnvironmentSettings::ComputeGridFade(float distance) const noexcept
    {
        if (!std::isfinite(distance) || distance >= GridFadeEnd)
            return 0.0f;
        if (distance <= GridFadeStart)
            return 1.0f;
        const float span = GridFadeEnd - GridFadeStart;
        if (!std::isfinite(span) || span <= 0.0f)
            return 0.0f;
        const float t = std::clamp((distance - GridFadeStart) / span, 0.0f, 1.0f);
        return 1.0f - t * t * (3.0f - 2.0f * t);
    }

    float ViewportEnvironmentSettings::ComputeGroundFade(float radialDistance) const noexcept
    {
        if (!std::isfinite(radialDistance) || radialDistance >= GroundHalfExtent)
            return 0.0f;
        if (radialDistance <= GroundFadeStart)
            return 1.0f;
        const float span = GroundHalfExtent - GroundFadeStart;
        if (!std::isfinite(span) || span <= 0.0f)
            return 0.0f;
        const float t = std::clamp((radialDistance - GroundFadeStart) / span, 0.0f, 1.0f);
        return 1.0f - t * t * (3.0f - 2.0f * t);
    }

    bool ViewportRenderer::CreateEnvironmentShader(
        Renderer& renderer,
        std::string_view vertexSource,
        std::string_view fragmentSource,
        ShaderHandle& shader,
        std::string& error)
    {
        if (m_ShaderCreationCallback)
            return m_ShaderCreationCallback(
                renderer, vertexSource, fragmentSource, shader, &error);
        return renderer.CreateShader(vertexSource, fragmentSource, shader, &error);
    }

    void ViewportRenderer::TryDestroyResources(Renderer& renderer) noexcept
    {
        DestroyCameraPreviewTarget(renderer);
        DestroyPhysicsDebugResources(renderer);
        DestroyGizmoResources(renderer);
        if (renderer.IsReady())
        {
            if (m_ShadowMap)
                renderer.DestroyRenderTarget(m_ShadowMap);
            if (m_PostProcessSceneTarget)
                renderer.DestroyRenderTarget(m_PostProcessSceneTarget);
            if (m_SkyMaterial)
                renderer.DestroyMaterial(m_SkyMaterial);
            if (m_GroundMaterial)
                renderer.DestroyMaterial(m_GroundMaterial);
            if (m_GridMaterial)
                renderer.DestroyMaterial(m_GridMaterial);
            if (m_SkyShader)
                (void)renderer.DestroyShader(m_SkyShader);
            if (m_GroundShader)
                (void)renderer.DestroyShader(m_GroundShader);
            if (m_GridShader)
                (void)renderer.DestroyShader(m_GridShader);
            if (m_FullscreenMesh)
                renderer.DestroyMesh(m_FullscreenMesh);
            if (m_GroundMesh)
                renderer.DestroyMesh(m_GroundMesh);
        }
        m_SkyMaterial = {};
        m_GroundMaterial = {};
        m_GridMaterial = {};
        m_SkyShader = {};
        m_GroundShader = {};
        m_GridShader = {};
        m_FullscreenMesh = {};
        m_GroundMesh = {};
        m_ShadowMap = {};
        m_PostProcessSceneTarget = {};
        m_EnvironmentReady = false;
    }

    void ViewportRenderer::DestroyPhysicsDebugResources(Renderer& renderer) noexcept
    {
        if (renderer.IsReady())
        {
            if (m_PhysicsDebugMaterial)
                renderer.DestroyMaterial(m_PhysicsDebugMaterial);
            if (m_PhysicsDebugMesh)
                renderer.DestroyMesh(m_PhysicsDebugMesh);
            if (m_PhysicsDebugShader)
                (void)renderer.DestroyShader(m_PhysicsDebugShader);
        }
        m_PhysicsDebugShader = {};
        m_PhysicsDebugMaterial = {};
        m_PhysicsDebugMesh = {};
        m_PhysicsDebugCapacity = 0;
        m_PhysicsDebugReady = false;
    }

    void ViewportRenderer::DestroyGizmoResources(Renderer& renderer) noexcept
    {
        if (renderer.IsReady())
        {
            for (const auto material : m_GizmoMaterials)
                if (material) renderer.DestroyMaterial(material);
            for (const auto mesh : m_GizmoMeshes)
                if (mesh) renderer.DestroyMesh(mesh);
            if (m_GizmoShader)
                (void)renderer.DestroyShader(m_GizmoShader);
        }
        m_GizmoMaterials = {};
        m_GizmoMeshes = {};
        m_GizmoShader = {};
        m_GizmoReady = false;
    }

    bool ViewportRenderer::InitializeGizmo(Renderer& renderer, std::string& error)
    {
        constexpr const char* vertex = R"glsl(
#version 330 core
layout(location=0) in vec3 a_Position;
uniform mat4 u_Model;
uniform mat4 u_View;
uniform mat4 u_Projection;
void main() { gl_Position = u_Projection * u_View * u_Model * vec4(a_Position, 1.0); }
)glsl";
        constexpr const char* fragment = R"glsl(
#version 330 core
uniform vec4 u_Tint;
out vec4 FragColor;
void main() { FragColor = u_Tint; }
)glsl";
        if (!renderer.CreateShader(vertex, fragment, m_GizmoShader, &error))
            return false;

        auto translate = MakeAxisMesh(true);
        auto ring = MakeRingMesh();
        auto scale = MakeAxisMesh(false);
        GizmoMeshData center;
        GizmoBox(center, -0.09f, 0.09f, 0.09f);
        const GizmoMeshData* meshes[]{&translate, &ring, &scale, &center};
        for (std::size_t i = 0; i < m_GizmoMeshes.size(); ++i)
        {
            if (!renderer.CreateMesh(meshes[i]->Vertices, meshes[i]->Indices, m_GizmoMeshes[i], &error))
            {
                DestroyGizmoResources(renderer);
                return false;
            }
        }
        constexpr RenderColor colors[]{
            {0.85f,0.16f,0.14f,1}, {0.18f,0.75f,0.22f,1}, {0.18f,0.42f,0.95f,1},
            {1,0.48f,0.40f,1}, {0.48f,1,0.50f,1}, {0.48f,0.68f,1,1},
            {1,0.80f,0.18f,1}, {0.75f,0.75f,0.75f,1}, {1,1,1,1}
        };
        for (std::size_t i = 0; i < m_GizmoMaterials.size(); ++i)
        {
            if (!renderer.CreateMaterial({m_GizmoShader, colors[i], {}}, m_GizmoMaterials[i], &error))
            {
                DestroyGizmoResources(renderer);
                return false;
            }
        }
        m_GizmoReady = true;
        return true;
    }

    bool ViewportRenderer::InitializePhysicsDebug(Renderer& renderer, std::string& error)
    {
        constexpr const char* vertex = R"glsl(
#version 330 core
layout(location=0) in vec3 a_Position;
layout(location=1) in vec4 a_Color;
uniform mat4 u_Model;
uniform mat4 u_View;
uniform mat4 u_Projection;
out vec4 v_Color;
void main()
{
    v_Color = a_Color;
    gl_Position = u_Projection * u_View * u_Model * vec4(a_Position, 1.0);
}
)glsl";
        constexpr const char* fragment = R"glsl(
#version 330 core
in vec4 v_Color;
uniform vec4 u_Tint;
out vec4 FragColor;
void main() { FragColor = v_Color * u_Tint; }
)glsl";
        if (!renderer.CreateShader(vertex, fragment, m_PhysicsDebugShader, &error))
            return false;
        if (!renderer.CreateMaterial(
                {m_PhysicsDebugShader, RenderColor{1.0f, 1.0f, 1.0f, 1.0f}, {}},
                m_PhysicsDebugMaterial, &error))
        {
            DestroyPhysicsDebugResources(renderer);
            return false;
        }
        constexpr std::size_t initialCapacity = 2048;
        std::vector<RenderVertex> vertices(initialCapacity);
        std::vector<std::uint32_t> indices(initialCapacity);
        std::iota(indices.begin(), indices.end(), 0u);
        if (!renderer.CreateMesh(vertices, indices, m_PhysicsDebugMesh, MeshPrimitive::Lines, &error))
        {
            DestroyPhysicsDebugResources(renderer);
            return false;
        }
        m_PhysicsDebugCapacity = initialCapacity;
        m_PhysicsDebugReady = true;
        return true;
    }

    void ViewportRenderer::DestroyCameraPreviewTarget(Renderer& renderer) noexcept
    {
        if (renderer.IsReady() && m_CameraPreviewTarget)
            renderer.DestroyRenderTarget(m_CameraPreviewTarget);
        m_CameraPreviewTarget = {};
        m_CameraPreviewValid = false;
    }

    void ViewportRenderer::ClearCameraPreview(Renderer&) noexcept
    {
        m_CameraPreviewValid = false;
    }

    bool ViewportRenderer::GetCameraPreviewView(Renderer& renderer, RenderTargetView& view) const noexcept
    {
        view = {};
        if (!m_CameraPreviewValid || !renderer.IsReady() || !m_CameraPreviewTarget)
            return false;
        return renderer.GetRenderTargetView(m_CameraPreviewTarget, view);
    }

    bool ViewportRenderer::DrawDebugLines(
        Renderer& renderer, const std::vector<RenderVertex>& vertices,
        const Math::Matrix4& view, const Math::Matrix4& projection) noexcept
    {
        if (vertices.empty())
            return true;
        if (!m_PhysicsDebugReady || !m_PhysicsDebugMesh || !m_PhysicsDebugMaterial)
            return true;
        if (vertices.size() > m_PhysicsDebugCapacity)
        {
            std::size_t capacity = std::max<std::size_t>(m_PhysicsDebugCapacity, 2048);
            while (capacity < vertices.size())
                capacity *= 2;
            std::vector<RenderVertex> padded(capacity);
            std::vector<std::uint32_t> indices(capacity);
            std::iota(indices.begin(), indices.end(), 0u);
            MeshHandle mesh;
            std::string error;
            if (!renderer.CreateMesh(padded, indices, mesh, MeshPrimitive::Lines, &error))
                return false;
            if (m_PhysicsDebugMesh)
                renderer.DestroyMesh(m_PhysicsDebugMesh);
            m_PhysicsDebugMesh = mesh;
            m_PhysicsDebugCapacity = capacity;
        }
        std::vector<RenderVertex> padded(m_PhysicsDebugCapacity);
        std::copy(vertices.begin(), vertices.end(), padded.begin());
        const RenderVertex filler = vertices.back();
        std::fill(padded.begin() + static_cast<std::ptrdiff_t>(vertices.size()), padded.end(), filler);
        if (!renderer.UpdateMeshVertices(m_PhysicsDebugMesh, padded))
            return false;
        return renderer.DrawMesh(
            m_PhysicsDebugMesh, m_PhysicsDebugMaterial, Math::Matrix4{1.0f}, view, projection,
            DrawState{
                .DepthTest = true,
                .DepthWrite = false,
                .Blend = true,
                .CullBackFace = false,
                .PolygonOffset = false
            });
    }

    bool ViewportRenderer::DrawPhysicsDebug(
        Renderer& renderer, const Scene& scene,
        const Math::Matrix4& view, const Math::Matrix4& projection) noexcept
    {
        if (!m_PhysicsDebugReady || !m_PhysicsDebugMesh || !m_PhysicsDebugMaterial)
            return true;
        constexpr RenderColor staticColor{0.30f, 0.88f, 0.46f, 1.0f};
        constexpr RenderColor kinematicColor{1.0f, 0.68f, 0.16f, 1.0f};
        constexpr RenderColor dynamicColor{0.22f, 0.76f, 1.0f, 1.0f};
        std::vector<RenderVertex> vertices;
        scene.GetRegistry().Each<RigidBodyComponent, Transform>(
            [&](Entity entity, const RigidBodyComponent& body, const Transform&) {
                if (!PhysicsWorld::IsValidRigidBody(body))
                    return;
                std::vector<PhysicsDebugLine> lines;
                try
                {
                    lines = BuildColliderDebugLines(body, scene.GetWorldTransform(entity));
                }
                catch (const std::exception&)
                {
                    return;
                }
                const RenderColor color = body.Kinematic ? kinematicColor :
                    body.Mass == 0.0f ? staticColor : dynamicColor;
                for (const PhysicsDebugLine& line : lines)
                {
                    vertices.push_back({line.Start, color, {0.0f, 0.0f}});
                    vertices.push_back({line.End, color, {0.0f, 0.0f}});
                }
            });
        return DrawDebugLines(renderer, vertices, view, projection);
    }

    bool ViewportRenderer::DrawCameraDebug(
        Renderer& renderer, const Scene& scene, const std::vector<Entity>& selections,
        float aspectRatio, const Math::Matrix4& view, const Math::Matrix4& projection) noexcept
    {
        if (!m_PhysicsDebugReady || !m_PhysicsDebugMesh || !m_PhysicsDebugMaterial)
            return true;
        std::vector<CameraDebugLine> lines;
        try
        {
            lines = BuildSceneCameraDebugLines(scene, selections, aspectRatio);
        }
        catch (const std::exception&)
        {
            return true;
        }
        if (lines.empty())
            return true;
        std::vector<RenderVertex> vertices;
        vertices.reserve(lines.size() * 2);
        for (const CameraDebugLine& line : lines)
        {
            vertices.push_back({line.Start, line.Color, {0.0f, 0.0f}});
            vertices.push_back({line.End, line.Color, {0.0f, 0.0f}});
        }
        return DrawDebugLines(renderer, vertices, view, projection);
    }

    bool ViewportRenderer::DrawGizmo(
        Renderer& renderer, const Scene& scene, Entity selection, const ViewportController& controller) noexcept
    {
        return DrawGizmo(renderer, scene, std::vector<Entity>{selection}, controller);
    }

    bool ViewportRenderer::DrawGizmo(
        Renderer& renderer, const Scene& scene, const std::vector<Entity>& selections,
        const ViewportController& controller) noexcept
    {
        GizmoFrame frame;
        if (!m_GizmoReady || selections.empty() ||
            !TransformGizmo::MakeFrame(scene, selections, controller.GetCamera(), controller.GetGizmoSpace(), frame))
            return true;

        constexpr GizmoHandle axes[]{GizmoHandle::X, GizmoHandle::Y, GizmoHandle::Z};
        constexpr float halfPi = GizmoPi * 0.5f;
        const Math::Matrix4 identity{1.0f};
        const auto basis = glm::translate(identity, frame.Pivot) * glm::mat4_cast(frame.Orientation);
        const auto size = glm::scale(identity, Math::Vector3{frame.Size});
        const auto& camera = controller.GetCamera();
        const auto tool = controller.GetGizmoTool();
        const auto top = controller.GetActiveHandle() != GizmoHandle::None
            ? controller.GetActiveHandle() : controller.GetHoveredHandle();
        auto draw = [&](GizmoHandle handle, bool overlay) {
            const int index = handle == GizmoHandle::X ? 0 : handle == GizmoHandle::Y ? 1 : 2;
            auto orientation = identity;
            if (handle == GizmoHandle::Y)
                orientation = glm::rotate(identity, halfPi, Math::Vector3{0,0,1});
            else if (handle == GizmoHandle::Z)
                orientation = glm::rotate(identity, -halfPi, Math::Vector3{0,1,0});
            const bool center = handle == GizmoHandle::Center;
            const auto mesh = m_GizmoMeshes[center ? 3 : tool == GizmoTool::Translate ? 0 :
                tool == GizmoTool::Rotate ? 1 : 2];
            const int material = overlay
                ? (controller.GetActiveHandle() != GizmoHandle::None ? 6 : center ? 8 : index + 3)
                : (center ? 7 : index);
            const DrawState state = overlay
                ? DrawState{.DepthTest=false, .DepthWrite=false, .Blend=true}
                : DrawState{};
            return renderer.DrawMesh(mesh, m_GizmoMaterials[material], basis * orientation * size,
                camera.GetViewMatrix(), camera.GetProjectionMatrix(), state);
        };
        for (const auto axis : axes)
            if (axis != top && !draw(axis, false))
                return false;
        if (tool == GizmoTool::Scale && top != GizmoHandle::Center && !draw(GizmoHandle::Center, false))
            return false;
        return top == GizmoHandle::None || draw(top, true);
    }

    bool ViewportRenderer::Initialize(Renderer& renderer, std::string* error)
    {
        return Initialize(renderer, ViewportEnvironmentSettings{}, error);
    }

    bool ViewportRenderer::Initialize(
        Renderer& renderer,
        const ViewportEnvironmentSettings& settings,
        std::string* error)
    {
        if (error)
            error->clear();
        if (!renderer.IsReady())
        {
            SetError(error, "Viewport renderer requires an initialized Renderer.");
            return false;
        }
        if (m_Initialized)
        {
            SetError(error, "Viewport renderer is already initialized.");
            return false;
        }

        // Baseline clear + scene rendering remains usable even if environment resources
        // cannot be created, so callers can keep the viewport safe while reporting failure.
        m_Initialized = true;
        m_EnvironmentReady = false;
        m_Settings = settings;
        if (!settings.IsValid())
        {
            SetError(error, "Viewport environment settings are invalid.");
            return false;
        }

        std::string resourceError;
        const auto fullscreenVertices = MakeFullscreenTriangle();
        const std::array<std::uint32_t, 3> fullscreenIndices{0, 1, 2};
        if (!renderer.CreateMesh(
                fullscreenVertices, fullscreenIndices, m_FullscreenMesh, &resourceError))
        {
            SetError(error, "Could not create viewport fullscreen mesh: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }
        const auto groundVertices = MakeGroundQuad(settings.GroundHalfExtent);
        const std::array<std::uint32_t, 6> groundIndices{0, 1, 2, 0, 2, 3};
        if (!renderer.CreateMesh(groundVertices, groundIndices, m_GroundMesh, &resourceError))
        {
            SetError(error, "Could not create viewport ground mesh: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }

        const std::string skyFragment = BuildSkyFragmentShader(settings);
        if (!CreateEnvironmentShader(
                renderer, SkyVertexShaderSource, skyFragment, m_SkyShader, resourceError))
        {
            SetError(error, "Could not create viewport sky shader: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }
        const std::string groundFragment = BuildGroundFragmentShader(settings);
        if (!CreateEnvironmentShader(
                renderer, GroundVertexShaderSource, groundFragment, m_GroundShader, resourceError))
        {
            SetError(error, "Could not create viewport ground shader: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }
        const std::string gridFragment = BuildGridFragmentShader(settings);
        if (!CreateEnvironmentShader(
                renderer, GridVertexShaderSource, gridFragment, m_GridShader, resourceError))
        {
            SetError(error, "Could not create viewport grid shader: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }

        constexpr MaterialDescription whiteMaterial{
            .Shader = {},
            .Tint = RenderColor{1.0f, 1.0f, 1.0f, 1.0f},
            .Texture = {}
        };
        auto material = whiteMaterial;
        material.Shader = m_SkyShader;
        if (!renderer.CreateMaterial(material, m_SkyMaterial, &resourceError))
        {
            SetError(error, "Could not create viewport sky material: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }
        material.Shader = m_GroundShader;
        if (!renderer.CreateMaterial(material, m_GroundMaterial, &resourceError))
        {
            SetError(error, "Could not create viewport ground material: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }
        material.Shader = m_GridShader;
        if (!renderer.CreateMaterial(material, m_GridMaterial, &resourceError))
        {
            SetError(error, "Could not create viewport grid material: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }

        if (!renderer.CreateShadowMap(settings.ShadowMapSize, settings.ShadowMapSize, m_ShadowMap, &resourceError))
        {
            SetError(error, "Could not create viewport shadow map: " + resourceError);
            TryDestroyResources(renderer);
            return false;
        }
        m_EnvironmentReady = true;
        if (!InitializeGizmo(renderer, resourceError))
        {
            DestroyGizmoResources(renderer);
            SetError(error, "Could not create viewport gizmo resources: " + resourceError);
            return false;
        }
        if (!InitializePhysicsDebug(renderer, resourceError))
        {
            TryDestroyResources(renderer);
            SetError(error, "Could not create viewport physics debug resources: " + resourceError);
            return false;
        }
        return true;
    }

    void ViewportRenderer::Shutdown(Renderer& renderer) noexcept
    {
        TryDestroyResources(renderer);
        m_ShaderCreationCallback = {};
        m_Initialized = false;
    }

    bool ViewportRenderer::Render(
        Renderer& renderer,
        RenderTargetHandle target,
        const Scene* scene,
        const ViewportController& controller,
        std::string* error,
        Entity selection,
        const std::vector<Entity>* selections,
        bool physicsDebug,
        bool showCameraVisualization,
        float cameraAspectRatio,
        const std::vector<Entity>* hiddenEntities) noexcept
    {
        if (error)
            error->clear();
        if (!m_Initialized)
        {
            SetError(error, "Viewport renderer is not initialized.");
            return false;
        }
        if (!renderer.IsReady() || !renderer.HasRenderTarget(target))
        {
            SetError(error, "Viewport render target is unavailable.");
            return false;
        }
        const EditorCamera& camera = controller.GetCamera();
        const bool litMode = m_RenderMode == ViewportRenderMode::Lit;
        const bool wireframeMode = m_RenderMode == ViewportRenderMode::Wireframe;
        SceneDrawSettings lighting;
        if (m_EnvironmentReady && litMode)
        {
            lighting.Enabled = true;
            lighting.AmbientColor = m_Settings.AmbientColor;
            lighting.DirectionalDirection = glm::normalize(m_Settings.SunDirection);
            lighting.DirectionalColor = m_Settings.SunColor;
            lighting.ShadowBias = m_Settings.ShadowBias;
            lighting.ShadowStrength = m_Settings.ShadowStrength;
            if (m_ShadowsEnabled && scene && m_ShadowMap)
            {
                const float extent = m_Settings.ShadowExtent;
                const Math::Vector3 center = camera.GetPivot();
                const Math::Vector3 up = std::abs(lighting.DirectionalDirection.y) > 0.99f
                    ? Math::Vector3{0.0f, 0.0f, 1.0f} : Math::Vector3{0.0f, 1.0f, 0.0f};
                const auto lightView = glm::lookAt(
                    center - lighting.DirectionalDirection * (2.0f * extent), center, up);
                const auto lightProjection = glm::ortho(
                    -extent, extent, -extent, extent, 0.1f, 4.0f * extent);
                lighting.ShadowMatrix = lightProjection * lightView;
                if (!renderer.DrawDirectionalShadows(m_ShadowMap, *scene, lightView, lightProjection, hiddenEntities))
                {
                    SetError(error, "Could not render the viewport directional shadow map before the scene target.");
                    return false;
                }
                lighting.ShadowMap = m_ShadowMap;
            }
        }
        RenderTargetHandle renderTarget = target;
        if (m_Settings.PostProcess.Enabled)
        {
            RenderTargetView outputView;
            if (!renderer.GetRenderTargetView(target, outputView))
            {
                SetError(error, "The viewport target cannot be used as a post-processing destination.");
                return false;
            }
            std::string targetError;
            if (!m_PostProcessSceneTarget || !renderer.HasRenderTarget(m_PostProcessSceneTarget))
            {
                if (!renderer.CreateRenderTarget(
                        outputView.Width, outputView.Height, m_PostProcessSceneTarget, &targetError))
                {
                    SetError(error, "Could not create viewport post-processing target: " + targetError);
                    return false;
                }
            }
            else if (!renderer.ResizeRenderTarget(
                    m_PostProcessSceneTarget, outputView.Width, outputView.Height, &targetError))
            {
                SetError(error, "Could not resize viewport post-processing target: " + targetError);
                return false;
            }
            renderTarget = m_PostProcessSceneTarget;
        }
        if (!renderer.BeginRenderTarget(renderTarget, ViewportClearColor))
        {
            SetError(error, "Could not begin the viewport render target.");
            return false;
        }

        const Math::Matrix4& view = camera.GetViewMatrix();
        const Math::Matrix4& projection = camera.GetProjectionMatrix();
        const Math::Matrix4 identity{1.0f};
        bool drawSucceeded = true;

        auto failRender = [&](const std::string& message) {
            if (drawSucceeded)
            {
                drawSucceeded = false;
                SetError(error, message);
            }
        };

        if (m_EnvironmentReady)
        {
            // Pass order: sky (depth off/write off) -> scene -> ground -> grid.
            if (m_ShowSky && !renderer.DrawMesh(
                    m_FullscreenMesh, m_SkyMaterial, identity, view, projection,
                    DrawState{false, false, false}))
            {
                failRender("Could not draw the viewport sky pass.");
            }
            if (drawSucceeded && scene)
            {
                (void)renderer.DrawScene(*scene, view, projection, lighting, wireframeMode, hiddenEntities);
            }
            if (drawSucceeded && m_ShowGround && !renderer.DrawMesh(
                    m_GroundMesh, m_GroundMaterial, identity, view, projection,
                    DrawState{
                        .DepthTest = true,
                        .DepthWrite = true,
                        .Blend = true,
                        .CullBackFace = false,
                        .PolygonOffset = true,
                        .PolygonOffsetFactor = 1.0f,
                        .PolygonOffsetUnits = 1.0f,
                        .Wireframe = wireframeMode
                    }, lighting))
            {
                failRender("Could not draw the viewport ground pass.");
            }
            if (drawSucceeded && m_ShowGrid && !renderer.DrawMesh(
                    m_FullscreenMesh, m_GridMaterial, identity, view, projection,
                    DrawState{
                        .DepthTest = true,
                        .DepthWrite = false,
                        .Blend = true,
                        .CullBackFace = false,
                        .PolygonOffset = false,
                        .PolygonOffsetFactor = 0.0f,
                        .PolygonOffsetUnits = 0.0f
                    }))
            {
                failRender("Could not draw the viewport grid pass.");
            }
        }
        else if (scene)
        {
            // Fallback when environment resources failed to initialize.
            (void)renderer.DrawScene(*scene, view, projection, SceneDrawSettings{}, wireframeMode, hiddenEntities);
        }

        if (drawSucceeded && scene && physicsDebug && !DrawPhysicsDebug(renderer, *scene, view, projection))
            failRender("Could not draw the physics debug overlay.");

        if (drawSucceeded && scene && showCameraVisualization)
        {
            std::vector<Entity> effectiveSelections;
            if (selections && !selections->empty())
                effectiveSelections = *selections;
            else if (selection)
                effectiveSelections.push_back(selection);
            const float aspect = std::isfinite(cameraAspectRatio) && cameraAspectRatio > 0.0f
                ? cameraAspectRatio : (16.0f / 9.0f);
            if (!DrawCameraDebug(renderer, *scene, effectiveSelections, aspect, view, projection))
                failRender("Could not draw the camera visualization overlay.");
        }

        if (drawSucceeded && scene)
        {
            const bool gizmoDrawn = selections && !selections->empty()
                ? DrawGizmo(renderer, *scene, *selections, controller)
                : DrawGizmo(renderer, *scene, selection, controller);
            if (!gizmoDrawn)
                failRender("Could not draw the viewport gizmo.");
        }

        const bool ended = renderer.EndRenderTarget();
        if (!ended && drawSucceeded)
            SetError(error, "Could not end the viewport render target.");
        if (!drawSucceeded || !ended)
            return false;
        if (m_Settings.PostProcess.Enabled)
        {
            std::string postError;
            if (!renderer.PostProcess(
                    m_PostProcessSceneTarget, target, m_Settings.PostProcess, &postError))
            {
                SetError(error, "Could not apply viewport post-processing: " + postError);
                return false;
            }
        }
        return true;
    }

    bool ViewportRenderer::RenderCameraPreview(
        Renderer& renderer,
        const Scene& scene,
        Entity cameraEntity,
        int width,
        int height,
        std::string* error) noexcept
    {
        if (error)
            error->clear();
        m_CameraPreviewValid = false;
        if (!m_Initialized)
        {
            SetError(error, "Viewport renderer is not initialized.");
            return false;
        }
        if (!renderer.IsReady())
        {
            SetError(error, "Camera preview requires an initialized Renderer.");
            return false;
        }
        if (width <= 0 || height <= 0)
        {
            SetError(error, "Camera preview dimensions must be positive.");
            return false;
        }
        const auto& registry = scene.GetRegistry();
        if (!cameraEntity || !registry.IsAlive(cameraEntity) ||
            !registry.Has<CameraComponent>(cameraEntity) || !registry.Has<Transform>(cameraEntity))
        {
            SetError(error, "Selected entity does not have a valid CameraComponent.");
            return false;
        }

        const CameraComponent& component = registry.Get<CameraComponent>(cameraEntity);
        const float aspect = static_cast<float>(width) / static_cast<float>(height);
        if (!IsValidCameraDebugSettings(component, aspect))
        {
            SetError(error, "Camera preview settings are invalid.");
            return false;
        }

        Camera previewCamera;
        try
        {
            if (component.Orthographic)
                previewCamera.SetOrthographic(
                    component.OrthographicHeight, aspect, component.NearPlane, component.FarPlane);
            else
                previewCamera.SetPerspective(
                    component.VerticalFovDegrees, aspect, component.NearPlane, component.FarPlane);
        }
        catch (const std::exception& ex)
        {
            SetError(error, std::string("Invalid camera projection: ") + ex.what());
            return false;
        }

        Math::Matrix4 world;
        try
        {
            world = scene.GetWorldTransform(cameraEntity);
        }
        catch (const std::exception& ex)
        {
            SetError(error, std::string("Invalid camera transform: ") + ex.what());
            return false;
        }
        Math::Matrix4 basis;
        if (!ComputeCameraBasis(world, basis))
        {
            SetError(error, "Camera transform is degenerate or non-finite.");
            return false;
        }

        std::string targetError;
        if (!m_CameraPreviewTarget || !renderer.HasRenderTarget(m_CameraPreviewTarget))
        {
            if (!renderer.CreateRenderTarget(width, height, m_CameraPreviewTarget, &targetError))
            {
                SetError(error, "Could not create camera preview render target: " + targetError);
                return false;
            }
        }
        else
        {
            RenderTargetView current;
            if (!renderer.GetRenderTargetView(m_CameraPreviewTarget, current) ||
                current.Width != width || current.Height != height)
            {
                if (!renderer.ResizeRenderTarget(m_CameraPreviewTarget, width, height, &targetError))
                {
                    SetError(error, "Could not resize camera preview render target: " + targetError);
                    return false;
                }
            }
        }

        SceneDrawSettings lighting;
        if (m_EnvironmentReady)
        {
            lighting.Enabled = true;
            lighting.AmbientColor = m_Settings.AmbientColor;
            lighting.DirectionalDirection = glm::normalize(m_Settings.SunDirection);
            lighting.DirectionalColor = m_Settings.SunColor;
            lighting.ShadowBias = m_Settings.ShadowBias;
            lighting.ShadowStrength = m_Settings.ShadowStrength;
            if (m_ShadowMap)
            {
                const float extent = m_Settings.ShadowExtent;
                const Math::Vector3 center{basis[3]};
                const Math::Vector3 up = std::abs(lighting.DirectionalDirection.y) > 0.99f
                    ? Math::Vector3{0.0f, 0.0f, 1.0f} : Math::Vector3{0.0f, 1.0f, 0.0f};
                const auto lightView = glm::lookAt(
                    center - lighting.DirectionalDirection * (2.0f * extent), center, up);
                const auto lightProjection = glm::ortho(
                    -extent, extent, -extent, extent, 0.1f, 4.0f * extent);
                lighting.ShadowMatrix = lightProjection * lightView;
                if (renderer.DrawDirectionalShadows(m_ShadowMap, scene, lightView, lightProjection))
                    lighting.ShadowMap = m_ShadowMap;
            }
        }

        if (!renderer.BeginRenderTarget(m_CameraPreviewTarget, ViewportClearColor))
        {
            SetError(error, "Could not begin the camera preview render target.");
            return false;
        }

        const Math::Matrix4 view = glm::inverse(basis);
        const Math::Matrix4& projection = previewCamera.GetProjectionMatrix();
        const Math::Matrix4 identity{1.0f};
        bool drawOk = true;
        if (m_EnvironmentReady && m_FullscreenMesh && m_SkyMaterial)
        {
            if (!renderer.DrawMesh(
                    m_FullscreenMesh, m_SkyMaterial, identity, view, projection,
                    DrawState{false, false, false}))
            {
                drawOk = false;
                SetError(error, "Could not draw camera preview sky pass.");
            }
        }
        if (drawOk)
            (void)renderer.DrawScene(scene, view, projection, lighting);

        const bool ended = renderer.EndRenderTarget();
        if (!ended && drawOk)
            SetError(error, "Could not end the camera preview render target.");
        if (!drawOk || !ended)
            return false;

        m_CameraPreviewValid = true;
        return true;
    }
}
