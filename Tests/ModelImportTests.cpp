#include <Animation/Animation.h>
#include <Assets/Assets.h>
#include <Editor/AssetBrowserModel.h>
#include <Editor/AssetsBrowserPanel.h>
#include <Editor/Editor.h>
#include <Editor/EditorIcons.h>
#include <Math/Math.h>
#include <Resources/ModelLoader.h>
#include <Resources/Resources.h>
#include <Runtime/RuntimeComponents.h>
#include <Scene/Scene.h>

#include <imgui.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    std::filesystem::path ModelFixture(const char* relative)
    {
        return std::filesystem::path{MF_ASSIMP_MODELS_DIR} / relative;
    }

    struct TempRoot
    {
        explicit TempRoot(const char* name)
            : Path(std::filesystem::temp_directory_path() /
                (std::string{"mofai_model_import_tests_"} + name))
        {
            std::error_code error;
            std::filesystem::remove_all(Path, error);
            std::filesystem::create_directories(Path, error);
        }

        ~TempRoot()
        {
            std::error_code error;
            std::filesystem::remove_all(Path, error);
        }

        std::filesystem::path Path;
    };

    void WriteText(const std::filesystem::path& path, std::string_view contents)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    }

    void CopyFixture(const char* relative, const std::filesystem::path& destination)
    {
        std::filesystem::create_directories(destination.parent_path());
        REQUIRE(std::filesystem::is_regular_file(ModelFixture(relative)));
        REQUIRE(std::filesystem::copy_file(
            ModelFixture(relative),
            destination,
            std::filesystem::copy_options::overwrite_existing));
    }

    void CopyFixtureDirectory(const char* relative, const std::filesystem::path& destination)
    {
        const auto source = ModelFixture(relative);
        REQUIRE(std::filesystem::is_directory(source));
        std::filesystem::create_directories(destination.parent_path());
        std::filesystem::copy(
            source,
            destination,
            std::filesystem::copy_options::recursive |
                std::filesystem::copy_options::overwrite_existing);
    }

    bool ContainsMessageContaining(
        const std::vector<std::string>& messages,
        std::string_view needle)
    {
        return std::any_of(messages.begin(), messages.end(), [needle](const std::string& message) {
            return message.find(needle) != std::string::npos;
        });
    }

    bool HasFiniteGeometry(const Mofai::MeshData& mesh)
    {
        if (mesh.Vertices.empty() || mesh.Indices.empty() || mesh.Indices.size() % 3u != 0u)
            return false;
        for (const std::uint32_t index : mesh.Indices)
        {
            if (index >= mesh.Vertices.size())
                return false;
        }
        for (const Mofai::ResourceVertex& vertex : mesh.Vertices)
        {
            const auto finite3 = [](const Mofai::Math::Vector3& value) {
                return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
            };
            if (!finite3(vertex.Position) || !finite3(vertex.Normal) ||
                !finite3(vertex.Tangent) || !finite3(vertex.Bitangent) ||
                !std::isfinite(vertex.TexCoord.x) || !std::isfinite(vertex.TexCoord.y) ||
                !std::isfinite(vertex.Color.x) || !std::isfinite(vertex.Color.y) ||
                !std::isfinite(vertex.Color.z) || !std::isfinite(vertex.Color.w))
                return false;
        }
        return true;
    }

    bool HasNonZeroVectorAttribute(
        const Mofai::MeshData& mesh,
        Mofai::Math::Vector3 Mofai::ResourceVertex::*member)
    {
        for (const Mofai::ResourceVertex& vertex : mesh.Vertices)
        {
            const Mofai::Math::Vector3& value = vertex.*member;
            if (value.x * value.x + value.y * value.y + value.z * value.z > 1e-8f)
                return true;
        }
        return false;
    }

    bool HasNonZeroTexCoord(const Mofai::MeshData& mesh)
    {
        for (const Mofai::ResourceVertex& vertex : mesh.Vertices)
        {
            if (std::abs(vertex.TexCoord.x) > 1e-8f || std::abs(vertex.TexCoord.y) > 1e-8f)
                return true;
        }
        return false;
    }

    bool MatricesNear(
        const Mofai::Math::Matrix4& left,
        const Mofai::Math::Matrix4& right,
        float tolerance = 2e-3f)
    {
        for (int column = 0; column < 4; ++column)
            for (int row = 0; row < 4; ++row)
                if (std::abs(left[column][row] - right[column][row]) > tolerance)
                    return false;
        return true;
    }

    bool VerifyNodeHierarchyAndWorldTransforms(const Mofai::ModelData& model)
    {
        if (model.Nodes.empty())
            return false;
        for (std::size_t index = 0; index < model.Nodes.size(); ++index)
        {
            const Mofai::ModelNode& node = model.Nodes[index];
            if (node.Name.empty())
                return false;
            if (node.Parent < -1 ||
                (node.Parent >= 0 && static_cast<std::size_t>(node.Parent) >= index))
                return false;
        }
        const auto verifyMesh = [&model](const Mofai::MeshData& mesh) {
            if (mesh.NodeIndex < 0 || static_cast<std::size_t>(mesh.NodeIndex) >= model.Nodes.size())
                return false;
            Mofai::Math::Matrix4 world{1.0f};
            int nodeIndex = mesh.NodeIndex;
            std::size_t guard = 0;
            while (nodeIndex >= 0)
            {
                if (static_cast<std::size_t>(nodeIndex) >= model.Nodes.size() ||
                    ++guard > model.Nodes.size())
                    return false;
                world = model.Nodes[static_cast<std::size_t>(nodeIndex)].LocalTransform.GetMatrix() * world;
                nodeIndex = model.Nodes[static_cast<std::size_t>(nodeIndex)].Parent;
            }
            return MatricesNear(world, mesh.NodeTransform.GetMatrix());
        };
        for (const Mofai::MeshData& mesh : model.Meshes)
            if (!verifyMesh(mesh))
                return false;
        for (const Mofai::SkinnedMeshData& mesh : model.SkinnedMeshes)
            if (!verifyMesh(mesh.Mesh))
                return false;
        return true;
    }

    bool HasTexture(
        const Mofai::ModelMaterial& material,
        std::string_view semantic,
        std::string_view pathNeedle)
    {
        for (const Mofai::TextureReference& texture : material.Textures)
        {
            if (texture.Semantic == semantic &&
                texture.Path.find(pathNeedle) != std::string::npos)
                return true;
        }
        return false;
    }

    struct ScopedHeadlessImGui
    {
        ScopedHeadlessImGui()
        {
            Context = ImGui::CreateContext();
            ImGui::SetCurrentContext(Context);
            ImGuiIO& io = ImGui::GetIO();
            io.DisplaySize = ImVec2(900.0f, 600.0f);
            io.DeltaTime = 1.0f / 60.0f;
            io.IniFilename = nullptr;
            io.LogFilename = nullptr;
            io.Fonts->AddFontDefault();
            unsigned char* pixels = nullptr;
            int width = 0;
            int height = 0;
            io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
            io.Fonts->SetTexID(ImTextureID{1});
        }

        ~ScopedHeadlessImGui()
        {
            if (Context)
                ImGui::DestroyContext(Context);
        }

        ImGuiContext* Context = nullptr;
    };
}

