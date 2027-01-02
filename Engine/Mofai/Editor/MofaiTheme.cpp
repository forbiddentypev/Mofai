#include "MofaiTheme.h"
#include "EditorTheme.h"

#include <imgui.h>

namespace Mofai::Editor
{
    void ApplyMofaiTheme() noexcept
    {
        ImGuiStyle& style = ImGui::GetStyle();
        ImVec4* colors = style.Colors;

        const ImVec4 bgBase = ColorFromHex(EditorColors::BackgroundBase);
        const ImVec4 panelBg = ColorFromHex(EditorColors::PanelBackground);
        const ImVec4 elevated = ColorFromHex(EditorColors::ElevatedSurface);
        const ImVec4 hover = ColorFromHex(EditorColors::HoverSurface);
        const ImVec4 active = ColorFromHex(EditorColors::ActiveSurface);
        const ImVec4 border = ColorFromHex(EditorColors::Border);
        const ImVec4 textPrimary = ColorFromHex(EditorColors::TextPrimary);
        const ImVec4 textMuted = ColorFromHex(EditorColors::TextMuted);
        const ImVec4 orange = ColorFromHex(EditorColors::AccentOrange);
        const ImVec4 orangeHover = ColorFromHex(EditorColors::AccentOrangeHover);
        const ImVec4 orangeActive = ColorFromHex(EditorColors::AccentOrangeActive);
        const ImVec4 orangeTint = ColorFromHex(EditorColors::AccentTint);

        colors[ImGuiCol_Text] = textPrimary;
        colors[ImGuiCol_TextDisabled] = textMuted;
        colors[ImGuiCol_WindowBg] = panelBg;
        colors[ImGuiCol_ChildBg] = panelBg;
        colors[ImGuiCol_PopupBg] = ColorFromHex(EditorColors::ElevatedSurface, 0.98f);
        colors[ImGuiCol_Border] = border;
        colors[ImGuiCol_BorderShadow] = ColorFromHex(EditorColors::BackgroundBase, 0.45f);
        colors[ImGuiCol_FrameBg] = elevated;
        colors[ImGuiCol_FrameBgHovered] = hover;
        colors[ImGuiCol_FrameBgActive] = active;
        colors[ImGuiCol_TitleBg] = bgBase;
        colors[ImGuiCol_TitleBgActive] = bgBase;
        colors[ImGuiCol_TitleBgCollapsed] = ColorFromHex(EditorColors::BackgroundBase, 0.85f);
        colors[ImGuiCol_MenuBarBg] = bgBase;
        colors[ImGuiCol_ScrollbarBg] = ColorFromHex(EditorColors::BackgroundBase, 0.70f);
        colors[ImGuiCol_ScrollbarGrab] = ColorFromHex(EditorColors::BorderStrong);
        colors[ImGuiCol_ScrollbarGrabHovered] = orange;
        colors[ImGuiCol_ScrollbarGrabActive] = orangeActive;
        colors[ImGuiCol_CheckMark] = orange;
        colors[ImGuiCol_CheckboxSelectedBg] = orangeActive;
        colors[ImGuiCol_SliderGrab] = orange;
        colors[ImGuiCol_SliderGrabActive] = orangeHover;
        colors[ImGuiCol_Button] = elevated;
        colors[ImGuiCol_ButtonHovered] = hover;
        colors[ImGuiCol_ButtonActive] = orangeActive;
        colors[ImGuiCol_Header] = orangeTint;
        colors[ImGuiCol_HeaderHovered] = ColorFromHex(EditorColors::AccentOrange, 0.34f);
        colors[ImGuiCol_HeaderActive] = ColorFromHex(EditorColors::AccentOrange, 0.50f);
        colors[ImGuiCol_Separator] = border;
        colors[ImGuiCol_SeparatorHovered] = orange;
        colors[ImGuiCol_SeparatorActive] = orangeHover;
        colors[ImGuiCol_ResizeGrip] = ColorFromHex(EditorColors::AccentOrange, 0.16f);
        colors[ImGuiCol_ResizeGripHovered] = ColorFromHex(EditorColors::AccentOrange, 0.60f);
        colors[ImGuiCol_ResizeGripActive] = orangeHover;
        colors[ImGuiCol_InputTextCursor] = orangeHover;
        colors[ImGuiCol_Tab] = bgBase;
        colors[ImGuiCol_TabHovered] = hover;
        colors[ImGuiCol_TabSelected] = panelBg;
        colors[ImGuiCol_TabSelectedOverline] = orange;
        colors[ImGuiCol_TabDimmed] = bgBase;
        colors[ImGuiCol_TabDimmedSelected] = panelBg;
        colors[ImGuiCol_TabDimmedSelectedOverline] = ColorFromHex(EditorColors::BorderStrong);
        colors[ImGuiCol_DockingPreview] = ColorFromHex(EditorColors::AccentOrange, 0.45f);
        colors[ImGuiCol_DockingEmptyBg] = bgBase;
        colors[ImGuiCol_PlotLines] = ColorFromHex(EditorColors::Info);
        colors[ImGuiCol_PlotLinesHovered] = orangeHover;
        colors[ImGuiCol_PlotHistogram] = orange;
        colors[ImGuiCol_PlotHistogramHovered] = orangeHover;
        colors[ImGuiCol_TableHeaderBg] = elevated;
        colors[ImGuiCol_TableBorderStrong] = border;
        colors[ImGuiCol_TableBorderLight] = ColorFromHex(EditorColors::Border, 0.5f);
        colors[ImGuiCol_TableRowBg] = ColorFromHex(EditorColors::PanelBackground, 0.4f);
        colors[ImGuiCol_TableRowBgAlt] = ColorFromHex(EditorColors::ElevatedSurface, 0.3f);
        colors[ImGuiCol_TextLink] = orangeHover;
        colors[ImGuiCol_TextSelectedBg] = ColorFromHex(EditorColors::AccentOrange, 0.30f);
        colors[ImGuiCol_TreeLines] = border;
        colors[ImGuiCol_DragDropTarget] = orangeHover;
        colors[ImGuiCol_DragDropTargetBg] = ColorFromHex(EditorColors::AccentOrange, 0.16f);
        colors[ImGuiCol_UnsavedMarker] = ColorFromHex(EditorColors::Warning);
        colors[ImGuiCol_NavCursor] = orange;
        colors[ImGuiCol_NavWindowingHighlight] = ColorFromHex(EditorColors::TextPrimary, 0.72f);
        colors[ImGuiCol_NavWindowingDimBg] = ColorFromHex(EditorColors::BackgroundBase, 0.30f);
        colors[ImGuiCol_ModalWindowDimBg] = ColorFromHex(EditorColors::BackgroundBase, 0.65f);

        style.WindowPadding = ImVec2(7.0f, 6.0f);
        style.WindowRounding = EditorMetrics::PanelRounding;
        style.WindowBorderSize = EditorMetrics::BorderSize;
        style.ChildRounding = EditorMetrics::PanelRounding;
        style.ChildBorderSize = EditorMetrics::BorderSize;
        style.PopupRounding = 6.0f;
        style.PopupBorderSize = EditorMetrics::BorderSize;
        style.FramePadding = ImVec2(7.0f, 4.0f);
        style.FrameRounding = EditorMetrics::FrameRounding;
        style.FrameBorderSize = 0.0f;
        style.ItemSpacing = ImVec2(6.0f, 4.0f);
        style.ItemInnerSpacing = ImVec2(5.0f, 3.0f);
        style.CellPadding = ImVec2(5.0f, 3.0f);
        style.IndentSpacing = 12.0f;
        style.ScrollbarSize = 10.0f;
        style.ScrollbarRounding = 5.0f;
        style.GrabMinSize = 8.0f;
        style.GrabRounding = 4.0f;
        style.TabRounding = 5.0f;
        style.TabBorderSize = 0.0f;
        style.TabBarBorderSize = 1.0f;
        style.TabBarOverlineSize = 2.0f;
        style.DockingSeparatorSize = 2.0f;
        style.MenuItemRounding = 4.0f;
        style.SelectableRounding = 4.0f;
        style.SeparatorSize = 1.0f;
    }
}
