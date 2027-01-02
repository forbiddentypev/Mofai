#include "InspectorPanel.h"
#include "EditorDock.h"
#include "Editor.h"
#include "EditorSelection.h"
#include "EditorTheme.h"
#include "MaterialAuthoring.h"
#include "ViewportController.h"

#include <Runtime/RuntimeComponents.h>
#include <Physics/Physics.h>
#include <Navigation/Navigation.h>
#include <Animation/Animation.h>
#include <Audio/Audio.h>
#include <Particles/Particles.h>
#include <Scene/CameraUtils.h>
#include <Scene/ComponentRegistry.h>
#include <Scripting/Script.h>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <system_error>
#include <string>

namespace Mofai::Editor
{
    namespace
    {
        bool DrawResetContextItem(Math::Vector3& value, const Math::Vector3& reset)
        {
            bool changed = false;
            if (ImGui::BeginPopupContextItem("##reset_vector"))
            {
                if (ImGui::MenuItem("Reset"))
                {
                    value = reset;
                    changed = true;
                }
                ImGui::EndPopup();
            }
            return changed;
        }

        float SnapToStep(float value, float step, float fallback) noexcept
        {
            if (!std::isfinite(value))
                return value;
            const float resolved = std::isfinite(step) && step > 0.0f ? step : fallback;
            return std::round(value / resolved) * resolved;
        }

        Math::Vector3 SnapVectorToStep(const Math::Vector3& value, float step, float fallback) noexcept
        {
            return {
                SnapToStep(value.x, step, fallback),
                SnapToStep(value.y, step, fallback),
                SnapToStep(value.z, step, fallback)
            };
        }

        ImU32 MaterialColorToImU32(const MaterialColor4& color)
        {
            return IM_COL32(
                static_cast<int>(std::clamp(color.x, 0.0f, 1.0f) * 255.0f + 0.5f),
                static_cast<int>(std::clamp(color.y, 0.0f, 1.0f) * 255.0f + 0.5f),
                static_cast<int>(std::clamp(color.z, 0.0f, 1.0f) * 255.0f + 0.5f),
                static_cast<int>(std::clamp(color.w, 0.0f, 1.0f) * 255.0f + 0.5f));
        }

        std::filesystem::path TextureReferenceFor(
            const std::filesystem::path& root,
            const std::filesystem::path& materialRelativePath,
            const std::filesystem::path& targetRelativePath)
        {
            std::error_code error;
            auto relative = std::filesystem::relative(
                root / targetRelativePath,
                root / materialRelativePath.parent_path(), error);
            if (error || relative.empty())
                relative = targetRelativePath;
            return relative.lexically_normal();
        }
    }

    InspectorPanel::~InspectorPanel()
    {
        ReleaseGraphicsResources();
    }

    void InspectorPanel::ReleaseGraphicsResources(Renderer& renderer) noexcept
    {
        m_PreviewIcons.Release(renderer);
    }

    void InspectorPanel::ReleaseGraphicsResources() noexcept
    {
        m_PreviewIcons.Release();
    }

    void InspectorPanel::LoadMaterialEditor(
        const AssetRegistry& registry,
        const AssetId& materialAsset)
    {
        m_MaterialEditorAsset = materialAsset;
        m_MaterialEditorLoaded = false;
        m_MaterialEditorDirty = false;
        m_MaterialEditorErrorReported = false;
        m_MaterialEditorError.clear();
        m_MaterialEditorSourcePath.clear();
        m_MaterialEditorData = {};
        const AssetRecord* record = registry.Find(materialAsset);
        if (!record || record->Type != AssetType::Material)
        {
            m_MaterialEditorError = "Material asset is not registered.";
            m_MaterialEditorErrorReported = true;
            return;
        }
        m_MaterialEditorSourcePath = registry.GetRoot() / record->RelativePath;
        if (!ReadMaterialAsset(registry, materialAsset, m_MaterialEditorData, &m_MaterialEditorError))
        {
            m_MaterialEditorErrorReported = true;
            return;
        }
        m_MaterialEditorLoaded = true;
    }

    void InspectorPanel::DrawMaterialPreview(
        PanelContext& context,
        const std::filesystem::path& materialRelativePath)
    {
        const ImVec2 size(168.0f, 92.0f);
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImVec2 max(min.x + size.x, min.y + size.y);
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        drawList->AddRectFilled(min, max, IM_COL32(28, 24, 21, 255), 6.0f);
        const MaterialColor4 previewColor{
            m_MaterialEditorData.Tint.x,
            m_MaterialEditorData.Tint.y,
            m_MaterialEditorData.Tint.z,
            m_MaterialEditorData.Opacity};
        drawList->AddRectFilled(
            ImVec2(min.x + 4.0f, min.y + 4.0f),
            ImVec2(max.x - 4.0f, max.y - 4.0f),
            MaterialColorToImU32(previewColor), 4.0f);

        AssetRegistry* registry = context.Assets;
        Renderer* renderer = context.ActiveRenderer && context.ActiveRenderer->IsReady()
            ? context.ActiveRenderer
            : nullptr;
        const std::filesystem::path texturePath = ResolveProjectTexturePath(
            materialRelativePath, m_MaterialEditorData.Texture,
            registry ? registry->GetRoot() : std::filesystem::path{});
        const AssetRecord* textureRecord = registry && !texturePath.empty()
            ? registry->FindByPath(texturePath)
            : nullptr;
        TextureView view;
        if (renderer && textureRecord &&
            m_PreviewIcons.GetThumbnailView(*renderer, registry->GetRoot(), *textureRecord, view))
        {
            drawList->AddImage(
                ImTextureRef{static_cast<ImTextureID>(view.Texture)},
                ImVec2(min.x + 4.0f, min.y + 4.0f),
                ImVec2(max.x - 4.0f, max.y - 4.0f),
                ImVec2(0.0f, 1.0f), ImVec2(1.0f, 0.0f),
                MaterialColorToImU32(previewColor));
        }
        // A soft highlight suggests the metallic/roughness response of the edited material.
        const float gloss = 1.0f - std::clamp(m_MaterialEditorData.Roughness, 0.0f, 1.0f);
        const float metal = std::clamp(m_MaterialEditorData.Metallic, 0.0f, 1.0f);
        const ImU32 highlight = IM_COL32(
            255, 250, 235,
            static_cast<int>((0.08f + 0.45f * gloss * (0.4f + 0.6f * metal)) * 255.0f));
        drawList->AddCircleFilled(
            ImVec2(min.x + size.x * 0.72f, min.y + size.y * 0.32f),
            size.y * 0.16f, highlight, 20);
        drawList->AddRect(min, max, IM_COL32(128, 80, 46, 200), 6.0f);
        ImGui::Dummy(size);
        ImGui::TextDisabled("Material preview (base color, texture, gloss)");
    }

