#include "ActionMap.h"
#include "Input.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include <utility>

namespace Mofai
{
    const ActionDefinition* ActionMapDefinition::FindAction(std::string_view name) const noexcept
    {
        const auto it = std::find_if(Actions.begin(), Actions.end(),
            [name](const ActionDefinition& action) { return action.Name == name; });
        return it == Actions.end() ? nullptr : &*it;
    }

    ActionDefinition* ActionMapDefinition::FindAction(std::string_view name) noexcept
    {
        const auto it = std::find_if(Actions.begin(), Actions.end(),
            [name](const ActionDefinition& action) { return action.Name == name; });
        return it == Actions.end() ? nullptr : &*it;
    }

    bool ActionMapDefinition::IsValid(std::string* error) const
    {
        if (Name.empty() || Name.find('\n') != std::string::npos || Name.find('\r') != std::string::npos)
        {
            if (error) *error = "Action map names must be non-empty single-line text.";
            return false;
        }
        std::set<std::string> names;
        for (const ActionDefinition& action : Actions)
        {
            if (action.Name.empty() || action.Name.find('\n') != std::string::npos ||
                action.Name.find('\r') != std::string::npos)
            {
                if (error) *error = "Action names must be non-empty single-line text.";
                return false;
            }
            if (!names.insert(action.Name).second)
            {
                if (error) *error = "Duplicate action name '" + action.Name + "'.";
                return false;
            }
            for (const ActionBinding& binding : action.Bindings)
            {
                if (!std::isfinite(binding.Scale.x) || !std::isfinite(binding.Scale.y) ||
                    !std::isfinite(binding.Scale.z) || !std::isfinite(binding.Deadzone) ||
                    binding.Deadzone < 0.0f || binding.Deadzone >= 1.0f)
                {
                    if (error) *error = "Binding scale and deadzone must be finite; deadzone must be in [0, 1).";
                    return false;
                }
            }
        }
        if (error) error->clear();
        return true;
    }

    namespace
    {
        struct RuntimeMap
        {
            ActionMapDefinition Definition;
            std::vector<ActionState> States;
            int Priority = 0;
            bool Enabled = true;
        };

        struct Runtime
        {
            std::vector<RuntimeMap> Maps;
            std::vector<ActionEvent> Events;
            InputControlScheme Scheme = InputControlScheme::Any;
        };

        float AxisValue(const Input& input, GamepadAxis axis)
        {
            const float value = input.GetGamepadAxis(axis);
            // Stick axes are centered at zero; triggers rest at -1 in raw SDL terms and are
            // normalized to 0..1 by the window translation layer.
            if (axis == GamepadAxis::LeftTrigger || axis == GamepadAxis::RightTrigger)
                return std::clamp(value, 0.0f, 1.0f);
            return std::clamp(value, -1.0f, 1.0f);
        }

        float SourceValue(const Input& input, const ActionBinding& binding)
        {
            switch (binding.Source)
            {
                case ActionBindingSource::Key:
                    return input.IsKeyDown(binding.KeyValue) ? 1.0f : 0.0f;
                case ActionBindingSource::MouseButton:
                    return input.IsMouseButtonDown(binding.MouseButtonValue) ? 1.0f : 0.0f;
                case ActionBindingSource::MouseDeltaX:
                    return input.GetMouseDeltaX();
                case ActionBindingSource::MouseDeltaY:
                    return input.GetMouseDeltaY();
                case ActionBindingSource::MouseScrollX:
                    return input.GetScrollXDelta();
                case ActionBindingSource::MouseScrollY:
                    return input.GetScrollYDelta();
                case ActionBindingSource::GamepadButton:
                    return input.IsGamepadButtonDown(binding.GamepadButtonValue) ? 1.0f : 0.0f;
                case ActionBindingSource::GamepadAxis:
                    return AxisValue(input, binding.GamepadAxisValue);
            }
            return 0.0f;
        }

        bool AxisSource(ActionBindingSource source) noexcept
        {
            return source == ActionBindingSource::GamepadAxis ||
                source == ActionBindingSource::MouseDeltaX ||
                source == ActionBindingSource::MouseDeltaY ||
                source == ActionBindingSource::MouseScrollX ||
                source == ActionBindingSource::MouseScrollY;
        }

