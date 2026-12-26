#include "ProductionPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <filesystem>

namespace Mofai::Editor
{
    void ProductionPanel::Render(PanelContext& context)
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

        if (!context.Owner || !context.Owner->HasActiveProject())
        {
            ImGui::TextDisabled("Open a project to configure builds and export a distributable game bundle.");
            ImGui::End();
            return;
        }

        Editor& editor = *context.Owner;
        Project* project = context.ActiveProject;

        ImGui::TextColored(ColorFromHex(EditorColors::AccentOrange), "1. Project Build (Compilation)");
        ImGui::Separator();
        const bool building = editor.IsBuildInProgress();
        if (ImGui::Button(building ? "Building..." : "Build Project"))
        {
            if (!building)
                editor.TriggerProjectBuild();
        }
        ImGui::SameLine();
        if (ImGui::Button("Play Built Project"))
        {
            std::string error;
            if (!editor.PlayProject(&error) && !error.empty())
                editor.AddConsoleMessage("Play Built Project failed: " + error);
        }
        if (editor.HasBuildMetadata())
        {
            ImGui::TextDisabled("Last build: %s (%s)",
                editor.GetBuildMetadata().Executable.filename().string().c_str(),
                editor.IsProjectBuildOutdated() ? "outdated" : "up to date");
        }
        else
        {
            ImGui::TextDisabled("No built executable recorded yet.");
        }

        ImGui::Spacing();
        ImGui::TextColored(ColorFromHex(EditorColors::AccentOrange), "2. Game Export (Distributable Package)");
        ImGui::Separator();
        const char* targets[] = {"Linux-x64", "Windows-x64"};
        const char* configs[] = {"Debug", "Release", "RelWithDebInfo"};
        ImGui::Combo("Target Platform", &m_TargetIndex, targets, 2);
        ImGui::Combo("Configuration", &m_ConfigIndex, configs, 3);
        ImGui::InputText("Output Directory", m_OutputDir, sizeof(m_OutputDir));
        ImGui::Checkbox("Include Project Assets", &m_IncludeAssets);
        ImGui::SameLine();
        ImGui::Checkbox("Include .mofai Metadata", &m_IncludeMetadata);
        ImGui::SameLine();
        ImGui::Checkbox("Clean Output First", &m_CleanOutput);

        if (project)
        {
            const bool hasStartup = !project->GetSettings().StartupScene.empty();
            ImGui::TextColored(
                ColorFromHex(hasStartup ? EditorColors::Success : EditorColors::Warning),
                hasStartup ? "Startup Scene: %s" : "Warning: No Primary Scene set in Project Settings",
                hasStartup ? project->GetSettings().StartupScene.c_str() : "");
        }

        if (ImGui::Button("Export Game Bundle", ImVec2(180.0f, 30.0f)) && project)
        {
            ExportOptions options;
            std::filesystem::path outputPath{m_OutputDir};
            if (outputPath.is_relative())
                outputPath = project->GetRoot() / outputPath;
            options.OutputDirectory = outputPath;
            options.BuiltExecutable = editor.GetLastBuiltExecutable();
            options.Target = m_TargetIndex == 1
                ? ExportTargetPlatform::WindowsX64
                : ExportTargetPlatform::LinuxX64;
            options.Configuration = configs[m_ConfigIndex];
            options.IncludeAssets = m_IncludeAssets;
            options.IncludeMetadata = m_IncludeMetadata;
            options.CleanOutputDirectory = m_CleanOutput;
            m_LastExport = ExportGameBundle(*project, options);
            m_HasExportResult = true;
            if (m_LastExport.Success)
                editor.AddConsoleMessage("Exported game bundle to: " + m_LastExport.OutputDirectory.string());
            else
                editor.AddConsoleMessage("Export failed: " + m_LastExport.Error);
        }

        if (m_HasExportResult)
        {
            ImGui::Spacing();
            if (m_LastExport.Success)
            {
                ImGui::TextColored(ColorFromHex(EditorColors::Success),
                    "Export succeeded: %zu asset(s), %.2f MB",
                    m_LastExport.PackagedAssetCount,
                    static_cast<double>(m_LastExport.TotalBytes) / (1024.0 * 1024.0));
                ImGui::TextDisabled("Manifest: %s", m_LastExport.ManifestPath.string().c_str());
                for (const std::string& warning : m_LastExport.Warnings)
                    ImGui::TextColored(ColorFromHex(EditorColors::Warning), "Warning: %s", warning.c_str());
            }
            else
            {
                ImGui::TextColored(ColorFromHex(EditorColors::Error), "Export failed: %s",
                    m_LastExport.Error.c_str());
            }
        }

        ImGui::End();
    }
}
