#include <Assets/Asset.h>
#include <Assets/AssetImporter.h>
#include <Assets/AssetRegistry.h>
#include <Editor/AssetBrowserModel.h>
#include <Editor/CodeEditorPanel.h>
#include <Editor/Editor.h>
#include <Physics/Physics.h>
#include <Runtime/RuntimeComponents.h>
#include <Scene/CameraUtils.h>
#include <Scene/ComponentRegistry.h>
#include <Scene/Scene.h>
#include <Scene/SceneInstancing.h>
#include <Scripting/Script.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    struct TempDir
    {
        std::filesystem::path Path;

        explicit TempDir(const char* prefix)
            : Path(std::filesystem::temp_directory_path() /
                (std::string("mofai_workflow_") + prefix + "_" + Mofai::AssetId::Generate().ToString()))
        {
            std::filesystem::create_directories(Path);
        }

        ~TempDir()
        {
            std::error_code ignored;
            std::filesystem::remove_all(Path, ignored);
        }
    };

    void WriteBinaryFile(const std::filesystem::path& path, const std::string& content)
    {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        stream.write(content.data(), static_cast<std::streamsize>(content.size()));
    }

    std::string ReadBinaryFile(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        return std::string(
            (std::istreambuf_iterator<char>(stream)),
            std::istreambuf_iterator<char>());
    }

    struct LifecycleLog
    {
        std::vector<std::string> Events;
        int UpdateCount = 0;
        int FixedCount = 0;
        float LastDelta = 0.0f;
        float LastFixedDelta = 0.0f;
    };

    class TrackingScript final : public Mofai::Script
    {
    public:
        explicit TrackingScript(LifecycleLog* log, std::string tag)
            : m_Log(log), m_Tag(std::move(tag))
        {
        }

        void OnAttach() override
        {
            m_Log->Events.push_back(m_Tag + ":attach");
        }

        void OnStart() override
        {
            m_Log->Events.push_back(m_Tag + ":start");
            if (HasComponent<Mofai::Transform>())
                GetTransform().Position.x += 1.0f;
        }

        void OnFixedUpdate(float fixedDeltaTime) override
        {
            ++m_Log->FixedCount;
            m_Log->LastFixedDelta = fixedDeltaTime;
            m_Log->Events.push_back(m_Tag + ":fixed");
        }

        void OnUpdate(float deltaTime) override
        {
            ++m_Log->UpdateCount;
            m_Log->LastDelta = deltaTime;
            m_Log->Events.push_back(m_Tag + ":update");
            if (HasComponent<Mofai::Transform>())
                GetTransform().Position.y += deltaTime;
        }

        void OnDestroy() override
        {
            m_Log->Events.push_back(m_Tag + ":destroy");
        }

    private:
        LifecycleLog* m_Log = nullptr;
        std::string m_Tag;
    };

    class ThrowingScript final : public Mofai::Script
    {
    public:
        void OnStart() override
        {
            throw std::runtime_error("intentional script failure");
        }
    };

    struct CustomTagComponent
    {
        int Value = 42;
    };
}