    void InspectorPanel::DrawMaterialEditor(PanelContext& context, Entity entity, RenderableComponent& renderable)
    {
        if (!context.Assets || !context.Assets->IsInitialized() ||
            !renderable.Material.IsValid())
            return;
        AssetRegistry& registry = *context.Assets;
        const AssetRecord* record = registry.Find(renderable.Material);
        if (!record || record->Type != AssetType::Material)
            return;
        const std::filesystem::path sourcePath = registry.GetRoot() / record->RelativePath;
        if (!m_MaterialEditorLoaded || m_MaterialEditorAsset != record->Id ||
            m_MaterialEditorSourcePath != sourcePath)
        {
            LoadMaterialEditor(registry, record->Id);
            m_AllowEditSharedDefault = false;
        }
        if (!ImGui::CollapsingHeader("Material", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        const AssetId materialId = record->Id;
        const std::filesystem::path materialRelativePath = record->RelativePath;
        const bool isDefaultMaterial = IsDefaultMaterialAsset(registry, materialId);
        const std::size_t refCount = context.ActiveScene
            ? CountSceneMaterialReferences(*context.ActiveScene, materialId)
            : 0;
        ImGui::TextDisabled("%s", materialRelativePath.generic_string().c_str());
        if (isDefaultMaterial)
        {
            ImGui::TextColored(ImVec4(0.95f, 0.56f, 0.16f, 1.0f),
                "Default engine material (protected from accidental global edits)");
        }
        else if (refCount > 1)
        {
            ImGui::TextColored(ImVec4(0.90f, 0.71f, 0.31f, 1.0f),
                "Shared by %zu objects", refCount);
        }
        if (!m_MaterialEditorLoaded)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "Could not load material: %s",
                m_MaterialEditorError.c_str());
            if (ImGui::Button("Retry"))
                LoadMaterialEditor(registry, materialId);
            return;
        }

        if (ImGui::Button("Make Unique"))
        {
            std::string error;
            AssetId uniqueId;
            const MaterialFileData* pending = m_MaterialEditorDirty ? &m_MaterialEditorData : nullptr;
            if (context.Owner && context.Owner->MakeMaterialUniqueForEntity(entity, &uniqueId, pending, &error))
            {
                LoadMaterialEditor(registry, uniqueId);
                m_AllowEditSharedDefault = false;
            }
            else if (!context.Owner)
            {
                const ProjectResourceLocations locations =
                    ResolveProjectLocations(ProjectSettings{}, registry.GetRoot());
                const std::string preferred = context.ActiveScene
                    ? (GetEntityDisplayName(*context.ActiveScene, entity) + "_Material")
                    : "UniqueMaterial";
                if (MakeMaterialUnique(registry, locations, materialId, preferred, uniqueId, pending, &error))
                {
                    renderable.Material = uniqueId;
                    LoadMaterialEditor(registry, uniqueId);
                    m_AllowEditSharedDefault = false;
                }
            }
            if (!error.empty())
            {
                m_MaterialEditorError = error;
                m_MaterialEditorErrorReported = true;
            }
            return;
        }

        bool changed = false;
        DrawMaterialPreview(context, materialRelativePath);
        changed = ImGui::ColorEdit3("Base color", &m_MaterialEditorData.Tint.x) || changed;
        changed = ImGui::SliderFloat("Opacity", &m_MaterialEditorData.Opacity, 0.0f, 1.0f) || changed;
        changed = ImGui::ColorEdit3("Emissive", &m_MaterialEditorData.Emissive.x) || changed;
        changed = ImGui::SliderFloat("Metallic", &m_MaterialEditorData.Metallic, 0.0f, 1.0f) || changed;
        changed = ImGui::SliderFloat("Roughness", &m_MaterialEditorData.Roughness, 0.0f, 1.0f) || changed;

        const auto drawTextureCombo = [&](const char* label, std::filesystem::path& reference) {
            const std::filesystem::path currentPath = reference.empty() ? std::filesystem::path{}
                : ResolveProjectTexturePath(materialRelativePath, reference, registry.GetRoot());
            const std::string current = reference.empty() ? "None"
                : (currentPath.empty() ? reference.generic_string() : currentPath.generic_string());
            bool comboChanged = false;
            if (ImGui::BeginCombo(label, current.c_str()))
            {
                if (ImGui::Selectable("None", reference.empty()))
                {
                    if (!reference.empty())
                    {
                        reference.clear();
                        comboChanged = true;
                    }
                }
                for (const AssetRecord& asset : registry.GetRecords())
                {
                    if (asset.Type != AssetType::Texture)
                        continue;
                    const bool selected = asset.RelativePath == currentPath;
                    const std::string itemLabel = asset.RelativePath.generic_string();
                    if (ImGui::Selectable(itemLabel.c_str(), selected) && !selected)
                    {
                        reference = TextureReferenceFor(
                            registry.GetRoot(), materialRelativePath, asset.RelativePath);
                        comboChanged = true;
                    }
                }
                ImGui::EndCombo();
            }
            if (ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MOFAI_ASSET_TEXTURE"))
                {
                    if (payload->Data && payload->DataSize > 1)
                    {
                        if (const auto texId = AssetId::Parse(static_cast<const char*>(payload->Data)))
                        {
                            if (const AssetRecord* texRecord = registry.Find(*texId);
                                texRecord && texRecord->Type == AssetType::Texture)
                            {
                                reference = TextureReferenceFor(
                                    registry.GetRoot(), materialRelativePath, texRecord->RelativePath);
                                comboChanged = true;
                            }
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }
            return comboChanged;
        };
        changed = drawTextureCombo("Base color texture", m_MaterialEditorData.Texture) || changed;
        changed = drawTextureCombo("Normal map", m_MaterialEditorData.NormalMap) || changed;
        if (changed)
            m_MaterialEditorDirty = true;

        if (isDefaultMaterial)
            ImGui::Checkbox("Allow editing shared default material", &m_AllowEditSharedDefault);

        if (m_MaterialEditorDirty)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.71f, 0.31f, 1.0f), "Unsaved material changes");
            if (isDefaultMaterial && !m_AllowEditSharedDefault)
            {
                if (ImGui::Button("Make Unique & Apply"))
                {
                    std::string error;
                    AssetId uniqueId;
                    if (context.Owner &&
                        context.Owner->MakeMaterialUniqueForEntity(
                            entity, &uniqueId, &m_MaterialEditorData, &error))
                    {
                        LoadMaterialEditor(registry, uniqueId);
                        m_AllowEditSharedDefault = false;
                    }
                    else if (!error.empty())
                    {
                        m_MaterialEditorError = error;
                        m_MaterialEditorErrorReported = true;
                    }
                }
            }
            else if (ImGui::Button(refCount > 1 ? "Apply to All References" : "Apply Material"))
            {
                std::string error;
                if (SaveMaterialAsset(registry, materialId, m_MaterialEditorData, &error))
                {
                    m_MaterialEditorDirty = false;
                    m_MaterialEditorError.clear();
                    m_MaterialEditorErrorReported = false;
                    if (context.Owner)
                        context.Owner->NotifyMaterialChanged();
                    if (context.ConsoleMessages)
                        context.ConsoleMessages->push_back(
                            "Applied material: " + materialRelativePath.generic_string());
                }
                else
                {
                    m_MaterialEditorError = error;
                    m_MaterialEditorErrorReported = true;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Revert Material"))
                LoadMaterialEditor(registry, materialId);
        }
        else
        {
            ImGui::TextDisabled("Material is saved.");
        }
        if (m_MaterialEditorErrorReported && !m_MaterialEditorError.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s", m_MaterialEditorError.c_str());
        if (ImGui::Button("Reload Material File"))
            LoadMaterialEditor(registry, materialId);
    }

    void InspectorPanel::DrawMultiSelection(PanelContext& context, const std::vector<Entity>& selected)
    {
        Scene& scene = *context.ActiveScene;
        ImGui::Text("%zu entities selected", selected.size());
        ImGui::Separator();
        constexpr std::size_t MaximumListed = 16;
        for (std::size_t index = 0; index < selected.size() && index < MaximumListed; ++index)
        {
            const std::string name = GetEntityDisplayName(scene, selected[index]);
            ImGui::BulletText("%s (%s)", name.c_str(), GetEntityHandleLabel(selected[index]).c_str());
        }
        if (selected.size() > MaximumListed)
            ImGui::TextDisabled("... and %zu more", selected.size() - MaximumListed);
        ImGui::Separator();
        if (context.Owner)
        {
            if (ImGui::Button("Duplicate Selected"))
            {
                std::string error;
                if (!context.Owner->DuplicateSelected(&error) && context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back(error);
            }
            ImGui::SameLine();
            if (ImGui::Button("Delete Selected"))
            {
                std::string error;
                if (!context.Owner->DeleteSelected(&error) && context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back(error);
            }
            ImGui::SameLine();
            if (ImGui::Button("Clear Selection"))
                context.Owner->ClearSelection();
        }
        ImGui::TextDisabled("Use the viewport gizmo to transform the selection together.");
        ImGui::TextDisabled("Select a single entity to edit its components.");
    }

    void InspectorPanel::DrawRenderableInspector(PanelContext& context, Entity entity)
    {
        auto& registry = context.ActiveScene->GetRegistry();
        if (!registry.Has<RenderableComponent>(entity))
            return;
        if (!ImGui::CollapsingHeader("Renderable", ImGuiTreeNodeFlags_DefaultOpen))
            return;

        RenderableComponent& renderable = registry.Get<RenderableComponent>(entity);
        const auto resolveAsset = [&context](const AssetId& id) -> std::string {
            if (!id.IsValid())
                return "Unassigned";
            if (context.Assets && context.Assets->IsInitialized())
            {
                if (const AssetRecord* record = context.Assets->Find(id))
                    return record->RelativePath.generic_string();
            }
            return id.ToString();
        };
        const std::string model = resolveAsset(renderable.Model);
        const std::string material = resolveAsset(renderable.Material);
        ImGui::TextDisabled("Model: %s", model.c_str());
        if (renderable.Model.IsValid())
            ImGui::SetItemTooltip("%s", renderable.Model.ToString().c_str());
        ImGui::TextDisabled("Material: %s", material.c_str());
        if (renderable.Material.IsValid())
            ImGui::SetItemTooltip("%s", renderable.Material.ToString().c_str());
        if (context.Assets && context.Assets->IsInitialized())
        {
            if (ImGui::BeginCombo("Assign material", material.c_str()))
            {
                for (const AssetRecord& record : context.Assets->GetRecords())
                {
                    if (record.Type != AssetType::Material)
                        continue;
                    const std::string label = record.RelativePath.generic_string();
                    const bool selected = renderable.Material == record.Id;
                    if (ImGui::Selectable(label.c_str(), selected) && !selected)
                    {
                        std::string error;
                        if (context.Owner)
                        {
                            if (!context.Owner->AssignMaterialToEntity(entity, record.Id, &error) &&
                                context.ConsoleMessages && !error.empty())
                                context.ConsoleMessages->push_back(error);
                        }
                        else
                        {
                            renderable.Material = record.Id;
                        }
                        LoadMaterialEditor(*context.Assets, record.Id);
                    }
                }
                ImGui::EndCombo();
            }
            if (ImGui::BeginDragDropTarget())
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("MOFAI_ASSET_MATERIAL"))
                {
                    if (payload->Data && payload->DataSize > 1)
                    {
                        if (const auto droppedId = AssetId::Parse(static_cast<const char*>(payload->Data)))
                        {
                            std::string error;
                            if (context.Owner &&
                                context.Owner->AssignMaterialToEntity(entity, *droppedId, &error))
                            {
                                LoadMaterialEditor(*context.Assets, *droppedId);
                            }
                            else if (!error.empty() && context.ConsoleMessages)
                            {
                                context.ConsoleMessages->push_back(error);
                            }
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }
            if (ImGui::Button("New Material..."))
            {
                const ProjectResourceLocations locations = context.Owner
                    ? context.Owner->GetProjectLocations()
                    : ResolveProjectLocations(ProjectSettings{}, context.Assets->GetRoot());
                const std::filesystem::path suggestion = locations.Materials / "Material.artmat";
                const std::string suggestionText = suggestion.generic_string();
                std::copy_n(suggestionText.data(),
                    std::min(suggestionText.size(), sizeof(m_NewMaterialPath) - 1),
                    m_NewMaterialPath);
                m_NewMaterialPath[std::min(suggestionText.size(), sizeof(m_NewMaterialPath) - 1)] = '\0';
                m_MaterialEditorError.clear();
                m_MaterialEditorErrorReported = false;
                m_RequestNewMaterialPopup = true;
            }
            if (m_RequestNewMaterialPopup)
            {
                ImGui::OpenPopup("Create Material##Properties");
                m_RequestNewMaterialPopup = false;
            }
            if (ImGui::BeginPopupModal("Create Material##Properties", nullptr,
                    ImGuiWindowFlags_AlwaysAutoResize))
            {
                ImGui::TextUnformatted("Create a new material asset and assign it to this entity.");
                ImGui::InputText("Asset path", m_NewMaterialPath, sizeof(m_NewMaterialPath));
                ImGui::TextDisabled("The .artmat extension is added when omitted.");
                if (ImGui::Button("Create"))
                {
                    MaterialFileData data;
                    AssetId created;
                    std::string error;
                    const ProjectResourceLocations locations = context.Owner
                        ? context.Owner->GetProjectLocations()
                        : ResolveProjectLocations(ProjectSettings{}, context.Assets->GetRoot());
                    if (CreateMaterialAsset(*context.Assets, locations, m_NewMaterialPath,
                            data, created, &error))
                    {
                        renderable.Material = created;
                        LoadMaterialEditor(*context.Assets, created);
                        if (context.Owner)
                        {
                            context.Owner->NotifyMaterialChanged();
                            context.Owner->NotifySceneChanged("Assign Material");
                        }
                        if (context.ConsoleMessages)
                            context.ConsoleMessages->push_back("Created material: " + std::string{m_NewMaterialPath});
                        ImGui::CloseCurrentPopup();
                    }
                    else
                    {
                        m_MaterialEditorError = error;
                        m_MaterialEditorErrorReported = true;
                    }
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel"))
                    ImGui::CloseCurrentPopup();
                if (m_MaterialEditorErrorReported && !m_MaterialEditorError.empty())
                    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s",
                        m_MaterialEditorError.c_str());
                ImGui::EndPopup();
            }
        }
        if (ImGui::DragScalar("Mesh index", ImGuiDataType_U32, &renderable.MeshIndex, 0.1f, nullptr, nullptr, "%u") &&
            context.Owner)
            context.Owner->NotifySceneChangedDeferred("Edit Renderable");
        if (ImGui::Checkbox("Visible", &renderable.Visible) && context.Owner)
            context.Owner->NotifySceneChanged("Edit Renderable");
        if (ImGui::Checkbox("Cast shadows", &renderable.CastShadows) && context.Owner)
            context.Owner->NotifySceneChanged("Edit Renderable");
        ImGui::BeginDisabled();
        bool skinned = renderable.Skinned;
        ImGui::Checkbox("Skinned", &skinned);
        ImGui::EndDisabled();
        DrawMaterialEditor(context, entity, renderable);
    }

    namespace
    {
        void DrawCameraInspector(PanelContext& context, Entity entity)
        {
            auto& registry = context.ActiveScene->GetRegistry();
            if (!registry.Has<CameraComponent>(entity))
                return;
            if (!ImGui::CollapsingHeader("Camera", ImGuiTreeNodeFlags_DefaultOpen))
                return;

            CameraComponent& camera = registry.Get<CameraComponent>(entity);
            bool changed = false;
            bool primaryChanged = false;

            int projection = camera.Orthographic ? 1 : 0;
            if (ImGui::Combo("Projection", &projection, "Perspective\0Orthographic\0"))
            {
                camera.Orthographic = projection == 1;
                changed = true;
            }
            ImGui::SetItemTooltip("Choose perspective or orthographic projection for this Camera3D.");

            bool primary = camera.Primary;
            if (ImGui::Checkbox("Primary", &primary))
            {
                (void)SetPrimaryCamera(*context.ActiveScene, entity, primary);
                primaryChanged = true;
                changed = true;
            }
            ImGui::SetItemTooltip("A scene can have only one Primary camera. The runtime renders through it.");

            changed = ImGui::DragFloat("Field of View", &camera.VerticalFovDegrees, 0.5f,
                1.0f, 179.0f, "%.1f deg", ImGuiSliderFlags_AlwaysClamp) || changed;
            changed = ImGui::DragFloat("Ortho height", &camera.OrthographicHeight, 0.1f,
                0.01f, 10000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp) || changed;
            changed = ImGui::DragFloat("Near plane", &camera.NearPlane, 0.01f,
                0.001f, 100000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp) || changed;
            changed = ImGui::DragFloat("Far plane", &camera.FarPlane, 1.0f,
                0.01f, 1000000.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp) || changed;

            if (changed)
            {
                const auto finiteOr = [](float value, float fallback) {
                    return std::isfinite(value) ? value : fallback;
                };
                camera.VerticalFovDegrees = std::clamp(
                    finiteOr(camera.VerticalFovDegrees, 45.0f), 1.0f, 179.0f);
                camera.OrthographicHeight = std::clamp(
                    finiteOr(camera.OrthographicHeight, 10.0f), 0.01f, 10000.0f);
                camera.NearPlane = std::clamp(
                    finiteOr(camera.NearPlane, 0.1f), 0.001f, 100000.0f);
                camera.FarPlane = std::clamp(
                    finiteOr(camera.FarPlane, 1000.0f), camera.NearPlane + 0.001f, 1000000.0f);
            }

            if (primaryChanged && context.Owner)
                context.Owner->NotifySceneChanged("Edit Primary Camera");
            else if (changed && context.Owner)
                context.Owner->NotifySceneChangedDeferred("Edit Camera");

            if (context.Owner)
            {
                bool previewVisible = context.Owner->IsCameraPreviewVisible();
                if (ImGui::Checkbox("Show Camera Preview", &previewVisible))
                    context.Owner->SetCameraPreviewVisible(previewVisible);
                ImGui::SetItemTooltip("Toggle the editor viewport picture-in-picture preview for this camera.");
            }
        }

        void DrawAudioSourceInspector(PanelContext& context, Entity entity)
        {
            auto& registry = context.ActiveScene->GetRegistry();
            if (!registry.Has<AudioSourceComponent>(entity) ||
                !ImGui::CollapsingHeader("Audio Source", ImGuiTreeNodeFlags_DefaultOpen))
                return;

            AudioSourceComponent& source = registry.Get<AudioSourceComponent>(entity);
            const AssetRecord* selected = context.Assets ? context.Assets->Find(source.Clip) : nullptr;
            const std::string current = selected ? selected->RelativePath.filename().string()
                : (source.Clip.IsValid() ? source.Clip.ToString() : "Select audio clip...");
            if (ImGui::BeginCombo("Clip", current.c_str()))
            {
                if (context.Assets)
                {
                    for (const AssetRecord& record : context.Assets->GetRecords())
                    {
                        if (record.Type != AssetType::Audio)
                            continue;
                        const std::string label = record.RelativePath.generic_string();
                        if (ImGui::Selectable(label.c_str(), source.Clip == record.Id))
                        {
                            source.Clip = record.Id;
                            source.Playback = AudioPlayback::Stopped;
                        }
                    }
                }
                ImGui::EndCombo();
            }
            bool changed = false;
            changed = ImGui::SliderFloat("Volume", &source.Volume, 0.0f, 2.0f) || changed;
            changed = ImGui::SliderFloat("Pitch", &source.Pitch, 0.1f, 3.0f) || changed;
            changed = ImGui::Checkbox("Loop", &source.Loop) || changed;
            changed = ImGui::Checkbox("Spatial", &source.Spatial) || changed;
            if (source.Spatial)
            {
                changed = ImGui::DragFloat("Reference distance", &source.ReferenceDistance, 0.05f, 0.01f, 10000.0f) || changed;
                changed = ImGui::DragFloat("Maximum distance", &source.MaxDistance, 0.5f, source.ReferenceDistance, 100000.0f) || changed;
                changed = ImGui::DragFloat("Rolloff", &source.Rolloff, 0.05f, 0.0f, 20.0f) || changed;
            }
            if (changed && context.Owner)
                context.Owner->NotifySceneChangedDeferred("Edit Audio Source");
            ImGui::BeginDisabled(!source.Clip.IsValid());
            if (ImGui::Button("Play")) source.Play();
            ImGui::SameLine();
            if (ImGui::Button("Pause")) source.Pause();
            ImGui::SameLine();
            if (ImGui::Button("Stop")) source.Stop();
            ImGui::EndDisabled();
        }

        void DrawAnimatorInspector(PanelContext& context, Entity entity)
        {
            auto& registry = context.ActiveScene->GetRegistry();
            if (!registry.Has<AnimatorComponent>(entity) ||
                !ImGui::CollapsingHeader("Animator", ImGuiTreeNodeFlags_DefaultOpen))
                return;

            AnimatorComponent& animator = registry.Get<AnimatorComponent>(entity);
            if (registry.Has<RenderableComponent>(entity))
            {
                const AssetId renderableModel = registry.Get<RenderableComponent>(entity).Model;
                if (animator.Model != renderableModel)
                {
                    ImGui::TextColored(ImVec4{1.0f, 0.55f, 0.35f, 1.0f},
                        "Animator model must match the Renderable model.");
                    if (ImGui::SmallButton("Use Renderable Model"))
                    {
                        animator.Model = renderableModel;
                        animator.ClipName.clear();
                        animator.Time = 0.0f;
                        if (context.Owner)
                            context.Owner->NotifySceneChanged("Edit Animator");
                    }
                }
            }
            const AssetRecord* selected = context.Assets ? context.Assets->Find(animator.Model) : nullptr;
            const std::string modelName = selected ? selected->RelativePath.generic_string()
                : (animator.Model.IsValid() ? animator.Model.ToString() : "Select model...");
            ImGui::Text("Animation model: %s", modelName.c_str());
            const char* currentClip = animator.ClipName.empty() ? "Select animation clip..."
                : animator.ClipName.c_str();
            if (ImGui::BeginCombo("Animation clip", currentClip))
            {
                if (context.Assets && animator.Model.IsValid())
                {
                    ResourceManager resources;
                    resources.Initialize(context.Assets, context.Assets->GetRoot());
                    std::string error;
                    const ResourceHandle modelHandle =
                        resources.LoadAsset<ModelData>(animator.Model, &error);
                    const ModelData* model = resources.Get<ModelData>(modelHandle);
                    if (model)
                    {
                        for (const AnimationClip& clip : model->Animations)
                        {
                            if (ImGui::Selectable(clip.Name.c_str(), animator.ClipName == clip.Name))
                            {
                                animator.ClipName = clip.Name;
                                animator.Time = 0.0f;
                                if (context.Owner)
                                    context.Owner->NotifySceneChanged("Edit Animator");
                            }
                        }
                        if (model->Animations.empty())
                            ImGui::TextDisabled("This model has no animation clips.");
                    }
                    else
                    {
                        ImGui::TextWrapped("Could not load animation model: %s", error.c_str());
                    }
                    if (modelHandle)
                        (void)resources.Release(modelHandle);
                }
                else
                {
                    ImGui::TextDisabled("Assign a model to the Renderable component first.");
                }
                ImGui::EndCombo();
            }
            bool changed = false;
            changed = ImGui::SliderFloat("Speed", &animator.Speed, -4.0f, 4.0f) || changed;
            changed = ImGui::Checkbox("Loop animation", &animator.Loop) || changed;
            changed = ImGui::Checkbox("Playing", &animator.Playing) || changed;
            changed = ImGui::DragFloat("Time", &animator.Time, 0.01f, 0.0f, 100000.0f) || changed;
            if (changed && context.Owner)
                context.Owner->NotifySceneChangedDeferred("Edit Animator");
            if (!animator.RuntimeClip && animator.Model.IsValid())
                ImGui::TextDisabled("Clip binding is resolved when the scene runtime starts.");
        }

        void DrawParticleEmitterInspector(PanelContext& context, Entity entity)
        {
            auto& registry = context.ActiveScene->GetRegistry();
            if (!registry.Has<ParticleEmitterComponent>(entity) ||
                !ImGui::CollapsingHeader("Particle Emitter", ImGuiTreeNodeFlags_DefaultOpen))
                return;
            ParticleEmitterComponent& emitter = registry.Get<ParticleEmitterComponent>(entity);
            bool changed = false;
            changed = ImGui::Checkbox("Emitting", &emitter.Playing) || changed;
            changed = ImGui::SliderFloat("Emission rate", &emitter.EmissionRate, 0.0f, 200.0f, "%.1f / s") || changed;
            changed = ImGui::SliderFloat("Lifetime", &emitter.Lifetime, 0.05f, 30.0f, "%.2f s") || changed;
            changed = ImGui::SliderFloat("Particle size", &emitter.Size, 0.01f, 2.0f) || changed;
            int maximum = static_cast<int>(emitter.MaxParticles);
            if (ImGui::SliderInt("Maximum particles", &maximum, 1, 4096))
            {
                emitter.MaxParticles = static_cast<std::uint32_t>(maximum);
                changed = true;
            }
            changed = ImGui::DragFloat3("Velocity", &emitter.Velocity.x, 0.05f) || changed;
            changed = ImGui::DragFloat3("Acceleration", &emitter.Acceleration.x, 0.05f) || changed;
            changed = ImGui::ColorEdit4("Start color", &emitter.StartColor.x) || changed;
            changed = ImGui::ColorEdit4("End color", &emitter.EndColor.x) || changed;
            if (changed && context.Owner)
                context.Owner->NotifySceneChangedDeferred("Edit Particle Emitter");
        }

        void DrawAxisFactorRow(const char* label, Math::Vector3& factor, bool& changed, const char* id)
        {
            bool x = factor.x > 0.5f;
            bool y = factor.y > 0.5f;
            bool z = factor.z > 0.5f;
            ImGui::PushID(id);
            ImGui::TextUnformatted(label);
            ImGui::SameLine();
            if (ImGui::Checkbox("X", &x))
            {
                factor.x = x ? 1.0f : 0.0f;
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::Checkbox("Y", &y))
            {
                factor.y = y ? 1.0f : 0.0f;
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::Checkbox("Z", &z))
            {
                factor.z = z ? 1.0f : 0.0f;
                changed = true;
            }
            ImGui::PopID();
        }

        void DrawRigidBodyInspector(PanelContext& context, Entity entity)
        {
            auto& registry = context.ActiveScene->GetRegistry();
            if (!registry.Has<RigidBodyComponent>(entity) ||
                !ImGui::CollapsingHeader("Rigid Body", ImGuiTreeNodeFlags_DefaultOpen))
                return;

            RigidBodyComponent& body = registry.Get<RigidBodyComponent>(entity);
            bool changed = false;
            const char* state = body.Kinematic ? "Kinematic" :
                body.Mass <= 0.0f ? "Static" : "Dynamic";
            ImGui::TextDisabled("Simulation state: %s", state);

            int shape = static_cast<int>(body.Shape);
            constexpr const char* shapes[] = {"Box", "Sphere", "Capsule", "Plane", "Mesh"};
            if (ImGui::Combo("Collider shape", &shape, shapes, 5))
            {
                body.Shape = static_cast<ColliderShape>(shape);
                if ((body.Shape == ColliderShape::Plane || body.Shape == ColliderShape::Mesh) &&
                    !body.Kinematic && body.Mass > 0.0f)
                    body.Mass = 0.0f;
                changed = true;
            }
            if (body.Shape == ColliderShape::Box)
            {
                if (ImGui::DragFloat3("Half extents", &body.HalfExtents.x, 0.05f,
                        0.01f, 10000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                    changed = true;
            }
            else if (body.Shape == ColliderShape::Sphere)
            {
                if (ImGui::DragFloat("Radius", &body.Radius, 0.02f,
                        0.01f, 10000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                    changed = true;
            }
            else if (body.Shape == ColliderShape::Capsule)
            {
                if (ImGui::DragFloat("Radius", &body.Radius, 0.02f,
                        0.01f, 10000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                    changed = true;
                if (ImGui::DragFloat("Height", &body.Height, 0.02f,
                        0.01f, 10000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                    changed = true;
            }
            else if (body.Shape == ColliderShape::Plane)
            {
                ImGui::TextDisabled("Infinite collision plane in local +Y. Use Transform to orient it.");
            }
            else if (body.Shape == ColliderShape::Mesh)
            {
                const AssetRecord* selectedModel = context.Assets
                    ? context.Assets->Find(body.MeshAsset) : nullptr;
                const std::string preview = selectedModel
                    ? selectedModel->RelativePath.generic_string() : "None";
                if (ImGui::BeginCombo("Mesh asset", preview.c_str()))
                {
                    if (ImGui::Selectable("None", !selectedModel))
                    {
                        body.MeshAsset = {};
                        changed = true;
                    }
                    if (context.Assets)
                    {
                        for (const AssetRecord& record : context.Assets->GetRecords())
                        {
                            if (record.Type != AssetType::Model)
                                continue;
                            const std::string label = record.RelativePath.generic_string();
                            if (ImGui::Selectable(label.c_str(), selectedModel && selectedModel->Id == record.Id))
                            {
                                body.MeshAsset = record.Id;
                                changed = true;
                            }
                        }
                    }
                    ImGui::EndCombo();
                }
                if (ImGui::DragInt("Mesh index", &body.MeshIndex, 0.1f, 0, 4096))
                    changed = true;
                ImGui::TextDisabled("Mesh colliders use a static or kinematic body.");
            }

            if (ImGui::Checkbox("Kinematic", &body.Kinematic))
                changed = true;
            ImGui::SetItemTooltip("Kinematic bodies are driven by their Transform and push dynamic bodies.");
            ImGui::BeginDisabled(body.Kinematic);
            if (ImGui::DragFloat("Mass", &body.Mass, 0.05f,
                    0.0f, 1000000.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                changed = true;
            ImGui::EndDisabled();
            ImGui::SetItemTooltip("Mass 0 creates a static body.");
            if (ImGui::DragFloat("Friction", &body.Friction, 0.02f,
                    0.0f, 100.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                changed = true;
            if (ImGui::SliderFloat("Restitution", &body.Restitution, 0.0f, 1.0f, "%.3f"))
                changed = true;
            ImGui::SetItemTooltip("Bounciness. Colliding bodies use the larger restitution.");
            if (ImGui::SliderFloat("Linear damping", &body.LinearDamping, 0.0f, 1.0f, "%.3f"))
                changed = true;
            if (ImGui::SliderFloat("Angular damping", &body.AngularDamping, 0.0f, 1.0f, "%.3f"))
                changed = true;

            int group = static_cast<int>(body.Group);
            if (ImGui::InputInt("Collision group", &group))
            {
                body.Group = static_cast<std::uint16_t>(std::clamp(group, 0, 65535));
                changed = true;
            }
            int mask = static_cast<int>(body.Mask);
            if (ImGui::InputInt("Collision mask", &mask))
            {
                body.Mask = static_cast<std::uint16_t>(std::clamp(mask, 0, 65535));
                changed = true;
            }
            ImGui::SetItemTooltip("Bitmask of collision groups this body can collide with.");

            ImGui::TextDisabled("Uncheck axes to lock motion or rotation:");
            DrawAxisFactorRow("Position axes", body.LinearFactor, changed, "LinearFactor");
            DrawAxisFactorRow("Rotation axes", body.AngularFactor, changed, "AngularFactor");

            if (changed && context.Owner)
                context.Owner->NotifySceneChangedDeferred("Edit Rigid Body");
            if (ImGui::Button("Remove Rigid Body"))
            {
                registry.Remove<RigidBodyComponent>(entity);
                if (context.Owner)
                    context.Owner->NotifySceneChanged("Remove Rigid Body");
            }
        }

        void DrawCharacterControllerInspector(PanelContext& context, Entity entity)
        {
            auto& registry = context.ActiveScene->GetRegistry();
            if (!registry.Has<CharacterControllerComponent>(entity) ||
                !ImGui::CollapsingHeader("Character Controller", ImGuiTreeNodeFlags_DefaultOpen))
                return;

            CharacterControllerComponent& character =
                registry.Get<CharacterControllerComponent>(entity);
            bool changed = false;
            if (ImGui::DragFloat("Radius", &character.Radius, 0.01f,
                    0.05f, 100.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                changed = true;
            if (ImGui::DragFloat("Height", &character.Height, 0.01f,
                    0.0f, 100.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                changed = true;
            ImGui::SetItemTooltip("Capsule cylindrical section between hemisphere centers.");
            if (ImGui::DragFloat("Step height", &character.StepHeight, 0.01f,
                    0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                changed = true;
            if (ImGui::DragFloat("Skin width", &character.SkinWidth, 0.002f,
                    0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                changed = true;
            if (ImGui::SliderFloat("Slope limit", &character.SlopeLimitDegrees,
                    1.0f, 90.0f, "%.1f deg"))
                changed = true;
            int group = static_cast<int>(character.Group);
            if (ImGui::InputInt("Collision group", &group))
            {
                character.Group = static_cast<std::uint16_t>(std::clamp(group, 0, 65535));
                changed = true;
            }
            int mask = static_cast<int>(character.Mask);
            if (ImGui::InputInt("Collision mask", &mask))
            {
                character.Mask = static_cast<std::uint16_t>(std::clamp(mask, 0, 65535));
                changed = true;
            }
            if (ImGui::Checkbox("Enabled", &character.Enabled))
                changed = true;
            ImGui::TextDisabled("The Transform is the capsule center; drive it with CharacterController::Move.");

            if (changed && context.Owner)
                context.Owner->NotifySceneChangedDeferred("Edit Character Controller");
            if (ImGui::Button("Remove Character Controller"))
            {
                registry.Remove<CharacterControllerComponent>(entity);
                if (context.Owner)
                    context.Owner->NotifySceneChanged("Remove Character Controller");
            }
        }

        void DrawSceneInstanceInspector(PanelContext& context, Entity entity)
        {
            auto& registry = context.ActiveScene->GetRegistry();
            if (!registry.Has<SceneInstanceComponent>(entity) ||
                !ImGui::CollapsingHeader("Scene Instance", ImGuiTreeNodeFlags_DefaultOpen))
                return;

            SceneInstanceComponent& instance = registry.Get<SceneInstanceComponent>(entity);
            ImGui::Text("Source: %s", instance.SourceScene.c_str());
            ImGui::TextDisabled("Instance ID: %s", instance.InstanceId.c_str());
            if (instance.WrapperRoot)
                ImGui::TextDisabled("Wrapper root (multi-root or empty source scene).");
            if (ImGui::Checkbox("Auto-refresh from source", &instance.AutoRefresh) && context.Owner)
                context.Owner->NotifySceneChanged("Edit Scene Instance");
            if (context.Owner)
            {
                if (ImGui::Button("Refresh Instance"))
                {
                    std::string error;
                    if (!context.Owner->RefreshSceneInstance(entity, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Refresh instance failed: " + error);
                }
                ImGui::SameLine();
                if (ImGui::Button("Open Source Scene"))
                {
                    std::string error;
                    if (!context.Owner->OpenInstanceSourceScene(entity, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Open source scene failed: " + error);
                }
                ImGui::SameLine();
                if (ImGui::Button("Unpack"))
                {
                    std::string error;
                    if (!context.Owner->UnpackSceneInstance(entity, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Unpack instance failed: " + error);
                }
            }
        }

        void DrawScriptInspector(PanelContext& context, Entity entity)
        {
            auto& registry = context.ActiveScene->GetRegistry();
            if (!registry.Has<ScriptComponent>(entity) ||
                !ImGui::CollapsingHeader("Scripts", ImGuiTreeNodeFlags_DefaultOpen))
                return;

            ScriptComponent& component = registry.Get<ScriptComponent>(entity);
            if (component.Scripts.empty())
            {
                ImGui::TextDisabled("No scripts attached.");
                return;
            }
            bool changed = false;
            std::size_t removeIndex = component.Scripts.size();
            for (std::size_t i = 0; i < component.Scripts.size(); ++i)
            {
                ScriptEntry& entry = component.Scripts[i];
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Checkbox("##Enabled", &entry.Enabled))
                    changed = true;
                ImGui::SameLine();
                const auto meta = FindRegisteredScript(entry.Name);
                if (meta)
                {
                    ImGui::TextUnformatted(entry.Name.c_str());
                    if (!meta->Description.empty())
                        ImGui::SetItemTooltip("%s", meta->Description.c_str());
                }
                else
                {
                    ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.25f, 1.0f),
                        "%s (unregistered)", entry.Name.c_str());
                    ImGui::SetItemTooltip("This script is not currently registered in ScriptRegistry.");
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Remove"))
                    removeIndex = i;
                ImGui::PopID();
            }
            if (removeIndex < component.Scripts.size())
            {
                component.Scripts.erase(component.Scripts.begin() + static_cast<std::ptrdiff_t>(removeIndex));
                if (component.Scripts.empty())
                    registry.Remove<ScriptComponent>(entity);
                if (context.Owner)
                    context.Owner->NotifySceneChanged("Remove Script");
                return;
            }
            if (changed && context.Owner)
                context.Owner->NotifySceneChanged("Edit Script");
        }

        void DrawAddComponentMenu(PanelContext& context, Entity entity)
        {
            RegisterRuntimeComponents();
            auto& registry = context.ActiveScene->GetRegistry();
            if (ImGui::Button("Add Component"))
                ImGui::OpenPopup("Add Component Menu");
            if (!ImGui::BeginPopup("Add Component Menu"))
                return;

            bool added = false;
            const std::vector<ComponentDescriptor> descriptors = GetComponentDescriptors();

            // Collect ordered categories with "Physics" prioritized first among submenus for usability.
            std::vector<std::string> categories;
            auto addCategory = [&](const std::string& category) {
                if (category.empty())
                    return;
                if (std::find(categories.begin(), categories.end(), category) == categories.end())
                    categories.push_back(category);
            };
            addCategory("Physics");
            for (const ComponentDescriptor& desc : descriptors)
            {
                if (!desc.Hidden)
                    addCategory(desc.Category);
            }

            // Render grouped submenus dynamically from ComponentRegistry.
            for (const std::string& category : categories)
            {
                bool hasVisibleInCategory = false;
                for (const ComponentDescriptor& desc : descriptors)
                {
                    if (!desc.Hidden && desc.Category == category)
                    {
                        hasVisibleInCategory = true;
                        break;
                    }
                }
                if (!hasVisibleInCategory)
                    continue;
                if (ImGui::BeginMenu(category.c_str()))
                {
                    for (const ComponentDescriptor& desc : descriptors)
                    {
                        if (desc.Hidden || desc.Category != category)
                            continue;
                        const bool canAdd = desc.CanAdd && desc.CanAdd(registry, entity);
                        if (ImGui::MenuItem(desc.Name.c_str(), nullptr, false, canAdd))
                        {
                            std::string error;
                            if (AddComponentToEntity(registry, entity, desc.Name, &error))
                                added = true;
                            else if (context.ConsoleMessages && !error.empty())
                                context.ConsoleMessages->push_back(error);
                        }
                    }
                    ImGui::EndMenu();
                }
            }

            // Dynamic Script submenu powered by the ECS ScriptRegistry.
            if (ImGui::BeginMenu("Script"))
            {
                const std::vector<ScriptMetadata> scripts = GetRegisteredScripts();
                if (scripts.empty())
                {
                    ImGui::TextDisabled("No scripts registered.");
                }
                else
                {
                    const ScriptComponent* existing = registry.Has<ScriptComponent>(entity)
                        ? &registry.Get<ScriptComponent>(entity)
                        : nullptr;
                    for (const ScriptMetadata& script : scripts)
                    {
                        const bool alreadyAttached = existing && existing->HasScript(script.Name);
                        if (ImGui::MenuItem(script.Name.c_str(), nullptr, alreadyAttached, !alreadyAttached))
                        {
                            if (!registry.Has<ScriptComponent>(entity))
                                registry.Emplace<ScriptComponent>(entity);
                            if (registry.Get<ScriptComponent>(entity).AddScript(script.Name, true))
                                added = true;
                        }
                        if (!script.Description.empty() && ImGui::IsItemHovered())
                            ImGui::SetTooltip("%s", script.Description.c_str());
                    }
                }
                ImGui::EndMenu();
            }

            if (added && context.Owner)
                context.Owner->NotifySceneChanged("Add Component");
            ImGui::EndPopup();
        }
    }

    void InspectorPanel::SyncRotationCache(Entity entity, const Math::Quaternion& rotation)
    {
        if (m_RotationEntity == entity)
        {
            const Math::Quaternion cached = Math::Quaternion(glm::radians(m_RotationEulerDegrees));
            if (std::abs(glm::dot(cached, rotation)) >= 0.999999f)
                return;
        }
        m_RotationEntity = entity;
        const Math::Vector3 euler = glm::degrees(glm::eulerAngles(rotation));
        m_RotationEulerDegrees = {
            std::isfinite(euler.x) ? euler.x : 0.0f,
            std::isfinite(euler.y) ? euler.y : 0.0f,
            std::isfinite(euler.z) ? euler.z : 0.0f
        };
    }

    void InspectorPanel::Render(PanelContext& context)
    {
        if (!IsOpen())
            return;
        m_PreviewIcons.BeginFrame();
        ApplyPanelRedock(*this);
        if (!ImGui::Begin(GetName()))
        {
            ImGui::End();
            return;
        }
        if (context.Owner && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
            context.Owner->SetFocusedPanel(FocusedEditorPanel::Inspector);
        if (!context.ActiveScene || (!context.Selection && !context.SelectedEntities))
        {
            ImGui::TextUnformatted("Select an entity to inspect its properties.");
            ImGui::End();
            return;
        }
        Scene& scene = *context.ActiveScene;
        auto& registry = scene.GetRegistry();

        std::vector<Entity> selected;
        if (m_Locked && m_LockedEntity && registry.IsAlive(m_LockedEntity))
        {
            selected.push_back(m_LockedEntity);
        }
        else
        {
            if (m_Locked)
            {
                m_Locked = false;
                m_LockedEntity = {};
            }
            if (context.SelectedEntities)
            {
                for (const Entity candidate : *context.SelectedEntities)
                {
                    if (candidate && registry.IsAlive(candidate) &&
                        std::find(selected.begin(), selected.end(), candidate) == selected.end())
                        selected.push_back(candidate);
                }
            }
            if (selected.empty() && context.Selection && *context.Selection &&
                registry.IsAlive(*context.Selection))
                selected.push_back(*context.Selection);
        }
        if (selected.empty())
        {
            ImGui::TextUnformatted("Select an entity to inspect its properties.");
            ImGui::End();
            return;
        }
        if (selected.size() > 1)
        {
            DrawMultiSelection(context, selected);
            ImGui::End();
            return;
        }

        const Entity entity = selected.front();

        // Inspector search field matching Agent/NewEditor.webp.
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##InspectorSearch", "Search", m_SearchFilter, sizeof(m_SearchFilter));

        const auto matchesFilter = [&](const char* sectionName) -> bool {
            if (!m_SearchFilter[0])
                return true;
            std::string hay(sectionName);
            std::string needle(m_SearchFilter);
            for (char& ch : hay) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            for (char& ch : needle) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return hay.find(needle) != std::string::npos;
        };

        // Selected entity icon + name + lock toggle matching Agent/NewEditor.webp.
        UiIcon entityIcon = UiIcon::Cube;
        if (registry.Has<CameraComponent>(entity))
            entityIcon = UiIcon::Camera;
        DrawInlineIcon(entityIcon, 16.0f, ColorU32FromHex(EditorColors::TextSecondary));
        ImGui::SameLine(0.0f, 6.0f);
        char nameBuffer[128] = {};
        const std::string currentName(scene.GetName(entity));
        std::snprintf(nameBuffer, sizeof(nameBuffer), "%s", currentName.c_str());
        const std::string fallbackName = GetEntityDisplayName(scene, entity);
        const float lockBtnW = 24.0f;
        ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - lockBtnW - ImGui::GetStyle().ItemSpacing.x));
        if (ImGui::InputTextWithHint("##EntityName", fallbackName.c_str(), nameBuffer, sizeof(nameBuffer)))
            scene.SetName(entity, nameBuffer);
        if (ImGui::IsItemDeactivatedAfterEdit() && context.Owner)
            context.Owner->NotifySceneChanged("Rename Entity");
        ImGui::SameLine();
        if (IconButton("##InspectorLock", UiIcon::Lock, ImVec2(lockBtnW, ImGui::GetFrameHeight()),
                m_Locked, m_Locked ? "Unlock Inspector Target" : "Lock Inspector to Entity"))
        {
            m_Locked = !m_Locked;
            m_LockedEntity = m_Locked ? entity : Entity{};
        }
        ImGui::TextDisabled("Entity %s", GetEntityHandleLabel(entity).c_str());

        if (!registry.Has<Transform>(entity))
        {
            ImGui::TextUnformatted("Selected entity has no Transform component.");
            ImGui::End();
            return;
        }

        const TransformSnapSettings snap = context.Viewport
            ? context.Viewport->GetSnapSettings()
            : TransformSnapSettings{};
        ImGui::Separator();
        if (matchesFilter("Transform") && ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
        {
            Transform& transform = registry.Get<Transform>(entity);
            if (ImGui::DragFloat3("Position", &transform.Position.x, 0.05f) && snap.Enabled)
                transform.Position = SnapVectorToStep(transform.Position, snap.TranslationStep, 1.0f);
            if (ImGui::IsItemDeactivatedAfterEdit() && context.Owner)
                context.Owner->NotifySceneChanged("Transform");
            if (DrawResetContextItem(transform.Position, Math::Vector3{0.0f, 0.0f, 0.0f}) && context.Owner)
                context.Owner->NotifySceneChanged("Reset Position");

            SyncRotationCache(entity, transform.Rotation);
            if (ImGui::DragFloat3("Rotation (deg)", &m_RotationEulerDegrees.x, 0.5f, -360.0f, 360.0f))
            {
                if (snap.Enabled)
                    m_RotationEulerDegrees = SnapVectorToStep(
                        m_RotationEulerDegrees, snap.RotationStepDegrees, 15.0f);
                const Math::Quaternion rotation = Math::Quaternion(glm::radians(m_RotationEulerDegrees));
                if (glm::dot(rotation, rotation) > 1e-8f)
                    transform.Rotation = glm::normalize(rotation);
                m_RotationEntity = entity;
            }
            if (ImGui::IsItemDeactivatedAfterEdit() && context.Owner)
                context.Owner->NotifySceneChanged("Transform");
            if (ImGui::BeginPopupContextItem("##reset_rotation"))
            {
                if (ImGui::MenuItem("Reset"))
                {
                    transform.Rotation = Math::Quaternion(1.0f, 0.0f, 0.0f, 0.0f);
                    m_RotationEntity = entity;
                    m_RotationEulerDegrees = {};
                    if (context.Owner)
                        context.Owner->NotifySceneChanged("Reset Rotation");
                }
                ImGui::EndPopup();
            }

            if (ImGui::DragFloat3("Scale", &transform.Scale.x, 0.05f) && snap.Enabled)
            {
                transform.Scale = SnapVectorToStep(transform.Scale, snap.ScaleStep, 0.25f);
                if (std::abs(transform.Scale.x) < 1e-4f)
                    transform.Scale.x = transform.Scale.x < 0.0f ? -0.001f : 0.001f;
                if (std::abs(transform.Scale.y) < 1e-4f)
                    transform.Scale.y = transform.Scale.y < 0.0f ? -0.001f : 0.001f;
                if (std::abs(transform.Scale.z) < 1e-4f)
                    transform.Scale.z = transform.Scale.z < 0.0f ? -0.001f : 0.001f;
            }
            if (ImGui::IsItemDeactivatedAfterEdit() && context.Owner)
                context.Owner->NotifySceneChanged("Transform");
            if (DrawResetContextItem(transform.Scale, Math::Vector3{1.0f, 1.0f, 1.0f}) && context.Owner)
                context.Owner->NotifySceneChanged("Reset Scale");

            if (ImGui::SmallButton("Reset Transform"))
            {
                transform.Position = Math::Vector3{0.0f, 0.0f, 0.0f};
                transform.Rotation = Math::Quaternion(1.0f, 0.0f, 0.0f, 0.0f);
                transform.Scale = Math::Vector3{1.0f, 1.0f, 1.0f};
                m_RotationEntity = entity;
                m_RotationEulerDegrees = {};
                if (context.Owner)
                    context.Owner->NotifySceneChanged("Reset Transform");
            }
            ImGui::SetItemTooltip("Reset position, rotation and scale to defaults.");
        }

        ImGui::Separator();
        const Entity parent = scene.GetParent(entity);
        const std::string parentLabel = parent ? GetEntityDisplayName(scene, parent) : "None";
        if (ImGui::BeginCombo("Parent", parentLabel.c_str()))
        {
            bool reparented = false;
            if (ImGui::Selectable("None", !parent))
                reparented = scene.Detach(entity);
            for (const Entity candidate : scene.GetEntities())
            {
                // Skip self and descendants; Scene::SetParent would reject those parentings.
                if (IsEntityOrAncestor(scene, entity, candidate))
                    continue;
                ImGui::PushID(static_cast<int>(candidate.GetIndex()));
                const std::string label = GetEntityDisplayName(scene, candidate) + " (" +
                    GetEntityHandleLabel(candidate) + ")";
                if (ImGui::Selectable(label.c_str(), candidate == parent))
                    reparented = scene.SetParent(entity, candidate) || reparented;
                ImGui::PopID();
            }
            ImGui::EndCombo();
            if (reparented && context.Owner)
                context.Owner->NotifySceneChanged("Reparent Entity");
        }

        const Math::Vector3 worldPosition(scene.GetWorldTransform(entity)[3]);
        ImGui::Text("World position: %.2f, %.2f, %.2f", worldPosition.x, worldPosition.y, worldPosition.z);

        if (context.Viewport)
        {
            if (ImGui::Button("Focus in Viewport"))
            {
                context.Viewport->CancelInteraction();
                context.Viewport->GetCamera().Focus(worldPosition, 1.5f);
            }
            ImGui::SetItemTooltip("Move the editor camera to frame the selected entity.");
        }

        ImGui::Separator();
        if (matchesFilter("Scene Instance"))
            DrawSceneInstanceInspector(context, entity);
        if (matchesFilter("Scripts"))
            DrawScriptInspector(context, entity);
        if (matchesFilter("Renderable Mesh Material Primitives"))
            DrawRenderableInspector(context, entity);
        if (matchesFilter("RigidBody Physics Collider"))
            DrawRigidBodyInspector(context, entity);
        if (matchesFilter("Character Controller Physics"))
            DrawCharacterControllerInspector(context, entity);
        if (matchesFilter("Camera"))
            DrawCameraInspector(context, entity);
        if (matchesFilter("Audio Source"))
            DrawAudioSourceInspector(context, entity);
        if (matchesFilter("Animator Animation"))
            DrawAnimatorInspector(context, entity);
        if (matchesFilter("Particle Emitter"))
            DrawParticleEmitterInspector(context, entity);
        if (matchesFilter("Navigation Agent") && registry.Has<NavigationAgentComponent>(entity))
        {
            auto& agent = registry.Get<NavigationAgentComponent>(entity);
            ImGui::SeparatorText("Navigation Agent");
            bool changed = false;
            changed = ImGui::DragFloat3("Destination", &agent.Destination.x, 0.1f) || changed;
            changed = ImGui::DragFloat("Move Speed", &agent.Speed, 0.1f, 0.0f, 100.0f) || changed;
            changed = ImGui::Checkbox("Navigation Enabled", &agent.Enabled) || changed;
            if (changed && context.Owner)
                context.Owner->NotifySceneChangedDeferred("Edit Navigation Agent");
        }
        ImGui::Separator();
        DrawAddComponentMenu(context, entity);

        ImGui::End();
    }
}
