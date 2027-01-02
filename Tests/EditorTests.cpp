#include <Assets/ActionMapAsset.h>
#include <Editor/AssetBrowserModel.h>
#include <Editor/AssetIconCache.h>
#include <Editor/Editor.h>
#include <Editor/EditorCamera.h>
#include <Editor/EditorIcons.h>
#include <Editor/EditorSelection.h>
#include <Editor/EditorTheme.h>
#include <Editor/InspectorPanel.h>
#include <Editor/ObjectCreationWindow.h>
#include <Editor/PrimitiveAssets.h>
#include <Editor/SceneHierarchyPanel.h>
#include <Editor/ViewportController.h>
#include <Editor/ViewportRenderer.h>
#include <Math/Math.h>
#include <Project/Project.h>
#include <Renderer/Renderer.h>
#include <Resources/ResourceManager.h>
#include <Runtime/RuntimeComponents.h>
#include <Scene/Scene.h>
#include <Scripting/Scripting.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace
{
    std::filesystem::path EditorTestRoot(const char* name)
    {
        return std::filesystem::temp_directory_path() / (std::string{"mofai_editor_tests_"} + name);
    }

    void ResetDirectory(const std::filesystem::path& path)
    {
        std::error_code error;
        std::filesystem::remove_all(path, error);
        std::filesystem::create_directories(path, error);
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

    bool ContainsMessageContaining(
        const std::vector<std::string>& messages,
        std::string_view needle)
    {
        return std::any_of(messages.begin(), messages.end(), [needle](const std::string& message) {
            return message.find(needle) != std::string::npos;
        });
    }

    Mofai::Editor::ViewportInput MakeViewportInput()
    {
        Mofai::Editor::ViewportInput input;
        input.Valid = true;
        input.Hovered = true;
        input.WindowFocused = true;
        input.ViewportWidth = 800.0f;
        input.ViewportHeight = 600.0f;
        input.PixelWidth = 800;
        input.PixelHeight = 600;
        input.DeltaSeconds = 1.0f / 60.0f;
        return input;
    }

    bool IsFinite3(const Mofai::Math::Vector3& value) noexcept
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    // Headless ImGui context for panel rendering tests; no platform or renderer backend.
    struct ScopedImGuiContext
    {
        ScopedImGuiContext()
        {
            Context = ImGui::CreateContext();
            ImGui::SetCurrentContext(Context);
        }
        ~ScopedImGuiContext()
        {
            if (Context)
                ImGui::DestroyContext(Context);
        }
        ImGuiContext* Context = nullptr;
    };
}

TEST_CASE("Editor layout metrics reserve the full bottom chrome")
{
    REQUIRE(Mofai::Editor::ComputeEditorDockHeight(100.0f) == 46.0f);
    REQUIRE(Mofai::Editor::ComputeEditorDockHeight(20.0f) == 1.0f);
    REQUIRE(Mofai::Editor::EditorMetrics::MenuBarHeight >= 36.0f);
    REQUIRE(Mofai::Editor::EditorMetrics::ToolbarHeight >= 38.0f);
    REQUIRE(Mofai::Editor::EditorMetrics::SceneTabHeight >= 32.0f);
    REQUIRE(Mofai::Editor::EditorMetrics::BottomTabBarHeight >= 30.0f);
    REQUIRE(Mofai::Editor::EditorMetrics::StatusBarHeight >= 24.0f);
    REQUIRE(Mofai::Editor::EditorMetrics::PanelRounding >= 6.0f);
    REQUIRE(Mofai::Editor::EditorMetrics::FrameRounding >= 5.0f);
}

TEST_CASE("Editor SVG icons embed and rasterize to tintable RGBA artwork")
{
    std::array<std::string_view, Mofai::Editor::EditorIconCount> names{};
    for (std::size_t index = 0; index < Mofai::Editor::EditorIconCount; ++index)
    {
        const auto icon = static_cast<Mofai::Editor::EditorIcon>(index);
        const std::string_view name = Mofai::Editor::GetEditorIconName(icon);
        const std::string_view svg = Mofai::Editor::GetEditorIconSvg(icon);
        INFO("Icon index " << index << " (" << name << ")");
        REQUIRE_FALSE(name.empty());
        REQUIRE(svg.find("<svg") != std::string_view::npos);
        for (std::size_t previous = 0; previous < index; ++previous)
            REQUIRE(names[previous] != name);
        names[index] = name;

        Mofai::Editor::RasterizedIcon rasterized;
        std::string error;
        REQUIRE(Mofai::Editor::RasterizeEditorIcon(svg, 64, rasterized, &error));
        REQUIRE(error.empty());
        REQUIRE(rasterized.Width == 64);
        REQUIRE(rasterized.Height == 64);
        REQUIRE(rasterized.Rgba.size() == 64u * 64u * 4u);

        int coveredPixels = 0;
        int opaquePixels = 0;
        bool whiteRgb = true;
        for (std::size_t pixel = 0; pixel < 64u * 64u; ++pixel)
        {
            const std::size_t offset = pixel * 4u;
            const std::uint8_t red = rasterized.Rgba[offset];
            const std::uint8_t green = rasterized.Rgba[offset + 1];
            const std::uint8_t blue = rasterized.Rgba[offset + 2];
            const std::uint8_t alpha = rasterized.Rgba[offset + 3];
            if (alpha == 0)
                continue;
            ++coveredPixels;
            if (alpha >= 250)
                ++opaquePixels;
            // The rasterizer unpremultiplies white pigment so ImGui can tint it cleanly.
            if (red < 250 || green < 250 || blue < 250)
                whiteRgb = false;
        }
        REQUIRE(coveredPixels > 60);
        REQUIRE(opaquePixels > 20);
        REQUIRE(whiteRgb);
    }

    Mofai::Editor::RasterizedIcon invalid;
    std::string error;
    REQUIRE_FALSE(Mofai::Editor::RasterizeEditorIcon("", 32, invalid, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(Mofai::Editor::RasterizeEditorIcon(
        Mofai::Editor::GetEditorIconSvg(Mofai::Editor::EditorIcon::Folder), 0, invalid, &error));
    REQUIRE_FALSE(error.empty());
}

TEST_CASE("Asset browser model derives folders, breadcrumbs, search, and icon categories")
{
    const auto root = EditorTestRoot("asset_browser_model");
    ResetDirectory(root);
    WriteText(root / "root.txt", "root");
    WriteText(root / "assets/readme.txt", "readme");
    WriteText(root / "assets/audio/theme.wav", "audio");
    WriteText(root / "assets/textures/hero.png", "not-a-real-png");
    WriteText(root / "assets/scripts/player.cpp", "int main() { return 0; }\n");
    WriteText(root / "assets/scripts/player.h", "#pragma once\n");
    WriteText(root / "assets/materials/skin.artmat",
        "vertex = ../shaders/missing.vert\n"
        "fragment = ../shaders/missing.frag\n");
    WriteText(root / "assets/shaders/mesh.vert", "void main() {}\n");

    Mofai::Editor::Editor editor;
    std::string error;
    REQUIRE(editor.SetProjectRoot(root, &error));
    Mofai::AssetRegistry& registry = *editor.GetAssetRegistry();
    namespace Model = Mofai::Editor::AssetBrowserModel;

    REQUIRE(Model::NormalizeFolder("assets/audio/../audio/").generic_string() == "assets/audio");
    REQUIRE(Model::NormalizeFolder("./assets").generic_string() == "assets");
    REQUIRE(Model::NormalizeFolder("../outside").empty());
    REQUIRE(Model::NormalizeFolder(".").empty());

    const auto rootFolders = Model::GetChildFolders(registry, {});
    REQUIRE(rootFolders.size() == 1);
    REQUIRE(rootFolders[0].generic_string() == "assets");
    const auto rootAssets = Model::GetFolderAssets(registry, {});
    REQUIRE(rootAssets.size() == 1);
    REQUIRE(rootAssets[0]->RelativePath.generic_string() == "root.txt");

    const auto assetFolders = Model::GetChildFolders(registry, "assets");
    REQUIRE(assetFolders.size() == 5);
    REQUIRE(assetFolders[0].generic_string() == "assets/audio");
    REQUIRE(assetFolders[1].generic_string() == "assets/materials");
    REQUIRE(assetFolders[2].generic_string() == "assets/scripts");
    REQUIRE(assetFolders[3].generic_string() == "assets/shaders");
    REQUIRE(assetFolders[4].generic_string() == "assets/textures");
    const auto assetFiles = Model::GetFolderAssets(registry, "assets");
    REQUIRE(assetFiles.size() == 1);
    REQUIRE(assetFiles[0]->RelativePath.generic_string() == "assets/readme.txt");

    const auto scriptFiles = Model::GetFolderAssets(registry, "assets/scripts");
    REQUIRE(scriptFiles.size() == 2);
    REQUIRE(scriptFiles[0]->RelativePath.generic_string() == "assets/scripts/player.cpp");
    REQUIRE(scriptFiles[1]->RelativePath.generic_string() == "assets/scripts/player.h");

    REQUIRE(Model::FolderContainsScript(registry, "assets"));
    REQUIRE(Model::FolderContainsScript(registry, "assets/scripts"));
    REQUIRE_FALSE(Model::FolderContainsScript(registry, "assets/audio"));

    const auto breadcrumbs = Model::BuildBreadcrumbs("assets/audio");
    REQUIRE(breadcrumbs.size() == 3);
    REQUIRE(breadcrumbs[0].Label == "Assets");
    REQUIRE(breadcrumbs[0].Folder.empty());
    REQUIRE(breadcrumbs[1].Label == "assets");
    REQUIRE(breadcrumbs[1].Folder.generic_string() == "assets");
    REQUIRE(breadcrumbs[2].Label == "audio");
    REQUIRE(breadcrumbs[2].Folder.generic_string() == "assets/audio");

    REQUIRE(Model::GetParentFolder("assets/audio").generic_string() == "assets");
    REQUIRE(Model::GetParentFolder("assets").empty());
    REQUIRE(Model::GetParentFolder({}).empty());

    REQUIRE(Model::ResolveExistingFolder(registry, "assets/audio/missing/deeper").generic_string() == "assets/audio");
    REQUIRE(Model::ResolveExistingFolder(registry, "missing/deeper").empty());
    REQUIRE(Model::ResolveExistingFolder(registry, "assets/audio").generic_string() == "assets/audio");

    const auto matches = Model::SearchAssets(registry, {}, "PLAYER");
    REQUIRE(matches.size() == 2);
    REQUIRE(matches[0]->RelativePath.generic_string() == "assets/scripts/player.cpp");
    REQUIRE(matches[1]->RelativePath.generic_string() == "assets/scripts/player.h");
    REQUIRE(Model::SearchAssets(registry, "assets/audio", "player").empty());
    REQUIRE(Model::SearchAssets(registry, "assets/scripts", "player.h").size() == 1);
    REQUIRE(Model::SearchAssets(registry, {}, "no-such-asset").empty());

    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Audio) == Mofai::Editor::EditorIcon::Audio);
    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Material) == Mofai::Editor::EditorIcon::Material);
    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Model) == Mofai::Editor::EditorIcon::Mesh);
    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Shader) == Mofai::Editor::EditorIcon::Shader);
    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Texture) == Mofai::Editor::EditorIcon::Texture);
    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Script) == Mofai::Editor::EditorIcon::Script);
    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Scene) == Mofai::Editor::EditorIcon::Mesh);
    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Font) == Mofai::Editor::EditorIcon::Script);
    REQUIRE(Model::IconForAssetType(Mofai::AssetType::Unknown) == Mofai::Editor::EditorIcon::Script);

    std::filesystem::remove_all(root);
}

TEST_CASE("Editor creates and opens Action Map assets under Project")
{
    const auto root = EditorTestRoot("actionmap");
    ResetDirectory(root);

    Mofai::Editor::Editor editor;
    std::string error;
    REQUIRE(editor.CreateProject(root, "Action Map Project", &error));
    REQUIRE(editor.GetAssetRegistry() != nullptr);
    Mofai::AssetRegistry& registry = *editor.GetAssetRegistry();

    Mofai::ActionMapDefinition definition;
    definition.Name = "Player";
    Mofai::ActionDefinition move;
    move.Name = "Move";
    move.Type = Mofai::ActionValueType::Axis2D;
    Mofai::ActionBinding forward;
    forward.Source = Mofai::ActionBindingSource::Key;
    forward.KeyValue = Mofai::KeyCode::W;
    forward.Scale = {0.0f, 1.0f, 0.0f};
    move.Bindings.push_back(forward);
    definition.Actions.push_back(move);

    Mofai::AssetId asset;
    REQUIRE(Mofai::CreateActionMapAsset(registry,
        "assets/actionmaps/Player.actionmap", definition, asset, &error));
    REQUIRE(asset.IsValid());
    const Mofai::AssetRecord* record = registry.Find(asset);
    REQUIRE(record != nullptr);
    REQUIRE(record->Type == Mofai::AssetType::ActionMap);
    REQUIRE(record->Type == Mofai::ParseAssetType("actionmap"));

    const auto assets = Mofai::Editor::AssetBrowserModel::GetFolderAssets(
        registry, "assets/actionmaps");
    REQUIRE(assets.size() == 1);
    REQUIRE(assets[0]->Id == asset);

    editor.OpenActionMapAsset(asset);
    REQUIRE(editor.GetActionMapPanel().IsOpen());
    REQUIRE(editor.GetActionMapPanel().OpenAsset(registry, asset));
    REQUIRE_FALSE(editor.GetActionMapPanel().OpenAsset(registry, Mofai::AssetId::Generate()));

    std::filesystem::remove_all(root);
}

