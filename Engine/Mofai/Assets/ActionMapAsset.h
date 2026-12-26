#pragma once

#include "AssetRegistry.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace Mofai
{
    struct ActionMapDefinition;

    // Normalizes a user-entered action map path relative to the project root and ensures the
    // .actionmap extension. Returns an empty path when the path is not a valid asset path.
    [[nodiscard]] std::filesystem::path NormalizeActionMapAssetPath(std::string_view value);

    // Creates a new .actionmap asset, writes its definition, registers it in the asset
    // registry, and returns its persistent AssetId.
    [[nodiscard]] bool CreateActionMapAsset(
        AssetRegistry& registry,
        std::string_view relativePath,
        ActionMapDefinition definition,
        AssetId& outAsset,
        std::string* error = nullptr);

    // Reads a registered .actionmap asset's definition.
    [[nodiscard]] bool ReadActionMapAsset(
        const AssetRegistry& registry,
        const AssetId& actionMapAsset,
        ActionMapDefinition& definition,
        std::string* error = nullptr);

    // Writes an edited action map definition back to its registered asset and refreshes the
    // asset registry.
    [[nodiscard]] bool SaveActionMapAsset(
        AssetRegistry& registry,
        const AssetId& actionMapAsset,
        const ActionMapDefinition& definition,
        std::string* error = nullptr);
}