TEST_CASE("ModelLoader rejects invalid and unsupported model files with useful errors")
{
    TempRoot root("errors");
    Mofai::ModelData model;
    std::string error;

    REQUIRE_FALSE(Mofai::LoadModelFile({}, model, &error));
    REQUIRE(error.find("empty") != std::string::npos);

    error.clear();
    const auto unsupported = root.Path / "notes.txt";
    WriteText(unsupported, "not a model");
    REQUIRE_FALSE(Mofai::LoadModelFile(unsupported, model, &error));
    REQUIRE(error.find("unsupported model format") != std::string::npos);
    REQUIRE(error.find(".txt") != std::string::npos);
    REQUIRE(error.find(".glb") != std::string::npos);

    error.clear();
    REQUIRE_FALSE(Mofai::LoadModelFile(root.Path / "missing.fbx", model, &error));
    REQUIRE(error.find("does not exist") != std::string::npos);
    REQUIRE(error.find("missing.fbx") != std::string::npos);

    error.clear();
    const auto folderWithModelExtension = root.Path / "folder.obj";
    std::filesystem::create_directories(folderWithModelExtension);
    REQUIRE_FALSE(Mofai::LoadModelFile(folderWithModelExtension, model, &error));
    REQUIRE(error.find("not a regular file") != std::string::npos);

    error.clear();
    const auto brokenObj = root.Path / "Broken.obj";
    WriteText(brokenObj, "this is not a mesh\n");
    REQUIRE_FALSE(Mofai::LoadModelFile(brokenObj, model, &error));
    REQUIRE(error.find("Could not import model") != std::string::npos);
    REQUIRE(error.find("Broken.obj") != std::string::npos);
    REQUIRE_FALSE(model.IsValid());

    error.clear();
    const auto brokenGlb = root.Path / "Broken.glb";
    WriteText(brokenGlb, "not binary glTF");
    REQUIRE_FALSE(Mofai::LoadModelFile(brokenGlb, model, &error));
    REQUIRE(error.find("Could not import model") != std::string::npos);

    error.clear();
    const auto brokenFbx = root.Path / "Broken.FBX";
    WriteText(brokenFbx, "not an FBX document");
    REQUIRE_FALSE(Mofai::LoadModelFile(brokenFbx, model, &error));
    REQUIRE(error.find("Could not import model") != std::string::npos);

    // Extension validation and Assimp detection are case-insensitive.
    const auto uppercaseObj = root.Path / "Uppercase.OBJ";
    CopyFixture("OBJ/box.obj", uppercaseObj);
    error.clear();
    REQUIRE(Mofai::LoadModelFile(uppercaseObj, model, &error));
    REQUIRE(error.empty());
    REQUIRE(model.IsValid());
    REQUIRE(model.Meshes.size() == 1);

    const auto uppercaseFbx = root.Path / "Uppercase.FBX";
    CopyFixture("FBX/phong_cube.fbx", uppercaseFbx);
    error.clear();
    REQUIRE(Mofai::LoadModelFile(uppercaseFbx, model, &error));
    REQUIRE(error.empty());
    REQUIRE(model.IsValid());
    REQUIRE(model.Meshes.size() == 1);
}

TEST_CASE("ModelLoader imports every enabled model format through Assimp")
{
    struct FormatCase
    {
        const char* Fixture;
        std::size_t StaticMeshes;
        std::size_t SkinnedMeshes;
    };
    const FormatCase cases[] = {
        {"OBJ/box.obj", 1, 0},
        {"FBX/phong_cube.fbx", 1, 0},
        {"Collada/cube_triangulate.dae", 1, 0},
        {"STL/triangle.stl", 1, 0},
        {"PLY/cube.ply", 1, 0},
        {"PLY/cube_uv.ply", 1, 0},
        {"3DS/test1.3ds", 9, 0},
        {"3DS/cube_with_diffuse_texture.3DS", 1, 0},
        {"glTF/TwoBoxes/TwoBoxes.gltf", 2, 0},
        {"glTF2/BoxTextured-glTF/BoxTextured.gltf", 1, 0},
        {"glTF2/BoxTextured-glTF-Binary/BoxTextured.glb", 1, 0},
        {"FBX/animation_with_skeleton.fbx", 0, 1},
    };

    for (const FormatCase& testCase : cases)
    {
        INFO("Fixture: " << testCase.Fixture);
        Mofai::ModelData model;
        std::string error;
        REQUIRE(Mofai::LoadModelFile(ModelFixture(testCase.Fixture), model, &error));
        REQUIRE(error.empty());
        REQUIRE(model.IsValid());
        REQUIRE(model.Meshes.size() == testCase.StaticMeshes);
        REQUIRE(model.SkinnedMeshes.size() == testCase.SkinnedMeshes);
        REQUIRE_FALSE(model.Nodes.empty());
        REQUIRE_FALSE(model.Materials.empty());
        REQUIRE(VerifyNodeHierarchyAndWorldTransforms(model));
        for (const Mofai::MeshData& mesh : model.Meshes)
        {
            REQUIRE(HasFiniteGeometry(mesh));
            REQUIRE(mesh.MaterialIndex >= 0);
            REQUIRE(static_cast<std::size_t>(mesh.MaterialIndex) < model.Materials.size());
        }
        for (const Mofai::SkinnedMeshData& mesh : model.SkinnedMeshes)
        {
            REQUIRE(HasFiniteGeometry(mesh.Mesh));
            REQUIRE(mesh.IsValid());
            REQUIRE(mesh.Mesh.MaterialIndex >= 0);
            REQUIRE(static_cast<std::size_t>(mesh.Mesh.MaterialIndex) < model.Materials.size());
        }
    }
}

