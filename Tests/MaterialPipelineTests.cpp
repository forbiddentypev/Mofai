#include <Assets/AssetImporter.h>
#include <Assets/Assets.h>
#include <Editor/Editor.h>
#include <Editor/MaterialAuthoring.h>
#include <Editor/PrimitiveAssets.h>
#include <Resources/MaterialFile.h>
#include <Resources/ModelLoader.h>
#include <Resources/Resources.h>
#include <Runtime/RuntimeComponents.h>
#include <Scene/Scene.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    struct TempMaterialRoot
    {
        explicit TempMaterialRoot(const char* name)
            : Path(std::filesystem::temp_directory_path() /
                (std::string{"mofai_material_pipeline_"} + name))
        {
            std::error_code error;
            std::filesystem::remove_all(Path, error);
            std::filesystem::create_directories(Path, error);
        }

        ~TempMaterialRoot()
        {
            std::error_code error;
            std::filesystem::remove_all(Path, error);
        }

        std::filesystem::path Path;
    };

    std::filesystem::path AssimpFixture(const char* relative)
    {
        return std::filesystem::path{MF_ASSIMP_MODELS_DIR} / relative;
    }

    void WriteTextFile(const std::filesystem::path& path, std::string_view text)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        REQUIRE(file.good());
    }

    void WritePpm(const std::filesystem::path& path)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file << "P6\n2 2\n255\n";
        const unsigned char pixels[] = {
            255, 0, 0, 0, 255, 0,
            0, 0, 255, 255, 255, 255};
        file.write(reinterpret_cast<const char*>(pixels), sizeof(pixels));
        REQUIRE(file.good());
    }

    void WriteDefaultShaders(const std::filesystem::path& root)
    {
        WriteTextFile(root / "assets/shaders/DefaultLit.vert", "void main() {}\n");
        WriteTextFile(root / "assets/shaders/DefaultLit.frag", "void main() {}\n");
    }
}

TEST_CASE("MaterialFile parses, validates, and round-trips extended material properties")
{
    const std::string text =
        "# comment\n"
        "vertex = ../shaders/DefaultLit.vert\n"
        "fragment = ../shaders/DefaultLit.frag\n"
        "texture = ../textures/albedo.ppm\n"
        "normal = ../textures/normal.ppm\n"
        "tint = 0.25, 0.5, 0.75, 1.0\n"
        "emissive = 0.1, 0.2, 0.3, 1.0\n"
        "metallic = 0.6\n"
        "roughness = 0.35\n"
        "opacity = 0.8\n";

    Mofai::MaterialFileData parsed;
    std::string error;
    REQUIRE(Mofai::ParseMaterialFileText(text, parsed, &error, "memory.artmat"));
    REQUIRE(error.empty());
    REQUIRE(parsed.VertexShader == "../shaders/DefaultLit.vert");
    REQUIRE(parsed.FragmentShader == "../shaders/DefaultLit.frag");
    REQUIRE(parsed.Texture == "../textures/albedo.ppm");
    REQUIRE(parsed.NormalMap == "../textures/normal.ppm");
    REQUIRE(parsed.Tint.x == Catch::Approx(0.25f));
    REQUIRE(parsed.Tint.w == Catch::Approx(1.0f));
    REQUIRE(parsed.Emissive.z == Catch::Approx(0.3f));
    REQUIRE(parsed.Metallic == Catch::Approx(0.6f));
    REQUIRE(parsed.Roughness == Catch::Approx(0.35f));
    REQUIRE(parsed.Opacity == Catch::Approx(0.8f));

    Mofai::MaterialFileData reparsed;
    REQUIRE(Mofai::ParseMaterialFileText(
        Mofai::SerializeMaterialFileText(parsed), reparsed, &error, "written.artmat"));
    REQUIRE(reparsed.Texture == parsed.Texture);
    REQUIRE(reparsed.NormalMap == parsed.NormalMap);
    REQUIRE(reparsed.Metallic == Catch::Approx(parsed.Metallic));
    REQUIRE(reparsed.Roughness == Catch::Approx(parsed.Roughness));
    REQUIRE(reparsed.Opacity == Catch::Approx(parsed.Opacity));

    Mofai::MaterialFileData invalid;
    REQUIRE_FALSE(Mofai::ParseMaterialFileText(
        "vertex = a.vert\nfragment = a.frag\nunknown = 1\n", invalid, &error));
    REQUIRE(error.find("Unknown material property") != std::string::npos);
    REQUIRE_FALSE(Mofai::ParseMaterialFileText(
        "vertex = a.vert\nfragment = a.frag\nmetallic = 1.5\n", invalid, &error));
    REQUIRE_FALSE(Mofai::ParseMaterialFileText(
        "vertex = a.vert\nfragment = a.frag\ntexture = a.ppm\ntexture = b.ppm\n", invalid, &error));
    REQUIRE(error.find("Duplicate material property") != std::string::npos);
}

