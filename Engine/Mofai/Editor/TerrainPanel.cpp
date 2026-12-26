#include "TerrainPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <algorithm>
#include <filesystem>

namespace Mofai::Editor
{
    void TerrainPanel::Render(PanelContext& context)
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

        if (m_Terrain.GetWidth() == 0)
            (void)m_Terrain.Resize(32, 32, 1.0f);

        const auto modeButton = [&](const char* label, BrushMode mode) {
            const bool active = m_BrushMode == mode;
            if (active)
                ImGui::PushStyleColor(ImGuiCol_Button, ColorFromHex(EditorColors::AccentTint));
            if (ImGui::SmallButton(label))
                m_BrushMode = mode;
            if (active)
                ImGui::PopStyleColor();
        };
        modeButton("Raise", BrushMode::Raise);
        ImGui::SameLine();
        modeButton("Lower", BrushMode::Lower);
        ImGui::SameLine();
        modeButton("Smooth", BrushMode::Smooth);
        ImGui::SameLine();
        modeButton("Flatten", BrushMode::Flatten);
        ImGui::SameLine(0.0f, 10.0f);
        int radius = static_cast<int>(m_Radius);
        ImGui::SetNextItemWidth(70.0f);
        if (ImGui::SliderInt("Radius", &radius, 0, 8))
            m_Radius = static_cast<unsigned>(radius);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(70.0f);
        ImGui::DragFloat("Strength", &m_Strength, 0.01f, 0.01f, 3.0f, "%.2f");
        if (m_BrushMode == BrushMode::Flatten)
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(65.0f);
            ImGui::DragFloat("Target", &m_FlattenHeight, 0.05f, -10.0f, 10.0f, "%.2f");
        }

        const unsigned w = m_Terrain.GetWidth();
        const unsigned h = m_Terrain.GetHeight();
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float canvasSize = std::max(80.0f, std::min(avail.x * 0.62f, avail.y - 34.0f));
        const float cell = std::max(2.0f, canvasSize / static_cast<float>(std::max(w, h)));
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 size{cell * static_cast<float>(w), cell * static_cast<float>(h)};

        ImGui::InvisibleButton("terrain_heightfield", size, ImGuiButtonFlags_MouseButtonLeft);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        float minH = 0.0f;
        float maxH = 0.0f;
        for (unsigned z = 0; z < h; ++z)
        {
            for (unsigned x = 0; x < w; ++x)
            {
                const float val = m_Terrain.Get(x, z);
                minH = std::min(minH, val);
                maxH = std::max(maxH, val);
                const int shade = std::clamp(static_cast<int>(70.0f + val * 30.0f), 22, 235);
                const int warm = std::clamp(static_cast<int>(35.0f + val * 18.0f), 18, 175);
                draw->AddRectFilled(
                    {origin.x + x * cell, origin.y + z * cell},
                    {origin.x + (x + 1) * cell - 1.0f, origin.y + (z + 1) * cell - 1.0f},
                    IM_COL32(warm, shade, 55, 255));
            }
        }
        draw->AddRect(origin, {origin.x + size.x, origin.y + size.y},
            ColorU32FromHex(EditorColors::BorderStrong));

        if (ImGui::IsItemHovered() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            const ImVec2 p = ImGui::GetMousePos();
            const unsigned cx = std::min(w - 1, static_cast<unsigned>((p.x - origin.x) / cell));
            const unsigned cz = std::min(h - 1, static_cast<unsigned>((p.y - origin.y) / cell));
            if (m_BrushMode == BrushMode::Raise)
                m_Terrain.ApplyBrush(cx, cz, m_Radius, m_Strength * 0.2f);
            else if (m_BrushMode == BrushMode::Lower)
                m_Terrain.ApplyBrush(cx, cz, m_Radius, -m_Strength * 0.2f);
            else if (m_BrushMode == BrushMode::Flatten)
            {
                const float cur = m_Terrain.Get(cx, cz);
                m_Terrain.ApplyBrush(cx, cz, m_Radius, (m_FlattenHeight - cur) * std::clamp(m_Strength, 0.05f, 1.0f));
            }
            else if (m_BrushMode == BrushMode::Smooth)
            {
                const float avg = (m_Terrain.Get(cx > 0 ? cx - 1 : cx, cz) +
                                   m_Terrain.Get(cx + 1 < w ? cx + 1 : cx, cz) +
                                   m_Terrain.Get(cx, cz > 0 ? cz - 1 : cz) +
                                   m_Terrain.Get(cx, cz + 1 < h ? cz + 1 : cz)) * 0.25f;
                m_Terrain.ApplyBrush(cx, cz, m_Radius, (avg - m_Terrain.Get(cx, cz)) * 0.4f);
            }
        }

        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("Size: %u x %u", w, h);
        ImGui::Text("Range: %.2f .. %.2f", minH, maxH);
        ImGui::SetNextItemWidth(90.0f);
        ImGui::SliderInt("Res", &m_GridResolution, 16, 64);
        if (ImGui::Button("Reset / Resize", ImVec2(120.0f, 0.0f)))
            (void)m_Terrain.Resize(static_cast<unsigned>(m_GridResolution),
                static_cast<unsigned>(m_GridResolution), 1.0f);

        if (context.Owner && context.Owner->HasActiveProject())
        {
            const auto dir = context.Owner->GetProjectRoot() / context.Owner->GetProjectLocations().Terrain;
            if (ImGui::Button("Save Heightfield", ImVec2(120.0f, 0.0f)))
            {
                std::error_code ec;
                std::filesystem::create_directories(dir, ec);
                std::string error;
                if (ec || !m_Terrain.Save(dir / "Terrain.artterrain", &error))
                    context.Owner->AddConsoleMessage(ec ? ec.message() : error);
                else
                    context.Owner->AddConsoleMessage("Terrain heightfield saved.");
            }
            if (ImGui::Button("Load Heightfield", ImVec2(120.0f, 0.0f)))
            {
                std::string error;
                if (!m_Terrain.Load(dir / "Terrain.artterrain", &error))
                    context.Owner->AddConsoleMessage(error);
                else
                    context.Owner->AddConsoleMessage("Terrain heightfield loaded.");
            }
            if (ImGui::Button("Export OBJ", ImVec2(120.0f, 0.0f)))
            {
                std::error_code ec;
                std::filesystem::create_directories(dir, ec);
                std::string error;
                if (ec || !m_Terrain.ExportObj(dir / "Terrain.obj", &error))
                    context.Owner->AddConsoleMessage(ec ? ec.message() : error);
                else
                    context.Owner->AddConsoleMessage("Terrain exported to Terrain.obj.");
            }
        }
        ImGui::EndGroup();
        ImGui::End();
    }
}
