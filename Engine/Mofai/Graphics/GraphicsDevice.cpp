#include "GraphicsDevice.h"

#include <SDL3/SDL.h>
#include <glad/gl.h>
#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstddef>
#include <atomic>
#include <cmath>
#include <limits>
#include <string>
#include <unordered_map>
#include <utility>

namespace Mofai
{
    namespace
    {
        std::uint64_t NextResourceId() noexcept
        {
            static std::atomic<std::uint64_t> next{1};
            auto id = next.fetch_add(1, std::memory_order_relaxed);
            if (id == 0)
                id = next.fetch_add(1, std::memory_order_relaxed);
            return id;
        }

        void ClearGraphicsErrors() noexcept
        {
            while (glGetError() != GL_NO_ERROR)
            {
            }
        }

        struct MeshObjects
        {
            GLuint VertexArray = 0;
            GLuint VertexBuffer = 0;
            GLuint IndexBuffer = 0;
            GLsizei IndexCount = 0;
            std::size_t VertexCount = 0;
            GLenum Primitive = GL_TRIANGLES;
            MeshBounds Bounds;
        };

        MeshBounds ComputeMeshBounds(std::span<const GraphicsVertex> vertices) noexcept
        {
            MeshBounds bounds{vertices.front().Position, vertices.front().Position};
            for (const auto& vertex : vertices)
            {
                bounds.Min.x = std::min(bounds.Min.x, vertex.Position.x);
                bounds.Min.y = std::min(bounds.Min.y, vertex.Position.y);
                bounds.Min.z = std::min(bounds.Min.z, vertex.Position.z);
                bounds.Max.x = std::max(bounds.Max.x, vertex.Position.x);
                bounds.Max.y = std::max(bounds.Max.y, vertex.Position.y);
                bounds.Max.z = std::max(bounds.Max.z, vertex.Position.z);
            }
            return bounds;
        }

        struct SavedGraphicsState
        {
            GLboolean DepthTest = GL_FALSE;
            GLboolean DepthWrite = GL_TRUE;
            GLboolean Blend = GL_FALSE;
            GLboolean CullFace = GL_FALSE;
            GLint PolygonMode[2] = {GL_FILL, GL_FILL};
            GLboolean PolygonOffsetFill = GL_FALSE;
            GLfloat PolygonOffsetFactor = 0.0f;
            GLfloat PolygonOffsetUnits = 0.0f;
            GLint BlendSourceRgb = GL_ONE;
            GLint BlendDestinationRgb = GL_ZERO;
            GLint BlendSourceAlpha = GL_ONE;
            GLint BlendDestinationAlpha = GL_ZERO;
        };

        SavedGraphicsState SaveGraphicsState() noexcept
        {
            SavedGraphicsState state;
            state.DepthTest = glIsEnabled(GL_DEPTH_TEST);
            glGetBooleanv(GL_DEPTH_WRITEMASK, &state.DepthWrite);
            state.Blend = glIsEnabled(GL_BLEND);
            glGetIntegerv(GL_BLEND_SRC_RGB, &state.BlendSourceRgb);
            glGetIntegerv(GL_BLEND_DST_RGB, &state.BlendDestinationRgb);
            glGetIntegerv(GL_BLEND_SRC_ALPHA, &state.BlendSourceAlpha);
            glGetIntegerv(GL_BLEND_DST_ALPHA, &state.BlendDestinationAlpha);
            state.CullFace = glIsEnabled(GL_CULL_FACE);
            glGetIntegerv(GL_POLYGON_MODE, state.PolygonMode);
            state.PolygonOffsetFill = glIsEnabled(GL_POLYGON_OFFSET_FILL);
            glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &state.PolygonOffsetFactor);
            glGetFloatv(GL_POLYGON_OFFSET_UNITS, &state.PolygonOffsetUnits);
            return state;
        }

        void ApplyDrawState(const DrawState& state) noexcept
        {
            if (state.DepthTest)
                glEnable(GL_DEPTH_TEST);
            else
                glDisable(GL_DEPTH_TEST);
            glDepthMask(state.DepthWrite ? GL_TRUE : GL_FALSE);
            if (state.Blend)
            {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            }
            else
            {
                glDisable(GL_BLEND);
            }
            if (state.CullBackFace)
                glEnable(GL_CULL_FACE);
            else
                glDisable(GL_CULL_FACE);
            glPolygonMode(GL_FRONT_AND_BACK, state.Wireframe ? GL_LINE : GL_FILL);
            if (state.PolygonOffset)
            {
                glEnable(GL_POLYGON_OFFSET_FILL);
                glPolygonOffset(state.PolygonOffsetFactor, state.PolygonOffsetUnits);
            }
            else
            {
                glDisable(GL_POLYGON_OFFSET_FILL);
            }
        }

        void RestoreGraphicsState(const SavedGraphicsState& state) noexcept
        {
            if (state.DepthTest)
                glEnable(GL_DEPTH_TEST);
            else
                glDisable(GL_DEPTH_TEST);
            glDepthMask(state.DepthWrite);
            if (state.Blend)
                glEnable(GL_BLEND);
            else
                glDisable(GL_BLEND);
            glBlendFuncSeparate(
                state.BlendSourceRgb, state.BlendDestinationRgb,
                state.BlendSourceAlpha, state.BlendDestinationAlpha);
            if (state.CullFace)
                glEnable(GL_CULL_FACE);
            else
                glDisable(GL_CULL_FACE);
            glPolygonMode(GL_FRONT, state.PolygonMode[0]);
            glPolygonMode(GL_BACK, state.PolygonMode[1]);
            if (state.PolygonOffsetFill)
                glEnable(GL_POLYGON_OFFSET_FILL);
            else
                glDisable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(state.PolygonOffsetFactor, state.PolygonOffsetUnits);
        }

        struct ShaderObjects
        {
            GLuint Program = 0;
            GLint ModelLocation = -1;
            GLint ViewLocation = -1;
            GLint ProjectionLocation = -1;
            GLint TintLocation = -1;
            GLint TextureLocation = -1;
            GLint HasTextureLocation = -1;
            GLint NormalMapLocation = -1;
            GLint HasNormalMapLocation = -1;
            GLint EmissiveLocation = -1;
            GLint MetallicLocation = -1;
            GLint RoughnessLocation = -1;
            GLint OpacityLocation = -1;
            GLint CameraPositionLocation = -1;
            GLint AmbientLocation = -1;
            GLint DirectionLocation = -1;
            GLint LightColorLocation = -1;
            GLint ShadowMatrixLocation = -1;
            GLint ShadowMapLocation = -1;
            GLint HasShadowMapLocation = -1;
            GLint ShadowBiasLocation = -1;
            GLint ShadowStrengthLocation = -1;
            GLint SceneColorLocation = -1;
            GLint ExposureLocation = -1;
            GLint GammaLocation = -1;
            GLint ToneMappingLocation = -1;
            GLint SaturationLocation = -1;
            GLint VignetteLocation = -1;
        };

