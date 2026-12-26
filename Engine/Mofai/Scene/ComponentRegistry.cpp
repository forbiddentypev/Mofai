#include "ComponentRegistry.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <utility>

namespace Mofai
{
    namespace
    {
        struct RegistryState
        {
            std::mutex Mutex;
            std::map<std::string, ComponentDescriptor, std::less<>> Descriptors;
        };

        RegistryState& State()
        {
            static RegistryState state;
            return state;
        }
    }

    void RegisterComponentDescriptor(ComponentDescriptor descriptor)
    {
        if (descriptor.Name.empty() || !descriptor.CanAdd || !descriptor.Add)
            return;
        auto& state = State();
        std::lock_guard<std::mutex> lock(state.Mutex);
        unsigned int sequence = 0;
        if (const auto existing = state.Descriptors.find(descriptor.Name);
            existing != state.Descriptors.end())
        {
            sequence = existing->second.Order;
            state.Descriptors.erase(existing);
        }
        if (descriptor.Order == 0)
            descriptor.Order = static_cast<int>(sequence);
        state.Descriptors.insert_or_assign(descriptor.Name, std::move(descriptor));
    }

    std::vector<ComponentDescriptor> GetComponentDescriptors()
    {
        auto& state = State();
        std::lock_guard<std::mutex> lock(state.Mutex);
        std::vector<ComponentDescriptor> descriptors;
        descriptors.reserve(state.Descriptors.size());
        for (const auto& [name, descriptor] : state.Descriptors)
        {
            (void)name;
            descriptors.push_back(descriptor);
        }
        // Registration order is not recoverable from the map, so keep stable category/name order.
        std::stable_sort(descriptors.begin(), descriptors.end(),
            [](const ComponentDescriptor& left, const ComponentDescriptor& right) {
                if (left.Category != right.Category)
                    return left.Category < right.Category;
                if (left.Order != right.Order)
                    return left.Order < right.Order;
                return left.Name < right.Name;
            });
        return descriptors;
    }

    std::vector<ComponentDescriptor> GetComponentDescriptors(std::string_view category)
    {
        std::vector<ComponentDescriptor> filtered;
        for (ComponentDescriptor& descriptor : GetComponentDescriptors())
        {
            if (descriptor.Category == category)
                filtered.push_back(std::move(descriptor));
        }
        return filtered;
    }

    const ComponentDescriptor* FindComponentDescriptor(std::string_view name)
    {
        auto& state = State();
        std::lock_guard<std::mutex> lock(state.Mutex);
        const auto found = state.Descriptors.find(name);
        return found == state.Descriptors.end() ? nullptr : &found->second;
    }

    bool AddComponentToEntity(
        Registry& registry,
        Entity entity,
        std::string_view name,
        std::string* error)
    {
        if (error)
            error->clear();
        if (!entity || !registry.IsAlive(entity))
        {
            if (error)
                *error = "Cannot add a component to an invalid entity.";
            return false;
        }
        const ComponentDescriptor* descriptor = FindComponentDescriptor(name);
        if (!descriptor)
        {
            if (error)
                *error = "Unknown component type: " + std::string{name};
            return false;
        }
        if (!descriptor->CanAdd(registry, entity))
        {
            if (error)
                *error = "Component '" + descriptor->Name +
                    "' is already present or incompatible with another component on this entity.";
            return false;
        }
        descriptor->Add(registry, entity);
        return true;
    }
}
