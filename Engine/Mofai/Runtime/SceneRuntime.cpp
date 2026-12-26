#include "SceneRuntime.h"
#include "RuntimeComponents.h"

#include <Animation/Animation.h>
#include <Audio/Audio.h>
#include <Core/Logging/Logger.h>
#include <Input/Input.h>
#include <Assets/ActionMapAsset.h>
#include <Scene/CameraUtils.h>
#include <Scene/ComponentRegistry.h>

#include <glm/gtc/matrix_inverse.hpp>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace Mofai
{
    namespace
    {
        std::uint64_t Key(Entity e) { return (std::uint64_t(e.GetGeneration()) << 32) | e.GetIndex(); }
    }

    void RegisterRuntimeComponents()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            RegisterComponentSerializer(MakeComponentSerializer<RenderableComponent>("Renderable", 1,
                [](const auto& c, ComponentWriter& w, std::string&) {
                    w.AssetId("model", c.Model); w.AssetId("material", c.Material); w.Int("mesh", c.MeshIndex);
                    w.Bool("skinned", c.Skinned); w.Bool("visible", c.Visible); w.Bool("shadows", c.CastShadows); return true;
                },
                [](auto& c, const ComponentReader& r, std::string& e) {
                    return r.AssetId("model", c.Model) && r.AssetId("material", c.Material) &&
                        r.Int("mesh", c.MeshIndex) && r.Bool("skinned", c.Skinned) &&
                        r.Bool("visible", c.Visible) && r.Bool("shadows", c.CastShadows) && r.Finish(e);
                }));
            RegisterSceneComponentSerializers();
            RegisterScriptComponentSerializers();
            RegisterComponentSerializer(MakeComponentSerializer<AnimatorComponent>("Animator", 1,
                [](const auto& c, ComponentWriter& w, std::string&) {
                    w.AssetId("model", c.Model); w.String("clip", c.ClipName); w.Float("time", c.Time);
                    w.Float("speed", c.Speed); w.Bool("loop", c.Loop); w.Bool("playing", c.Playing); return true;
                },
                [](auto& c, const ComponentReader& r, std::string& e) {
                    return r.AssetId("model", c.Model) && r.String("clip", c.ClipName) &&
                        r.Float("time", c.Time) && r.Float("speed", c.Speed) &&
                        r.Bool("loop", c.Loop) && r.Bool("playing", c.Playing) && r.Finish(e);
                }));
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Animator",
                .Category = "Animation",
                .Order = 10,
                .CanAdd = [](const Registry& registry, Entity entity) {
                    return registry.IsAlive(entity) &&
                        registry.Has<RenderableComponent>(entity) &&
                        !registry.Has<AnimatorComponent>(entity);
                },
                .Add = [](Registry& registry, Entity entity) {
                    AnimatorComponent animator;
                    if (registry.Has<RenderableComponent>(entity))
                        animator.Model = registry.Get<RenderableComponent>(entity).Model;
                    registry.Emplace<AnimatorComponent>(entity, std::move(animator));
                },
            });
            PhysicsWorld::RegisterSerializers();
            AudioSystem::RegisterSerializers();
            ParticleSystem::RegisterSerializers();
            NavigationSystem::RegisterSerializers();
        });
    }

    struct SceneRuntime::Impl
    {
        struct GpuMesh
        {
            Renderer* Device = nullptr;
            MeshHandle Handle;
            ~GpuMesh() { if (Device && Handle) Device->DestroyMesh(Handle); }
        };
        struct GpuMaterial
        {
            Renderer* Device = nullptr;
            MaterialHandle Handle;
            ShaderHandle Shader;
            TextureHandle Texture;
            TextureHandle NormalTexture;
            ~GpuMaterial()
            {
                if (!Device) return;
                if (Handle) Device->DestroyMaterial(Handle);
                if (NormalTexture) (void)Device->DestroyTexture(NormalTexture);
                if (Texture) (void)Device->DestroyTexture(Texture);
                if (Shader) (void)Device->DestroyShader(Shader);
            }
        };
        struct Binding
        {
            Entity EntityId;
            RenderableComponent Description;
            ResourceHandle Model, Material;
            std::shared_ptr<GpuMesh> Mesh;
            std::shared_ptr<GpuMaterial> Surface;
            std::vector<RenderVertex> Vertices;
        };
        Scene* ScenePtr = nullptr;
        Renderer* RendererPtr = nullptr;
        RuntimeOptions Options;
        ResourceManager Resources;
        PhysicsWorld Physics;
        AudioSystem Audio;
        AnimationSystem Animation;
        ParticleSystem Particles;
        NavigationGrid Navigation;
        NavigationSystem NavigationRuntime;
        std::map<std::uint64_t, Binding> Bindings;
        std::map<std::pair<std::uint64_t, std::uint32_t>, std::weak_ptr<GpuMesh>> Meshes;
        std::map<std::uint64_t, std::weak_ptr<GpuMaterial>> Materials;
        ActionMapRuntime ActionMaps;
        std::unique_ptr<CharacterController> Character;
        std::map<AssetId, ResourceHandle> ColliderModels;
        ScriptRuntime Scripts;
        bool Paused = false;
        bool AudioReady = false;
        bool WarnedMissingPrimaryCamera = false;
    };


    SceneRuntime::SceneRuntime() : m_Impl(std::make_unique<Impl>()) {}
    SceneRuntime::~SceneRuntime() { Shutdown(); }
    PhysicsWorld& SceneRuntime::GetPhysics() noexcept { return m_Impl->Physics; }
    ActionMapRuntime& SceneRuntime::GetActionMaps() noexcept { return m_Impl->ActionMaps; }
    const ActionMapRuntime& SceneRuntime::GetActionMaps() const noexcept { return m_Impl->ActionMaps; }
    CharacterController& SceneRuntime::GetCharacterController() noexcept { return *m_Impl->Character; }
    const CharacterController& SceneRuntime::GetCharacterController() const noexcept { return *m_Impl->Character; }

    void SceneRuntime::EvaluateActionMaps(const Input& input)
    {
        if (m_Impl->ScenePtr)
            m_Impl->ActionMaps.Evaluate(input);
    }

    bool SceneRuntime::AddActionMapFromAsset(
        const AssetId& actionMapAsset,
        int priority,
        bool enabled,
        std::string* error)
    {
        if (!m_Impl->ScenePtr)
        {
            if (error) *error = "Scene runtime is not initialized.";
            return false;
        }
        const AssetRegistry* registry = m_Impl->Resources.GetAssetRegistry();
        if (!registry || !registry->IsInitialized())
        {
            if (error) *error = "Scene runtime has no active asset registry.";
            return false;
        }
        ActionMapDefinition definition;
        if (!ReadActionMapAsset(*registry, actionMapAsset, definition, error))
            return false;
        if (!m_Impl->ActionMaps.AddMap(std::move(definition), priority, enabled))
        {
            if (error) *error = "Action map definition is invalid.";
            return false;
        }
        if (error) error->clear();
        return true;
    }
    ParticleSystem& SceneRuntime::GetParticles() noexcept { return m_Impl->Particles; }
    NavigationGrid& SceneRuntime::GetNavigation() noexcept { return m_Impl->Navigation; }
    ResourceManager& SceneRuntime::GetResources() noexcept { return m_Impl->Resources; }
    ScriptRuntime& SceneRuntime::GetScripts() noexcept { return m_Impl->Scripts; }
    const ScriptRuntime& SceneRuntime::GetScripts() const noexcept { return m_Impl->Scripts; }

    bool SceneRuntime::Initialize(Scene& scene, Renderer& renderer, AssetRegistry& assets,
        const std::filesystem::path& root, RuntimeOptions options, std::string* error)
    {
        if (m_Impl->ScenePtr) { if (error) *error = "Scene runtime already initialized."; return false; }
        RegisterRuntimeComponents();
        auto& s = *m_Impl;
        s.ScenePtr = &scene; s.RendererPtr = &renderer; s.Options = options;
        s.Resources.Initialize(&assets, root);
        std::string message;
        auto navigationFile = root / ".mofai" / "navigation.artnav";
        if (!std::filesystem::exists(navigationFile))
            navigationFile = root / ".artnae" / "navigation.artnav";
        if (std::filesystem::exists(navigationFile) && !s.Navigation.LoadFromFile(navigationFile, &message))
        { Shutdown(); if (error) *error = message; return false; }
        if (!s.Physics.Initialize({0,-9.81f,0}, &message)) { Shutdown(); if (error) *error = message; return false; }
        s.Physics.SetMeshProvider([&s](const AssetId& asset, int meshIndex,
            MeshColliderData& out, std::string* providerError) {
            auto found = s.ColliderModels.find(asset);
            if (found == s.ColliderModels.end())
            {
                std::string loadError;
                ResourceHandle handle = s.Resources.LoadAsset<ModelData>(asset, &loadError);
                if (!handle)
                {
                    if (providerError)
                        *providerError = loadError.empty()
                            ? "Could not load mesh collider model asset." : loadError;
                    return false;
                }
                found = s.ColliderModels.emplace(asset, handle).first;
            }
            const ModelData* model = s.Resources.Get<ModelData>(found->second);
            if (!model)
            {
                if (providerError) *providerError = "Mesh collider model asset is unavailable.";
                return false;
            }
            if (meshIndex < 0 || static_cast<std::size_t>(meshIndex) >= model->Meshes.size())
            {
                if (providerError) *providerError = "Mesh collider mesh index is out of range.";
                return false;
            }
            const MeshData& mesh = model->Meshes[static_cast<std::size_t>(meshIndex)];
            if (!mesh.IsValid())
            {
                if (providerError) *providerError = "Mesh collider geometry is empty.";
                return false;
            }
            out.Vertices.clear();
            out.Vertices.reserve(mesh.Vertices.size());
            for (const ResourceVertex& vertex : mesh.Vertices)
                out.Vertices.push_back(vertex.Position);
            out.Indices = mesh.Indices;
            return true;
        });
        s.Character = std::make_unique<CharacterController>(s.Physics, *s.ScenePtr);
        if (!s.Physics.Sync(*s.ScenePtr, &message))
        {
            Shutdown();
            if (error) *error = message;
            return false;
        }
        if (options.Audio)
        {
            s.AudioReady = s.Audio.Initialize(&message);
            if (!s.AudioReady && options.RequireAudio) { Shutdown(); if (error) *error = message; return false; }
        }
        message.clear();
        if (!SyncRenderables(message)) { Shutdown(); if (error) *error = message; return false; }
        s.Paused = false;
        s.Scripts.ClearErrors();
        if (options.Scripts)
        {
            s.Scripts.Sync(*s.ScenePtr, this);
            s.Scripts.StartPending();
        }
        if (error) error->clear();
        return true;
    }

    void SceneRuntime::Shutdown() noexcept
    {
        auto& s = *m_Impl;
        if (!s.ScenePtr) return;
        s.Scripts.Shutdown();
        s.Audio.Shutdown(); s.AudioReady = false;
        s.ActionMaps.ClearMaps();
        s.Character.reset();
        s.Physics.Shutdown();
        for (const auto& [asset, handle] : s.ColliderModels)
        {
            (void)asset;
            (void)s.Resources.Release(handle);
        }
        s.ColliderModels.clear();
        ClearBindings();
        s.Resources.Shutdown();
        s.ScenePtr = nullptr; s.RendererPtr = nullptr;
    }

    bool SceneRuntime::StepFixed(float seconds, std::string* error)
    {
        if (!m_Impl->ScenePtr) { if (error) *error = "Scene runtime is not initialized."; return false; }
        if (m_Impl->Options.Scripts && !m_Impl->Paused)
            m_Impl->Scripts.FixedUpdate(*m_Impl->ScenePtr, this, seconds);
        return m_Impl->Physics.Step(*m_Impl->ScenePtr, seconds, error);
    }

    void SceneRuntime::SetPaused(bool paused)
    {
        m_Impl->Paused = paused;
        m_Impl->Audio.SetPaused(paused);
    }

    bool SceneRuntime::Update(float seconds, std::string* error)
    {
        auto& s = *m_Impl;
        if (!s.ScenePtr) { if (error) *error = "Scene runtime is not initialized."; return false; }
        if (s.Options.Scripts && !s.Paused)
            s.Scripts.Update(*s.ScenePtr, this, seconds);
        std::string message;
        if (!SyncRenderables(message)) { if (error) *error = message; return false; }
        s.Animation.Update(*s.ScenePtr, seconds);
        s.Particles.Update(*s.ScenePtr, seconds);
        s.NavigationRuntime.Update(*s.ScenePtr, s.Navigation, seconds);
        auto& r = s.ScenePtr->GetRegistry();
        for (auto& [key, b] : s.Bindings)
        {
            (void)key;
            if (!b.Description.Skinned || !r.IsAlive(b.EntityId)) continue;
            const auto* pose = s.Animation.GetPose(b.EntityId);
            const auto* model = s.Resources.Get<ModelData>(b.Model);
            if (!pose || !model) continue;
            const auto& skin = model->SkinnedMeshes[b.Description.MeshIndex];
            std::vector<Math::Vector3> positions;
            SkinPositions(skin.BindPositions, skin.Influences, model->Rig, *pose, positions);
            for (std::size_t i = 0; i < positions.size(); ++i) b.Vertices[i].Position = positions[i];
            if (!s.RendererPtr->UpdateMeshVertices(b.Mesh->Handle, b.Vertices))
            { if (error) *error = "Could not update skinned mesh."; return false; }
        }
        if (s.AudioReady && !s.Audio.Update(*s.ScenePtr, s.Resources, &message))
        { if (error) *error = message; return false; }
        if (error) error->clear();
        return true;
    }

    void SceneRuntime::Draw(int width, int height)
    {
        auto& s = *m_Impl;
        if (!s.ScenePtr || width <= 0 || height <= 0) return;
        const Entity primaryCamera = FindPrimaryCamera(*s.ScenePtr);
        if (!primaryCamera)
        {
            if (!s.WarnedMissingPrimaryCamera)
            {
                MF_CORE_WARN("SceneRuntime: no Primary camera is set; mark a Camera3D entity as Primary to render the game.");
                s.WarnedMissingPrimaryCamera = true;
            }
            return;
        }
        s.WarnedMissingPrimaryCamera = false;

        const auto& registry = s.ScenePtr->GetRegistry();
        if (!registry.Has<CameraComponent>(primaryCamera) || !registry.Has<Transform>(primaryCamera))
            return;
        const CameraComponent& c = registry.Get<CameraComponent>(primaryCamera);
        const float aspect = float(width) / float(height);
        Camera camera;
        try
        {
            if (c.Orthographic) camera.SetOrthographic(c.OrthographicHeight, aspect, c.NearPlane, c.FarPlane);
            else camera.SetPerspective(c.VerticalFovDegrees, aspect, c.NearPlane, c.FarPlane);
        }
        catch (const std::exception& error)
        {
            MF_CORE_WARN("SceneRuntime: Primary camera has invalid projection settings: {}", error.what());
            return;
        }
        (void)s.RendererPtr->DrawScene(*s.ScenePtr,
            glm::inverse(s.ScenePtr->GetWorldTransform(primaryCamera)), camera.GetProjectionMatrix());
    }

    void SceneRuntime::ClearBindings() noexcept
    {
        auto& s = *m_Impl;
        auto& registry = s.ScenePtr->GetRegistry();
        for (auto& [key, binding] : s.Bindings)
        {
            (void)key;
            if (registry.IsAlive(binding.EntityId))
            {
                if (registry.Has<AnimatorComponent>(binding.EntityId))
                {
                    auto& a = registry.Get<AnimatorComponent>(binding.EntityId);
                    a.RuntimeSkeleton = nullptr; a.RuntimeClip = nullptr;
                }
                if (registry.Has<MeshRenderer>(binding.EntityId)) registry.Remove<MeshRenderer>(binding.EntityId);
            }
            binding.Mesh.reset(); binding.Surface.reset();
            (void)s.Resources.Release(binding.Model);
            (void)s.Resources.Release(binding.Material);
        }
        s.Bindings.clear(); s.Meshes.clear(); s.Materials.clear();
        s.Animation.Reset();
    }

    bool SceneRuntime::SyncRenderables(std::string& error)
    {
        auto& s = *m_Impl;
        auto& r = s.ScenePtr->GetRegistry();
        for (auto it = s.Bindings.begin(); it != s.Bindings.end();)
        {
            auto& b = it->second;
            if (!r.IsAlive(b.EntityId) || !r.Has<RenderableComponent>(b.EntityId) ||
                !(r.Get<RenderableComponent>(b.EntityId) == b.Description))
            {
                if (r.IsAlive(b.EntityId))
                {
                    if (r.Has<AnimatorComponent>(b.EntityId)) {
                        auto& a = r.Get<AnimatorComponent>(b.EntityId); a.RuntimeSkeleton = nullptr; a.RuntimeClip = nullptr;
                    }
                    if (r.Has<MeshRenderer>(b.EntityId)) r.Remove<MeshRenderer>(b.EntityId);
                }
                b.Mesh.reset(); b.Surface.reset();
                (void)s.Resources.Release(b.Model); (void)s.Resources.Release(b.Material);
                it = s.Bindings.erase(it);
            }
            else ++it;
        }
        bool success = true;
        r.Each<RenderableComponent>([&](Entity entity, const RenderableComponent& c) {
            if (!success) return;
            const auto key = Key(entity);
            if (s.Bindings.contains(key)) return;
            Impl::Binding b;
            b.EntityId = entity; b.Description = c;
            b.Model = s.Resources.LoadAsset<ModelData>(c.Model, &error);
            if (!b.Model) { success = false; return; }
            b.Material = s.Resources.LoadAsset<MaterialData>(c.Material, &error);
            auto fail = [&]() {
                b.Mesh.reset(); b.Surface.reset();
                (void)s.Resources.Release(b.Model); (void)s.Resources.Release(b.Material);
                success = false;
            };
            const auto* model = s.Resources.Get<ModelData>(b.Model);
            const auto* material = s.Resources.Get<MaterialData>(b.Material);
            if (!model || !material) { fail(); return; }
            const MeshData* mesh = nullptr;
            if (c.Skinned && c.MeshIndex < model->SkinnedMeshes.size()) mesh = &model->SkinnedMeshes[c.MeshIndex].Mesh;
            if (!c.Skinned && c.MeshIndex < model->Meshes.size()) mesh = &model->Meshes[c.MeshIndex];
            if (!mesh) { error = "Renderable mesh index is invalid."; fail(); return; }
            const auto meshKey = std::make_pair(b.Model.Id, c.MeshIndex);
            if (!c.Skinned) b.Mesh = s.Meshes[meshKey].lock();
            if (!b.Mesh)
            {
                b.Mesh = std::make_shared<Impl::GpuMesh>(); b.Mesh->Device = s.RendererPtr;
                for (const auto& v : mesh->Vertices)
                    b.Vertices.push_back({v.Position, {v.Color.x, v.Color.y, v.Color.z, v.Color.w}, v.TexCoord,
                        v.Normal, v.Tangent, v.Bitangent});
                if (!s.RendererPtr->CreateMesh(b.Vertices, mesh->Indices, b.Mesh->Handle, &error)) { fail(); return; }
                if (!c.Skinned) s.Meshes[meshKey] = b.Mesh;
            }
            b.Surface = s.Materials[b.Material.Id].lock();
            if (!b.Surface)
            {
                b.Surface = std::make_shared<Impl::GpuMaterial>(); b.Surface->Device = s.RendererPtr;
                auto& gpu = *b.Surface;
                if (!s.RendererPtr->CreateShader(material->Shader.VertexSource, material->Shader.FragmentSource, gpu.Shader, &error))
                { fail(); return; }
                if (material->Texture && !s.RendererPtr->CreateTexture(material->Texture->Width, material->Texture->Height,
                    material->Texture->Rgba, gpu.Texture, &error)) { fail(); return; }
                if (material->NormalMap && !s.RendererPtr->CreateTexture(
                    material->NormalMap->Width, material->NormalMap->Height,
                    material->NormalMap->Rgba, gpu.NormalTexture, &error)) { fail(); return; }
                MaterialDescription description;
                description.Shader = gpu.Shader;
                description.Tint = {material->Tint.x, material->Tint.y, material->Tint.z, material->Tint.w};
                description.Texture = gpu.Texture;
                description.NormalMap = gpu.NormalTexture;
                description.Emissive = {material->Emissive.x, material->Emissive.y,
                    material->Emissive.z, material->Emissive.w};
                description.Metallic = material->Metallic;
                description.Roughness = material->Roughness;
                description.Opacity = material->Opacity;
                if (!s.RendererPtr->CreateMaterial(description, gpu.Handle, &error)) { fail(); return; }
                s.Materials[b.Material.Id] = b.Surface;
            }
            if (r.Has<MeshRenderer>(entity)) { error = "Renderable already has a renderer binding."; fail(); return; }
            r.Emplace<MeshRenderer>(entity, MeshRenderer{b.Mesh->Handle, b.Surface->Handle, c.Visible, c.CastShadows});
            s.Bindings.emplace(key, std::move(b));
        });
        if (!success) return false;
        for (auto& [key, b] : s.Bindings)
        {
            (void)key;
            if (!r.Has<AnimatorComponent>(b.EntityId)) continue;
            auto& a = r.Get<AnimatorComponent>(b.EntityId);
            const auto* model = s.Resources.Get<ModelData>(b.Model);
            if (a.Model.IsValid() && a.Model != b.Description.Model)
            { error = "Animator and renderable must reference the same model."; return false; }
            a.RuntimeSkeleton = &model->Rig;
            a.RuntimeClip = nullptr;
            for (const auto& clip : model->Animations)
                if (a.ClipName.empty() || clip.Name == a.ClipName) { a.RuntimeClip = &clip; break; }
        }
        return true;
    }

}
