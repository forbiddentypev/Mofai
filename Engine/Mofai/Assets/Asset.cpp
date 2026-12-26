#include "Asset.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <random>
#include <thread>

namespace Mofai
{
    namespace
    {
        constexpr std::string_view HexDigits = "0123456789abcdef";

        std::mt19937_64& Generator()
        {
            thread_local std::mt19937_64 generator = [] {
                std::random_device device;
                const auto now = static_cast<std::uint64_t>(
                    std::chrono::high_resolution_clock::now().time_since_epoch().count());
                const auto threadSeed = static_cast<std::uint64_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
                std::seed_seq seed{
                    device(),
                    device(),
                    device(),
                    device(),
                    static_cast<std::uint32_t>(now),
                    static_cast<std::uint32_t>(now >> 32),
                    static_cast<std::uint32_t>(threadSeed),
                    static_cast<std::uint32_t>(threadSeed >> 32)
                };
                return std::mt19937_64(seed);
            }();
            return generator;
        }

        int HexValue(char character) noexcept
        {
            if (character >= '0' && character <= '9')
                return character - '0';
            if (character >= 'a' && character <= 'f')
                return character - 'a' + 10;
            if (character >= 'A' && character <= 'F')
                return character - 'A' + 10;
            return -1;
        }
    }

    AssetId AssetId::Generate()
    {
        auto& generator = Generator();
        const std::uint64_t high = generator();
        const std::uint64_t low = generator();

        std::array<std::uint8_t, 16> bytes{};
        for (std::size_t index = 0; index < 8; ++index)
        {
            const std::size_t shift = (7 - index) * 8;
            bytes[index] = static_cast<std::uint8_t>((high >> shift) & 0xffu);
            bytes[index + 8] = static_cast<std::uint8_t>((low >> shift) & 0xffu);
        }

        // RFC 4122 version 4 and variant bits.
        bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0fu) | 0x40u);
        bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3fu) | 0x80u);
        return AssetId(bytes);
    }

    std::optional<AssetId> AssetId::Parse(std::string_view text) noexcept
    {
        if (text.size() != 36)
            return std::nullopt;
        if (text[8] != '-' || text[13] != '-' || text[18] != '-' || text[23] != '-')
            return std::nullopt;

        std::array<std::uint8_t, 16> bytes{};
        std::size_t byteIndex = 0;
        for (std::size_t index = 0; index < text.size();)
        {
            if (text[index] == '-')
            {
                ++index;
                continue;
            }
            if (byteIndex >= bytes.size())
                return std::nullopt;
            const int high = HexValue(text[index]);
            const int low = index + 1 < text.size() ? HexValue(text[index + 1]) : -1;
            if (high < 0 || low < 0)
                return std::nullopt;
            bytes[byteIndex++] = static_cast<std::uint8_t>((high << 4) | low);
            index += 2;
        }
        if (byteIndex != bytes.size())
            return std::nullopt;

        AssetId id(bytes);
        if (!id.IsValid())
            return std::nullopt;
        return id;
    }

    bool AssetId::IsValid() const noexcept
    {
        return std::any_of(m_Bytes.begin(), m_Bytes.end(), [](std::uint8_t byte) { return byte != 0; });
    }

    std::string AssetId::ToString() const
    {
        if (!IsValid())
            return {};

        std::string result;
        result.reserve(36);
        for (std::size_t index = 0; index < m_Bytes.size(); ++index)
        {
            if (index == 4 || index == 6 || index == 8 || index == 10)
                result.push_back('-');
            result.push_back(HexDigits[m_Bytes[index] >> 4]);
            result.push_back(HexDigits[m_Bytes[index] & 0x0fu]);
        }
        return result;
    }

    std::size_t AssetId::GetHash() const noexcept
    {
        // FNV-1a over the 16 UUID bytes, independent of the canonical text formatting.
        std::uint64_t hash = 14695981039346656037ull;
        for (const std::uint8_t byte : m_Bytes)
        {
            hash ^= byte;
            hash *= 1099511628211ull;
        }
        return static_cast<std::size_t>(hash);
    }

    AssetType ClassifyAssetType(const std::filesystem::path& path)
    {
        std::string extension = path.extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) {
            return static_cast<char>(std::tolower(character));
        });
        if (extension == ".scene") return AssetType::Scene;
        if (extension == ".vert" || extension == ".frag" || extension == ".glsl") return AssetType::Shader;
        if (extension == ".artmat") return AssetType::Material;
        if (extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
            extension == ".bmp" || extension == ".tga" || extension == ".ppm") return AssetType::Texture;
        if (extension == ".obj" || extension == ".fbx" || extension == ".gltf" ||
            extension == ".glb" || extension == ".dae" || extension == ".stl" ||
            extension == ".ply" || extension == ".3ds")
            return AssetType::Model;
        if (extension == ".wav" || extension == ".ogg" || extension == ".mp3") return AssetType::Audio;
        if (extension == ".ttf" || extension == ".otf") return AssetType::Font;
        if (extension == ".cpp" || extension == ".cxx" || extension == ".cc" ||
            extension == ".c" || extension == ".h" || extension == ".hpp" ||
            extension == ".hh" || extension == ".inl") return AssetType::Script;
        if (extension == ".txt") return AssetType::Text;
        if (extension == ".actionmap") return AssetType::ActionMap;
        return AssetType::Unknown;
    }

    bool ValidateAssetRelativePath(const std::filesystem::path& relativePath, std::string* error)
    {
        if (error)
            error->clear();
        if (relativePath.empty())
        {
            if (error)
                *error = "Asset path cannot be empty.";
            return false;
        }
        if (relativePath.is_absolute() || relativePath.has_root_name() || relativePath.has_root_directory())
        {
            if (error)
                *error = "Asset path must be relative to the project root: " + relativePath.generic_string();
            return false;
        }

        for (const auto& component : relativePath)
        {
            if (component == "..")
            {
                if (error)
                    *error = "Asset path cannot contain parent traversal: " + relativePath.generic_string();
                return false;
            }
        }

        const std::string text = relativePath.generic_string();
        if (text.find_first_of("\r\n\0", 0, 3) != std::string::npos)
        {
            if (error)
                *error = "Asset path cannot contain line breaks or null characters.";
            return false;
        }

        const auto normalized = relativePath.lexically_normal();
        if (normalized.empty() || normalized == "." || normalized == std::filesystem::path{})
        {
            if (error)
                *error = "Asset path must identify a file below the project root: " + relativePath.generic_string();
            return false;
        }
        return true;
    }

    std::filesystem::path NormalizeAssetRelativePath(const std::filesystem::path& relativePath)
    {
        return relativePath.lexically_normal();
    }
}
