#include "EditorTheme.h"

#include <algorithm>
#include <cmath>

namespace Mofai::Editor
{
    ImVec4 ColorFromHex(unsigned int hex, float alpha) noexcept
    {
        constexpr float ByteToFloat = 1.0f / 255.0f;
        return {
            static_cast<float>((hex >> 16) & 0xFF) * ByteToFloat,
            static_cast<float>((hex >> 8) & 0xFF) * ByteToFloat,
            static_cast<float>(hex & 0xFF) * ByteToFloat,
            alpha
        };
    }

    ImU32 ColorU32FromHex(unsigned int hex, float alpha) noexcept
    {
        return ImGui::ColorConvertFloat4ToU32(ColorFromHex(hex, alpha));
    }

    void DrawUiIcon(
        ImDrawList* dl,
        UiIcon icon,
        ImVec2 min,
        ImVec2 max,
        ImU32 color) noexcept
    {
        if (!dl)
            return;
        const float w = max.x - min.x;
        const float h = max.y - min.y;
        const float s = std::min(w, h);
        const ImVec2 c{(min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f};
        const float r = s * 0.40f;
        const float t = std::max(1.2f, s * 0.095f);

        auto p = [&](float nx, float ny) -> ImVec2 {
            return {c.x + nx * s, c.y + ny * s};
        };

        switch (icon)
        {
            case UiIcon::LogoM:
            {
                const ImVec2 pts[5] = {p(-0.42f, 0.36f), p(-0.42f, -0.34f), p(0.0f, 0.12f), p(0.42f, -0.34f), p(0.42f, 0.36f)};
                dl->AddPolyline(pts, 5, color, ImDrawFlags_None, std::max(2.0f, s * 0.19f));
                break;
            }
            case UiIcon::Translate:
            {
                dl->AddLine(p(-0.36f, 0.0f), p(0.36f, 0.0f), color, t);
                dl->AddLine(p(0.0f, -0.36f), p(0.0f, 0.36f), color, t);
                dl->AddTriangleFilled(p(0.0f, -0.44f), p(-0.12f, -0.26f), p(0.12f, -0.26f), color);
                dl->AddTriangleFilled(p(0.0f, 0.44f), p(-0.12f, 0.26f), p(0.12f, 0.26f), color);
                dl->AddTriangleFilled(p(-0.44f, 0.0f), p(-0.26f, -0.12f), p(-0.26f, 0.12f), color);
                dl->AddTriangleFilled(p(0.44f, 0.0f), p(0.26f, -0.12f), p(0.26f, 0.12f), color);
                break;
            }
            case UiIcon::Rotate:
            {
                dl->PathArcTo(c, r * 0.90f, 0.55f, 5.25f, 20);
                dl->PathStroke(color, ImDrawFlags_None, t);
                dl->AddTriangleFilled(p(0.34f, -0.06f), p(0.12f, -0.26f), p(0.42f, -0.28f), color);
                break;
            }
            case UiIcon::Scale:
            {
                dl->AddRect(p(-0.34f, -0.34f), p(0.34f, 0.34f), color, 1.0f, ImDrawFlags_None, t);
                dl->AddRectFilled(p(0.08f, -0.34f), p(0.36f, -0.08f), color, 1.0f);
                dl->AddLine(p(-0.14f, 0.14f), p(0.16f, -0.16f), color, t);
                break;
            }
            case UiIcon::Pivot:
            {
                dl->AddCircle(c, r * 0.60f, color, 16, t);
                dl->AddCircleFilled(c, r * 0.22f, color);
                dl->AddLine(p(0.0f, -0.44f), p(0.0f, -0.24f), color, t);
                dl->AddLine(p(0.0f, 0.24f), p(0.0f, 0.44f), color, t);
                break;
            }
            case UiIcon::Snap:
            {
                dl->PathArcTo(p(0.0f, 0.04f), r * 0.66f, 3.14159f, 6.28318f, 14);
                dl->PathStroke(color, ImDrawFlags_None, t * 1.4f);
                dl->AddLine(p(-0.27f, 0.04f), p(-0.27f, 0.32f), color, t * 1.4f);
                dl->AddLine(p(0.27f, 0.04f), p(0.27f, 0.32f), color, t * 1.4f);
                break;
            }
            case UiIcon::Grid:
            {
                for (int i = -1; i <= 1; ++i)
                {
                    const float offset = static_cast<float>(i) * 0.28f;
                    dl->AddLine(p(offset, -0.34f), p(offset, 0.34f), color, t * 0.9f);
                    dl->AddLine(p(-0.34f, offset), p(0.34f, offset), color, t * 0.9f);
                }
                break;
            }
            case UiIcon::Camera:
            {
                dl->AddRect(p(-0.38f, -0.22f), p(0.14f, 0.22f), color, 1.5f, ImDrawFlags_None, t);
                dl->AddTriangle(p(0.14f, 0.0f), p(0.40f, -0.20f), p(0.40f, 0.20f), color, t);
                break;
            }
            case UiIcon::Physics:
            {
                dl->AddCircle(c, r * 0.85f, color, 16, t);
                dl->AddLine(p(-0.32f, 0.0f), p(0.32f, 0.0f), color, t * 0.8f);
                dl->AddLine(p(0.0f, -0.32f), p(0.0f, 0.32f), color, t * 0.8f);
                break;
            }
            case UiIcon::Play:
                dl->AddTriangleFilled(p(-0.24f, -0.34f), p(-0.24f, 0.34f), p(0.36f, 0.0f), color);
                break;
            case UiIcon::Pause:
                dl->AddRectFilled(p(-0.28f, -0.32f), p(-0.07f, 0.32f), color, 1.0f);
                dl->AddRectFilled(p(0.07f, -0.32f), p(0.28f, 0.32f), color, 1.0f);
                break;
            case UiIcon::Stop:
                dl->AddRectFilled(p(-0.28f, -0.28f), p(0.28f, 0.28f), color, 1.5f);
                break;
            case UiIcon::Save:
            {
                dl->AddRect(p(-0.34f, -0.34f), p(0.34f, 0.34f), color, 1.5f, ImDrawFlags_None, t);
                dl->AddRectFilled(p(-0.18f, -0.34f), p(0.16f, -0.10f), color, 0.5f);
                dl->AddRect(p(-0.18f, 0.06f), p(0.18f, 0.34f), color, 0.5f, ImDrawFlags_None, t * 0.8f);
                break;
            }
            case UiIcon::Export:
            {
                dl->AddRect(p(-0.34f, -0.02f), p(0.34f, 0.34f), color, 1.5f, ImDrawFlags_None, t);
                dl->AddLine(p(0.0f, 0.14f), p(0.0f, -0.34f), color, t);
                dl->AddTriangleFilled(p(0.0f, -0.40f), p(-0.17f, -0.18f), p(0.17f, -0.18f), color);
                break;
            }
            case UiIcon::Production:
            {
                const ImVec2 nose = p(0.32f, -0.34f);
                const ImVec2 wingL = p(-0.22f, -0.02f);
                const ImVec2 wingR = p(0.04f, 0.22f);
                dl->AddTriangleFilled(nose, wingL, wingR, color);
                dl->AddTriangleFilled(p(-0.14f, 0.14f), p(-0.34f, 0.34f), p(-0.04f, 0.24f), color);
                break;
            }
            case UiIcon::Search:
            {
                dl->AddCircle(p(-0.08f, -0.08f), r * 0.62f, color, 16, t);
                dl->AddLine(p(0.12f, 0.12f), p(0.36f, 0.36f), color, t * 1.2f);
                break;
            }
            case UiIcon::Eye:
            {
                dl->PathArcTo(p(0.0f, 0.22f), s * 0.44f, 3.85f, 5.57f, 12);
                dl->PathStroke(color, ImDrawFlags_None, t);
                dl->PathArcTo(p(0.0f, -0.22f), s * 0.44f, 0.71f, 2.43f, 12);
                dl->PathStroke(color, ImDrawFlags_None, t);
                dl->AddCircleFilled(c, s * 0.11f, color);
                break;
            }
            case UiIcon::EyeOff:
            {
                dl->AddLine(p(-0.32f, -0.28f), p(0.32f, 0.28f), color, t);
                dl->AddCircle(c, s * 0.11f, color, 10, t * 0.9f);
                break;
            }
            case UiIcon::Lock:
            {
                dl->AddRectFilled(p(-0.28f, -0.02f), p(0.28f, 0.34f), color, 1.5f);
                dl->PathArcTo(p(0.0f, -0.04f), s * 0.18f, 3.14159f, 6.28318f, 12);
                dl->PathStroke(color, ImDrawFlags_None, t);
                break;
            }
            case UiIcon::Cube:
            case UiIcon::Hierarchy:
            {
                const ImVec2 top[4] = {p(0.0f, -0.38f), p(0.34f, -0.18f), p(0.0f, 0.02f), p(-0.34f, -0.18f)};
                dl->AddQuad(top[0], top[1], top[2], top[3], color, t);
                dl->AddLine(p(-0.34f, -0.18f), p(-0.34f, 0.18f), color, t);
                dl->AddLine(p(0.34f, -0.18f), p(0.34f, 0.18f), color, t);
                dl->AddLine(p(0.0f, 0.02f), p(0.0f, 0.38f), color, t);
                dl->AddLine(p(-0.34f, 0.18f), p(0.0f, 0.38f), color, t);
                dl->AddLine(p(0.34f, 0.18f), p(0.0f, 0.38f), color, t);
                break;
            }
            case UiIcon::Light:
            {
                dl->AddCircle(c, s * 0.18f, color, 12, t);
                for (int i = 0; i < 8; ++i)
                {
                    const float a = static_cast<float>(i) * 0.785398f;
                    dl->AddLine(
                        {c.x + std::cos(a) * s * 0.27f, c.y + std::sin(a) * s * 0.27f},
                        {c.x + std::cos(a) * s * 0.40f, c.y + std::sin(a) * s * 0.40f},
                        color, t * 0.9f);
                }
                break;
            }
            case UiIcon::Sky:
            {
                dl->AddCircleFilled(p(-0.14f, 0.06f), s * 0.18f, color);
                dl->AddCircleFilled(p(0.08f, -0.02f), s * 0.20f, color);
                dl->AddCircleFilled(p(0.24f, 0.10f), s * 0.14f, color);
                break;
            }
            case UiIcon::Folder:
            case UiIcon::FolderOpen:
            case UiIcon::AssetBrowser:
            {
                dl->AddRectFilled(p(-0.38f, -0.26f), p(-0.04f, -0.08f), color, 1.0f);
                dl->AddRect(p(-0.38f, -0.14f), p(0.38f, 0.28f), color, 1.5f, ImDrawFlags_None, t);
                if (icon == UiIcon::FolderOpen)
                    dl->AddRectFilled(p(-0.38f, -0.04f), p(0.38f, 0.28f), color, 1.5f);
                break;
            }
            case UiIcon::Inspector:
            {
                dl->AddCircle(c, r * 0.90f, color, 16, t);
                dl->AddCircleFilled(p(0.0f, -0.16f), s * 0.07f, color);
                dl->AddLine(p(0.0f, -0.02f), p(0.0f, 0.22f), color, t * 1.1f);
                break;
            }
            case UiIcon::Console:
            {
                dl->AddRect(p(-0.38f, -0.28f), p(0.38f, 0.28f), color, 1.5f, ImDrawFlags_None, t);
                dl->AddLine(p(-0.22f, -0.10f), p(-0.06f, 0.04f), color, t);
                dl->AddLine(p(-0.22f, 0.16f), p(-0.06f, 0.04f), color, t);
                dl->AddLine(p(0.02f, 0.14f), p(0.24f, 0.14f), color, t);
                break;
            }
            case UiIcon::Material:
                dl->AddCircleFilled(c, r * 0.85f, color, 20);
                break;
            case UiIcon::Terrain:
            {
                const ImVec2 pts[4] = {p(-0.38f, 0.28f), p(-0.12f, -0.22f), p(0.10f, 0.06f), p(0.38f, 0.28f)};
                dl->AddPolyline(pts, 4, color, ImDrawFlags_None, t);
                break;
            }
            case UiIcon::Animator:
            {
                dl->AddCircleFilled(p(0.0f, -0.26f), s * 0.10f, color);
                dl->AddLine(p(0.0f, -0.14f), p(0.0f, 0.12f), color, t);
                dl->AddLine(p(-0.24f, -0.04f), p(0.24f, -0.04f), color, t);
                dl->AddLine(p(0.0f, 0.12f), p(-0.18f, 0.36f), color, t);
                dl->AddLine(p(0.0f, 0.12f), p(0.18f, 0.36f), color, t);
                break;
            }
            case UiIcon::UI:
            {
                dl->AddRect(p(-0.36f, -0.28f), p(0.36f, 0.28f), color, 1.5f, ImDrawFlags_None, t);
                dl->AddLine(p(-0.36f, -0.10f), p(0.36f, -0.10f), color, t);
                dl->AddLine(p(-0.08f, -0.10f), p(-0.08f, 0.28f), color, t);
                break;
            }
            case UiIcon::Particles:
            {
                dl->AddCircleFilled(p(0.0f, -0.22f), s * 0.09f, color);
                dl->AddCircleFilled(p(-0.22f, 0.10f), s * 0.08f, color);
                dl->AddCircleFilled(p(0.22f, 0.04f), s * 0.07f, color);
                dl->AddCircleFilled(p(0.06f, 0.24f), s * 0.08f, color);
                break;
            }
            case UiIcon::Audio:
            {
                dl->AddLine(p(-0.18f, 0.18f), p(-0.18f, -0.22f), color, t);
                dl->AddLine(p(0.20f, 0.10f), p(0.20f, -0.30f), color, t);
                dl->AddLine(p(-0.18f, -0.22f), p(0.20f, -0.30f), color, t * 1.4f);
                dl->AddCircleFilled(p(-0.24f, 0.20f), s * 0.10f, color);
                dl->AddCircleFilled(p(0.14f, 0.12f), s * 0.10f, color);
                break;
            }
            case UiIcon::Cinematics:
            {
                dl->AddRect(p(-0.38f, -0.26f), p(0.38f, 0.28f), color, 1.5f, ImDrawFlags_None, t);
                dl->AddLine(p(-0.38f, -0.06f), p(0.38f, -0.06f), color, t);
                dl->AddLine(p(-0.18f, -0.26f), p(-0.08f, -0.06f), color, t);
                dl->AddLine(p(0.06f, -0.26f), p(0.16f, -0.06f), color, t);
                break;
            }
            case UiIcon::Record:
                dl->AddCircleFilled(c, r * 0.68f, color, 16);
                break;
            case UiIcon::SkipStart:
            {
                dl->AddRectFilled(p(-0.30f, -0.28f), p(-0.16f, 0.28f), color);
                dl->AddTriangleFilled(p(0.30f, -0.28f), p(0.30f, 0.28f), p(-0.12f, 0.0f), color);
                break;
            }
            case UiIcon::StepBack:
                dl->AddTriangleFilled(p(0.24f, -0.28f), p(0.24f, 0.28f), p(-0.24f, 0.0f), color);
                break;
            case UiIcon::Plus:
                dl->AddLine(p(-0.30f, 0.0f), p(0.30f, 0.0f), color, t * 1.2f);
                dl->AddLine(p(0.0f, -0.30f), p(0.0f, 0.30f), color, t * 1.2f);
                break;
            case UiIcon::Close:
                dl->AddLine(p(-0.26f, -0.26f), p(0.26f, 0.26f), color, t * 1.1f);
                dl->AddLine(p(-0.26f, 0.26f), p(0.26f, -0.26f), color, t * 1.1f);
                break;
            case UiIcon::Settings:
                dl->AddCircle(c, r * 0.72f, color, 16, t * 1.4f);
                dl->AddCircleFilled(c, r * 0.24f, color);
                break;
        }
    }

    bool IconButton(
        const char* id,
        UiIcon icon,
        ImVec2 size,
        bool active,
        const char* tooltip,
        ImU32 iconColor)
    {
        if (active)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ColorFromHex(EditorColors::AccentTint));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColorFromHex(EditorColors::AccentOrange, 0.38f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColorFromHex(EditorColors::AccentOrangeActive, 0.55f));
            ImGui::PushStyleColor(ImGuiCol_Border, ColorFromHex(EditorColors::AccentOrange));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
        }
        else
        {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColorFromHex(EditorColors::HoverSurface));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColorFromHex(EditorColors::ActiveSurface));
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        }

        const bool clicked = ImGui::Button(id, size);
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        const ImU32 color = iconColor != 0
            ? iconColor
            : ColorU32FromHex(active ? EditorColors::AccentOrange : EditorColors::TextSecondary);
        DrawUiIcon(
            ImGui::GetWindowDrawList(),
            icon,
            {min.x + 5.0f, min.y + 5.0f},
            {max.x - 5.0f, max.y - 5.0f},
            color);

        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
        if (tooltip && tooltip[0] != '\0')
            ImGui::SetItemTooltip("%s", tooltip);
        return clicked;
    }

    void DrawInlineIcon(UiIcon icon, float size, ImU32 color)
    {
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        ImGui::Dummy({size, size});
        DrawUiIcon(ImGui::GetWindowDrawList(), icon, pos, {pos.x + size, pos.y + size}, color);
    }
}
