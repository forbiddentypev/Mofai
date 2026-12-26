#include <Animation/Sequence.h>
#include <Editor/Editor.h>
#include <Editor/EditorCommands.h>
#include <Editor/EditorTimeline.h>
#include <Project/ExportPipeline.h>
#include <Project/ProjectManager.h>
#include <Scene/Components.h>
#include <Scene/Scene.h>
#include <UI/UICanvas.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

namespace
{
    struct TempExportRoot
    {
        explicit TempExportRoot(const char* name)
            : Path(std::filesystem::temp_directory_path() / (std::string{"mofai_ws_test_"} + name))
        {
            std::error_code ec;
            std::filesystem::remove_all(Path, ec);
            std::filesystem::create_directories(Path, ec);
        }
        ~TempExportRoot()
        {
            std::error_code ec;
            std::filesystem::remove_all(Path, ec);
        }
        std::filesystem::path Path;
    };
}

TEST_CASE("EditorCommandRegistry registers, gates, executes, and categorizes commands")
{
    Mofai::Editor::EditorCommandRegistry registry;
    int calls = 0;
    bool allowed = false;
    registry.Register({
        "scene.save", "Save Scene", "Ctrl+S", "Scene",
        [&]() { return allowed; },
        [&]() { ++calls; }
    });
    REQUIRE(registry.Find("scene.save") != nullptr);
    REQUIRE_FALSE(registry.CanExecute("scene.save"));
    REQUIRE_FALSE(registry.Execute("scene.save"));
    REQUIRE(calls == 0);

    allowed = true;
    REQUIRE(registry.CanExecute("scene.save"));
    REQUIRE(registry.Execute("scene.save"));
    REQUIRE(calls == 1);
    REQUIRE(registry.GetByCategory("Scene").size() == 1);
}

TEST_CASE("CinematicSequence serializes, samples, and evaluates camera and transform tracks")
{
    Mofai::CinematicSequence seq;
    seq.Name = "Intro";
    seq.Duration = 4.0f;
    auto& cam = seq.AddTrack(Mofai::SequenceTrackType::Camera, "Camera", "MainCam");
    seq.AddClip(cam, "FlyIn", 0.0f, 4.0f);
    seq.AddKeyframe(cam, {0, 0.0f, {0.0f, 2.0f, 10.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 60.0f, Mofai::SequenceInterpolation::Linear});
    seq.AddKeyframe(cam, {0, 4.0f, {8.0f, 6.0f, 2.0f}, {0.0f, 90.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 40.0f, Mofai::SequenceInterpolation::Linear});

    auto& audio = seq.AddTrack(Mofai::SequenceTrackType::Audio, "BGM", "");
    seq.AddClip(audio, "Theme", 0.5f, 3.0f);

    const std::string serialized = seq.Serialize();
    Mofai::CinematicSequence loaded;
    std::string error;
    REQUIRE(loaded.Deserialize(serialized, &error));
    REQUIRE(loaded.Tracks.size() == 2);
    REQUIRE(loaded.Name == "Intro");

    Mofai::Scene scene;
    const Mofai::Entity entity = scene.CreateEntity();
    scene.GetRegistry().Emplace<Mofai::NameComponent>(entity, Mofai::NameComponent{"MainCam"});
    scene.GetRegistry().Emplace<Mofai::CameraComponent>(entity);
    loaded.Evaluate(scene, 2.0f);
    const auto& transform = scene.GetRegistry().Get<Mofai::Transform>(entity);
    const auto& camera = scene.GetRegistry().Get<Mofai::CameraComponent>(entity);
    REQUIRE(transform.Position.x == Catch::Approx(4.0f));
    REQUIRE(transform.Position.y == Catch::Approx(4.0f));
    REQUIRE(transform.Position.z == Catch::Approx(6.0f));
    REQUIRE(camera.VerticalFovDegrees == Catch::Approx(50.0f));

    REQUIRE(Mofai::Editor::FormatTimecode(3.2f) == "00:00:03.20");
}

TEST_CASE("UICanvas manages widgets and round-trips .mofaiui serialization")
{
    Mofai::UI::UICanvas canvas;
    canvas.Name = "GameHUD";
    auto& btn = canvas.AddWidget(Mofai::UI::UIWidgetType::Button, "StartBtn");
    btn.Text = "Play Game";
    btn.Position = {120.0f, 80.0f};
    auto& bar = canvas.AddWidget(Mofai::UI::UIWidgetType::ProgressBar, "HP");
    bar.Value = 0.72f;

    const std::string text = canvas.Serialize();
    Mofai::UI::UICanvas loaded;
    std::string error;
    REQUIRE(loaded.Deserialize(text, &error));
    REQUIRE(loaded.Name == "GameHUD");
    REQUIRE(loaded.Widgets.size() == 2);
    REQUIRE(loaded.Widgets[0].Text == "Play Game");
    REQUIRE(loaded.Widgets[1].Value == Catch::Approx(0.72f));
    REQUIRE(loaded.RemoveWidget(loaded.Widgets[0].Id));
    REQUIRE(loaded.Widgets.size() == 1);
}

TEST_CASE("ExportGameBundle packages runtime resources and writes manifest separately from build")
{
    const TempExportRoot root{"export_bundle"};
    const auto projectDir = root.Path / "Game";
    const auto exportDir = root.Path / "Dist";
    std::filesystem::create_directories(projectDir);

    Mofai::ProjectManager pm;
    std::string error;
    REQUIRE(pm.CreateProject(projectDir, "ExportDemo", &error));
    REQUIRE(pm.GetActiveProject() != nullptr);

    // Create sample asset and a source file (which must be excluded from bundle).
    std::filesystem::create_directories(projectDir / "assets/textures");
    std::filesystem::create_directories(projectDir / "src");
    { std::ofstream f(projectDir / "assets/textures/sample.ppm"); f << "P6\n1 1\n255\nABC"; }
    { std::ofstream f(projectDir / "src/main.cpp"); f << "int main(){return 0;}"; }
    const auto fakeExe = projectDir / ".build/ExportDemo";
    std::filesystem::create_directories(fakeExe.parent_path());
    { std::ofstream f(fakeExe); f << "BIN"; }

    Mofai::ExportOptions opts;
    opts.OutputDirectory = exportDir;
    opts.BuiltExecutable = fakeExe;
    opts.Target = Mofai::ExportTargetPlatform::LinuxX64;
    opts.Configuration = "Release";
    opts.CleanOutputDirectory = true;

    const Mofai::ExportResult res = Mofai::ExportGameBundle(*pm.GetActiveProject(), opts);
    INFO(res.Error);
    REQUIRE(res.Success);
    REQUIRE(std::filesystem::is_regular_file(exportDir / "ExportDemo"));
    REQUIRE(std::filesystem::is_regular_file(exportDir / "export_manifest.json"));
    REQUIRE(std::filesystem::is_regular_file(exportDir / "assets/textures/sample.ppm"));
    REQUIRE_FALSE(std::filesystem::exists(exportDir / "src/main.cpp"));
    REQUIRE_FALSE(res.Warnings.empty()); // Warns when no startup scene is set

    // Missing executable fails explicitly.
    Mofai::ExportOptions badOpts = opts;
    badOpts.BuiltExecutable = root.Path / "missing_exe";
    const Mofai::ExportResult badRes = Mofai::ExportGameBundle(*pm.GetActiveProject(), badOpts);
    REQUIRE_FALSE(badRes.Success);
    REQUIRE_FALSE(badRes.Error.empty());
}
