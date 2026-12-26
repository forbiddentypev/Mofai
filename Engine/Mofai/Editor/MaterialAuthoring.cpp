#include "MaterialAuthoring.h"

#include "PrimitiveAssets.h"

#include <Resources/ResourceManager.h>
#include <Runtime/RuntimeComponents.h>

#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <system_error>
#include <unordered_set>

namespace Mofai::Editor
{
    namespace
    {
        constexpr const char* DefaultMaterialFileName = "DefaultLit.artmat";
        constexpr const char* DefaultVertexFileName = "DefaultLit.vert";
        constexpr const char* DefaultFragmentFileName = "DefaultLit.frag";

        ProjectResourceLocations DefaultLocationsForRegistry(const AssetRegistry& registry)
        {
            return ResolveProjectLocations(ProjectSettings{}, registry.GetRoot());
        }

        std::string Lowercase(std::string value)
        {
            std::transform(value.begin(), value.end(), value.begin(),
                [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
            return value;
        }

        bool WriteFileContents(
            const std::filesystem::path& path,
            std::string_view contents,
            std::string* error)
        {
            std::error_code filesystemError;
            if (!path.parent_path().empty())
            {
                std::filesystem::create_directories(path.parent_path(), filesystemError);
                if (filesystemError)
                {
                    if (error)
                        *error = "Could not create directory " + path.parent_path().string() + ": " +
                            filesystemError.message();
                    return false;
                }
            }
            std::ofstream output(path, std::ios::binary | std::ios::trunc);
            if (!output)
            {
                if (error)
                    *error = "Could not write file " + path.string();
                return false;
            }
            output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
            output.flush();
            if (!output.good())
            {
                if (error)
                    *error = "Failed while writing file " + path.string();
                return false;
            }
            return true;
        }

        bool WriteBinaryFile(
            const std::filesystem::path& path,
            const void* data,
            std::size_t size,
            std::string* error)
        {
            std::error_code filesystemError;
            if (!path.parent_path().empty())
            {
                std::filesystem::create_directories(path.parent_path(), filesystemError);
                if (filesystemError)
                {
                    if (error)
                        *error = "Could not create directory " + path.parent_path().string() + ": " +
                            filesystemError.message();
                    return false;
                }
            }
            std::ofstream output(path, std::ios::binary | std::ios::trunc);
            if (!output)
            {
                if (error)
                    *error = "Could not write file " + path.string();
                return false;
            }
            output.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
            output.flush();
            if (!output.good())
            {
                if (error)
                    *error = "Failed while writing file " + path.string();
                return false;
            }
            return true;
        }

        std::filesystem::path LexicalRelativePath(
            const std::filesystem::path& fromDirectory,
            const std::filesystem::path& target)
        {
            std::error_code filesystemError;
            const auto relative = std::filesystem::relative(target, fromDirectory, filesystemError);
            if (!filesystemError && !relative.empty())
                return relative.lexically_normal();
            return target.lexically_normal();
        }

        std::filesystem::path RelativeReference(
            const std::filesystem::path& projectRoot,
            const std::filesystem::path& materialRelativePath,
            const std::filesystem::path& targetRelativePath)
        {
            return LexicalRelativePath(
                projectRoot / materialRelativePath.parent_path(),
                projectRoot / targetRelativePath);
        }

        bool IsWithinRoot(
            const std::filesystem::path& projectRoot,
            const std::filesystem::path& absolutePath,
            std::filesystem::path& outRelative)
        {
            std::error_code filesystemError;
            const auto canonicalRoot = std::filesystem::weakly_canonical(projectRoot, filesystemError);
            if (filesystemError)
                return false;
            const auto canonicalPath = std::filesystem::weakly_canonical(absolutePath, filesystemError);
            if (filesystemError)
                return false;
            const auto relative = std::filesystem::relative(canonicalPath, canonicalRoot, filesystemError);
            if (filesystemError || relative.empty())
                return false;
            if (relative.is_absolute())
                return false;
            for (const auto& component : relative)
            {
                if (component == "..")
                    return false;
            }
            outRelative = relative.lexically_normal();
            return true;
        }

        const TextureReference* PickTexture(
            const ModelMaterial& material,
            std::initializer_list<std::string_view> semantics)
        {
            for (const std::string_view semantic : semantics)
            {
                for (const TextureReference& texture : material.Textures)
                {
                    if (texture.Semantic == semantic && !texture.Path.empty())
                        return &texture;
                }
            }
            return nullptr;
        }

        std::string EmbeddedExtension(const TextureReference& reference, int& width, int& height)
        {
            const std::string format = Lowercase(reference.EmbeddedFormat);
            if (format == "png") return ".png";
            if (format == "jpg" || format == "jpeg") return ".jpg";
            if (format == "bmp") return ".bmp";
            if (format == "tga") return ".tga";
            if (reference.EmbeddedData.size() >= 8 && reference.EmbeddedData[0] == 0x89 &&
                reference.EmbeddedData[1] == 'P' && reference.EmbeddedData[2] == 'N' &&
                reference.EmbeddedData[3] == 'G')
                return ".png";
            if (reference.EmbeddedData.size() >= 3 && reference.EmbeddedData[0] == 0xFF &&
                reference.EmbeddedData[1] == 0xD8 && reference.EmbeddedData[2] == 0xFF)
                return ".jpg";
            width = 0;
            height = 0;
            if (!reference.EmbeddedData.empty())
            {
                int widthParsed = 0;
                int heightParsed = 0;
                int channels = 0;
                if (stbi_info_from_memory(reference.EmbeddedData.data(),
                        static_cast<int>(reference.EmbeddedData.size()),
                        &widthParsed, &heightParsed, &channels))
                {
                    width = widthParsed;
                    height = heightParsed;
                    return ".png";
                }
            }
            if (reference.EmbeddedWidth > 0 && reference.EmbeddedHeight > 0)
                return ".png";
            return {};
        }

        bool ExtractEmbeddedTexture(
            const std::filesystem::path& targetAbsolute,
            const std::filesystem::path& targetRelative,
            const TextureReference& reference,
            std::string* error)
        {
            std::error_code filesystemError;
            if (std::filesystem::is_regular_file(targetAbsolute, filesystemError) && !filesystemError)
                return true;
            if (reference.EmbeddedData.empty())
            {
                if (error)
                    *error = "Embedded texture has no image data.";
                return false;
            }

            const std::string format = Lowercase(reference.EmbeddedFormat);
            const std::string extension = Lowercase(targetRelative.extension().string());
            if ((format == "png" || format == "jpg" || format == "jpeg" || format == "bmp" ||
                 format == "tga") &&
                ((extension == ".png" && (format == "png")) ||
                 (extension == ".jpg" && (format == "jpg" || format == "jpeg")) ||
                 (extension == ".bmp" && format == "bmp") ||
                 (extension == ".tga" && format == "tga")))
            {
                return WriteBinaryFile(targetAbsolute, reference.EmbeddedData.data(),
                    reference.EmbeddedData.size(), error);
            }

            int width = 0;
            int height = 0;
            if (format == "raw_rgba8" || (reference.EmbeddedWidth > 0 && reference.EmbeddedHeight > 0 &&
                format == "raw_rgba8"))
            {
                width = reference.EmbeddedWidth;
                height = reference.EmbeddedHeight;
                const std::size_t expected =
                    static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
                if (width <= 0 || height <= 0 || reference.EmbeddedData.size() < expected)
                {
                    if (error)
                        *error = "Embedded raw texture has invalid dimensions or pixel data.";
                    return false;
                }
                const std::filesystem::path pngPath = targetAbsolute.parent_path() /
                    (targetAbsolute.stem().string() + ".png");
                std::error_code createError;
                std::filesystem::create_directories(pngPath.parent_path(), createError);
                if (createError)
                {
                    if (error)
                        *error = "Could not create texture directory " +
                            pngPath.parent_path().string() + ": " + createError.message();
                    return false;
                }
                if (!stbi_write_png(pngPath.string().c_str(), width, height, 4,
                        reference.EmbeddedData.data(), width * 4))
                {
                    if (error)
                        *error = "Could not encode embedded texture to PNG: " + pngPath.string();
                    return false;
                }
                return true;
            }

            // Unknown compressed bytes: decode through stb_image and re-encode as PNG.
            int channels = 0;
            stbi_uc* pixels = stbi_load_from_memory(
                reference.EmbeddedData.data(), static_cast<int>(reference.EmbeddedData.size()),
                &width, &height, &channels, 4);
            if (!pixels || width <= 0 || height <= 0)
            {
                if (pixels)
                    stbi_image_free(pixels);
                if (error)
                    *error = "Could not decode embedded texture '" + reference.Path + "'.";
                return false;
            }
            const std::filesystem::path pngPath = targetAbsolute.parent_path() /
                (targetAbsolute.stem().string() + ".png");
            std::filesystem::create_directories(pngPath.parent_path(), filesystemError);
            if (filesystemError)
            {
                if (pixels)
                    stbi_image_free(pixels);
                if (error)
                    *error = "Could not create texture directory " +
                        pngPath.parent_path().string() + ": " + filesystemError.message();
                return false;
            }
            const bool written = stbi_write_png(pngPath.string().c_str(), width, height, 4,
                pixels, width * 4) != 0;
            stbi_image_free(pixels);
            if (!written)
            {
                if (error)
                    *error = "Could not encode embedded texture to PNG: " + pngPath.string();
                return false;
            }
            return true;
        }
    }

    std::string SanitizeMaterialAssetName(std::string_view value)
    {
        std::string result;
        result.reserve(value.size());
        bool lastUnderscore = false;
        for (const unsigned char character : value)
        {
            if (std::isalnum(character) || character == '-' || character == '_')
            {
                result.push_back(static_cast<char>(character));
                lastUnderscore = character == '_';
            }
            else if (!lastUnderscore && !result.empty())
            {
                result.push_back('_');
                lastUnderscore = true;
            }
        }
        while (!result.empty() && result.back() == '_')
            result.pop_back();
        if (result.empty())
            result = "Material";
        if (result.size() > 64)
            result.resize(64);
        return result;
    }

    std::filesystem::path NormalizeMaterialAssetPath(std::string_view value)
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
            path += ".artmat";
        if (Lowercase(path.extension().string()) != ".artmat")
            return {};
        std::string error;
        if (!ValidateAssetRelativePath(path, &error))
            return {};
        return path.lexically_normal();
    }

