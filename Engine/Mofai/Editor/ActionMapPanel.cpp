#include "ActionMapPanel.h"
#include "EditorDock.h"
#include "Editor.h"

#include <Assets/ActionMapAsset.h>
#include <Input/ActionMapFile.h>
#include <imgui.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace Mofai::Editor
{
    namespace
    {
        constexpr ActionValueType ValueTypes[] = {
            ActionValueType::Bool, ActionValueType::Axis1D,
            ActionValueType::Axis2D, ActionValueType::Axis3D
        };

        constexpr InputControlScheme ControlSchemes[] = {
            InputControlScheme::Any, InputControlScheme::KeyboardMouse, InputControlScheme::Gamepad
        };

        constexpr ActionBindingSource BindingSources[] = {
            ActionBindingSource::Key, ActionBindingSource::MouseButton,
            ActionBindingSource::MouseDeltaX, ActionBindingSource::MouseDeltaY,
            ActionBindingSource::MouseScrollX, ActionBindingSource::MouseScrollY,
            ActionBindingSource::GamepadButton, ActionBindingSource::GamepadAxis
        };

        constexpr KeyCode Keys[] = {
            KeyCode::A, KeyCode::B, KeyCode::C, KeyCode::D, KeyCode::E, KeyCode::F, KeyCode::G,
            KeyCode::H, KeyCode::I, KeyCode::J, KeyCode::K, KeyCode::L, KeyCode::M, KeyCode::N,
            KeyCode::O, KeyCode::P, KeyCode::Q, KeyCode::R, KeyCode::S, KeyCode::T, KeyCode::U,
            KeyCode::V, KeyCode::W, KeyCode::X, KeyCode::Y, KeyCode::Z,
            KeyCode::Num0, KeyCode::Num1, KeyCode::Num2, KeyCode::Num3, KeyCode::Num4,
            KeyCode::Num5, KeyCode::Num6, KeyCode::Num7, KeyCode::Num8, KeyCode::Num9,
            KeyCode::Space, KeyCode::Escape, KeyCode::Enter, KeyCode::Tab, KeyCode::Backspace,
            KeyCode::Left, KeyCode::Right, KeyCode::Up, KeyCode::Down,
            KeyCode::Shift, KeyCode::Control, KeyCode::Alt
        };

        constexpr MouseButton MouseButtons[] = {
            MouseButton::Left, MouseButton::Middle, MouseButton::Right,
            MouseButton::Extra1, MouseButton::Extra2
        };

        constexpr GamepadButton GamepadButtons[] = {
            GamepadButton::A, GamepadButton::B, GamepadButton::X, GamepadButton::Y,
            GamepadButton::Back, GamepadButton::Guide, GamepadButton::Start,
            GamepadButton::LeftStick, GamepadButton::RightStick,
            GamepadButton::LeftShoulder, GamepadButton::RightShoulder,
            GamepadButton::DpadUp, GamepadButton::DpadDown, GamepadButton::DpadLeft,
            GamepadButton::DpadRight
        };

        constexpr GamepadAxis GamepadAxes[] = {
            GamepadAxis::LeftX, GamepadAxis::LeftY, GamepadAxis::RightX,
            GamepadAxis::RightY, GamepadAxis::LeftTrigger, GamepadAxis::RightTrigger
        };

        void CopyText(char* buffer, std::size_t size, std::string_view text)
        {
            if (!buffer || size == 0)
                return;
            const std::size_t length = std::min(text.size(), size - 1);
            std::copy_n(text.data(), length, buffer);
            buffer[length] = '\0';
        }

        const char* ValueTypeName(ActionValueType type) noexcept
        {
            switch (type)
            {
                case ActionValueType::Bool: return "Boolean";
                case ActionValueType::Axis1D: return "1D Axis";
                case ActionValueType::Axis2D: return "2D Axis";
                case ActionValueType::Axis3D: return "3D Axis";
            }
            return "Boolean";
        }

        const char* SchemeName(InputControlScheme scheme) noexcept
        {
            switch (scheme)
            {
                case InputControlScheme::Any: return "Any";
                case InputControlScheme::KeyboardMouse: return "Keyboard & Mouse";
                case InputControlScheme::Gamepad: return "Gamepad";
            }
            return "Any";
        }

        const char* SourceName(ActionBindingSource source) noexcept
        {
            switch (source)
            {
                case ActionBindingSource::Key: return "Key";
                case ActionBindingSource::MouseButton: return "Mouse Button";
                case ActionBindingSource::MouseDeltaX: return "Mouse Delta X";
                case ActionBindingSource::MouseDeltaY: return "Mouse Delta Y";
                case ActionBindingSource::MouseScrollX: return "Mouse Scroll X";
                case ActionBindingSource::MouseScrollY: return "Mouse Scroll Y";
                case ActionBindingSource::GamepadButton: return "Gamepad Button";
                case ActionBindingSource::GamepadAxis: return "Gamepad Axis";
            }
            return "Key";
        }

    }

    void ActionMapPanel::RequestNewActionMap() noexcept
    {
        m_RequestNewPopup = true;
    }

    bool ActionMapPanel::OpenAsset(const AssetRegistry& registry, const AssetId& asset)
    {
        LoadAsset(registry, asset);
        return m_Loaded;
    }

    void ActionMapPanel::LoadAsset(const AssetRegistry& registry, const AssetId& asset)
    {
        m_LoadedAsset = asset;
        m_LoadedPath.clear();
        m_Loaded = false;
        m_Dirty = false;
        m_Error.clear();
        if (!asset.IsValid())
        {
            m_Definition = {};
            return;
        }
        if (const AssetRecord* record = registry.Find(asset))
            m_LoadedPath = registry.GetRoot() / record->RelativePath;
        if (!ReadActionMapAsset(registry, asset, m_Definition, &m_Error))
            return;
        m_Loaded = true;
    }

    void ActionMapPanel::DrawBindingList(ActionDefinition& action)
    {
        std::size_t removeIndex = static_cast<std::size_t>(-1);
        for (std::size_t index = 0; index < action.Bindings.size(); ++index)
        {
            ActionBinding& binding = action.Bindings[index];
            ImGui::PushID(static_cast<int>(index));
            if (ImGui::CollapsingHeader("Binding", ImGuiTreeNodeFlags_DefaultOpen))
            {
                int sourceIndex = 0;
                for (int i = 0; i < static_cast<int>(std::size(BindingSources)); ++i)
                    if (BindingSources[i] == binding.Source)
                        sourceIndex = i;
                if (ImGui::BeginCombo("Source", SourceName(binding.Source)))
                {
                    for (int i = 0; i < static_cast<int>(std::size(BindingSources)); ++i)
                    {
                        if (ImGui::Selectable(SourceName(BindingSources[i]), sourceIndex == i))
                        {
                            binding.Source = BindingSources[i];
                            if (binding.KeyValue == KeyCode::Unknown)
                                binding.KeyValue = KeyCode::Space;
                            if (binding.MouseButtonValue == MouseButton::Unknown)
                                binding.MouseButtonValue = MouseButton::Left;
                            if (binding.GamepadButtonValue == GamepadButton::Unknown)
                                binding.GamepadButtonValue = GamepadButton::A;
                            m_Dirty = true;
                        }
                        if (sourceIndex == i)
                            ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }

                switch (binding.Source)
                {
                    case ActionBindingSource::Key:
                    {
                        const std::string_view current = KeyCodeToString(binding.KeyValue);
                        int currentIndex = 0;
                        for (int i = 0; i < static_cast<int>(std::size(Keys)); ++i)
                            if (KeyCodeToString(Keys[i]) == current)
                                currentIndex = i;
                        if (ImGui::BeginCombo("Key", std::string{current}.c_str()))
                        {
                            for (int i = 0; i < static_cast<int>(std::size(Keys)); ++i)
                            {
                                const std::string name{KeyCodeToString(Keys[i])};
                                if (ImGui::Selectable(name.c_str(), currentIndex == i))
                                {
                                    binding.KeyValue = Keys[i];
                                    m_Dirty = true;
                                }
                                if (currentIndex == i)
                                    ImGui::SetItemDefaultFocus();
                            }
                            ImGui::EndCombo();
                        }
                        break;
                    }
                    case ActionBindingSource::MouseButton:
                    {
                        int currentIndex = 0;
                        for (int i = 0; i < static_cast<int>(std::size(MouseButtons)); ++i)
                            if (MouseButtons[i] == binding.MouseButtonValue)
                                currentIndex = i;
                        if (ImGui::BeginCombo("Button", MouseButtonToString(binding.MouseButtonValue).data()))
                        {
                            for (int i = 0; i < static_cast<int>(std::size(MouseButtons)); ++i)
                            {
                                if (ImGui::Selectable(MouseButtonToString(MouseButtons[i]).data(), currentIndex == i))
                                {
                                    binding.MouseButtonValue = MouseButtons[i];
                                    m_Dirty = true;
                                }
                            }
                            ImGui::EndCombo();
                        }
                        break;
                    }
                    case ActionBindingSource::GamepadButton:
                    {
                        int currentIndex = 0;
                        for (int i = 0; i < static_cast<int>(std::size(GamepadButtons)); ++i)
                            if (GamepadButtons[i] == binding.GamepadButtonValue)
                                currentIndex = i;
                        if (ImGui::BeginCombo("Button", GamepadButtonToString(binding.GamepadButtonValue).data()))
                        {
                            for (int i = 0; i < static_cast<int>(std::size(GamepadButtons)); ++i)
                            {
                                if (ImGui::Selectable(GamepadButtonToString(GamepadButtons[i]).data(), currentIndex == i))
                                {
                                    binding.GamepadButtonValue = GamepadButtons[i];
                                    m_Dirty = true;
                                }
                            }
                            ImGui::EndCombo();
                        }
                        break;
                    }
                    case ActionBindingSource::GamepadAxis:
                    {
                        int currentIndex = 0;
                        for (int i = 0; i < static_cast<int>(std::size(GamepadAxes)); ++i)
                            if (GamepadAxes[i] == binding.GamepadAxisValue)
                                currentIndex = i;
                        if (ImGui::BeginCombo("Axis", GamepadAxisToString(binding.GamepadAxisValue).data()))
                        {
                            for (int i = 0; i < static_cast<int>(std::size(GamepadAxes)); ++i)
                            {
                                if (ImGui::Selectable(GamepadAxisToString(GamepadAxes[i]).data(), currentIndex == i))
                                {
                                    binding.GamepadAxisValue = GamepadAxes[i];
                                    m_Dirty = true;
                                }
                            }
                            ImGui::EndCombo();
                        }
                        break;
                    }
                    case ActionBindingSource::MouseDeltaX:
                    case ActionBindingSource::MouseDeltaY:
                    case ActionBindingSource::MouseScrollX:
                    case ActionBindingSource::MouseScrollY:
                        break;
                }

                float scale[3]{binding.Scale.x, binding.Scale.y, binding.Scale.z};
                if (ImGui::DragFloat3("Scale", scale, 0.05f))
                {
                    binding.Scale = {scale[0], scale[1], scale[2]};
                    m_Dirty = true;
                }
                float deadzone = binding.Deadzone;
                if (ImGui::SliderFloat("Deadzone", &deadzone, 0.0f, 0.9f))
                {
                    binding.Deadzone = deadzone;
                    m_Dirty = true;
                }
                int schemeIndex = 0;
                for (int i = 0; i < static_cast<int>(std::size(ControlSchemes)); ++i)
                    if (ControlSchemes[i] == binding.Scheme)
                        schemeIndex = i;
                if (ImGui::BeginCombo("Control Scheme", SchemeName(binding.Scheme)))
                {
                    for (int i = 0; i < static_cast<int>(std::size(ControlSchemes)); ++i)
                    {
                        if (ImGui::Selectable(SchemeName(ControlSchemes[i]), schemeIndex == i))
                        {
                            binding.Scheme = ControlSchemes[i];
                            m_Dirty = true;
                        }
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::Button("Remove Binding"))
                    removeIndex = index;
                ImGui::Separator();
            }
            ImGui::PopID();
        }
        if (removeIndex != static_cast<std::size_t>(-1))
        {
            action.Bindings.erase(action.Bindings.begin() + static_cast<std::ptrdiff_t>(removeIndex));
            m_Dirty = true;
        }
        if (ImGui::Button("Add Binding"))
        {
            ActionBinding binding;
            binding.KeyValue = KeyCode::Space;
            action.Bindings.push_back(binding);
            m_Dirty = true;
        }
    }

    void ActionMapPanel::DrawActionList()
    {
        std::size_t removeIndex = static_cast<std::size_t>(-1);
        for (std::size_t index = 0; index < m_Definition.Actions.size(); ++index)
        {
            ActionDefinition& action = m_Definition.Actions[index];
            ImGui::PushID(static_cast<int>(index));
            ImGui::Separator();
            char nameBuffer[128]{};
            CopyText(nameBuffer, sizeof(nameBuffer), action.Name);
            if (ImGui::InputText("Action Name", nameBuffer, sizeof(nameBuffer)))
            {
                action.Name = nameBuffer;
                m_Dirty = true;
            }
            int typeIndex = 0;
            for (int i = 0; i < static_cast<int>(std::size(ValueTypes)); ++i)
                if (ValueTypes[i] == action.Type)
                    typeIndex = i;
            if (ImGui::BeginCombo("Value Type", ValueTypeName(action.Type)))
            {
                for (int i = 0; i < static_cast<int>(std::size(ValueTypes)); ++i)
                {
                    if (ImGui::Selectable(ValueTypeName(ValueTypes[i]), typeIndex == i))
                    {
                        action.Type = ValueTypes[i];
                        m_Dirty = true;
                    }
                }
                ImGui::EndCombo();
            }
            if (ImGui::Checkbox("Consume Input", &action.ConsumeInput))
                m_Dirty = true;
            DrawBindingList(action);
            if (ImGui::Button("Remove Action"))
                removeIndex = index;
            ImGui::PopID();
        }
        if (removeIndex != static_cast<std::size_t>(-1))
        {
            m_Definition.Actions.erase(m_Definition.Actions.begin() + static_cast<std::ptrdiff_t>(removeIndex));
            m_Dirty = true;
        }
        if (ImGui::Button("Add Action"))
        {
            ActionDefinition action;
            action.Name = "Action" + std::to_string(m_Definition.Actions.size() + 1);
            m_Definition.Actions.push_back(std::move(action));
            m_Dirty = true;
        }
    }

    void ActionMapPanel::RenderCreatePopup(PanelContext& context, AssetRegistry& registry)
    {
        if (m_RequestNewPopup)
        {
            m_RequestNewPopup = false;
            m_CreateError.clear();
            ImGui::OpenPopup("New Action Map##ActionMapPanel");
        }
        if (!ImGui::BeginPopupModal("New Action Map##ActionMapPanel", nullptr,
                ImGuiWindowFlags_AlwaysAutoResize))
        {
            return;
        }
        ImGui::InputText("Asset Path", m_NewPath, sizeof(m_NewPath));
        ImGui::InputText("Map Name", m_NewName, sizeof(m_NewName));
        ImGui::TextDisabled("Paths are relative to the project root and end in .actionmap.");
        if (ImGui::Button("Create"))
        {
            ActionMapDefinition definition;
            definition.Name = m_NewName;
            AssetId created;
            std::string error;
            if (CreateActionMapAsset(registry, m_NewPath, definition, created, &error))
            {
                LoadAsset(registry, created);
                if (context.ConsoleMessages)
                    context.ConsoleMessages->push_back("Created action map: " + std::string{m_NewPath});
                ImGui::CloseCurrentPopup();
            }
            else
            {
                m_CreateError = error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            m_CreateError.clear();
            ImGui::CloseCurrentPopup();
        }
        if (!m_CreateError.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s", m_CreateError.c_str());
        ImGui::EndPopup();
    }

    void ActionMapPanel::Render(PanelContext& context)
    {
        if (!IsOpen())
            return;
        ApplyPanelRedock(*this);
        if (!ImGui::Begin(GetName()))
        {
            ImGui::End();
            return;
        }
        if (!context.Assets || !context.Assets->IsInitialized())
        {
            ImGui::TextUnformatted("No active project asset registry.");
            ImGui::End();
            return;
        }
        AssetRegistry& registry = *context.Assets;

        if (ImGui::Button("New Action Map"))
            RequestNewActionMap();
        ImGui::SameLine();
        const bool canSave = m_Loaded && m_Dirty && m_LoadedAsset.IsValid();
        ImGui::BeginDisabled(!canSave);
        if (ImGui::Button("Save") && context.Assets)
        {
            std::string error;
            if (SaveActionMapAsset(registry, m_LoadedAsset, m_Definition, &error))
            {
                m_Dirty = false;
                m_Error.clear();
                if (context.ConsoleMessages)
                    context.ConsoleMessages->push_back("Saved action map: " + m_LoadedPath.string());
            }
            else
            {
                m_Error = error;
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Reload"))
            LoadAsset(registry, m_LoadedAsset);

        RenderCreatePopup(context, registry);
        ImGui::Separator();

        std::vector<const AssetRecord*> maps;
        for (const AssetRecord& record : registry.GetRecords())
            if (record.Type == AssetType::ActionMap)
                maps.push_back(&record);
        std::sort(maps.begin(), maps.end(), [](const AssetRecord* left, const AssetRecord* right) {
            return left->RelativePath.generic_string() < right->RelativePath.generic_string();
        });

        ImGui::TextDisabled("Registered Action Maps (%zu)", maps.size());
        if (ImGui::BeginChild("##ActionMapList", ImVec2(0.0f, 120.0f), ImGuiChildFlags_Borders))
        {
            if (maps.empty())
                ImGui::TextDisabled("No .actionmap assets yet. Use New Action Map to create one.");
            for (const AssetRecord* record : maps)
            {
                const bool selected = record->Id == m_LoadedAsset;
                const std::string label = record->RelativePath.generic_string();
                if (ImGui::Selectable(label.c_str(), selected))
                {
                    if (m_LoadedAsset != record->Id)
                        LoadAsset(registry, record->Id);
                }
            }
        }
        ImGui::EndChild();

        if (!m_Error.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s", m_Error.c_str());
        if (!m_Loaded || !m_LoadedAsset.IsValid())
        {
            ImGui::End();
            return;
        }

        ImGui::Separator();
        ImGui::TextUnformatted(m_LoadedPath.generic_string().c_str());
        char nameBuffer[128]{};
        CopyText(nameBuffer, sizeof(nameBuffer), m_Definition.Name);
        if (ImGui::InputText("Map Name", nameBuffer, sizeof(nameBuffer)))
        {
            m_Definition.Name = nameBuffer;
            m_Dirty = true;
        }
        DrawActionList();
        if (m_Dirty)
            ImGui::TextDisabled("Unsaved changes");
        ImGui::End();
    }
}