TEST_CASE("ComponentRegistry exposes Physics workflow and enforces uniqueness and extensibility")
{
    Mofai::RegisterRuntimeComponents();

    const auto physics = Mofai::GetComponentDescriptors("Physics");
    REQUIRE(physics.size() >= 7);

    auto hasDescriptor = [&](const std::string& name) {
        for (const auto& desc : physics)
        {
            if (desc.Name == name)
                return true;
        }
        return false;
    };
    REQUIRE(hasDescriptor("Rigid Body"));
    REQUIRE(hasDescriptor("Box Collider"));
    REQUIRE(hasDescriptor("Sphere Collider"));
    REQUIRE(hasDescriptor("Capsule Collider"));
    REQUIRE(hasDescriptor("Plane Collider"));
    REQUIRE(hasDescriptor("Mesh Collider"));
    REQUIRE(hasDescriptor("Character Controller"));

    Mofai::Scene scene;
    std::string error;

    const Mofai::Entity sphere = scene.CreateEntity("Sphere");
    REQUIRE(Mofai::AddComponentToEntity(scene.GetRegistry(), sphere, "Sphere Collider", &error));
    REQUIRE(scene.GetRegistry().Has<Mofai::RigidBodyComponent>(sphere));
    REQUIRE(scene.GetRegistry().Get<Mofai::RigidBodyComponent>(sphere).Shape == Mofai::ColliderShape::Sphere);
    REQUIRE(scene.GetRegistry().Get<Mofai::RigidBodyComponent>(sphere).Mass == Catch::Approx(0.0f));
    // Duplicates and conflicting physics components are rejected.
    REQUIRE_FALSE(Mofai::AddComponentToEntity(scene.GetRegistry(), sphere, "Box Collider", &error));
    REQUIRE_FALSE(Mofai::AddComponentToEntity(scene.GetRegistry(), sphere, "Rigid Body", &error));
    REQUIRE_FALSE(Mofai::AddComponentToEntity(scene.GetRegistry(), sphere, "Character Controller", &error));

    const Mofai::Entity character = scene.CreateEntity("Character");
    REQUIRE(Mofai::AddComponentToEntity(scene.GetRegistry(), character, "Character Controller", &error));
    REQUIRE(scene.GetRegistry().Has<Mofai::CharacterControllerComponent>(character));
    REQUIRE_FALSE(Mofai::AddComponentToEntity(scene.GetRegistry(), character, "Rigid Body", &error));
    REQUIRE_FALSE(Mofai::AddComponentToEntity(scene.GetRegistry(), character, "Capsule Collider", &error));

    // Extensibility: register a custom component descriptor without modifying Inspector code.
    Mofai::RegisterComponentDescriptor(Mofai::ComponentDescriptor{
        .Name = "Workflow Custom Tag",
        .Category = "WorkflowCustom",
        .Order = 1,
        .CanAdd = [](const Mofai::Registry& r, Mofai::Entity e) {
            return r.IsAlive(e) && !r.Has<CustomTagComponent>(e);
        },
        .Add = [](Mofai::Registry& r, Mofai::Entity e) {
            r.Emplace<CustomTagComponent>(e);
        },
    });
    const auto custom = Mofai::GetComponentDescriptors("WorkflowCustom");
    REQUIRE(custom.size() == 1);
    REQUIRE(custom.front().Name == "Workflow Custom Tag");
    REQUIRE(Mofai::AddComponentToEntity(scene.GetRegistry(), character, "Workflow Custom Tag", &error));
    REQUIRE(scene.GetRegistry().Has<CustomTagComponent>(character));
    REQUIRE(scene.GetRegistry().Get<CustomTagComponent>(character).Value == 42);
    REQUIRE_FALSE(Mofai::AddComponentToEntity(scene.GetRegistry(), character, "Workflow Custom Tag", &error));
}

