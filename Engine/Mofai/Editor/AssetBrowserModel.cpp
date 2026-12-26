#include "AssetBrowserModel.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <set>

namespace Mofai::Editor::AssetBrowserModel
{
    namespace
    {
        bool ContainsIgnoreCase(std::string_view text, std::string_view filter)
        {
            if (filter.empty())
                return true;
            auto it = std::search(text.begin(), text.end(), filter.begin(), filter.end(),
                [](unsigned char left, unsigned char right) {
                    return std::tolower(left) == std::tolower(right);
                });
            return it != text.end();
        }

        bool IsWithinFolder(const std::filesystem::path& relativePath, const std::filesystem::path& folder)
        {
            if (folder.empty())
                return true;
            auto relative = relativePath.begin();
            for (auto component = folder.begin(); component != folder.end(); ++component, ++relative)
            {
                if (relative == relativePath.end() || *relative != *component)
                    return false;
            }
            return true;
        }
    }

    std::filesystem::path NormalizeFolder(const std::filesystem::path& folder)
    {
        if (folder.empty())
            return {};
        std::filesystem::path normalized = folder.lexically_normal();
        std::string text = normalized.generic_string();
        while (text.size() >= 2 && text[0] == '.' && text[1] == '/')
            text.erase(0, 2);
        if (text == "." || text == "/")
            return {};
        while (!text.empty() && text.back() == '/')
            text.pop_back();
        if (text.empty() || text == ".")
            return {};
        // Asset folders are project-relative; reject absolute or parent-traversing input defensively.
        normalized = std::filesystem::path(text).lexically_normal();
        for (const auto& component : normalized)
        {
            if (component == "..")
                return {};
        }
        if (normalized.is_absolute())
            return {};
        return normalized;
    }

    std::filesystem::path ResolveExistingFolder(
        const AssetRegistry& registry,
        const std::filesystem::path& folder)
    {
        std::filesystem::path candidate = NormalizeFolder(folder);
        while (!candidate.empty())
        {
            for (const AssetRecord& record : registry.GetRecords())
            {
                const auto relative = NormalizeFolder(record.RelativePath);
                if (IsWithinFolder(relative, candidate))
                    return candidate;
            }
            candidate = NormalizeFolder(candidate.parent_path());
        }
        return {};
    }

    std::filesystem::path GetParentFolder(const std::filesystem::path& folder)
    {
        const auto normalized = NormalizeFolder(folder);
        if (normalized.empty())
            return {};
        return NormalizeFolder(normalized.parent_path());
    }

    std::vector<Breadcrumb> BuildBreadcrumbs(
        const std::filesystem::path& folder,
        std::string_view rootLabel)
    {
        const auto normalized = NormalizeFolder(folder);
        std::vector<Breadcrumb> crumbs;
        crumbs.push_back({std::string(rootLabel), {}});
        std::filesystem::path accumulated;
        for (const auto& component : normalized)
        {
            accumulated /= component;
            crumbs.push_back({component.generic_string(), accumulated});
        }
        return crumbs;
    }

    std::vector<std::filesystem::path> GetChildFolders(
        const AssetRegistry& registry,
        const std::filesystem::path& folder)
    {
        const auto normalizedFolder = NormalizeFolder(folder);
        std::set<std::string> seen;
        std::vector<std::filesystem::path> folders;
        for (const AssetRecord& record : registry.GetRecords())
        {
            const auto relative = NormalizeFolder(record.RelativePath);
            if (!IsWithinFolder(relative, normalizedFolder))
                continue;
            const auto remainder = normalizedFolder.empty()
                ? relative
                : relative.lexically_relative(normalizedFolder);
            if (remainder.empty())
                continue;
            auto component = remainder.begin();
            if (component == remainder.end())
                continue;
            ++component; // A direct file has a single remaining component; a child folder has more.
            if (component == remainder.end())
                continue;
            const auto childName = (*remainder.begin()).generic_string();
            if (!seen.insert(childName).second)
                continue;
            folders.push_back(normalizedFolder.empty()
                ? std::filesystem::path(childName)
                : normalizedFolder / childName);
        }
        std::sort(folders.begin(), folders.end(), [](const auto& left, const auto& right) {
            return left.generic_string() < right.generic_string();
        });
        return folders;
    }

    std::vector<const AssetRecord*> GetFolderAssets(
        const AssetRegistry& registry,
        const std::filesystem::path& folder)
    {
        const auto normalizedFolder = NormalizeFolder(folder);
        std::vector<const AssetRecord*> assets;
        for (const AssetRecord& record : registry.GetRecords())
        {
            const auto relative = NormalizeFolder(record.RelativePath);
            if (NormalizeFolder(relative.parent_path()) == normalizedFolder)
                assets.push_back(&record);
        }
        std::sort(assets.begin(), assets.end(), [](const AssetRecord* left, const AssetRecord* right) {
            return left->RelativePath.generic_string() < right->RelativePath.generic_string();
        });
        return assets;
    }

    std::vector<const AssetRecord*> SearchAssets(
        const AssetRegistry& registry,
        const std::filesystem::path& folder,
        std::string_view filter)
    {
        const auto normalizedFolder = NormalizeFolder(folder);
        std::vector<const AssetRecord*> assets;
        if (filter.empty())
            return assets;
        for (const AssetRecord& record : registry.GetRecords())
        {
            const auto relative = NormalizeFolder(record.RelativePath);
            if (!IsWithinFolder(relative, normalizedFolder))
                continue;
            if (!ContainsIgnoreCase(relative.generic_string(), filter))
                continue;
            assets.push_back(&record);
        }
        std::sort(assets.begin(), assets.end(), [](const AssetRecord* left, const AssetRecord* right) {
            return left->RelativePath.generic_string() < right->RelativePath.generic_string();
        });
        return assets;
    }

    bool FolderContainsScript(
        const AssetRegistry& registry,
        const std::filesystem::path& folder)
    {
        const auto normalizedFolder = NormalizeFolder(folder);
        for (const AssetRecord& record : registry.GetRecords())
        {
            if (record.Type != AssetType::Script)
                continue;
            if (IsWithinFolder(NormalizeFolder(record.RelativePath), normalizedFolder))
                return true;
        }
        return false;
    }

    EditorIcon IconForAssetType(AssetType type) noexcept
    {
        switch (type)
        {
            case AssetType::Audio: return EditorIcon::Audio;
            case AssetType::Material: return EditorIcon::Material;
            case AssetType::Model:
            case AssetType::Scene: return EditorIcon::Mesh;
            case AssetType::Shader: return EditorIcon::Shader;
            case AssetType::Texture: return EditorIcon::Texture;
            case AssetType::Script: return EditorIcon::Script;
            case AssetType::Text:
            case AssetType::ActionMap:
            case AssetType::Font: return EditorIcon::Script;
            case AssetType::Unknown: return EditorIcon::Script;
        }
        return EditorIcon::Script;
    }
}
