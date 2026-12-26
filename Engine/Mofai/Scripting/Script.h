#pragma once

#include <ECS/ECS.h>
#include <Scene/Scene.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Mofai
{
    class SceneRuntime;

    // Base class for reusable ECS scripts attached to entities via ScriptComponent.
    // Register subclasses with MOFAI_REGISTER_SCRIPT or RegisterScript so they appear in the
    // Inspector under Add Component -> Script and are instantiated automatically by SceneRuntime.
    class Script
    {
    public:
        virtual ~Script() = default;

        virtual void OnAttach() {}
        virtual void OnStart() {}
        virtual void OnUpdate(float deltaTime) { (void)deltaTime; }
        virtual void OnFixedUpdate(float fixedDeltaTime) { (void)fixedDeltaTime; }
        virtual void OnDestroy() {}

        [[nodiscard]] Entity GetEntity() const noexcept { return m_Entity; }
        [[nodiscard]] Scene* TryGetScene() const noexcept { return m_Scene; }
        [[nodiscard]] Scene& GetScene() const
        {
            if (!m_Scene)
                throw std::logic_error("Script is not attached to a Scene.");
            return *m_Scene;
        }
        [[nodiscard]] SceneRuntime* GetRuntime() const noexcept { return m_Runtime; }
        [[nodiscard]] const std::string& GetScriptName() const noexcept { return m_ScriptName; }

        [[nodiscard]] Transform& GetTransform()
        {
            return GetComponent<Transform>();
        }
        [[nodiscard]] const Transform& GetTransform() const
        {
            return GetComponent<Transform>();
        }

        template<typename T>
        [[nodiscard]] bool HasComponent() const
        {
            return m_Scene && m_Entity && m_Scene->GetRegistry().IsAlive(m_Entity) &&
                m_Scene->GetRegistry().Has<T>(m_Entity);
        }

        template<typename T>
        [[nodiscard]] T& GetComponent()
        {
            return GetScene().GetRegistry().Get<T>(m_Entity);
        }

        template<typename T>
        [[nodiscard]] const T& GetComponent() const
        {
            return GetScene().GetRegistry().Get<T>(m_Entity);
        }

        template<typename T, typename... Args>
        T& AddComponent(Args&&... args)
        {
            return GetScene().GetRegistry().Emplace<T>(m_Entity, std::forward<Args>(args)...);
        }

    private:
        friend class ScriptRuntime;

        void BindContext(Scene* scene, Entity entity, SceneRuntime* runtime, std::string scriptName)
        {
            m_Scene = scene;
            m_Entity = entity;
            m_Runtime = runtime;
            m_ScriptName = std::move(scriptName);
        }

        Scene* m_Scene = nullptr;
        Entity m_Entity;
        SceneRuntime* m_Runtime = nullptr;
        std::string m_ScriptName;
    };

    // One attached script reference on an entity.
    struct ScriptEntry
    {
        std::string Name;
        bool Enabled = true;

        friend bool operator==(const ScriptEntry&, const ScriptEntry&) = default;
    };

    // Serialized list of reusable scripts attached to an entity. Storing a vector inside a single
    // component allows multiple scripts per entity while fitting Mofai's one-component-per-type ECS.
    struct ScriptComponent
    {
        std::vector<ScriptEntry> Scripts;

        [[nodiscard]] bool HasScript(std::string_view name) const noexcept
        {
            for (const ScriptEntry& entry : Scripts)
            {
                if (entry.Name == name)
                    return true;
            }
            return false;
        }

        bool AddScript(std::string name, bool enabled = true)
        {
            if (name.empty() || HasScript(name))
                return false;
            Scripts.push_back(ScriptEntry{std::move(name), enabled});
            return true;
        }

        bool RemoveScript(std::string_view name)
        {
            for (auto it = Scripts.begin(); it != Scripts.end(); ++it)
            {
                if (it->Name == name)
                {
                    Scripts.erase(it);
                    return true;
                }
            }
            return false;
        }

        friend bool operator==(const ScriptComponent&, const ScriptComponent&) = default;
    };

    using ScriptFactory = std::function<std::unique_ptr<Script>()>;

    struct ScriptMetadata
    {
        std::string Name;
        std::string Category;
        std::string Description;
        ScriptFactory Factory;
    };

    // Global script registry shared by Editor and SceneRuntime.
    bool RegisterScript(ScriptMetadata metadata);
    bool RegisterScript(
        std::string name,
        ScriptFactory factory,
        std::string category = {},
        std::string description = {});
    void UnregisterScript(std::string_view name);
    [[nodiscard]] std::optional<ScriptMetadata> FindRegisteredScript(std::string_view name);
    [[nodiscard]] std::vector<ScriptMetadata> GetRegisteredScripts();
    [[nodiscard]] std::unique_ptr<Script> CreateScriptInstance(std::string_view name);

    // Registers the Script component serializer with the global component serialization registry.
    void RegisterScriptComponentSerializers();

    // Manages live Script instances for a SceneRuntime (or standalone Scene in tests).
    class ScriptRuntime
    {
    public:
        ScriptRuntime() = default;
        ~ScriptRuntime();
        ScriptRuntime(const ScriptRuntime&) = delete;
        ScriptRuntime& operator=(const ScriptRuntime&) = delete;

        void Sync(Scene& scene, SceneRuntime* runtime = nullptr);
        void StartPending();
        void FixedUpdate(Scene& scene, SceneRuntime* runtime, float fixedDeltaTime);
        void Update(Scene& scene, SceneRuntime* runtime, float deltaTime);
        void Shutdown() noexcept;

        [[nodiscard]] std::size_t GetActiveInstanceCount() const noexcept { return m_Instances.size(); }
        [[nodiscard]] const std::vector<std::string>& GetErrors() const noexcept { return m_Errors; }
        void ClearErrors() noexcept { m_Errors.clear(); m_ReportedMissing.clear(); }

    private:
        struct LiveInstance
        {
            Entity EntityId;
            std::string Name;
            std::unique_ptr<Script> Instance;
            bool Started = false;
            bool Faulted = false;
        };

        void DestroyInstance(LiveInstance& entry) noexcept;
        void RecordError(std::string message);

        std::vector<LiveInstance> m_Instances;
        std::vector<std::string> m_Errors;
        std::unordered_set<std::string> m_ReportedMissing;
    };

    template<typename T>
    struct ScriptRegistrar
    {
        explicit ScriptRegistrar(
            std::string name,
            std::string category = {},
            std::string description = {})
        {
            RegisterScript(
                std::move(name),
                []() -> std::unique_ptr<Script> { return std::make_unique<T>(); },
                std::move(category),
                std::move(description));
        }
    };
}

#define MOFAI_REGISTER_SCRIPT_JOIN_IMPL(a, b) a##b
#define MOFAI_REGISTER_SCRIPT_JOIN(a, b) MOFAI_REGISTER_SCRIPT_JOIN_IMPL(a, b)

#define MOFAI_REGISTER_SCRIPT(ScriptType, ScriptName) \
    namespace \
    { \
        const ::Mofai::ScriptRegistrar<ScriptType> \
            MOFAI_REGISTER_SCRIPT_JOIN(g_MofaiScriptRegistrar_, __LINE__){ScriptName}; \
    }
