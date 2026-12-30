#include "SceneHierarchyPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorSelection.h"
#include "EditorTheme.h"
#include "ViewportController.h"

#include <imgui.h>
#include <Audio/Audio.h>
#include <Particles/Particles.h>
#include <Physics/Physics.h>
#include <Runtime/RuntimeComponents.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace Mofai::Editor
{
    namespace
    {
        bool ContainsCaseInsensitive(const std::string& haystack, const char* needle)
        {
            if (!needle || !*needle)
                return true;
            const std::string loweredNeedle = [&]() {
                std::string result(needle);
                for (char& character : result)
                    character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
                return result;
            }();
            if (loweredNeedle.empty())
                return true;
            std::string loweredHaystack(haystack);
            for (char& character : loweredHaystack)
                character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
            return loweredHaystack.find(loweredNeedle) != std::string::npos;
        }

        bool IsSelected(const PanelContext& context, Entity entity)
        {
            if (context.SelectedEntities && !context.SelectedEntities->empty())
            {
                return std::find(context.SelectedEntities->begin(), context.SelectedEntities->end(), entity) !=
                    context.SelectedEntities->end();
            }
            return context.Selection && *context.Selection == entity;
        }

        void SelectSingle(PanelContext& context, Entity entity)
        {
            if (context.Owner)
            {
                (void)context.Owner->SetSelection(entity);
                return;
            }
            if (context.Selection)
                *context.Selection = entity;
            if (context.SelectedEntities)
            {
                context.SelectedEntities->clear();
                if (entity)
                    context.SelectedEntities->push_back(entity);
            }
        }

        void ToggleSelected(PanelContext& context, Entity entity)
        {
            if (context.Owner)
            {
                (void)context.Owner->ToggleSelection(entity);
                return;
            }
            if (!context.SelectedEntities)
            {
                SelectSingle(context, entity);
                return;
            }
            const auto found = std::find(context.SelectedEntities->begin(), context.SelectedEntities->end(), entity);
            if (found == context.SelectedEntities->end())
                context.SelectedEntities->push_back(entity);
            else
                context.SelectedEntities->erase(found);
            if (context.Selection)
            {
                if (context.SelectedEntities->empty())
                    *context.Selection = {};
                else if (!*context.Selection || !IsSelected(context, *context.Selection))
                    *context.Selection = context.SelectedEntities->front();
            }
        }

        void DeleteSelectedByContext(PanelContext& context)
        {
            if (context.Owner)
            {
                std::string error;
                if (!context.Owner->DeleteSelected(&error) && context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back(error);
                return;
            }
            if (!context.ActiveScene)
                return;
            std::vector<Entity> selected;
            if (context.SelectedEntities && !context.SelectedEntities->empty())
                selected = *context.SelectedEntities;
            else if (context.Selection && *context.Selection)
                selected.push_back(*context.Selection);
            for (const Entity entity : selected)
                (void)context.ActiveScene->DestroyEntity(entity);
            if (context.Selection)
                *context.Selection = {};
            if (context.SelectedEntities)
                context.SelectedEntities->clear();
        }

        void DuplicateSelectedByContext(PanelContext& context)
        {
            if (!context.Owner)
                return;
            std::string error;
            if (!context.Owner->DuplicateSelected(&error) && context.ConsoleMessages && !error.empty())
                context.ConsoleMessages->push_back(error);
        }

        std::uint64_t EntityPayloadKey(Entity entity) noexcept
        {
            return (static_cast<std::uint64_t>(entity.GetIndex()) << 32) | entity.GetGeneration();
        }

        Entity FindEntityByPayloadKey(const Scene& scene, std::uint64_t key)
        {
            for (const Entity entity : scene.GetEntities())
            {
                if (EntityPayloadKey(entity) == key)
                    return entity;
            }
            return {};
        }

        void NotifyReparented(PanelContext& context)
        {
            if (context.Owner)
                context.Owner->NotifySceneChanged("Reparent Entity");
        }
    }

    bool SceneHierarchyPanel::MatchesFilter(const Scene& scene, Entity entity) const
    {
        if (!m_Filter[0])
            return true;
        return ContainsCaseInsensitive(GetEntityDisplayName(scene, entity), m_Filter);
    }

    bool SceneHierarchyPanel::HasMatchingDescendant(const Scene& scene, Entity entity) const
    {
        if (!m_Filter[0])
            return true;
        for (const Entity child : scene.GetChildren(entity))
        {
            if (MatchesFilter(scene, child) || HasMatchingDescendant(scene, child))
                return true;
        }
        return false;
    }

    void SceneHierarchyPanel::DrawRenamePopup(PanelContext& context)
    {
        if (!context.ActiveScene)
            return;
        if (m_RequestRenamePopup)
        {
            ImGui::OpenPopup("Rename Entity##Hierarchy");
            m_RequestRenamePopup = false;
        }
        if (!ImGui::BeginPopupModal("Rename Entity##Hierarchy", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
            return;
        if (ImGui::IsWindowAppearing())
        {
            const std::string currentName(context.ActiveScene->GetName(m_RenameEntity));
            std::snprintf(m_RenameBuffer, sizeof(m_RenameBuffer), "%s", currentName.c_str());
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::InputText("Name", m_RenameBuffer, sizeof(m_RenameBuffer));
        if (ImGui::Button("Rename"))
        {
            if (context.ActiveScene->GetRegistry().IsAlive(m_RenameEntity))
            {
                context.ActiveScene->SetName(m_RenameEntity, m_RenameBuffer);
                if (context.Owner)
                    context.Owner->NotifySceneChanged("Rename Entity");
            }
            m_RenameEntity = {};
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        {
            m_RenameEntity = {};
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void SceneHierarchyPanel::Render(PanelContext& context)
    {
        if (!IsOpen())
            return;
        ApplyPanelRedock(*this);
        if (!ImGui::Begin(GetName()))
        {
            ImGui::End();
            return;
        }
        if (context.Owner && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
            context.Owner->SetFocusedPanel(FocusedEditorPanel::Hierarchy);
        if (!context.ActiveScene || !context.Selection)
        {
            ImGui::TextUnformatted("No active scene.");
            ImGui::End();
            return;
        }
        Scene& scene = *context.ActiveScene;
        if (m_SelectionAnchor && !scene.GetRegistry().IsAlive(m_SelectionAnchor))
            m_SelectionAnchor = {};

        const auto selectedCount = [&]() -> std::size_t {
            if (context.SelectedEntities && !context.SelectedEntities->empty())
                return context.SelectedEntities->size();
            return context.Selection && *context.Selection ? 1u : 0u;
        };

        // Header row matching Agent/NewEditor.webp: Search + prominent Mofai orange "+ Create" button.
        const float createBtnW = 78.0f;
        const float availW = ImGui::GetContentRegionAvail().x;
        const float searchW = std::max(60.0f, availW - createBtnW - ImGui::GetStyle().ItemSpacing.x);
        ImGui::SetNextItemWidth(searchW);
        ImGui::InputTextWithHint("##HierarchyFilter", "Search entities...", m_Filter, sizeof(m_Filter));
        ImGui::SameLine();
        if (IconLabelButton("##HierarchyCreateBtn", UiIcon::Plus, "Create",
                true, false, true, ImGui::GetFrameHeight(), "Create entity in scene"))
            ImGui::OpenPopup("##HierarchyCreatePopup");

        if (ImGui::BeginPopup("##HierarchyCreatePopup") && context.Owner)
        {
            const auto addWithComponent = [&](const char* name, auto&& configure) {
                std::string error;
                if (context.Owner->CreateEmptyEntity(&error))
                {
                    const Entity created = context.Owner->GetSelection();
                    if (created && scene.GetRegistry().IsAlive(created))
                    {
                        scene.SetName(created, name);
                        configure(created);
                        context.Owner->NotifySceneChanged(std::string("Create ") + name);
                    }
                }
                else if (context.ConsoleMessages && !error.empty())
                {
                    context.ConsoleMessages->push_back(error);
                }
            };

            if (ImGui::BeginMenu("3D Objects"))
            {
                for (const PrimitiveType type : PrimitiveTypes)
                {
                    const std::string label(GetPrimitiveDisplayName(type));
                    if (ImGui::MenuItem(label.c_str()))
                    {
                        std::string error;
                        if (!context.Owner->CreatePrimitive(type, &error) &&
                            context.ConsoleMessages && !error.empty())
                            context.ConsoleMessages->push_back(error);
                    }
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Cameras"))
            {
                if (ImGui::MenuItem("Camera3D"))
                {
                    std::string error;
                    if (!context.Owner->CreateCamera3D(&error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back(error);
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Lights"))
            {
                ImGui::TextDisabled("Directional lighting is managed via scene environment.");
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Audio"))
            {
                if (ImGui::MenuItem("Audio Source"))
                {
                    addWithComponent("AudioSource", [&](Entity e) {
                        if (!scene.GetRegistry().Has<AudioSourceComponent>(e))
                            scene.GetRegistry().Emplace<AudioSourceComponent>(e);
                    });
                }
                if (ImGui::MenuItem("Audio Listener"))
                {
                    addWithComponent("AudioListener", [&](Entity e) {
                        if (!scene.GetRegistry().Has<AudioListenerComponent>(e))
                            scene.GetRegistry().Emplace<AudioListenerComponent>(e);
                    });
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Physics"))
            {
                if (ImGui::MenuItem("Rigid Body"))
                {
                    addWithComponent("RigidBody", [&](Entity e) {
                        if (!scene.GetRegistry().Has<RigidBodyComponent>(e))
                            scene.GetRegistry().Emplace<RigidBodyComponent>(e);
                    });
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Particles"))
            {
                if (ImGui::MenuItem("Particle Emitter"))
                {
                    addWithComponent("ParticleEmitter", [&](Entity e) {
                        if (!scene.GetRegistry().Has<ParticleEmitterComponent>(e))
                            scene.GetRegistry().Emplace<ParticleEmitterComponent>(e);
                    });
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("UI"))
            {
                if (ImGui::MenuItem("Open UI Editor"))
                    (void)context.Owner->SetPanelVisible("UI", true);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Terrain"))
            {
                if (ImGui::MenuItem("Open Terrain Editor"))
                    (void)context.Owner->SetPanelVisible("Terrain", true);
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Empty Entity"))
            {
                std::string error;
                if (!context.Owner->CreateEmptyEntity(&error) &&
                    context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back(error);
            }
            if (ImGui::MenuItem("Object Creation Window..."))
                context.Owner->ShowObjectCreationWindow();
            ImGui::EndPopup();
        }
        else if (ImGui::IsPopupOpen("##HierarchyCreatePopup") && !context.Owner)
        {
            ImGui::EndPopup();
        }

        const bool hasSelection = selectedCount() > 0;
        if (hasSelection)
        {
            ImGui::TextDisabled("%zu selected", selectedCount());
            ImGui::SameLine();
            if (ImGui::SmallButton("Duplicate") && context.Owner)
                DuplicateSelectedByContext(context);
            ImGui::SameLine();
            if (ImGui::SmallButton("Delete"))
                DeleteSelectedByContext(context);
        }
        ImGui::Separator();

        std::vector<Entity> flattened;
        flattened.reserve(scene.GetEntities().size());
        const bool filterActive = m_Filter[0] != '\0';
        const auto collect = [&](auto&& self, Entity entity) -> void {
            if (!scene.GetRegistry().IsAlive(entity))
                return;
            if (filterActive && !MatchesFilter(scene, entity) && !HasMatchingDescendant(scene, entity))
                return;
            flattened.push_back(entity);
            for (const Entity child : scene.GetChildren(entity))
                self(self, child);
        };
        for (const Entity entity : scene.GetEntities())
        {
            if (!scene.GetRegistry().IsAlive(entity))
                continue;
            if (!scene.GetParent(entity))
                collect(collect, entity);
        }

        bool anyDrawn = false;
        for (const Entity entity : scene.GetEntities())
        {
            if (!scene.GetRegistry().IsAlive(entity))
                continue;
            if (!scene.GetParent(entity))
            {
                if (filterActive && !MatchesFilter(scene, entity) && !HasMatchingDescendant(scene, entity))
                    continue;
                anyDrawn = true;
                DrawEntity(context, entity, flattened);
            }
        }
        if (!anyDrawn)
            ImGui::TextDisabled(filterActive ? "No entities match the filter." : "Scene is empty.");

        // Allow dropping a .scene asset from the Content Browser into empty Hierarchy space to instance at root.
        if (context.Owner)
        {
            const ImVec2 dropAvail = ImGui::GetContentRegionAvail();
            if (dropAvail.y > 8.0f)
            {
                ImGui::Dummy(ImVec2(std::max(dropAvail.x, 1.0f), std::max(dropAvail.y, 16.0f)));
                if (ImGui::BeginDragDropTarget())
                {
                    if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MOFAI_ASSET_SCENE"))
                    {
                        if (payload->Data && payload->DataSize > 1)
                        {
                            const std::string relative(static_cast<const char*>(payload->Data));
                            std::string error;
                            if (!context.Owner->InstantiateScene(relative, {}, nullptr, &error) &&
                                context.ConsoleMessages && !error.empty())
                                context.ConsoleMessages->push_back("Instance scene failed: " + error);
                        }
                    }
                    ImGui::EndDragDropTarget();
                }
            }
        }

        DrawRenamePopup(context);
        if (context.Owner && ImGui::BeginPopupContextWindow("##HierarchyCreateContext",
                ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if (ImGui::MenuItem("Paste", "Ctrl+V", false, context.Owner->HasClipboardEntities()))
            {
                std::string error;
                if (!context.Owner->PasteEntities({}, &error) && context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back("Paste failed: " + error);
            }
            if (ImGui::BeginMenu("Create Entity"))
            {
                if (ImGui::BeginMenu("Cameras"))
                {
                    if (ImGui::MenuItem("Camera3D"))
                    {
                        std::string error;
                        if (!context.Owner->CreateCamera3D(&error) &&
                            context.ConsoleMessages && !error.empty())
                            context.ConsoleMessages->push_back(error);
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Empty Entity"))
                {
                    std::string error;
                    if (!context.Owner->CreateEmptyEntity(&error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back(error);
                }
                ImGui::EndMenu();
            }
            ImGui::EndPopup();
        }
        ImGui::End();
    }

    void SceneHierarchyPanel::DrawEntity(PanelContext& context, Entity entity, const std::vector<Entity>& flattened)
    {
        Scene& scene = *context.ActiveScene;
        if (!scene.GetRegistry().IsAlive(entity))
            return;

        const auto children = scene.GetChildren(entity);
        const bool leaf = children.empty();
        const bool filterActive = m_Filter[0] != '\0';
        if (filterActive && !MatchesFilter(scene, entity) && !HasMatchingDescendant(scene, entity))
            return;

        const auto& registry = scene.GetRegistry();
        const bool isSceneInstance = registry.Has<SceneInstanceComponent>(entity);
        const std::string displayName = GetEntityDisplayName(scene, entity);
        const std::string label = isSceneInstance ? displayName + " [Instance]" : displayName;
        UiIcon entityIcon = UiIcon::Hierarchy;
        if (isSceneInstance)
            entityIcon = UiIcon::FolderOpen;
        else if (registry.Has<CameraComponent>(entity))
            entityIcon = UiIcon::Camera;
        else if (registry.Has<RenderableComponent>(entity))
            entityIcon = UiIcon::Cube;
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_OpenOnArrow;
        if (leaf)
            flags |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
        if (IsSelected(context, entity))
            flags |= ImGuiTreeNodeFlags_Selected;
        if (filterActive && HasMatchingDescendant(scene, entity) && !leaf)
            flags |= ImGuiTreeNodeFlags_DefaultOpen;

        ImGui::PushID(static_cast<int>(entity.GetIndex()));
        if (isSceneInstance)
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.72f, 0.35f, 1.0f));
        else if (context.Owner && !context.Owner->IsEntityVisible(entity))
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.48f, 0.50f, 0.54f, 1.0f));
        const bool open = ImGui::TreeNodeEx("##entity", flags, "   %s", label.c_str());
        const ImVec2 rowMin = ImGui::GetItemRectMin();
        const ImVec2 rowMax = ImGui::GetItemRectMax();
        const ImVec2 iconMin{rowMin.x + ImGui::GetTreeNodeToLabelSpacing() + 2.0f,
            rowMin.y + (rowMax.y - rowMin.y - 13.0f) * 0.5f};
        DrawUiIcon(ImGui::GetWindowDrawList(), entityIcon, iconMin,
            ImVec2(iconMin.x + 13.0f, iconMin.y + 13.0f),
            ColorU32FromHex(isSceneInstance ? EditorColors::AccentOrange : EditorColors::TextSecondary));
        if (isSceneInstance || (context.Owner && !context.Owner->IsEntityVisible(entity)))
            ImGui::PopStyleColor();
        if (ImGui::IsItemHovered())
        {
            if (isSceneInstance)
            {
                const auto& inst = registry.Get<SceneInstanceComponent>(entity);
                ImGui::SetTooltip("%s\nScene Instance: %s\nAuto-Refresh: %s\nEntity %s",
                    displayName.c_str(), inst.SourceScene.c_str(),
                    inst.AutoRefresh ? "On" : "Off", GetEntityHandleLabel(entity).c_str());
            }
            else
            {
                ImGui::SetTooltip("%s\nEntity %s", displayName.c_str(), GetEntityHandleLabel(entity).c_str());
            }
        }

        const bool leftClicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
        const bool rightClicked = ImGui::IsItemClicked(ImGuiMouseButton_Right);
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
            !ImGui::IsKeyDown(ImGuiMod_Ctrl) && !ImGui::IsKeyDown(ImGuiMod_Shift))
        {
            m_RenameEntity = entity;
            m_RequestRenamePopup = true;
        }
        if (leftClicked || rightClicked)
        {
            const ImGuiIO& io = ImGui::GetIO();
            if (rightClicked)
            {
                if (!IsSelected(context, entity))
                {
                    SelectSingle(context, entity);
                    m_SelectionAnchor = entity;
                }
            }
            else if (io.KeyShift && m_SelectionAnchor && scene.GetRegistry().IsAlive(m_SelectionAnchor))
            {
                const auto anchor = std::find(flattened.begin(), flattened.end(), m_SelectionAnchor);
                const auto target = std::find(flattened.begin(), flattened.end(), entity);
                std::vector<Entity> range;
                if (anchor != flattened.end() && target != flattened.end())
                {
                    const auto first = std::min(anchor, target);
                    const auto last = std::max(anchor, target);
                    range.assign(first, last + 1);
                }
                else
                {
                    range.push_back(entity);
                }
                if (context.Owner)
                    (void)context.Owner->SetSelectedEntities(range);
                else
                {
                    if (context.SelectedEntities)
                        *context.SelectedEntities = range;
                    if (context.Selection)
                        *context.Selection = range.empty() ? Entity{} : range.front();
                }
            }
            else if (io.KeyCtrl)
            {
                ToggleSelected(context, entity);
                m_SelectionAnchor = entity;
            }
            else
            {
                SelectSingle(context, entity);
                m_SelectionAnchor = entity;
            }
        }

        // Drag/drop reparenting keeps transforms local and rejects cycles in Scene::SetParent.
        if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
        {
            const std::uint64_t key = EntityPayloadKey(entity);
            ImGui::SetDragDropPayload("MOFAI_HIERARCHY_ENTITY", &key, sizeof(key));
            ImGui::TextUnformatted(label.c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget())
        {
            if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MOFAI_HIERARCHY_ENTITY"))
            {
                if (payload->Data && payload->DataSize == static_cast<int>(sizeof(std::uint64_t)))
                {
                    std::uint64_t key = 0;
                    std::memcpy(&key, payload->Data, sizeof(key));
                    const Entity dragged = FindEntityByPayloadKey(scene, key);
                    if (dragged && dragged != entity && scene.SetParent(dragged, entity))
                        NotifyReparented(context);
                }
            }
            if (context.Owner)
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MOFAI_ASSET_SCENE"))
                {
                    if (payload->Data && payload->DataSize > 1)
                    {
                        const std::string relative(static_cast<const char*>(payload->Data));
                        std::string error;
                        if (!context.Owner->InstantiateScene(relative, entity, nullptr, &error) &&
                            context.ConsoleMessages && !error.empty())
                            context.ConsoleMessages->push_back("Instance scene failed: " + error);
                    }
                }
            }
            ImGui::EndDragDropTarget();
        }

        bool destroyed = false;
        bool needsTreePop = !leaf && open;
        if (ImGui::BeginPopupContextItem("##hierarchy_context"))
        {
            if (ImGui::MenuItem("Focus in Viewport", nullptr, false, context.Viewport != nullptr))
            {
                context.Viewport->CancelInteraction();
                context.Viewport->GetCamera().Focus(Math::Vector3(scene.GetWorldTransform(entity)[3]), 1.5f);
            }
            if (ImGui::MenuItem("Rename", "Double-click"))
            {
                m_RenameEntity = entity;
                m_RequestRenamePopup = true;
            }
            if (context.Owner && ImGui::BeginMenu("Create Entity"))
            {
                if (ImGui::BeginMenu("Cameras"))
                {
                    if (ImGui::MenuItem("Camera3D"))
                    {
                        std::string error;
                        if (!context.Owner->CreateCamera3D(&error) &&
                            context.ConsoleMessages && !error.empty())
                            context.ConsoleMessages->push_back(error);
                    }
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Copy", "Ctrl+C", false, context.Owner != nullptr))
            {
                std::string error;
                if (!context.Owner->CopySelectedEntities(&error) && context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back("Copy failed: " + error);
            }
            if (ImGui::MenuItem("Paste as Child", "Ctrl+V", false,
                    context.Owner != nullptr && context.Owner->HasClipboardEntities()))
            {
                std::string error;
                if (!context.Owner->PasteEntities(entity, &error) && context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back("Paste failed: " + error);
            }
            if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, context.Owner != nullptr))
                DuplicateSelectedByContext(context);
            if (isSceneInstance && context.Owner)
            {
                ImGui::Separator();
                if (ImGui::MenuItem("Open Source Scene"))
                {
                    std::string error;
                    if (!context.Owner->OpenInstanceSourceScene(entity, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Open source scene failed: " + error);
                }
                if (ImGui::MenuItem("Refresh Instance"))
                {
                    std::string error;
                    if (!context.Owner->RefreshSceneInstance(entity, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Refresh instance failed: " + error);
                }
                if (ImGui::MenuItem("Unpack Instance"))
                {
                    std::string error;
                    if (!context.Owner->UnpackSceneInstance(entity, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Unpack instance failed: " + error);
                }
            }
            if (ImGui::MenuItem("Detach from Parent", nullptr, false, scene.GetParent(entity) != Entity{}))
            {
                if (scene.Detach(entity))
                    NotifyReparented(context);
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Delete", "Delete"))
            {
                DeleteSelectedByContext(context);
                destroyed = !scene.GetRegistry().IsAlive(entity);
            }
            ImGui::EndPopup();
        }

        if (context.Owner)
        {
            const bool visible = context.Owner->IsEntityVisible(entity);
            ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 23.0f);
            if (IconButton("##entity_visibility", visible ? UiIcon::Eye : UiIcon::EyeOff,
                    ImVec2(19.0f, 19.0f), false, visible ? "Hide entity in viewport" : "Show entity in viewport"))
                context.Owner->SetEntityVisible(entity, !visible);
        }

        if (destroyed)
        {
            if (needsTreePop && !leaf && open)
                ImGui::TreePop();
            ImGui::PopID();
            return;
        }
        if (needsTreePop)
        {
            for (const Entity child : children)
                DrawEntity(context, child, flattened);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}