TEST_CASE("ModelLoader preserves FBX attributes, materials, and multi-mesh node hierarchy")
{
    std::string error;

    SECTION("FBX phong material and per-vertex attributes")
    {
        Mofai::ModelData model;
        REQUIRE(Mofai::LoadModelFile(ModelFixture("FBX/phong_cube.fbx"), model, &error));
        REQUIRE(error.empty());
        REQUIRE(model.Meshes.size() == 1);
        REQUIRE(model.Materials.size() == 1);
        REQUIRE(model.Nodes.size() == 2);
        REQUIRE(model.Nodes[0].Name == "RootNode");
        REQUIRE(model.Nodes[0].Parent == -1);
        REQUIRE(model.Nodes[1].Name == "pCube1");
        REQUIRE(model.Nodes[1].Parent == 0);
        REQUIRE(model.Nodes[1].LocalTransform.Position.x == Catch::Approx(0.0f).margin(0.001f));

        const Mofai::ModelMaterial& material = model.Materials[0];
        REQUIRE(material.Name == "phong1");
        REQUIRE(material.BaseColor.r == Catch::Approx(0.5f).margin(0.01f));
        REQUIRE(material.BaseColor.g == Catch::Approx(0.25f).margin(0.01f));
        REQUIRE(material.BaseColor.b == Catch::Approx(0.25f).margin(0.01f));
        REQUIRE(material.EmissiveColor.r == Catch::Approx(0.25f).margin(0.01f));
        REQUIRE(material.SpecularColor.b == Catch::Approx(0.5f).margin(0.01f));
        REQUIRE(material.Shininess == Catch::Approx(10.0f).margin(0.1f));
        REQUIRE(material.Opacity == Catch::Approx(0.5f).margin(0.01f));

        const Mofai::MeshData& mesh = model.Meshes[0];
        REQUIRE(mesh.MaterialIndex == 0);
        REQUIRE(mesh.NodeIndex == 1);
        REQUIRE(mesh.Vertices.size() == 24);
        REQUIRE(mesh.Indices.size() == 36);
        REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Normal));
        REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Tangent));
        REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Bitangent));
        REQUIRE(HasNonZeroTexCoord(mesh));
    }

    SECTION("FBX multi-mesh instances preserve node transforms and material assignments")
    {
        Mofai::ModelData model;
        REQUIRE(Mofai::LoadModelFile(ModelFixture("FBX/cubes_with_names.fbx"), model, &error));
        REQUIRE(error.empty());
        REQUIRE(model.Meshes.size() == 4);
        REQUIRE(model.SkinnedMeshes.empty());
        REQUIRE(model.Materials.size() == 2);
        REQUIRE(model.Nodes.size() == 5);
        REQUIRE(VerifyNodeHierarchyAndWorldTransforms(model));

        REQUIRE(model.Materials[0].Name == "Mat_Green");
        REQUIRE(model.Materials[0].BaseColor.g == Catch::Approx(0.8f).margin(0.01f));
        REQUIRE(model.Materials[1].Name == "Mat_Red");
        REQUIRE(model.Materials[1].BaseColor.r == Catch::Approx(0.8f).margin(0.01f));

        REQUIRE(model.Meshes[0].MaterialIndex == 0);
        REQUIRE(model.Meshes[1].MaterialIndex == 0);
        REQUIRE(model.Meshes[2].MaterialIndex == 1);
        REQUIRE(model.Meshes[3].MaterialIndex == 1);
        for (const Mofai::MeshData& mesh : model.Meshes)
        {
            REQUIRE(mesh.NodeIndex > 0);
            REQUIRE(mesh.NodeTransform.Scale.x > 7.0f);
            REQUIRE(mesh.NodeTransform.Scale.y > 7.0f);
            REQUIRE(mesh.NodeTransform.Scale.z > 7.0f);
            REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Normal));
        }
        REQUIRE(model.Meshes[0].NodeTransform.Position.x == Catch::Approx(-1.04024f).margin(0.01f));
        REQUIRE(model.Meshes[0].NodeTransform.Position.y == Catch::Approx(0.998289f).margin(0.01f));
        REQUIRE(model.Meshes[0].NodeTransform.Position.z == Catch::Approx(-1.04376f).margin(0.01f));
        REQUIRE(model.Meshes[0].NodeTransform.Scale.x == Catch::Approx(10.0f).margin(0.01f));
        REQUIRE(model.Meshes[3].Vertices.size() == 444);
        REQUIRE(model.Meshes[3].Indices.size() == 1152);
    }
}