TEST_CASE("ECS scripting system runs lifecycle, supports multiple scripts, serializes, and isolates errors")
{
    Mofai::RegisterRuntimeComponents();
    LifecycleLog logA;
    LifecycleLog logB;

    const std::string nameA = "TestTrackA";
    const std::string nameB = "TestTrackB";
    const std::string nameThrow = "TestThrow";
    REQUIRE(Mofai::RegisterScript(nameA, [&]() { return std::make_unique<TrackingScript>(&logA, "A"); }));
    REQUIRE(Mofai::RegisterScript(nameB, [&]() { return std::make_unique<TrackingScript>(&logB, "B"); }));
    REQUIRE(Mofai::RegisterScript(nameThrow, []() { return std::make_unique<ThrowingScript>(); }));

    Mofai::Scene scene;
    const Mofai::Entity player = scene.CreateEntity("Player");
    auto& scripts = scene.GetRegistry().Emplace<Mofai::ScriptComponent>(player);
    REQUIRE(scripts.AddScript(nameA));
    REQUIRE(scripts.AddScript(nameB));
    REQUIRE_FALSE(scripts.AddScript(nameA)); // no accidental duplicate of same script class
    REQUIRE(scripts.AddScript(nameThrow));
    REQUIRE(scripts.AddScript("MissingUnregisteredScript"));

    // Serialize and reload into a fresh Scene to confirm persistence.
    std::stringstream stream;
    std::string error;
    REQUIRE(scene.Save(stream, &error));
    Mofai::Scene loaded;
    REQUIRE(loaded.Load(stream, &error));
    REQUIRE(loaded.GetEntities().size() == 1);
    const Mofai::Entity loadedPlayer = loaded.GetEntities().front();
    REQUIRE(loaded.GetRegistry().Has<Mofai::ScriptComponent>(loadedPlayer));
    REQUIRE(loaded.GetRegistry().Get<Mofai::ScriptComponent>(loadedPlayer).Scripts.size() == 4);

    // Run lifecycle through ScriptRuntime.
    {
        Mofai::ScriptRuntime runtime;
        runtime.FixedUpdate(loaded, nullptr, 1.0f / 60.0f);
        runtime.Update(loaded, nullptr, 0.25f);
        runtime.Update(loaded, nullptr, 0.5f);

        // Throwing script and missing script produce errors without breaking sibling scripts.
        REQUIRE(runtime.GetErrors().size() >= 2);
        REQUIRE(logA.FixedCount == 1);
        REQUIRE(logA.UpdateCount == 2);
        REQUIRE(logA.LastFixedDelta == Catch::Approx(1.0f / 60.0f));
        REQUIRE(logA.LastDelta == Catch::Approx(0.5f));
        REQUIRE(logB.FixedCount == 1);
        REQUIRE(logB.UpdateCount == 2);

        REQUIRE(logA.Events.size() >= 5);
        REQUIRE(logA.Events[0] == "A:attach");
        REQUIRE(logA.Events[1] == "A:start");
        REQUIRE(logA.Events[2] == "A:fixed");
        REQUIRE(logA.Events[3] == "A:update");
        REQUIRE(logA.Events[4] == "A:update");

        // Scripts mutated the owning entity's Transform directly (both A and B ran OnStart).
        const auto& transform = loaded.GetRegistry().Get<Mofai::Transform>(loadedPlayer);
        REQUIRE(transform.Position.x == Catch::Approx(2.0f));
        REQUIRE(transform.Position.y == Catch::Approx(1.5f));

        // Disabling one script cleanly calls OnDestroy on that instance only.
        loaded.GetRegistry().Get<Mofai::ScriptComponent>(loadedPlayer).Scripts[1].Enabled = false;
        runtime.Sync(loaded, nullptr);
        REQUIRE(logB.Events.back() == "B:destroy");
        REQUIRE(logA.Events.back() == "A:update");

        runtime.Shutdown();
        REQUIRE(logA.Events.back() == "A:destroy");
    }

    Mofai::UnregisterScript(nameA);
    Mofai::UnregisterScript(nameB);
    Mofai::UnregisterScript(nameThrow);
}

