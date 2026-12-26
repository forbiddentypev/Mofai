#include "MaterialEditorPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorTheme.h"
#include "MaterialAuthoring.h"

#include <Runtime/RuntimeComponents.h>
#include <imgui.h>

#include <algorithm>

namespace Mofai::Editor
{
    void MaterialEditorPanel::LoadSelected(const AssetRegistry& registry)
    {
        m_Loaded = false;
        m_Dirty = false;
        m_Error.clear();
        m_SourcePath.clear();
        m_Data = {};
        if (!m_SelectedAsset.IsValid())
            return;
        const AssetRecord* record = registry.Find(m_SelectedAsset);
        if (!record || record->Type != AssetType::Material)
        {
            m_Error = "Selected asset is not a registered material.";
            return;
        }
        m_SourcePath = registry.GetRoot() / record->RelativePath;
        if (!ReadMaterialAsset(registry, m_SelectedAsset, m_Data, &m_Error))
            return;
        m_Loaded = true;
    }

    void MaterialEditorPanel::Render(PanelContext& context)
    {
        if (!IsOpen())
            return;
        ApplyPanelRedock(*this);
        bool open = true;
        if (!ImGui::Begin(GetName(), &open))
        {
            SetOpen(open);
            ImGui::End();
            return;
        }
        SetOpen(open);

        if (!context.Assets || !context.Assets->IsInitialized())
        {
            ImGui::TextDisabled("Open a project to author .artmat material assets.");
            ImGui::End();
            return;
        }

        AssetRegistry& registry = *context.Assets;
        // Follow selected entity material automatically when nothing is explicitly locked.
        if (!m_SelectedAsset.IsValid() && context.ActiveScene && context.Selection && *context.Selection)
        {
            const auto& reg = context.ActiveScene->GetRegistry();
            if (reg.IsAlive(*context.Selection) && reg.Has<RenderableComponent>(*context.Selection))
                m_SelectedAsset = reg.Get<RenderableComponent>(*context.Selection).Material;
        }

        // Left column: material asset list + Create.
        ImGui::BeginChild("##mat_list", ImVec2(190.0f, 0.0f), true);
        ImGui::TextColored(ColorFromHex(EditorColors::TextSecondary), "Materials");
        ImGui::Separator();
        for (const AssetRecord& record : registry.GetRecords())
        {
            if (record.Type != AssetType::Material)
                continue;
            const bool selected = record.Id == m_SelectedAsset;
            const std::string label = record.RelativePath.filename().string();
            if (ImGui::Selectable((label + "##" + record.Id.ToString()).c_str(), selected))
            {
                m_SelectedAsset = record.Id;
                m_AllowEditDefault = false;
                LoadSelected(registry);
            }
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
            {
                const std::string idText = record.Id.ToString();
                ImGui::SetDragDropPayload("MOFAI_ASSET_MATERIAL", idText.c_str(), idText.size() + 1);
                ImGui::Text("Assign %s", label.c_str());
                ImGui::EndDragDropSource();
            }
        }
        ImGui::Separator();
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputText("##new_mat_path", m_NewPath, sizeof(m_NewPath));
        if (ImGui::Button("New Material", ImVec2(-1.0f, 0.0f)))
        {
            MaterialFileData data;
            AssetId created;
            std::string error;
            const ProjectResourceLocations locations = context.Owner
                ? context.Owner->GetProjectLocations()
                : ResolveProjectLocations(ProjectSettings{}, registry.GetRoot());
            if (CreateMaterialAsset(registry, locations, m_NewPath, data, created, &error))
            {
                m_SelectedAsset = created;
                LoadSelected(registry);
                if (context.Owner)
                    context.Owner->AddConsoleMessage("Created material: " + std::string{m_NewPath});
            }
            else
                m_Error = error;
        }
        ImGui::EndChild();

        ImGui::SameLine();

        // Right column: live shaded preview sphere + PBR controls.
        ImGui::BeginChild("##mat_props", ImVec2(0.0f, 0.0f), true);
        if (!m_SelectedAsset.IsValid())
        {
            ImGui::TextDisabled("Select or create a .artmat material asset to edit.");
            ImGui::EndChild();
            ImGui::End();
            return;
        }
        if (!m_Loaded)
            LoadSelected(registry);

        const AssetRecord* record = registry.Find(m_SelectedAsset);
        if (!record || !m_Loaded)
        {
            ImGui::TextColored(ColorFromHex(EditorColors::Error), "%s",
                m_Error.empty() ? "Could not load material." : m_Error.c_str());
            if (ImGui::Button("Retry"))
                LoadSelected(registry);
            ImGui::EndChild();
            ImGui::End();
            return;
        }

        const bool isDefault = IsDefaultMaterialAsset(registry, m_SelectedAsset);
        const std::size_t refCount = context.ActiveScene
            ? CountSceneMaterialReferences(*context.ActiveScene, m_SelectedAsset)
            : 0;

        // Shaded sphere preview using drawlist.
        const ImVec2 previewPos = ImGui::GetCursorScreenPos();
        constexpr float PreviewSize = 84.0f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 center{previewPos.x + PreviewSize * 0.5f, previewPos.y + PreviewSize * 0.5f};
        dl->AddRectFilled(previewPos, {previewPos.x + PreviewSize, previewPos.y + PreviewSize},
            ColorU32FromHex(EditorColors::BackgroundBase), 4.0f);
        const ImU32 baseCol = ImGui::ColorConvertFloat4ToU32(
            ImVec4(m_Data.Tint.x, m_Data.Tint.y, m_Data.Tint.z, std::clamp(m_Data.Opacity, 0.15f, 1.0f)));
        dl->AddCircleFilled(center, PreviewSize * 0.36f, baseCol, 32);
        const float specAlpha = std::clamp((1.0f - m_Data.Roughness) * 0.65f + m_Data.Metallic * 0.25f, 0.08f, 0.85f);
        dl->AddCircleFilled({center.x - 10.0f, center.y - 12.0f}, PreviewSize * 0.14f,
            IM_COL32(255, 255, 255, static_cast<int>(specAlpha * 255.0f)), 20);
        dl->AddCircle(center, PreviewSize * 0.36f, ColorU32FromHex(EditorColors::BorderStrong), 32, 1.0f);
        ImGui::Dummy({PreviewSize, PreviewSize});

        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("%s", record->RelativePath.generic_string().c_str());
        if (isDefault)
            ImGui::TextColored(ColorFromHex(EditorColors::AccentOrange), "Default Engine Material (Protected)");
        else if (refCount > 1)
            ImGui::TextColored(ColorFromHex(EditorColors::Warning), "Shared by %zu scene objects", refCount);
        else
            ImGui::TextDisabled("Referenced by %zu object(s)", refCount);

        if (context.Owner && context.Selection && *context.Selection)
        {
            if (ImGui::Button("Assign to Selected"))
                (void)context.Owner->AssignMaterialToEntity(*context.Selection, m_SelectedAsset);
            ImGui::SameLine();
            if (ImGui::Button("Make Unique"))
            {
                AssetId uniqueId;
                std::string error;
                if (context.Owner->MakeMaterialUniqueForEntity(
                        *context.Selection, &uniqueId, m_Dirty ? &m_Data : nullptr, &error))
                {
                    m_SelectedAsset = uniqueId;
                    m_AllowEditDefault = false;
                    LoadSelected(registry);
                }
                else
                    m_Error = error;
            }
        }
        ImGui::EndGroup();

        ImGui::Separator();
        bool changed = false;
        changed = ImGui::ColorEdit3("Base Color", &m_Data.Tint.x) || changed;
        changed = ImGui::SliderFloat("Opacity", &m_Data.Opacity, 0.0f, 1.0f) || changed;
        changed = ImGui::ColorEdit3("Emissive", &m_Data.Emissive.x) || changed;
        changed = ImGui::SliderFloat("Metallic", &m_Data.Metallic, 0.0f, 1.0f) || changed;
        changed = ImGui::SliderFloat("Roughness", &m_Data.Roughness, 0.0f, 1.0f) || changed;
        if (changed)
            m_Dirty = true;

        ImGui::TextDisabled("Shaders: %s | %s",
            m_Data.VertexShader.filename().string().c_str(),
            m_Data.FragmentShader.filename().string().c_str());

        if (isDefault)
            ImGui::Checkbox("Allow editing shared default material", &m_AllowEditDefault);

        if (m_Dirty)
        {
            if (isDefault && !m_AllowEditDefault && context.Owner && context.Selection && *context.Selection)
            {
                if (ImGui::Button("Make Unique & Apply"))
                {
                    AssetId uniqueId;
                    std::string error;
                    if (context.Owner->MakeMaterialUniqueForEntity(
                            *context.Selection, &uniqueId, &m_Data, &error))
                    {
                        m_SelectedAsset = uniqueId;
                        m_AllowEditDefault = false;
                        LoadSelected(registry);
                    }
                    else
                        m_Error = error;
                }
            }
            else if (ImGui::Button(refCount > 1 ? "Apply to All References" : "Apply Material"))
            {
                std::string error;
                if (SaveMaterialAsset(registry, m_SelectedAsset, m_Data, &error))
                {
                    m_Dirty = false;
                    m_Error.clear();
                    if (context.Owner)
                        context.Owner->NotifyMaterialChanged();
                }
                else
                    m_Error = error;
            }
            ImGui::SameLine();
            if (ImGui::Button("Revert"))
                LoadSelected(registry);
        }
        if (!m_Error.empty())
            ImGui::TextColored(ColorFromHex(EditorColors::Error), "%s", m_Error.c_str());

        ImGui::EndChild();
        ImGui::End();
    }
}
