#include "Script.h"

#include <Core/Logging/Logger.h>
#include <Scene/ComponentSerialization.h>

#include <algorithm>
#include <cmath>
#include <exception>
#include <map>
#include <mutex>
#include <string>

namespace Mofai
{
    namespace
    {
        struct ScriptRegistryState
        {
            std::mutex Mutex;
            std::map<std::string, ScriptMetadata, std::less<>> Scripts;
        };

        ScriptRegistryState& RegistryState()
        {
            static ScriptRegistryState state;
            return state;
        }

        std::string MissingKey(Entity entity, const std::string& name)
        {
            return std::to_string(entity.GetIndex()) + ":" +
                std::to_string(entity.GetGeneration()) + ":" + name;
        }
    }

    bool RegisterScript(ScriptMetadata metadata)
    {
        if (metadata.Name.empty() || !metadata.Factory)
            return false;
        auto& state = RegistryState();
        std::lock_guard<std::mutex> lock(state.Mutex);
        state.Scripts[metadata.Name] = std::move(metadata);
        return true;
    }

    bool RegisterScript(
        std::string name,
        ScriptFactory factory,
        std::string category,
        std::string description)
    {
        ScriptMetadata metadata;
        metadata.Name = std::move(name);
        metadata.Category = std::move(category);
        metadata.Description = std::move(description);
        metadata.Factory = std::move(factory);
        return RegisterScript(std::move(metadata));
    }

    void UnregisterScript(std::string_view name)
    {
        auto& state = RegistryState();
        std::lock_guard<std::mutex> lock(state.Mutex);
        const auto it = state.Scripts.find(name);
        if (it != state.Scripts.end())
            state.Scripts.erase(it);
    }

    std::optional<ScriptMetadata> FindRegisteredScript(std::string_view name)
    {
        auto& state = RegistryState();
        std::lock_guard<std::mutex> lock(state.Mutex);
        const auto it = state.Scripts.find(name);
        if (it == state.Scripts.end())
            return std::nullopt;
        return it->second;
    }

    std::vector<ScriptMetadata> GetRegisteredScripts()
    {
        auto& state = RegistryState();
        std::lock_guard<std::mutex> lock(state.Mutex);
        std::vector<ScriptMetadata> scripts;
        scripts.reserve(state.Scripts.size());
        for (const auto& [name, metadata] : state.Scripts)
        {
            (void)name;
            scripts.push_back(metadata);
        }
        return scripts;
    }

    std::unique_ptr<Script> CreateScriptInstance(std::string_view name)
    {
        const auto metadata = FindRegisteredScript(name);
        if (!metadata || !metadata->Factory)
            return nullptr;
        return metadata->Factory();
    }