    bool EnsureMaterialShaderDefaults(
        AssetRegistry& registry,
        const std::filesystem::path& materialRelativePath,
        MaterialFileData& data,
        std::string* error)
    {
        return EnsureMaterialShaderDefaults(
            registry, DefaultLocationsForRegistry(registry), materialRelativePath, data, error);
    }

    bool EnsureMaterialShaderDefaults(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        const std::filesystem::path& materialRelativePath,
        MaterialFileData& data,
        std::string* error)
    {
        if (!registry.IsInitialized())
        {
            if (error)
                *error = "Asset registry is not initialized with a project root.";
            return false;
        }
        if (data.VertexShader.empty() && data.FragmentShader.empty())
        {
            AssetId defaultMaterial;
            if (!EnsureDefaultPrimitiveMaterial(registry, locations, defaultMaterial, error))
                return false;
            const std::filesystem::path vertexRelative =
                (locations.Shaders / DefaultVertexFileName).lexically_normal();
            const std::filesystem::path fragmentRelative =
                (locations.Shaders / DefaultFragmentFileName).lexically_normal();
            if (const AssetRecord* shaderRecord = registry.FindByPath(vertexRelative))
            {
                data.VertexShader = RelativeReference(
                    registry.GetRoot(), materialRelativePath, shaderRecord->RelativePath);
            }
            if (const AssetRecord* shaderRecord = registry.FindByPath(fragmentRelative))
            {
                data.FragmentShader = RelativeReference(
                    registry.GetRoot(), materialRelativePath, shaderRecord->RelativePath);
            }
            if (data.VertexShader.empty() || data.FragmentShader.empty())
            {
                if (error)
                    *error = "Could not resolve the default lit shader paths.";
                return false;
            }
        }
        else if (data.VertexShader.empty() || data.FragmentShader.empty())
        {
            if (error)
                *error = "Material definitions must specify both vertex and fragment shaders.";
            return false;
        }
        if (error)
            error->clear();
        return true;
    }