        float ApplyDeadzone(float value, float deadzone, bool axisSource) noexcept
        {
            if (!axisSource || !std::isfinite(value))
                return value;
            const float magnitude = std::abs(value);
            if (magnitude <= deadzone)
                return 0.0f;
            const float normalized = (magnitude - deadzone) / std::max(1.0f - deadzone, 1.0e-5f);
            return std::copysign(std::min(normalized, 1.0f), value);
        }

        using SourceSignature = std::tuple<int, int, int>;
        SourceSignature Signature(const ActionBinding& binding)
        {
            switch (binding.Source)
            {
                case ActionBindingSource::Key:
                    return {static_cast<int>(binding.Source), static_cast<int>(binding.KeyValue), 0};
                case ActionBindingSource::MouseButton:
                    return {static_cast<int>(binding.Source), static_cast<int>(binding.MouseButtonValue), 0};
                case ActionBindingSource::GamepadButton:
                    return {static_cast<int>(binding.Source), static_cast<int>(binding.GamepadButtonValue), 0};
                case ActionBindingSource::GamepadAxis:
                    return {static_cast<int>(binding.Source), static_cast<int>(binding.GamepadAxisValue), 0};
                default:
                    return {static_cast<int>(binding.Source), 0, 0};
            }
        }

        bool SchemeAllows(InputControlScheme mapScheme, InputControlScheme bindingScheme) noexcept
        {
            if (bindingScheme == InputControlScheme::Any)
                return true;
            if (mapScheme == InputControlScheme::Any)
                return true;
            return mapScheme == bindingScheme;
        }
    }

    struct ActionMapRuntime::Impl : Runtime {};

    ActionMapRuntime::ActionMapRuntime() : m_Impl(std::make_unique<Impl>()) {}
    ActionMapRuntime::~ActionMapRuntime() = default;
    ActionMapRuntime::ActionMapRuntime(ActionMapRuntime&&) noexcept = default;
    ActionMapRuntime& ActionMapRuntime::operator=(ActionMapRuntime&&) noexcept = default;

    bool ActionMapRuntime::AddMap(ActionMapDefinition map, int priority, bool enabled)
    {
        if (!map.IsValid())
            return false;
        auto it = std::find_if(m_Impl->Maps.begin(), m_Impl->Maps.end(),
            [&map](const RuntimeMap& entry) { return entry.Definition.Name == map.Name; });
        if (it != m_Impl->Maps.end())
        {
            std::vector<ActionState> previous = std::move(it->States);
            std::vector<ActionState> remapped;
            remapped.reserve(map.Actions.size());
            for (const ActionDefinition& action : map.Actions)
            {
                ActionState state;
                for (std::size_t index = 0; index < it->Definition.Actions.size() && index < previous.size(); ++index)
                {
                    if (it->Definition.Actions[index].Name == action.Name)
                    {
                        state = previous[index];
                        break;
                    }
                }
                remapped.push_back(state);
            }
            it->Definition = std::move(map);
            it->States = std::move(remapped);
            it->Priority = priority;
            it->Enabled = enabled;
            return true;
        }
        RuntimeMap entry;
        entry.Definition = std::move(map);
        entry.Priority = priority;
        entry.Enabled = enabled;
        entry.States.assign(entry.Definition.Actions.size(), {});
        m_Impl->Maps.push_back(std::move(entry));
        return true;
    }

    bool ActionMapRuntime::RemoveMap(std::string_view mapName)
    {
        const auto it = std::find_if(m_Impl->Maps.begin(), m_Impl->Maps.end(),
            [mapName](const RuntimeMap& entry) { return entry.Definition.Name == mapName; });
        if (it == m_Impl->Maps.end())
            return false;
        m_Impl->Maps.erase(it);
        return true;
    }

    void ActionMapRuntime::ClearMaps() noexcept
    {
        m_Impl->Maps.clear();
        m_Impl->Events.clear();
    }

    bool ActionMapRuntime::HasMap(std::string_view mapName) const noexcept
    {
        return GetMap(mapName) != nullptr;
    }

    const ActionMapDefinition* ActionMapRuntime::GetMap(std::string_view mapName) const noexcept
    {
        const auto it = std::find_if(m_Impl->Maps.begin(), m_Impl->Maps.end(),
            [mapName](const RuntimeMap& entry) { return entry.Definition.Name == mapName; });
        return it == m_Impl->Maps.end() ? nullptr : &it->Definition;
    }

