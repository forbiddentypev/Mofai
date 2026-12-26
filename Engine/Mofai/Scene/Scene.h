#pragma once

#include "ComponentSerialization.h"
#include "Components.h"
#include "Transform.h"

#include <ECS/ECS.h>

#include <algorithm>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai
{
    // Registers scene-owned component serializers and descriptors (Camera, SceneInstance).
    void RegisterSceneComponentSerializers();

    class Scene
    {
    public:
        Scene() = default;
        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        [[nodiscard]] Entity CreateEntity()
        {
            const Entity entity = m_Registry.Create();
            m_Registry.Emplace<Transform>(entity);
            m_Registry.Emplace<Hierarchy>(entity);
            return entity;
        }

        [[nodiscard]] Entity CreateEntity(std::string name)
        {
            const Entity entity = CreateEntity();
            m_Registry.Emplace<NameComponent>(entity, NameComponent{std::move(name)});
            return entity;
        }

        // Removes all Scene-created entities and invalidates their handles.
        // Subsequent entity creation reuses indices from 0 upward.
        void Clear()
        {
            m_Registry.Clear();
        }

        [[nodiscard]] std::vector<Entity> GetEntities() const
        {
            std::vector<Entity> entities;
            m_Registry.Each<Hierarchy>([&entities](Entity entity, const Hierarchy&) {
                entities.push_back(entity);
            });
            std::sort(entities.begin(), entities.end(), [](Entity left, Entity right) {
                return left.GetIndex() < right.GetIndex();
            });
            return entities;
        }

        bool DestroyEntity(Entity entity)
        {
            if (!m_Registry.IsAlive(entity))
                return false;

            std::vector<Entity> children;
            m_Registry.Each<Hierarchy>([&](Entity candidate, const Hierarchy& hierarchy) {
                if (hierarchy.Parent == entity)
                    children.push_back(candidate);
            });
            if (!m_Registry.Destroy(entity))
                return false;
            for (const Entity child : children)
                m_Registry.Get<Hierarchy>(child).Parent = {};
            return true;
        }

        // Reparenting preserves local Transform values. Returns false for invalid entities or a cycle.
        [[nodiscard]] bool SetParent(Entity child, Entity parent)
        {
            if (!IsSceneEntity(child) || !IsSceneEntity(parent) || child == parent)
                return false;

            std::vector<Entity> ancestors;
            for (Entity ancestor = parent; ancestor; ancestor = GetParent(ancestor))
            {
                if (ancestor == child || std::find(ancestors.begin(), ancestors.end(), ancestor) != ancestors.end())
                    return false;
                ancestors.push_back(ancestor);
            }

            m_Registry.Get<Hierarchy>(child).Parent = parent;
            return true;
        }

        // Detaching preserves the entity's local Transform, which becomes its world Transform as a root.
        [[nodiscard]] bool Detach(Entity entity)
        {
            if (!IsSceneEntity(entity))
                return false;
            auto& hierarchy = m_Registry.Get<Hierarchy>(entity);
            if (!hierarchy.Parent)
                return false;
            hierarchy.Parent = {};
            return true;
        }

        [[nodiscard]] Entity GetParent(Entity entity) const noexcept
        {
            if (!IsSceneEntity(entity))
                return {};
            const Entity parent = m_Registry.Get<Hierarchy>(entity).Parent;
            return IsSceneEntity(parent) ? parent : Entity{};
        }

        [[nodiscard]] std::vector<Entity> GetChildren(Entity parent) const
        {
            std::vector<Entity> children;
            if (!IsSceneEntity(parent))
                return children;

            m_Registry.Each<Hierarchy>([&](Entity candidate, const Hierarchy& hierarchy) {
                if (hierarchy.Parent == parent)
                    children.push_back(candidate);
            });
            std::sort(children.begin(), children.end(), [](Entity left, Entity right) {
                return left.GetIndex() < right.GetIndex();
            });
            return children;
        }

        [[nodiscard]] Math::Matrix4 GetWorldTransform(Entity entity) const
        {
            if (!IsSceneEntity(entity))
                throw std::invalid_argument("Cannot get the world transform of an invalid scene entity.");

            Math::Matrix4 world{1.0f};
            std::vector<Entity> visited;
            for (Entity current = entity; current; current = GetParent(current))
            {
                if (std::find(visited.begin(), visited.end(), current) != visited.end())
                    throw std::logic_error("Scene hierarchy contains a cycle.");
                visited.push_back(current);
                world = m_Registry.Get<Transform>(current).GetMatrix() * world;
            }
            return world;
        }

        void SetName(Entity entity, std::string name)
        {
            if (!IsSceneEntity(entity))
                throw std::invalid_argument("Cannot name an invalid scene entity.");
            if (m_Registry.Has<NameComponent>(entity))
                m_Registry.Get<NameComponent>(entity).Value = std::move(name);
            else
                m_Registry.Emplace<NameComponent>(entity, NameComponent{std::move(name)});
        }

        [[nodiscard]] std::string_view GetName(Entity entity) const noexcept
        {
            if (!IsSceneEntity(entity) || !m_Registry.Has<NameComponent>(entity))
                return {};
            return m_Registry.Get<NameComponent>(entity).Value;
        }

        [[nodiscard]] std::optional<Entity> FindEntityByName(std::string_view name) const
        {
            std::optional<Entity> result;
            m_Registry.Each<NameComponent>([&](Entity entity, const NameComponent& component) {
                if (!result && component.Value == name)
                    result = entity;
            });
            return result;
        }

        // Version 2 adds optional entity names and registered ECS component records. Version 1 files
        // remain loadable. Component serializers must be registered before saving/loading them.
        [[nodiscard]] bool Save(std::ostream& output, std::string* error = nullptr) const;
        [[nodiscard]] bool Load(std::istream& input, std::string* error = nullptr,
            std::vector<std::string>* warnings = nullptr);
        [[nodiscard]] bool SaveToFile(const std::filesystem::path& file, std::string* error = nullptr) const;
        [[nodiscard]] bool LoadFromFile(
            const std::filesystem::path& file,
            std::string* error = nullptr,
            std::vector<std::string>* warnings = nullptr);

        [[nodiscard]] Registry& GetRegistry() noexcept { return m_Registry; }
        [[nodiscard]] const Registry& GetRegistry() const noexcept { return m_Registry; }

    private:
        struct Hierarchy
        {
            Entity Parent;
        };

        [[nodiscard]] bool IsSceneEntity(Entity entity) const noexcept
        {
            return m_Registry.IsAlive(entity) && m_Registry.Has<Hierarchy>(entity);
        }

        Registry m_Registry;
    };
}
