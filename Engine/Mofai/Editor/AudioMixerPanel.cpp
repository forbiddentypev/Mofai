#include "AudioMixerPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorSelection.h"
#include "EditorTheme.h"

#include <Audio/Audio.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string>

namespace Mofai::Editor
{
    void AudioMixerPanel::Render(PanelContext& context)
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
        if (!context.ActiveScene)
        {
            ImGui::TextDisabled("Open or create a scene to edit and mix audio sources.");
            ImGui::End();
            return;
        }

        auto& registry = context.ActiveScene->GetRegistry();
        std::size_t sourceCount = 0;
        registry.Each<AudioSourceComponent>([&](Entity, AudioSourceComponent&) { ++sourceCount; });
        ImGui::Text("Sources: %zu", sourceCount);
        ImGui::SameLine(0.0f, 16.0f);
        ImGui::SetNextItemWidth(140.0f);
        ImGui::SliderFloat("Master", &m_MasterVolume, 0.0f, 2.0f, "%.2f");
        if (sourceCount == 0)
        {
            ImGui::TextDisabled("Add an Audio Source component to an entity to edit clips, spatial settings, and playback.");
            ImGui::End();
            return;
        }

        constexpr ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerH |
            ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
        if (ImGui::BeginTable("##audio_sources", 7, flags))
        {
            ImGui::TableSetupColumn("Entity", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Clip", ImGuiTableColumnFlags_WidthStretch, 1.4f);
            ImGui::TableSetupColumn("Vol", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("Pitch", ImGuiTableColumnFlags_WidthStretch, 0.7f);
            ImGui::TableSetupColumn("Loop", ImGuiTableColumnFlags_WidthFixed, 42.0f);
            ImGui::TableSetupColumn("3D", ImGuiTableColumnFlags_WidthFixed, 34.0f);
            ImGui::TableSetupColumn("Playback", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            ImGui::TableHeadersRow();
            registry.Each<AudioSourceComponent>([&](Entity entity, AudioSourceComponent& source) {
                ImGui::PushID(static_cast<int>(entity.GetIndex()));
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                const std::string name = GetEntityDisplayName(*context.ActiveScene, entity);
                ImGui::TextUnformatted(name.c_str());

                ImGui::TableSetColumnIndex(1);
                const AssetRecord* clip = context.Assets ? context.Assets->Find(source.Clip) : nullptr;
                const std::string clipName = clip ? clip->RelativePath.filename().string()
                    : (source.Clip.IsValid() ? source.Clip.ToString() : "Unassigned");
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (context.Assets && ImGui::BeginCombo("##clip", clipName.c_str()))
                {
                    for (const AssetRecord& asset : context.Assets->GetRecords())
                    {
                        if (asset.Type != AssetType::Audio)
                            continue;
                        const bool selected = asset.Id == source.Clip;
                        if (ImGui::Selectable(asset.RelativePath.filename().string().c_str(), selected))
                            source.Clip = asset.Id;
                    }
                    ImGui::EndCombo();
                }
                else if (!context.Assets)
                {
                    ImGui::TextUnformatted(clipName.c_str());
                }

                ImGui::TableSetColumnIndex(2);
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::SliderFloat("##volume", &source.Volume, 0.0f, 2.0f, "%.2f");
                ImGui::TableSetColumnIndex(3);
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::SliderFloat("##pitch", &source.Pitch, 0.1f, 3.0f, "%.2f");
                ImGui::TableSetColumnIndex(4);
                ImGui::Checkbox("##loop", &source.Loop);
                ImGui::TableSetColumnIndex(5);
                ImGui::Checkbox("##spatial", &source.Spatial);
                ImGui::TableSetColumnIndex(6);
                if (ImGui::SmallButton("Play")) source.Play();
                ImGui::SameLine();
                if (ImGui::SmallButton("Pause")) source.Pause();
                ImGui::SameLine();
                if (ImGui::SmallButton("Stop")) source.Stop();
                if (source.Playback == AudioPlayback::Playing)
                {
                    ImGui::SameLine();
                    const float meter = std::clamp(
                        source.Volume * m_MasterVolume * (0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 6.0f)),
                        0.0f, 1.0f);
                    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ColorFromHex(EditorColors::TrackAudio));
                    ImGui::ProgressBar(meter, ImVec2(40.0f, 14.0f), "");
                    ImGui::PopStyleColor();
                }
                ImGui::PopID();
            });
            ImGui::EndTable();
        }
        ImGui::End();
    }
}