    bool CreateMaterialAsset(
        AssetRegistry& registry,
        std::string_view relativePath,
        MaterialFileData& data,
        AssetId& outAsset,
        std::string* error)
    {
        return CreateMaterialAsset(
            registry, DefaultLocationsForRegistry(registry), relativePath, data, outAsset, error);
    }

    bool CreateMaterialAsset(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        std::string_view relativePath,
        MaterialFileData& data,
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
        const std::filesystem::path normalized = NormalizeMaterialAssetPath(relativePath);
        if (normalized.empty())
        {
            if (error)
                *error = "Enter a project-relative .artmat path (for example assets/materials/MyMaterial.artmat).";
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
        if (!EnsureMaterialShaderDefaults(registry, locations, normalized, data, error))
            return false;
        if (!WriteFileContents(absolute, SerializeMaterialFileText(data), error))
            return false;

        std::string message;
        if (!registry.Scan(&message) || !registry.Save(&message))
        {
            if (error)
                *error = "Could not register material " + normalized.generic_string() + ": " + message;
            return false;
        }
        const AssetRecord* record = registry.FindByPath(normalized);
        if (!record || record->Type != AssetType::Material)
        {
            if (error)
                *error = "Created material is not registered as a material asset: " +
                    normalized.generic_string();
            return false;
        }
        outAsset = record->Id;

        ResourceManager validation;
        validation.Initialize(&registry, registry.GetRoot());
        const ResourceHandle handle = validation.LoadAsset<MaterialData>(outAsset, &message);
        if (!handle || !validation.Get<MaterialData>(handle))
        {
            if (error)
                *error = "Created material could not be loaded: " + message;
            return false;
        }
        (void)validation.Release(handle);
        return true;
    }

    bool ReadMaterialAsset(
        const AssetRegistry& registry,
        const AssetId& materialAsset,
        MaterialFileData& data,
        std::string* error)
    {
        data = {};
        if (!registry.IsInitialized())
        {
            if (error)
                *error = "Asset registry is not initialized with a project root.";
            return false;
        }
        const AssetRecord* record = registry.Find(materialAsset);
        if (!record || record->Type != AssetType::Material)
        {
            if (error)
                *error = "The selected asset is not a registered material.";
            return false;
        }
        return ReadMaterialFileData(registry.GetRoot() / record->RelativePath, data, error);
    }

    bool SaveMaterialAsset(
        AssetRegistry& registry,
        const AssetId& materialAsset,
        const MaterialFileData& data,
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
        const AssetRecord* record = registry.Find(materialAsset);
        if (!record || record->Type != AssetType::Material)
        {
            if (error)
                *error = "The selected asset is not a registered material.";
            return false;
        }
        if (data.VertexShader.empty() || data.FragmentShader.empty())
        {
            if (error)
                *error = "Material definitions must specify vertex and fragment shaders.";
            return false;
        }
        if (!std::isfinite(data.Metallic) || !std::isfinite(data.Roughness) ||
            !std::isfinite(data.Opacity) || data.Metallic < 0.0f || data.Metallic > 1.0f ||
            data.Roughness < 0.0f || data.Roughness > 1.0f || data.Opacity < 0.0f ||
            data.Opacity > 1.0f)
        {
            if (error)
                *error = "Metallic, roughness, and opacity must be between 0 and 1.";
            return false;
        }

        const std::filesystem::path absolute = registry.GetRoot() / record->RelativePath;
        if (!WriteFileContents(absolute, SerializeMaterialFileText(data), error))
            return false;

        std::string message;
        if (!registry.Scan(&message) || !registry.Save(&message))
        {
            if (error)
                *error = "Could not refresh the asset registry after saving material: " + message;
            return false;
        }
        ResourceManager validation;
        validation.Initialize(&registry, registry.GetRoot());
        const ResourceHandle handle = validation.LoadAsset<MaterialData>(materialAsset, &message);
        if (!handle || !validation.Get<MaterialData>(handle))
        {
            if (error)
                *error = "Saved material could not be loaded: " + message;
            return false;
        }
        (void)validation.Release(handle);
        return true;
    }

    std::filesystem::path ResolveProjectTexturePath(
        const std::filesystem::path& materialRelativePath,
        const std::filesystem::path& materialTextureReference,
        const std::filesystem::path& projectRoot)
    {
        if (materialTextureReference.empty())
            return {};
        std::filesystem::path candidate = materialTextureReference;
        if (candidate.is_relative())
            candidate = (materialRelativePath.parent_path() / candidate).lexically_normal();
        else
            candidate = candidate.lexically_normal();
        std::filesystem::path relative;
        if (!IsWithinRoot(projectRoot, projectRoot / candidate, relative))
            return {};
        return relative;
    }

    bool ImportModelTexture(
        AssetRegistry& registry,
        const std::filesystem::path& modelRelativePath,
        const std::filesystem::path& materialRelativePath,
        std::size_t materialIndex,
        const std::string_view semantic,
        const TextureReference& reference,
        std::filesystem::path& outTextureReference,
        std::string* error)
    {
        return ImportModelTexture(
            registry, DefaultLocationsForRegistry(registry), modelRelativePath, materialRelativePath,
            materialIndex, semantic, reference, outTextureReference, error);
    }

    bool ImportModelTexture(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        const std::filesystem::path& modelRelativePath,
        const std::filesystem::path& materialRelativePath,
        std::size_t materialIndex,
        const std::string_view semantic,
        const TextureReference& reference,
        std::filesystem::path& outTextureReference,
        std::string* error)
    {
        outTextureReference.clear();
        if (!registry.IsInitialized())
        {
            if (error)
                *error = "Asset registry is not initialized with a project root.";
            return false;
        }
        const std::filesystem::path root = registry.GetRoot();
        const std::string modelStem = SanitizeMaterialAssetName(modelRelativePath.stem().string());
        const std::string semanticName = SanitizeMaterialAssetName(std::string{semantic});
        const std::string textureStem = modelStem + "_" + std::to_string(materialIndex) + "_" + semanticName;

        std::filesystem::path textureRelative;
        if (reference.IsEmbedded())
        {
            int width = 0;
            int height = 0;
            std::string extension = EmbeddedExtension(reference, width, height);
            if (extension.empty())
            {
                if (error)
                    *error = "Embedded texture '" + reference.Path + "' uses an unsupported format.";
                return false;
            }
            if (reference.EmbeddedFormat == "raw_rgba8" ||
                (reference.EmbeddedFormat.empty() ? !extension.empty() : false))
                extension = ".png";
            textureRelative = locations.ImportedTextures() / (textureStem + extension);
            const std::filesystem::path absolute = root / textureRelative;
            std::error_code filesystemError;
            if (!std::filesystem::is_regular_file(absolute, filesystemError) || filesystemError)
            {
                if (!ExtractEmbeddedTexture(absolute, textureRelative, reference, error))
                    return false;
            }
        }
        else
        {
            std::filesystem::path source = reference.Path;
            if (!source.is_absolute())
            {
                const std::filesystem::path modelDirectory = (root / modelRelativePath).parent_path();
                std::error_code filesystemError;
                const std::filesystem::path besideModel = (modelDirectory / source).lexically_normal();
                if (std::filesystem::is_regular_file(besideModel, filesystemError) && !filesystemError)
                    source = besideModel;
                else if (std::filesystem::is_regular_file(root / source, filesystemError) && !filesystemError)
                    source = root / source;
                else
                    source.clear();
            }
            std::error_code filesystemError;
            if (source.empty() || !std::filesystem::is_regular_file(source, filesystemError) || filesystemError)
            {
                if (error)
                    *error = "Referenced texture '" + reference.Path + "' could not be found.";
                return false;
            }

            std::filesystem::path projectRelative;
            if (IsWithinRoot(root, source, projectRelative))
            {
                textureRelative = projectRelative;
            }
            else
            {
                const std::string extension = Lowercase(source.extension().string());
                textureRelative = locations.ImportedTextures() /
                    (textureStem + (extension.empty() ? ".png" : extension));
                const std::filesystem::path destination = root / textureRelative;
                std::error_code existsError;
                if (!std::filesystem::is_regular_file(destination, existsError) || existsError)
                {
                    if (!std::filesystem::copy_file(source, destination,
                            std::filesystem::copy_options::overwrite_existing, existsError))
                    {
                        if (error)
                            *error = "Could not copy texture '" + source.string() + "': " +
                                existsError.message();
                        return false;
                    }
                }
            }
        }

        outTextureReference = RelativeReference(root, materialRelativePath, textureRelative);
        return true;
    }

    bool PrepareImportedModelMaterials(
        AssetRegistry& registry,
        const std::filesystem::path& modelRelativePath,
        const ModelData& model,
        const AssetId& fallbackMaterial,
        std::vector<AssetId>& outMaterials,
        std::string* error)
    {
        return PrepareImportedModelMaterials(
            registry, DefaultLocationsForRegistry(registry), modelRelativePath, model,
            fallbackMaterial, outMaterials, error);
    }

    bool PrepareImportedModelMaterials(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        const std::filesystem::path& modelRelativePath,
        const ModelData& model,
        const AssetId& fallbackMaterial,
        std::vector<AssetId>& outMaterials,
        std::string* error)
    {
        outMaterials.clear();
        if (!registry.IsInitialized())
        {
            if (error)
                *error = "Asset registry is not initialized with a project root.";
            return false;
        }
        outMaterials.assign(model.Materials.size(), fallbackMaterial);
        if (model.Materials.empty())
            return true;

        const std::filesystem::path root = registry.GetRoot();
        const std::string modelStem = SanitizeMaterialAssetName(modelRelativePath.stem().string());
        std::vector<std::filesystem::path> materialPaths;
        std::vector<MaterialFileData> definitions;
        materialPaths.reserve(model.Materials.size());
        definitions.reserve(model.Materials.size());

        for (std::size_t index = 0; index < model.Materials.size(); ++index)
        {
            const ModelMaterial& source = model.Materials[index];
            const std::string materialName = SanitizeMaterialAssetName(
                source.Name.empty() ? "Material" : source.Name);
            const std::filesystem::path materialRelative =
                locations.ImportedMaterials() /
                (modelStem + "_" + std::to_string(index) + "_" + materialName + ".artmat");
            materialPaths.push_back(materialRelative);
            definitions.push_back({});
            MaterialFileData& definition = definitions.back();
            if (!EnsureMaterialShaderDefaults(registry, locations, materialRelative, definition, error))
                return false;
            definition.Tint = {source.BaseColor.r, source.BaseColor.g,
                source.BaseColor.b, source.BaseColor.a};
            definition.Emissive = {source.EmissiveColor.r, source.EmissiveColor.g,
                source.EmissiveColor.b, source.EmissiveColor.a};
            definition.Metallic = std::clamp(std::isfinite(source.Metallic) ? source.Metallic : 0.0f, 0.0f, 1.0f);
            definition.Roughness = std::clamp(std::isfinite(source.Roughness) ? source.Roughness : 1.0f, 0.0f, 1.0f);
            definition.Opacity = std::clamp(std::isfinite(source.Opacity) ? source.Opacity : 1.0f, 0.0f, 1.0f);

            if (const TextureReference* texture = PickTexture(
                    source, {"base_color", "diffuse"}))
            {
                std::filesystem::path referencePath;
                std::string textureError;
                if (ImportModelTexture(registry, locations, modelRelativePath, materialRelative, index,
                        "basecolor", *texture, referencePath, &textureError))
                {
                    definition.Texture = referencePath;
                }
            }
            if (const TextureReference* normal = PickTexture(
                    source, {"normal", "normal_camera"}))
            {
                std::filesystem::path referencePath;
                std::string normalError;
                if (ImportModelTexture(registry, locations, modelRelativePath, materialRelative, index,
                        "normal", *normal, referencePath, &normalError))
                {
                    definition.NormalMap = referencePath;
                }
            }
        }

        // Write a material only when no file exists yet so user edits to imported materials are
        // preserved across repeated spawns. Newly extracted textures are always left on disk.
        for (std::size_t index = 0; index < definitions.size(); ++index)
        {
            const std::filesystem::path absolute = root / materialPaths[index];
            std::error_code filesystemError;
            if (std::filesystem::is_regular_file(absolute, filesystemError) && !filesystemError)
                continue;
            if (!WriteFileContents(absolute, SerializeMaterialFileText(definitions[index]), error))
                return false;
        }

        std::string message;
        if (!registry.Scan(&message) || !registry.Save(&message))
        {
            if (error)
                *error = "Could not register imported model materials: " + message;
            return false;
        }
        for (std::size_t index = 0; index < materialPaths.size(); ++index)
        {
            const AssetRecord* record = registry.FindByPath(materialPaths[index]);
            if (!record || record->Type != AssetType::Material)
            {
                if (error)
                    *error = "Imported material is not registered as a material asset: " +
                        materialPaths[index].generic_string();
                return false;
            }
            outMaterials[index] = record->Id;
        }

        ResourceManager validation;
        validation.Initialize(&registry, root);
        for (std::size_t index = 0; index < outMaterials.size(); ++index)
        {
            const ResourceHandle handle = validation.LoadAsset<MaterialData>(outMaterials[index], &message);
            if (!handle || !validation.Get<MaterialData>(handle))
            {
                if (error)
                    *error = "Imported material '" + materialPaths[index].generic_string() +
                        "' could not be loaded: " + message;
                return false;
            }
            (void)validation.Release(handle);
        }
        (void)modelStem;
        (void)DefaultMaterialFileName;
        return true;
    }

    bool IsDefaultMaterialAsset(
        const AssetRegistry& registry,
        const AssetId& materialAsset) noexcept
    {
        if (!registry.IsInitialized() || !materialAsset.IsValid())
            return false;
        const AssetRecord* record = registry.Find(materialAsset);
        if (!record || record->Type != AssetType::Material)
            return false;
        return Lowercase(record->RelativePath.filename().string()) == Lowercase(DefaultMaterialFileName);
    }

    std::size_t CountSceneMaterialReferences(
        const Scene& scene,
        const AssetId& materialAsset) noexcept
    {
        if (!materialAsset.IsValid())
            return 0;
        std::size_t count = 0;
        const auto& registry = scene.GetRegistry();
        registry.Each<RenderableComponent>([&](Entity, const RenderableComponent& renderable) {
            if (renderable.Material == materialAsset)
                ++count;
        });
        return count;
    }

    std::filesystem::path GenerateUniqueMaterialPath(
        const AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        std::string_view baseName)
    {
        const std::string stem = SanitizeMaterialAssetName(baseName.empty() ? "Material" : baseName);
        const std::filesystem::path folder = locations.Materials.empty()
            ? std::filesystem::path{"assets/materials"}
            : locations.Materials;
        const std::filesystem::path root = registry.GetRoot();
        std::error_code ec;
        for (int suffix = 1; suffix < 10000; ++suffix)
        {
            const std::string fileName = (suffix == 1)
                ? (stem + ".artmat")
                : (stem + "_" + std::to_string(suffix) + ".artmat");
            const std::filesystem::path candidate = (folder / fileName).lexically_normal();
            const bool existsOnDisk = registry.IsInitialized() &&
                std::filesystem::exists(root / candidate, ec);
            if (!existsOnDisk && !registry.FindByPath(candidate))
                return candidate;
        }
        return (folder / (stem + "_Unique.artmat")).lexically_normal();
    }

    bool MakeMaterialUnique(
        AssetRegistry& registry,
        const ProjectResourceLocations& locations,
        const AssetId& sourceMaterial,
        std::string_view preferredName,
        AssetId& outUniqueMaterial,
        const MaterialFileData* overrideData,
        std::string* error)
    {
        outUniqueMaterial = {};
        if (error)
            error->clear();
        if (!registry.IsInitialized())
        {
            if (error)
                *error = "Asset registry is not initialized with a project root.";
            return false;
        }
        const AssetRecord* sourceRecord = registry.Find(sourceMaterial);
        if (!sourceRecord || sourceRecord->Type != AssetType::Material)
        {
            if (error)
                *error = "The source asset is not a registered material.";
            return false;
        }

        MaterialFileData copyData;
        if (overrideData)
        {
            copyData = *overrideData;
        }
        else if (!ReadMaterialAsset(registry, sourceMaterial, copyData, error))
        {
            return false;
        }

        const std::filesystem::path root = registry.GetRoot();
        const std::string fallbackStem = sourceRecord->RelativePath.stem().string() + "_Unique";
        const std::string baseName = preferredName.empty() ? fallbackStem : std::string{preferredName};
        const std::filesystem::path destinationRelative =
            GenerateUniqueMaterialPath(registry, locations, baseName);

        // Preserve shader/texture links when the unique material lives in a different folder.
        const auto rebindReference = [&](std::filesystem::path& ref) {
            if (ref.empty() || ref.is_absolute())
                return;
            const std::filesystem::path resolved =
                ResolveMaterialFilePath(sourceRecord->RelativePath, ref);
            std::filesystem::path insideProject;
            if (IsWithinRoot(root, root / resolved, insideProject))
                ref = RelativeReference(root, destinationRelative, insideProject);
        };
        rebindReference(copyData.VertexShader);
        rebindReference(copyData.FragmentShader);
        rebindReference(copyData.Texture);
        rebindReference(copyData.NormalMap);

        return CreateMaterialAsset(
            registry, locations, destinationRelative.generic_string(), copyData, outUniqueMaterial, error);
    }
}