TEST_CASE("Editor transient project root uses the asset registry without creating project files")
{
    const auto root = EditorTestRoot("transient");
    ResetDirectory(root);
    WriteText(root / "assets/hero.txt", "hero");

    Mofai::Editor::Editor editor;
    REQUIRE_FALSE(editor.HasActiveProject());
    REQUIRE_FALSE(editor.IsTransientProjectRoot());
    REQUIRE(editor.GetAssetRegistry() == nullptr);

    std::string error;
    REQUIRE(editor.SetProjectRoot(root, &error));
    REQUIRE(error.empty());
    REQUIRE(editor.IsTransientProjectRoot());
    REQUIRE_FALSE(editor.HasActiveProject());
    REQUIRE(editor.GetActiveProject() == nullptr);
    REQUIRE(editor.GetProjectRoot() == std::filesystem::canonical(root));
    REQUIRE(editor.GetAssetRegistry() != nullptr);
    REQUIRE(editor.GetAssetRegistry()->GetRecords().size() == 1);
    REQUIRE(editor.GetAssetRegistry()->FindByPath("assets/hero.txt") != nullptr);
    REQUIRE_FALSE(std::filesystem::exists(root / ".mofai"));
    REQUIRE_FALSE(std::filesystem::exists(root / "hero.mofai"));

    // Invalid roots fail without replacing the active transient registry.
    REQUIRE_FALSE(editor.SetProjectRoot(EditorTestRoot("transient_missing"), &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(editor.GetProjectRoot() == std::filesystem::canonical(root));

    REQUIRE(editor.SetProjectRoot({}, &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(editor.IsTransientProjectRoot());
    REQUIRE(editor.GetAssetRegistry() == nullptr);

    std::filesystem::remove_all(root);
}

TEST_CASE("Editor creates, opens, and imports projects and logs dependency warnings")
{
    const auto createRoot = EditorTestRoot("create");
    ResetDirectory(createRoot);

    Mofai::Editor::Editor editor;
    std::string error;
    REQUIRE(editor.CreateProject(createRoot, "Editor Created", &error));
    REQUIRE(error.empty());
    REQUIRE(editor.HasActiveProject());
    REQUIRE_FALSE(editor.IsTransientProjectRoot());
    REQUIRE(editor.GetActiveProject() != nullptr);
    REQUIRE(editor.GetActiveProject()->GetProjectFilePath() ==
        std::filesystem::canonical(createRoot) / "Editor-Created.mofai");
    REQUIRE(editor.GetAssetRegistry() == &editor.GetActiveProject()->GetAssetRegistry());
    REQUIRE(editor.GetProjectRoot() == std::filesystem::canonical(createRoot));
    REQUIRE(ContainsMessageContaining(editor.GetConsoleMessages(), "Created project: Editor Created"));

    const auto importRoot = EditorTestRoot("import");
    ResetDirectory(importRoot);
    WriteText(importRoot / "materials/broken.artmat",
        "vertex = ../shaders/missing.vert\n"
        "fragment = ../shaders/missing.frag\n");
    WriteText(importRoot / "scripts/player.cpp", "int main() { return 0; }\n");

    REQUIRE(editor.ImportFolder(importRoot, "Imported Editor", &error));
    REQUIRE(error.empty());
    REQUIRE(editor.HasActiveProject());
    REQUIRE(editor.GetActiveProject()->GetSettings().Name == "Imported Editor");
    REQUIRE(editor.GetActiveProject()->GetRoot() == std::filesystem::canonical(importRoot));
    REQUIRE(ContainsMessageContaining(editor.GetConsoleMessages(), "Imported project folder:"));
    REQUIRE(ContainsMessageContaining(editor.GetConsoleMessages(), "Missing dependency:"));

    // Failed opens preserve the active project.
    const auto badProject = EditorTestRoot("bad.mofai");
    WriteText(badProject, "not_a_project 1\n");
    REQUIRE_FALSE(editor.OpenProject(badProject, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(editor.GetActiveProject() != nullptr);
    REQUIRE(editor.GetActiveProject()->GetSettings().Name == "Imported Editor");

    REQUIRE(editor.OpenProject(importRoot / "Imported-Editor.mofai", &error));
    REQUIRE(error.empty());
    REQUIRE(editor.GetActiveProject()->GetSettings().Name == "Imported Editor");
    REQUIRE(ContainsMessageContaining(editor.GetConsoleMessages(), "Opened project: Imported Editor"));

    editor.CloseProject();
    REQUIRE_FALSE(editor.HasActiveProject());
    REQUIRE(editor.GetAssetRegistry() == nullptr);

    std::filesystem::remove_all(createRoot);
    std::filesystem::remove_all(importRoot);
    std::filesystem::remove(badProject);
}

TEST_CASE("CodeEditorPanel rekeys moved documents and warns about external rewrites")
{
    const auto root = EditorTestRoot("code_editor");
    ResetDirectory(root);
    WriteText(root / "Player.cpp", "int value = 1;\n");

    Mofai::Editor::CodeEditorPanel codeEditor;
    std::string error;
    REQUIRE(codeEditor.OpenSource(root / "Player.cpp", &error));
    auto* document = codeEditor.GetDocument(root / "Player.cpp");
    REQUIRE(document != nullptr);
    const std::string edited = "int value = 2;\n";
    document->EditBuffer.assign(edited.begin(), edited.end());
    document->EditBuffer.push_back('\0');
    document->EditBuffer.resize(4096, '\0');
    document->Unsaved = true;
    document->Text = edited;

    // Simulate the filesystem move performed by the asset registry before re-keying.
    const auto movedPath = root / "Renamed.cpp";
    std::filesystem::rename(root / "Player.cpp", movedPath);
    REQUIRE(codeEditor.HandlePathMoved(root / "Player.cpp", movedPath, &error));
    REQUIRE(error.empty());
    REQUIRE(codeEditor.GetDocument(root / "Player.cpp") == nullptr);
    REQUIRE(codeEditor.GetDocument(movedPath) != nullptr);
    REQUIRE(codeEditor.GetActivePath() == std::filesystem::weakly_canonical(movedPath));
    REQUIRE(codeEditor.GetOpenDocumentCount() == 1);
    REQUIRE(codeEditor.GetDocument(movedPath)->Unsaved);
    REQUIRE(codeEditor.SaveDocument(movedPath, &error));
    REQUIRE(ReadText(movedPath) == edited);

    // External rewrite is reported and can be reloaded from disk.
    WriteText(movedPath, "int value = 99;\n");
    REQUIRE(codeEditor.RefreshExternalChanges());
    document = codeEditor.GetDocument(movedPath);
    REQUIRE(document != nullptr);
    REQUIRE_FALSE(document->ExternalWarning.empty());
    REQUIRE(codeEditor.ReloadDocument(movedPath, &error));
    REQUIRE(error.empty());
    document = codeEditor.GetDocument(movedPath);
    REQUIRE(document->ExternalWarning.empty());
    REQUIRE(document->Text == "int value = 99;\n");
    REQUIRE(document->DiskText == "int value = 99;\n");
    REQUIRE_FALSE(document->Unsaved);

    // Removing an open file also raises a warning.
    std::filesystem::remove(movedPath);
    REQUIRE(codeEditor.RefreshExternalChanges());
    REQUIRE_FALSE(codeEditor.GetDocument(movedPath)->ExternalWarning.empty());

    std::filesystem::remove_all(root);
}

TEST_CASE("ProjectHub submits create, open, and import flows and is destroyed after success")
{
    const auto base = EditorTestRoot("project_hub");
    ResetDirectory(base);
    const auto createLocation = base / "new_project";
    std::filesystem::create_directories(createLocation);

    Mofai::Editor::Editor editor;
    REQUIRE(editor.GetProjectHub() == nullptr);
    REQUIRE_FALSE(editor.IsProjectHubVisible());
    editor.ShowProjectHub(true);
    auto* hub = editor.GetProjectHub();
    REQUIRE(hub != nullptr);
    REQUIRE(hub->IsVisible());
    REQUIRE(hub->GetActiveTab() == Mofai::Editor::ProjectHubTab::Create);

    hub->ShowCreateTab();
    hub->SetCreateName("Spaces Project");
    hub->SetCreateLocation(createLocation);
    std::string error;
    REQUIRE(hub->SubmitCreate(editor, &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(hub->IsVisible());
    REQUIRE(editor.GetActiveProject() != nullptr);
    REQUIRE(editor.GetActiveProject()->GetSettings().Name == "Spaces Project");
    REQUIRE(std::filesystem::is_regular_file(createLocation / "Spaces-Project.mofai"));
    // The hub is destroyed once the successful operation completes.
    editor.PollProjectHubLifecycle();
    REQUIRE(editor.GetProjectHub() == nullptr);

    // Reopening the hub yields a fresh instance for switching projects.
    editor.ShowProjectHub(true);
    hub = editor.GetProjectHub();
    REQUIRE(hub != nullptr);
    REQUIRE(hub->IsVisible());

    // Invalid create keeps the previous project active, reports an inline error, and keeps the hub alive.
    const auto otherLocation = base / "other_location";
    std::filesystem::create_directories(otherLocation);
    hub->SetCreateName("Bad/Name");
    hub->SetCreateLocation(otherLocation);
    REQUIRE_FALSE(hub->SubmitCreate(editor, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(hub->GetCreateError().empty());
    REQUIRE(hub->IsVisible());
    REQUIRE(editor.GetActiveProject()->GetSettings().Name == "Spaces Project");
    REQUIRE_FALSE(std::filesystem::exists(otherLocation / "Bad"));
    editor.PollProjectHubLifecycle();
    REQUIRE(editor.GetProjectHub() == hub);

    hub->ShowOpenTab();
    hub->SetOpenProjectPath(createLocation / "Spaces-Project.mofai");
    REQUIRE(hub->SubmitOpen(editor, &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(hub->IsVisible());
    REQUIRE(editor.GetActiveProject()->GetRoot() == std::filesystem::canonical(createLocation));
    editor.PollProjectHubLifecycle();
    REQUIRE(editor.GetProjectHub() == nullptr);

    editor.ShowProjectHub(true);
    hub = editor.GetProjectHub();
    REQUIRE(hub != nullptr);
    const auto badProject = base / "bad.mofai";
    WriteText(badProject, "not_a_project 1\n");
    hub->ShowOpenTab();
    hub->SetOpenProjectPath(badProject);
    REQUIRE_FALSE(hub->SubmitOpen(editor, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(hub->GetOpenError().empty());
    REQUIRE(hub->IsVisible());
    REQUIRE(editor.GetActiveProject()->GetRoot() == std::filesystem::canonical(createLocation));
    editor.PollProjectHubLifecycle();
    REQUIRE(editor.GetProjectHub() == hub);

    const auto importFolder = base / "existing_project";
    ResetDirectory(importFolder);
    WriteText(importFolder / "notes.txt", "keep these bytes");
    hub->ShowImportTab();
    hub->SetImportFolder(importFolder);
    hub->SetImportName("");
    REQUIRE(hub->SubmitImport(editor, &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(hub->IsVisible());
    REQUIRE(editor.GetActiveProject() != nullptr);
    REQUIRE(editor.GetActiveProject()->GetSettings().Name == "existing_project");
    REQUIRE(editor.GetActiveProject()->GetRoot() == std::filesystem::canonical(importFolder));
    REQUIRE(ReadText(importFolder / "notes.txt") == "keep these bytes");
    REQUIRE(std::filesystem::is_regular_file(importFolder / "existing_project.mofai"));
    REQUIRE_FALSE(std::filesystem::exists(importFolder / "assets"));
    editor.PollProjectHubLifecycle();
    REQUIRE(editor.GetProjectHub() == nullptr);

    editor.ShowProjectHub(true);
    hub = editor.GetProjectHub();
    REQUIRE(hub != nullptr);
    hub->ShowImportTab();
    hub->SetImportFolder(base / "missing_folder");
    hub->SetImportName("Missing");
    REQUIRE_FALSE(hub->SubmitImport(editor, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(hub->GetImportError().empty());
    REQUIRE(hub->IsVisible());
    REQUIRE(editor.GetActiveProject()->GetSettings().Name == "existing_project");
    editor.PollProjectHubLifecycle();
    REQUIRE(editor.GetProjectHub() == hub);

    // Hiding keeps the live hub available for retry; it is not destroyed.
    editor.ShowProjectHub(false);
    REQUIRE_FALSE(editor.IsProjectHubVisible());
    REQUIRE(editor.GetProjectHub() == hub);

    std::filesystem::remove_all(base);
}

TEST_CASE("Editor defaults hide Asset Tree while keeping Content Browser in the workspace")
{
    Mofai::Editor::Editor editor;
    REQUIRE(editor.IsPanelVisible("Viewport"));
    REQUIRE(editor.IsPanelVisible("Hierarchy"));
    REQUIRE(editor.IsPanelVisible("Inspector"));
    REQUIRE(editor.IsPanelVisible("Console"));
    REQUIRE(editor.IsPanelVisible("Asset Browser"));
    REQUIRE_FALSE(editor.IsPanelVisible("Asset Tree"));
    REQUIRE_FALSE(editor.IsPanelVisible("Project Settings"));
    REQUIRE_FALSE(editor.IsPanelVisible("C++ Editor"));
    REQUIRE_FALSE(editor.IsPanelVisible("Game"));
    REQUIRE(editor.GetCodeEditorPanel() == nullptr);
    REQUIRE_FALSE(editor.HasGamePanel());

    // Asset Tree stays registered and toggleable from the Panels menu.
    REQUIRE(editor.SetPanelVisible("Asset Tree", true));
    REQUIRE(editor.IsPanelVisible("Asset Tree"));
    REQUIRE(editor.SetPanelVisible("Asset Tree", false));
    REQUIRE_FALSE(editor.IsPanelVisible("Asset Tree"));

    // Content Browser remains an ordinary toggleable default panel.
    REQUIRE(editor.SetPanelVisible("Asset Browser", false));
    REQUIRE_FALSE(editor.IsPanelVisible("Asset Browser"));
    REQUIRE(editor.SetPanelVisible("Asset Browser", true));
    REQUIRE(editor.IsPanelVisible("Asset Browser"));

    // Game View can be created on demand from the Panels menu, like the C++ Editor.
    REQUIRE_FALSE(editor.HasGamePanel());
    REQUIRE(editor.SetPanelVisible("Game", true));
    REQUIRE(editor.HasGamePanel());
    REQUIRE(editor.IsPanelVisible("Game"));
    REQUIRE(editor.SetPanelVisible("Game", false));
    REQUIRE_FALSE(editor.IsPanelVisible("Game"));
    REQUIRE(editor.SetPanelVisible("Game", true));
    REQUIRE(editor.IsPanelVisible("Game"));
    REQUIRE_FALSE(editor.SetPanelVisible("Unknown Panel", true));
}

TEST_CASE("C++ Editor is created on demand, reused across files, and released when closed")
{
    const auto root = EditorTestRoot("code_editor_lifecycle");
    ResetDirectory(root);
    WriteText(root / "Player.cpp", "int value = 1;\n");
    WriteText(root / "Player.h", "#pragma once\n");
    WriteText(root / "data.artmat", "key = value\n");

    Mofai::Editor::Editor editor;
    std::string error;
    REQUIRE(editor.GetCodeEditorPanel() == nullptr);

    // Unsupported or missing files never instantiate the editor.
    REQUIRE_FALSE(editor.OpenSourceFile(root / "missing.cpp", &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(editor.GetCodeEditorPanel() == nullptr);
    REQUIRE_FALSE(editor.OpenSourceFile(root / "data.artmat", &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(editor.GetCodeEditorPanel() == nullptr);

    REQUIRE(editor.OpenSourceFile(root / "Player.cpp", &error));
    REQUIRE(error.empty());
    Mofai::Editor::CodeEditorPanel* codeEditor = editor.GetCodeEditorPanel();
    REQUIRE(codeEditor != nullptr);
    REQUIRE(editor.IsPanelVisible("C++ Editor"));
    REQUIRE(codeEditor->GetOpenDocumentCount() == 1);

    // Opening another source file reuses the same editor instance.
    REQUIRE(editor.OpenSourceFile(root / "Player.h", &error));
    REQUIRE(editor.GetCodeEditorPanel() == codeEditor);
    REQUIRE(codeEditor->GetOpenDocumentCount() == 2);

    // Closing the panel once all documents are closed releases the instance.
    REQUIRE(codeEditor->CloseDocument(root / "Player.cpp", true, &error));
    REQUIRE(codeEditor->CloseDocument(root / "Player.h", true, &error));
    REQUIRE(codeEditor->GetOpenDocumentCount() == 0);
    REQUIRE(editor.SetPanelVisible("C++ Editor", false));
    editor.PollEditorPanelLifecycle();
    REQUIRE(editor.GetCodeEditorPanel() == nullptr);

    // Reopening after release creates a fresh instance with no stale documents.
    REQUIRE(editor.OpenSourceFile(root / "Player.cpp", &error));
    REQUIRE(editor.GetCodeEditorPanel() != nullptr);
    REQUIRE(editor.GetCodeEditorPanel()->GetOpenDocumentCount() == 1);

    // Diagnostic jumps also create the editor on demand and set the goto target.
    Mofai::Editor::Editor locator;
    REQUIRE(locator.OpenSourceAtLocation(root / "Player.cpp", 1, 5, &error));
    REQUIRE(locator.GetCodeEditorPanel() != nullptr);
    auto* document = locator.GetCodeEditorPanel()->GetDocument(root / "Player.cpp");
    REQUIRE(document != nullptr);
    REQUIRE(document->PendingGotoLine == 1);
    REQUIRE(document->PendingGotoColumn == 5);
    REQUIRE_FALSE(locator.OpenSourceAtLocation(root / "data.artmat", 1, 1, &error));

    // The Panels menu can also show the editor on demand and release it again.
    Mofai::Editor::Editor toggled;
    REQUIRE(toggled.GetCodeEditorPanel() == nullptr);
    REQUIRE(toggled.SetPanelVisible("C++ Editor", true));
    REQUIRE(toggled.GetCodeEditorPanel() != nullptr);
    REQUIRE(toggled.IsPanelVisible("C++ Editor"));
    REQUIRE(toggled.SetPanelVisible("C++ Editor", false));
    toggled.PollEditorPanelLifecycle();
    REQUIRE(toggled.GetCodeEditorPanel() == nullptr);

    std::filesystem::remove_all(root);
}

TEST_CASE("Game Panel is created lazily, reused across requests, and owned by the editor")
{
    const auto root = EditorTestRoot("game_panel_lifecycle");
    ResetDirectory(root);
    WriteText(root / "assets/note.txt", "note");

    Mofai::Editor::Editor editor;
    std::string error;
    REQUIRE_FALSE(editor.HasGamePanel());
    REQUIRE(editor.GetGameRenderSize() == std::pair<int, int>{0, 0});
    REQUIRE(editor.SetProjectRoot(root, &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(editor.HasGamePanel());

    // Build creates and shows the one lazy Game Panel; the async build fails fast without CMakeLists.
    editor.TriggerProjectBuild();
    REQUIRE(editor.HasGamePanel());
    REQUIRE(editor.IsPanelVisible("Game"));
    Mofai::Editor::GamePanel* gamePanel = editor.GetGamePanel();
    REQUIRE(gamePanel != nullptr);

    // Repeated Build requests while building do not create another instance.
    editor.TriggerProjectBuild();
    REQUIRE(editor.GetGamePanel() == gamePanel);

    // Visibility toggles once instantiated.
    REQUIRE(editor.SetPanelVisible("Game", false));
    REQUIRE_FALSE(editor.IsPanelVisible("Game"));
    REQUIRE(editor.SetPanelVisible("Game", true));
    REQUIRE(editor.IsPanelVisible("Game"));

    // The panel is owned by the editor and released with its scope.
    {
        Mofai::Editor::Editor scoped;
        REQUIRE(scoped.SetProjectRoot(root, &error));
        scoped.TriggerProjectBuild();
        REQUIRE(scoped.HasGamePanel());
        REQUIRE(scoped.GetGamePanel() != nullptr);
    }

    std::filesystem::remove_all(root);
}

TEST_CASE("Editor layout schema migration discards stale persisted layouts once")
{
    const auto root = EditorTestRoot("layout_migration");
    ResetDirectory(root);
    const auto layout = root / "EditorLayout.ini";
    const auto version = root / "EditorLayout.ini.version";
    WriteText(layout, "[Window][Old]\nPos=0,0\nSize=10,10\n");

    Mofai::Editor::Editor first;
    std::string error;
    REQUIRE(first.SetLayoutFile(layout, &error));
    REQUIRE(error.empty());
    REQUIRE_FALSE(std::filesystem::exists(layout));
    REQUIRE(std::filesystem::exists(version));

    // Once migrated, a user-customized layout is preserved.
    WriteText(layout, "[Window][Custom]\nPos=1,1\nSize=2,2\n");
    Mofai::Editor::Editor second;
    REQUIRE(second.SetLayoutFile(layout, &error));
    REQUIRE(error.empty());
    REQUIRE(std::filesystem::exists(layout));
    REQUIRE(ReadText(layout).find("[Window][Custom]") != std::string::npos);

    std::filesystem::remove_all(root);
}

TEST_CASE("ScriptEngine build refuses projects without CMakeLists instead of walking up")
{
    const auto workspace = EditorTestRoot("build_guard");
    ResetDirectory(workspace);
    const auto parent = workspace / "workspace";
    const auto project = parent / "child_project";
    std::filesystem::create_directories(project);
    WriteText(parent / "CMakeLists.txt", "cmake_minimum_required(VERSION 3.20)\nproject(ShouldNotBuild)\n");

    Mofai::Scripting::ScriptEngine engine(project);
    const auto result = engine.BuildCurrentProject();
    REQUIRE_FALSE(result.Success);
    REQUIRE(result.Output.find("CMakeLists.txt") != std::string::npos);
    REQUIRE_FALSE(std::filesystem::exists(project / "build"));

    std::filesystem::remove_all(workspace);
}

TEST_CASE("EditorCamera orbits around its pivot with clamped pitch and finite transforms")
{
    Mofai::Editor::EditorCamera camera;
    camera.SetViewportSize(800.0f, 600.0f);
    const auto pivotBefore = camera.GetPivot();
    const auto positionBefore = camera.GetPosition();
    const auto forwardBefore = camera.GetForward();
    const float distanceBefore = glm::distance(positionBefore, pivotBefore);

    camera.Orbit(0.5f, 0.3f);
    REQUIRE(glm::distance(camera.GetPivot(), pivotBefore) == Catch::Approx(0.0f).margin(1e-5f));
    REQUIRE(glm::distance(camera.GetForward(), forwardBefore) > 0.1f);
    REQUIRE(glm::distance(camera.GetPosition(), camera.GetPivot()) ==
        Catch::Approx(distanceBefore).margin(1e-4f));
    REQUIRE(IsFinite3(camera.GetPosition()));

    camera.Orbit(0.0f, 100.0f);
    REQUIRE(camera.GetPitchRadians() <= 1.56f);
    REQUIRE(std::isfinite(camera.GetPitchRadians()));
    REQUIRE(IsFinite3(camera.GetForward()));

    camera.Orbit(0.0f, -200.0f);
    REQUIRE(camera.GetPitchRadians() >= -1.56f);
    REQUIRE(std::isfinite(camera.GetPitchRadians()));
    REQUIRE(IsFinite3(camera.GetForward()));
    REQUIRE(glm::distance(camera.GetPosition(), camera.GetPivot()) ==
        Catch::Approx(distanceBefore).margin(1e-4f));
}

TEST_CASE("EditorCamera pan scales with viewport height, distance, and stays in the view plane")
{
    Mofai::Editor::EditorCamera camera;
    camera.SetViewportSize(800.0f, 600.0f);
    const auto pivotBefore = camera.GetPivot();
    const auto positionBefore = camera.GetPosition();
    camera.Pan(100.0f, 0.0f, 800.0f, 600.0f);
    const auto pivotDelta = camera.GetPivot() - pivotBefore;
    const auto positionDelta = camera.GetPosition() - positionBefore;
    REQUIRE(glm::length(pivotDelta) > 0.01f);
    REQUIRE(std::fabs(glm::dot(pivotDelta, camera.GetForward())) == Catch::Approx(0.0f).margin(1e-4f));
    REQUIRE(glm::length(positionDelta - pivotDelta) == Catch::Approx(0.0f).margin(1e-4f));

    const float visibleHeight = 2.0f * camera.GetDistance() *
        std::tan(glm::radians(camera.GetVerticalFovDegrees()) * 0.5f);
    const float expected = 100.0f * visibleHeight / 600.0f;
    REQUIRE(glm::length(pivotDelta) == Catch::Approx(expected).epsilon(1e-4f));

    Mofai::Editor::EditorCamera tallViewport;
    tallViewport.SetViewportSize(800.0f, 1200.0f);
    const auto tallPivot = tallViewport.GetPivot();
    tallViewport.Pan(100.0f, 0.0f, 800.0f, 1200.0f);
    REQUIRE(glm::length(tallViewport.GetPivot() - tallPivot) ==
        Catch::Approx(expected * 0.5f).epsilon(1e-4f));

    Mofai::Editor::EditorCamera zoomedOut;
    zoomedOut.SetViewportSize(800.0f, 600.0f);
    zoomedOut.Zoom(-1.0f);
    REQUIRE(zoomedOut.GetDistance() > camera.GetDistance());
    const auto zoomedPivot = zoomedOut.GetPivot();
    zoomedOut.Pan(100.0f, 0.0f, 800.0f, 600.0f);
    const float zoomedExpected = 100.0f * (2.0f * zoomedOut.GetDistance() *
        std::tan(glm::radians(zoomedOut.GetVerticalFovDegrees()) * 0.5f)) / 600.0f;
    REQUIRE(glm::length(zoomedOut.GetPivot() - zoomedPivot) ==
        Catch::Approx(zoomedExpected).epsilon(1e-4f));

    // Invalid viewport size or non-finite deltas leave the camera untouched.
    const auto pivotGuard = camera.GetPivot();
    camera.Pan(100.0f, 0.0f, 0.0f, 600.0f);
    camera.Pan(std::numeric_limits<float>::quiet_NaN(), 0.0f, 800.0f, 600.0f);
    REQUIRE(glm::distance(camera.GetPivot(), pivotGuard) == Catch::Approx(0.0f).margin(1e-6f));
}

TEST_CASE("EditorCamera wheel zoom changes perspective distance and orthographic height monotonically")
{
    Mofai::Editor::EditorCamera camera;
    camera.SetViewportSize(800.0f, 600.0f);
    const float perspectiveDistance = camera.GetDistance();
    camera.Zoom(1.5f);
    REQUIRE(camera.GetDistance() < perspectiveDistance);
    const float closerDistance = camera.GetDistance();
    camera.Zoom(-2.0f);
    REQUIRE(camera.GetDistance() > closerDistance);
    REQUIRE(IsFinite3(camera.GetPosition()));

    camera.SetProjectionMode(Mofai::ProjectionType::Orthographic);
    REQUIRE(camera.GetProjectionType() == Mofai::ProjectionType::Orthographic);
    const float orthoHeight = camera.GetOrthographicHeight();
    camera.Zoom(1.5f);
    REQUIRE(camera.GetOrthographicHeight() < orthoHeight);
    const float smallerHeight = camera.GetOrthographicHeight();
    camera.Zoom(-2.0f);
    REQUIRE(camera.GetOrthographicHeight() > smallerHeight);

    const auto pivotGuard = camera.GetPivot();
    camera.Zoom(std::numeric_limits<float>::quiet_NaN());
    REQUIRE(glm::distance(camera.GetPivot(), pivotGuard) == Catch::Approx(0.0f).margin(1e-6f));

    camera.SetProjectionMode(Mofai::ProjectionType::Perspective);
    REQUIRE(camera.GetProjectionType() == Mofai::ProjectionType::Perspective);
    REQUIRE(std::isfinite(camera.GetDistance()));
}

TEST_CASE("EditorCamera fly rotates in place and moves with dt, keys, and boost")
{
    Mofai::Editor::EditorCamera camera;
    camera.SetViewportSize(800.0f, 600.0f);
    const auto positionBefore = camera.GetPosition();
    const auto forwardBefore = camera.GetForward();
    camera.FlyLook(0.4f, -0.2f);
    REQUIRE(glm::length(camera.GetForward() - forwardBefore) > 0.1f);
    REQUIRE(glm::distance(camera.GetPosition(), positionBefore) == Catch::Approx(0.0f).margin(1e-5f));

    camera.FlyLook(0.0f, 100.0f);
    REQUIRE(camera.GetPitchRadians() <= 1.56f);
    camera.FlyLook(0.0f, -200.0f);
    REQUIRE(camera.GetPitchRadians() >= -1.56f);

    const auto forward = camera.GetForward();
    const auto start = camera.GetPosition();
    camera.FlyMove(1.0f, 0.0f, 0.0f, 0.5f, false);
    const float speed = camera.GetFlySpeed();
    REQUIRE(glm::length(camera.GetPosition() - (start + forward * (speed * 0.5f))) ==
        Catch::Approx(0.0f).margin(1e-4f));

    const auto boostedStart = camera.GetPosition();
    camera.FlyMove(1.0f, 0.0f, 0.0f, 0.5f, true);
    REQUIRE(glm::length(camera.GetPosition() - boostedStart) ==
        Catch::Approx(speed * 3.0f * 0.5f).epsilon(1e-4f));

    const auto invalidStart = camera.GetPosition();
    camera.FlyMove(1.0f, 0.0f, 0.0f, 0.0f, false);
    camera.FlyMove(1.0f, 0.0f, 0.0f, -1.0f, true);
    camera.FlyMove(std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f, 0.25f, false);
    REQUIRE(glm::distance(camera.GetPosition(), invalidStart) == Catch::Approx(0.0f).margin(1e-6f));

    camera.Focus({1.0f, 2.0f, 3.0f}, 2.0f);
    REQUIRE(glm::distance(camera.GetPivot(), {1.0f, 2.0f, 3.0f}) == Catch::Approx(0.0f).margin(1e-5f));
    REQUIRE(std::isfinite(camera.GetDistance()));
    REQUIRE(IsFinite3(camera.GetPosition()));
}

TEST_CASE("EditorCamera aspect and ray/screen conversions stay finite for resizes and projections")
{
    Mofai::Editor::EditorCamera camera;
    camera.SetViewportSize(0.0f, 0.0f);
    REQUIRE(std::isfinite(camera.GetAspectRatio()));
    REQUIRE(camera.GetAspectRatio() > 0.0f);
    const auto zeroRay = camera.ScreenPointToRay(10.0f, 10.0f);
    REQUIRE(IsFinite3(zeroRay.Origin));
    REQUIRE(IsFinite3(zeroRay.Direction));

    camera.SetViewportSize(800.0f, 400.0f);
    REQUIRE(camera.GetAspectRatio() == Catch::Approx(2.0f));
    camera.SetViewportSize(0.0f, 400.0f);
    REQUIRE(std::isfinite(camera.GetAspectRatio()));
    REQUIRE(camera.GetAspectRatio() > 0.0f);
    camera.SetViewportSize(800.0f, 600.0f);
    REQUIRE(camera.GetAspectRatio() == Catch::Approx(800.0f / 600.0f));

    constexpr std::array<Mofai::ProjectionType, 2> modes = {
        Mofai::ProjectionType::Perspective,
        Mofai::ProjectionType::Orthographic
    };
    constexpr std::array<Mofai::Math::Vector2, 5> pixels = {
        Mofai::Math::Vector2{400.0f, 300.0f},
        Mofai::Math::Vector2{0.0f, 0.0f},
        Mofai::Math::Vector2{800.0f, 0.0f},
        Mofai::Math::Vector2{0.0f, 600.0f},
        Mofai::Math::Vector2{800.0f, 600.0f}
    };
    for (const auto mode : modes)
    {
        Mofai::Editor::EditorCamera testCamera;
        testCamera.SetViewportSize(800.0f, 600.0f);
        testCamera.SetProjectionMode(mode);
        testCamera.Orbit(0.35f, -0.2f);
        for (const auto& pixel : pixels)
        {
            const auto ray = testCamera.ScreenPointToRay(pixel.x, pixel.y);
            REQUIRE(IsFinite3(ray.Origin));
            REQUIRE(IsFinite3(ray.Direction));
            REQUIRE(glm::length(ray.Direction) == Catch::Approx(1.0f).margin(1e-4f));
            const Mofai::Math::Vector3 world = ray.Origin + ray.Direction * 5.0f;
            Mofai::Math::Vector2 screen{};
            REQUIRE(testCamera.WorldToScreen(world, screen));
            REQUIRE(screen.x == Catch::Approx(pixel.x).margin(0.05f));
            REQUIRE(screen.y == Catch::Approx(pixel.y).margin(0.05f));
        }

        // Center ray passes through the pivot in both projections.
        const auto centerRay = testCamera.ScreenPointToRay(400.0f, 300.0f);
        const auto toPivot = testCamera.GetPivot() - centerRay.Origin;
        const float alongRay = glm::dot(toPivot, centerRay.Direction);
        const float distanceToRay = glm::length(toPivot - centerRay.Direction * alongRay);
        REQUIRE(distanceToRay == Catch::Approx(0.0f).margin(1e-3f));
    }
}

TEST_CASE("ViewportController navigation requires hover and continues captured drags outside")
{
    Mofai::Editor::ViewportController controller;

    Mofai::Editor::ViewportInput unhovered = MakeViewportInput();
    unhovered.Hovered = false;
    unhovered.Right.Pressed = true;
    unhovered.Right.Down = true;
    unhovered.PointerDelta = {25.0f, 10.0f};
    unhovered.WheelDelta = 2.5f;
    controller.Update(unhovered, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE_FALSE(controller.IsInteracting());
    REQUIRE(controller.GetCamera().GetDistance() == Catch::Approx(3.5f).margin(1e-5f));
    REQUIRE(controller.GetCamera().GetYawRadians() == Catch::Approx(0.0f).margin(1e-6f));

    Mofai::Editor::ViewportInput orbit = MakeViewportInput();
    orbit.AltDown = true;
    orbit.Left.Pressed = true;
    orbit.Left.Down = true;
    orbit.PointerDelta = {10.0f, 0.0f};
    const auto forwardBefore = controller.GetCamera().GetForward();
    controller.Update(orbit, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraOrbit);
    REQUIRE(controller.IsHovered());
    REQUIRE(controller.IsButtonHeld(Mofai::Editor::ViewportMouseButton::Left));
    const auto forwardAfterPress = controller.GetCamera().GetForward();
    REQUIRE(glm::distance(forwardAfterPress, forwardBefore) > 0.01f);

    Mofai::Editor::ViewportInput dragOutside = MakeViewportInput();
    dragOutside.Hovered = false;
    dragOutside.WindowFocused = true;
    dragOutside.Left.Down = true;
    dragOutside.PointerDelta = {20.0f, 0.0f};
    controller.Update(dragOutside, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraOrbit);
    REQUIRE(glm::distance(controller.GetCamera().GetForward(), forwardAfterPress) > 0.01f);
    const auto forwardBeforeRelease = controller.GetCamera().GetForward();

    Mofai::Editor::ViewportInput release = MakeViewportInput();
    release.Hovered = false;
    release.Left.Down = false;
    release.Left.Released = true;
    release.PointerDelta = {30.0f, 0.0f};
    controller.Update(release, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE(glm::distance(controller.GetCamera().GetForward(), forwardBeforeRelease) ==
        Catch::Approx(0.0f).margin(1e-5f));
    REQUIRE_FALSE(controller.IsButtonHeld(Mofai::Editor::ViewportMouseButton::Left));

    // Middle-drag pans and right-drag flies, each keeping its own capture until release.
    Mofai::Editor::ViewportController panController;
    Mofai::Editor::ViewportInput pan = MakeViewportInput();
    pan.Middle.Pressed = true;
    pan.Middle.Down = true;
    pan.PointerDelta = {15.0f, 0.0f};
    const auto panPivot = panController.GetCamera().GetPivot();
    panController.Update(pan, nullptr, nullptr);
    REQUIRE(panController.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraPan);
    REQUIRE(glm::distance(panController.GetCamera().GetPivot(), panPivot) > 0.001f);
    panController.CancelInteraction();

    Mofai::Editor::ViewportController flyController;
    Mofai::Editor::ViewportInput fly = MakeViewportInput();
    fly.Right.Pressed = true;
    fly.Right.Down = true;
    fly.MoveForward.Down = true;
    fly.MoveForward.Pressed = true;
    fly.DeltaSeconds = 0.5f;
    const auto flyStart = flyController.GetCamera().GetPosition();
    flyController.Update(fly, nullptr, nullptr);
    REQUIRE(flyController.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraFly);
    REQUIRE(glm::distance(flyController.GetCamera().GetPosition(), flyStart) ==
        Catch::Approx(flyController.GetCamera().GetFlySpeed() * 0.5f).epsilon(1e-4f));
    REQUIRE(flyController.IsKeyHeld(Mofai::Editor::ViewportNavigationKey::Forward));

    Mofai::Editor::ViewportInput flyRelease = MakeViewportInput();
    flyRelease.Hovered = false;
    flyRelease.MoveForward.Down = true;
    flyRelease.DeltaSeconds = 0.5f;
    const auto flyReleasedFrom = flyController.GetCamera().GetPosition();
    flyController.Update(flyRelease, nullptr, nullptr);
    REQUIRE(flyController.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE(glm::distance(flyController.GetCamera().GetPosition(), flyReleasedFrom) ==
        Catch::Approx(0.0f).margin(1e-5f));
}

TEST_CASE("ViewportController prioritizes active navigation and ignores new presses or wheel during gestures")
{
    Mofai::Editor::ViewportController controller;
    Mofai::Editor::ViewportInput orbit = MakeViewportInput();
    orbit.AltDown = true;
    orbit.Left.Pressed = true;
    orbit.Left.Down = true;
    orbit.PointerDelta = {5.0f, 0.0f};
    controller.Update(orbit, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraOrbit);
    const float distanceBefore = controller.GetCamera().GetDistance();
    const auto forwardBefore = controller.GetCamera().GetForward();

    Mofai::Editor::ViewportInput competing = MakeViewportInput();
    competing.Left.Down = true;
    competing.Right.Pressed = true;
    competing.Right.Down = true;
    competing.Middle.Pressed = true;
    competing.Middle.Down = true;
    competing.WheelDelta = 4.0f;
    competing.PointerDelta = {0.0f, 0.0f};
    controller.Update(competing, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraOrbit);
    REQUIRE(controller.GetCamera().GetDistance() == Catch::Approx(distanceBefore).margin(1e-5f));
    REQUIRE(glm::distance(controller.GetCamera().GetForward(), forwardBefore) == Catch::Approx(0.0f));

    // Unmodified LMB is reserved and does not start any camera gesture.
    controller.CancelInteraction();
    Mofai::Editor::ViewportController lmbController;
    Mofai::Editor::ViewportInput lmb = MakeViewportInput();
    lmb.Left.Pressed = true;
    lmb.Left.Down = true;
    lmb.PointerDelta = {10.0f, 0.0f};
    lmbController.Update(lmb, nullptr, nullptr);
    REQUIRE(lmbController.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
}

TEST_CASE("ViewportController cancellation clears capture and held input across blockers")
{
    for (int blocker = 0; blocker < 5; ++blocker)
    {
        Mofai::Editor::ViewportController controller;
        Mofai::Editor::ViewportInput start = MakeViewportInput();
        start.Right.Pressed = true;
        start.Right.Down = true;
        start.MoveForward.Down = true;
        start.Boost.Down = true;
        start.DeltaSeconds = 0.25f;
        controller.Update(start, nullptr, nullptr);
        REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraFly);
        REQUIRE(controller.IsHovered());
        REQUIRE(controller.IsButtonHeld(Mofai::Editor::ViewportMouseButton::Right));
        REQUIRE(controller.IsKeyHeld(Mofai::Editor::ViewportNavigationKey::Forward));
        REQUIRE(controller.IsKeyHeld(Mofai::Editor::ViewportNavigationKey::Boost));

        Mofai::Editor::ViewportInput cancel = MakeViewportInput();
        cancel.Right.Down = true;
        cancel.MoveForward.Down = true;
        cancel.Boost.Down = true;
        cancel.PointerDelta = {60.0f, 10.0f};
        cancel.WheelDelta = 3.0f;
        cancel.DeltaSeconds = 0.25f;
        switch (blocker)
        {
            case 0: cancel.FocusLost = true; break;
            case 1: cancel.WindowFocused = false; break;
            case 2: cancel.TextInputOwned = true; break;
            case 3: cancel.PopupOpen = true; break;
            default: cancel.OtherItemActive = true; break;
        }
        const auto poseBefore = controller.GetCamera().GetPosition();
        const auto forwardBefore = controller.GetCamera().GetForward();
        controller.Update(cancel, nullptr, nullptr);
        REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
        REQUIRE_FALSE(controller.IsInteracting());
        REQUIRE_FALSE(controller.IsHovered());
        REQUIRE_FALSE(controller.IsButtonHeld(Mofai::Editor::ViewportMouseButton::Right));
        REQUIRE_FALSE(controller.IsKeyHeld(Mofai::Editor::ViewportNavigationKey::Forward));
        REQUIRE_FALSE(controller.IsKeyHeld(Mofai::Editor::ViewportNavigationKey::Boost));
        REQUIRE(glm::distance(controller.GetCamera().GetPosition(), poseBefore) ==
            Catch::Approx(0.0f).margin(1e-6f));
        REQUIRE(glm::distance(controller.GetCamera().GetForward(), forwardBefore) ==
            Catch::Approx(0.0f).margin(1e-6f));
    }
}

TEST_CASE("ViewportController ignores stale delta and wheel on first reactivated frame")
{
    Mofai::Editor::ViewportController controller;
    Mofai::Editor::ViewportInput start = MakeViewportInput();
    start.Right.Pressed = true;
    start.Right.Down = true;
    start.MoveForward.Down = true;
    start.DeltaSeconds = 0.1f;
    controller.Update(start, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraFly);

    Mofai::Editor::ViewportInput interrupt = MakeViewportInput();
    interrupt.FocusLost = true;
    interrupt.Right.Down = true;
    interrupt.MoveForward.Down = true;
    controller.Update(interrupt, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);

    const auto positionBefore = controller.GetCamera().GetPosition();
    const auto forwardBefore = controller.GetCamera().GetForward();
    const float distanceBefore = controller.GetCamera().GetDistance();
    const float yawBefore = controller.GetCamera().GetYawRadians();

    Mofai::Editor::ViewportInput stale = MakeViewportInput();
    stale.Hovered = true;
    stale.PointerDelta = {500.0f, 250.0f};
    stale.WheelDelta = 8.0f;
    stale.Right.Down = true;
    stale.MoveForward.Down = true;
    stale.DeltaSeconds = 0.5f;
    controller.Update(stale, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE(glm::distance(controller.GetCamera().GetPosition(), positionBefore) ==
        Catch::Approx(0.0f).margin(1e-6f));
    REQUIRE(glm::distance(controller.GetCamera().GetForward(), forwardBefore) ==
        Catch::Approx(0.0f).margin(1e-6f));
    REQUIRE(controller.GetCamera().GetDistance() == Catch::Approx(distanceBefore).margin(1e-5f));
    REQUIRE(controller.GetCamera().GetYawRadians() == Catch::Approx(yawBefore).margin(1e-6f));

    // The following frame accepts fresh input normally.
    Mofai::Editor::ViewportInput fresh = MakeViewportInput();
    fresh.Hovered = true;
    fresh.WheelDelta = 1.0f;
    controller.Update(fresh, nullptr, nullptr);
    REQUIRE(controller.GetCamera().GetDistance() < distanceBefore);
}

TEST_CASE("ViewportController escape cancels active camera gestures and is consumed once")
{
    Mofai::Editor::ViewportController controller;
    Mofai::Editor::ViewportInput start = MakeViewportInput();
    start.Right.Pressed = true;
    start.Right.Down = true;
    start.DeltaSeconds = 0.1f;
    controller.Update(start, nullptr, nullptr);
    REQUIRE(controller.IsInteracting());
    const auto pose = controller.GetCamera().GetPosition();

    Mofai::Editor::ViewportInput escape = MakeViewportInput();
    escape.Right.Down = true;
    escape.PointerDelta = {80.0f, 20.0f};
    escape.Escape.Pressed = true;
    escape.Escape.Down = true;
    controller.Update(escape, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE(controller.WasEscapeConsumed());
    REQUIRE(glm::distance(controller.GetCamera().GetPosition(), pose) == Catch::Approx(0.0f).margin(1e-5f));

    Mofai::Editor::ViewportInput next = MakeViewportInput();
    controller.Update(next, nullptr, nullptr);
    REQUIRE_FALSE(controller.WasEscapeConsumed());

    Mofai::Editor::ViewportInput idleEscape = MakeViewportInput();
    idleEscape.Escape.Pressed = true;
    controller.Update(idleEscape, nullptr, nullptr);
    REQUIRE_FALSE(controller.WasEscapeConsumed());
}

TEST_CASE("ViewportController ignores invalid or zero-sized viewport input")
{
    Mofai::Editor::ViewportController controller;
    Mofai::Editor::ViewportInput start = MakeViewportInput();
    start.Right.Pressed = true;
    start.Right.Down = true;
    start.MoveForward.Down = true;
    controller.Update(start, nullptr, nullptr);
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::CameraFly);
    const auto positionBefore = controller.GetCamera().GetPosition();

    for (int blocker = 0; blocker < 4; ++blocker)
    {
        Mofai::Editor::ViewportInput invalid = MakeViewportInput();
        invalid.Right.Down = true;
        invalid.MoveForward.Down = true;
        invalid.PointerDelta = {50.0f, 20.0f};
        invalid.WheelDelta = 2.0f;
        invalid.DeltaSeconds = 0.5f;
        switch (blocker)
        {
            case 0: invalid.Valid = false; break;
            case 1: invalid.ViewportWidth = 0.0f; break;
            case 2: invalid.ViewportHeight = -1.0f; break;
            default: invalid.ViewportWidth = std::numeric_limits<float>::quiet_NaN(); break;
        }
        controller.Update(invalid, nullptr, nullptr);
        REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
        REQUIRE_FALSE(controller.IsHovered());
        REQUIRE_FALSE(controller.IsButtonHeld(Mofai::Editor::ViewportMouseButton::Right));
        REQUIRE_FALSE(controller.IsKeyHeld(Mofai::Editor::ViewportNavigationKey::Forward));
        REQUIRE(glm::distance(controller.GetCamera().GetPosition(), positionBefore) ==
            Catch::Approx(0.0f).margin(1e-6f));
    }
}

TEST_CASE("EditorCamera Focus computes deterministic distance and orthographic scale")
{
    Mofai::Editor::EditorCamera camera;
    camera.SetViewportSize(800.0f, 600.0f);
    const Mofai::Math::Vector3 center{1.0f, 2.0f, 3.0f};
    const float halfFov = glm::radians(camera.GetVerticalFovDegrees()) * 0.5f;
    const float expectedPerspectiveDistance = 2.0f * 1.15f / std::sin(halfFov);
    camera.Focus(center, 2.0f);
    REQUIRE(camera.GetDistance() == Catch::Approx(expectedPerspectiveDistance).margin(1e-4f));
    REQUIRE(camera.GetPosition().x == Catch::Approx(center.x).margin(1e-5f));
    REQUIRE(camera.GetPosition().y == Catch::Approx(center.y).margin(1e-5f));
    REQUIRE(camera.GetPosition().z ==
        Catch::Approx(center.z + expectedPerspectiveDistance).margin(1e-4f));

    camera.SetProjectionMode(Mofai::ProjectionType::Orthographic);
    camera.Focus(center, 2.0f);
    REQUIRE(camera.GetOrthographicHeight() == Catch::Approx(4.6f).margin(1e-4f));
    REQUIRE(glm::distance(camera.GetPivot(), center) == Catch::Approx(0.0f).margin(1e-5f));

    // Radius is clamped to a safe minimum for focus.
    camera.Focus(center, -5.0f);
    REQUIRE(camera.GetOrthographicHeight() == Catch::Approx(0.05f * 2.3f).margin(1e-5f));

    // Invalid focus input leaves the existing pose unchanged.
    const auto pivotGuard = camera.GetPivot();
    const float orthoGuard = camera.GetOrthographicHeight();
    camera.Focus({std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f}, 1.0f);
    REQUIRE(glm::distance(camera.GetPivot(), pivotGuard) == Catch::Approx(0.0f).margin(1e-6f));
    REQUIRE(camera.GetOrthographicHeight() == Catch::Approx(orthoGuard));
}

TEST_CASE("Editor camera reset restores defaults while preserving viewport aspect")
{
    Mofai::Editor::EditorCamera camera;
    camera.SetViewportSize(800.0f, 400.0f);
    camera.Orbit(0.6f, -0.3f);
    camera.FlyMove(1.0f, 0.5f, 0.0f, 0.5f, true);
    camera.Zoom(2.0f);
    camera.SetProjectionMode(Mofai::ProjectionType::Orthographic);
    camera.Focus({2.0f, 3.0f, 4.0f}, 2.0f);
    REQUIRE(camera.GetAspectRatio() == Catch::Approx(2.0f));

    camera.Reset();
    REQUIRE(camera.GetProjectionType() == Mofai::ProjectionType::Perspective);
    REQUIRE(camera.GetAspectRatio() == Catch::Approx(2.0f));
    REQUIRE(camera.GetViewportWidth() == Catch::Approx(800.0f));
    REQUIRE(camera.GetViewportHeight() == Catch::Approx(400.0f));
    REQUIRE(camera.GetDistance() == Catch::Approx(3.5f));
    REQUIRE(camera.GetPivot().x == Catch::Approx(0.0f));
    REQUIRE(camera.GetPivot().y == Catch::Approx(0.0f));
    REQUIRE(camera.GetPivot().z == Catch::Approx(0.0f));
    REQUIRE(camera.GetYawRadians() == Catch::Approx(0.0f));
    REQUIRE(camera.GetPitchRadians() == Catch::Approx(0.0f));
    REQUIRE(camera.GetFlySpeed() == Catch::Approx(5.0f));
    REQUIRE(camera.GetVerticalFovDegrees() == Catch::Approx(45.0f));
    REQUIRE(camera.GetOrthographicHeight() == Catch::Approx(10.0f));
    REQUIRE(camera.GetPosition().x == Catch::Approx(0.0f).margin(1e-5f));
    REQUIRE(camera.GetPosition().y == Catch::Approx(0.0f).margin(1e-5f));
    REQUIRE(camera.GetPosition().z == Catch::Approx(3.5f));
    REQUIRE(glm::distance(camera.GetForward(), Mofai::Math::Vector3{0.0f, 0.0f, -1.0f}) ==
        Catch::Approx(0.0f).margin(1e-5f));
}

TEST_CASE("Viewport environment settings validate ranges and compute fade helpers")
{
    Mofai::Editor::ViewportEnvironmentSettings settings;
    REQUIRE(settings.IsValid());
    REQUIRE(settings.GridFadeStart > 0.0f);
    REQUIRE(settings.GridFadeEnd > settings.GridFadeStart);
    REQUIRE(settings.ComputeGridFade(0.0f) == Catch::Approx(1.0f));
    REQUIRE(settings.ComputeGridFade(settings.GridFadeStart) == Catch::Approx(1.0f));
    REQUIRE(settings.ComputeGridFade(settings.GridFadeEnd) == Catch::Approx(0.0f));
    REQUIRE(settings.ComputeGridFade(settings.GridFadeEnd + 50.0f) == Catch::Approx(0.0f));
    const float gridMid = (settings.GridFadeStart + settings.GridFadeEnd) * 0.5f;
    REQUIRE(settings.ComputeGridFade(gridMid) == Catch::Approx(0.5f).margin(1e-5f));
    const float gridQuarter =
        settings.GridFadeStart + (settings.GridFadeEnd - settings.GridFadeStart) * 0.25f;
    REQUIRE(settings.ComputeGridFade(gridQuarter) ==
        Catch::Approx(1.0f - (0.25f * 0.25f * (3.0f - 2.0f * 0.25f))).margin(1e-5f));

    REQUIRE(settings.ComputeGroundFade(0.0f) == Catch::Approx(1.0f));
    REQUIRE(settings.ComputeGroundFade(settings.GroundFadeStart) == Catch::Approx(1.0f));
    REQUIRE(settings.ComputeGroundFade(settings.GroundHalfExtent) == Catch::Approx(0.0f));
    const float groundMid = (settings.GroundFadeStart + settings.GroundHalfExtent) * 0.5f;
    REQUIRE(settings.ComputeGroundFade(groundMid) == Catch::Approx(0.5f).margin(1e-5f));
    REQUIRE(settings.ComputeGridFade(std::numeric_limits<float>::quiet_NaN()) ==
        Catch::Approx(0.0f));
    REQUIRE(settings.ComputeGroundFade(std::numeric_limits<float>::infinity()) ==
        Catch::Approx(0.0f));

    auto invalid = settings;
    invalid.GridMinorSpacing = 0.0f;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.GridMajorSpacing = 0.25f;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.GridFadeEnd = invalid.GridFadeStart;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.GroundFadeStart = invalid.GroundHalfExtent;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.AxisXColor.R = std::numeric_limits<float>::quiet_NaN();
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.GroundColor.A = 1.5f;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.SunDirection = Mofai::Math::Vector3{0.0f};
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.ShadowMapSize = 0;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.ShadowExtent = std::numeric_limits<float>::infinity();
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.ShadowBias = -0.01f;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.ShadowBias = 0.6f;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.ShadowStrength = 1.1f;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.ShadowStrength = std::numeric_limits<float>::quiet_NaN();
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.PostProcess.Exposure = -1.0f;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.PostProcess.Gamma = 0.0f;
    REQUIRE_FALSE(invalid.IsValid());
    invalid = settings;
    invalid.PostProcess = {};
    invalid.PostProcess.Enabled = true;
    invalid.PostProcess.VignetteStrength = 0.5f;
    REQUIRE(invalid.IsValid());
}

TEST_CASE("Viewport renderer resource initialization failure is reported safely")
{
    Mofai::Renderer unreadyRenderer;
    Mofai::Editor::ViewportRenderer viewportRenderer;
    std::string error;
    REQUIRE_FALSE(viewportRenderer.Initialize(unreadyRenderer, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(viewportRenderer.IsInitialized());
    REQUIRE_FALSE(viewportRenderer.IsEnvironmentReady());
    viewportRenderer.Shutdown(unreadyRenderer);
    viewportRenderer.Shutdown(unreadyRenderer);

    Mofai::Editor::ViewportRenderer invalidSettingsRenderer;
    invalidSettingsRenderer.Shutdown(unreadyRenderer);
    Mofai::Editor::ViewportEnvironmentSettings invalidSettings;
    invalidSettings.GridMinorSpacing = 0.0f;
    error.clear();
    REQUIRE_FALSE(invalidSettingsRenderer.Initialize(unreadyRenderer, invalidSettings, &error));
    REQUIRE_FALSE(error.empty());
    invalidSettingsRenderer.Shutdown(unreadyRenderer);

    Mofai::Editor::Editor editor;
    Mofai::Renderer unreadyForEditor;
    error.clear();
    REQUIRE_FALSE(editor.InitializeViewportRenderer(unreadyForEditor, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(ContainsMessageContaining(
        editor.GetConsoleMessages(), "Viewport renderer initialization failed"));
    editor.ShutdownViewportRenderer(unreadyForEditor);
    Mofai::RenderTargetHandle target;
    error.clear();
    REQUIRE_FALSE(editor.RenderViewport(unreadyForEditor, target, &error));
    REQUIRE_FALSE(error.empty());
}

TEST_CASE("ViewportController CancelInteraction is idempotent and SetActiveScene cancels interaction")
{
    Mofai::Editor::ViewportController controller;
    Mofai::Editor::ViewportInput start = MakeViewportInput();
    start.Right.Pressed = true;
    start.Right.Down = true;
    start.MoveForward.Down = true;
    controller.Update(start, nullptr, nullptr);
    REQUIRE(controller.IsInteracting());
    controller.CancelInteraction();
    controller.CancelInteraction();
    REQUIRE(controller.GetInteractionState() == Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE_FALSE(controller.IsHovered());
    REQUIRE_FALSE(controller.IsButtonHeld(Mofai::Editor::ViewportMouseButton::Right));
    REQUIRE_FALSE(controller.IsKeyHeld(Mofai::Editor::ViewportNavigationKey::Forward));

    Mofai::Editor::Editor editor;
    Mofai::Scene firstScene;
    Mofai::Scene secondScene;
    editor.SetActiveScene(&firstScene);
    Mofai::Editor::ViewportInput fly = MakeViewportInput();
    fly.Right.Pressed = true;
    fly.Right.Down = true;
    editor.GetViewportController().Update(fly, &firstScene, nullptr);
    REQUIRE(editor.IsViewportInteracting());
    editor.SetActiveScene(&secondScene);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE_FALSE(editor.GetViewportController().IsHovered());
    REQUIRE_FALSE(editor.GetViewportController().IsButtonHeld(
        Mofai::Editor::ViewportMouseButton::Right));
}

TEST_CASE("Play Mode rejects missing scene and renderer without changing state")
{
    Mofai::Editor::Editor editor;
    Mofai::Scene scene;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE_FALSE(editor.StartPlay(&error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(editor.GetPlayState() == Mofai::Editor::PlayState::Editing);
    REQUIRE(editor.GetActiveScene() == &scene);
    editor.PausePlay();
    editor.StopPlay();
    REQUIRE(editor.GetPlayState() == Mofai::Editor::PlayState::Editing);
}

TEST_CASE("Selection helpers prefer entity names and fall back to stable handles")
{
    Mofai::Scene scene;
    const auto root = scene.CreateEntity("Root");
    const auto unnamed = scene.CreateEntity();
    const auto emptyName = scene.CreateEntity(std::string{});
    const auto child = scene.CreateEntity("Child");
    REQUIRE(scene.SetParent(child, unnamed));

    REQUIRE(Mofai::Editor::GetEntityDisplayName(scene, root) == "Root");
    REQUIRE(Mofai::Editor::GetEntityDisplayName(scene, unnamed) ==
        "Entity " + std::to_string(unnamed.GetIndex()));
    REQUIRE(Mofai::Editor::GetEntityDisplayName(scene, emptyName) ==
        "Entity " + std::to_string(emptyName.GetIndex()));
    REQUIRE(Mofai::Editor::GetEntityDisplayName(scene, {}) == "None");
    REQUIRE(Mofai::Editor::GetEntityHandleLabel(root) ==
        std::to_string(root.GetIndex()) + ":" + std::to_string(root.GetGeneration()));

    REQUIRE(Mofai::Editor::IsEntityOrAncestor(scene, unnamed, child));
    REQUIRE(Mofai::Editor::IsEntityOrAncestor(scene, child, child));
    REQUIRE_FALSE(Mofai::Editor::IsEntityOrAncestor(scene, child, unnamed));
    REQUIRE_FALSE(Mofai::Editor::IsEntityOrAncestor(scene, root, child));

    scene.SetName(root, "Renamed");
    REQUIRE(Mofai::Editor::GetEntityDisplayName(scene, root) == "Renamed");
}

TEST_CASE("Reset Layout restores default workspace panels without changing opt-in panels")
{
    Mofai::Editor::Editor editor;
    for (const char* panel : {"Viewport", "Hierarchy", "Inspector", "Console", "Asset Browser"})
    {
        REQUIRE(editor.IsPanelVisible(panel));
        REQUIRE(editor.SetPanelVisible(panel, false));
        REQUIRE_FALSE(editor.IsPanelVisible(panel));
    }
    REQUIRE(editor.SetPanelVisible("Asset Tree", true));
    REQUIRE_FALSE(editor.IsPanelVisible("Project Settings"));
    REQUIRE(editor.SetPanelVisible("Game", true));
    REQUIRE(editor.SetPanelVisible("Game", false));

    editor.ResetLayout();
    for (const char* panel : {"Viewport", "Hierarchy", "Inspector", "Console", "Asset Browser"})
        REQUIRE(editor.IsPanelVisible(panel));
    REQUIRE(editor.IsPanelVisible("Asset Tree"));
    REQUIRE_FALSE(editor.IsPanelVisible("Project Settings"));
    // Reset Layout restores default docks without re-opening closed on-demand panels.
    REQUIRE_FALSE(editor.IsPanelVisible("Game"));
    REQUIRE(editor.HasGamePanel());
}

TEST_CASE("Hierarchy and Properties panels render live, cleared, and invalid selections headlessly")
{
    ScopedImGuiContext imguiContext;
    REQUIRE(imguiContext.Context != nullptr);
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.DeltaTime = 1.0f / 60.0f;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.Fonts->AddFontDefault();
    unsigned char* pixelData = nullptr;
    int atlasWidth = 0;
    int atlasHeight = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixelData, &atlasWidth, &atlasHeight);
    io.Fonts->SetTexID(ImTextureID{1});

    Mofai::RegisterRuntimeComponents();
    Mofai::Scene scene;
    const auto root = scene.CreateEntity("Root");
    const auto child = scene.CreateEntity("Child");
    REQUIRE(scene.SetParent(child, root));
    scene.GetRegistry().Get<Mofai::Transform>(child).Position = {1.0f, 2.0f, 3.0f};
    scene.GetRegistry().Emplace<Mofai::RenderableComponent>(child);
    scene.GetRegistry().Emplace<Mofai::CameraComponent>(child);

    Mofai::Entity selection = root;
    Mofai::Editor::PanelContext context;
    context.ActiveScene = &scene;
    context.Selection = &selection;
    Mofai::Editor::InspectorPanel inspector;
    Mofai::Editor::SceneHierarchyPanel hierarchy;

    const auto renderFrame = [&]() {
        ImGui::NewFrame();
        hierarchy.Render(context);
        inspector.Render(context);
        ImGui::Render();
    };

    // New ImGui windows autosize on their first frame and become visible on the next one.
    renderFrame();
    renderFrame();
    ImGuiWindow* inspectorWindow = ImGui::FindWindowByName("Inspector");
    ImGuiWindow* hierarchyWindow = ImGui::FindWindowByName("Hierarchy");
    REQUIRE(inspectorWindow != nullptr);
    REQUIRE(hierarchyWindow != nullptr);
    REQUIRE_FALSE(inspectorWindow->Hidden);
    REQUIRE_FALSE(hierarchyWindow->Hidden);
    REQUIRE(inspectorWindow->ContentSize.y > 0.0f);
    REQUIRE(hierarchyWindow->ContentSize.y > 0.0f);

    // Selecting an entity with Transform, Renderable, and Camera components renders them.
    selection = child;
    renderFrame();
    REQUIRE(ImGui::FindWindowByName("Inspector")->ContentSize.y > 0.0f);

    // Cleared selection, destroyed selection, and stale handles render placeholders.
    selection = {};
    renderFrame();
    selection = child;
    renderFrame();
    REQUIRE(scene.DestroyEntity(child));
    renderFrame();
    const auto stale = scene.CreateEntity("Stale");
    REQUIRE(scene.DestroyEntity(stale));
    selection = stale;
    renderFrame();
}

TEST_CASE("Primitive assets generate valid geometry, material, and shaders idempotently")
{
    const auto root = EditorTestRoot("primitive_assets");
    ResetDirectory(root);

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Initialize(root, ".mofai/assets.artdb", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE(registry.GetRecords().empty());
    REQUIRE_FALSE(std::filesystem::exists(root / "assets"));

    Mofai::Editor::PrimitiveAssetIds uninitializedAssets;
    {
        Mofai::AssetRegistry uninitialized;
        REQUIRE_FALSE(Mofai::Editor::EnsurePrimitiveAssets(
            uninitialized, Mofai::Editor::PrimitiveType::Cube, uninitializedAssets, &error));
        REQUIRE_FALSE(error.empty());
        REQUIRE_FALSE(uninitializedAssets.Model.IsValid());
        REQUIRE_FALSE(uninitializedAssets.Material.IsValid());
    }

    Mofai::Editor::PrimitiveAssetIds firstAssets;
    REQUIRE(Mofai::Editor::EnsurePrimitiveAssets(
        registry, Mofai::Editor::PrimitiveType::Cube, firstAssets, &error));
    REQUIRE(error.empty());
    REQUIRE(firstAssets.Model.IsValid());
    REQUIRE(firstAssets.Material.IsValid());
    // Only the requested primitive is generated; other primitives stay lazy.
    REQUIRE(std::filesystem::is_regular_file(root / "assets/models/primitives/Cube.obj"));
    REQUIRE_FALSE(std::filesystem::exists(root / "assets/models/primitives/Sphere.obj"));
    REQUIRE(std::filesystem::is_regular_file(root / "assets/shaders/DefaultLit.vert"));
    REQUIRE(std::filesystem::is_regular_file(root / "assets/shaders/DefaultLit.frag"));
    REQUIRE(std::filesystem::is_regular_file(root / "assets/materials/DefaultLit.artmat"));
    REQUIRE(std::filesystem::is_regular_file(root / ".mofai/assets.artdb"));

    const Mofai::AssetRecord* materialRecord = registry.Find(firstAssets.Material);
    REQUIRE(materialRecord != nullptr);
    REQUIRE(materialRecord->Type == Mofai::AssetType::Material);
    REQUIRE(materialRecord->RelativePath.generic_string() == "assets/materials/DefaultLit.artmat");
    REQUIRE(materialRecord->Dependencies.size() == 2);
    const Mofai::AssetRecord* vertexRecord =
        registry.FindByPath("assets/shaders/DefaultLit.vert");
    const Mofai::AssetRecord* fragmentRecord =
        registry.FindByPath("assets/shaders/DefaultLit.frag");
    REQUIRE(vertexRecord != nullptr);
    REQUIRE(fragmentRecord != nullptr);
    REQUIRE(vertexRecord->Type == Mofai::AssetType::Shader);
    REQUIRE(fragmentRecord->Type == Mofai::AssetType::Shader);
    REQUIRE(std::find(materialRecord->Dependencies.begin(), materialRecord->Dependencies.end(),
        vertexRecord->Id) != materialRecord->Dependencies.end());
    REQUIRE(std::find(materialRecord->Dependencies.begin(), materialRecord->Dependencies.end(),
        fragmentRecord->Id) != materialRecord->Dependencies.end());
    REQUIRE(registry.GetWarnings().empty());

    std::array<Mofai::AssetId, Mofai::Editor::PrimitiveTypeCount> modelIds;
    Mofai::ResourceManager resources;
    resources.Initialize(&registry, root);
    const Mofai::ResourceHandle materialHandle =
        resources.LoadAsset<Mofai::MaterialData>(firstAssets.Material, &error);
    REQUIRE(materialHandle);
    const auto* material = resources.Get<Mofai::MaterialData>(materialHandle);
    REQUIRE(material != nullptr);
    REQUIRE(material->IsValid());
    REQUIRE(material->Texture == nullptr);
    REQUIRE(material->Shader.VertexSource.find("a_Position") != std::string::npos);
    REQUIRE(material->Shader.FragmentSource.find("u_DirectionalLightColor") != std::string::npos);
    REQUIRE(material->Shader.FragmentSource.find("u_ShadowBias") != std::string::npos);
    REQUIRE(material->Shader.FragmentSource.find("u_ShadowStrength") != std::string::npos);
    REQUIRE(material->Shader.FragmentSource.find("SampleShadow") != std::string::npos);
    REQUIRE(resources.Release(materialHandle));

    for (std::size_t index = 0; index < Mofai::Editor::PrimitiveTypes.size(); ++index)
    {
        const Mofai::Editor::PrimitiveType type = Mofai::Editor::PrimitiveTypes[index];
        Mofai::Editor::PrimitiveAssetIds assets = firstAssets;
        if (index > 0)
            REQUIRE(Mofai::Editor::EnsurePrimitiveAssets(registry, type, assets, &error));
        REQUIRE(error.empty());
        REQUIRE(assets.Material == firstAssets.Material);
        modelIds[index] = assets.Model;
        const Mofai::AssetRecord* modelRecord = registry.Find(assets.Model);
        REQUIRE(modelRecord != nullptr);
        REQUIRE(modelRecord->Type == Mofai::AssetType::Model);
        REQUIRE(modelRecord->RelativePath.generic_string() ==
            "assets/models/primitives/" +
            std::string{Mofai::Editor::GetPrimitiveDefaultName(type)} + ".obj");
        REQUIRE(modelRecord->Dependencies.empty());

        const std::string obj = ReadText(root / modelRecord->RelativePath);
        REQUIRE(obj.find("v ") != std::string::npos);
        REQUIRE(obj.find("vt ") != std::string::npos);
        REQUIRE(obj.find("vn ") != std::string::npos);
        REQUIRE(obj.find("f ") != std::string::npos);

        const Mofai::ResourceHandle modelHandle =
            resources.LoadAsset<Mofai::ModelData>(assets.Model, &error);
        REQUIRE(modelHandle);
        const auto* model = resources.Get<Mofai::ModelData>(modelHandle);
        REQUIRE(model != nullptr);
        REQUIRE(model->IsValid());
        REQUIRE_FALSE(model->Meshes.empty());
        for (const Mofai::MeshData& mesh : model->Meshes)
        {
            REQUIRE(mesh.IsValid());
            REQUIRE(mesh.Indices.size() % 3u == 0u);
            for (const Mofai::ResourceVertex& vertex : mesh.Vertices)
                REQUIRE(IsFinite3(vertex.Position));
            for (const std::uint32_t vertexIndex : mesh.Indices)
                REQUIRE(vertexIndex < mesh.Vertices.size());
        }
        REQUIRE(resources.Release(modelHandle));
    }
    for (std::size_t left = 0; left < modelIds.size(); ++left)
        for (std::size_t right = left + 1; right < modelIds.size(); ++right)
            REQUIRE(modelIds[left] != modelIds[right]);

    // Repeating the request preserves the generated files and asset identities.
    const std::string cubeBefore = ReadText(root / "assets/models/primitives/Cube.obj");
    const std::size_t recordCountBefore = registry.GetRecords().size();
    Mofai::Editor::PrimitiveAssetIds repeated;
    REQUIRE(Mofai::Editor::EnsurePrimitiveAssets(
        registry, Mofai::Editor::PrimitiveType::Cube, repeated, &error));
    REQUIRE(repeated.Model == firstAssets.Model);
    REQUIRE(repeated.Material == firstAssets.Material);
    REQUIRE(ReadText(root / "assets/models/primitives/Cube.obj") == cubeBefore);
    REQUIRE(registry.GetRecords().size() == recordCountBefore);

    // The saved database reloads the same persistent asset GUIDs.
    Mofai::AssetRegistry reloaded;
    REQUIRE(reloaded.Load(root, ".mofai/assets.artdb", &error));
    REQUIRE(reloaded.GetRecords().size() == recordCountBefore);
    for (const Mofai::AssetId& modelId : modelIds)
    {
        const Mofai::AssetRecord* record = reloaded.Find(modelId);
        REQUIRE(record != nullptr);
        REQUIRE(record->Type == Mofai::AssetType::Model);
    }
    REQUIRE(reloaded.Find(firstAssets.Material) != nullptr);
    REQUIRE(reloaded.FindByPath("assets/shaders/DefaultLit.vert") != nullptr);
    REQUIRE(reloaded.FindByPath("assets/shaders/DefaultLit.frag") != nullptr);

    std::filesystem::remove_all(root);
}

TEST_CASE("Editor creates primitive and empty entities with persisted renderable references")
{
    const auto root = EditorTestRoot("primitive_entities");
    ResetDirectory(root);

    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.CreateProject(root, "Primitive Entities", &error));
    REQUIRE(error.empty());
    REQUIRE(editor.GetAssetRegistry() != nullptr);
    REQUIRE(editor.GetAssetRegistry()->GetRecords().empty());
    REQUIRE(scene.GetEntities().empty());

    std::array<Mofai::Entity, Mofai::Editor::PrimitiveTypeCount> entities{};
    std::array<Mofai::AssetId, Mofai::Editor::PrimitiveTypeCount> modelIds{};
    Mofai::AssetId sharedMaterial;
    for (std::size_t index = 0; index < Mofai::Editor::PrimitiveTypes.size(); ++index)
    {
        const Mofai::Editor::PrimitiveType type = Mofai::Editor::PrimitiveTypes[index];
        REQUIRE(editor.CreatePrimitive(type, &error));
        REQUIRE(error.empty());

        const Mofai::Entity entity = editor.GetSelection();
        REQUIRE(entity);
        REQUIRE(scene.GetRegistry().IsAlive(entity));
        REQUIRE(scene.GetName(entity) == Mofai::Editor::GetPrimitiveDefaultName(type));
        const Mofai::Transform& transform = scene.GetRegistry().Get<Mofai::Transform>(entity);
        const Mofai::Math::Vector3 expectedPosition =
            Mofai::Editor::GetPrimitiveDefaultPosition(type);
        REQUIRE(transform.Position.x == Catch::Approx(expectedPosition.x));
        REQUIRE(transform.Position.y == Catch::Approx(expectedPosition.y));
        REQUIRE(transform.Position.z == Catch::Approx(expectedPosition.z));
        REQUIRE(transform.Rotation.w == Catch::Approx(1.0f));
        REQUIRE(transform.Rotation.x == Catch::Approx(0.0f));
        REQUIRE(transform.Rotation.y == Catch::Approx(0.0f));
        REQUIRE(transform.Rotation.z == Catch::Approx(0.0f));
        REQUIRE(transform.Scale.x == Catch::Approx(1.0f));
        REQUIRE(transform.Scale.y == Catch::Approx(1.0f));
        REQUIRE(transform.Scale.z == Catch::Approx(1.0f));

        REQUIRE(scene.GetRegistry().Has<Mofai::RenderableComponent>(entity));
        const Mofai::RenderableComponent& renderable =
            scene.GetRegistry().Get<Mofai::RenderableComponent>(entity);
        REQUIRE(renderable.Model.IsValid());
        REQUIRE(renderable.Material.IsValid());
        REQUIRE(renderable.MeshIndex == 0u);
        REQUIRE_FALSE(renderable.Skinned);
        REQUIRE(renderable.Visible);
        REQUIRE(renderable.CastShadows);
        const Mofai::AssetRecord* modelRecord =
            editor.GetAssetRegistry()->Find(renderable.Model);
        REQUIRE(modelRecord != nullptr);
        REQUIRE(modelRecord->Type == Mofai::AssetType::Model);
        REQUIRE(modelRecord->RelativePath.generic_string() ==
            "assets/models/primitives/" +
            std::string{Mofai::Editor::GetPrimitiveDefaultName(type)} + ".obj");
        const Mofai::AssetRecord* materialRecord =
            editor.GetAssetRegistry()->Find(renderable.Material);
        REQUIRE(materialRecord != nullptr);
        REQUIRE(materialRecord->Type == Mofai::AssetType::Material);
        if (index == 0)
            sharedMaterial = renderable.Material;
        else
            REQUIRE(renderable.Material == sharedMaterial);
        entities[index] = entity;
        modelIds[index] = renderable.Model;
    }
    // Six models, one shared material, and two shaders; entity creation is not saved as an asset.
    REQUIRE(editor.GetAssetRegistry()->GetRecords().size() == 9);

    // Two entities of the same primitive share one model AssetId but remain independent entities.
    REQUIRE(editor.CreatePrimitive(Mofai::Editor::PrimitiveType::Cube, &error));
    const Mofai::Entity secondCube = editor.GetSelection();
    REQUIRE(secondCube);
    REQUIRE(secondCube != entities[0]);
    REQUIRE(scene.GetRegistry().Get<Mofai::RenderableComponent>(secondCube).Model ==
        modelIds[0]);
    REQUIRE(editor.GetAssetRegistry()->GetRecords().size() == 9);

    // Empty entities remain available separately and carry no renderable asset references.
    REQUIRE(editor.CreateEmptyEntity(&error));
    REQUIRE(error.empty());
    const Mofai::Entity emptyEntity = editor.GetSelection();
    REQUIRE(emptyEntity);
    REQUIRE(emptyEntity != secondCube);
    REQUIRE(scene.GetRegistry().Has<Mofai::Transform>(emptyEntity));
    REQUIRE_FALSE(scene.GetRegistry().Has<Mofai::RenderableComponent>(emptyEntity));
    REQUIRE(scene.GetName(emptyEntity).empty());
    REQUIRE(scene.GetEntities().size() == Mofai::Editor::PrimitiveTypeCount + 2);

    // Transform and rename one primitive; the asset identity and record stay unchanged.
    const Mofai::Entity cube = entities[0];
    auto& cubeTransform = scene.GetRegistry().Get<Mofai::Transform>(cube);
    cubeTransform.Position = {1.25f, 2.5f, -3.75f};
    cubeTransform.Rotation = Mofai::Math::Quaternion{0.9238795f, 0.0f, 0.3826834f, 0.0f};
    cubeTransform.Scale = {1.5f, 0.75f, 2.0f};
    scene.SetName(cube, "Hero Cube");
    REQUIRE(scene.GetName(cube) == "Hero Cube");
    const Mofai::AssetRecord* cubeModelBefore =
        editor.GetAssetRegistry()->Find(modelIds[0]);
    REQUIRE(cubeModelBefore != nullptr);
    REQUIRE(cubeModelBefore->RelativePath.generic_string() == "assets/models/primitives/Cube.obj");
    REQUIRE(editor.SetSelection(cube));

    // Deleting a primitive destroys the entity but leaves its shared model asset on disk.
    REQUIRE(scene.DestroyEntity(entities[1]));
    REQUIRE_FALSE(scene.GetRegistry().IsAlive(entities[1]));
    REQUIRE(editor.GetAssetRegistry()->Find(modelIds[1]) != nullptr);
    REQUIRE(std::filesystem::is_regular_file(root / "assets/models/primitives/Sphere.obj"));
    REQUIRE_FALSE(scene.FindEntityByName("Sphere").has_value());

    const Mofai::Transform persistedTransform = scene.GetRegistry().Get<Mofai::Transform>(cube);
    const Mofai::RenderableComponent persistedRenderable =
        scene.GetRegistry().Get<Mofai::RenderableComponent>(cube);
    const std::size_t persistedEntityCount = scene.GetEntities().size();
    REQUIRE_FALSE(editor.SaveScene(&error));
    REQUIRE(error.find("destination") != std::string::npos);
    REQUIRE(editor.GetSceneSaveDialog().IsOpen());
    REQUIRE_FALSE(std::filesystem::exists(root / "scenes"));
    REQUIRE(editor.SaveSceneAs("scenes/Untitled.scene", &error));
    REQUIRE(error.empty());
    editor.CloseSceneSaveDialog();
    const auto sceneFile = root / "scenes/Untitled.scene";
    REQUIRE(std::filesystem::is_regular_file(sceneFile));
    const std::string savedText = ReadText(sceneFile);
    REQUIRE(savedText.find("Renderable") != std::string::npos);
    const auto projectFile = editor.GetActiveProject()->GetProjectFilePath();

    // Reopen the project and scene in a fresh editor; entities, transforms, and asset IDs restore.
    Mofai::Scene reopenedScene;
    Mofai::Editor::Editor reopened;
    reopened.SetActiveScene(&reopenedScene);
    REQUIRE(reopened.OpenProject(projectFile, &error));
    REQUIRE(error.empty());
    REQUIRE(reopened.OpenScene(sceneFile, &error));
    REQUIRE(error.empty());
    REQUIRE(reopenedScene.GetEntities().size() == persistedEntityCount);
    const auto reopenedCubeFound = reopenedScene.FindEntityByName("Hero Cube");
    REQUIRE(reopenedCubeFound.has_value());
    const Mofai::Entity reopenedCube = *reopenedCubeFound;
    const Mofai::Transform& reopenedTransform =
        reopenedScene.GetRegistry().Get<Mofai::Transform>(reopenedCube);
    REQUIRE(reopenedTransform.Position.x == Catch::Approx(persistedTransform.Position.x));
    REQUIRE(reopenedTransform.Position.y == Catch::Approx(persistedTransform.Position.y));
    REQUIRE(reopenedTransform.Position.z == Catch::Approx(persistedTransform.Position.z));
    REQUIRE(reopenedTransform.Rotation.w == Catch::Approx(persistedTransform.Rotation.w));
    REQUIRE(reopenedTransform.Rotation.x == Catch::Approx(persistedTransform.Rotation.x));
    REQUIRE(reopenedTransform.Rotation.y == Catch::Approx(persistedTransform.Rotation.y));
    REQUIRE(reopenedTransform.Rotation.z == Catch::Approx(persistedTransform.Rotation.z));
    REQUIRE(reopenedTransform.Scale.x == Catch::Approx(persistedTransform.Scale.x));
    REQUIRE(reopenedTransform.Scale.y == Catch::Approx(persistedTransform.Scale.y));
    REQUIRE(reopenedTransform.Scale.z == Catch::Approx(persistedTransform.Scale.z));
    REQUIRE(reopenedScene.GetRegistry().Has<Mofai::RenderableComponent>(reopenedCube));
    REQUIRE(reopenedScene.GetRegistry().Get<Mofai::RenderableComponent>(reopenedCube) ==
        persistedRenderable);
    REQUIRE_FALSE(reopenedScene.FindEntityByName("Sphere").has_value());
    // The saved scene is also an indexed asset after the project is reopened.
    REQUIRE(reopened.GetAssetRegistry()->GetRecords().size() == 10);
    const Mofai::AssetRecord* sceneRecord =
        reopened.GetAssetRegistry()->FindByPath("scenes/Untitled.scene");
    REQUIRE(sceneRecord != nullptr);
    REQUIRE(sceneRecord->Type == Mofai::AssetType::Scene);
    REQUIRE(reopened.GetAssetRegistry()->Find(persistedRenderable.Model) != nullptr);
    REQUIRE(reopened.GetAssetRegistry()->Find(persistedRenderable.Material) != nullptr);

    Mofai::ResourceManager reopenedResources;
    reopenedResources.Initialize(reopened.GetAssetRegistry(), reopened.GetProjectRoot());
    const Mofai::ResourceHandle reopenedModel =
        reopenedResources.LoadAsset<Mofai::ModelData>(persistedRenderable.Model, &error);
    REQUIRE(reopenedModel);
    REQUIRE(reopenedResources.Get<Mofai::ModelData>(reopenedModel) != nullptr);
    REQUIRE(reopenedResources.Release(reopenedModel));
    const Mofai::ResourceHandle reopenedMaterial =
        reopenedResources.LoadAsset<Mofai::MaterialData>(persistedRenderable.Material, &error);
    REQUIRE(reopenedMaterial);
    REQUIRE(reopenedResources.Get<Mofai::MaterialData>(reopenedMaterial) != nullptr);
    REQUIRE(reopenedResources.Release(reopenedMaterial));

    // A further primitive reuses the persisted model ID instead of generating a duplicate.
    REQUIRE(reopened.CreatePrimitive(Mofai::Editor::PrimitiveType::Cube, &error));
    REQUIRE(error.empty());
    REQUIRE(reopenedScene.GetRegistry().Get<Mofai::RenderableComponent>(
        reopened.GetSelection()).Model == persistedRenderable.Model);
    REQUIRE(reopened.GetAssetRegistry()->GetRecords().size() == 10);

    // Without a project, primitives fail cleanly while empty entities still work.
    Mofai::Scene projectlessScene;
    Mofai::Editor::Editor projectless;
    projectless.SetActiveScene(&projectlessScene);
    REQUIRE_FALSE(projectless.CreatePrimitive(Mofai::Editor::PrimitiveType::Cube, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(projectlessScene.GetEntities().empty());
    error.clear();
    REQUIRE(projectless.CreateEmptyEntity(&error));
    REQUIRE(error.empty());
    REQUIRE(projectlessScene.GetEntities().size() == 1);
    REQUIRE(projectless.GetSelection() == projectlessScene.GetEntities().front());

    std::filesystem::remove_all(root);
}

TEST_CASE("Editor spawns every imported model mesh through persistent asset references")
{
    const auto root = EditorTestRoot("model_spawning");
    ResetDirectory(root);

    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.CreateProject(root, "Model Spawning", &error));
    REQUIRE(error.empty());

    const auto modelPath = root / "assets/models/TwoMeshes.obj";
    std::filesystem::create_directories(modelPath.parent_path());
    {
        std::ofstream output(modelPath);
        output << "o FirstMesh\n"
               << "v -1 0 0\nv 0 1 0\nv 1 0 0\n"
               << "f 1 2 3\n"
               << "o SecondMesh\n"
               << "v -1 0 1\nv 0 1 1\nv 1 0 1\n"
               << "f 4 5 6\n";
        REQUIRE(output.good());
    }
    const auto invalidPath = root / "assets/models/Invalid.obj";
    {
        std::ofstream output(invalidPath);
        output << "this is not a mesh\n";
    }
    REQUIRE(editor.GetAssetRegistry()->Scan(&error));
    REQUIRE(editor.GetAssetRegistry()->Save(&error));
    const Mofai::AssetRecord* modelRecord =
        editor.GetAssetRegistry()->FindByPath("assets/models/TwoMeshes.obj");
    const Mofai::AssetRecord* invalidRecord =
        editor.GetAssetRegistry()->FindByPath("assets/models/Invalid.obj");
    REQUIRE(modelRecord != nullptr);
    REQUIRE(modelRecord->Type == Mofai::AssetType::Model);
    REQUIRE(invalidRecord != nullptr);
    REQUIRE(invalidRecord->Type == Mofai::AssetType::Model);
    const Mofai::AssetId modelId = modelRecord->Id;
    const Mofai::AssetId invalidId = invalidRecord->Id;

    Mofai::ResourceManager importedResources;
    importedResources.Initialize(editor.GetAssetRegistry(), root);
    const Mofai::ResourceHandle imported =
        importedResources.LoadAsset<Mofai::ModelData>(modelId, &error);
    REQUIRE(imported);
    REQUIRE(importedResources.Get<Mofai::ModelData>(imported) != nullptr);
    REQUIRE(importedResources.Get<Mofai::ModelData>(imported)->Meshes.size() == 2);
    REQUIRE(importedResources.Release(imported));

    REQUIRE(editor.SpawnModel(modelId, &error));
    REQUIRE(error.empty());
    REQUIRE(scene.GetEntities().size() == 2);
    const Mofai::Entity rootEntity = editor.GetSelection();
    REQUIRE(rootEntity);
    REQUIRE(scene.GetName(rootEntity) == "TwoMeshes");
    REQUIRE(scene.GetParent(rootEntity) == Mofai::Entity{});
    const Mofai::RenderableComponent& first =
        scene.GetRegistry().Get<Mofai::RenderableComponent>(rootEntity);
    REQUIRE(first.Model == modelId);
    REQUIRE(first.MeshIndex == 0);
    REQUIRE_FALSE(first.Skinned);
    REQUIRE((scene.GetRegistry().Get<Mofai::Transform>(rootEntity).Position ==
        Mofai::Math::Vector3{0.0f, 0.0f, 0.0f}));

    Mofai::Entity secondMesh;
    for (const Mofai::Entity entity : scene.GetEntities())
        if (entity != rootEntity)
            secondMesh = entity;
    REQUIRE(secondMesh);
    REQUIRE(scene.GetParent(secondMesh) == rootEntity);
    const Mofai::RenderableComponent& second =
        scene.GetRegistry().Get<Mofai::RenderableComponent>(secondMesh);
    REQUIRE(second.Model == modelId);
    REQUIRE(second.MeshIndex == 1);
    REQUIRE((scene.GetRegistry().Get<Mofai::Transform>(secondMesh).Position ==
        Mofai::Math::Vector3{0.0f, 0.0f, 0.0f}));

    const std::size_t entitiesBeforeFailure = scene.GetEntities().size();
    REQUIRE_FALSE(editor.SpawnModel(invalidId, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(scene.GetEntities().size() == entitiesBeforeFailure);

    REQUIRE(editor.SaveSceneAs("scenes/Untitled.scene", &error));
    REQUIRE(error.empty());
    Mofai::Scene reopenedScene;
    Mofai::Editor::Editor reopened;
    reopened.SetActiveScene(&reopenedScene);
    REQUIRE(reopened.OpenProject(editor.GetActiveProject()->GetProjectFilePath(), &error));
    REQUIRE(reopened.OpenScene(root / "scenes/Untitled.scene", &error));
    const auto reopenedRoot = reopenedScene.FindEntityByName("TwoMeshes");
    REQUIRE(reopenedRoot.has_value());
    REQUIRE(reopenedScene.GetRegistry().Get<Mofai::RenderableComponent>(*reopenedRoot).Model ==
        modelId);
    REQUIRE(reopenedScene.GetChildren(*reopenedRoot).size() == 1);
    REQUIRE(reopenedScene.GetRegistry().Get<Mofai::RenderableComponent>(
        reopenedScene.GetChildren(*reopenedRoot).front()).MeshIndex == 1);

    std::filesystem::remove_all(root);
}

TEST_CASE("Object Creation window switches categories and handles inline errors headlessly")
{
    ScopedImGuiContext imguiContext;
    REQUIRE(imguiContext.Context != nullptr);
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.DeltaTime = 1.0f / 60.0f;
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.Fonts->AddFontDefault();
    unsigned char* pixelData = nullptr;
    int atlasWidth = 0;
    int atlasHeight = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixelData, &atlasWidth, &atlasHeight);
    io.Fonts->SetTexID(ImTextureID{1});

    const auto root = EditorTestRoot("primitive_window");
    ResetDirectory(root);
    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.CreateProject(root, "Window Primitives", &error));
    REQUIRE(error.empty());

    Mofai::Entity selection;
    Mofai::Editor::PanelContext context;
    context.Owner = &editor;
    context.ActiveScene = &scene;
    context.ActiveProject = editor.GetActiveProject();
    context.Assets = editor.GetAssetRegistry();
    context.Selection = &selection;

    Mofai::Editor::ObjectCreationWindow window;
    Mofai::Editor::InspectorPanel inspector;
    const auto renderFrame = [&]() {
        ImGui::NewFrame();
        window.Render(context);
        inspector.Render(context);
        ImGui::Render();
    };

    REQUIRE(Mofai::Editor::GetObjectCategoryName(Mofai::Editor::ObjectCategory::Objects) ==
        "Objects");
    REQUIRE(Mofai::Editor::GetObjectCategoryName(Mofai::Editor::ObjectCategory::Lights) ==
        "Lights");
    REQUIRE(Mofai::Editor::GetObjectCategoryName(Mofai::Editor::ObjectCategory::Cameras) ==
        "Cameras");
    REQUIRE(Mofai::Editor::GetObjectCategoryName(Mofai::Editor::ObjectCategory::UI) == "UI");

    editor.ShowObjectCreationWindow();
    REQUIRE(editor.IsObjectCreationWindowOpen());
    window.Open();
    REQUIRE(window.GetSelectedCategory() == Mofai::Editor::ObjectCategory::Objects);
    renderFrame();
    renderFrame();
    ImGuiWindow* creationWindow = ImGui::FindWindowByName("Object Creation");
    REQUIRE(creationWindow != nullptr);
    REQUIRE_FALSE(creationWindow->Hidden);
    REQUIRE(creationWindow->ContentSize.y > 0.0f);

    for (const auto category : Mofai::Editor::ObjectCategories)
    {
        window.SetSelectedCategory(category);
        renderFrame();
        REQUIRE(window.GetSelectedCategory() == category);
        REQUIRE(ImGui::FindWindowByName("Object Creation")->ContentSize.y > 0.0f);
    }
    window.SetSelectedCategory(Mofai::Editor::ObjectCategory::Lights);

    // Creating a primitive selects it and closes the window; Properties renders its components.
    REQUIRE(window.CreatePrimitive(context, Mofai::Editor::PrimitiveType::Sphere));
    REQUIRE_FALSE(window.IsOpen());
    REQUIRE(window.GetLastError().empty());
    selection = editor.GetSelection();
    REQUIRE(selection);
    REQUIRE(scene.GetRegistry().Has<Mofai::RenderableComponent>(selection));
    renderFrame();
    REQUIRE_FALSE(window.IsOpen());
    REQUIRE(ImGui::FindWindowByName("Inspector")->ContentSize.y > 0.0f);

    // Opening returns to the Objects category and reports creation errors inline without closing.
    window.Open();
    REQUIRE(window.GetSelectedCategory() == Mofai::Editor::ObjectCategory::Objects);
    REQUIRE(window.IsOpen());

    Mofai::Scene projectlessScene;
    Mofai::Editor::Editor projectless;
    projectless.SetActiveScene(&projectlessScene);
    context.Owner = &projectless;
    context.ActiveScene = &projectlessScene;
    context.ActiveProject = nullptr;
    context.Assets = nullptr;
    context.Selection = &selection;
    renderFrame();
    REQUIRE_FALSE(window.CreatePrimitive(context, Mofai::Editor::PrimitiveType::Cube));
    REQUIRE(window.IsOpen());
    REQUIRE_FALSE(window.GetLastError().empty());
    renderFrame();
    REQUIRE(ImGui::FindWindowByName("Object Creation") != nullptr);
    selection = projectless.GetSelection();
    REQUIRE(selection == Mofai::Entity{});
    REQUIRE(window.CreateEmptyEntity(context));
    REQUIRE_FALSE(window.IsOpen());
    REQUIRE(window.GetLastError().empty());
    REQUIRE(projectless.GetSelection());
    REQUIRE(projectlessScene.GetEntities().size() == 1);

    editor.HideObjectCreationWindow();
    REQUIRE_FALSE(editor.IsObjectCreationWindowOpen());
    std::filesystem::remove_all(root);
}

TEST_CASE("Scene documents keep separate scene state, selection, and undo histories")
{
    Mofai::Scene first;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&first);
    REQUIRE(editor.GetSceneDocumentCount() == 1);
    REQUIRE(editor.CreateEmptyEntity());
    const auto firstEntity = editor.GetSelection();
    REQUIRE(firstEntity);
    REQUIRE(editor.IsSceneDocumentModified(0));
    REQUIRE(editor.CanUndo());
    editor.SetEntityVisible(firstEntity, false);
    REQUIRE_FALSE(editor.IsEntityVisible(firstEntity));

    REQUIRE(editor.NewScene());
    REQUIRE(editor.GetSceneDocumentCount() == 2);
    REQUIRE(editor.GetActiveScene() != &first);
    REQUIRE(editor.GetActiveScene()->GetEntities().empty());
    REQUIRE(editor.IsEntityVisible(firstEntity));
    REQUIRE_FALSE(editor.CanUndo());
    REQUIRE(editor.CreateEmptyEntity());
    const auto secondEntity = editor.GetSelection();
    REQUIRE(secondEntity);
    REQUIRE(editor.GetActiveScene()->GetEntities().size() == 1);
    REQUIRE(editor.CanUndo());

    REQUIRE(editor.SwitchToSceneDocument(0));
    REQUIRE(editor.GetActiveScene() == &first);
    REQUIRE(editor.GetSelection() == firstEntity);
    REQUIRE_FALSE(editor.IsEntityVisible(firstEntity));
    REQUIRE(editor.CanUndo());
    REQUIRE(editor.GetActiveScene()->GetEntities().size() == 1);
    REQUIRE_FALSE(editor.CloseSceneDocument(0));
    REQUIRE(editor.CloseSceneDocument(0, true));
    REQUIRE(editor.GetSceneDocumentCount() == 1);
    REQUIRE(editor.GetActiveScene()->GetEntities().size() == 1);
    REQUIRE(editor.CanUndo());
}
