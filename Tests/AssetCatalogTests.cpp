#include <Assets/Assets.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
    std::filesystem::path AssetTestRoot()
    {
        return std::filesystem::temp_directory_path() / "mofai_asset_catalog_tests";
    }

    void WriteFile(const std::filesystem::path& path, const char* contents)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary);
        output << contents;
    }
}

TEST_CASE("Asset catalog scans files in deterministic order and classifies common types")
{
    const auto root = AssetTestRoot();
    std::error_code filesystemError;
    std::filesystem::remove_all(root, filesystemError);
    WriteFile(root / "textures/brick.PNG", "texture");
    WriteFile(root / "materials/paint.artmat", "material");
    WriteFile(root / "notes/readme.txt", "unknown");
    WriteFile(root / "scripts/GameMode.cpp", "int main() { return 0; }");

    Mofai::AssetCatalog catalog;
    std::string error;
    REQUIRE(catalog.Scan(root, &error));
    REQUIRE(error.empty());
    REQUIRE(catalog.GetRoot() == std::filesystem::canonical(root));
    REQUIRE(catalog.GetAssets().size() == 4);
    REQUIRE(catalog.GetAssets()[0].RelativePath.generic_string() == "materials/paint.artmat");
    REQUIRE(catalog.GetAssets()[1].RelativePath.generic_string() == "notes/readme.txt");
    REQUIRE(catalog.GetAssets()[2].RelativePath.generic_string() == "scripts/GameMode.cpp");
    REQUIRE(catalog.GetAssets()[3].RelativePath.generic_string() == "textures/brick.PNG");
    REQUIRE(catalog.GetAssets()[0].Type == Mofai::AssetType::Material);
    REQUIRE(catalog.GetAssets()[1].Type == Mofai::AssetType::Text);
    REQUIRE(catalog.GetAssets()[2].Type == Mofai::AssetType::Script);
    REQUIRE(catalog.GetAssets()[3].Type == Mofai::AssetType::Texture);
    REQUIRE(catalog.GetAssets()[3].Size == 7);

    const auto* found = catalog.Find("textures/./brick.PNG");
    REQUIRE(found != nullptr);
    REQUIRE(found->Type == Mofai::AssetType::Texture);
    REQUIRE(catalog.Find("../outside.png") == nullptr);
    REQUIRE(catalog.Find(root / "textures/brick.PNG") == nullptr);

    std::filesystem::remove_all(root, filesystemError);
}

TEST_CASE("Default asset ignore rules cover Mofai and legacy Artnae project metadata")
{
    const Mofai::AssetIgnoreRules rules;
    auto contains = [](const std::vector<std::string>& values, const std::string& value) {
        return std::find(values.begin(), values.end(), value) != values.end();
    };
    REQUIRE(contains(rules.IgnoredDirectoryNames, ".mofai"));
    REQUIRE(contains(rules.IgnoredDirectoryNames, ".artnae"));
    REQUIRE(contains(rules.IgnoredFileExtensions, ".mofai"));
    REQUIRE(contains(rules.IgnoredFileExtensions, ".art"));
}

TEST_CASE("Failed asset scans preserve the last valid catalog until it is cleared")
{
    const auto root = AssetTestRoot();
    std::error_code filesystemError;
    std::filesystem::remove_all(root, filesystemError);
    WriteFile(root / "scene.scene", "scene");

    Mofai::AssetCatalog catalog;
    REQUIRE(catalog.Scan(root));
    REQUIRE(catalog.GetAssets().size() == 1);
    const auto validRoot = catalog.GetRoot();

    std::string error;
    REQUIRE_FALSE(catalog.Scan(root / "missing", &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(catalog.GetRoot() == validRoot);
    REQUIRE(catalog.GetAssets().size() == 1);
    REQUIRE(catalog.Find("scene.scene") != nullptr);

    catalog.Clear();
    REQUIRE(catalog.GetRoot().empty());
    REQUIRE(catalog.GetAssets().empty());
    std::filesystem::remove_all(root, filesystemError);
}