    void RegisterScriptComponentSerializers()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            RegisterComponentSerializer(MakeComponentSerializer<ScriptComponent>(
                "Script",
                1,
                [](const ScriptComponent& component, ComponentWriter& writer, std::string&) {
                    writer.Int("count", component.Scripts.size());
                    for (std::size_t i = 0; i < component.Scripts.size(); ++i)
                    {
                        const std::string suffix = std::to_string(i);
                        writer.String("s" + suffix, component.Scripts[i].Name);
                        writer.Bool("e" + suffix, component.Scripts[i].Enabled);
                    }
                    return true;
                },
                [](ScriptComponent& component, const ComponentReader& reader, std::string& error) {
                    std::uint32_t count = 0;
                    if (!reader.Int("count", count))
                    {
                        error = "Script component is missing a valid script count.";
                        return false;
                    }
                    component.Scripts.clear();
                    component.Scripts.reserve(count);
                    for (std::uint32_t i = 0; i < count; ++i)
                    {
                        const std::string suffix = std::to_string(i);
                        ScriptEntry entry;
                        if (!reader.String("s" + suffix, entry.Name) || entry.Name.empty())
                        {
                            error = "Script component contains an invalid or empty script name.";
                            return false;
                        }
                        if (reader.Has("e" + suffix) && !reader.Bool("e" + suffix, entry.Enabled))
                        {
                            error = "Script component contains an invalid enabled flag.";
                            return false;
                        }
                        if (!component.HasScript(entry.Name))
                            component.Scripts.push_back(std::move(entry));
                    }
                    return reader.Finish(error);
                }));
        });
    }

    ScriptRuntime::~ScriptRuntime()
    {
        Shutdown();
    }

    void ScriptRuntime::RecordError(std::string message)
    {
        MF_CORE_ERROR("ScriptRuntime: {}", message);
        m_Errors.push_back(std::move(message));
    }

    void ScriptRuntime::DestroyInstance(LiveInstance& entry) noexcept
    {
        if (!entry.Instance)
            return;
        try
        {
            entry.Instance->OnDestroy();
        }
        catch (const std::exception& exception)
        {
            try
            {
                RecordError("Exception in OnDestroy() of '" + entry.Name + "': " + exception.what());
            }
            catch (...)
            {
            }
        }
        catch (...)
        {
            try
            {
                RecordError("Unknown exception in OnDestroy() of '" + entry.Name + "'.");
            }
            catch (...)
            {
            }
        }
        entry.Instance.reset();
    }

    void ScriptRuntime::Sync(Scene& scene, SceneRuntime* runtime)
    {
        auto& registry = scene.GetRegistry();

        // Remove instances whose entity died, lost ScriptComponent, or removed/disabled the script.
        for (std::size_t i = m_Instances.size(); i > 0; --i)
        {
            LiveInstance& live = m_Instances[i - 1];
            bool keep = false;
            if (live.EntityId && registry.IsAlive(live.EntityId) &&
                registry.Has<ScriptComponent>(live.EntityId))
            {
                const ScriptComponent& component = registry.Get<ScriptComponent>(live.EntityId);
                for (const ScriptEntry& entry : component.Scripts)
                {
                    if (entry.Name == live.Name && entry.Enabled)
                    {
                        keep = true;
                        break;
                    }
                }
            }
            if (!keep)
            {
                DestroyInstance(live);
                m_Instances.erase(m_Instances.begin() + static_cast<std::ptrdiff_t>(i - 1));
            }
        }

        // Attach newly added or newly enabled script entries in deterministic entity order.
        for (const Entity entity : scene.GetEntities())
        {
            if (!registry.Has<ScriptComponent>(entity))
                continue;
            const ScriptComponent& component = registry.Get<ScriptComponent>(entity);
            for (const ScriptEntry& entry : component.Scripts)
            {
                if (!entry.Enabled || entry.Name.empty())
                    continue;
                const bool exists = std::any_of(m_Instances.begin(), m_Instances.end(),
                    [&](const LiveInstance& live) {
                        return live.EntityId == entity && live.Name == entry.Name;
                    });
                if (exists)
                    continue;

                const std::string key = MissingKey(entity, entry.Name);
                std::unique_ptr<Script> instance = CreateScriptInstance(entry.Name);
                if (!instance)
                {
                    if (m_ReportedMissing.insert(key).second)
                        RecordError("Script '" + entry.Name + "' attached to entity " +
                            std::to_string(entity.GetIndex()) + " is not registered.");
                    continue;
                }
                m_ReportedMissing.erase(key);

                LiveInstance live;
                live.EntityId = entity;
                live.Name = entry.Name;
                live.Instance = std::move(instance);
                live.Instance->BindContext(&scene, entity, runtime, entry.Name);
                try
                {
                    live.Instance->OnAttach();
                }
                catch (const std::exception& exception)
                {
                    live.Faulted = true;
                    RecordError("Exception in OnAttach() of '" + live.Name + "': " + exception.what());
                    DestroyInstance(live);
                    continue;
                }
                catch (...)
                {
                    live.Faulted = true;
                    RecordError("Unknown exception in OnAttach() of '" + live.Name + "'.");
                    DestroyInstance(live);
                    continue;
                }
                m_Instances.push_back(std::move(live));
            }
        }
    }

    void ScriptRuntime::StartPending()
    {
        for (std::size_t i = 0; i < m_Instances.size(); ++i)
        {
            LiveInstance& live = m_Instances[i];
            if (live.Started || live.Faulted || !live.Instance)
                continue;
            live.Started = true;
            try
            {
                live.Instance->OnStart();
            }
            catch (const std::exception& exception)
            {
                live.Faulted = true;
                RecordError("Exception in OnStart() of '" + live.Name + "': " + exception.what());
            }
            catch (...)
            {
                live.Faulted = true;
                RecordError("Unknown exception in OnStart() of '" + live.Name + "'.");
            }
        }
    }

    void ScriptRuntime::FixedUpdate(Scene& scene, SceneRuntime* runtime, float fixedDeltaTime)
    {
        if (!std::isfinite(fixedDeltaTime) || fixedDeltaTime <= 0.0f)
            return;
        Sync(scene, runtime);
        StartPending();
        for (std::size_t i = 0; i < m_Instances.size(); ++i)
        {
            LiveInstance& live = m_Instances[i];
            if (live.Faulted || !live.Instance)
                continue;
            try
            {
                live.Instance->OnFixedUpdate(fixedDeltaTime);
            }
            catch (const std::exception& exception)
            {
                live.Faulted = true;
                RecordError("Exception in OnFixedUpdate() of '" + live.Name + "': " + exception.what());
            }
            catch (...)
            {
                live.Faulted = true;
                RecordError("Unknown exception in OnFixedUpdate() of '" + live.Name + "'.");
            }
        }
    }

    void ScriptRuntime::Update(Scene& scene, SceneRuntime* runtime, float deltaTime)
    {
        if (!std::isfinite(deltaTime) || deltaTime < 0.0f)
            return;
        Sync(scene, runtime);
        StartPending();
        for (std::size_t i = 0; i < m_Instances.size(); ++i)
        {
            LiveInstance& live = m_Instances[i];
            if (live.Faulted || !live.Instance)
                continue;
            try
            {
                live.Instance->OnUpdate(deltaTime);
            }
            catch (const std::exception& exception)
            {
                live.Faulted = true;
                RecordError("Exception in OnUpdate() of '" + live.Name + "': " + exception.what());
            }
            catch (...)
            {
                live.Faulted = true;
                RecordError("Unknown exception in OnUpdate() of '" + live.Name + "'.");
            }
        }
    }

    void ScriptRuntime::Shutdown() noexcept
    {
        for (std::size_t i = m_Instances.size(); i > 0; --i)
            DestroyInstance(m_Instances[i - 1]);
        m_Instances.clear();
        m_ReportedMissing.clear();
    }
}
