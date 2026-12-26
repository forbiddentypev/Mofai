#pragma once

#include <Assets/Assets.h>
#include <Project/ProjectLayout.h>
#include <Resources/MaterialFile.h>
#include <Resources/ResourceTypes.h>
#include <Scene/Scene.h>

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai::Editor
{
    // Returns true when the asset points to the engine's shared default material (DefaultLit.artmat).
    [[nodiscard]] bool IsDefaultMaterialAsset(
        const AssetRegistry& registry,
        const AssetId& materialAsset) noexcept;

    // Counts live RenderableComponent entities in the scene referencing materialAsset.
    [[nodiscard]] std::size_t CountSceneMaterialReferences(
        const Scene& scene,
        const AssetId& materialAsset) noexcept;

    // Generates a non-colliding project-relative .artmat path inside locations.Materials.
    [[nodiscard]] std::filesystem::path GenerateUniqueMaterialPath(
        const AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        std::string_view baseName);

    // Clones sourceMaterial (or saves overrideData when provided) into a new independent .artmat
    // asset, rewriting relative shader/texture references cleanly for the destination folder.
    [[nodiscard]] bool MakeMaterialUnique(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        const AssetId& sourceMaterial,
        std::string_view preferredName,
        AssetId& outUniqueMaterial,
        const MaterialFileData* overrideData = nullptr,
        std::string* error = nullptr);

    // Creates a safe file stem from an arbitrary material or model name.
    [[nodiscard]] std::string SanitizeMaterialAssetName(std::string_view value);

    // Normalizes user-entered material paths relative to the project root and ensures the
    // .artmat extension. Returns an empty path when the path is not a valid asset path.
    [[nodiscard]] std::filesystem::path NormalizeMaterialAssetPath(std::string_view value);

    // Ensures the standard lit shaders exist and fills data with paths relative to the new
    // material file when shader paths were not supplied.
    [[nodiscard]] bool EnsureMaterialShaderDefaults(
        AssetRegistry& registry,
        const std::filesystem::path& materialRelativePath,
        MaterialFileData& data,
        std::string* error = nullptr);

    [[nodiscard]] bool EnsureMaterialShaderDefaults(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        const std::filesystem::path& materialRelativePath,
        MaterialFileData& data,
        std::string* error = nullptr);

    // Creates a new .artmat asset, registers it, and returns its persistent AssetId.
    [[nodiscard]] bool CreateMaterialAsset(
        AssetRegistry& registry,
        std::string_view relativePath,
        MaterialFileData& data,
        AssetId& outAsset,
        std::string* error = nullptr);

    [[nodiscard]] bool CreateMaterialAsset(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        std::string_view relativePath,
        MaterialFileData& data,
        AssetId& outAsset,
        std::string* error = nullptr);

    // Reads a registered material asset's .artmat definition.
    [[nodiscard]] bool ReadMaterialAsset(
        const AssetRegistry& registry,
        const AssetId& materialAsset,
        MaterialFileData& data,
        std::string* error = nullptr);

    // Writes an edited material definition back to its registered asset and refreshes the
    // asset registry/dependencies.
    [[nodiscard]] bool SaveMaterialAsset(
        AssetRegistry& registry,
        const AssetId& materialAsset,
        const MaterialFileData& data,
        std::string* error = nullptr);

    // Resolves a texture path written inside a material file to a project-relative path.
    // Returns an empty path when the reference escapes the project root.
    [[nodiscard]] std::filesystem::path ResolveProjectTexturePath(
        const std::filesystem::path& materialRelativePath,
        const std::filesystem::path& materialTextureReference,
        const std::filesystem::path& projectRoot);

    // Converts an external texture reference inside a model into a project asset path.
    // Existing project files are referenced in place; embedded or external files outside the
    // project are extracted/copied below assets/textures/imported.
    [[nodiscard]] bool ImportModelTexture(
        AssetRegistry& registry,
        const std::filesystem::path& modelRelativePath,
        const std::filesystem::path& materialRelativePath,
        std::size_t materialIndex,
        const std::string_view semantic,
        const TextureReference& reference,
        std::filesystem::path& outTextureReference,
        std::string* error = nullptr);

    [[nodiscard]] bool ImportModelTexture(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        const std::filesystem::path& modelRelativePath,
        const std::filesystem::path& materialRelativePath,
        std::size_t materialIndex,
        const std::string_view semantic,
        const TextureReference& reference,
        std::filesystem::path& outTextureReference,
        std::string* error = nullptr);

    // Generates or reuses .artmat assets for every material in an imported model and returns
    // the AssetId list indexed by ModelMaterial index (unresolved entries use fallbackMaterial).
    [[nodiscard]] bool PrepareImportedModelMaterials(
        AssetRegistry& registry,
        const std::filesystem::path& modelRelativePath,
        const ModelData& model,
        const AssetId& fallbackMaterial,
        std::vector<AssetId>& outMaterials,
        std::string* error = nullptr);

    [[nodiscard]] bool PrepareImportedModelMaterials(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        const std::filesystem::path& modelRelativePath,
        const ModelData& model,
        const AssetId& fallbackMaterial,
        std::vector<AssetId>& outMaterials,
        std::string* error = nullptr);
}