        struct TextureObjects
        {
            GLuint Texture = 0;
            int Width = 0;
            int Height = 0;
        };

        struct RenderTargetObjects
        {
            GLuint Framebuffer = 0;
            GLuint ColorTexture = 0;
            GLuint DepthBuffer = 0;
            GLuint DepthTexture = 0;
            int Width = 0;
            int Height = 0;
        };

        void DestroyRenderTargetObjects(RenderTargetObjects& target) noexcept
        {
            if (target.DepthTexture)
                glDeleteTextures(1, &target.DepthTexture);
            if (target.DepthBuffer)
                glDeleteRenderbuffers(1, &target.DepthBuffer);
            if (target.ColorTexture)
                glDeleteTextures(1, &target.ColorTexture);
            if (target.Framebuffer)
                glDeleteFramebuffers(1, &target.Framebuffer);
            target = {};
        }

        bool AllocateRenderTargetObjects(int width, int height, RenderTargetObjects& target, std::string* error)
        {
            if (width <= 0 || height <= 0)
            {
                if (error)
                    *error = "Render target dimensions must be positive.";
                return false;
            }
            GLint maximumTextureSize = 0;
            GLint maximumRenderbufferSize = 0;
            glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumTextureSize);
            glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maximumRenderbufferSize);
            if (width > maximumTextureSize || height > maximumTextureSize ||
                width > maximumRenderbufferSize || height > maximumRenderbufferSize)
            {
                if (error)
                    *error = "Render target dimensions exceed the OpenGL device limits.";
                return false;
            }

            GLint previousFramebuffer = 0;
            GLint previousTexture = 0;
            GLint previousRenderbuffer = 0;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
            glGetIntegerv(GL_RENDERBUFFER_BINDING, &previousRenderbuffer);
            ClearGraphicsErrors();
            glGenFramebuffers(1, &target.Framebuffer);
            glGenTextures(1, &target.ColorTexture);
            glGenRenderbuffers(1, &target.DepthBuffer);
            if (!target.Framebuffer || !target.ColorTexture || !target.DepthBuffer)
            {
                if (error)
                    *error = "OpenGL could not allocate render target objects.";
                DestroyRenderTargetObjects(target);
                glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
                glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
                glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(previousRenderbuffer));
                return false;
            }

            glBindTexture(GL_TEXTURE_2D, target.ColorTexture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glBindRenderbuffer(GL_RENDERBUFFER, target.DepthBuffer);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
            glBindFramebuffer(GL_FRAMEBUFFER, target.Framebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.ColorTexture, 0);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, target.DepthBuffer);
            const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE &&
                glGetError() == GL_NO_ERROR;
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
            glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(previousRenderbuffer));
            if (!complete)
            {
                if (error)
                    *error = "OpenGL could not create a complete color/depth render target.";
                DestroyRenderTargetObjects(target);
                return false;
            }
            target.Width = width;
            target.Height = height;
            return true;
        }

        bool AllocateShadowMapObjects(int width, int height, RenderTargetObjects& target, std::string* error)
        {
            GLint limit = 0;
            glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
            if (width <= 0 || height <= 0 || width > limit || height > limit)
            {
                if (error)
                    *error = "Shadow map dimensions exceed the OpenGL texture limits.";
                return false;
            }
            GLint framebuffer = 0, texture = 0;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
            ClearGraphicsErrors();
            glGenFramebuffers(1, &target.Framebuffer);
            glGenTextures(1, &target.DepthTexture);
            bool complete = target.Framebuffer && target.DepthTexture;
            if (complete)
            {
                glBindTexture(GL_TEXTURE_2D, target.DepthTexture);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, width, height, 0,
                    GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
                constexpr GLfloat border[]{1.0f, 1.0f, 1.0f, 1.0f};
                glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
                glBindFramebuffer(GL_FRAMEBUFFER, target.Framebuffer);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, target.DepthTexture, 0);
                glDrawBuffer(GL_NONE);
                glReadBuffer(GL_NONE);
                complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE &&
                    glGetError() == GL_NO_ERROR;
            }
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(framebuffer));
            glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
            if (!complete)
            {
                DestroyRenderTargetObjects(target);
                if (error)
                    *error = "OpenGL could not create a complete depth shadow map.";
                return false;
            }
            target.Width = width;
            target.Height = height;
            return true;
        }

        GLuint CompileShader(GLenum type, const std::string& source, std::string* error)
        {
            const GLuint shader = glCreateShader(type);
            if (!shader)
            {
                if (error)
                    *error = "OpenGL could not allocate a shader object.";
                return 0;
            }
            const char* sourcePointer = source.c_str();
            glShaderSource(shader, 1, &sourcePointer, nullptr);
            glCompileShader(shader);
            GLint compiled = GL_FALSE;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
            if (compiled == GL_TRUE)
                return shader;

            GLint logLength = 0;
            glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &logLength);
            std::string log(static_cast<std::size_t>(logLength > 1 ? logLength : 1), '\0');
            glGetShaderInfoLog(shader, logLength, nullptr, log.data());
            if (error)
                *error = "OpenGL shader compilation failed: " + log;
            glDeleteShader(shader);
            return 0;
        }

        bool ValidateLightingUniforms(GLuint program, std::string* error)
        {
            struct UniformContract
            {
                const char* Name;
                GLenum Type;
                const char* TypeName;
            };
            constexpr UniformContract contracts[]{
                {"u_AmbientColor", GL_FLOAT_VEC3, "vec3"},
                {"u_DirectionalLightDirection", GL_FLOAT_VEC3, "vec3"},
                {"u_DirectionalLightColor", GL_FLOAT_VEC3, "vec3"},
                {"u_ShadowMatrix", GL_FLOAT_MAT4, "mat4"},
                {"u_ShadowMap", GL_SAMPLER_2D, "sampler2D"},
                {"u_HasShadowMap", GL_BOOL, "bool"},
                {"u_ShadowBias", GL_FLOAT, "float"},
                {"u_ShadowStrength", GL_FLOAT, "float"}
            };
            for (const auto& contract : contracts)
            {
                GLuint index = GL_INVALID_INDEX;
                glGetUniformIndices(program, 1, &contract.Name, &index);
                if (index == GL_INVALID_INDEX)
                    continue;
                GLint type = 0, size = 0;
                glGetActiveUniformsiv(program, 1, &index, GL_UNIFORM_TYPE, &type);
                glGetActiveUniformsiv(program, 1, &index, GL_UNIFORM_SIZE, &size);
                if (type != static_cast<GLint>(contract.Type) || size != 1)
                {
                    if (error)
                        *error = std::string("Lighting uniform ") + contract.Name +
                            " must be a single " + contract.TypeName + ".";
                    return false;
                }
            }
            return true;
        }

        bool BuildShaderProgram(
            std::string_view vertexSource,
            std::string_view fragmentSource,
            ShaderObjects& result,
            std::string* error)
        {
            const GLuint vertexShader = CompileShader(GL_VERTEX_SHADER, std::string(vertexSource), error);
            if (!vertexShader)
                return false;
            const GLuint fragmentShader = CompileShader(GL_FRAGMENT_SHADER, std::string(fragmentSource), error);
            if (!fragmentShader)
            {
                glDeleteShader(vertexShader);
                return false;
            }

            result.Program = glCreateProgram();
            if (!result.Program)
            {
                glDeleteShader(vertexShader);
                glDeleteShader(fragmentShader);
                if (error)
                    *error = "OpenGL could not allocate a shader program.";
                return false;
            }
            glAttachShader(result.Program, vertexShader);
            glAttachShader(result.Program, fragmentShader);
            glLinkProgram(result.Program);
            glDeleteShader(vertexShader);
            glDeleteShader(fragmentShader);

            GLint linked = GL_FALSE;
            glGetProgramiv(result.Program, GL_LINK_STATUS, &linked);
            if (linked != GL_TRUE)
            {
                GLint logLength = 0;
                glGetProgramiv(result.Program, GL_INFO_LOG_LENGTH, &logLength);
                std::string log(static_cast<std::size_t>(logLength > 1 ? logLength : 1), '\0');
                glGetProgramInfoLog(result.Program, logLength, nullptr, log.data());
                if (error)
                    *error = "OpenGL shader linking failed: " + log;
                glDeleteProgram(result.Program);
                result.Program = 0;
                return false;
            }

            if (!ValidateLightingUniforms(result.Program, error))
            {
                glDeleteProgram(result.Program);
                result.Program = 0;
                return false;
            }

            result.ModelLocation = glGetUniformLocation(result.Program, "u_Model");
            result.ViewLocation = glGetUniformLocation(result.Program, "u_View");
            result.ProjectionLocation = glGetUniformLocation(result.Program, "u_Projection");
            result.TintLocation = glGetUniformLocation(result.Program, "u_Tint");
            result.TextureLocation = glGetUniformLocation(result.Program, "u_Texture");
            result.HasTextureLocation = glGetUniformLocation(result.Program, "u_HasTexture");
            result.NormalMapLocation = glGetUniformLocation(result.Program, "u_NormalMap");
            result.HasNormalMapLocation = glGetUniformLocation(result.Program, "u_HasNormalMap");
            result.EmissiveLocation = glGetUniformLocation(result.Program, "u_EmissiveColor");
            result.MetallicLocation = glGetUniformLocation(result.Program, "u_Metallic");
            result.RoughnessLocation = glGetUniformLocation(result.Program, "u_Roughness");
            result.OpacityLocation = glGetUniformLocation(result.Program, "u_Opacity");
            result.CameraPositionLocation = glGetUniformLocation(result.Program, "u_CameraPosition");
            result.AmbientLocation = glGetUniformLocation(result.Program, "u_AmbientColor");
            result.DirectionLocation = glGetUniformLocation(result.Program, "u_DirectionalLightDirection");
            result.LightColorLocation = glGetUniformLocation(result.Program, "u_DirectionalLightColor");
            result.ShadowMatrixLocation = glGetUniformLocation(result.Program, "u_ShadowMatrix");
            result.ShadowMapLocation = glGetUniformLocation(result.Program, "u_ShadowMap");
            result.HasShadowMapLocation = glGetUniformLocation(result.Program, "u_HasShadowMap");
            result.ShadowBiasLocation = glGetUniformLocation(result.Program, "u_ShadowBias");
            result.ShadowStrengthLocation = glGetUniformLocation(result.Program, "u_ShadowStrength");
            result.SceneColorLocation = glGetUniformLocation(result.Program, "u_SceneColor");
            result.ExposureLocation = glGetUniformLocation(result.Program, "u_Exposure");
            result.GammaLocation = glGetUniformLocation(result.Program, "u_Gamma");
            result.ToneMappingLocation = glGetUniformLocation(result.Program, "u_ToneMapping");
            result.SaturationLocation = glGetUniformLocation(result.Program, "u_Saturation");
            result.VignetteLocation = glGetUniformLocation(result.Program, "u_Vignette");
            return true;
        }
    }

    struct GraphicsDevice::Impl
    {
        SDL_Window* NativeWindow = nullptr;
        SDL_GLContext Context = nullptr;
        std::unordered_map<std::uint64_t, MeshObjects> Meshes;
        std::unordered_map<std::uint64_t, ShaderObjects> Shaders;
        std::unordered_map<std::uint64_t, TextureObjects> Textures;
        std::unordered_map<std::uint64_t, RenderTargetObjects> RenderTargets;
        std::uint64_t ActiveRenderTarget = 0;
        GLint PreviousFramebuffer = 0;
        GLint PreviousViewport[4]{};
        ShaderHandle PostProcessShader;
        MeshHandle PostProcessMesh;

        [[nodiscard]] bool MakeCurrent() const noexcept
        {
            return NativeWindow && Context && SDL_GL_MakeCurrent(NativeWindow, Context);
        }
    };

    GraphicsDevice::GraphicsDevice() = default;
    GraphicsDevice::~GraphicsDevice() { Destroy(); }

    bool GraphicsDevice::Create(Window& window, std::string* error)
    {
        if (error)
            error->clear();
        if (IsReady())
        {
            if (error)
                *error = "Graphics device is already initialized.";
            return false;
        }
        auto* nativeWindow = static_cast<SDL_Window*>(window.GetNativeHandle());
        if (!nativeWindow)
        {
            if (error)
                *error = "Cannot create a graphics device for a closed window.";
            return false;
        }

        auto implementation = std::make_unique<Impl>();
        implementation->NativeWindow = nativeWindow;
        implementation->Context = SDL_GL_CreateContext(nativeWindow);
        if (!implementation->Context)
        {
            if (error)
                *error = SDL_GetError();
            return false;
        }
        if (!SDL_GL_MakeCurrent(nativeWindow, implementation->Context))
        {
            if (error)
                *error = SDL_GetError();
            SDL_GL_DestroyContext(implementation->Context);
            return false;
        }
        int majorVersion = 0;
        int minorVersion = 0;
        int profile = 0;
        if (!SDL_GL_GetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, &majorVersion) ||
            !SDL_GL_GetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, &minorVersion) ||
            !SDL_GL_GetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, &profile) ||
            majorVersion < 3 || (majorVersion == 3 && minorVersion < 3) ||
            (profile & SDL_GL_CONTEXT_PROFILE_CORE) == 0)
        {
            if (error)
                *error = "The driver did not create an OpenGL 3.3 core context.";
            SDL_GL_MakeCurrent(nullptr, nullptr);
            SDL_GL_DestroyContext(implementation->Context);
            return false;
        }
        if (!gladLoadGL(reinterpret_cast<GLADloadfunc>(SDL_GL_GetProcAddress)))
        {
            if (error)
                *error = "Failed to load OpenGL 3.3 core functions.";
            SDL_GL_MakeCurrent(nullptr, nullptr);
            SDL_GL_DestroyContext(implementation->Context);
            return false;
        }

        SDL_GL_SetSwapInterval(1);
        m_Impl = std::move(implementation);
        ClearGraphicsErrors();
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        return true;
    }

    void GraphicsDevice::Destroy() noexcept
    {
        if (!m_Impl)
            return;
        if (m_Impl->Context)
        {
            if (m_Impl->MakeCurrent())
            {
                for (const auto& [id, mesh] : m_Impl->Meshes)
                {
                    (void)id;
                    glDeleteBuffers(1, &mesh.IndexBuffer);
                    glDeleteBuffers(1, &mesh.VertexBuffer);
                    glDeleteVertexArrays(1, &mesh.VertexArray);
                }
                for (const auto& [id, shader] : m_Impl->Shaders)
                {
                    (void)id;
                    glDeleteProgram(shader.Program);
                }
                for (const auto& [id, texture] : m_Impl->Textures)
                {
                    (void)id;
                    glDeleteTextures(1, &texture.Texture);
                }
                for (auto& [id, target] : m_Impl->RenderTargets)
                {
                    (void)id;
                    DestroyRenderTargetObjects(target);
                }
            }
            SDL_GL_MakeCurrent(nullptr, nullptr);
            SDL_GL_DestroyContext(m_Impl->Context);
        }
        m_Impl.reset();
    }

    bool GraphicsDevice::IsReady() const noexcept
    {
        return m_Impl && m_Impl->NativeWindow && m_Impl->Context;
    }

    bool GraphicsDevice::GetDrawableSize(int& width, int& height) const noexcept
    {
        return IsReady() && SDL_GetWindowSizeInPixels(m_Impl->NativeWindow, &width, &height);
    }

    bool GraphicsDevice::BeginFrame(GraphicsColor clearColor) noexcept
    {
        if (!IsReady() || m_Impl->ActiveRenderTarget != 0 || !m_Impl->MakeCurrent())
            return false;
        int width = 0;
        int height = 0;
        if (!GetDrawableSize(width, height))
            return false;
        ClearGraphicsErrors();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
        glClearColor(clearColor.R, clearColor.G, clearColor.B, clearColor.A);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        return glGetError() == GL_NO_ERROR;
    }

    bool GraphicsDevice::Present() noexcept
    {
        if (!IsReady() || m_Impl->ActiveRenderTarget != 0 || !m_Impl->MakeCurrent())
            return false;
        SDL_GL_SwapWindow(m_Impl->NativeWindow);
        return true;
    }

    bool GraphicsDevice::CreateRenderTarget(
        int width, int height, RenderTargetHandle& target, std::string* error)
    {
        target = {};
        if (error)
            error->clear();
        if (!IsReady() || !m_Impl->MakeCurrent() || m_Impl->ActiveRenderTarget != 0)
        {
            if (error)
                *error = "Render targets require an idle, initialized graphics device.";
            return false;
        }
        RenderTargetObjects objects;
        if (!AllocateRenderTargetObjects(width, height, objects, error))
            return false;
        const auto id = NextResourceId();
        try
        {
            m_Impl->RenderTargets.emplace(id, objects);
        }
        catch (...)
        {
            DestroyRenderTargetObjects(objects);
            throw;
        }
        target.Value = id;
        return true;
    }

    bool GraphicsDevice::CreateShadowMap(
        int width, int height, RenderTargetHandle& target, std::string* error)
    {
        target = {};
        if (error)
            error->clear();
        if (!IsReady() || !m_Impl->MakeCurrent() || m_Impl->ActiveRenderTarget != 0)
        {
            if (error)
                *error = "Shadow maps require an idle, initialized graphics device.";
            return false;
        }
        RenderTargetObjects objects;
        if (!AllocateShadowMapObjects(width, height, objects, error))
            return false;
        const auto id = NextResourceId();
        try
        {
            m_Impl->RenderTargets.emplace(id, objects);
        }
        catch (...)
        {
            DestroyRenderTargetObjects(objects);
            throw;
        }
        target.Value = id;
        return true;
    }

    bool GraphicsDevice::ResizeRenderTarget(
        RenderTargetHandle target, int width, int height, std::string* error)
    {
        if (error)
            error->clear();
        if (!IsReady() || !target || !m_Impl->MakeCurrent() || m_Impl->ActiveRenderTarget == target.Value)
        {
            if (error)
                *error = "Render target cannot be resized while active or on an uninitialized device.";
            return false;
        }
        const auto found = m_Impl->RenderTargets.find(target.Value);
        if (found == m_Impl->RenderTargets.end())
        {
            if (error)
                *error = "Render target handle is not valid.";
            return false;
        }
        if (found->second.Width == width && found->second.Height == height)
            return true;
        RenderTargetObjects replacement;
        if (!(found->second.DepthTexture
            ? AllocateShadowMapObjects(width, height, replacement, error)
            : AllocateRenderTargetObjects(width, height, replacement, error)))
            return false;
        DestroyRenderTargetObjects(found->second);
        found->second = replacement;
        return true;
    }

    void GraphicsDevice::DestroyRenderTarget(RenderTargetHandle target) noexcept
    {
        if (!IsReady() || !target || m_Impl->ActiveRenderTarget == target.Value || !m_Impl->MakeCurrent())
            return;
        const auto found = m_Impl->RenderTargets.find(target.Value);
        if (found == m_Impl->RenderTargets.end())
            return;
        DestroyRenderTargetObjects(found->second);
        m_Impl->RenderTargets.erase(found);
    }

    bool GraphicsDevice::HasRenderTarget(RenderTargetHandle target) const noexcept
    {
        return IsReady() && target && m_Impl->RenderTargets.contains(target.Value);
    }

    bool GraphicsDevice::BeginRenderTarget(RenderTargetHandle target, GraphicsColor clearColor) noexcept
    {
        if (!HasRenderTarget(target) || m_Impl->ActiveRenderTarget != 0 || !m_Impl->MakeCurrent())
            return false;
        ClearGraphicsErrors();
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &m_Impl->PreviousFramebuffer);
        glGetIntegerv(GL_VIEWPORT, m_Impl->PreviousViewport);
        const auto& objects = m_Impl->RenderTargets.at(target.Value);
        glBindFramebuffer(GL_FRAMEBUFFER, objects.Framebuffer);
        glViewport(0, 0, objects.Width, objects.Height);
        // Clearing depth must work even if a previous pass disabled depth writes.
        GLboolean depthWrite = GL_TRUE;
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
        glDepthMask(GL_TRUE);
        if (objects.DepthTexture)
            glClear(GL_DEPTH_BUFFER_BIT);
        else
        {
            glClearColor(clearColor.R, clearColor.G, clearColor.B, clearColor.A);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        }
        glDepthMask(depthWrite);
        if (glGetError() != GL_NO_ERROR)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(m_Impl->PreviousFramebuffer));
            glViewport(m_Impl->PreviousViewport[0], m_Impl->PreviousViewport[1],
                m_Impl->PreviousViewport[2], m_Impl->PreviousViewport[3]);
            return false;
        }
        m_Impl->ActiveRenderTarget = target.Value;
        return true;
    }

    bool GraphicsDevice::EndRenderTarget() noexcept
    {
        if (!IsReady() || m_Impl->ActiveRenderTarget == 0 || !m_Impl->MakeCurrent())
            return false;
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(m_Impl->PreviousFramebuffer));
        glViewport(m_Impl->PreviousViewport[0], m_Impl->PreviousViewport[1],
            m_Impl->PreviousViewport[2], m_Impl->PreviousViewport[3]);
        m_Impl->ActiveRenderTarget = 0;
        return glGetError() == GL_NO_ERROR;
    }

    bool GraphicsDevice::GetRenderTargetView(RenderTargetHandle target, RenderTargetView& view) const noexcept
    {
        view = {};
        if (!HasRenderTarget(target))
            return false;
        const auto& objects = m_Impl->RenderTargets.at(target.Value);
        if (!objects.ColorTexture)
            return false;
        view = {static_cast<std::uintptr_t>(objects.ColorTexture), objects.Width, objects.Height};
        return true;
    }

    bool GraphicsDevice::GetShadowMapView(RenderTargetHandle target, RenderTargetView& view) const noexcept
    {
        view = {};
        if (!HasRenderTarget(target))
            return false;
        const auto& objects = m_Impl->RenderTargets.at(target.Value);
        if (!objects.DepthTexture)
            return false;
        view = {static_cast<std::uintptr_t>(objects.DepthTexture), objects.Width, objects.Height};
        return true;
    }

    bool GraphicsDevice::CreateMesh(
        std::span<const GraphicsVertex> vertices,
        std::span<const std::uint32_t> indices,
        MeshHandle& mesh,
        std::string* error)
    {
        return CreateMesh(vertices, indices, mesh, MeshPrimitive::Triangles, error);
    }

    bool GraphicsDevice::CreateMesh(
        std::span<const GraphicsVertex> vertices,
        std::span<const std::uint32_t> indices,
        MeshHandle& mesh,
        MeshPrimitive primitive,
        std::string* error)
    {
        mesh = {};
        if (error)
            error->clear();
        const std::size_t primitiveSize = primitive == MeshPrimitive::Lines ? 2 :
            primitive == MeshPrimitive::Triangles ? 3 : 0;
        if (!IsReady() || !m_Impl->MakeCurrent() || vertices.empty() || indices.empty() ||
            primitiveSize == 0 || indices.size() % primitiveSize != 0 ||
            indices.size() > static_cast<std::size_t>(std::numeric_limits<GLsizei>::max()) ||
            vertices.size_bytes() > static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max()) ||
            indices.size_bytes() > static_cast<std::size_t>(std::numeric_limits<GLsizeiptr>::max()))
        {
            if (error)
                *error = "Mesh data is empty, invalid, or exceeds OpenGL limits.";
            return false;
        }
        for (const auto index : indices)
        {
            if (index >= vertices.size())
            {
                if (error)
                    *error = "Mesh index is outside the vertex array.";
                return false;
            }
        }

        ClearGraphicsErrors();
        MeshObjects objects;
        objects.IndexCount = static_cast<GLsizei>(indices.size());
        objects.VertexCount = vertices.size();
        objects.Primitive = primitive == MeshPrimitive::Lines ? GL_LINES : GL_TRIANGLES;
        objects.Bounds = ComputeMeshBounds(vertices);
        glGenVertexArrays(1, &objects.VertexArray);
        glGenBuffers(1, &objects.VertexBuffer);
        glGenBuffers(1, &objects.IndexBuffer);
        if (!objects.VertexArray || !objects.VertexBuffer || !objects.IndexBuffer)
        {
            glDeleteBuffers(1, &objects.IndexBuffer);
            glDeleteBuffers(1, &objects.VertexBuffer);
            glDeleteVertexArrays(1, &objects.VertexArray);
            if (error)
                *error = "OpenGL failed to allocate mesh buffers.";
            return false;
        }

        glBindVertexArray(objects.VertexArray);
        glBindBuffer(GL_ARRAY_BUFFER, objects.VertexBuffer);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size_bytes()), vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, objects.IndexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, static_cast<GLsizeiptr>(indices.size_bytes()), indices.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GraphicsVertex),
            reinterpret_cast<const void*>(offsetof(GraphicsVertex, Position)));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(GraphicsVertex),
            reinterpret_cast<const void*>(offsetof(GraphicsVertex, Color)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(GraphicsVertex),
            reinterpret_cast<const void*>(offsetof(GraphicsVertex, TexCoord)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(GraphicsVertex),
            reinterpret_cast<const void*>(offsetof(GraphicsVertex, Normal)));
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(GraphicsVertex),
            reinterpret_cast<const void*>(offsetof(GraphicsVertex, Tangent)));
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 3, GL_FLOAT, GL_FALSE, sizeof(GraphicsVertex),
            reinterpret_cast<const void*>(offsetof(GraphicsVertex, Bitangent)));
        glBindVertexArray(0);
        if (glGetError() != GL_NO_ERROR)
        {
            glDeleteBuffers(1, &objects.IndexBuffer);
            glDeleteBuffers(1, &objects.VertexBuffer);
            glDeleteVertexArrays(1, &objects.VertexArray);
            if (error)
                *error = "OpenGL failed while uploading mesh data.";
            return false;
        }

        const auto id = NextResourceId();
        try
        {
            m_Impl->Meshes.emplace(id, objects);
        }
        catch (...)
        {
            glDeleteBuffers(1, &objects.IndexBuffer);
            glDeleteBuffers(1, &objects.VertexBuffer);
            glDeleteVertexArrays(1, &objects.VertexArray);
            throw;
        }
        mesh.Value = id;
        return true;
    }

    void GraphicsDevice::DestroyMesh(MeshHandle mesh) noexcept
    {
        if (!IsReady() || !mesh || !m_Impl->MakeCurrent())
            return;
        const auto iterator = m_Impl->Meshes.find(mesh.Value);
        if (iterator == m_Impl->Meshes.end())
            return;
        const auto& objects = iterator->second;
        glDeleteBuffers(1, &objects.IndexBuffer);
        glDeleteBuffers(1, &objects.VertexBuffer);
        glDeleteVertexArrays(1, &objects.VertexArray);
        m_Impl->Meshes.erase(iterator);
    }

    bool GraphicsDevice::HasMesh(MeshHandle mesh) const noexcept
    {
        return IsReady() && mesh && m_Impl->Meshes.contains(mesh.Value);
    }

    bool GraphicsDevice::UpdateMeshVertices(MeshHandle mesh, std::span<const GraphicsVertex> vertices) noexcept
    {
        if (!HasMesh(mesh) || vertices.empty() || !m_Impl->MakeCurrent()) return false;
        auto& object = m_Impl->Meshes.at(mesh.Value);
        if (vertices.size() != object.VertexCount) return false;
        GLint previous = 0;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &previous);
        ClearGraphicsErrors();
        glBindBuffer(GL_ARRAY_BUFFER, object.VertexBuffer);
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(vertices.size_bytes()), vertices.data());
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(previous));
        if (glGetError() != GL_NO_ERROR) return false;
        object.Bounds = ComputeMeshBounds(vertices);
        return true;
    }

    bool GraphicsDevice::GetMeshBounds(MeshHandle mesh, MeshBounds& bounds) const noexcept
    {
        if (!IsReady() || !mesh)
            return false;
        const auto found = m_Impl->Meshes.find(mesh.Value);
        if (found == m_Impl->Meshes.end())
            return false;
        bounds = found->second.Bounds;
        return true;
    }

    bool GraphicsDevice::CreateShader(
        std::string_view vertexSource,
        std::string_view fragmentSource,
        ShaderHandle& shader,
        std::string* error)
    {
        shader = {};
        if (error)
            error->clear();
        if (!IsReady() || !m_Impl->MakeCurrent())
        {
            if (error)
                *error = "Graphics device is not initialized.";
            return false;
        }

        ClearGraphicsErrors();
        ShaderObjects objects;
        if (!BuildShaderProgram(vertexSource, fragmentSource, objects, error))
            return false;
        const auto id = NextResourceId();
        try
        {
            m_Impl->Shaders.emplace(id, objects);
        }
        catch (...)
        {
            glDeleteProgram(objects.Program);
            throw;
        }
        shader.Value = id;
        return true;
    }

    void GraphicsDevice::DestroyShader(ShaderHandle shader) noexcept
    {
        if (!IsReady() || !shader || !m_Impl->MakeCurrent())
            return;
        const auto iterator = m_Impl->Shaders.find(shader.Value);
        if (iterator == m_Impl->Shaders.end())
            return;
        glDeleteProgram(iterator->second.Program);
        m_Impl->Shaders.erase(iterator);
    }

    bool GraphicsDevice::HasShader(ShaderHandle shader) const noexcept
    {
        return IsReady() && shader && m_Impl->Shaders.contains(shader.Value);
    }

    bool GraphicsDevice::CreateTexture2D(
        int width,
        int height,
        std::span<const std::uint8_t> rgbaPixels,
        TextureHandle& texture,
        std::string* error)
    {
        texture = {};
        if (error)
            error->clear();
        if (!IsReady() || !m_Impl->MakeCurrent())
        {
            if (error)
                *error = "Graphics device is not initialized.";
            return false;
        }
        if (width <= 0 || height <= 0)
        {
            if (error)
                *error = "Texture dimensions must be positive.";
            return false;
        }
        const auto pixelWidth = static_cast<std::size_t>(width);
        const auto pixelHeight = static_cast<std::size_t>(height);
        if (pixelWidth > std::numeric_limits<std::size_t>::max() / pixelHeight / 4 ||
            rgbaPixels.size() != pixelWidth * pixelHeight * 4)
        {
            if (error)
                *error = "Texture pixel data does not match its RGBA8 dimensions.";
            return false;
        }

        GLint maximumSize = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximumSize);
        if (width > maximumSize || height > maximumSize)
        {
            if (error)
                *error = "Texture dimensions exceed the device limit.";
            return false;
        }

        ClearGraphicsErrors();
        GLuint object = 0;
        glGenTextures(1, &object);
        if (!object)
        {
            if (error)
                *error = "OpenGL could not allocate a texture.";
            return false;
        }
        glBindTexture(GL_TEXTURE_2D, object);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgbaPixels.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, 0);
        if (glGetError() != GL_NO_ERROR)
        {
            glDeleteTextures(1, &object);
            if (error)
                *error = "OpenGL failed while uploading texture data.";
            return false;
        }

        const auto id = NextResourceId();
        try
        {
            m_Impl->Textures.emplace(id, TextureObjects{object, width, height});
        }
        catch (...)
        {
            glDeleteTextures(1, &object);
            throw;
        }
        texture.Value = id;
        return true;
    }

    void GraphicsDevice::DestroyTexture(TextureHandle texture) noexcept
    {
        if (!IsReady() || !texture || !m_Impl->MakeCurrent())
            return;
        const auto found = m_Impl->Textures.find(texture.Value);
        if (found == m_Impl->Textures.end())
            return;
        glDeleteTextures(1, &found->second.Texture);
        m_Impl->Textures.erase(found);
    }

    bool GraphicsDevice::HasTexture(TextureHandle texture) const noexcept
    {
        return IsReady() && texture && m_Impl->Textures.contains(texture.Value);
    }

    bool GraphicsDevice::GetTextureView(TextureHandle texture, TextureView& view) const noexcept
    {
        view = {};
        if (!IsReady() || !texture || !m_Impl->Textures.contains(texture.Value))
            return false;
        const auto& objects = m_Impl->Textures.at(texture.Value);
        if (!objects.Texture)
            return false;
        view = {static_cast<std::uintptr_t>(objects.Texture), objects.Width, objects.Height};
        return true;
    }

    bool GraphicsDevice::DrawMesh(
        MeshHandle mesh,
        ShaderHandle shader,
        TextureHandle texture,
        GraphicsColor tint,
        const Math::Matrix4& model,
        const Math::Matrix4& view,
        const Math::Matrix4& projection) noexcept
    {
        return DrawMesh(mesh, shader, texture, tint, model, view, projection, DrawState{});
    }

    bool GraphicsDevice::DrawMesh(
        MeshHandle mesh,
        ShaderHandle shader,
        TextureHandle texture,
        GraphicsColor tint,
        const Math::Matrix4& model,
        const Math::Matrix4& view,
        const Math::Matrix4& projection,
        const DrawState& state) noexcept
    {
        return DrawMesh(mesh, shader, texture, tint, model, view, projection, state, {});
    }

    bool GraphicsDevice::DrawMesh(
        MeshHandle mesh, ShaderHandle shader, TextureHandle texture, GraphicsColor tint,
        const Math::Matrix4& model, const Math::Matrix4& view, const Math::Matrix4& projection,
        const DrawState& state, const GraphicsLighting& lighting) noexcept
    {
        GraphicsMaterial material;
        material.Tint = tint;
        material.Texture = texture;
        return DrawMesh(mesh, shader, material, model, view, projection, state, lighting);
    }

    bool GraphicsDevice::DrawMesh(
        MeshHandle mesh, ShaderHandle shader, const GraphicsMaterial& material,
        const Math::Matrix4& model, const Math::Matrix4& view, const Math::Matrix4& projection,
        const DrawState& state, const GraphicsLighting& lighting) noexcept
    {
        const TextureHandle texture = material.Texture;
        if (!HasMesh(mesh) || !HasShader(shader) ||
            (texture && !HasTexture(texture)) ||
            (material.NormalMap && !HasTexture(material.NormalMap)) ||
            !m_Impl->MakeCurrent())
            return false;
        ClearGraphicsErrors();
        const auto savedState = SaveGraphicsState();
        ApplyDrawState(state);
        const auto& meshObjects = m_Impl->Meshes.at(mesh.Value);
        const auto& shaderObjects = m_Impl->Shaders.at(shader.Value);
        glUseProgram(shaderObjects.Program);
        glUniformMatrix4fv(shaderObjects.ModelLocation, 1, GL_FALSE, glm::value_ptr(model));
        glUniformMatrix4fv(shaderObjects.ViewLocation, 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(shaderObjects.ProjectionLocation, 1, GL_FALSE, glm::value_ptr(projection));
        glUniform4f(shaderObjects.TintLocation, material.Tint.R, material.Tint.G,
            material.Tint.B, material.Tint.A);
        glUniform1i(shaderObjects.HasTextureLocation, texture ? 1 : 0);
        glUniform1i(shaderObjects.TextureLocation, 0);
        if (shaderObjects.NormalMapLocation >= 0)
            glUniform1i(shaderObjects.NormalMapLocation, 2);
        if (shaderObjects.HasNormalMapLocation >= 0)
            glUniform1i(shaderObjects.HasNormalMapLocation, material.NormalMap ? 1 : 0);
        if (shaderObjects.EmissiveLocation >= 0)
            glUniform3f(shaderObjects.EmissiveLocation, material.Emissive.R,
                material.Emissive.G, material.Emissive.B);
        if (shaderObjects.MetallicLocation >= 0)
            glUniform1f(shaderObjects.MetallicLocation, material.Metallic);
        if (shaderObjects.RoughnessLocation >= 0)
            glUniform1f(shaderObjects.RoughnessLocation, material.Roughness);
        if (shaderObjects.OpacityLocation >= 0)
            glUniform1f(shaderObjects.OpacityLocation, material.Opacity);
        if (shaderObjects.CameraPositionLocation >= 0)
        {
            const Math::Vector3 cameraPosition = glm::vec3(glm::inverse(view)[3]);
            glUniform3fv(shaderObjects.CameraPositionLocation, 1, glm::value_ptr(cameraPosition));
        }
        RenderTargetView shadowView;
        const bool hasShadow = lighting.Enabled && lighting.ShadowMap &&
            m_Impl->ActiveRenderTarget != lighting.ShadowMap.Value &&
            GetShadowMapView(lighting.ShadowMap, shadowView);
        // Missing uniforms have location -1 and are optional for unlit materials.
        const Math::Vector3 ambient = lighting.Enabled ? lighting.AmbientColor : Math::Vector3{1.0f};
        const Math::Vector3 lightColor = lighting.Enabled ? lighting.DirectionalColor : Math::Vector3{0.0f};
        if (shaderObjects.AmbientLocation >= 0)
            glUniform3fv(shaderObjects.AmbientLocation, 1, glm::value_ptr(ambient));
        if (shaderObjects.DirectionLocation >= 0)
            glUniform3fv(shaderObjects.DirectionLocation, 1, glm::value_ptr(lighting.DirectionalDirection));
        if (shaderObjects.LightColorLocation >= 0)
            glUniform3fv(shaderObjects.LightColorLocation, 1, glm::value_ptr(lightColor));
        if (shaderObjects.ShadowMatrixLocation >= 0)
            glUniformMatrix4fv(shaderObjects.ShadowMatrixLocation, 1, GL_FALSE, glm::value_ptr(lighting.ShadowMatrix));
        if (shaderObjects.HasShadowMapLocation >= 0)
            glUniform1i(shaderObjects.HasShadowMapLocation, hasShadow ? 1 : 0);
        if (shaderObjects.ShadowMapLocation >= 0)
            glUniform1i(shaderObjects.ShadowMapLocation, 1);
        if (shaderObjects.ShadowBiasLocation >= 0)
            glUniform1f(shaderObjects.ShadowBiasLocation, lighting.ShadowBias);
        if (shaderObjects.ShadowStrengthLocation >= 0)
            glUniform1f(shaderObjects.ShadowStrengthLocation, lighting.ShadowStrength);
        GLint previousActiveTexture = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
        GLint previousTexture0 = 0;
        GLint previousTexture1 = 0;
        GLint previousTexture2 = 0;
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture0);
        glActiveTexture(GL_TEXTURE1);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture1);
        glBindTexture(GL_TEXTURE_2D, hasShadow ? static_cast<GLuint>(shadowView.Texture) : 0);
        glActiveTexture(GL_TEXTURE2);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture2);
        const auto normalFound = material.NormalMap
            ? m_Impl->Textures.find(material.NormalMap.Value) : m_Impl->Textures.end();
        glBindTexture(GL_TEXTURE_2D, material.NormalMap ? normalFound->second.Texture : 0);
        glActiveTexture(GL_TEXTURE0);
        const auto textureFound = texture ? m_Impl->Textures.find(texture.Value) : m_Impl->Textures.end();
        glBindTexture(GL_TEXTURE_2D, texture ? textureFound->second.Texture : 0);
        glBindVertexArray(meshObjects.VertexArray);
        glDrawElements(meshObjects.Primitive, meshObjects.IndexCount, GL_UNSIGNED_INT, nullptr);
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture0));
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture1));
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture2));
        glActiveTexture(static_cast<GLenum>(previousActiveTexture));
        RestoreGraphicsState(savedState);
        return glGetError() == GL_NO_ERROR;
    }

    bool GraphicsDevice::PostProcess(
        RenderTargetHandle source,
        RenderTargetHandle destination,
        const GraphicsPostProcessSettings& settings,
        std::string* error) noexcept
    {
        if (error)
            error->clear();
        if (!HasRenderTarget(source) || !HasRenderTarget(destination))
        {
            if (error)
                *error = "Post-processing requires valid source and destination render targets.";
            return false;
        }
        if (source.Value == destination.Value)
        {
            if (error)
                *error = "Post-processing source and destination targets must be different.";
            return false;
        }
        const auto& sourceObjects = m_Impl->RenderTargets.at(source.Value);
        if (!sourceObjects.ColorTexture)
        {
            if (error)
                *error = "Post-processing source target must have a color attachment.";
            return false;
        }
        const auto& destinationObjects = m_Impl->RenderTargets.at(destination.Value);
        if (!destinationObjects.ColorTexture)
        {
            if (error)
                *error = "Post-processing destination target must have a color attachment.";
            return false;
        }
        if (m_Impl->ActiveRenderTarget != 0)
        {
            if (error)
                *error = "Post-processing requires an idle render target.";
            return false;
        }
        if (!std::isfinite(settings.Exposure) || settings.Exposure < 0.0f || settings.Exposure > 16.0f ||
            !std::isfinite(settings.Gamma) || settings.Gamma < 0.1f || settings.Gamma > 5.0f ||
            !std::isfinite(settings.Saturation) || settings.Saturation < 0.0f || settings.Saturation > 4.0f ||
            !std::isfinite(settings.VignetteStrength) || settings.VignetteStrength < 0.0f ||
            settings.VignetteStrength > 1.0f ||
            (settings.ToneMapping != GraphicsToneMapping::None &&
                settings.ToneMapping != GraphicsToneMapping::Reinhard &&
                settings.ToneMapping != GraphicsToneMapping::ACES))
        {
            if (error)
                *error = "Post-processing settings are invalid.";
            return false;
        }

        if (!m_Impl->PostProcessShader || !HasShader(m_Impl->PostProcessShader))
        {
            constexpr const char* vertex = R"glsl(
#version 330 core
layout(location = 0) in vec3 a_Position;
out vec2 v_Uv;
void main()
{
    v_Uv = a_Position.xy * 0.5 + 0.5;
    gl_Position = vec4(a_Position.xy, 0.0, 1.0);
}
)glsl";
            constexpr const char* fragment = R"glsl(
#version 330 core
in vec2 v_Uv;
uniform sampler2D u_SceneColor;
uniform float u_Exposure;
uniform float u_Gamma;
uniform int u_ToneMapping;
uniform float u_Saturation;
uniform float u_Vignette;
out vec4 FragColor;

vec3 ACESFilm(vec3 x)
{
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
    vec4 sampled = texture(u_SceneColor, v_Uv);
    vec3 color = max(sampled.rgb * u_Exposure, vec3(0.0));
    if (u_ToneMapping == 1)
        color = color / (vec3(1.0) + color);
    else if (u_ToneMapping == 2)
        color = ACESFilm(color);
    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));
    color = mix(vec3(luminance), color, u_Saturation);
    float radial = length(v_Uv * 2.0 - 1.0);
    color *= 1.0 - u_Vignette * smoothstep(0.4, 1.3, radial);
    color = pow(max(color, vec3(0.0)), vec3(1.0 / u_Gamma));
    FragColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
)glsl";
            std::string shaderError;
            if (!CreateShader(vertex, fragment, m_Impl->PostProcessShader, &shaderError))
            {
                if (error)
                    *error = "Could not create post-processing shader: " + shaderError;
                return false;
            }
        }
        if (!m_Impl->PostProcessMesh || !HasMesh(m_Impl->PostProcessMesh))
        {
            constexpr GraphicsColor white{1.0f, 1.0f, 1.0f, 1.0f};
            constexpr GraphicsVertex vertices[]{
                {{-1.0f, -1.0f, 0.0f}, white, {0.0f, 0.0f}},
                {{ 3.0f, -1.0f, 0.0f}, white, {2.0f, 0.0f}},
                {{-1.0f,  3.0f, 0.0f}, white, {0.0f, 2.0f}}
            };
            constexpr std::uint32_t indices[]{0u, 1u, 2u};
            std::string meshError;
            if (!CreateMesh(vertices, indices, m_Impl->PostProcessMesh, &meshError))
            {
                if (error)
                    *error = "Could not create post-processing mesh: " + meshError;
                return false;
            }
        }
        if (!m_Impl->MakeCurrent() || !BeginRenderTarget(destination, GraphicsColor{0.0f, 0.0f, 0.0f, 1.0f}))
        {
            if (error)
                *error = "Could not begin the post-processing destination target.";
            return false;
        }

        const auto savedState = SaveGraphicsState();
        ApplyDrawState(DrawState{false, false, false, false, false, 0.0f, 0.0f});
        const auto& shaderObjects = m_Impl->Shaders.at(m_Impl->PostProcessShader.Value);
        const auto& meshObjects = m_Impl->Meshes.at(m_Impl->PostProcessMesh.Value);
        glUseProgram(shaderObjects.Program);
        glUniform1i(shaderObjects.SceneColorLocation, 0);
        glUniform1f(shaderObjects.ExposureLocation, settings.Exposure);
        glUniform1f(shaderObjects.GammaLocation, settings.Gamma);
        glUniform1i(shaderObjects.ToneMappingLocation, static_cast<GLint>(settings.ToneMapping));
        glUniform1f(shaderObjects.SaturationLocation, settings.Saturation);
        glUniform1f(shaderObjects.VignetteLocation, settings.VignetteStrength);
        GLint previousActiveTexture = GL_TEXTURE0;
        GLint previousTexture = 0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
        glBindTexture(GL_TEXTURE_2D, sourceObjects.ColorTexture);
        glBindVertexArray(meshObjects.VertexArray);
        glDrawElements(meshObjects.Primitive, meshObjects.IndexCount, GL_UNSIGNED_INT, nullptr);
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
        glActiveTexture(static_cast<GLenum>(previousActiveTexture));
        RestoreGraphicsState(savedState);
        const bool succeeded = glGetError() == GL_NO_ERROR;
        const bool ended = EndRenderTarget();
        if (!succeeded || !ended)
        {
            if (error)
                *error = "OpenGL failed while applying post-processing.";
            return false;
        }
        return true;
    }
}
