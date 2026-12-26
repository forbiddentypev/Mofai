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

        bool IsValidUtf8(std::string_view text) noexcept
        {
            const unsigned char* bytes = reinterpret_cast<const unsigned char*>(text.data());
            const std::size_t size = text.size();
            std::size_t i = 0;
            while (i < size)
            {
                const unsigned char b = bytes[i];
                if (b == 0)
                    return false;
                if (b <= 0x7Fu)
                {
                    ++i;
                    continue;
                }
                if ((b & 0xE0u) == 0xC0u)
                {
                    if (i + 1 >= size || (bytes[i + 1] & 0xC0u) != 0x80u || b < 0xC2u)
                        return false;
                    i += 2;
                    continue;
                }
                if ((b & 0xF0u) == 0xE0u)
                {
                    if (i + 2 >= size || (bytes[i + 1] & 0xC0u) != 0x80u ||
                        (bytes[i + 2] & 0xC0u) != 0x80u)
                        return false;
                    const unsigned int cp = ((b & 0x0Fu) << 12) |
                        ((bytes[i + 1] & 0x3Fu) << 6) | (bytes[i + 2] & 0x3Fu);
                    if (cp < 0x800u || (cp >= 0xD800u && cp <= 0xDFFFu))
                        return false;
                    i += 3;
                    continue;
                }
                if ((b & 0xF8u) == 0xF0u)
                {
                    if (i + 3 >= size || (bytes[i + 1] & 0xC0u) != 0x80u ||
                        (bytes[i + 2] & 0xC0u) != 0x80u || (bytes[i + 3] & 0xC0u) != 0x80u)
                        return false;
                    const unsigned int cp = ((b & 0x07u) << 18) |
                        ((bytes[i + 1] & 0x3Fu) << 12) | ((bytes[i + 2] & 0x3Fu) << 6) |
                        (bytes[i + 3] & 0x3Fu);
                    if (cp < 0x10000u || cp > 0x10FFFFu)
                        return false;
                    i += 4;
                    continue;
                }
                return false;
            }
            return true;
        }

        bool ImportText(
            const std::filesystem::path& projectRoot,
            const std::filesystem::path& relativePath,
            std::string* error)
        {
            const std::filesystem::path filePath = projectRoot / relativePath;
            std::error_code fsError;
            if (!std::filesystem::is_regular_file(filePath, fsError) || fsError)
            {
                if (error)
                    *error = "Text asset does not exist or is not a regular file: " +
                        relativePath.generic_string();
                return false;
            }
            std::ifstream stream(filePath, std::ios::binary);
            if (!stream)
            {
                if (error)
                    *error = "Could not open text asset for reading: " +
                        relativePath.generic_string();
                return false;
            }
            std::string content(
                (std::istreambuf_iterator<char>(stream)),
                std::istreambuf_iterator<char>());
            if (stream.bad())
            {
                if (error)
                    *error = "Failed while reading text asset: " + relativePath.generic_string();
                return false;
            }
            if (!IsValidUtf8(content))
            {
                if (error)
                    *error = "Text asset is not valid UTF-8 or contains binary null bytes: " +
                        relativePath.generic_string();
                return false;
            }
            return true;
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
        if (type == AssetType::Text)
            return ImportText(projectRoot, relativePath, error);
        if (type != AssetType::Material)
            return true;
        return ImportMaterial(projectRoot, relativePath, result, error);
    }
}