TEST_CASE("AssetImporter and ResourceManager resolve normal maps and extended material properties")
{
    const TempMaterialRoot root{"resource_material"};
    WriteTextFile(root.Path / "shaders/lit.vert", "void main() {}\n");
    WriteTextFile(root.Path / "shaders/lit.frag", "void main() {}\n");
    WritePpm(root.Path / "textures/albedo.ppm");
    WritePpm(root.Path / "textures/normal.ppm");
    WriteTextFile(root.Path / "materials/paint.artmat",
        "vertex = ../shaders/lit.vert\n"
        "fragment = ../shaders/lit.frag\n"
        "texture = ../textures/albedo.ppm\n"
        "normal = ../textures/normal.ppm\n"
        "tint = 0.9, 0.8, 0.7, 1.0\n"
        "emissive = 0.05, 0.1, 0.15, 1.0\n"
        "metallic = 0.4\n"
        "roughness = 0.3\n"
        "opacity = 0.9\n");

    Mofai::AssetImporter importer;
    Mofai::AssetImportResult imported;
    std::string error;
    REQUIRE(importer.Import(root.Path, "materials/paint.artmat", Mofai::AssetType::Material,
        imported, &error));
    REQUIRE(error.empty());
    REQUIRE(imported.Dependencies.size() == 4);
    bool hasNormalDependency = false;
    for (const auto& dependency : imported.Dependencies)
        hasNormalDependency = hasNormalDependency ||
            dependency.generic_string() == "textures/normal.ppm";
    REQUIRE(hasNormalDependency);

    Mofai::AssetRegistry registry;
    REQUIRE(registry.Initialize(root.Path, root.Path / ".mofai/assets.db", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(registry.Save(&error));
    const Mofai::AssetRecord* materialRecord = registry.FindByPath("materials/paint.artmat");
    REQUIRE(materialRecord != nullptr);
    REQUIRE(materialRecord->Type == Mofai::AssetType::Material);

    Mofai::ResourceManager resources;
    resources.Initialize(&registry, root.Path);
    const auto handle = resources.LoadAsset<Mofai::MaterialData>(materialRecord->Id, &error);
    REQUIRE(handle);
    const Mofai::MaterialData* material = resources.Get<Mofai::MaterialData>(handle);
    REQUIRE(material != nullptr);
    REQUIRE(material->IsValid());
    REQUIRE(material->Texture != nullptr);
    REQUIRE(material->Texture->IsValid());
    REQUIRE(material->NormalMap != nullptr);
    REQUIRE(material->NormalMap->IsValid());
    REQUIRE(material->Tint.x == Catch::Approx(0.9f));
    REQUIRE(material->Emissive.y == Catch::Approx(0.1f));
    REQUIRE(material->Metallic == Catch::Approx(0.4f));
    REQUIRE(material->Roughness == Catch::Approx(0.3f));
    REQUIRE(material->Opacity == Catch::Approx(0.9f));
    REQUIRE(resources.Release(handle));
}

TEST_CASE("Editor material authoring creates, edits, and validates materials")
{
    const TempMaterialRoot root{"authoring"};
    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.CreateProject(root.Path, "Material Authoring", &error));

    Mofai::AssetRegistry* registry = editor.GetAssetRegistry();
    REQUIRE(registry != nullptr);
    WritePpm(root.Path / "assets/textures/albedo.ppm");
    WritePpm(root.Path / "assets/textures/normal.ppm");
    REQUIRE(registry->Scan(&error));
    REQUIRE(registry->Save(&error));

    Mofai::MaterialFileData data;
    Mofai::AssetId created;
    REQUIRE(Mofai::Editor::CreateMaterialAsset(
        *registry, "assets/materials/Painted", data, created, &error));
    REQUIRE(error.empty());
    REQUIRE(created.IsValid());
    REQUIRE(std::filesystem::is_regular_file(root.Path / "assets/materials/Painted.artmat"));
    const Mofai::AssetRecord* record = registry->Find(created);
    REQUIRE(record != nullptr);
    REQUIRE(record->RelativePath.generic_string() == "assets/materials/Painted.artmat");

    Mofai::MaterialFileData edited;
    REQUIRE(Mofai::Editor::ReadMaterialAsset(*registry, created, edited, &error));
    REQUIRE_FALSE(edited.VertexShader.empty());
    REQUIRE_FALSE(edited.FragmentShader.empty());
    edited.Tint = {0.2f, 0.55f, 0.85f, 1.0f};
    edited.Emissive = {0.1f, 0.0f, 0.2f, 1.0f};
    edited.Metallic = 0.75f;
    edited.Roughness = 0.22f;
    edited.Opacity = 0.65f;
    edited.Texture = "../textures/albedo.ppm";
    edited.NormalMap = "../textures/normal.ppm";
    const bool savedMaterial = Mofai::Editor::SaveMaterialAsset(*registry, created, edited, &error);
    INFO(error);
    REQUIRE(savedMaterial);
    REQUIRE(error.empty());

    Mofai::MaterialFileData reloaded;
    REQUIRE(Mofai::Editor::ReadMaterialAsset(*registry, created, reloaded, &error));
    REQUIRE(reloaded.Tint.z == Catch::Approx(0.85f));
    REQUIRE(reloaded.Metallic == Catch::Approx(0.75f));
    REQUIRE(reloaded.Roughness == Catch::Approx(0.22f));
    REQUIRE(reloaded.Opacity == Catch::Approx(0.65f));
    REQUIRE(reloaded.Texture == "../textures/albedo.ppm");
    REQUIRE(reloaded.NormalMap == "../textures/normal.ppm");

    Mofai::ResourceManager resources;
    resources.Initialize(registry, root.Path);
    const auto handle = resources.LoadAsset<Mofai::MaterialData>(created, &error);
    REQUIRE(handle);
    const Mofai::MaterialData* material = resources.Get<Mofai::MaterialData>(handle);
    REQUIRE(material != nullptr);
    REQUIRE(material->Texture != nullptr);
    REQUIRE(material->NormalMap != nullptr);
    REQUIRE(material->Metallic == Catch::Approx(0.75f));
    REQUIRE(resources.Release(handle));

    REQUIRE_FALSE(Mofai::Editor::CreateMaterialAsset(
        *registry, "../outside.artmat", data, created, &error));
    REQUIRE_FALSE(error.empty());

    // The default primitive material can be edited through the same asset workflow.
    REQUIRE(editor.CreatePrimitive(Mofai::Editor::PrimitiveType::Cube, &error));
    REQUIRE(error.empty());
    const Mofai::RenderableComponent& renderable =
        scene.GetRegistry().Get<Mofai::RenderableComponent>(editor.GetSelection());
    Mofai::MaterialFileData defaultMaterial;
    REQUIRE(Mofai::Editor::ReadMaterialAsset(*registry, renderable.Material, defaultMaterial, &error));
    defaultMaterial.Roughness = 0.2f;
    defaultMaterial.Tint.x = 0.3f;
    REQUIRE(Mofai::Editor::SaveMaterialAsset(*registry, renderable.Material, defaultMaterial, &error));
    Mofai::MaterialFileData updatedDefault;
    REQUIRE(Mofai::Editor::ReadMaterialAsset(*registry, renderable.Material, updatedDefault, &error));
    REQUIRE(updatedDefault.Roughness == Catch::Approx(0.2f));
    REQUIRE(updatedDefault.Tint.x == Catch::Approx(0.3f));
    editor.NotifyMaterialChanged();
}

TEST_CASE("Material uniqueness, default detection, reference counting, and scene round-trip")
{
    const TempMaterialRoot root{"unique_materials"};
    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.CreateProject(root.Path, "Unique Materials", &error));

    Mofai::AssetRegistry* registry = editor.GetAssetRegistry();
    REQUIRE(registry != nullptr);

    // Two primitives start on the shared DefaultLit.artmat material.
    REQUIRE(editor.CreatePrimitive(Mofai::Editor::PrimitiveType::Cube, &error));
    const Mofai::Entity cubeA = editor.GetSelection();
    REQUIRE(editor.CreatePrimitive(Mofai::Editor::PrimitiveType::Sphere, &error));
    const Mofai::Entity cubeB = editor.GetSelection();

    const Mofai::AssetId defaultMat =
        scene.GetRegistry().Get<Mofai::RenderableComponent>(cubeA).Material;
    REQUIRE(defaultMat.IsValid());
    REQUIRE(defaultMat == scene.GetRegistry().Get<Mofai::RenderableComponent>(cubeB).Material);
    REQUIRE(Mofai::Editor::IsDefaultMaterialAsset(*registry, defaultMat));
    REQUIRE(Mofai::Editor::CountSceneMaterialReferences(scene, defaultMat) == 2);

    Mofai::MaterialFileData originalDefault;
    REQUIRE(Mofai::Editor::ReadMaterialAsset(*registry, defaultMat, originalDefault, &error));

    // Make cubeA's material unique with override edits; cubeB & DefaultLit.artmat must remain untouched.
    Mofai::MaterialFileData overrideData = originalDefault;
    overrideData.Tint = {0.95f, 0.15f, 0.10f, 1.0f};
    overrideData.Metallic = 0.85f;
    Mofai::AssetId uniqueMat;
    REQUIRE(editor.MakeMaterialUniqueForEntity(cubeA, &uniqueMat, &overrideData, &error));
    INFO(error);
    REQUIRE(uniqueMat.IsValid());
    REQUIRE(uniqueMat != defaultMat);
    REQUIRE_FALSE(Mofai::Editor::IsDefaultMaterialAsset(*registry, uniqueMat));
    REQUIRE(Mofai::Editor::CountSceneMaterialReferences(scene, defaultMat) == 1);
    REQUIRE(Mofai::Editor::CountSceneMaterialReferences(scene, uniqueMat) == 1);

    Mofai::MaterialFileData checkDefault;
    Mofai::MaterialFileData checkUnique;
    REQUIRE(Mofai::Editor::ReadMaterialAsset(*registry, defaultMat, checkDefault, &error));
    REQUIRE(Mofai::Editor::ReadMaterialAsset(*registry, uniqueMat, checkUnique, &error));
    REQUIRE(checkDefault.Tint.x == Catch::Approx(originalDefault.Tint.x));
    REQUIRE(checkDefault.Metallic == Catch::Approx(originalDefault.Metallic));
    REQUIRE(checkUnique.Tint.x == Catch::Approx(0.95f));
    REQUIRE(checkUnique.Metallic == Catch::Approx(0.85f));

    // Intentional sharing works via AssignMaterialToEntity and persists across Undo/Redo & Save/Open.
    REQUIRE(editor.AssignMaterialToEntity(cubeB, uniqueMat, &error));
    REQUIRE(Mofai::Editor::CountSceneMaterialReferences(scene, uniqueMat) == 2);
    REQUIRE(editor.Undo(&error));
    REQUIRE(Mofai::Editor::CountSceneMaterialReferences(scene, uniqueMat) == 1);
    REQUIRE(editor.Redo(&error));
    REQUIRE(Mofai::Editor::CountSceneMaterialReferences(scene, uniqueMat) == 2);

    // Save scene and reopen to verify material references survive serialization.
    Mofai::Entity liveCubeB;
    scene.GetRegistry().Each<Mofai::RenderableComponent>([&](Mofai::Entity e, const Mofai::RenderableComponent& r) {
        if (r.Material == uniqueMat)
            liveCubeB = e;
    });
    REQUIRE(static_cast<bool>(liveCubeB));
    REQUIRE(editor.AssignMaterialToEntity(liveCubeB, defaultMat, &error));
    const std::filesystem::path scenePath = root.Path / "assets/scenes/UniqueTest.scene";
    REQUIRE(editor.SaveSceneAs(scenePath, true, &error));
    REQUIRE(editor.OpenScene(scenePath, &error));
    REQUIRE(Mofai::Editor::CountSceneMaterialReferences(scene, uniqueMat) == 1);
    REQUIRE(Mofai::Editor::CountSceneMaterialReferences(scene, defaultMat) == 1);
}

