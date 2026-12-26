#include <Assets/Assets.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    std::filesystem::path RegistryTestRoot(const char* name)
    {
        return std::filesystem::temp_directory_path() / (std::string{"mofai_asset_registry_tests_"} + name);
    }

    void ResetRoot(const std::filesystem::path& root)
    {
        std::error_code error;
        std::filesystem::remove_all(root, error);
        std::filesystem::create_directories(root, error);
    }

    void WriteText(const std::filesystem::path& path, std::string_view contents)
    {
        if (!path.parent_path().empty())
            std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    }

    std::string ReadText(const std::filesystem::path& path)
    {
        std::ifstream input(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    }

    std::uint64_t HashText(std::string_view text)
    {
        return Mofai::HashBytes(std::as_bytes(std::span{text.data(), text.size()}));
    }

    bool Contains(const std::vector<std::string>& values, std::string_view needle)
    {
        return std::any_of(values.begin(), values.end(), [needle](const std::string& value) {
            return value.find(needle) != std::string::npos;
        });
    }

    bool ContainsId(const std::vector<Mofai::AssetId>& ids, const Mofai::AssetId& id)
    {
        return std::find(ids.begin(), ids.end(), id) != ids.end();
    }

    void WriteValidShaderPair(const std::filesystem::path& root)
    {
        WriteText(root / "shaders/mesh.vert", "void main() {}");
        WriteText(root / "shaders/mesh.frag", "void main() {}");
    }
}

