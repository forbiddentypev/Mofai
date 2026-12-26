#include "UIEditorPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <algorithm>

namespace Mofai::Editor
{
    UIEditorPanel::UIEditorPanel() : EditorPanel("UI")
    {
        auto& panel = m_Canvas.AddWidget(UI::UIWidgetType::Panel, "HUD_Panel");
        panel.Position = {24.0f, 20.0f};
        panel.Size = {260.0f, 88.0f};
        auto& label = m_Canvas.AddWidget(UI::UIWidgetType::Text, "Title");
        label.Position = {40.0f, 34.0f};
        label.Text = "MOFAI HUD";
        auto& bar = m_Canvas.AddWidget(UI::UIWidgetType::ProgressBar, "HealthBar");
        bar.Position = {40.0f, 66.0f};
        bar.Size = {220.0f, 20.0f};
        bar.Value = 0.78f;
        m_SelectedWidgetId = panel.Id;
    }

    void UIEditorPanel::Render(PanelContext& context)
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

        // Top toolbar: add widgets + Save/Load .mofaiui.
        if (ImGui::SmallButton("+ Panel")) m_SelectedWidgetId = m_Canvas.AddWidget(UI::UIWidgetType::Panel).Id;
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Text")) m_SelectedWidgetId = m_Canvas.AddWidget(UI::UIWidgetType::Text).Id;
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Button")) m_SelectedWidgetId = m_Canvas.AddWidget(UI::UIWidgetType::Button).Id;
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Image")) m_SelectedWidgetId = m_Canvas.AddWidget(UI::UIWidgetType::Image).Id;
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Slider")) m_SelectedWidgetId = m_Canvas.AddWidget(UI::UIWidgetType::Slider).Id;
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Bar")) m_SelectedWidgetId = m_Canvas.AddWidget(UI::UIWidgetType::ProgressBar).Id;

        if (context.Owner && context.Owner->HasActiveProject())
        {
            ImGui::SameLine(0.0f, 12.0f);
            ImGui::SetNextItemWidth(170.0f);
            ImGui::InputText("##ui_path", m_FilePath, sizeof(m_FilePath));
            ImGui::SameLine();
            if (ImGui::SmallButton("Save"))
            {
                std::string error;
                const auto path = context.Owner->GetProjectRoot() / m_FilePath;
                m_StatusMessage = m_Canvas.SaveToFile(path, &error) ? "Saved UI canvas." : error;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Load"))
            {
                std::string error;
                const auto path = context.Owner->GetProjectRoot() / m_FilePath;
                m_StatusMessage = m_Canvas.LoadFromFile(path, &error) ? "Loaded UI canvas." : error;
            }
        }
        if (!m_StatusMessage.empty())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", m_StatusMessage.c_str());
        }
        ImGui::Separator();

        // Left: Widget hierarchy.
        ImGui::BeginChild("##ui_tree", ImVec2(145.0f, 0.0f), true);
        for (const UI::UIWidget& w : m_Canvas.Widgets)
        {
            const bool selected = w.Id == m_SelectedWidgetId;
            if (ImGui::Selectable((w.Name + "##" + std::to_string(w.Id)).c_str(), selected))
                m_SelectedWidgetId = w.Id;
        }
        ImGui::EndChild();
        ImGui::SameLine();

        // Center: Interactive visual canvas.
        const float inspectorW = 210.0f;
        const float canvasW = std::max(160.0f, ImGui::GetContentRegionAvail().x - inspectorW - 8.0f);
        ImGui::BeginChild("##ui_canvas", ImVec2(canvasW, 0.0f), true, ImGuiWindowFlags_NoScrollWithMouse);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float scale = std::min(
            std::max(0.15f, avail.x / std::max(1.0f, m_Canvas.ReferenceSize.x)),
            std::max(0.15f, avail.y / std::max(1.0f, m_Canvas.ReferenceSize.y)));
        const ImVec2 frameSize{m_Canvas.ReferenceSize.x * scale, m_Canvas.ReferenceSize.y * scale};
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(origin, {origin.x + frameSize.x, origin.y + frameSize.y},
            ColorU32FromHex(EditorColors::BackgroundBase));
        dl->AddRect(origin, {origin.x + frameSize.x, origin.y + frameSize.y},
            ColorU32FromHex(EditorColors::BorderStrong));

