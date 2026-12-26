#pragma once

#include <ECS/ECS.h>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai
{
    // Describes an engine component that can be added through the Inspector's Add Component
    // workflow. Subsystems register descriptors alongside their component serializers so future
    // components automatically participate in the menu without editor-specific hard-coding.
    struct ComponentDescriptor
    {
        std::string Name;
        // Menu grouping such as "General", "Rendering", "Physics", "Audio", "Gameplay".
        std::string Category = "General";
        int Order = 0;
        // Returns false when the entity already has the component or an incompatible component.
        std::function<bool(const Registry&, Entity)> CanAdd;
        std::function<void(Registry&, Entity)> Add;
        // Hidden descriptors participate in AddComponentToEntity but are omitted from menus.
        bool Hidden = false;
    };

    void RegisterComponentDescriptor(ComponentDescriptor descriptor);
    [[nodiscard]] std::vector<ComponentDescriptor> GetComponentDescriptors();
    [[nodiscard]] std::vector<ComponentDescriptor> GetComponentDescriptors(std::string_view category);
    [[nodiscard]] const ComponentDescriptor* FindComponentDescriptor(std::string_view name);
    // Validates uniqueness/exclusion rules and adds a registered component to the entity.
    [[nodiscard]] bool AddComponentToEntity(
        Registry& registry,
        Entity entity,
        std::string_view name,
        std::string* error = nullptr);
}