TEST_CASE("Asset registry scans an empty project root and records files deterministically")
{
    const auto root = RegistryTestRoot("empty_and_order");
    ResetRoot(root);
    WriteText(root / "z.txt", "z");
    WriteText(root / "a/first.png", "a");

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(registry.GetRecords().size() == 2);
    REQUIRE(registry.GetRecords()[0].RelativePath.generic_string() == "a/first.png");
    REQUIRE(registry.GetRecords()[1].RelativePath.generic_string() == "z.txt");
    REQUIRE(registry.GetWarnings().empty());
    REQUIRE(registry.Save(&error));
    REQUIRE(error.empty());

    ResetRoot(root);
    Mofai::AssetRegistry emptyRegistry;
    REQUIRE(emptyRegistry.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(emptyRegistry.GetRecords().empty());
    REQUIRE(emptyRegistry.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(emptyRegistry.GetRecords().empty());
    REQUIRE(emptyRegistry.GetWarnings().empty());
    REQUIRE_FALSE(emptyRegistry.IsDirty());

    std::filesystem::remove_all(root);
}

TEST_CASE("Asset catalog honors default ignore rules and custom rules")
{
    const auto root = RegistryTestRoot("catalog_ignore");
    ResetRoot(root);
    WriteText(root / "assets/visible.png", "visible");
    WriteText(root / "assets/.hidden.png", "hidden");
    WriteText(root / ".roothidden", "hidden");
    WriteText(root / ".mofai/assets.artdb", "db");
    WriteText(root / ".git/config", "git");
    WriteText(root / "build/out.cpp", "build");
    WriteText(root / "bin/tool", "bin");
    WriteText(root / "obj/file.o", "obj");
    WriteText(root / "sub/build/nested.cpp", "nested-build");
    WriteText(root / "sub/.secret/file.txt", "secret");
    WriteText(root / "sub/keep.txt", "keep");
    WriteText(root / "Project.mofai", "project");

    Mofai::AssetCatalog catalog;
    std::string error;
    REQUIRE(catalog.Scan(root, &error));
    REQUIRE(error.empty());
    REQUIRE(catalog.GetAssets().size() == 2);
    REQUIRE(catalog.GetAssets()[0].RelativePath.generic_string() == "assets/visible.png");
    REQUIRE(catalog.GetAssets()[0].Type == Mofai::AssetType::Texture);
    REQUIRE(catalog.GetAssets()[1].RelativePath.generic_string() == "sub/keep.txt");
    REQUIRE(catalog.GetAssets()[1].Type == Mofai::AssetType::Text);

    Mofai::AssetIgnoreRules customRules;
    customRules.IgnoredDirectoryNames.clear();
    customRules.IgnoreHiddenEntries = false;
    REQUIRE(catalog.Scan(root, customRules, &error));
    REQUIRE(error.empty());
    REQUIRE(catalog.GetAssets().size() == 11);
    REQUIRE(catalog.Find("build/out.cpp") != nullptr);
    REQUIRE(catalog.Find(".roothidden") != nullptr);
    REQUIRE(catalog.Find("Project.mofai") == nullptr);
    REQUIRE(catalog.GetIgnoreRules().IgnoreHiddenEntries == false);

    // Clearing the extension ignore list lets .mofai files appear; defaults exclude them as project metadata.
    customRules.IgnoredFileExtensions.clear();
    REQUIRE(catalog.Scan(root, customRules, &error));
    REQUIRE(catalog.GetAssets().size() == 12);
    REQUIRE(catalog.Find("Project.mofai") != nullptr);

    std::filesystem::remove_all(root);
}

TEST_CASE("Asset registry scan assigns stable GUIDs and reuses hashes until files change")
{
    const auto root = RegistryTestRoot("stable_ids");
    ResetRoot(root);
    WriteText(root / "textures/a.png", "alpha-content");
    WriteText(root / "scripts/main.cpp", "int main() { return 0; }");

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(error.empty());
    REQUIRE(registry.IsInitialized());
    REQUIRE_FALSE(registry.IsDirty());
    REQUIRE(registry.GetDatabasePath() == std::filesystem::canonical(root) / ".mofai/assets.artdb");
    REQUIRE(registry.GetRecords().empty());

    REQUIRE(registry.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(registry.IsDirty());
    REQUIRE(registry.GetRecords().size() == 2);
    REQUIRE(registry.GetWarnings().empty());

    const Mofai::AssetRecord* texture = registry.FindByPath("textures/a.png");
    const Mofai::AssetRecord* script = registry.FindByPath("scripts/main.cpp");
    REQUIRE(texture != nullptr);
    REQUIRE(script != nullptr);
    REQUIRE(texture->Id.IsValid());
    REQUIRE(script->Id.IsValid());
    REQUIRE(texture->Id != script->Id);
    REQUIRE(texture->Type == Mofai::AssetType::Texture);
    REQUIRE(script->Type == Mofai::AssetType::Script);
    REQUIRE(texture->Size == std::string_view{"alpha-content"}.size());
    REQUIRE(texture->ContentHash == HashText("alpha-content"));
    REQUIRE(script->ContentHash == HashText("int main() { return 0; }"));

    const Mofai::AssetId textureId = texture->Id;
    const Mofai::AssetId scriptId = script->Id;
    const auto databasePath = registry.GetDatabasePath();

    REQUIRE(registry.Save(&error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(registry.IsDirty());
    REQUIRE(std::filesystem::is_regular_file(databasePath));
    REQUIRE_FALSE(std::filesystem::exists(databasePath.string() + ".tmp"));

    Mofai::AssetRegistry loaded;
    REQUIRE(loaded.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(loaded.IsDirty());
    REQUIRE(loaded.GetRecords().size() == 2);
    REQUIRE(loaded.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(loaded.IsDirty());
    REQUIRE(loaded.Find(textureId) != nullptr);
    REQUIRE(loaded.Find(textureId)->ContentHash == HashText("alpha-content"));
    REQUIRE(loaded.Find(scriptId) != nullptr);

    // Editing a file in place keeps its GUID but refreshes size, hash, and write marker.
    WriteText(root / "textures/a.png", "alpha-content-updated");
    REQUIRE(loaded.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(loaded.IsDirty());
    REQUIRE(loaded.GetRecords().size() == 2);
    const Mofai::AssetRecord* updated = loaded.Find(textureId);
    REQUIRE(updated != nullptr);
    REQUIRE(updated->RelativePath.generic_string() == "textures/a.png");
    REQUIRE(updated->Size == std::string_view{"alpha-content-updated"}.size());
    REQUIRE(updated->ContentHash == HashText("alpha-content-updated"));
    REQUIRE(updated->ContentHash != texture->ContentHash);

    // Deleting a file removes its record on rescan.
    std::filesystem::remove(root / "scripts/main.cpp");
    REQUIRE(loaded.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(loaded.Find(scriptId) == nullptr);
    REQUIRE(loaded.GetRecords().size() == 1);
    REQUIRE(loaded.Find(textureId) != nullptr);

    std::filesystem::remove_all(root);
}

TEST_CASE("Asset registry recovers GUIDs for unique external moves and rejects ambiguous matches")
{
    const auto root = RegistryTestRoot("external_moves");
    ResetRoot(root);
    WriteText(root / "a.bin", "unique-one");
    WriteText(root / "b.bin", "unique-two");
    WriteText(root / "c.bin", "duplicate");
    WriteText(root / "d.bin", "duplicate");
    WriteText(root / "e.bin", "one-to-many");

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(registry.GetRecords().size() == 5);
    const Mofai::AssetId aId = registry.FindByPath("a.bin")->Id;
    const Mofai::AssetId bId = registry.FindByPath("b.bin")->Id;
    const Mofai::AssetId cId = registry.FindByPath("c.bin")->Id;
    const Mofai::AssetId dId = registry.FindByPath("d.bin")->Id;
    const Mofai::AssetId eId = registry.FindByPath("e.bin")->Id;
    REQUIRE(registry.Save(&error));

    // Unique external move with unchanged content keeps the GUID.
    std::filesystem::create_directories(root / "moved");
    std::filesystem::rename(root / "a.bin", root / "moved/a-renamed.bin");

    // Unique old file moved and modified externally gets a new GUID.
    std::filesystem::rename(root / "b.bin", root / "moved/b-renamed.bin");
    WriteText(root / "moved/b-renamed.bin", "unique-two-but-longer-and-changed");

    // Two identical old files leave one new file ambiguous -> new GUID.
    std::filesystem::rename(root / "c.bin", root / "c-renamed.bin");
    std::filesystem::remove(root / "d.bin");

    // One old file moved/copied to two identical new files -> ambiguous -> new GUIDs.
    std::filesystem::remove(root / "e.bin");
    WriteText(root / "e-copy-1.bin", "one-to-many");
    WriteText(root / "e-copy-2.bin", "one-to-many");

    REQUIRE(registry.Scan(&error));
    REQUIRE(error.empty());

    const Mofai::AssetRecord* movedA = registry.FindByPath("moved/a-renamed.bin");
    REQUIRE(movedA != nullptr);
    REQUIRE(movedA->Id == aId);
    REQUIRE(registry.FindByPath("a.bin") == nullptr);

    const Mofai::AssetRecord* movedB = registry.FindByPath("moved/b-renamed.bin");
    REQUIRE(movedB != nullptr);
    REQUIRE(movedB->Id != bId);
    REQUIRE(movedB->ContentHash == HashText("unique-two-but-longer-and-changed"));
    REQUIRE(registry.Find(bId) == nullptr);
    REQUIRE(registry.Find(aId) != nullptr);

    const Mofai::AssetRecord* renamedC = registry.FindByPath("c-renamed.bin");
    REQUIRE(renamedC != nullptr);
    REQUIRE(renamedC->Id != cId);
    REQUIRE(renamedC->Id != dId);
    REQUIRE(registry.Find(cId) == nullptr);
    REQUIRE(registry.Find(dId) == nullptr);

    const Mofai::AssetRecord* copy1 = registry.FindByPath("e-copy-1.bin");
    const Mofai::AssetRecord* copy2 = registry.FindByPath("e-copy-2.bin");
    REQUIRE(copy1 != nullptr);
    REQUIRE(copy2 != nullptr);
    REQUIRE(copy1->Id != eId);
    REQUIRE(copy2->Id != eId);
    REQUIRE(copy1->Id != copy2->Id);
    REQUIRE(registry.Find(eId) == nullptr);

    std::filesystem::remove_all(root);
}

TEST_CASE("AssetImporter extracts material dependencies and rejects malformed files")
{
    const auto root = RegistryTestRoot("importer");
    ResetRoot(root);
    WriteText(root / "shaders/mesh.vert", "void main() {}");
    WriteText(root / "shaders/mesh.frag", "void main() {}");
    WriteText(root / "textures/tile.ppm", "texture");
    WriteText(root / "materials/good.artmat",
        "# Paths are relative to this material file.\n"
        "vertex = ../shaders/mesh.vert\n"
        "fragment = ../shaders/mesh.frag\n"
        "texture = ../textures/tile.ppm\n"
        "tint = 1.0, 1, 1, 1\n");

    Mofai::AssetImporter importer;
    Mofai::AssetImportResult result;
    std::string error;
    REQUIRE(importer.Import(root, "materials/good.artmat", Mofai::AssetType::Material, result, &error));
    REQUIRE(error.empty());
    REQUIRE(result.Dependencies.size() == 3);
    REQUIRE(result.Dependencies[0].generic_string() == "shaders/mesh.vert");
    REQUIRE(result.Dependencies[1].generic_string() == "shaders/mesh.frag");
    REQUIRE(result.Dependencies[2].generic_string() == "textures/tile.ppm");

    // Same file referenced twice is deduplicated.
    WriteText(root / "materials/shared.artmat",
        "vertex = ../shaders/mesh.vert\n"
        "fragment = ../shaders/mesh.vert\n");
    REQUIRE(importer.Import(root, "materials/shared.artmat", Mofai::AssetType::Material, result, &error));
    REQUIRE(result.Dependencies.size() == 1);
    REQUIRE(result.Dependencies[0].generic_string() == "shaders/mesh.vert");

    // Non-material assets have no extracted dependencies.
    REQUIRE(importer.Import(root, "textures/tile.ppm", Mofai::AssetType::Texture, result, &error));
    REQUIRE(result.Dependencies.empty());

    const std::vector<std::pair<std::string, std::string>> invalidMaterials{
        {"missing_fragment", "vertex = ../shaders/mesh.vert\n"},
        {"unknown_key", "vertex = ../shaders/mesh.vert\nfragment = ../shaders/mesh.frag\nbogus = 1\n"},
        {"duplicate_key", "vertex = ../shaders/mesh.vert\nvertex = ../shaders/mesh.vert\nfragment = ../shaders/mesh.frag\n"},
        {"bad_tint", "vertex = ../shaders/mesh.vert\nfragment = ../shaders/mesh.frag\ntint = 1, 2, 3\n"},
        {"no_equals", "vertex ../shaders/mesh.vert\n"},
        {"escape_root", "vertex = ../../outside.vert\nfragment = ../shaders/mesh.frag\n"},
        {"empty_value", "vertex = \nfragment = ../shaders/mesh.frag\n"}
    };
    for (const auto& [name, contents] : invalidMaterials)
    {
        const std::string relativePath = "materials/" + name + ".artmat";
        WriteText(root / relativePath, contents);
        REQUIRE_FALSE(importer.Import(root, relativePath, Mofai::AssetType::Material, result, &error));
        REQUIRE_FALSE(error.empty());
    }

    REQUIRE_FALSE(importer.Import(root, "materials/missing.artmat", Mofai::AssetType::Material, result, &error));
    REQUIRE_FALSE(importer.Import(root, "../escape.artmat", Mofai::AssetType::Material, result, &error));

    std::filesystem::remove_all(root);
}

TEST_CASE("Asset registry tracks material GUID dependencies, reverse lookups, and missing warnings")
{
    const auto root = RegistryTestRoot("dependencies");
    ResetRoot(root);
    WriteValidShaderPair(root);
    WriteText(root / "textures/tile.ppm", "texture");
    WriteText(root / "materials/paint.artmat",
        "vertex = ../shaders/mesh.vert\n"
        "fragment = ../shaders/mesh.frag\n"
        "texture = ../textures/tile.ppm\n");
    WriteText(root / "materials/broken.artmat",
        "vertex = ../shaders/mesh.vert\n"
        "fragment = ../shaders/mesh.frag\n"
        "texture = ../textures/missing.png\n");

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(root, ".mofai/assets/assetdb.mofai", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(registry.GetRecords().size() == 5);

    const Mofai::AssetId vertId = registry.FindByPath("shaders/mesh.vert")->Id;
    const Mofai::AssetId fragId = registry.FindByPath("shaders/mesh.frag")->Id;
    const Mofai::AssetId tileId = registry.FindByPath("textures/tile.ppm")->Id;
    const Mofai::AssetId paintId = registry.FindByPath("materials/paint.artmat")->Id;
    const Mofai::AssetId brokenId = registry.FindByPath("materials/broken.artmat")->Id;

    const Mofai::AssetRecord* paint = registry.Find(paintId);
    REQUIRE(paint != nullptr);
    REQUIRE(paint->Dependencies.size() == 3);
    REQUIRE(paint->Dependencies[0] == vertId);
    REQUIRE(paint->Dependencies[1] == fragId);
    REQUIRE(paint->Dependencies[2] == tileId);

    const Mofai::AssetRecord* broken = registry.Find(brokenId);
    REQUIRE(broken != nullptr);
    REQUIRE(broken->Dependencies.size() == 2);
    REQUIRE(broken->Dependencies[0] == vertId);
    REQUIRE(broken->Dependencies[1] == fragId);

    REQUIRE(Contains(registry.GetWarnings(), "Missing dependency"));
    REQUIRE(Contains(registry.GetWarnings(), "textures/missing.png"));
    REQUIRE(Contains(registry.GetWarnings(), "materials/broken.artmat"));

    const auto vertDependents = registry.GetDependents(vertId);
    REQUIRE(vertDependents.size() == 2);
    const auto tileDependents = registry.GetDependents(tileId);
    REQUIRE(tileDependents.size() == 1);
    REQUIRE(tileDependents[0]->Id == paintId);
    REQUIRE(registry.GetDependents(fragId).size() == 2);

    REQUIRE(registry.Save(&error));
    REQUIRE(error.empty());

    Mofai::AssetRegistry loaded;
    REQUIRE(loaded.Load(root, ".mofai/assets/assetdb.mofai", &error));
    REQUIRE(loaded.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(loaded.IsDirty());
    REQUIRE(loaded.Find(paintId)->Dependencies == paint->Dependencies);
    REQUIRE(Contains(loaded.GetWarnings(), "textures/missing.png"));

    // Renaming a dependency inside Mofai keeps the GUID edge and reports the affected dependent.
    REQUIRE(registry.RenameAsset(tileId, "tile-renamed.ppm", &error));
    REQUIRE(error.empty());
    REQUIRE(registry.Find(tileId) != nullptr);
    REQUIRE(registry.Find(tileId)->RelativePath.generic_string() == "textures/tile-renamed.ppm");
    REQUIRE(ContainsId(registry.Find(paintId)->Dependencies, tileId));
    REQUIRE(Contains(registry.GetWarnings(), "materials/paint.artmat"));
    REQUIRE(registry.GetDependents(tileId).size() == 1);

    // The rename was saved to the database with edges intact.
    Mofai::AssetRegistry persisted;
    REQUIRE(persisted.Load(root, ".mofai/assets/assetdb.mofai", &error));
    REQUIRE(persisted.Find(tileId) != nullptr);
    REQUIRE(persisted.Find(tileId)->RelativePath.generic_string() == "textures/tile-renamed.ppm");
    REQUIRE(ContainsId(persisted.Find(paintId)->Dependencies, tileId));

    // Renaming the dependent material itself preserves its dependency edges.
    REQUIRE(registry.RenameAsset(paintId, "paint-renamed.artmat", &error));
    REQUIRE(error.empty());
    const Mofai::AssetRecord* renamedPaint = registry.Find(paintId);
    REQUIRE(renamedPaint != nullptr);
    REQUIRE(renamedPaint->RelativePath.generic_string() == "materials/paint-renamed.artmat");
    REQUIRE(renamedPaint->Dependencies[0] == vertId);
    REQUIRE(renamedPaint->Dependencies[1] == fragId);
    REQUIRE(renamedPaint->Dependencies[2] == tileId);

    std::filesystem::remove_all(root);
}

TEST_CASE("Asset registry safe rename and move rejects traversal, overwrites, and rolls back saves")
{
    const auto root = RegistryTestRoot("move_safety");
    ResetRoot(root);
    WriteText(root / "textures/a.png", "A");
    WriteText(root / "textures/b.png", "B");
    WriteText(root / "materials/m.artmat",
        "vertex = ../shaders/mesh.vert\n"
        "fragment = ../shaders/mesh.frag\n");
    WriteValidShaderPair(root);

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(registry.Save(&error));

    const Mofai::AssetId aId = registry.FindByPath("textures/a.png")->Id;
    const Mofai::AssetId bId = registry.FindByPath("textures/b.png")->Id;
    const Mofai::AssetId materialId = registry.FindByPath("materials/m.artmat")->Id;

    REQUIRE_FALSE(registry.MoveAsset(aId, "../escape.png", &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(std::filesystem::is_regular_file(root / "textures/a.png"));
    REQUIRE(registry.Find(aId)->RelativePath.generic_string() == "textures/a.png");

    REQUIRE_FALSE(registry.MoveAsset(aId, root / "textures/absolute.png", &error));
    REQUIRE_FALSE(error.empty());

    REQUIRE_FALSE(registry.MoveAsset(aId, "textures/b.png", &error));
    REQUIRE(error.find("already exists") != std::string::npos);
    REQUIRE(ReadText(root / "textures/b.png") == "B");
    REQUIRE(std::filesystem::is_regular_file(root / "textures/a.png"));

    WriteText(root / "textures/untracked.png", "untracked");
    REQUIRE_FALSE(registry.MoveAsset(aId, "textures/untracked.png", &error));
    REQUIRE(ReadText(root / "textures/untracked.png") == "untracked");

    REQUIRE_FALSE(registry.RenameAsset(aId, "../a.png", &error));
    REQUIRE_FALSE(registry.RenameAsset(aId, "nested/a.png", &error));
    REQUIRE_FALSE(registry.RenameAsset(aId, "", &error));
    REQUIRE_FALSE(registry.RenameAsset(Mofai::AssetId::Generate(), "x.png", &error));

    // Same path is a successful no-op.
    REQUIRE(registry.MoveAsset(aId, "textures/a.png", &error));
    REQUIRE(error.empty());

    // Moving into a new folder creates directories, updates the record, keeps identity, and saves.
    REQUIRE(registry.MoveAsset(aId, "assets/new/sub/a-renamed.png", &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(std::filesystem::exists(root / "textures/a.png"));
    REQUIRE(ReadText(root / "assets/new/sub/a-renamed.png") == "A");
    REQUIRE(registry.Find(aId) != nullptr);
    REQUIRE(registry.Find(aId)->RelativePath.generic_string() == "assets/new/sub/a-renamed.png");
    REQUIRE(registry.FindByPath("assets/new/sub/a-renamed.png")->Id == aId);
    REQUIRE_FALSE(registry.IsDirty());

    // Renaming changes the record and classification.
    REQUIRE(registry.MoveAsset(bId, "misc/b.txt", &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(std::filesystem::exists(root / "textures/b.png"));
    REQUIRE(std::filesystem::is_regular_file(root / "misc/b.txt"));
    REQUIRE(registry.Find(bId)->Type == Mofai::AssetType::Text);

    // Rename of a material that stays in its directory keeps its dependencies.
    const Mofai::AssetId vertId = registry.FindByPath("shaders/mesh.vert")->Id;
    REQUIRE(registry.RenameAsset(materialId, "renamed.artmat", &error));
    REQUIRE(error.empty());
    REQUIRE(registry.Find(materialId) != nullptr);
    REQUIRE(ContainsId(registry.Find(materialId)->Dependencies, vertId));
    REQUIRE(std::filesystem::is_regular_file(root / "materials/renamed.artmat"));

    Mofai::AssetRegistry persisted;
    REQUIRE(persisted.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(persisted.Find(aId) != nullptr);
    REQUIRE(persisted.Find(aId)->RelativePath.generic_string() == "assets/new/sub/a-renamed.png");
    REQUIRE(persisted.Find(bId)->RelativePath.generic_string() == "misc/b.txt");
    REQUIRE(persisted.Find(materialId)->RelativePath.generic_string() == "materials/renamed.artmat");

    // If saving the database fails after the file move, the filesystem move is rolled back.
    const auto blockedRoot = RegistryTestRoot("move_rollback");
    ResetRoot(blockedRoot);
    WriteText(blockedRoot / "a.png", "content");
    WriteText(blockedRoot / "blocked", "not a directory");
    Mofai::AssetRegistry blockedRegistry;
    REQUIRE(blockedRegistry.Initialize(blockedRoot, "blocked/assets.artdb", &error));
    REQUIRE(blockedRegistry.Scan(&error));
    const Mofai::AssetId blockedId = blockedRegistry.FindByPath("a.png")->Id;
    REQUIRE_FALSE(blockedRegistry.MoveAsset(blockedId, "moved/a.png", &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(std::filesystem::is_regular_file(blockedRoot / "a.png"));
    REQUIRE_FALSE(std::filesystem::exists(blockedRoot / "moved/a.png"));
    REQUIRE(blockedRegistry.Find(blockedId)->RelativePath.generic_string() == "a.png");

    std::filesystem::remove_all(blockedRoot);
    std::filesystem::remove_all(root);
}

TEST_CASE("Asset registry failed rescans preserve previous index, warnings, and database")
{
    const auto root = RegistryTestRoot("transactional_rescan");
    ResetRoot(root);
    WriteValidShaderPair(root);
    WriteText(root / "materials/good.artmat",
        "vertex = ../shaders/mesh.vert\n"
        "fragment = ../shaders/mesh.frag\n");

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(registry.GetRecords().size() == 3);
    REQUIRE(registry.GetWarnings().empty());
    REQUIRE(registry.Save(&error));

    const Mofai::AssetId vertId = registry.FindByPath("shaders/mesh.vert")->Id;
    const std::uint64_t originalVertHash = registry.Find(vertId)->ContentHash;
    const std::string originalDatabase = ReadText(registry.GetDatabasePath());

    // New files plus a malformed material appear together; the scan must fail atomically.
    WriteText(root / "textures/new.png", "new asset");
    WriteText(root / "shaders/mesh.vert", "void main() { /* changed */ }");
    WriteText(root / "materials/bad.artmat",
        "vertex = ../shaders/mesh.vert\n"
        "fragment = ../shaders/mesh.frag\n"
        "unknown = value\n");

    REQUIRE_FALSE(registry.Scan(&error));
    REQUIRE(error.find("bad.artmat") != std::string::npos);
    REQUIRE(registry.GetRecords().size() == 3);
    REQUIRE(registry.Find(vertId) != nullptr);
    REQUIRE(registry.Find(vertId)->ContentHash == originalVertHash);
    REQUIRE(registry.FindByPath("textures/new.png") == nullptr);
    REQUIRE(registry.FindByPath("materials/bad.artmat") == nullptr);
    REQUIRE(registry.GetWarnings().empty());
    REQUIRE_FALSE(registry.IsDirty());
    REQUIRE(ReadText(registry.GetDatabasePath()) == originalDatabase);

    // A material referencing a path outside the project root is also a transactional failure.
    std::filesystem::remove(root / "materials/bad.artmat");
    WriteText(root / "materials/escape.artmat",
        "vertex = ../../outside.vert\n"
        "fragment = ../shaders/mesh.frag\n");
    REQUIRE_FALSE(registry.Scan(&error));
    REQUIRE(error.find("escape.artmat") != std::string::npos);
    REQUIRE(registry.GetRecords().size() == 3);
    REQUIRE(registry.FindByPath("textures/new.png") == nullptr);

    // Fixing the issue lets the next scan apply all pending changes.
    std::filesystem::remove(root / "materials/escape.artmat");
    REQUIRE(registry.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(registry.GetRecords().size() == 4);
    REQUIRE(registry.FindByPath("textures/new.png") != nullptr);
    REQUIRE(registry.Find(vertId) != nullptr);
    REQUIRE(registry.Find(vertId)->ContentHash != originalVertHash);
    REQUIRE(registry.IsDirty());

    std::filesystem::remove_all(root);
}