    std::vector<std::string> ActionMapRuntime::GetMapNames() const
    {
        std::vector<std::string> names;
        names.reserve(m_Impl->Maps.size());
        for (const RuntimeMap& map : m_Impl->Maps)
            names.push_back(map.Definition.Name);
        return names;
    }

    bool ActionMapRuntime::SetMapEnabled(std::string_view mapName, bool enabled)
    {
        for (RuntimeMap& map : m_Impl->Maps)
        {
            if (map.Definition.Name == mapName)
            {
                map.Enabled = enabled;
                return true;
            }
        }
        return false;
    }

    bool ActionMapRuntime::IsMapEnabled(std::string_view mapName) const noexcept
    {
        const auto it = std::find_if(m_Impl->Maps.begin(), m_Impl->Maps.end(),
            [mapName](const RuntimeMap& entry) { return entry.Definition.Name == mapName; });
        return it != m_Impl->Maps.end() && it->Enabled;
    }

    bool ActionMapRuntime::SetMapPriority(std::string_view mapName, int priority)
    {
        for (RuntimeMap& map : m_Impl->Maps)
        {
            if (map.Definition.Name == mapName)
            {
                map.Priority = priority;
                return true;
            }
        }
        return false;
    }

    void ActionMapRuntime::SetControlScheme(InputControlScheme scheme) noexcept { m_Impl->Scheme = scheme; }
    InputControlScheme ActionMapRuntime::GetControlScheme() const noexcept { return m_Impl->Scheme; }

    void ActionMapRuntime::Evaluate(const Input& input)
    {
        auto& runtime = *m_Impl;
        runtime.Events.clear();

        std::vector<std::size_t> order(runtime.Maps.size());
        for (std::size_t index = 0; index < order.size(); ++index)
            order[index] = index;
        std::stable_sort(order.begin(), order.end(), [&runtime](std::size_t left, std::size_t right) {
            return runtime.Maps[left].Priority > runtime.Maps[right].Priority;
        });

        std::set<SourceSignature> consumedSources;
        for (const std::size_t mapIndex : order)
        {
            RuntimeMap& map = runtime.Maps[mapIndex];
            map.States.resize(map.Definition.Actions.size());
            for (std::size_t actionIndex = 0; actionIndex < map.Definition.Actions.size(); ++actionIndex)
            {
                ActionDefinition& definition = map.Definition.Actions[actionIndex];
                ActionState& state = map.States[actionIndex];
                const bool wasActive = state.Active;
                state = {};
                state.Active = false;

                Math::Vector3 sum{0.0f};
                float boolMagnitude = 0.0f;
                if (map.Enabled)
                {
                    for (const ActionBinding& binding : definition.Bindings)
                    {
                        if (!SchemeAllows(runtime.Scheme, binding.Scheme))
                            continue;
                        const auto signature = Signature(binding);
                        if (consumedSources.contains(signature))
                            continue;
                        float value = SourceValue(input, binding);
                        value = ApplyDeadzone(value, binding.Deadzone, AxisSource(binding.Source));
                        if (definition.Type == ActionValueType::Bool)
                        {
                            if (std::abs(value) > 1.0e-4f)
                                boolMagnitude = 1.0f;
                        }
                        else
                        {
                            sum += binding.Scale * value;
                        }
                    }
                }

                if (definition.Type == ActionValueType::Bool)
                {
                    state.Active = boolMagnitude > 0.0f;
                    state.Value.x = state.Active ? 1.0f : 0.0f;
                }
                else
                {
                    const float limit = 1.0f;
                    if (definition.Type == ActionValueType::Axis1D)
                    {
                        state.Value.x = std::clamp(sum.x, -limit, limit);
                        state.Active = std::abs(state.Value.x) > 1.0e-4f;
                    }
                    else if (definition.Type == ActionValueType::Axis2D)
                    {
                        state.Value.x = std::clamp(sum.x, -limit, limit);
                        state.Value.y = std::clamp(sum.y, -limit, limit);
                        state.Active = std::abs(state.Value.x) > 1.0e-4f ||
                            std::abs(state.Value.y) > 1.0e-4f;
                    }
                    else
                    {
                        state.Value.x = std::clamp(sum.x, -limit, limit);
                        state.Value.y = std::clamp(sum.y, -limit, limit);
                        state.Value.z = std::clamp(sum.z, -limit, limit);
                        state.Active = std::abs(state.Value.x) > 1.0e-4f ||
                            std::abs(state.Value.y) > 1.0e-4f ||
                            std::abs(state.Value.z) > 1.0e-4f;
                    }
                }

                state.Started = state.Active && !wasActive;
                state.Triggered = state.Active;
                state.Completed = !state.Active && wasActive;
                state.Consumed = false;

                if (map.Enabled && state.Active)
                {
                    if (state.Started)
                        runtime.Events.push_back({map.Definition.Name, definition.Name, ActionPhase::Started, state.Value});
                    runtime.Events.push_back({map.Definition.Name, definition.Name, ActionPhase::Triggered, state.Value});
                }
                else if (map.Enabled && state.Completed)
                {
                    runtime.Events.push_back({map.Definition.Name, definition.Name, ActionPhase::Completed, Math::Vector3{0.0f}});
                }

                if (map.Enabled && state.Active && definition.ConsumeInput)
                {
                    state.Consumed = true;
                    for (const ActionBinding& binding : definition.Bindings)
                    {
                        if (!SchemeAllows(runtime.Scheme, binding.Scheme))
                            continue;
                        // Consume only sources that could contribute, so a consuming action does not
                        // block unrelated maps when its source is inactive.
                        if (std::abs(ApplyDeadzone(SourceValue(input, binding), binding.Deadzone,
                                AxisSource(binding.Source))) > 1.0e-4f)
                            consumedSources.insert(Signature(binding));
                    }
                }
            }
        }
    }

