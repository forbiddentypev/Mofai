#pragma once

#include <array>
#include <compare>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai
{
    enum class AssetType
    {
        Unknown,
        Scene,
        Shader,
        Material,
        Texture,
        Model,
        Audio,
        Font,
        Script,
        Text,
        ActionMap
    };

    [[nodiscard]] constexpr std::string_view AssetTypeToString(AssetType type) noexcept
    {
        switch (type)
        {
            case AssetType::Unknown: return "unknown";
            case AssetType::Scene: return "scene";
            case AssetType::Shader: return "shader";
            case AssetType::Material: return "material";
            case AssetType::Texture: return "texture";
            case AssetType::Model: return "model";
            case AssetType::Audio: return "audio";
            case AssetType::Font: return "font";
            case AssetType::Script: return "script";
            case AssetType::Text: return "text";
            case AssetType::ActionMap: return "actionmap";
        }
        return "unknown";
    }

    [[nodiscard]] inline std::optional<AssetType> ParseAssetType(std::string_view value) noexcept
    {
        for (AssetType type : {
                 AssetType::Unknown,
                 AssetType::Scene,
                 AssetType::Shader,
                 AssetType::Material,
                 AssetType::Texture,
                 AssetType::Model,
                 AssetType::Audio,
                 AssetType::Font,
                 AssetType::Script,
                 AssetType::Text,
                 AssetType::ActionMap
             })
        {
            if (value == AssetTypeToString(type))
                return type;
        }
        return std::nullopt;
    }

    // A 128-bit UUID (version 4 layout when generated). The all-zero value is invalid.
    class AssetId
    {
    public:
        AssetId() noexcept = default;

        [[nodiscard]] static AssetId Generate();
        [[nodiscard]] static std::optional<AssetId> Parse(std::string_view text) noexcept;

        [[nodiscard]] bool IsValid() const noexcept;
        [[nodiscard]] std::string ToString() const;
        [[nodiscard]] std::size_t GetHash() const noexcept;

        [[nodiscard]] auto operator<=>(const AssetId&) const noexcept = default;

    private:
        explicit AssetId(std::array<std::uint8_t, 16> bytes) noexcept : m_Bytes(bytes) {}

        std::array<std::uint8_t, 16> m_Bytes{};
    };

    // Logical source asset identity and persisted metadata. RelativePath is always relative to the project root.
    struct AssetRecord
    {
        AssetId Id;
        std::filesystem::path RelativePath;
        AssetType Type = AssetType::Unknown;
        std::uintmax_t Size = 0;
        std::uint64_t ContentHash = 0;
        std::int64_t LastWriteMarker = 0;
        std::vector<AssetId> Dependencies;
    };

    // Classifies common asset extensions case-insensitively. Unknown extensions map to AssetType::Unknown.
    [[nodiscard]] AssetType ClassifyAssetType(const std::filesystem::path& path);

    // Rejects absolute paths, drive/root names, traversal (".."), empty paths, and line-breaking characters.
    [[nodiscard]] bool ValidateAssetRelativePath(
        const std::filesystem::path& relativePath,
        std::string* error = nullptr);

    [[nodiscard]] std::filesystem::path NormalizeAssetRelativePath(const std::filesystem::path& relativePath);
}

namespace std
{
    template <>
    struct hash<Mofai::AssetId>
    {
        std::size_t operator()(const Mofai::AssetId& id) const noexcept
        {
            return id.GetHash();
        }
    };
}