        for (std::size_t i = 0; i < m_Canvas.Widgets.size(); ++i)
        {
            UI::UIWidget& w = m_Canvas.Widgets[i];
            if (!w.Visible)
                continue;
            const ImVec2 wMin{origin.x + w.Position.x * scale, origin.y + w.Position.y * scale};
            const ImVec2 wMax{wMin.x + w.Size.x * scale, wMin.y + w.Size.y * scale};
            const ImU32 fill = ImGui::ColorConvertFloat4ToU32({w.Color.x, w.Color.y, w.Color.z, w.Color.w});
            const ImU32 txt = ImGui::ColorConvertFloat4ToU32({w.TextColor.x, w.TextColor.y, w.TextColor.z, w.TextColor.w});
            if (w.Type == UI::UIWidgetType::ProgressBar)
            {
                dl->AddRectFilled(wMin, wMax, ColorU32FromHex(EditorColors::ElevatedSurface), 3.0f);
                dl->AddRectFilled(wMin, {wMin.x + (wMax.x - wMin.x) * std::clamp(w.Value, 0.0f, 1.0f), wMax.y}, fill, 3.0f);
            }
            else if (w.Color.w > 0.01f)
            {
                dl->AddRectFilled(wMin, wMax, fill, 3.0f);
            }
            if (!w.Text.empty() && (w.Type == UI::UIWidgetType::Text || w.Type == UI::UIWidgetType::Button))
                dl->AddText({wMin.x + 6.0f, wMin.y + 4.0f}, txt, w.Text.c_str());

            const bool selected = w.Id == m_SelectedWidgetId;
            dl->AddRect(wMin, wMax,
                ColorU32FromHex(selected ? EditorColors::AccentOrange : EditorColors::Border),
                3.0f, ImDrawFlags_None, selected ? 1.8f : 1.0f);

            ImGui::PushID(static_cast<int>(w.Id));
            ImGui::SetCursorScreenPos(wMin);
            ImGui::InvisibleButton("##w", {std::max(8.0f, wMax.x - wMin.x), std::max(8.0f, wMax.y - wMin.y)});
            if (ImGui::IsItemClicked())
                m_SelectedWidgetId = w.Id;
            if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
            {
                w.Position.x += ImGui::GetIO().MouseDelta.x / scale;
                w.Position.y += ImGui::GetIO().MouseDelta.y / scale;
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::SameLine();

        // Right: Selected widget properties.
        ImGui::BeginChild("##ui_props", ImVec2(0.0f, 0.0f), true);
        if (UI::UIWidget* w = m_Canvas.FindWidget(m_SelectedWidgetId))
        {
            ImGui::Text("%s", UI::GetUIWidgetTypeName(w->Type));
            ImGui::Checkbox("Visible", &w->Visible);
            ImGui::DragFloat2("Pos", &w->Position.x, 1.0f);
            ImGui::DragFloat2("Size", &w->Size.x, 1.0f, 4.0f, 2000.0f);
            ImGui::ColorEdit4("Color", &w->Color.x, ImGuiColorEditFlags_NoInputs);
            if (w->Type == UI::UIWidgetType::Text || w->Type == UI::UIWidgetType::Button)
            {
                char textBuf[128]{};
                std::copy_n(w->Text.data(), std::min(w->Text.size(), sizeof(textBuf) - 1), textBuf);
                if (ImGui::InputText("Text", textBuf, sizeof(textBuf)))
                    w->Text = textBuf;
            }
            if (w->Type == UI::UIWidgetType::Slider || w->Type == UI::UIWidgetType::ProgressBar)
                ImGui::SliderFloat("Value", &w->Value, 0.0f, 1.0f);
            if (ImGui::Button("Delete Widget"))
            {
                m_Canvas.RemoveWidget(w->Id);
                m_SelectedWidgetId = 0;
            }
        }
        else
        {
            ImGui::TextDisabled("Select a widget.");
        }
        ImGui::EndChild();
        ImGui::End();
    }
}
