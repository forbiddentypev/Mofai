#pragma once

#include "Project.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Mofai
{
    enum class ExportTargetPlatform : std::uint8_t
    {
        LinuxX64,
        WindowsX64
    };

    struct ExportOptions
    {
        std::filesystem::path OutputDirectory;
        std::filesystem::path BuiltExecutable;
        ExportTargetPlatform Target = ExportTargetPlatform::LinuxX64;
        std::string Configuration = "Release";
        bool IncludeAssets = true;
        bool IncludeMetadata = true;
        bool CleanOutputDirectory = false;
    };

    struct ExportResult
    {
        bool Success = false;
        std::filesystem::path OutputDirectory;
        std::filesystem::path ManifestPath;
        std::size_t PackagedAssetCount = 0;
        std::uint64_t TotalBytes = 0;
        std::vector<std::string> Warnings;
        std::string Error;
    };

    [[nodiscard]] const char* GetExportTargetName(ExportTargetPlatform target) noexcept;

    // Packages a distributable game bundle separately from building C++ sources.
    // Copies the compiled executable, project file, asset database (optional), and non-source
    // project resources, then emits export_manifest.json with deployment readiness metadata.
    [[nodiscard]] ExportResult ExportGameBundle(
        const Project& project,
        const ExportOptions& options);
}