TEST_CASE("ModelLoader preserves multi-mesh materials, UVs, tangents, and texture references")
{
    std::string error;

    SECTION("3DS multi-mesh scene with three textured materials")
    {
        Mofai::ModelData model;
        REQUIRE(Mofai::LoadModelFile(ModelFixture("3DS/test1.3ds"), model, &error));
        REQUIRE(error.empty());
        REQUIRE(model.Meshes.size() == 9);
        REQUIRE(model.Nodes.size() == 10);
        REQUIRE(model.Materials.size() == 3);
        REQUIRE(VerifyNodeHierarchyAndWorldTransforms(model));
        for (const Mofai::ModelMaterial& material : model.Materials)
        {
            REQUIRE_FALSE(material.Name.empty());
            REQUIRE_FALSE(material.Textures.empty());
            REQUIRE(material.Textures.front().Semantic == "diffuse");
            REQUIRE_FALSE(material.Textures.front().Path.empty());
        }
        for (const Mofai::MeshData& mesh : model.Meshes)
        {
            REQUIRE(mesh.MaterialIndex >= 0);
            REQUIRE(mesh.MaterialIndex < 3);
            REQUIRE(mesh.NodeTransform.Scale.x > 0.0f);
            REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Normal));
            REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Tangent));
            REQUIRE(HasNonZeroTexCoord(mesh));
        }
    }

    SECTION("3DS diffuse texture reference is preserved")
    {
        Mofai::ModelData model;
        REQUIRE(Mofai::LoadModelFile(
            ModelFixture("3DS/cube_with_diffuse_texture.3DS"), model, &error));
        REQUIRE(error.empty());
        REQUIRE(model.Meshes.size() == 1);
        REQUIRE(model.Materials.size() == 1);
        REQUIRE(HasTexture(model.Materials[0], "diffuse", "TEST.PNG"));
        const Mofai::MeshData& mesh = model.Meshes[0];
        REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Normal));
        REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Tangent));
        REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Bitangent));
        REQUIRE(HasNonZeroTexCoord(mesh));
    }

    SECTION("glTF and GLB preserve textured material and full vertex attributes")
    {
        struct Case
        {
            const char* Fixture;
            const char* ExpectedTexturePath;
        };
        const Case cases[] = {
            {"glTF2/BoxTextured-glTF/BoxTextured.gltf", "CesiumLogoFlat.png"},
            {"glTF2/BoxTextured-glTF-Binary/BoxTextured.glb", "*0"},
        };
        for (const Case& testCase : cases)
        {
            INFO("Fixture: " << testCase.Fixture);
            Mofai::ModelData model;
            REQUIRE(Mofai::LoadModelFile(ModelFixture(testCase.Fixture), model, &error));
            REQUIRE(error.empty());
            REQUIRE(model.Meshes.size() == 1);
            REQUIRE(model.Materials.size() >= 1);
            REQUIRE(model.Materials[0].Name == "Texture");
            REQUIRE(HasTexture(model.Materials[0], "diffuse", testCase.ExpectedTexturePath));
            REQUIRE(model.Meshes[0].MaterialIndex == 0);
            REQUIRE(model.Meshes[0].Vertices.size() == 24);
            REQUIRE(model.Meshes[0].Indices.size() == 36);
            REQUIRE(HasNonZeroVectorAttribute(model.Meshes[0], &Mofai::ResourceVertex::Normal));
            REQUIRE(HasNonZeroVectorAttribute(model.Meshes[0], &Mofai::ResourceVertex::Tangent));
            REQUIRE(HasNonZeroVectorAttribute(model.Meshes[0], &Mofai::ResourceVertex::Bitangent));
            REQUIRE(HasNonZeroTexCoord(model.Meshes[0]));
        }
    }

    SECTION("PLY UVs and tangents are preserved")
    {
        Mofai::ModelData model;
        REQUIRE(Mofai::LoadModelFile(ModelFixture("PLY/cube_uv.ply"), model, &error));
        REQUIRE(error.empty());
        REQUIRE(model.Meshes.size() == 1);
        REQUIRE(model.Meshes[0].Vertices.size() == 24);
        REQUIRE(model.Meshes[0].Indices.size() == 36);
        REQUIRE(HasNonZeroVectorAttribute(model.Meshes[0], &Mofai::ResourceVertex::Normal));
        REQUIRE(HasNonZeroVectorAttribute(model.Meshes[0], &Mofai::ResourceVertex::Tangent));
        REQUIRE(HasNonZeroVectorAttribute(model.Meshes[0], &Mofai::ResourceVertex::Bitangent));
        REQUIRE(HasNonZeroTexCoord(model.Meshes[0]));
    }
}

TEST_CASE("ModelLoader preserves glTF mesh instances, node hierarchy, and material colors")
{
    Mofai::ModelData model;
    std::string error;
    REQUIRE(Mofai::LoadModelFile(ModelFixture("glTF/TwoBoxes/TwoBoxes.gltf"), model, &error));
    REQUIRE(error.empty());
    REQUIRE(model.Meshes.size() == 2);
    REQUIRE(model.Nodes.size() == 3);
    REQUIRE(model.Materials.size() == 1);
    REQUIRE(VerifyNodeHierarchyAndWorldTransforms(model));

    REQUIRE(model.Nodes[0].Name == "node_1");
    REQUIRE(model.Nodes[0].Parent == -1);
    REQUIRE(model.Nodes[1].Name == "BottomBox");
    REQUIRE(model.Nodes[1].Parent == 0);
    REQUIRE(model.Nodes[2].Name == "TopBox");
    REQUIRE(model.Nodes[2].Parent == 0);

    REQUIRE(model.Materials[0].Name == "Effect-Red");
    REQUIRE(model.Materials[0].BaseColor.r == Catch::Approx(0.8f).margin(0.01f));
    REQUIRE(model.Materials[0].BaseColor.g == Catch::Approx(0.0f).margin(0.01f));
    REQUIRE(model.Materials[0].BaseColor.b == Catch::Approx(0.0f).margin(0.01f));
    REQUIRE(model.Materials[0].SpecularColor.r == Catch::Approx(0.2f).margin(0.01f));
    REQUIRE(model.Materials[0].Shininess == Catch::Approx(256.0f).margin(0.1f));

    REQUIRE(model.Meshes[0].MaterialIndex == 0);
    REQUIRE(model.Meshes[1].MaterialIndex == 0);
    REQUIRE(model.Meshes[0].NodeIndex == 1);
    REQUIRE(model.Meshes[1].NodeIndex == 2);
    REQUIRE(model.Meshes[0].NodeTransform.Position.x == Catch::Approx(0.0f).margin(0.001f));
    REQUIRE(model.Meshes[0].NodeTransform.Position.y == Catch::Approx(0.0f).margin(0.001f));
    REQUIRE(model.Meshes[0].NodeTransform.Position.z == Catch::Approx(0.0f).margin(0.001f));
    REQUIRE(model.Meshes[1].NodeTransform.Position.x == Catch::Approx(0.0f).margin(0.001f));
    REQUIRE(model.Meshes[1].NodeTransform.Position.y == Catch::Approx(1.0f).margin(0.001f));
    REQUIRE(model.Meshes[1].NodeTransform.Position.z == Catch::Approx(0.0f).margin(0.001f));
    REQUIRE(model.Meshes[0].NodeTransform.Scale.x == Catch::Approx(1.0f).margin(0.001f));
    REQUIRE(model.Meshes[1].NodeTransform.Scale.x == Catch::Approx(0.5f).margin(0.001f));
    REQUIRE(model.Meshes[1].NodeTransform.Scale.y == Catch::Approx(0.5f).margin(0.001f));
    REQUIRE(model.Meshes[1].NodeTransform.Scale.z == Catch::Approx(0.5f).margin(0.001f));
    for (const Mofai::MeshData& mesh : model.Meshes)
        REQUIRE(HasNonZeroVectorAttribute(mesh, &Mofai::ResourceVertex::Normal));
}