    const ActionState* ActionMapRuntime::FindState(
        std::string_view mapName, std::string_view actionName) const noexcept
    {
        for (const RuntimeMap& map : m_Impl->Maps)
        {
            if (map.Definition.Name != mapName)
                continue;
            for (std::size_t index = 0; index < map.Definition.Actions.size(); ++index)
            {
                if (map.Definition.Actions[index].Name == actionName)
                    return index < map.States.size() ? &map.States[index] : nullptr;
            }
        }
        return nullptr;
    }

    bool ActionMapRuntime::IsActionTriggered(std::string_view mapName, std::string_view actionName) const noexcept
    {
        const ActionState* state = FindState(mapName, actionName);
        return state && state->Triggered;
    }

    bool ActionMapRuntime::IsActionStarted(std::string_view mapName, std::string_view actionName) const noexcept
    {
        const ActionState* state = FindState(mapName, actionName);
        return state && state->Started;
    }

    bool ActionMapRuntime::IsActionCompleted(std::string_view mapName, std::string_view actionName) const noexcept
    {
        const ActionState* state = FindState(mapName, actionName);
        return state && state->Completed;
    }

    bool ActionMapRuntime::WasActionConsumed(std::string_view mapName, std::string_view actionName) const noexcept
    {
        const ActionState* state = FindState(mapName, actionName);
        return state && state->Consumed;
    }

    bool ActionMapRuntime::GetActionBool(std::string_view mapName, std::string_view actionName) const noexcept
    {
        const ActionState* state = FindState(mapName, actionName);
        return state && state->GetBool();
    }

    float ActionMapRuntime::GetActionAxis1D(std::string_view mapName, std::string_view actionName) const noexcept
    {
        const ActionState* state = FindState(mapName, actionName);
        return state ? state->GetAxis1D() : 0.0f;
    }

    Math::Vector2 ActionMapRuntime::GetActionAxis2D(std::string_view mapName, std::string_view actionName) const noexcept
    {
        const ActionState* state = FindState(mapName, actionName);
        return state ? state->GetAxis2D() : Math::Vector2{0.0f};
    }

    Math::Vector3 ActionMapRuntime::GetActionAxis3D(std::string_view mapName, std::string_view actionName) const noexcept
    {
        const ActionState* state = FindState(mapName, actionName);
        return state ? state->GetAxis3D() : Math::Vector3{0.0f};
    }

    const std::vector<ActionEvent>& ActionMapRuntime::GetEvents() const noexcept
    {
        return m_Impl->Events;
    }
}
