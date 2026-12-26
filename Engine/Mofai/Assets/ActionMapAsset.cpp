#include "ActionMapAsset.h"

#include <Input/ActionMapFile.h>

#include <algorithm>
#include <cctype>
#include <system_error>

namespace Mofai
{
    namespace
    {
        std::string Lowercase(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(),
                [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
            return value;
        }
    }

    std::filesystem::path NormalizeActionMapAssetPath(std::string_view value)
    {
        std::string trimmed;
        trimmed.reserve(value.size());
        const auto first = value.find_first_not_of(" \t\r\n");
        if (first == std::string_view::npos)
            return {};
        const auto last = value.find_last_not_of(" \t\r\n");
        trimmed.assign(value.substr(first, last - first + 1));
        std::replace(trimmed.begin(), trimmed.end(), '\\', '/');
        while (trimmed.starts_with("./"))
            trimmed.erase(0, 2);
        while (!trimmed.empty() && trimmed.front() == '/')
            trimmed.erase(trimmed.begin());
        if (trimmed.empty())
            return {};
        std::filesystem::path path{trimmed};
        if (path.extension().empty())
            path += ".actionmap";
        if (Lowercase(path.extension().string()) != ".actionmap")
            return {};
        std::string error;
        if (!ValidateAssetRelativePath(path, &error))
            return {};
        return path.lexically_normal();
    }

    bool CreateActionMapAsset(
        AssetRegistry& registry,
        std::string_view relativePath,
        ActionMapDefinition definition,
        AssetId& outAsset,
        std::string* error)
    {
        outAsset = {};
        if (error)
            error->clear();
        if (!registry.IsInitialized())
        {
            if (error)
                *error = "Asset registry is not initialized with a project root.";
            return false;
        }
        const std::filesystem::path normalized = NormalizeActionMapAssetPath(relativePath);
        if (normalized.empty())
        {
            if (error)
                *error = "Enter a project-relative .actionmap path (for example assets/actionmaps/Player.actionmap).";
            return false;
        }
        if (definition.Name.empty())
            definition.Name = normalized.stem().string();

        std::string validationError;
        if (!definition.IsValid(&validationError))
        {
            if (error)
                *error = validationError;
            return false;
        }

        const std::filesystem::path absolute = registry.GetRoot() / normalized;
        std::error_code filesystemError;
        if (std::filesystem::exists(absolute, filesystemError))
        {
            if (error)
                *error = "A file already exists at " + normalized.generic_string() + ".";
            return false;
        }
        if (!WriteActionMapFile(absolute, definition, error))
            return false;

        std::string message;
        if (!registry.Scan(&message) || !registry.Save(&message))
        {
            if (error)
                *error = "Could not register action map " + normalized.generic_string() + ": " + message;
            return false;
        }
        const AssetRecord* record = registry.FindByPath(normalized);
        if (!record || record->Type != AssetType::ActionMap)
        {
            if (error)
                *error = "Created file is not registered as an action map asset: " +
                    normalized.generic_string();
            return false;
        }
        outAsset = record->Id;
        return true;
    }

    bool ReadActionMapAsset(
        const AssetRegistry& registry,
        const AssetId& actionMapAsset,
        ActionMapDefinition& definition,
        std::string* error)
    {
        definition = {};
        if (error)
            error->clear();
        if (!registry.IsInitialized())
        {
            if (error)
                *error = "Asset registry is not initialized with a project root.";
            return false;
        }
        const AssetRecord* record = registry.Find(actionMapAsset);
        if (!record || record->Type != AssetType::ActionMap)
        {
            if (error)
                *error = "The selected asset is not a registered action map.";
            return false;
        }
        return ReadActionMapFile(registry.GetRoot() / record->RelativePath, definition, error);
    }

    bool SaveActionMapAsset(
        AssetRegistry& registry,
        const AssetId& actionMapAsset,
        const ActionMapDefinition& definition,
        std::string* error)
    {
        if (error)
            error->clear();
        if (!registry.IsInitialized())
        {
            if (error)
                *error = "Asset registry is not initialized with a project root.";
            return false;
        }
        const AssetRecord* record = registry.Find(actionMapAsset);
        if (!record || record->Type != AssetType::ActionMap)
        {
            if (error)
                *error = "The selected asset is not a registered action map.";
            return false;
        }
        std::string validationError;
        if (!definition.IsValid(&validationError))
        {
            if (error)
                *error = validationError;
            return false;
        }
        if (!WriteActionMapFile(registry.GetRoot() / record->RelativePath, definition, error))
            return false;
        std::string message;
        if (!registry.Scan(&message) || !registry.Save(&message))
        {
            if (error)
                *error = "Could not refresh the asset registry after saving action map: " + message;
            return false;
        }
        return true;
    }
}
