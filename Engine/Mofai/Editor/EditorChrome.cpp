#include "Editor.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <array>
#include <cmath>
#include <string>

namespace Mofai::Editor
{
    void Editor::RenderBottomTabBar()
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ColorFromHex(EditorColors::BackgroundBase));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 0.0f));
        ImGui::BeginChild("##bottom_tool_tab_bar", ImVec2(0.0f, EditorMetrics::BottomTabBarHeight), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const ImVec2 barMin = ImGui::GetWindowPos();
        const ImVec2 barMax(barMin.x + ImGui::GetWindowSize().x, barMin.y + ImGui::GetWindowSize().y);
        drawList->AddLine(barMin, ImVec2(barMax.x, barMin.y), ColorU32FromHex(EditorColors::Border));
        drawList->AddLine(ImVec2(barMin.x, barMax.y - 1.0f), ImVec2(barMax.x, barMax.y - 1.0f),
            ColorU32FromHex(EditorColors::Border));

        ImGui::SetCursorPos(ImVec2(6.0f, 2.0f));
        struct BottomTabSpec
        {
            BottomToolTab Tab;
            UiIcon Icon;
            const char* Label;
            const char* Id;
            const char* Tooltip;
        };
        constexpr std::array<BottomTabSpec, 4> specs{{
            {BottomToolTab::Cinematic, UiIcon::Cinematics, "Cinematic", "##bt_cinematic", "Toggle Cinematic Timeline"},
            {BottomToolTab::Animator, UiIcon::Animator, "Animator", "##bt_animator", "Toggle Animator Workspace"},
            {BottomToolTab::Audio, UiIcon::Audio, "Audio", "##bt_audio", "Toggle Audio Mixer Workspace"},
            {BottomToolTab::Particles, UiIcon::Particles, "Particles", "##bt_particles", "Toggle Particles Workspace"}
        }};

        for (std::size_t index = 0; index < specs.size(); ++index)
        {
            if (index > 0)
                ImGui::SameLine(0.0f, 4.0f);
            const bool active = m_ActiveBottomTool == specs[index].Tab;
            if (IconLabelButton(specs[index].Id, specs[index].Icon, specs[index].Label,
                    active, false, false, 26.0f, specs[index].Tooltip))
                ToggleBottomTool(specs[index].Tab);
            if (active)
            {
                const ImVec2 activeMin = ImGui::GetItemRectMin();
                const ImVec2 activeMax = ImGui::GetItemRectMax();
                drawList->AddLine(ImVec2(activeMin.x + 2.0f, activeMax.y),
                    ImVec2(activeMax.x - 2.0f, activeMax.y),
                    ColorU32FromHex(EditorColors::AccentOrange), 2.0f);
            }
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void Editor::RenderStatusBar()
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ColorFromHex(EditorColors::BackgroundBase));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 0.0f));
        ImGui::BeginChild("##status_bar", ImVec2(0.0f, EditorMetrics::StatusBarHeight), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        const float midY = ImGui::GetWindowPos().y + EditorMetrics::StatusBarHeight * 0.5f;
        const std::string version(GetEngineVersionString());
        float fps = ImGui::GetIO().Framerate;
        if (fps <= 0.0f && m_LastDeltaSeconds > 1e-6f)
            fps = 1.0f / m_LastDeltaSeconds;
        const int fpsRounded = fps > 0.0f ? static_cast<int>(std::lround(fps)) : 0;
        const char* backend = (m_ActiveRenderer && m_ActiveRenderer->IsReady())
            ? "OpenGL 3.3"
            : "No Renderer";

        std::string leftText = "MOFAI ENGINE v" + version;
        if (HasActiveProject() && GetActiveProject())
            leftText += "  |  " + GetActiveProject()->GetSettings().Name;
        const std::string rightText =
            std::to_string(fpsRounded) + " FPS  |  " + backend + "  |  v" + version;

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const ImVec2 leftSize = ImGui::CalcTextSize(leftText.c_str());
        drawList->AddText(ImVec2(ImGui::GetWindowPos().x + 10.0f, midY - leftSize.y * 0.5f),
            ColorU32FromHex(EditorColors::TextMuted), leftText.c_str());

        const ImVec2 rightSize = ImGui::CalcTextSize(rightText.c_str());
        const float rightX = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - rightSize.x - 10.0f;
        if (rightX > ImGui::GetWindowPos().x + leftSize.x + 28.0f)
        {
            drawList->AddText(ImVec2(rightX, midY - rightSize.y * 0.5f),
                ColorU32FromHex(EditorColors::TextSecondary), rightText.c_str());
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
}