TEST_CASE("Embedded model textures are captured and extracted into imported assets")
{
    const TempMaterialRoot root{"embedded"};
    WriteDefaultShaders(root.Path);
    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Initialize(root.Path, root.Path / ".mofai/assets.db", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(registry.Save(&error));

    Mofai::TextureReference raw;
    raw.Semantic = "diffuse";
    raw.Path = "*0";
    raw.EmbeddedFormat = "raw_rgba8";
    raw.EmbeddedWidth = 2;
    raw.EmbeddedHeight = 2;
    raw.EmbeddedData = {
        255, 0, 0, 255, 0, 255, 0, 255,
        0, 0, 255, 255, 255, 255, 255, 255};
    std::filesystem::path reference;
    const bool importedRaw = Mofai::Editor::ImportModelTexture(
        registry, "assets/models/Raw.glb", "assets/materials/imported/Raw.artmat",
        0, "basecolor", raw, reference, &error);
    INFO(error);
    REQUIRE(importedRaw);
    REQUIRE(error.empty());
    REQUIRE(reference == "../../textures/imported/Raw_0_basecolor.png");
    REQUIRE(std::filesystem::is_regular_file(
        root.Path / "assets/textures/imported/Raw_0_basecolor.png"));
}

TEST_CASE("Spawning models preserves imported material assignments and external texture references")
{
    const TempMaterialRoot root{"spawn_imported"};
    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.CreateProject(root.Path, "Imported Materials", &error));
    Mofai::AssetRegistry* registry = editor.GetAssetRegistry();
    REQUIRE(registry != nullptr);

    // Embedded texture (GLB) model.
    const std::filesystem::path glbPath = root.Path / "assets/models/BoxTextured.glb";
    std::filesystem::create_directories(glbPath.parent_path());
    REQUIRE(std::filesystem::copy_file(
        AssimpFixture("glTF2/BoxTextured-glTF-Binary/BoxTextured.glb"),
        glbPath, std::filesystem::copy_options::overwrite_existing));
    REQUIRE(registry->Scan(&error));
    REQUIRE(registry->Save(&error));
    const Mofai::AssetRecord* glbRecord = registry->FindByPath("assets/models/BoxTextured.glb");
    REQUIRE(glbRecord != nullptr);
    const Mofai::AssetId glbId = glbRecord->Id;

    Mofai::ResourceManager imported;
    imported.Initialize(registry, root.Path);
    const auto modelHandle = imported.LoadAsset<Mofai::ModelData>(glbId, &error);
    REQUIRE(modelHandle);
    const Mofai::ModelData* model = imported.Get<Mofai::ModelData>(modelHandle);
    REQUIRE(model != nullptr);
    REQUIRE_FALSE(model->Materials.empty());
    REQUIRE_FALSE(model->Materials[0].Textures.empty());
    const Mofai::TextureReference& embedded = model->Materials[0].Textures.front();
    REQUIRE(embedded.Path == "*0");
    REQUIRE(embedded.IsEmbedded());
    REQUIRE_FALSE(embedded.EmbeddedData.empty());
    REQUIRE(embedded.EmbeddedFormat == "png");
    REQUIRE(imported.Release(modelHandle));

    REQUIRE(editor.SpawnModel(glbId, &error));
    REQUIRE(error.empty());
    const Mofai::Entity glbRoot = editor.GetSelection();
    const Mofai::RenderableComponent& glbRenderable =
        scene.GetRegistry().Get<Mofai::RenderableComponent>(glbRoot);
    REQUIRE(glbRenderable.Material.IsValid());
    const Mofai::AssetRecord* glbMaterialRecord = registry->Find(glbRenderable.Material);
    REQUIRE(glbMaterialRecord != nullptr);
    REQUIRE(glbMaterialRecord->Type == Mofai::AssetType::Material);
    REQUIRE(glbMaterialRecord->RelativePath.generic_string().find("assets/materials/imported/") == 0);
    REQUIRE(glbMaterialRecord->RelativePath.generic_string().find("DefaultLit") == std::string::npos);

    Mofai::MaterialFileData glbMaterialFile;
    REQUIRE(Mofai::Editor::ReadMaterialAsset(
        *registry, glbRenderable.Material, glbMaterialFile, &error));
    REQUIRE_FALSE(glbMaterialFile.Texture.empty());
    const std::filesystem::path extractedTexture = Mofai::Editor::ResolveProjectTexturePath(
        glbMaterialRecord->RelativePath, glbMaterialFile.Texture, root.Path);
    REQUIRE(extractedTexture.generic_string().find("assets/textures/imported/") == 0);
    REQUIRE(std::filesystem::is_regular_file(root.Path / extractedTexture));

    Mofai::ResourceManager materialResources;
    materialResources.Initialize(registry, root.Path);
    const auto materialHandle =
        materialResources.LoadAsset<Mofai::MaterialData>(glbRenderable.Material, &error);
    REQUIRE(materialHandle);
    const Mofai::MaterialData* glbMaterial =
        materialResources.Get<Mofai::MaterialData>(materialHandle);
    REQUIRE(glbMaterial != nullptr);
    REQUIRE(glbMaterial->Texture != nullptr);
    REQUIRE(glbMaterial->Texture->IsValid());
    REQUIRE(materialResources.Release(materialHandle));

    // Spawning the same model again reuses imported material assets instead of duplicating them.
    const std::size_t recordsBefore = registry->GetRecords().size();
    REQUIRE(editor.SpawnModel(glbId, &error));
    REQUIRE(error.empty());
    REQUIRE(registry->GetRecords().size() == recordsBefore);

    // External texture in the project is referenced in place.
    WriteTextFile(root.Path / "assets/models/Painted.obj",
        "mtllib Painted.mtl\n"
        "o PaintedMesh\n"
        "v 0 0 0\n"
        "v 1 0 0\n"
        "v 0 1 0\n"
        "vt 0 0\n"
        "vt 1 0\n"
        "vt 0 1\n"
        "vn 0 0 1\n"
        "usemtl Painted\n"
        "f 1/1/1 2/2/1 3/3/1\n");
    WriteTextFile(root.Path / "assets/models/Painted.mtl",
        "newmtl Painted\n"
        "Kd 0.2 0.4 0.6\n"
        "map_Kd Painted.ppm\n");
    WritePpm(root.Path / "assets/models/Painted.ppm");
    REQUIRE(registry->Scan(&error));
    REQUIRE(registry->Save(&error));
    const Mofai::AssetRecord* objRecord = registry->FindByPath("assets/models/Painted.obj");
    REQUIRE(objRecord != nullptr);

    REQUIRE(editor.SpawnModel(objRecord->Id, &error));
    REQUIRE(error.empty());
    const Mofai::Entity objRoot = editor.GetSelection();
    const Mofai::RenderableComponent& objRenderable =
        scene.GetRegistry().Get<Mofai::RenderableComponent>(objRoot);
    const Mofai::AssetRecord* objMaterialRecord = registry->Find(objRenderable.Material);
    REQUIRE(objMaterialRecord != nullptr);
    REQUIRE(objMaterialRecord->RelativePath.generic_string().find("Painted_") != std::string::npos);
    Mofai::MaterialFileData objMaterialFile;
    REQUIRE(Mofai::Editor::ReadMaterialAsset(
        *registry, objRenderable.Material, objMaterialFile, &error));
    REQUIRE(objMaterialFile.Tint.x == Catch::Approx(0.2f).margin(0.02f));
    REQUIRE(objMaterialFile.Tint.y == Catch::Approx(0.4f).margin(0.02f));
    REQUIRE(objMaterialFile.Tint.z == Catch::Approx(0.6f).margin(0.02f));
    const std::filesystem::path objTexture = Mofai::Editor::ResolveProjectTexturePath(
        objMaterialRecord->RelativePath, objMaterialFile.Texture, root.Path);
    REQUIRE(objTexture == "assets/models/Painted.ppm");
    REQUIRE_FALSE(std::filesystem::exists(
        root.Path / "assets/textures/imported/Painted_0_basecolor.png"));
}
