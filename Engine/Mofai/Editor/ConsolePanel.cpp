#include "ConsolePanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace Mofai::Editor
{
    namespace
    {
        std::string ToLowerAscii(std::string_view text)
        {
            std::string out;
            out.reserve(text.size());
            for (const char ch : text)
                out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
            return out;
        }

        enum class LogSeverity
        {
            Info,
            Warning,
            Error
        };

        LogSeverity ClassifyMessage(std::string_view message)
        {
            const std::string lower = ToLowerAscii(message);
            if (lower.find("error") != std::string::npos ||
                lower.find("failed") != std::string::npos ||
                lower.find("fatal") != std::string::npos)
                return LogSeverity::Error;
            if (lower.find("warn") != std::string::npos)
                return LogSeverity::Warning;
            return LogSeverity::Info;
        }
    }

    void ConsolePanel::Render(PanelContext& context)
    {
        if (!IsOpen())
            return;
        ApplyPanelRedock(*this);
        if (!ImGui::Begin(GetName()))
        {
            ImGui::End();
            return;
        }

        if (ImGui::SmallButton("Clear") && context.ConsoleMessages)
            context.ConsoleMessages->clear();
        ImGui::SameLine(0.0f, 8.0f);
        ImGui::Checkbox("Info", &m_ShowInfo);
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::Checkbox("Warnings", &m_ShowWarnings);
        ImGui::SameLine(0.0f, 6.0f);
        ImGui::Checkbox("Errors", &m_ShowErrors);
        ImGui::SameLine(0.0f, 10.0f);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##ConsoleFilter", "Search logs...", m_Filter, sizeof(m_Filter));
        ImGui::Separator();

        if (context.BuildDiagnostics && !context.BuildDiagnostics->empty())
        {
            if (ImGui::CollapsingHeader("Build Diagnostics", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::BeginChild("DiagnosticsList", ImVec2(0.0f, 110.0f), ImGuiChildFlags_Borders);
                for (std::size_t i = 0; i < context.BuildDiagnostics->size(); ++i)
                {
                    const Scripting::BuildDiagnostic& diag = (*context.BuildDiagnostics)[i];
                    const bool isError = diag.Severity.find("error") != std::string::npos;
                    const ImVec4 color = ColorFromHex(isError ? EditorColors::Error : EditorColors::Warning);
                    const std::string label = "[" + diag.Severity + "] " + diag.File + ":" +
                        std::to_string(diag.Line) + ":" + std::to_string(diag.Column) + " - " + diag.Message;
                    ImGui::PushID(static_cast<int>(i));
                    ImGui::PushStyleColor(ImGuiCol_Text, color);
                    if (ImGui::Selectable(label.c_str()) && context.Owner && !diag.File.empty())
                    {
                        std::string error;
                        if (!context.Owner->OpenSourceAtLocation(
                                diag.File, diag.Line, diag.Column, &error) &&
                            context.ConsoleMessages && !error.empty())
                        {
                            context.ConsoleMessages->push_back(error);
                        }
                    }
                    ImGui::PopStyleColor();
                    ImGui::PopID();
                }
                ImGui::EndChild();
            }
        }

        const std::string loweredFilter = ToLowerAscii(m_Filter);
        ImGui::BeginChild("ConsoleOutput", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        if (context.ConsoleMessages)
        {
            for (const std::string& message : *context.ConsoleMessages)
            {
                const LogSeverity severity = ClassifyMessage(message);
                if (severity == LogSeverity::Info && !m_ShowInfo) continue;
                if (severity == LogSeverity::Warning && !m_ShowWarnings) continue;
                if (severity == LogSeverity::Error && !m_ShowErrors) continue;
                if (!loweredFilter.empty() && ToLowerAscii(message).find(loweredFilter) == std::string::npos)
                    continue;
                const ImVec4 color = severity == LogSeverity::Error
                    ? ColorFromHex(EditorColors::Error)
                    : (severity == LogSeverity::Warning
                        ? ColorFromHex(EditorColors::Warning)
                        : ColorFromHex(EditorColors::TextSecondary));
                ImGui::PushStyleColor(ImGuiCol_Text, color);
                ImGui::TextUnformatted(message.c_str());
                ImGui::PopStyleColor();
            }
        }
        ImGui::EndChild();
        ImGui::End();
    }
}