TEST_CASE("Plain .txt assets are classified, validated, distinguished from C++, and safely edited")
{
    TempDir temp("txt_assets");

    REQUIRE(Mofai::ClassifyAssetType("notes/readme.txt") == Mofai::AssetType::Text);
    REQUIRE(Mofai::ClassifyAssetType("notes/README.TXT") == Mofai::AssetType::Text);
    REQUIRE(Mofai::ClassifyAssetType("scripts/Player.cpp") == Mofai::AssetType::Script);
    REQUIRE(Mofai::ClassifyAssetType("scripts/Player.h") == Mofai::AssetType::Script);

    const std::string utf8Content = "Line 1\r\nLine 2: cafe\n";
    const std::string bomContent = std::string("\xEF\xBB\xBF", 3) + "BOM line 1\nBOM line 2\n";
    const std::string invalidUtf8 = std::string("bad\xFF\xFE" "bytes", 10);
    const std::string binaryNul = std::string("abc\0def", 7);

    WriteBinaryFile(temp.Path / "notes/readme.txt", utf8Content);
    WriteBinaryFile(temp.Path / "notes/bom.txt", bomContent);
    WriteBinaryFile(temp.Path / "scripts/Player.cpp", "int main() { return 0; }\n");

    Mofai::AssetRegistry registry;
    std::string error;
    REQUIRE(registry.Initialize(temp.Path, ".mofai/assets.artdb", &error));
    REQUIRE(registry.Scan(&error));
    REQUIRE_FALSE(Mofai::Editor::AssetBrowserModel::FolderContainsScript(registry, "notes"));
    REQUIRE(Mofai::Editor::AssetBrowserModel::FolderContainsScript(registry, "scripts"));

    WriteBinaryFile(temp.Path / "notes/bad_utf8.txt", invalidUtf8);
    WriteBinaryFile(temp.Path / "notes/binary.txt", binaryNul);

    Mofai::AssetImporter importer;
    Mofai::AssetImportResult result;
    REQUIRE(importer.Import(temp.Path, "notes/readme.txt", Mofai::AssetType::Text, result, &error));
    REQUIRE(importer.Import(temp.Path, "notes/bom.txt", Mofai::AssetType::Text, result, &error));
    REQUIRE_FALSE(importer.Import(temp.Path, "notes/bad_utf8.txt", Mofai::AssetType::Text, result, &error));
    REQUIRE_FALSE(importer.Import(temp.Path, "notes/binary.txt", Mofai::AssetType::Text, result, &error));

    // CodeEditorPanel distinguishes C++ sources from plain text documents.
    REQUIRE(Mofai::Editor::CodeEditorPanel::IsSupportedTextPath("notes/readme.txt"));
    REQUIRE_FALSE(Mofai::Editor::CodeEditorPanel::IsSupportedSourcePath("notes/readme.txt"));
    REQUIRE(Mofai::Editor::CodeEditorPanel::IsSupportedDocumentPath("notes/readme.txt"));
    REQUIRE(Mofai::Editor::CodeEditorPanel::IsSupportedSourcePath("scripts/Player.cpp"));
    REQUIRE(Mofai::Editor::CodeEditorPanel::IsSupportedDocumentPath("scripts/Player.cpp"));

    Mofai::Editor::CodeEditorPanel editorPanel;
    REQUIRE(editorPanel.OpenSource(temp.Path / "notes/readme.txt", &error));
    auto* doc = editorPanel.GetDocument(temp.Path / "notes/readme.txt");
    REQUIRE(doc != nullptr);
    REQUIRE(doc->PlainText);
    REQUIRE_FALSE(doc->HasUtf8Bom);
    REQUIRE(doc->Text == utf8Content);
    REQUIRE(editorPanel.SaveDocument(temp.Path / "notes/readme.txt", &error));
    REQUIRE(ReadBinaryFile(temp.Path / "notes/readme.txt") == utf8Content);

    REQUIRE(editorPanel.OpenSource(temp.Path / "notes/bom.txt", &error));
    auto* bomDoc = editorPanel.GetDocument(temp.Path / "notes/bom.txt");
    REQUIRE(bomDoc != nullptr);
    REQUIRE(bomDoc->PlainText);
    REQUIRE(bomDoc->HasUtf8Bom);
    REQUIRE(editorPanel.SaveDocument(temp.Path / "notes/bom.txt", &error));
    REQUIRE(ReadBinaryFile(temp.Path / "notes/bom.txt") == bomContent);

    REQUIRE_FALSE(editorPanel.OpenSource(temp.Path / "notes/bad_utf8.txt", &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(editorPanel.OpenSource(temp.Path / "notes/binary.txt", &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE_FALSE(editorPanel.OpenSource(temp.Path / "notes/missing.txt", &error));
    REQUIRE_FALSE(error.empty());
}

TEST_CASE("Editor clipboard respects panel focus and copies entities and assets safely")
{
    TempDir temp("clipboard");
    WriteBinaryFile(temp.Path / "notes/info.txt", "original notes\n");

    Mofai::Scene scene;
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    std::string error;
    REQUIRE(editor.SetProjectRoot(temp.Path, &error));

    const Mofai::Entity root = scene.CreateEntity("Hero");
    const Mofai::Entity child = scene.CreateEntity("Weapon");
    REQUIRE(scene.SetParent(child, root));
    scene.GetRegistry().Get<Mofai::Transform>(root).Position = {1.0f, 2.0f, 3.0f};
    scene.GetRegistry().Emplace<Mofai::CameraComponent>(root, Mofai::CameraComponent{.Primary = true});
    scene.GetRegistry().Emplace<Mofai::RigidBodyComponent>(child);
    scene.GetRegistry().Emplace<Mofai::ScriptComponent>(child).AddScript("TestWeaponScript");

    REQUIRE(editor.SetSelection(root));

    // When Code Editor is focused, global copy/paste shortcuts must do nothing.
    editor.SetFocusedPanel(Mofai::Editor::FocusedEditorPanel::CodeEditor);
    REQUIRE_FALSE(editor.HandleCopyShortcut(&error));
    REQUIRE_FALSE(editor.HasClipboardEntities());

    // When Hierarchy is focused, Ctrl+C / Ctrl+V copy and paste the subtree.
    editor.SetFocusedPanel(Mofai::Editor::FocusedEditorPanel::Hierarchy);
    REQUIRE(editor.HandleCopyShortcut(&error));
    REQUIRE(editor.HasClipboardEntities());
    REQUIRE(editor.HandlePasteShortcut(&error));
    REQUIRE(scene.GetEntities().size() == 4);

    const Mofai::Entity pastedRoot = editor.GetSelection();
    REQUIRE(pastedRoot != root);
    REQUIRE(scene.GetName(pastedRoot) == "Hero");
    REQUIRE(scene.GetRegistry().Has<Mofai::CameraComponent>(pastedRoot));
    REQUIRE_FALSE(scene.GetRegistry().Get<Mofai::CameraComponent>(pastedRoot).Primary);
    const auto pastedChildren = scene.GetChildren(pastedRoot);
    REQUIRE(pastedChildren.size() == 1);
    REQUIRE(scene.GetRegistry().Has<Mofai::RigidBodyComponent>(pastedChildren.front()));
    REQUIRE(scene.GetRegistry().Has<Mofai::ScriptComponent>(pastedChildren.front()));
    REQUIRE(scene.GetRegistry().Get<Mofai::ScriptComponent>(pastedChildren.front()).HasScript("TestWeaponScript"));

    // Undo removes the pasted subtree cleanly.
    REQUIRE(editor.Undo(&error));
    REQUIRE(scene.GetEntities().size() == 2);

    // Asset copy/paste never overwrites existing files and assigns new AssetIds.
    const Mofai::AssetRecord* original = editor.GetAssetRegistry()->FindByPath("notes/info.txt");
    REQUIRE(original != nullptr);
    REQUIRE(editor.CopyAsset(original->Id, &error));
    REQUIRE(editor.HasClipboardAsset());

    Mofai::AssetId copy1;
    Mofai::AssetId copy2;
    REQUIRE(editor.PasteAsset("notes", &copy1, &error));
    REQUIRE(editor.PasteAsset("notes", &copy2, &error));
    REQUIRE(copy1.IsValid());
    REQUIRE(copy2.IsValid());
    REQUIRE(copy1 != original->Id);
    REQUIRE(copy2 != original->Id);
    REQUIRE(copy1 != copy2);
    REQUIRE(ReadBinaryFile(temp.Path / "notes/info.txt") == "original notes\n");
    REQUIRE(ReadBinaryFile(temp.Path / "notes/info_Copy.txt") == "original notes\n");
    REQUIRE(ReadBinaryFile(temp.Path / "notes/info_Copy2.txt") == "original notes\n");
}

TEST_CASE("Scene instancing preserves sources, prevents duplicates and cycles, and propagates updates")
{
    TempDir temp("scene_instancing");
    const std::filesystem::path playerScenePath = temp.Path / "Scenes/Player/Player.scene";
    const std::filesystem::path multiScenePath = temp.Path / "Scenes/Props/Multi.scene";
    const std::filesystem::path mainScenePath = temp.Path / "Scenes/Main.scene";
    std::filesystem::create_directories(playerScenePath.parent_path());
    std::filesystem::create_directories(multiScenePath.parent_path());

    std::string error;
    {
        Mofai::Scene player;
        const Mofai::Entity root = player.CreateEntity("PlayerRoot");
        const Mofai::Entity mesh = player.CreateEntity("PlayerMesh");
        REQUIRE(player.SetParent(mesh, root));
        player.GetRegistry().Emplace<Mofai::RigidBodyComponent>(root);
        player.GetRegistry().Emplace<Mofai::CameraComponent>(mesh, Mofai::CameraComponent{.Primary = true});
        player.GetRegistry().Emplace<Mofai::ScriptComponent>(root).AddScript("PlayerController");
        REQUIRE(player.SaveToFile(playerScenePath, &error));
    }
    const std::string originalPlayerContents = ReadBinaryFile(playerScenePath);

    {
        Mofai::Scene multi;
        (void)multi.CreateEntity("PropA");
        (void)multi.CreateEntity("PropB");
        REQUIRE(multi.SaveToFile(multiScenePath, &error));
    }

    Mofai::Scene mainScene;
    const Mofai::Entity mainCam = mainScene.CreateEntity("MainCamera");
    mainScene.GetRegistry().Emplace<Mofai::CameraComponent>(mainCam, Mofai::CameraComponent{.Primary = true});

    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&mainScene);
    REQUIRE(editor.SetProjectRoot(temp.Path, &error));

    Mofai::Entity instanceA;
    Mofai::Entity instanceB;
    REQUIRE(editor.InstantiateScene("Scenes/Player/Player.scene", {}, &instanceA, &error));
    REQUIRE(editor.InstantiateScene("Scenes/Player/Player.scene", {}, &instanceB, &error));
    REQUIRE(instanceA != instanceB);

    // Source scene is never modified by instancing.
    REQUIRE(ReadBinaryFile(playerScenePath) == originalPlayerContents);

    const auto& instCompA = mainScene.GetRegistry().Get<Mofai::SceneInstanceComponent>(instanceA);
    const auto& instCompB = mainScene.GetRegistry().Get<Mofai::SceneInstanceComponent>(instanceB);
    REQUIRE(instCompA.SourceScene == "Scenes/Player/Player.scene");
    REQUIRE(instCompB.SourceScene == "Scenes/Player/Player.scene");
    REQUIRE(instCompA.InstanceId != instCompB.InstanceId);
    REQUIRE_FALSE(instCompA.WrapperRoot);

    // Primary camera conflict is resolved safely.
    REQUIRE(Mofai::FindPrimaryCamera(mainScene) == mainCam);
    REQUIRE_FALSE(mainScene.GetRegistry().Get<Mofai::CameraComponent>(
        mainScene.GetChildren(instanceA).front()).Primary);

    // Move instanceA and freeze instanceB to test propagation policy.
    mainScene.GetRegistry().Get<Mofai::Transform>(instanceA).Position = {10.0f, 0.0f, 5.0f};
    mainScene.GetRegistry().Get<Mofai::SceneInstanceComponent>(instanceB).AutoRefresh = false;
    REQUIRE(mainScene.SaveToFile(mainScenePath, &error));

    // Edit source scene independently by adding a new child entity.
    {
        Mofai::Scene updatedPlayer;
        REQUIRE(updatedPlayer.LoadFromFile(playerScenePath, &error));
        const Mofai::Entity root = updatedPlayer.GetEntities().front();
        const Mofai::Entity backpack = updatedPlayer.CreateEntity("Backpack");
        REQUIRE(updatedPlayer.SetParent(backpack, root));
        REQUIRE(updatedPlayer.SaveToFile(playerScenePath, &error));
    }

    // Opening Main.scene auto-refreshes instanceA while keeping instanceB frozen.
    REQUIRE(editor.OpenScene(mainScenePath, &error));
    Mofai::Entity reopenedA;
    Mofai::Entity reopenedB;
    for (const Mofai::Entity entity : mainScene.GetEntities())
    {
        if (!mainScene.GetRegistry().Has<Mofai::SceneInstanceComponent>(entity))
            continue;
        if (mainScene.GetRegistry().Get<Mofai::SceneInstanceComponent>(entity).AutoRefresh)
            reopenedA = entity;
        else
            reopenedB = entity;
    }
    REQUIRE(reopenedA);
    REQUIRE(reopenedB);
    REQUIRE(mainScene.GetChildren(reopenedA).size() == 2);
    REQUIRE(mainScene.GetChildren(reopenedB).size() == 1);
    REQUIRE(mainScene.GetRegistry().Get<Mofai::Transform>(reopenedA).Position.x == Catch::Approx(10.0f));
    REQUIRE(mainScene.GetRegistry().Get<Mofai::Transform>(reopenedA).Position.z == Catch::Approx(5.0f));

    // Explicit refresh updates the frozen instance.
    REQUIRE(editor.RefreshSceneInstance(reopenedB, &error));
    REQUIRE(mainScene.GetChildren(reopenedB).size() == 2);

    // Multi-root scene creates a wrapper root.
    Mofai::Entity multiRoot;
    REQUIRE(editor.InstantiateScene("Scenes/Props/Multi.scene", {}, &multiRoot, &error));
    REQUIRE(mainScene.GetRegistry().Get<Mofai::SceneInstanceComponent>(multiRoot).WrapperRoot);
    REQUIRE(mainScene.GetChildren(multiRoot).size() == 2);

    // Unpacking removes the instance link while preserving children.
    REQUIRE(editor.UnpackSceneInstance(reopenedA, &error));
    REQUIRE_FALSE(mainScene.GetRegistry().Has<Mofai::SceneInstanceComponent>(reopenedA));
    REQUIRE(mainScene.GetChildren(reopenedA).size() == 2);

    // Recursive self-instancing cycle is rejected.
    REQUIRE(mainScene.SaveToFile(mainScenePath, &error));
    Mofai::Entity cycleRoot;
    REQUIRE_FALSE(editor.InstantiateScene("Scenes/Main.scene", {}, &cycleRoot, &error));
    REQUIRE_FALSE(error.empty());
}
