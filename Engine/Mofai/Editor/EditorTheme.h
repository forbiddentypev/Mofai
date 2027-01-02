#pragma once

#include <imgui.h>
#include <algorithm>

namespace Mofai::Editor
{
    struct EditorColors
    {
        // Exact dark slate-obsidian palette matching Agent/NewEditor.webp.
        static constexpr unsigned int BackgroundBase = 0x111317;
        static constexpr unsigned int PanelBackground = 0x181A20;
        static constexpr unsigned int ElevatedSurface = 0x1F222A;
        static constexpr unsigned int HoverSurface = 0x282C36;
        static constexpr unsigned int ActiveSurface = 0x303542;
        static constexpr unsigned int Border = 0x2B2F3A;
        static constexpr unsigned int BorderStrong = 0x3B404E;

        static constexpr unsigned int TextPrimary = 0xECEEF2;
        static constexpr unsigned int TextSecondary = 0xB4BAC6;
        static constexpr unsigned int TextMuted = 0x7E8594;

        // Mofai Orange accent family.
        static constexpr unsigned int AccentOrange = 0xF2821E;
        static constexpr unsigned int AccentOrangeHover = 0xFF9A3C;
        static constexpr unsigned int AccentOrangeActive = 0xD96E12;
        static constexpr unsigned int AccentTint = 0x452A14;

        // Semantic / axis / timeline clip colors.
        static constexpr unsigned int AxisX = 0xE05252;
        static constexpr unsigned int AxisY = 0x4CC36B;
        static constexpr unsigned int AxisZ = 0x3B82F6;

        static constexpr unsigned int Success = 0x4CC36B;
        static constexpr unsigned int Warning = 0xF0B43C;
        static constexpr unsigned int Error = 0xE05252;
        static constexpr unsigned int Info = 0x5B9BD5;

        static constexpr unsigned int TrackCamera = 0x3B6EA5;
        static constexpr unsigned int TrackObject = 0x3B8A5A;
        static constexpr unsigned int TrackAudio = 0x7B4CA6;
        static constexpr unsigned int TrackAnimation = 0xB07A33;
    };

    struct EditorMetrics
    {
        static constexpr float TopBarHeight = 44.0f;
        static constexpr float MenuBarHeight = 36.0f;
        static constexpr float ToolbarHeight = 38.0f;
        static constexpr float SceneTabHeight = 32.0f;
        static constexpr float BottomTabBarHeight = 30.0f;
        static constexpr float StatusBarHeight = 24.0f;
        static constexpr float ToolbarIconSize = 26.0f;
        static constexpr float PanelHeaderIconSize = 14.0f;
        static constexpr float PanelRounding = 6.0f;
        static constexpr float FrameRounding = 5.0f;
        static constexpr float BorderSize = 1.0f;
    };

    [[nodiscard]] inline float ComputeEditorDockHeight(float availableHeight) noexcept
    {
        const float chrome =
            EditorMetrics::BottomTabBarHeight + EditorMetrics::StatusBarHeight;
        return std::max(1.0f, availableHeight - chrome);
    }

    enum class UiIcon
    {
        LogoM,
        Cursor,
        Translate,
        Rotate,
        Scale,
        Pivot,
        Snap,
        Grid,
        Camera,
        Physics,
        Play,
        Pause,
        Stop,
        Save,
        Export,
        Production,
        Search,
        Eye,
        EyeOff,
        Lock,
        Cube,
        Light,
        Sky,
        Folder,
        FolderOpen,
        Hierarchy,
        Inspector,
        AssetBrowser,
        Console,
        Material,
        Terrain,
        Animator,
        UI,
        Particles,
        Audio,
        Cinematics,
        Record,
        SkipStart,
        StepBack,
        Plus,
        Close,
        Settings,
        Mode2D,
        Code,
        Globe,
        Gizmo,
        Maximize,
        Reset,
        Target,
        Warning,
        Error
    };

    [[nodiscard]] ImVec4 ColorFromHex(unsigned int hex, float alpha = 1.0f) noexcept;
    [[nodiscard]] ImU32 ColorU32FromHex(unsigned int hex, float alpha = 1.0f) noexcept;

    // Draws a crisp vector icon centered inside [min, max] using ImGui's draw list.
    void DrawUiIcon(
        ImDrawList* drawList,
        UiIcon icon,
        ImVec2 min,
        ImVec2 max,
        ImU32 color) noexcept;

    // Convenience helper for inline icon buttons in toolbars and panel headers.
    [[nodiscard]] bool IconButton(
        const char* id,
        UiIcon icon,
        ImVec2 size,
        bool active = false,
        const char* tooltip = nullptr,
        ImU32 iconColor = 0);

    // Draws an inline icon + label tab/header decoration at the current cursor position.
    void DrawInlineIcon(UiIcon icon, float size, ImU32 color);

    // Draws a compact toolbar/tab button with crisp vector icon, label, optional dropdown chevron,
    // and consistent Mofai orange active styling.
    [[nodiscard]] bool IconLabelButton(
        const char* id,
        UiIcon icon,
        const char* label,
        bool active = false,
        bool showDropdown = false,
        bool accentFill = false,
        float height = 24.0f,
        const char* tooltip = nullptr,
        ImU32 iconColor = 0);
}
