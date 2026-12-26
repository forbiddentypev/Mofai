#include "AssetImporter.h"

#include <Input/ActionMapFile.h>
#include <Resources/MaterialFile.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace Mofai
{
    namespace
    {
        std::string Trim(std::string_view value)
        {
            const auto first = value.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos)
                return {};
            const auto last = value.find_last_not_of(" \t\r\n");
            return std::string{value.substr(first, last - first + 1)};
        }

        bool ResolveDependencyPath(
            const std::filesystem::path& materialRelativePath,
            const std::filesystem::path& value,
            std::filesystem::path& outPath,
            std::string* error)
        {
            std::filesystem::path candidate = value;
            if (candidate.is_relative())
                candidate = (materialRelativePath.parent_path() / candidate).lexically_normal();
            else
                candidate = candidate.lexically_normal();

            std::string validationError;
            if (!ValidateAssetRelativePath(candidate, &validationError))
            {
                if (error)
                    *error = "Invalid dependency path in material " +
                        materialRelativePath.generic_string() + ": " + validationError;
                return false;
            }
            outPath = candidate.lexically_normal();
            return true;
        }

        void AddUniqueDependency(
            std::vector<std::filesystem::path>& dependencies,
            const std::filesystem::path& path)
        {
            for (const auto& existing : dependencies)
            {
                if (existing.generic_string() == path.generic_string())
                    return;
            }
            dependencies.push_back(path);
        }

        bool ImportMaterial(
            const std::filesystem::path& projectRoot,
            const std::filesystem::path& relativePath,
            AssetImportResult& result,
            std::string* error)
        {
            const std::filesystem::path filePath = projectRoot / relativePath;
            MaterialFileData material;
            if (!ReadMaterialFileData(filePath, material, error))
                return false;

            std::filesystem::path vertexPath;
            std::filesystem::path fragmentPath;
            if (!ResolveDependencyPath(relativePath, material.VertexShader, vertexPath, error) ||
                !ResolveDependencyPath(relativePath, material.FragmentShader, fragmentPath, error))
                return false;

            std::filesystem::path texturePath;
            std::filesystem::path normalPath;
            if (!material.Texture.empty() &&
                !ResolveDependencyPath(relativePath, material.Texture, texturePath, error))
                return false;
            if (!material.NormalMap.empty() &&
                !ResolveDependencyPath(relativePath, material.NormalMap, normalPath, error))
                return false;

            AddUniqueDependency(result.Dependencies, vertexPath);
            AddUniqueDependency(result.Dependencies, fragmentPath);
            if (!material.Texture.empty())
                AddUniqueDependency(result.Dependencies, texturePath);
            if (!material.NormalMap.empty())
                AddUniqueDependency(result.Dependencies, normalPath);
            return true;
        }
    }

    bool AssetImporter::Import(
        const std::filesystem::path& projectRoot,
        const std::filesystem::path& relativePath,
        AssetType type,
        AssetImportResult& result,
        std::string* error) const
    {
        if (error)
            error->clear();
        result = {};
        if (!ValidateAssetRelativePath(relativePath, error))
            return false;
        if (type == AssetType::ActionMap)
        {
            ActionMapDefinition map;
            if (!ReadActionMapFile(projectRoot / relativePath, map, error))
                return false;
            return true;
        }
        if (type != AssetType::Material)
            return true;
        return ImportMaterial(projectRoot, relativePath, result, error);
    }
}
