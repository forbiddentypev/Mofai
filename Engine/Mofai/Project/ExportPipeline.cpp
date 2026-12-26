#include "ExportPipeline.h"

#include <Core/EngineVersion.h>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <system_error>

namespace Mofai
{
    namespace
    {
        bool IsExcludedDirectory(const std::filesystem::path& name)
        {
            const std::string s = name.filename().string();
            return s == ".git" || s == ".build" || s == "build" || s == ".vs" ||
                s == ".vscode" || s == "__pycache__";
        }

        bool IsSourceCodeExtension(std::string ext)
        {
            std::transform(ext.begin(), ext.end(), ext.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return ext == ".cpp" || ext == ".cc" || ext == ".cxx" ||
                ext == ".c" || ext == ".h" || ext == ".hpp" || ext == ".inl";
        }

        std::string EscapeJson(std::string_view input)
        {
            std::string out;
            out.reserve(input.size() + 8);
            for (const char ch : input)
            {
                if (ch == '\\' || ch == '"')
                {
                    out.push_back('\\');
                    out.push_back(ch);
                }
                else if (ch == '\n')
                    out += "\\n";
                else if (ch == '\r')
                    out += "\\r";
                else
                    out.push_back(ch);
            }
            return out;
        }
    }

    const char* GetExportTargetName(ExportTargetPlatform target) noexcept
    {
        switch (target)
        {
            case ExportTargetPlatform::WindowsX64: return "Windows-x64";
            default: return "Linux-x64";
        }
    }

    ExportResult ExportGameBundle(const Project& project, const ExportOptions& options)
    {
        ExportResult result;
        if (options.OutputDirectory.empty())
        {
            result.Error = "Export output directory cannot be empty.";
            return result;
        }
        const std::filesystem::path projectRoot = project.GetRoot();
        if (projectRoot.empty() || !std::filesystem::is_directory(projectRoot))
        {
            result.Error = "Project root directory does not exist.";
            return result;
        }
        if (options.BuiltExecutable.empty() || !std::filesystem::is_regular_file(options.BuiltExecutable))
        {
            result.Error = "Built game executable is missing. Build the project before exporting.";
            return result;
        }

        std::error_code ec;
        if (options.CleanOutputDirectory && std::filesystem::exists(options.OutputDirectory, ec))
            std::filesystem::remove_all(options.OutputDirectory, ec);
        std::filesystem::create_directories(options.OutputDirectory, ec);
        if (ec)
        {
            result.Error = "Could not create export directory: " + ec.message();
            return result;
        }

        // Prevent accidental recursive copy when output sits inside the project root.
        const std::filesystem::path canonicalOutput = std::filesystem::weakly_canonical(options.OutputDirectory, ec);

        // 1. Copy executable preserving execute bits.
        const std::filesystem::path destExe = options.OutputDirectory / options.BuiltExecutable.filename();
        std::filesystem::copy_file(
            options.BuiltExecutable, destExe,
            std::filesystem::copy_options::overwrite_existing, ec);
        if (ec)
        {
            result.Error = "Failed copying executable: " + ec.message();
            return result;
        }
        result.TotalBytes += std::filesystem::file_size(destExe, ec);

        // 2. Copy project file (.mofai / .art).
        const std::filesystem::path projectFile = project.GetProjectFilePath();
        if (!projectFile.empty() && std::filesystem::is_regular_file(projectFile, ec))
        {
            const std::filesystem::path destProject = options.OutputDirectory / projectFile.filename();
            std::filesystem::copy_file(
                projectFile, destProject,
                std::filesystem::copy_options::overwrite_existing, ec);
            if (!ec)
                result.TotalBytes += std::filesystem::file_size(destProject, ec);
        }
        else
        {
            result.Warnings.emplace_back("Project file not found; bundle may require manual launch configuration.");
        }

        // Check startup scene presence.
        const std::string startupScene = project.GetSettings().StartupScene;
        if (startupScene.empty())
            result.Warnings.emplace_back("No Primary/Startup Scene is configured in Project Settings.");
        else if (!std::filesystem::is_regular_file(projectRoot / startupScene, ec))
            result.Warnings.push_back("Configured startup scene is missing: " + startupScene);

        // 3. Copy runtime resources & optional metadata.
        if (options.IncludeAssets)
        {
            for (std::filesystem::recursive_directory_iterator it(
                     projectRoot, std::filesystem::directory_options::skip_permission_denied, ec);
                 it != std::filesystem::recursive_directory_iterator() && !ec;
                 it.increment(ec))
            {
                const auto entryPath = it->path();
                if (!canonicalOutput.empty())
                {
                    const auto canonEntry = std::filesystem::weakly_canonical(entryPath, ec);
                    if (!ec && canonEntry == canonicalOutput)
                    {
                        it.disable_recursion_pending();
                        continue;
                    }
                    ec.clear();
                }

                if (it->is_directory(ec))
                {
                    if (IsExcludedDirectory(entryPath) ||
                        (!options.IncludeMetadata && entryPath.filename() == ".mofai"))
                    {
                        it.disable_recursion_pending();
                    }
                    continue;
                }
                if (!it->is_regular_file(ec))
                    continue;

                const std::string fileName = entryPath.filename().string();
                if (fileName == "CMakeLists.txt" || fileName.ends_with(".bak") ||
                    entryPath == projectFile)
                    continue;
                if (IsSourceCodeExtension(entryPath.extension().string()))
                    continue;

                const std::filesystem::path rel = std::filesystem::relative(entryPath, projectRoot, ec);
                if (ec || rel.empty())
                    continue;
                const std::filesystem::path dest = options.OutputDirectory / rel;
                std::filesystem::create_directories(dest.parent_path(), ec);
                std::filesystem::copy_file(entryPath, dest,
                    std::filesystem::copy_options::overwrite_existing, ec);
                if (!ec)
                {
                    ++result.PackagedAssetCount;
                    result.TotalBytes += std::filesystem::file_size(dest, ec);
                }
            }
        }

        // 4. Write deployment manifest.
        result.ManifestPath = options.OutputDirectory / "export_manifest.json";
        std::ostringstream json;
        json << "{\n"
             << "  \"project\": \"" << EscapeJson(project.GetSettings().Name) << "\",\n"
             << "  \"engineVersion\": \"" << EscapeJson(GetEngineVersionString()) << "\",\n"
             << "  \"target\": \"" << GetExportTargetName(options.Target) << "\",\n"
             << "  \"configuration\": \"" << EscapeJson(options.Configuration) << "\",\n"
             << "  \"executable\": \"" << EscapeJson(options.BuiltExecutable.filename().string()) << "\",\n"
             << "  \"startupScene\": \"" << EscapeJson(startupScene) << "\",\n"
             << "  \"packagedAssets\": " << result.PackagedAssetCount << ",\n"
             << "  \"totalBytes\": " << result.TotalBytes << "\n"
             << "}\n";
        std::ofstream manifest(result.ManifestPath, std::ios::binary | std::ios::trunc);
        if (!manifest)
        {
            result.Error = "Could not write export_manifest.json.";
            return result;
        }
        const std::string manifestText = json.str();
        manifest.write(manifestText.data(), static_cast<std::streamsize>(manifestText.size()));
        if (!manifest.good())
        {
            result.Error = "Failed writing export_manifest.json.";
            return result;
        }

        result.OutputDirectory = options.OutputDirectory;
        result.Success = true;
        return result;
    }
}