TEST_CASE("ModelLoader preserves FBX skeleton, vertex skinning, and animation")
{
    Mofai::ModelData model;
    std::string error;
    REQUIRE(Mofai::LoadModelFile(
        ModelFixture("FBX/animation_with_skeleton.fbx"), model, &error));
    REQUIRE(error.empty());
    REQUIRE(model.Meshes.empty());
    REQUIRE(model.SkinnedMeshes.size() == 1);
    REQUIRE(model.Materials.size() >= 1);
    REQUIRE(model.Nodes.size() == 21);
    REQUIRE(model.Rig.GetBoneCount() == 14);
    REQUIRE(model.Animations.size() == 1);
    REQUIRE(VerifyNodeHierarchyAndWorldTransforms(model));

    const Mofai::SkinnedMeshData& skinned = model.SkinnedMeshes[0];
    REQUIRE(skinned.IsValid());
    REQUIRE(skinned.Mesh.Vertices.size() == 2464);
    REQUIRE(skinned.Mesh.Indices.size() == 6336);
    REQUIRE(skinned.BindPositions.size() == skinned.Mesh.Vertices.size());
    REQUIRE(skinned.Influences.size() == skinned.Mesh.Vertices.size());
    for (std::size_t index = 0; index < skinned.BindPositions.size(); ++index)
    {
        const auto& bind = skinned.BindPositions[index];
        const auto& position = skinned.Mesh.Vertices[index].Position;
        if (bind.x != position.x || bind.y != position.y || bind.z != position.z)
            FAIL("Bind position does not match the skinned mesh position.");
    }

    std::size_t weightedVertices = 0;
    for (const Mofai::SkinInfluence& influence : skinned.Influences)
    {
        bool hasWeight = false;
        for (int slot = 0; slot < 4; ++slot)
        {
            if (influence.Weights[slot] > 0.0f)
            {
                hasWeight = true;
                REQUIRE(influence.Bones[slot] >= 0);
                REQUIRE(influence.Bones[slot] < model.Rig.GetBoneCount());
                REQUIRE(influence.Weights[slot] <= 1.0001f);
            }
        }
        if (hasWeight)
            ++weightedVertices;
    }
    REQUIRE(weightedVertices > 0);

    const Mofai::AnimationClip& clip = model.Animations[0];
    REQUIRE_FALSE(clip.Name.empty());
    REQUIRE(clip.Duration == Catch::Approx(0.833333f).margin(0.01f));
    REQUIRE(clip.Channels.size() == 14);
    for (const Mofai::BoneAnimationChannel& channel : clip.Channels)
    {
        REQUIRE(model.Rig.IsValidBone(channel.Bone));
        REQUIRE_FALSE(channel.Positions.empty());
        REQUIRE_FALSE(channel.Rotations.empty());
        REQUIRE_FALSE(channel.Scales.empty());
        for (const auto& key : channel.Positions)
            REQUIRE(key.Time >= 0.0f);
        for (const auto& key : channel.Rotations)
        {
            REQUIRE(key.Time >= 0.0f);
            REQUIRE(std::isfinite(key.Value.w));
        }
    }

    Mofai::SampledPose pose;
    Mofai::AnimationSampler::Evaluate(clip, model.Rig, clip.Duration * 0.5f, false, pose);
    REQUIRE(pose.IsCompatibleWith(model.Rig));
    std::vector<Mofai::Math::Vector3> skinnedPositions;
    Mofai::SkinPositions(
        skinned.BindPositions, skinned.Influences, model.Rig, pose, skinnedPositions);
    REQUIRE(skinnedPositions.size() == skinned.BindPositions.size());
    for (const Mofai::Math::Vector3& position : skinnedPositions)
    {
        REQUIRE(std::isfinite(position.x));
        REQUIRE(std::isfinite(position.y));
        REQUIRE(std::isfinite(position.z));
    }
}

TEST_CASE("Asset classification and Content Browser model recognize expanded model formats")
{
    using Mofai::AssetType;
    const char* extensions[] = {
        ".obj", ".OBJ", ".fbx", ".FBX", ".gltf", ".GLTF", ".glb", ".GLB",
        ".dae", ".DAE", ".stl", ".STL", ".ply", ".PLY", ".3ds", ".3DS",
    };
    for (const char* extension : extensions)
    {
        INFO("Extension: " << extension);
        REQUIRE(Mofai::ClassifyAssetType(std::filesystem::path{"models/Sample"} += extension) ==
            AssetType::Model);
    }
    REQUIRE(Mofai::ClassifyAssetType("models/Sample.xyz") == AssetType::Unknown);
    REQUIRE(Mofai::ClassifyAssetType("models/Sample.txt") == AssetType::Text);

    TempRoot root("classification");
    const char* filenames[] = {
        "assets/models/Sample.FBX",
        "assets/models/Sample.obj",
        "assets/models/Sample.GLTF",
        "assets/models/Sample.glb",
        "assets/models/Sample.DAE",
        "assets/models/Sample.stl",
        "assets/models/Sample.PLY",
        "assets/models/Sample.3DS",
    };
    for (const char* filename : filenames)
        WriteText(root.Path / filename, "placeholder");

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(root.Path, ".mofai/assets.artdb", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(registry.Save(&error));
    REQUIRE(error.empty());

    namespace BrowserModel = Mofai::Editor::AssetBrowserModel;
    const auto assets = BrowserModel::GetFolderAssets(registry, "assets/models");
    REQUIRE(assets.size() == 8);
    for (const Mofai::AssetRecord* record : assets)
    {
        REQUIRE(record != nullptr);
        REQUIRE(record->Type == AssetType::Model);
    }
    REQUIRE(BrowserModel::IconForAssetType(AssetType::Model) ==
        Mofai::Editor::EditorIcon::Mesh);
    const auto matches = BrowserModel::SearchAssets(registry, {}, "sample.fbx");
    REQUIRE(matches.size() == 1);
    REQUIRE(matches[0]->RelativePath.generic_string() == "assets/models/Sample.FBX");
}

TEST_CASE("ResourceManager preserves single-mesh and full-model loading semantics")
{
    TempRoot root("resource_manager");
    CopyFixture("STL/triangle.stl", root.Path / "assets/models/Triangle.STL");
    CopyFixture("FBX/cubes_with_names.fbx", root.Path / "assets/models/Cubes.FBX");
    CopyFixture("FBX/animation_with_skeleton.fbx", root.Path / "assets/models/Skinned.fbx");
    CopyFixture("OBJ/box.obj", root.Path / "assets/models/Single.obj");
    WriteText(root.Path / "assets/models/Broken.FBX", "not an FBX document");

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Load(root.Path, ".mofai/assets.artdb", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(registry.Save(&error));
    REQUIRE(error.empty());

    const auto findId = [&registry](const char* relative) {
        const Mofai::AssetRecord* record = registry.FindByPath(relative);
        REQUIRE(record != nullptr);
        REQUIRE(record->Type == Mofai::AssetType::Model);
        return record->Id;
    };
    const Mofai::AssetId triangleId = findId("assets/models/Triangle.STL");
    const Mofai::AssetId cubesId = findId("assets/models/Cubes.FBX");
    const Mofai::AssetId skinnedId = findId("assets/models/Skinned.fbx");
    const Mofai::AssetId singleObjId = findId("assets/models/Single.obj");
    const Mofai::AssetId brokenId = findId("assets/models/Broken.FBX");

    Mofai::ResourceManager resources;
    resources.Initialize(&registry, root.Path);

    SECTION("Single static mesh loads as MeshData and shares cached payloads")
    {
        const Mofai::ResourceHandle handle =
            resources.LoadAsset<Mofai::MeshData>(triangleId, &error);
        REQUIRE(handle);
        REQUIRE(error.empty());
        REQUIRE(handle.Type == Mofai::ResourceType::Mesh);
        const Mofai::MeshData* mesh = resources.Get<Mofai::MeshData>(handle);
        REQUIRE(mesh != nullptr);
        REQUIRE(mesh->Vertices.size() == 3);
        REQUIRE(mesh->Indices.size() == 3);

        const Mofai::ResourceHandle again =
            resources.LoadAsset<Mofai::MeshData>(triangleId, &error);
        REQUIRE(again == handle);
        REQUIRE(resources.Get<Mofai::MeshData>(again) == mesh);
        const Mofai::ResourceHandle byPath =
            resources.LoadPath<Mofai::MeshData>("assets/models/Triangle.STL", &error);
        REQUIRE(byPath == handle);
        REQUIRE(resources.GetLoadedCount() == 1);

        REQUIRE(resources.Release(handle));
        REQUIRE(resources.IsLoaded(again));
        REQUIRE(resources.Release(again));
        REQUIRE(resources.IsLoaded(byPath));
        REQUIRE(resources.Release(byPath));
        REQUIRE_FALSE(resources.IsLoaded(handle));
        REQUIRE(resources.GetLoadedCount() == 0);
    }

    SECTION("Single OBJ mesh loads as both MeshData and full ModelData")
    {
        const Mofai::ResourceHandle meshHandle =
            resources.LoadAsset<Mofai::MeshData>(singleObjId, &error);
        REQUIRE(meshHandle);
        REQUIRE(resources.Get<Mofai::MeshData>(meshHandle) != nullptr);
        const Mofai::ResourceHandle modelHandle =
            resources.LoadAsset<Mofai::ModelData>(singleObjId, &error);
        REQUIRE(modelHandle);
        REQUIRE(modelHandle != meshHandle);
        const Mofai::ModelData* model = resources.Get<Mofai::ModelData>(modelHandle);
        REQUIRE(model != nullptr);
        REQUIRE(model->Meshes.size() == 1);
        REQUIRE_FALSE(model->Materials.empty());
        REQUIRE_FALSE(model->Nodes.empty());
        REQUIRE(resources.Release(meshHandle));
        REQUIRE(resources.Release(modelHandle));
        REQUIRE(resources.GetLoadedCount() == 0);
    }

    SECTION("Single skinned mesh loads as base MeshData and full ModelData")
    {
        const Mofai::ResourceHandle meshHandle =
            resources.LoadAsset<Mofai::MeshData>(skinnedId, &error);
        REQUIRE(meshHandle);
        const Mofai::MeshData* mesh = resources.Get<Mofai::MeshData>(meshHandle);
        REQUIRE(mesh != nullptr);
        REQUIRE(HasFiniteGeometry(*mesh));
        REQUIRE(resources.Release(meshHandle));

        const Mofai::ResourceHandle modelHandle =
            resources.LoadAsset<Mofai::ModelData>(skinnedId, &error);
        REQUIRE(modelHandle);
        const Mofai::ModelData* model = resources.Get<Mofai::ModelData>(modelHandle);
        REQUIRE(model != nullptr);
        REQUIRE(model->SkinnedMeshes.size() == 1);
        REQUIRE(model->Rig.GetBoneCount() == 14);
        REQUIRE(model->Animations.size() == 1);
        REQUIRE(resources.Release(modelHandle));
        REQUIRE(resources.GetLoadedCount() == 0);
    }

    SECTION("Multi-mesh models reject MeshData loads without silently dropping meshes")
    {
        const std::size_t loadedBefore = resources.GetLoadedCount();
        const Mofai::ResourceHandle meshHandle =
            resources.LoadAsset<Mofai::MeshData>(cubesId, &error);
        REQUIRE_FALSE(meshHandle);
        REQUIRE(error.find("contains 4 meshes") != std::string::npos);
        REQUIRE(error.find("single MeshData") != std::string::npos);
        REQUIRE(error.find("complete ModelData") != std::string::npos);
        REQUIRE(resources.GetLoadedCount() == loadedBefore);

        error.clear();
        const Mofai::ResourceHandle modelHandle =
            resources.LoadAsset<Mofai::ModelData>(cubesId, &error);
        REQUIRE(modelHandle);
        REQUIRE(error.empty());
        const Mofai::ModelData* model = resources.Get<Mofai::ModelData>(modelHandle);
        REQUIRE(model != nullptr);
        REQUIRE(model->Meshes.size() == 4);
        REQUIRE(model->Materials.size() == 2);
        REQUIRE(model->Nodes.size() == 5);

        const Mofai::ResourceHandle byPath =
            resources.LoadPath<Mofai::ModelData>("assets/models/Cubes.FBX", &error);
        REQUIRE(byPath == modelHandle);
        REQUIRE(resources.Get<Mofai::ModelData>(byPath) == model);
        REQUIRE(resources.GetLoadedCount() == 1);
        REQUIRE(resources.Release(modelHandle));
        REQUIRE(resources.IsLoaded(byPath));
        REQUIRE(resources.Release(byPath));
        REQUIRE(resources.GetLoadedCount() == 0);
    }

    SECTION("Failed imports report useful errors and do not poison the cache")
    {
        const Mofai::ResourceHandle modelHandle =
            resources.LoadAsset<Mofai::ModelData>(brokenId, &error);
        REQUIRE_FALSE(modelHandle);
        REQUIRE(error.find("Broken.FBX") != std::string::npos);
        REQUIRE(error.find("Could not import model") != std::string::npos);
        REQUIRE(resources.GetLoadedCount() == 0);
        REQUIRE_FALSE(resources.LoadPath<Mofai::ModelData>(
            root.Path / "assets/models/Missing.fbx", &error));
        REQUIRE(error.find("does not exist") != std::string::npos);
        REQUIRE(resources.GetLoadedCount() == 0);
    }
}

TEST_CASE("Editor spawns imported models with world transforms and reports failures")
{
    TempRoot root("editor_spawning");
    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.CreateProject(root.Path, "Imported Models", &error));
    REQUIRE(error.empty());

    CopyFixture("STL/triangle.stl", root.Path / "assets/models/Triangle.STL");
    CopyFixture("FBX/cubes_with_names.fbx", root.Path / "assets/models/Cubes.FBX");
    CopyFixture("FBX/animation_with_skeleton.fbx", root.Path / "assets/models/Skinned.fbx");
    CopyFixtureDirectory("glTF/TwoBoxes", root.Path / "assets/models/TwoBoxes");
    WriteText(root.Path / "assets/models/Broken.FBX", "not an FBX document");
    REQUIRE(editor.GetAssetRegistry()->Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(editor.GetAssetRegistry()->Save(&error));
    REQUIRE(error.empty());

    const auto findId = [&editor](const char* relative) {
        const Mofai::AssetRecord* record = editor.GetAssetRegistry()->FindByPath(relative);
        REQUIRE(record != nullptr);
        REQUIRE(record->Type == Mofai::AssetType::Model);
        return record->Id;
    };
    const Mofai::AssetId triangleId = findId("assets/models/Triangle.STL");
    const Mofai::AssetId cubesId = findId("assets/models/Cubes.FBX");
    const Mofai::AssetId skinnedId = findId("assets/models/Skinned.fbx");
    const Mofai::AssetId twoBoxesId = findId("assets/models/TwoBoxes/TwoBoxes.gltf");
    const Mofai::AssetId brokenId = findId("assets/models/Broken.FBX");

    const auto resetScene = [&scene, &editor]() {
        scene.Clear();
        REQUIRE(editor.SetSelection({}));
    };

    SECTION("Uppercase STL format spawns through the existing model workflow")
    {
        REQUIRE(editor.SpawnModel(triangleId, &error));
        REQUIRE(error.empty());
        REQUIRE(scene.GetEntities().size() == 1);
        const Mofai::Entity entity = editor.GetSelection();
        REQUIRE(scene.GetName(entity) == "Triangle");
        const Mofai::RenderableComponent& renderable =
            scene.GetRegistry().Get<Mofai::RenderableComponent>(entity);
        REQUIRE(renderable.Model == triangleId);
        REQUIRE(renderable.Material.IsValid());
        REQUIRE(renderable.MeshIndex == 0);
        REQUIRE_FALSE(renderable.Skinned);
        REQUIRE(MatricesNear(scene.GetWorldTransform(entity), Mofai::Math::Matrix4{1.0f}));
    }

    SECTION("glTF multi-mesh model preserves per-instance world placement")
    {
        Mofai::ModelData expected;
        REQUIRE(Mofai::LoadModelFile(
            ModelFixture("glTF/TwoBoxes/TwoBoxes.gltf"), expected, &error));
        REQUIRE(editor.SpawnModel(twoBoxesId, &error));
        REQUIRE(error.empty());
        REQUIRE(scene.GetEntities().size() == 2);
        const Mofai::Entity rootEntity = editor.GetSelection();
        REQUIRE(scene.GetName(rootEntity) == "TwoBoxes");
        REQUIRE(scene.GetChildren(rootEntity).size() == 1);
        const Mofai::Entity childEntity = scene.GetChildren(rootEntity).front();
        const Mofai::RenderableComponent& rootRenderable =
            scene.GetRegistry().Get<Mofai::RenderableComponent>(rootEntity);
        const Mofai::RenderableComponent& childRenderable =
            scene.GetRegistry().Get<Mofai::RenderableComponent>(childEntity);
        REQUIRE(rootRenderable.Model == twoBoxesId);
        REQUIRE(rootRenderable.MeshIndex == 0);
        REQUIRE(childRenderable.Model == twoBoxesId);
        REQUIRE(childRenderable.MeshIndex == 1);
        REQUIRE(MatricesNear(
            scene.GetWorldTransform(rootEntity),
            expected.Meshes[0].NodeTransform.GetMatrix()));
        REQUIRE(MatricesNear(
            scene.GetWorldTransform(childEntity),
            expected.Meshes[1].NodeTransform.GetMatrix()));
    }

    SECTION("FBX multi-mesh model spawns every mesh at its imported transform")
    {
        Mofai::ModelData expected;
        REQUIRE(Mofai::LoadModelFile(
            ModelFixture("FBX/cubes_with_names.fbx"), expected, &error));
        REQUIRE(expected.Meshes.size() == 4);
        REQUIRE(editor.SpawnModel(cubesId, &error));
        REQUIRE(error.empty());
        REQUIRE(scene.GetEntities().size() == 4);
        const Mofai::Entity rootEntity = editor.GetSelection();
        REQUIRE(scene.GetName(rootEntity) == "Cubes");
        REQUIRE(scene.GetChildren(rootEntity).size() == 3);
        std::vector<bool> seen(expected.Meshes.size(), false);
        for (const Mofai::Entity entity : scene.GetEntities())
        {
            const Mofai::RenderableComponent& renderable =
                scene.GetRegistry().Get<Mofai::RenderableComponent>(entity);
            REQUIRE(renderable.Model == cubesId);
            REQUIRE(renderable.MeshIndex < expected.Meshes.size());
            REQUIRE_FALSE(renderable.Skinned);
            seen[renderable.MeshIndex] = true;
            REQUIRE(MatricesNear(
                scene.GetWorldTransform(entity),
                expected.Meshes[renderable.MeshIndex].NodeTransform.GetMatrix()));
        }
        REQUIRE(std::all_of(seen.begin(), seen.end(), [](bool value) { return value; }));
    }

    SECTION("FBX skinned model spawns a skinned renderable preserving its node transform")
    {
        Mofai::ModelData expected;
        REQUIRE(Mofai::LoadModelFile(
            ModelFixture("FBX/animation_with_skeleton.fbx"), expected, &error));
        REQUIRE(expected.SkinnedMeshes.size() == 1);
        REQUIRE(editor.SpawnModel(skinnedId, &error));
        REQUIRE(error.empty());
        REQUIRE(scene.GetEntities().size() == 1);
        const Mofai::Entity entity = editor.GetSelection();
        REQUIRE(scene.GetName(entity) == "Skinned");
        const Mofai::RenderableComponent& renderable =
            scene.GetRegistry().Get<Mofai::RenderableComponent>(entity);
        REQUIRE(renderable.Model == skinnedId);
        REQUIRE(renderable.MeshIndex == 0);
        REQUIRE(renderable.Skinned);
        REQUIRE(MatricesNear(
            scene.GetWorldTransform(entity),
            expected.SkinnedMeshes[0].Mesh.NodeTransform.GetMatrix()));
    }

    SECTION("Failed spawn reports the path and leaves the scene unchanged")
    {
        REQUIRE(editor.SpawnModel(triangleId, &error));
        const std::size_t entitiesBefore = scene.GetEntities().size();
        error.clear();
        REQUIRE_FALSE(editor.SpawnModel(brokenId, &error));
        REQUIRE(error.find("Broken.FBX") != std::string::npos);
        REQUIRE(error.find("Could not import model") != std::string::npos);
        REQUIRE(scene.GetEntities().size() == entitiesBefore);
    }

    resetScene();
}

TEST_CASE("Content Browser double-click spawns recognized models and logs import failures")
{
    TempRoot root("asset_browser_spawn");
    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.CreateProject(root.Path, "Browser Imports", &error));
    REQUIRE(error.empty());

    // Root-level files sort deterministically: "Broken.FBX" first, "Triangle.STL" second.
    WriteText(root.Path / "Broken.FBX", "not an FBX document");
    CopyFixture("STL/triangle.stl", root.Path / "Triangle.STL");
    REQUIRE(editor.GetAssetRegistry()->Scan(&error));
    REQUIRE(error.empty());
    REQUIRE(editor.GetAssetRegistry()->Save(&error));
    REQUIRE(error.empty());
    const Mofai::AssetRecord* triangleRecord =
        editor.GetAssetRegistry()->FindByPath("Triangle.STL");
    REQUIRE(triangleRecord != nullptr);
    REQUIRE(triangleRecord->Type == Mofai::AssetType::Model);
    const Mofai::AssetRecord* brokenRecord =
        editor.GetAssetRegistry()->FindByPath("Broken.FBX");
    REQUIRE(brokenRecord != nullptr);
    REQUIRE(brokenRecord->Type == Mofai::AssetType::Model);

    ScopedHeadlessImGui imgui;
    Mofai::Editor::AssetsBrowserPanel panel;
    Mofai::Editor::PanelContext context;
    context.Owner = &editor;
    context.ActiveProject = editor.GetActiveProject();
    context.Assets = editor.GetAssetRegistry();
    context.ActiveScene = &scene;

    const auto renderFrame = [&]() {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(900.0f, 600.0f), ImGuiCond_Always);
        panel.Render(context);
        ImGui::Render();
    };
    renderFrame();
    renderFrame();

    ImGuiIO& io = ImGui::GetIO();
    io.MouseDoubleClickTime = 5.0f;
    io.MouseSingleClickDelay = 6.0f;
    const auto doubleClickTile = [&](float x, float y) {
        io.MouseClickedLastCount[ImGuiMouseButton_Left] = 0;
        io.MouseClickedTime[ImGuiMouseButton_Left] = -1.0e9;
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, false);
        renderFrame();
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, true);
        renderFrame();
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, false);
        renderFrame();
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, true);
        renderFrame();
        io.AddMousePosEvent(x, y);
        io.AddMouseButtonEvent(0, false);
        renderFrame();
    };

    // First tile is the invalid FBX: double-click logs a useful error without changing the scene.
    doubleClickTile(67.0f, 130.0f);
    REQUIRE(scene.GetEntities().empty());
    REQUIRE(ContainsMessageContaining(
        editor.GetConsoleMessages(), "Spawn model failed:"));
    REQUIRE(ContainsMessageContaining(editor.GetConsoleMessages(), "Broken.FBX"));

    // Second tile is the valid STL: double-click spawns it through the existing editor workflow.
    doubleClickTile(194.0f, 130.0f);
    REQUIRE(scene.GetEntities().size() == 1);
    const Mofai::Entity rootEntity = editor.GetSelection();
    REQUIRE(rootEntity);
    REQUIRE(scene.GetName(rootEntity) == "Triangle");
    const Mofai::RenderableComponent& renderable =
        scene.GetRegistry().Get<Mofai::RenderableComponent>(rootEntity);
    // Spawning may rescan the asset registry to register imported materials, so re-fetch the
    // model record by path instead of retaining a pointer into the database vector.
    const Mofai::AssetRecord* spawnedModelRecord =
        editor.GetAssetRegistry()->FindByPath("Triangle.STL");
    REQUIRE(spawnedModelRecord != nullptr);
    REQUIRE(renderable.Model == spawnedModelRecord->Id);
    REQUIRE(renderable.MeshIndex == 0);
    REQUIRE_FALSE(renderable.Skinned);
}
