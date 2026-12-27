#include <Editor/Editor.h>
#include <Editor/EditorCamera.h>
#include <Editor/ViewportController.h>
#include <Editor/ViewportPicking.h>
#include <Editor/ViewportRenderer.h>
#include <Audio/Audio.h>
#include <Renderer/Renderer.h>
#include <Runtime/RuntimeComponents.h>
#include <Scene/Scene.h>
#include <UI/UI.h>
#include <Window/Window.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <glad/gl.h>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_internal.h>

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace
{
    std::array<unsigned char, 4> ReadTargetPixel(
        const Mofai::RenderTargetView& view,
        int x,
        int y) noexcept
    {
        std::array<unsigned char, 4> pixel{};
        GLint previousFramebuffer = 0;
        GLint previousViewport[4]{};
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
        glGetIntegerv(GL_VIEWPORT, previousViewport);
        GLuint framebuffer = 0;
        glGenFramebuffers(1, &framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glFramebufferTexture2D(
            GL_FRAMEBUFFER,
            GL_COLOR_ATTACHMENT0,
            GL_TEXTURE_2D,
            static_cast<GLuint>(view.Texture),
            0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
            glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
        glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
        glDeleteFramebuffers(1, &framebuffer);
        return pixel;
    }

    bool MatricesDiffer(const Mofai::Math::Matrix4& a, const Mofai::Math::Matrix4& b) noexcept
    {
        for (int column = 0; column < 4; ++column)
            for (int row = 0; row < 4; ++row)
                if (std::abs(a[column][row] - b[column][row]) > 1e-5f)
                    return true;
        return false;
    }

    using Rgb = std::array<int, 3>;

    Rgb ToRgb(const std::array<unsigned char, 4>& pixel) noexcept
    {
        return {pixel[0], pixel[1], pixel[2]};
    }

    int RgbDistance(const Rgb& a, const Rgb& b) noexcept
    {
        const int dr = a[0] - b[0];
        const int dg = a[1] - b[1];
        const int db = a[2] - b[2];
        return dr * dr + dg * dg + db * db;
    }

    Rgb ExpectedRgb(const Mofai::RenderColor& color) noexcept
    {
        return {
            static_cast<int>(std::lround(color.R * 255.0f)),
            static_cast<int>(std::lround(color.G * 255.0f)),
            static_cast<int>(std::lround(color.B * 255.0f))
        };
    }

    std::array<unsigned char, 4> ReadScreenPixel(
        const Mofai::RenderTargetView& view,
        int screenX,
        int screenY) noexcept
    {
        const int x = std::clamp(screenX, 0, view.Width - 1);
        const int topY = std::clamp(screenY, 0, view.Height - 1);
        return ReadTargetPixel(view, x, view.Height - 1 - topY);
    }

    bool ProjectWorldToScreenPixel(
        const Mofai::Editor::EditorCamera& camera,
        const Mofai::Math::Vector3& world,
        const Mofai::RenderTargetView& view,
        int& screenX,
        int& screenY) noexcept
    {
        Mofai::Math::Vector2 screen{};
        if (!camera.WorldToScreen(world, screen))
            return false;
        if (screen.x < 0.0f || screen.x >= static_cast<float>(view.Width) ||
            screen.y < 0.0f || screen.y >= static_cast<float>(view.Height))
            return false;
        screenX = std::clamp(static_cast<int>(std::floor(screen.x)), 0, view.Width - 1);
        screenY = std::clamp(static_cast<int>(std::floor(screen.y)), 0, view.Height - 1);
        return true;
    }

    // Samples a small neighborhood around a projected world point and returns the pixel
    // that deviates most from the given background color (the anti-aliased line core).
    std::array<unsigned char, 4> ReadLinePixel(
        const Mofai::RenderTargetView& view,
        int centerX,
        int centerY,
        int radius,
        const Rgb& background)
    {
        std::array<unsigned char, 4> best{};
        int bestDistance = -1;
        for (int dy = -radius; dy <= radius; ++dy)
        {
            for (int dx = -radius; dx <= radius; ++dx)
            {
                const auto pixel = ReadScreenPixel(view, centerX + dx, centerY + dy);
                const int distance = RgbDistance(ToRgb(pixel), background);
                if (distance > bestDistance)
                {
                    bestDistance = distance;
                    best = pixel;
                }
            }
        }
        return best;
    }

    bool IsViewportGraphicsTestEnabled() noexcept
    {
        const char* display = std::getenv("DISPLAY");
        const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
        const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;
        return requireGraphics || (display && *display) || (waylandDisplay && *waylandDisplay);
    }
}

TEST_CASE("OpenGL device loads material assets, draws, and releases resource dependencies")
{
    const char* display = std::getenv("DISPLAY");
    const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;
    if (!requireGraphics && (!display || !*display) && (!waylandDisplay || !*waylandDisplay))
        SKIP("No desktop display is available for the OpenGL resource smoke test.");

    Mofai::Window window;
    std::string error;
    if (!window.Create(Mofai::WindowProperties{
        .Title = "Mofai Graphics Test",
        .Width = 128,
        .Height = 128,
        .Resizable = false,
        .OpenGL = true
    }, &error)) {
        if (requireGraphics)
            FAIL("Could not create the test window: " + error);
        SKIP("Could not open a usable desktop display: " + error);
    }

    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    Mofai::UI::ImGuiLayer ui;
    REQUIRE(ui.Initialize(window, {}, &error));
    REQUIRE(ui.IsInitialized());
    Mofai::Scene scene;
    const auto sceneEntity = scene.CreateEntity();
    REQUIRE(scene.GetRegistry().IsAlive(sceneEntity));
    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    const std::filesystem::path projectDir =
        std::filesystem::temp_directory_path() / "mofai_graphics_project_tests";
    std::error_code projectError;
    std::filesystem::remove_all(projectDir, projectError);
    std::filesystem::create_directories(projectDir, projectError);
    REQUIRE(editor.CreateProject(projectDir, "Graphics Smoke Project", &error));
    REQUIRE(editor.GetActiveProject() != nullptr);
    REQUIRE(editor.GetAssetRegistry() != nullptr);
    editor.ShowProjectHub(true);
    REQUIRE(editor.IsProjectHubVisible());
    REQUIRE(editor.GetProjectHub() != nullptr);
    editor.GetProjectHub()->SetCreateName("Graphics Hub Preview");
    {
        std::ofstream assetOut(projectDir / "assets/smoke.txt", std::ios::binary);
        assetOut << "smoke";
    }
    REQUIRE(editor.GetAssetRegistry()->Scan(&error));
    REQUIRE(editor.GetAssetRegistry()->Save(&error));
    REQUIRE(editor.SetPanelVisible("Viewport", false));
    REQUIRE(editor.SetPanelVisible("Viewport", true));
    REQUIRE_FALSE(editor.SetPanelVisible("Unknown Panel", true));

    constexpr Mofai::RenderColor white{1.0f, 1.0f, 1.0f, 1.0f};
    constexpr std::array<Mofai::RenderVertex, 3> vertices = {{
        {{-0.7f, -0.7f, 0.0f}, white, {0.0f, 0.0f}},
        {{ 0.7f, -0.7f, 0.0f}, white, {1.0f, 0.0f}},
        {{ 0.0f,  0.7f, 0.0f}, white, {0.5f, 1.0f}}
    }};
    constexpr std::array<std::uint32_t, 3> indices{0, 1, 2};
    Mofai::MeshHandle mesh;
    REQUIRE(renderer.CreateMesh(vertices, indices, mesh, &error));

    const std::filesystem::path assets{MF_TEST_ASSET_DIR};
    Mofai::MaterialHandle fileMaterial;
    REQUIRE(renderer.CreateMaterialFromFile(assets / "materials/checker.artmat", fileMaterial, &error));

    Mofai::ShaderHandle shader;
    REQUIRE(renderer.CreateShaderFromFiles(
        assets / "shaders/mesh.vert", assets / "shaders/mesh.frag", shader, &error));
    Mofai::TextureHandle texture;
    REQUIRE(renderer.CreateTextureFromFile(assets / "textures/checker.ppm", texture, &error));
    Mofai::MaterialHandle sharedMaterial;
    REQUIRE(renderer.CreateMaterial(
        Mofai::MaterialDescription{shader, white, texture}, sharedMaterial, &error));

    REQUIRE_FALSE(renderer.DestroyShader(shader, &error));
    REQUIRE_FALSE(renderer.DestroyTexture(texture, &error));
    REQUIRE(renderer.BeginFrame({0.02f, 0.03f, 0.05f, 1.0f}));
    REQUIRE(renderer.DrawMesh(mesh, fileMaterial, Mofai::Math::Matrix4{1.0f},
        Mofai::Math::Matrix4{1.0f}, Mofai::Math::Matrix4{1.0f}));
    REQUIRE(renderer.DrawMesh(mesh, sharedMaterial, Mofai::Math::Matrix4{1.0f},
        Mofai::Math::Matrix4{1.0f}, Mofai::Math::Matrix4{1.0f}));
    REQUIRE(ui.BeginFrame());
    editor.PrepareFrame(ui);
    ImGui::Begin("UI smoke test");
    ImGui::TextUnformatted("Mofai UI is rendering through ImGui.");
    ImGui::End();
    editor.Render(ui);
    REQUIRE(ui.EndFrame());
    REQUIRE(renderer.EndFrame());
    editor.ShowProjectHub(false);

    // CodeEditorPanel multi-file, duplicate-open, save, unsaved-warning, and ImGui render verification
    const std::filesystem::path codeTestDir =
        std::filesystem::temp_directory_path() / "mofai_code_editor_tests";
    std::error_code fsError;
    std::filesystem::remove_all(codeTestDir, fsError);
    std::filesystem::create_directories(codeTestDir, fsError);

    const std::filesystem::path headerPath = codeTestDir / "Player.h";
    const std::filesystem::path sourcePath = codeTestDir / "Player.cpp";
    {
        std::ofstream hOut(headerPath, std::ios::binary);
        hOut << "#pragma once\nclass Player { public: void Move(float dt); };\n";
        std::ofstream cOut(sourcePath, std::ios::binary);
        cOut << "#include \"Player.h\"\nvoid Player::Move(float dt) {}\n";
    }

    auto& codeEditor = editor.GetOrCreateCodeEditorPanel();
    REQUIRE_FALSE(codeEditor.OpenSource(codeTestDir / "Missing.cpp"));
    REQUIRE_FALSE(codeEditor.OpenSource(assets / "materials/checker.artmat", &error));
    REQUIRE_FALSE(error.empty());

    REQUIRE(codeEditor.OpenSource(headerPath, &error));
    REQUIRE(error.empty());
    REQUIRE(codeEditor.OpenSource(sourcePath, &error));
    REQUIRE(codeEditor.GetOpenDocumentCount() == 2);

    // Re-opening an already open file must activate it rather than creating a duplicate.
    REQUIRE(codeEditor.OpenSource(headerPath, &error));
    REQUIRE(codeEditor.GetOpenDocumentCount() == 2);
    REQUIRE(codeEditor.GetActivePath() == std::filesystem::weakly_canonical(headerPath));

    auto* doc = codeEditor.GetDocument(headerPath);
    REQUIRE(doc != nullptr);
    const std::string updatedHeader = "#pragma once\nclass Player {\npublic:\n    void Move(float dt);\n};\n";
    doc->EditBuffer.assign(updatedHeader.begin(), updatedHeader.end());
    doc->EditBuffer.push_back('\0');
    doc->EditBuffer.resize(4096, '\0');

    // Render with active open code editor windows (including dockable C++ syntax view)
    REQUIRE(renderer.BeginFrame({0.02f, 0.03f, 0.05f, 1.0f}));
    REQUIRE(ui.BeginFrame());
    editor.PrepareFrame(ui);
    editor.Render(ui);
    REQUIRE(ui.EndFrame());
    REQUIRE(renderer.EndFrame());

    REQUIRE(doc->Unsaved);
    REQUIRE_FALSE(codeEditor.CloseDocument(headerPath, false, &error));
    REQUIRE_FALSE(error.empty());
    REQUIRE(codeEditor.GetOpenDocumentCount() == 2);

    REQUIRE(codeEditor.SaveDocument(headerPath, &error));
    REQUIRE_FALSE(doc->Unsaved);
    {
        std::ifstream verifyStream(headerPath, std::ios::binary);
        std::string diskContents((std::istreambuf_iterator<char>(verifyStream)), std::istreambuf_iterator<char>());
        REQUIRE(diskContents == updatedHeader);
    }

    REQUIRE(codeEditor.OpenAtLocation(sourcePath, 2, 6, &error));
    auto* cppDoc = codeEditor.GetDocument(sourcePath);
    REQUIRE(cppDoc != nullptr);
    REQUIRE(cppDoc->PendingGotoLine == 2);
    REQUIRE(cppDoc->PendingGotoColumn == 6);

    REQUIRE(codeEditor.CloseDocument(headerPath, false, &error));
    REQUIRE(codeEditor.CloseDocument(sourcePath, true, &error));
    REQUIRE(codeEditor.GetOpenDocumentCount() == 0);
    std::filesystem::remove_all(codeTestDir, fsError);
    std::filesystem::remove_all(projectDir, fsError);

    renderer.DestroyMaterial(fileMaterial);
    renderer.DestroyMaterial(sharedMaterial);
    REQUIRE(renderer.DestroyShader(shader, &error));
    REQUIRE(renderer.DestroyTexture(texture, &error));
    renderer.DestroyMesh(mesh);
    ui.Shutdown();
    REQUIRE_FALSE(ui.IsInitialized());
}

TEST_CASE("Renderer draw state restores GL state and mesh bounds are authoritative")
{
    const char* display = std::getenv("DISPLAY");
    const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;
    if (!requireGraphics && (!display || !*display) && (!waylandDisplay || !*waylandDisplay))
        SKIP("No desktop display is available for the draw state graphics test.");

    Mofai::Window window;
    std::string error;
    if (!window.Create(Mofai::WindowProperties{
        .Title = "Mofai Draw State Test",
        .Width = 64,
        .Height = 64,
        .Resizable = false,
        .OpenGL = true
    }, &error)) {
        if (requireGraphics)
            FAIL("Could not create the draw state test window: " + error);
        SKIP("Could not open a usable desktop display: " + error);
    }

    {
        Mofai::Renderer uninitialized;
        Mofai::MeshBounds untouched{{7.0f, 8.0f, 9.0f}, {10.0f, 11.0f, 12.0f}};
        REQUIRE_FALSE(uninitialized.GetMeshBounds(Mofai::MeshHandle{}, untouched));
        REQUIRE(untouched.Min.x == 7.0f);
        REQUIRE(untouched.Min.y == 8.0f);
        REQUIRE(untouched.Min.z == 9.0f);
        REQUIRE(untouched.Max.x == 10.0f);
        REQUIRE(untouched.Max.y == 11.0f);
        REQUIRE(untouched.Max.z == 12.0f);
    }

    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    constexpr Mofai::RenderColor white{1.0f, 1.0f, 1.0f, 1.0f};

    constexpr std::array<Mofai::RenderVertex, 4> boundsVertices = {{
        {{-2.5f, 1.0f, 0.25f}, white, {0.0f, 0.0f}},
        {{ 3.0f, -4.0f, 2.0f}, white, {0.0f, 0.0f}},
        {{ 0.5f, 2.5f, -1.5f}, white, {0.0f, 0.0f}},
        {{ 1.25f, -0.5f, 0.75f}, white, {0.0f, 0.0f}}
    }};
    constexpr std::array<std::uint32_t, 6> boundsIndices{0, 1, 2, 0, 2, 3};
    Mofai::MeshHandle boundsMesh;
    REQUIRE(renderer.CreateMesh(boundsVertices, boundsIndices, boundsMesh, &error));
    Mofai::MeshBounds bounds;
    REQUIRE(renderer.GetMeshBounds(boundsMesh, bounds));
    REQUIRE(bounds.Min.x == Catch::Approx(-2.5f));
    REQUIRE(bounds.Min.y == Catch::Approx(-4.0f));
    REQUIRE(bounds.Min.z == Catch::Approx(-1.5f));
    REQUIRE(bounds.Max.x == Catch::Approx(3.0f));
    REQUIRE(bounds.Max.y == Catch::Approx(2.5f));
    REQUIRE(bounds.Max.z == Catch::Approx(2.0f));

    Mofai::MeshBounds untouched{{9.0f, 9.0f, 9.0f}, {10.0f, 10.0f, 10.0f}};
    REQUIRE_FALSE(renderer.GetMeshBounds(Mofai::MeshHandle{}, untouched));
    REQUIRE(untouched.Min.x == 9.0f);
    REQUIRE(untouched.Min.y == 9.0f);
    REQUIRE(untouched.Min.z == 9.0f);
    REQUIRE(untouched.Max.x == 10.0f);
    REQUIRE(untouched.Max.y == 10.0f);
    REQUIRE(untouched.Max.z == 10.0f);

    renderer.DestroyMesh(boundsMesh);
    Mofai::MeshBounds stale{{9.0f, 9.0f, 9.0f}, {10.0f, 10.0f, 10.0f}};
    REQUIRE_FALSE(renderer.GetMeshBounds(boundsMesh, stale));
    REQUIRE(stale.Min.x == 9.0f);
    REQUIRE(stale.Min.y == 9.0f);
    REQUIRE(stale.Min.z == 9.0f);
    REQUIRE(stale.Max.x == 10.0f);
    REQUIRE(stale.Max.y == 10.0f);
    REQUIRE(stale.Max.z == 10.0f);

    constexpr std::array<Mofai::RenderVertex, 3> screenVertices = {{
        {{-1.0f, -1.0f, 0.0f}, white, {0.0f, 0.0f}},
        {{ 3.0f, -1.0f, 0.0f}, white, {2.0f, 0.0f}},
        {{-1.0f,  3.0f, 0.0f}, white, {0.0f, 2.0f}}
    }};
    constexpr std::array<std::uint32_t, 3> screenIndices{0, 1, 2};
    Mofai::MeshHandle screenMesh;
    REQUIRE(renderer.CreateMesh(screenVertices, screenIndices, screenMesh, &error));

    const std::filesystem::path assets{MF_TEST_ASSET_DIR};
    Mofai::ShaderHandle shader;
    REQUIRE(renderer.CreateShaderFromFiles(assets / "shaders/mesh.vert", assets / "shaders/mesh.frag", shader, &error));
    Mofai::MaterialHandle redMaterial;
    REQUIRE(renderer.CreateMaterial(
        Mofai::MaterialDescription{shader, Mofai::RenderColor{1.0f, 0.0f, 0.0f, 1.0f}, {}},
        redMaterial, &error));
    Mofai::MaterialHandle greenMaterial;
    REQUIRE(renderer.CreateMaterial(
        Mofai::MaterialDescription{shader, Mofai::RenderColor{0.0f, 1.0f, 0.0f, 1.0f}, {}},
        greenMaterial, &error));

    Mofai::RenderTargetHandle target;
    REQUIRE(renderer.CreateRenderTarget(16, 16, target, &error));
    const Mofai::Math::Matrix4 identity{1.0f};
    const auto nearModel = glm::translate(identity, Mofai::Math::Vector3{0.0f, 0.0f, -0.5f});
    const auto farModel = glm::translate(identity, Mofai::Math::Vector3{0.0f, 0.0f, 0.5f});
    const Mofai::DrawState customState{
        .DepthTest = false,
        .DepthWrite = false,
        .Blend = true,
        .CullBackFace = true,
        .PolygonOffset = true,
        .PolygonOffsetFactor = -1.0f,
        .PolygonOffsetUnits = -1.0f
    };

    REQUIRE(renderer.BeginRenderTarget(target, {0.0f, 0.0f, 1.0f, 1.0f}));
    REQUIRE(renderer.DrawMesh(screenMesh, redMaterial, identity, identity, identity));
    REQUIRE(renderer.DrawMesh(screenMesh, redMaterial, identity, identity, identity, customState));

    REQUIRE(glIsEnabled(GL_DEPTH_TEST) == GL_TRUE);
    GLboolean depthWrite = GL_FALSE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWrite);
    REQUIRE(depthWrite == GL_TRUE);
    REQUIRE(glIsEnabled(GL_BLEND) == GL_FALSE);
    REQUIRE(glIsEnabled(GL_CULL_FACE) == GL_FALSE);
    REQUIRE(glIsEnabled(GL_POLYGON_OFFSET_FILL) == GL_FALSE);
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(renderer.EndRenderTarget());

    REQUIRE(renderer.BeginRenderTarget(target, {0.0f, 0.0f, 1.0f, 1.0f}));
    REQUIRE(renderer.DrawMesh(screenMesh, redMaterial, nearModel, identity, identity));
    REQUIRE(renderer.DrawMesh(screenMesh, greenMaterial, farModel, identity, identity));
    std::array<unsigned char, 4> pixel{};
    glReadPixels(8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(pixel[0] > 250);
    REQUIRE(pixel[1] < 5);
    REQUIRE(pixel[2] < 5);
    REQUIRE(pixel[3] > 250);
    REQUIRE(renderer.EndRenderTarget());

    renderer.DestroyRenderTarget(target);
    renderer.DestroyMaterial(redMaterial);
    renderer.DestroyMaterial(greenMaterial);
    REQUIRE(renderer.DestroyShader(shader, &error));
    renderer.DestroyMesh(screenMesh);
    renderer.Destroy();
}

TEST_CASE("Renderer::DrawScene draws visible meshes with world hierarchy and skips hidden or invalid entries")
{
    const char* display = std::getenv("DISPLAY");
    const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;
    if (!requireGraphics && (!display || !*display) && (!waylandDisplay || !*waylandDisplay))
        SKIP("No desktop display is available for the scene draw graphics test.");

    Mofai::Window window;
    std::string error;
    if (!window.Create(Mofai::WindowProperties{
        .Title = "Mofai Scene Draw Test",
        .Width = 64,
        .Height = 64,
        .Resizable = false,
        .OpenGL = true
    }, &error)) {
        if (requireGraphics)
            FAIL("Could not create the scene draw test window: " + error);
        SKIP("Could not open a usable display: " + error);
    }

    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    constexpr Mofai::RenderColor white{1.0f, 1.0f, 1.0f, 1.0f};

    constexpr std::array<Mofai::RenderVertex, 4> quadVertices = {{
        {{-0.1f, -0.1f, 0.0f}, white, {0.0f, 0.0f}},
        {{ 0.1f, -0.1f, 0.0f}, white, {1.0f, 0.0f}},
        {{ 0.1f,  0.1f, 0.0f}, white, {1.0f, 1.0f}},
        {{-0.1f,  0.1f, 0.0f}, white, {0.0f, 1.0f}}
    }};
    constexpr std::array<std::uint32_t, 6> quadIndices{0, 1, 2, 0, 2, 3};
    Mofai::MeshHandle mesh;
    REQUIRE(renderer.CreateMesh(quadVertices, quadIndices, mesh, &error));

    const std::filesystem::path assets{MF_TEST_ASSET_DIR};
    Mofai::ShaderHandle shader;
    REQUIRE(renderer.CreateShaderFromFiles(
        assets / "shaders/mesh.vert", assets / "shaders/mesh.frag", shader, &error));
    Mofai::MaterialHandle redMaterial;
    REQUIRE(renderer.CreateMaterial(
        Mofai::MaterialDescription{shader, Mofai::RenderColor{1.0f, 0.0f, 0.0f, 1.0f}, {}},
        redMaterial, &error));
    Mofai::MaterialHandle greenMaterial;
    REQUIRE(renderer.CreateMaterial(
        Mofai::MaterialDescription{shader, Mofai::RenderColor{0.0f, 1.0f, 0.0f, 1.0f}, {}},
        greenMaterial, &error));

    Mofai::RenderTargetHandle target;
    REQUIRE(renderer.CreateRenderTarget(64, 64, target, &error));

    Mofai::Scene scene;
    const auto parent = scene.CreateEntity();
    scene.GetRegistry().Get<Mofai::Transform>(parent).Position = {0.5f, 0.0f, 0.0f};
    const auto child = scene.CreateEntity();
    scene.GetRegistry().Get<Mofai::Transform>(child).Position = {0.0f, 0.5f, 0.0f};
    auto& childRenderer = scene.GetRegistry().Emplace<Mofai::MeshRenderer>(child);
    childRenderer.Mesh = mesh;
    childRenderer.Material = redMaterial;
    REQUIRE(scene.SetParent(child, parent));

    const auto hidden = scene.CreateEntity();
    auto& hiddenRenderer = scene.GetRegistry().Emplace<Mofai::MeshRenderer>(hidden);
    hiddenRenderer.Mesh = mesh;
    hiddenRenderer.Material = greenMaterial;
    hiddenRenderer.Visible = false;

    const auto invalidMesh = scene.CreateEntity();
    auto& invalidMeshRenderer = scene.GetRegistry().Emplace<Mofai::MeshRenderer>(invalidMesh);
    invalidMeshRenderer.Mesh = Mofai::MeshHandle{999999};
    invalidMeshRenderer.Material = redMaterial;

    const auto invalidMaterial = scene.CreateEntity();
    auto& invalidMaterialRenderer = scene.GetRegistry().Emplace<Mofai::MeshRenderer>(invalidMaterial);
    invalidMaterialRenderer.Mesh = mesh;
    invalidMaterialRenderer.Material = Mofai::MaterialHandle{999999};

    const Mofai::Math::Matrix4 identity{1.0f};
    REQUIRE(renderer.BeginRenderTarget(target, {0.0f, 0.0f, 1.0f, 1.0f}));
    REQUIRE(renderer.DrawScene(scene, identity, identity) == 1);

    const auto readPixel = [](int x, int y) {
        std::array<unsigned char, 4> pixel{};
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };
    const auto isRed = [](const std::array<unsigned char, 4>& pixel) {
        return pixel[0] > 250 && pixel[1] < 5 && pixel[2] < 5 && pixel[3] > 250;
    };
    const auto isBlue = [](const std::array<unsigned char, 4>& pixel) {
        return pixel[0] < 5 && pixel[1] < 5 && pixel[2] > 250 && pixel[3] > 250;
    };

    REQUIRE(isRed(readPixel(48, 48)));
    REQUIRE(isBlue(readPixel(32, 32)));
    REQUIRE(isBlue(readPixel(32, 48)));
    REQUIRE(isBlue(readPixel(48, 32)));
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(renderer.EndRenderTarget());

    renderer.DestroyRenderTarget(target);
    renderer.DestroyMaterial(redMaterial);
    renderer.DestroyMaterial(greenMaterial);
    REQUIRE(renderer.DestroyShader(shader, &error));
    renderer.DestroyMesh(mesh);
    renderer.Destroy();
}

TEST_CASE("Editor viewport renders the scene with same-frame camera input and resized targets")
{
    const char* display = std::getenv("DISPLAY");
    const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;
    if (!requireGraphics && (!display || !*display) && (!waylandDisplay || !*waylandDisplay))
        SKIP("No desktop display is available for the viewport render graphics test.");

    Mofai::Window window;
    std::string error;
    if (!window.Create(Mofai::WindowProperties{
        .Title = "Mofai Viewport Render Test",
        .Width = 800,
        .Height = 600,
        .Resizable = true,
        .OpenGL = true
    }, &error)) {
        if (requireGraphics)
            FAIL("Could not create the viewport render test window: " + error);
        SKIP("Could not open a usable display: " + error);
    }

    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    Mofai::UI::ImGuiLayer ui;
    REQUIRE(ui.Initialize(window, {}, &error));

    Mofai::Scene scene;
    constexpr Mofai::RenderColor white{1.0f, 1.0f, 1.0f, 1.0f};
    constexpr std::array<Mofai::RenderVertex, 4> vertices = {{
        {{-0.7f, -0.7f, 0.0f}, white, {0.0f, 0.0f}},
        {{ 0.7f, -0.7f, 0.0f}, white, {1.0f, 0.0f}},
        {{ 0.7f,  0.7f, 0.0f}, white, {1.0f, 1.0f}},
        {{-0.7f,  0.7f, 0.0f}, white, {0.0f, 1.0f}}
    }};
    constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    Mofai::MeshHandle mesh;
    REQUIRE(renderer.CreateMesh(vertices, indices, mesh, &error));
    const std::filesystem::path assets{MF_TEST_ASSET_DIR};
    Mofai::ShaderHandle shader;
    REQUIRE(renderer.CreateShaderFromFiles(
        assets / "shaders/mesh.vert", assets / "shaders/mesh.frag", shader, &error));
    Mofai::MaterialHandle redMaterial;
    REQUIRE(renderer.CreateMaterial(
        Mofai::MaterialDescription{shader, Mofai::RenderColor{1.0f, 0.0f, 0.0f, 1.0f}, {}},
        redMaterial, &error));
    const auto entity = scene.CreateEntity();
    auto& meshRenderer = scene.GetRegistry().Emplace<Mofai::MeshRenderer>(entity);
    meshRenderer.Mesh = mesh;
    meshRenderer.Material = redMaterial;

    Mofai::Editor::Editor editor;
    editor.SetActiveScene(&scene);
    REQUIRE(editor.SetPanelVisible("Game", false));
    REQUIRE(editor.InitializeViewportRenderer(renderer, &error));
    constexpr Mofai::RenderColor clearColor{0.035f, 0.055f, 0.09f, 1.0f};

    Mofai::RenderTargetHandle viewportTarget;
    Mofai::RenderTargetView viewportView;

    auto EnsureTarget = [&]() {
        const auto size = editor.GetViewportRenderSize();
        if (size.first <= 0 || size.second <= 0)
        {
            viewportView = {};
            return false;
        }
        if (!viewportTarget)
        {
            REQUIRE(renderer.CreateRenderTarget(size.first, size.second, viewportTarget, &error));
        }
        else
        {
            Mofai::RenderTargetView current;
            REQUIRE(renderer.GetRenderTargetView(viewportTarget, current));
            if (current.Width != size.first || current.Height != size.second)
                REQUIRE(renderer.ResizeRenderTarget(viewportTarget, size.first, size.second, &error));
        }
        REQUIRE(renderer.GetRenderTargetView(viewportTarget, viewportView));
        return static_cast<bool>(viewportView);
    };

    auto FullFrame = [&](float deltaSeconds) {
        REQUIRE(ui.BeginFrame());
        REQUIRE(renderer.BeginFrame(clearColor));
        editor.PrepareFrame(ui);
        EnsureTarget();
        editor.Render(ui, viewportView, {}, deltaSeconds);
        REQUIRE(editor.RenderViewport(renderer, viewportTarget, &error));
        REQUIRE(glGetError() == GL_NO_ERROR);
        REQUIRE(ui.EndFrame());
        REQUIRE(renderer.EndFrame());
    };

    for (int warmup = 0; warmup < 3; ++warmup)
        FullFrame(1.0f / 60.0f);

    REQUIRE(viewportView);
    REQUIRE(editor.GetViewportPanel().GetImageSize().Width > 0.0f);
    REQUIRE(editor.GetViewportPanel().GetImageSize().Height > 0.0f);
    {
        const auto pixel = ReadTargetPixel(
            viewportView,
            viewportView.Width / 2,
            viewportView.Height / 2);
        REQUIRE(pixel[0] > 200);
        REQUIRE(pixel[1] < 50);
        REQUIRE(pixel[2] < 50);
    }

    const auto imagePosition = editor.GetViewportPanel().GetImageScreenPosition();
    const auto imageSize = editor.GetViewportPanel().GetImageSize();
    const ImVec2 viewportCenter{
        imagePosition.x + imageSize.Width * 0.5f,
        imagePosition.y + imageSize.Height * 0.5f
    };
    ImGuiIO& io = ImGui::GetIO();

    // A click selects the rendered mesh through its authoritative GPU bounds.
    const auto candidates = Mofai::Editor::BuildViewportPickCandidates(scene, renderer);
    REQUIRE(candidates.size() == 1);
    REQUIRE(candidates[0].EntityId == entity);
    io.AddMousePosEvent(viewportCenter.x, viewportCenter.y);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    FullFrame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportPanel().IsImageActive());
    REQUIRE(editor.GetViewportPanel().GetLastInput().Left.Pressed);
    REQUIRE(editor.GetViewportPanel().GetLastInput().Hovered);
    REQUIRE(editor.GetViewportController().IsPicking());
    REQUIRE_FALSE(editor.IsViewportInteracting());

    io.AddMousePosEvent(viewportCenter.x, viewportCenter.y);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    FullFrame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportPanel().IsImageFocused());
    REQUIRE(editor.GetViewportPanel().IsImageHovered());
    REQUIRE_FALSE(editor.GetViewportPanel().IsImageActive());
    REQUIRE_FALSE(editor.IsViewportInteracting());
    REQUIRE(editor.GetSelection() == entity);

    const ImVec2 emptyPoint{
        imagePosition.x + imageSize.Width * 0.05f,
        imagePosition.y + imageSize.Height * 0.05f
    };
    io.AddMousePosEvent(emptyPoint.x, emptyPoint.y);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    FullFrame(1.0f / 60.0f);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    FullFrame(1.0f / 60.0f);
    REQUIRE_FALSE(editor.GetSelection());
    REQUIRE(editor.SetSelection(entity));
    REQUIRE(glGetError() == GL_NO_ERROR);
    // Restore viewport focus and the pointer baseline after programmatic selection.
    io.AddMousePosEvent(viewportCenter.x, viewportCenter.y);
    FullFrame(1.0f / 60.0f);

    // A wheel event must be observable after Editor::Render and used by RenderViewport
    // in the very same frame.
    const float distanceBefore = editor.GetViewportCamera().GetDistance();
    const auto viewMatrixBefore = editor.GetViewportViewMatrix();
    io.AddMousePosEvent(viewportCenter.x, viewportCenter.y);
    io.AddMouseWheelEvent(0.0f, 1.0f);
    REQUIRE(ui.BeginFrame());
    REQUIRE(renderer.BeginFrame(clearColor));
    editor.PrepareFrame(ui);
    EnsureTarget();
    editor.Render(ui, viewportView, {}, 1.0f / 60.0f);
    REQUIRE(editor.GetViewportPanel().GetLastInput().WheelDelta == Catch::Approx(1.0f));
    REQUIRE(editor.GetViewportCamera().GetDistance() < distanceBefore);
    REQUIRE(MatricesDiffer(editor.GetViewportViewMatrix(), viewMatrixBefore));
    const auto viewMatrixAfterInput = editor.GetViewportViewMatrix();
    REQUIRE(editor.RenderViewport(renderer, viewportTarget, &error));
    REQUIRE(MatricesDiffer(editor.GetViewportViewMatrix(), viewMatrixBefore));
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(ui.EndFrame());
    REQUIRE(renderer.EndFrame());
    REQUIRE(editor.GetViewportViewMatrix() == viewMatrixAfterInput);
    {
        // Sample the scene away from the selected entity's gizmo.
        const auto pixel = ReadTargetPixel(
            viewportView,
            viewportView.Width / 2 + viewportView.Width / 12,
            viewportView.Height / 2 + viewportView.Height / 12);
        REQUIRE(pixel[0] > 200);
        REQUIRE(pixel[1] < 50);
        REQUIRE(pixel[2] < 50);
    }

    // Rescaling the window resizes the target, updates the fresh RenderTargetView,
    // and updates the editor camera aspect before rendering.
    const auto oldSize = editor.GetViewportRenderSize();
    const auto oldView = viewportView;
    REQUIRE(SDL_SetWindowSize(
        static_cast<SDL_Window*>(window.GetNativeHandle()), 960, 680));
    // Window resizing is asynchronous on some video drivers.
    (void)SDL_SyncWindow(static_cast<SDL_Window*>(window.GetNativeHandle()));
    SDL_PumpEvents();
    REQUIRE(ui.BeginFrame());
    REQUIRE(renderer.BeginFrame(clearColor));
    editor.PrepareFrame(ui);
    const auto newSize = editor.GetViewportRenderSize();
    REQUIRE((newSize.first != oldSize.first || newSize.second != oldSize.second));
    EnsureTarget();
    REQUIRE(viewportView.Width == newSize.first);
    REQUIRE(viewportView.Height == newSize.second);
    REQUIRE((viewportView.Width != oldView.Width || viewportView.Height != oldView.Height));
    editor.Render(ui, viewportView, {}, 1.0f / 60.0f);
    const auto resizedImage = editor.GetViewportPanel().GetImageSize();
    REQUIRE(editor.GetViewportCamera().GetAspectRatio() ==
        Catch::Approx(resizedImage.Width / resizedImage.Height).margin(1e-4f));
    REQUIRE(editor.RenderViewport(renderer, viewportTarget, &error));
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(ui.EndFrame());
    REQUIRE(renderer.EndFrame());
    {
        const auto pixel = ReadTargetPixel(
            viewportView,
            viewportView.Width / 2 + viewportView.Width / 12,
            viewportView.Height / 2 + viewportView.Height / 12);
        REQUIRE(pixel[0] > 200);
        REQUIRE(pixel[1] < 50);
        REQUIRE(pixel[2] < 50);
    }

    REQUIRE(scene.DestroyEntity(entity));
    FullFrame(1.0f / 60.0f);
    REQUIRE_FALSE(editor.GetSelection());
    editor.ShutdownViewportRenderer(renderer);
    if (viewportTarget)
        renderer.DestroyRenderTarget(viewportTarget);
    renderer.DestroyMaterial(redMaterial);
    REQUIRE(renderer.DestroyShader(shader, &error));
    renderer.DestroyMesh(mesh);
    ui.Shutdown();
    renderer.Destroy();
}

TEST_CASE("Editor viewport panel owns capture, cancels on focus loss or blockers, and consumes Escape")
{
    const char* display = std::getenv("DISPLAY");
    const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;
    if (!requireGraphics && (!display || !*display) && (!waylandDisplay || !*waylandDisplay))
        SKIP("No desktop display is available for the viewport input boundary graphics test.");

    Mofai::Window window;
    std::string error;
    if (!window.Create(Mofai::WindowProperties{
        .Title = "Mofai Viewport Input Test",
        .Width = 800,
        .Height = 600,
        .Resizable = false,
        .OpenGL = true
    }, &error)) {
        if (requireGraphics)
            FAIL("Could not create the viewport input test window: " + error);
        SKIP("Could not open a usable display: " + error);
    }

    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    Mofai::UI::ImGuiLayer ui;
    REQUIRE(ui.Initialize(window, {}, &error));
    ImGui::GetIO().ConfigInputTrickleEventQueue = false;
    Mofai::Editor::Editor editor;
    REQUIRE(editor.SetPanelVisible("Game", false));
    constexpr Mofai::RenderColor clearColor{0.035f, 0.055f, 0.09f, 1.0f};

    Mofai::RenderTargetHandle viewportTarget;
    Mofai::RenderTargetView viewportView;
    auto EnsureTarget = [&]() {
        const auto size = editor.GetViewportRenderSize();
        if (size.first <= 0 || size.second <= 0)
        {
            viewportView = {};
            return;
        }
        if (!viewportTarget)
            REQUIRE(renderer.CreateRenderTarget(size.first, size.second, viewportTarget, &error));
        else
        {
            Mofai::RenderTargetView current;
            REQUIRE(renderer.GetRenderTargetView(viewportTarget, current));
            if (current.Width != size.first || current.Height != size.second)
                REQUIRE(renderer.ResizeRenderTarget(viewportTarget, size.first, size.second, &error));
        }
        REQUIRE(renderer.GetRenderTargetView(viewportTarget, viewportView));
    };

    char inputTextBuffer[64] = "input";
    bool drawInputWindow = false;
    bool requestViewportWindowFocus = false;
    auto Frame = [&](float deltaSeconds) {
        REQUIRE(ui.BeginFrame());
        if (requestViewportWindowFocus)
        {
            ImGui::SetWindowFocus("Viewport");
            requestViewportWindowFocus = false;
        }
        REQUIRE(renderer.BeginFrame(clearColor));
        editor.PrepareFrame(ui);
        EnsureTarget();
        editor.Render(ui, viewportView, {}, deltaSeconds);
        if (drawInputWindow)
        {
            ImGui::SetNextWindowPos(ImVec2(5.0f, 70.0f), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(170.0f, 64.0f), ImGuiCond_Always);
            ImGui::Begin("Viewport Input Ownership Test");
            ImGui::InputText("##Field", inputTextBuffer, sizeof(inputTextBuffer));
            ImGui::End();
        }
        REQUIRE(ui.EndFrame());
        REQUIRE(renderer.EndFrame());
    };
    auto SetMouse = [](float x, float y) {
        ImGui::GetIO().AddMousePosEvent(x, y);
    };

    for (int warmup = 0; warmup < 3; ++warmup)
        Frame(1.0f / 60.0f);
    REQUIRE(viewportView);
    const auto imagePosition = editor.GetViewportPanel().GetImageScreenPosition();
    const auto imageSize = editor.GetViewportPanel().GetImageSize();
    REQUIRE(imageSize.Width > 0.0f);
    REQUIRE(imageSize.Height > 0.0f);
    const ImVec2 center{
        imagePosition.x + imageSize.Width * 0.5f,
        imagePosition.y + imageSize.Height * 0.5f
    };

    // Focus with a reserved left click, then verify hover ownership.
    SetMouse(center.x, center.y);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportPanel().IsImageActive());
    SetMouse(center.x, center.y);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportPanel().IsImageFocused());
    REQUIRE(editor.GetViewportPanel().IsImageHovered());
    REQUIRE_FALSE(editor.GetViewportPanel().IsImageActive());
    REQUIRE_FALSE(editor.IsViewportInteracting());

    // Right-drag capture continues outside the image and ends on release.
    SetMouse(center.x, center.y);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::CameraFly);
    REQUIRE(editor.GetViewportPanel().IsImageActive());
    const auto forwardBeforeDrag = editor.GetViewportCamera().GetForward();
    const auto positionBeforeDrag = editor.GetViewportCamera().GetPosition();

    SetMouse(center.x + 30.0f, center.y - 12.0f);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::CameraFly);
    REQUIRE(glm::distance(editor.GetViewportCamera().GetForward(), forwardBeforeDrag) > 0.01f);
    const auto forwardBeforeOutside = editor.GetViewportCamera().GetForward();
    const auto positionBeforeOutside = editor.GetViewportCamera().GetPosition();

    SetMouse(5.0f, 5.0f);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::CameraFly);
    REQUIRE(editor.GetViewportPanel().IsImageActive());
    REQUIRE_FALSE(editor.GetViewportPanel().IsImageHovered());
    REQUIRE_FALSE(editor.GetViewportController().IsHovered());
    REQUIRE(glm::distance(editor.GetViewportCamera().GetForward(), forwardBeforeOutside) > 0.01f);
    const auto forwardBeforeRelease = editor.GetViewportCamera().GetForward();
    const auto positionBeforeRelease = editor.GetViewportCamera().GetPosition();

    SetMouse(5.0f, 5.0f);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE_FALSE(editor.GetViewportController().IsHovered());
    REQUIRE_FALSE(editor.GetViewportController().IsButtonHeld(
        Mofai::Editor::ViewportMouseButton::Right));
    REQUIRE(glm::distance(editor.GetViewportCamera().GetForward(), forwardBeforeRelease) < 1e-5f);
    REQUIRE(glm::distance(editor.GetViewportCamera().GetPosition(), positionBeforeRelease) < 1e-5f);
    (void)positionBeforeDrag;

    // Focus loss cancels the gesture and clears ownership/held state.
    SetMouse(center.x, center.y);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportPanel().IsImageHovered());
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::CameraFly);
    const auto positionBeforeFocusLoss = editor.GetViewportCamera().GetPosition();
    const auto forwardBeforeFocusLoss = editor.GetViewportCamera().GetForward();
    ImGui::GetIO().AddFocusEvent(false);
    SetMouse(center.x + 20.0f, center.y);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE_FALSE(editor.GetViewportController().IsHovered());
    REQUIRE_FALSE(editor.GetViewportController().IsButtonHeld(
        Mofai::Editor::ViewportMouseButton::Right));
    REQUIRE_FALSE(editor.GetViewportPanel().IsImageHovered());
    REQUIRE_FALSE(editor.GetViewportPanel().IsImageActive());
    REQUIRE(glm::distance(editor.GetViewportCamera().GetPosition(), positionBeforeFocusLoss) < 1e-5f);
    REQUIRE(glm::distance(editor.GetViewportCamera().GetForward(), forwardBeforeFocusLoss) < 1e-5f);

    // Reactivation ignores stale pointer delta/wheel on its first frame, then resumes.
    ImGui::GetIO().AddFocusEvent(true);
    requestViewportWindowFocus = true;
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    SetMouse(center.x + 90.0f, center.y - 35.0f);
    ImGui::GetIO().AddMouseWheelEvent(0.0f, 2.0f);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE(editor.GetViewportPanel().IsImageHovered());
    REQUIRE(glm::distance(editor.GetViewportCamera().GetPosition(), positionBeforeFocusLoss) < 1e-5f);
    REQUIRE(glm::distance(editor.GetViewportCamera().GetForward(), forwardBeforeFocusLoss) < 1e-5f);
    REQUIRE(editor.GetViewportCamera().GetDistance() == Catch::Approx(3.5f).margin(1e-5f));

    SetMouse(center.x + 90.0f, center.y - 35.0f);
    ImGui::GetIO().AddMouseWheelEvent(0.0f, 1.0f);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportCamera().GetDistance() < 3.5f);

    // An active ImGui text input blocks hover, wheel, and camera button input.
    const auto viewBeforeInputBlock = editor.GetViewportViewMatrix();
    const float distanceBeforeInputBlock = editor.GetViewportCamera().GetDistance();
    drawInputWindow = true;
    SetMouse(80.0f, 106.0f);
    Frame(1.0f / 60.0f);
    SetMouse(80.0f, 106.0f);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    Frame(1.0f / 60.0f);
    SetMouse(80.0f, 106.0f);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    Frame(1.0f / 60.0f);
    REQUIRE(ImGui::GetIO().WantTextInput);
    SetMouse(center.x, center.y);
    ImGui::GetIO().AddMouseWheelEvent(0.0f, 2.0f);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE_FALSE(editor.GetViewportController().IsHovered());
    REQUIRE_FALSE(editor.GetViewportPanel().IsImageHovered());
    REQUIRE(editor.GetViewportPanel().GetLastInput().Valid);
    REQUIRE_FALSE(editor.GetViewportPanel().GetLastInput().Hovered);
    REQUIRE(editor.GetViewportPanel().GetLastInput().WheelDelta == Catch::Approx(0.0f));
    REQUIRE_FALSE(editor.GetViewportPanel().GetLastInput().Right.Down);
    REQUIRE_FALSE(editor.GetViewportPanel().GetLastInput().MoveForward.Down);
    REQUIRE(editor.GetViewportCamera().GetDistance() == Catch::Approx(distanceBeforeInputBlock));
    REQUIRE_FALSE(MatricesDiffer(editor.GetViewportViewMatrix(), viewBeforeInputBlock));

    // Deactivate the input widget, then focus the viewport again.
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
    SetMouse(center.x, center.y);
    Frame(1.0f / 60.0f);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    SetMouse(center.x, center.y);
    Frame(1.0f / 60.0f);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    drawInputWindow = false;
    SetMouse(center.x, center.y);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportPanel().IsImageFocused());
    REQUIRE(editor.GetViewportPanel().IsImageHovered());

    // Escape cancels an active camera gesture, preserves pose, and is consumed once.
    SetMouse(center.x, center.y);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::CameraFly);
    const auto positionBeforeEscape = editor.GetViewportCamera().GetPosition();
    const auto forwardBeforeEscape = editor.GetViewportCamera().GetForward();
    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
    SetMouse(center.x + 25.0f, center.y);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE(editor.WasViewportEscapeConsumed());
    REQUIRE_FALSE(editor.GetViewportController().IsButtonHeld(
        Mofai::Editor::ViewportMouseButton::Right));
    REQUIRE(glm::distance(editor.GetViewportCamera().GetPosition(), positionBeforeEscape) < 1e-5f);
    REQUIRE(glm::distance(editor.GetViewportCamera().GetForward(), forwardBeforeEscape) < 1e-5f);

    ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    SetMouse(center.x, center.y);
    Frame(1.0f / 60.0f);
    REQUIRE_FALSE(editor.WasViewportEscapeConsumed());

    // Hiding the viewport cancels an active gesture and consumes no input.
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    SetMouse(center.x, center.y);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::CameraFly);
    const auto positionBeforeHide = editor.GetViewportCamera().GetPosition();
    const auto forwardBeforeHide = editor.GetViewportCamera().GetForward();
    REQUIRE(editor.SetPanelVisible("Viewport", false));
    SetMouse(center.x + 60.0f, center.y);
    ImGui::GetIO().AddMouseWheelEvent(0.0f, 2.0f);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE_FALSE(editor.GetViewportController().IsHovered());
    REQUIRE_FALSE(editor.GetViewportController().IsButtonHeld(
        Mofai::Editor::ViewportMouseButton::Right));
    REQUIRE(editor.GetViewportPanel().GetImageSize().Width == 0.0f);
    REQUIRE(glm::distance(editor.GetViewportCamera().GetPosition(), positionBeforeHide) < 1e-5f);
    REQUIRE(glm::distance(editor.GetViewportCamera().GetForward(), forwardBeforeHide) < 1e-5f);
    ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_W, true);
    SetMouse(center.x, center.y);
    ImGui::GetIO().AddMouseWheelEvent(0.0f, 2.0f);
    Frame(1.0f / 60.0f);
    REQUIRE(editor.GetViewportController().GetInteractionState() ==
        Mofai::Editor::ViewportInteractionState::Idle);
    REQUIRE_FALSE(editor.GetViewportController().IsKeyHeld(
        Mofai::Editor::ViewportNavigationKey::Forward));
    REQUIRE(glm::distance(editor.GetViewportCamera().GetPosition(), positionBeforeHide) < 1e-5f);
    REQUIRE(glm::distance(editor.GetViewportCamera().GetForward(), forwardBeforeHide) < 1e-5f);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_W, false);
    REQUIRE(editor.SetPanelVisible("Viewport", true));
    Frame(1.0f / 60.0f);

    editor.ShutdownViewportRenderer(renderer);
    if (viewportTarget)
        renderer.DestroyRenderTarget(viewportTarget);
    ui.Shutdown();
    renderer.Destroy();
}

TEST_CASE("Editor viewport environment renders procedural sky gradient and below-horizon color")
{
    if (!IsViewportGraphicsTestEnabled())
        SKIP("No desktop display is available for the viewport environment sky test.");
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;

    Mofai::Window window;
    std::string error;
    if (!window.Create(Mofai::WindowProperties{
        .Title = "Mofai Viewport Sky Test",
        .Width = 64,
        .Height = 64,
        .Resizable = false,
        .OpenGL = true
    }, &error)) {
        if (requireGraphics)
            FAIL("Could not create the viewport sky test window: " + error);
        SKIP("Could not open a usable display: " + error);
    }

    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    constexpr int width = 480;
    constexpr int height = 360;
    Mofai::RenderTargetHandle target;
    REQUIRE(renderer.CreateRenderTarget(width, height, target, &error));
    Mofai::RenderTargetView view;
    REQUIRE(renderer.GetRenderTargetView(target, view));

    Mofai::Editor::ViewportController controller;
    auto& camera = controller.GetCamera();
    camera.SetViewportSize(static_cast<float>(width), static_cast<float>(height));
    camera.Reset();
    // High above the plane so ground-derived passes are outside their fade range and
    // the entire target shows the procedural sky above/below the horizon.
    camera.Focus(Mofai::Math::Vector3{0.0f, 500.0f, 0.0f}, 1.0f);

    Mofai::Editor::ViewportRenderer viewportRenderer;
    REQUIRE(viewportRenderer.Initialize(renderer, &error));
    REQUIRE(viewportRenderer.GetEnvironmentResourceHandles().IsComplete());
    REQUIRE(viewportRenderer.Render(renderer, target, nullptr, controller, &error));
    REQUIRE(glGetError() == GL_NO_ERROR);

    const auto top = ReadScreenPixel(view, width / 2, 2);
    const auto upperMiddle = ReadScreenPixel(view, width / 2, height / 4);
    const auto nearHorizon = ReadScreenPixel(view, width / 2, height / 2 - 12);
    const auto bottom = ReadScreenPixel(view, width / 2, height - 3);
    const auto clear = ExpectedRgb(Mofai::RenderColor{0.035f, 0.055f, 0.09f, 1.0f});
    const auto below = ExpectedRgb(viewportRenderer.GetEnvironmentSettings().SkyBelowHorizonColor);

    // Above-horizon sky follows the vertical zenith/horizon gradient.
    REQUIRE(top[2] > top[0] + 40);
    REQUIRE(RgbDistance(ToRgb(top), ToRgb(upperMiddle)) > 300);
    REQUIRE(RgbDistance(ToRgb(upperMiddle), ToRgb(nearHorizon)) > 300);
    REQUIRE(upperMiddle[0] > top[0] + 10);
    REQUIRE(nearHorizon[0] > upperMiddle[0] + 10);
    REQUIRE(nearHorizon[1] > upperMiddle[1] + 10);
    REQUIRE(nearHorizon[2] > upperMiddle[2] + 5);

    // Below the horizon the sky transitions to its distinct below-horizon color,
    // unlike the render-target clear color and unlike the zenith gradient.
    REQUIRE(RgbDistance(ToRgb(bottom), below) < 100);
    REQUIRE(RgbDistance(ToRgb(bottom), clear) > 200);
    REQUIRE(RgbDistance(ToRgb(bottom), ToRgb(top)) > 5000);
    REQUIRE(bottom[2] < nearHorizon[2]);

    viewportRenderer.Shutdown(renderer);
    REQUIRE(glGetError() == GL_NO_ERROR);
    renderer.DestroyRenderTarget(target);
    renderer.Destroy();
}

TEST_CASE("Editor viewport environment renders ground, grid, axes, fade, and scene occlusion")
{
    if (!IsViewportGraphicsTestEnabled())
        SKIP("No desktop display is available for the viewport environment grid test.");
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;

    Mofai::Window window;
    std::string error;
    if (!window.Create(Mofai::WindowProperties{
        .Title = "Mofai Viewport Grid Test",
        .Width = 64,
        .Height = 64,
        .Resizable = false,
        .OpenGL = true
    }, &error)) {
        if (requireGraphics)
            FAIL("Could not create the viewport grid test window: " + error);
        SKIP("Could not open a usable display: " + error);
    }

    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    constexpr int width = 480;
    constexpr int height = 360;
    Mofai::RenderTargetHandle target;
    REQUIRE(renderer.CreateRenderTarget(width, height, target, &error));
    Mofai::RenderTargetView view;
    REQUIRE(renderer.GetRenderTargetView(target, view));

    Mofai::Editor::ViewportEnvironmentSettings settings;
    settings.GroundColor = {0.16f, 0.28f, 0.20f, 1.0f};
    settings.GroundFadeStart = 30.0f;
    settings.GroundHalfExtent = 60.0f;
    settings.GridMinorColor = {0.60f, 0.65f, 0.55f, 0.45f};
    settings.GridMajorColor = {0.95f, 0.95f, 0.55f, 0.85f};
    settings.AxisXColor = {0.95f, 0.10f, 0.10f, 1.0f};
    settings.AxisZColor = {0.10f, 0.20f, 0.95f, 1.0f};
    settings.GridMinorSpacing = 1.0f;
    settings.GridMajorSpacing = 5.0f;
    settings.GridFadeStart = 10.0f;
    settings.GridFadeEnd = 22.0f;
    REQUIRE(settings.IsValid());

    Mofai::Editor::ViewportController controller;
    auto& camera = controller.GetCamera();
    camera.SetViewportSize(static_cast<float>(width), static_cast<float>(height));
    camera.Reset();
    camera.Focus(Mofai::Math::Vector3{0.0f, 0.0f, -3.0f}, 3.0f);
    camera.Orbit(0.0f, -0.65f);

    Mofai::Editor::ViewportRenderer viewportRenderer;
    REQUIRE(viewportRenderer.Initialize(renderer, settings, &error));
    REQUIRE(viewportRenderer.IsEnvironmentReady());
    const auto handlesBefore = viewportRenderer.GetEnvironmentResourceHandles();
    REQUIRE(handlesBefore.IsComplete());

    const GLboolean depthTestBefore = glIsEnabled(GL_DEPTH_TEST);
    GLboolean depthWriteBefore = GL_FALSE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWriteBefore);
    const GLboolean blendBefore = glIsEnabled(GL_BLEND);
    const GLboolean cullBefore = glIsEnabled(GL_CULL_FACE);
    const GLboolean polygonOffsetBefore = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    GLint blendSourceBefore = 0;
    GLint blendDestinationBefore = 0;
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSourceBefore);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDestinationBefore);

    REQUIRE(viewportRenderer.Render(renderer, target, nullptr, controller, &error));
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(viewportRenderer.GetEnvironmentResourceHandles() == handlesBefore);

    // Draw-state isolation: the grid pass disables depth writes and enables blending
    // only for its own draw; later default draws must see the original GL state.
    REQUIRE(glIsEnabled(GL_DEPTH_TEST) == depthTestBefore);
    GLboolean depthWriteAfter = GL_FALSE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthWriteAfter);
    REQUIRE(depthWriteAfter == depthWriteBefore);
    REQUIRE(glIsEnabled(GL_BLEND) == blendBefore);
    REQUIRE(glIsEnabled(GL_CULL_FACE) == cullBefore);
    REQUIRE(glIsEnabled(GL_POLYGON_OFFSET_FILL) == polygonOffsetBefore);
    GLint blendSourceAfter = 0;
    GLint blendDestinationAfter = 0;
    glGetIntegerv(GL_BLEND_SRC_RGB, &blendSourceAfter);
    glGetIntegerv(GL_BLEND_DST_RGB, &blendDestinationAfter);
    REQUIRE(blendSourceAfter == blendSourceBefore);
    REQUIRE(blendDestinationAfter == blendDestinationBefore);

    const auto ground = ExpectedRgb(settings.GroundColor);
    int screenX = 0;
    int screenY = 0;
    REQUIRE(ProjectWorldToScreenPixel(camera, {2.5f, 0.0f, -4.5f}, view, screenX, screenY));
    const auto groundPixel = ReadScreenPixel(view, screenX, screenY);
    REQUIRE(RgbDistance(ToRgb(groundPixel), ground) < 100);

    REQUIRE(ProjectWorldToScreenPixel(camera, {2.5f, 0.0f, -4.0f}, view, screenX, screenY));
    const auto minorPixel = ReadLinePixel(view, screenX, screenY, 2, ground);
    const int minorDeviation = RgbDistance(ToRgb(minorPixel), ground);
    REQUIRE(minorDeviation > 1500);

    REQUIRE(ProjectWorldToScreenPixel(camera, {2.5f, 0.0f, -5.0f}, view, screenX, screenY));
    const auto majorPixel = ReadLinePixel(view, screenX, screenY, 2, ground);
    const int majorDeviation = RgbDistance(ToRgb(majorPixel), ground);
    REQUIRE(majorDeviation > minorDeviation);
    REQUIRE(majorDeviation > 8000);
    REQUIRE(RgbDistance(ToRgb(majorPixel), ToRgb(minorPixel)) > 3000);

    // X axis at z = 0 and Z axis at x = 0 use their configured colors.
    REQUIRE(ProjectWorldToScreenPixel(camera, {-2.5f, 0.0f, 0.0f}, view, screenX, screenY));
    const auto axisXPixel = ReadLinePixel(view, screenX, screenY, 2, ground);
    REQUIRE(axisXPixel[0] > 170);
    REQUIRE(axisXPixel[0] > axisXPixel[1] + 100);
    REQUIRE(axisXPixel[0] > axisXPixel[2] + 100);
    REQUIRE(axisXPixel[1] < 90);
    REQUIRE(axisXPixel[2] < 90);

    REQUIRE(ProjectWorldToScreenPixel(camera, {0.0f, 0.0f, -2.5f}, view, screenX, screenY));
    const auto axisZPixel = ReadLinePixel(view, screenX, screenY, 2, ground);
    REQUIRE(axisZPixel[2] > 170);
    REQUIRE(axisZPixel[2] > axisZPixel[0] + 100);
    REQUIRE(axisZPixel[2] > axisZPixel[1] + 100);
    REQUIRE(axisZPixel[0] < 90);
    REQUIRE(axisZPixel[1] < 110);

    // A visible grid intersection before adding an occluding scene mesh.
    REQUIRE(ProjectWorldToScreenPixel(camera, {2.0f, 0.0f, -2.0f}, view, screenX, screenY));
    const auto intersectionPixel = ReadLinePixel(view, screenX, screenY, 2, ground);
    REQUIRE(RgbDistance(ToRgb(intersectionPixel), ground) > 1500);

    // Distant lines fade toward the ground/background color while near lines stay strong.
    REQUIRE(ProjectWorldToScreenPixel(camera, {2.5f, 0.0f, -12.5f}, view, screenX, screenY));
    const auto farBackground = ReadScreenPixel(view, screenX, screenY);
    REQUIRE(RgbDistance(ToRgb(farBackground), ground) < 100);
    REQUIRE(ProjectWorldToScreenPixel(camera, {2.5f, 0.0f, -12.0f}, view, screenX, screenY));
    const auto farPixel = ReadLinePixel(view, screenX, screenY, 2, ground);
    const int farDeviation = RgbDistance(ToRgb(farPixel), ground);
    REQUIRE(farDeviation > 100);
    REQUIRE(farDeviation < minorDeviation * 3 / 4);

    // Build a small red scene mesh above the grid intersection at (2, 0, -2).
    constexpr Mofai::RenderColor white{1.0f, 1.0f, 1.0f, 1.0f};
    constexpr std::array<Mofai::RenderVertex, 4> quadVertices = {{
        {{-0.8f, 0.0f, -0.8f}, white, {0.0f, 0.0f}},
        {{ 0.8f, 0.0f, -0.8f}, white, {1.0f, 0.0f}},
        {{ 0.8f, 0.0f,  0.8f}, white, {1.0f, 1.0f}},
        {{-0.8f, 0.0f,  0.8f}, white, {0.0f, 1.0f}}
    }};
    constexpr std::array<std::uint32_t, 6> quadIndices{0, 1, 2, 0, 2, 3};
    Mofai::MeshHandle quadMesh;
    REQUIRE(renderer.CreateMesh(quadVertices, quadIndices, quadMesh, &error));
    const std::filesystem::path assets{MF_TEST_ASSET_DIR};
    Mofai::ShaderHandle meshShader;
    REQUIRE(renderer.CreateShaderFromFiles(
        assets / "shaders/mesh.vert", assets / "shaders/mesh.frag", meshShader, &error));
    Mofai::MaterialHandle redMaterial;
    REQUIRE(renderer.CreateMaterial(
        Mofai::MaterialDescription{meshShader, Mofai::RenderColor{1.0f, 0.0f, 0.0f, 1.0f}, {}},
        redMaterial, &error));
    Mofai::Scene scene;
    const auto occluderEntity = scene.CreateEntity();
    scene.GetRegistry().Get<Mofai::Transform>(occluderEntity).Position = {2.0f, 0.25f, -2.0f};
    auto& meshRenderer = scene.GetRegistry().Emplace<Mofai::MeshRenderer>(occluderEntity);
    meshRenderer.Mesh = quadMesh;
    meshRenderer.Material = redMaterial;

    REQUIRE(viewportRenderer.Render(renderer, target, &scene, controller, &error));
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(ProjectWorldToScreenPixel(camera, {2.0f, 0.0f, -2.0f}, view, screenX, screenY));
    const auto occludedPixel = ReadScreenPixel(view, screenX, screenY);
    REQUIRE(occludedPixel[0] > 200);
    REQUIRE(occludedPixel[0] > occludedPixel[1] + 150);
    REQUIRE(occludedPixel[0] > occludedPixel[2] + 150);
    REQUIRE(occludedPixel[1] < 60);
    REQUIRE(occludedPixel[2] < 60);

    // Default scene drawing after the viewport passes still works on a fresh target.
    Mofai::RenderTargetHandle afterTarget;
    REQUIRE(renderer.CreateRenderTarget(width, height, afterTarget, &error));
    REQUIRE(renderer.BeginRenderTarget(afterTarget, {0.0f, 0.0f, 0.0f, 1.0f}));
    REQUIRE(renderer.DrawScene(scene, camera.GetViewMatrix(), camera.GetProjectionMatrix()) == 1);
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(renderer.EndRenderTarget());
    Mofai::RenderTargetView afterView;
    REQUIRE(renderer.GetRenderTargetView(afterTarget, afterView));
    REQUIRE(ProjectWorldToScreenPixel(camera, {2.0f, 0.0f, -2.0f}, afterView, screenX, screenY));
    const auto afterScenePixel = ReadScreenPixel(afterView, screenX, screenY);
    REQUIRE(afterScenePixel[0] > 200);
    REQUIRE(afterScenePixel[1] < 60);
    REQUIRE(afterScenePixel[2] < 60);
    renderer.DestroyRenderTarget(afterTarget);

    // Repeated frames reuse the same environment resources and raise no GL errors.
    for (int frame = 0; frame < 4; ++frame)
    {
        REQUIRE(viewportRenderer.Render(renderer, target, &scene, controller, &error));
        REQUIRE(glGetError() == GL_NO_ERROR);
        REQUIRE(viewportRenderer.GetEnvironmentResourceHandles() == handlesBefore);
    }

    // Resizing the target keeps the environment resources stable and still renders.
    constexpr int resizedWidth = 640;
    constexpr int resizedHeight = 400;
    REQUIRE(renderer.ResizeRenderTarget(target, resizedWidth, resizedHeight, &error));
    REQUIRE(renderer.GetRenderTargetView(target, view));
    camera.SetViewportSize(
        static_cast<float>(resizedWidth), static_cast<float>(resizedHeight));
    REQUIRE(viewportRenderer.Render(renderer, target, &scene, controller, &error));
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(viewportRenderer.GetEnvironmentResourceHandles() == handlesBefore);
    REQUIRE(ProjectWorldToScreenPixel(camera, {2.0f, 0.0f, -2.0f}, view, screenX, screenY));
    const auto resizedPixel = ReadScreenPixel(view, screenX, screenY);
    REQUIRE(resizedPixel[0] > 200);
    REQUIRE(resizedPixel[1] < 60);
    REQUIRE(resizedPixel[2] < 60);

    viewportRenderer.Shutdown(renderer);
    REQUIRE_FALSE(viewportRenderer.IsInitialized());
    REQUIRE(viewportRenderer.GetEnvironmentResourceHandles().Count() == 0);
    REQUIRE(glGetError() == GL_NO_ERROR);

    renderer.DestroyMaterial(redMaterial);
    REQUIRE(renderer.DestroyShader(meshShader, &error));
    renderer.DestroyMesh(quadMesh);
    renderer.DestroyRenderTarget(target);
    renderer.Destroy();
}

TEST_CASE("Editor viewport environment failure logs and leaves a safe fallback path")
{
    if (!IsViewportGraphicsTestEnabled())
        SKIP("No desktop display is available for the viewport environment failure test.");
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;

    Mofai::Window window;
    std::string error;
    if (!window.Create(Mofai::WindowProperties{
        .Title = "Mofai Viewport Failure Test",
        .Width = 64,
        .Height = 64,
        .Resizable = false,
        .OpenGL = true
    }, &error)) {
        if (requireGraphics)
            FAIL("Could not create the viewport failure test window: " + error);
        SKIP("Could not open a usable display: " + error);
    }

    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    constexpr int width = 64;
    constexpr int height = 64;
    Mofai::RenderTargetHandle target;
    REQUIRE(renderer.CreateRenderTarget(width, height, target, &error));
    Mofai::RenderTargetView view;
    REQUIRE(renderer.GetRenderTargetView(target, view));
    const auto clear = ExpectedRgb(Mofai::RenderColor{0.035f, 0.055f, 0.09f, 1.0f});

    // Editor-level invalid resource settings fail with a console message and keep
    // the viewport rendering the safe clear fallback until shutdown.
    Mofai::Editor::Editor editor;
    Mofai::Editor::ViewportEnvironmentSettings invalidSettings;
    invalidSettings.GridMinorSpacing = 0.0f;
    error.clear();
    REQUIRE_FALSE(editor.InitializeViewportRenderer(renderer, invalidSettings, &error));
    REQUIRE(editor.IsViewportRendererInitialized());
    REQUIRE_FALSE(error.empty());
    bool loggedFailure = false;
    for (const std::string& message : editor.GetConsoleMessages())
    {
        if (message.find("Viewport renderer initialization failed") != std::string::npos)
        {
            loggedFailure = true;
            break;
        }
    }
    REQUIRE(loggedFailure);
    REQUIRE(editor.RenderViewport(renderer, target, &error));
    REQUIRE(error.empty());
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(RgbDistance(ToRgb(ReadScreenPixel(view, width / 2, height / 2)), clear) < 100);
    editor.ShutdownViewportRenderer(renderer);
    REQUIRE(glGetError() == GL_NO_ERROR);

    // Direct shader-creation failure after the sky shader was created must unwind
    // partial resources, retain the clear fallback, and shutdown cleanly.
    Mofai::Editor::ViewportRenderer viewportRenderer;
    int shaderCreationCalls = 0;
    viewportRenderer.SetShaderCreationCallbackForTesting(
        [&](Mofai::Renderer& activeRenderer,
            std::string_view vertexSource,
            std::string_view fragmentSource,
            Mofai::ShaderHandle& shader,
            std::string* callbackError) {
            ++shaderCreationCalls;
            if (shaderCreationCalls == 2)
            {
                shader = {};
                if (callbackError)
                    *callbackError = "simulated shader initialization failure";
                return false;
            }
            return activeRenderer.CreateShader(
                vertexSource, fragmentSource, shader, callbackError);
        });
    error.clear();
    REQUIRE_FALSE(viewportRenderer.Initialize(renderer, &error));
    REQUIRE(shaderCreationCalls == 2);
    REQUIRE(error.find("simulated shader initialization failure") != std::string::npos);
    REQUIRE(viewportRenderer.IsInitialized());
    REQUIRE_FALSE(viewportRenderer.IsEnvironmentReady());
    REQUIRE(viewportRenderer.GetEnvironmentResourceHandles().Count() == 0);
    REQUIRE(glGetError() == GL_NO_ERROR);

    Mofai::Editor::ViewportController controller;
    controller.GetCamera().SetViewportSize(
        static_cast<float>(width), static_cast<float>(height));
    REQUIRE(viewportRenderer.Render(renderer, target, nullptr, controller, &error));
    REQUIRE(glGetError() == GL_NO_ERROR);
    REQUIRE(RgbDistance(ToRgb(ReadScreenPixel(view, width / 2, height / 2)), clear) < 100);

    constexpr Mofai::RenderColor white{1.0f, 1.0f, 1.0f, 1.0f};
    constexpr std::array<Mofai::RenderVertex, 4> vertices = {{
        {{-0.8f, -0.8f, 0.0f}, white, {0.0f, 0.0f}},
        {{ 0.8f, -0.8f, 0.0f}, white, {1.0f, 0.0f}},
        {{ 0.8f,  0.8f, 0.0f}, white, {1.0f, 1.0f}},
        {{-0.8f,  0.8f, 0.0f}, white, {0.0f, 1.0f}}
    }};
    constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    Mofai::MeshHandle mesh;
    REQUIRE(renderer.CreateMesh(vertices, indices, mesh, &error));
    const std::filesystem::path assets{MF_TEST_ASSET_DIR};
    Mofai::ShaderHandle shader;
    REQUIRE(renderer.CreateShaderFromFiles(
        assets / "shaders/mesh.vert", assets / "shaders/mesh.frag", shader, &error));
    Mofai::MaterialHandle material;
    REQUIRE(renderer.CreateMaterial(
        Mofai::MaterialDescription{shader, Mofai::RenderColor{0.0f, 1.0f, 0.0f, 1.0f}, {}},
        material, &error));
    Mofai::Scene scene;
    const auto entity = scene.CreateEntity();
    auto& meshRenderer = scene.GetRegistry().Emplace<Mofai::MeshRenderer>(entity);
    meshRenderer.Mesh = mesh;
    meshRenderer.Material = material;

    REQUIRE(viewportRenderer.Render(renderer, target, &scene, controller, &error));
    REQUIRE(glGetError() == GL_NO_ERROR);
    const auto fallbackScenePixel = ReadScreenPixel(view, width / 2, height / 2);
    REQUIRE(fallbackScenePixel[1] > 200);
    REQUIRE(fallbackScenePixel[0] < 60);
    REQUIRE(fallbackScenePixel[2] < 60);

    viewportRenderer.Shutdown(renderer);
    REQUIRE_FALSE(viewportRenderer.IsInitialized());
    REQUIRE(viewportRenderer.GetEnvironmentResourceHandles().Count() == 0);
    REQUIRE(glGetError() == GL_NO_ERROR);

    renderer.DestroyMaterial(material);
    REQUIRE(renderer.DestroyShader(shader, &error));
    renderer.DestroyMesh(mesh);
    renderer.DestroyRenderTarget(target);
    renderer.Destroy();
}

TEST_CASE("Game panel displays its own target independently of the editor viewport")
{
    const bool requireGraphics = std::getenv("MF_REQUIRE_GRAPHICS_TEST") != nullptr;
    if (!requireGraphics && !std::getenv("DISPLAY") && !std::getenv("WAYLAND_DISPLAY"))
        SKIP("No desktop display is available for the Game panel test.");

    Mofai::Window window;
    std::string error;
    REQUIRE(window.Create(Mofai::WindowProperties{"Game panel test", 640, 480, false, true}, &error));
    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    Mofai::UI::ImGuiLayer ui;
    REQUIRE(ui.Initialize(window, {}, &error));
    Mofai::RenderTargetHandle game, viewport;
    Mofai::RenderTargetView gameView, viewportView;
    REQUIRE(renderer.CreateRenderTarget(128, 96, game, &error));
    REQUIRE(renderer.CreateRenderTarget(128, 96, viewport, &error));
    REQUIRE(renderer.GetRenderTargetView(game, gameView));
    REQUIRE(renderer.GetRenderTargetView(viewport, viewportView));
    REQUIRE(gameView.Texture != viewportView.Texture);

    Mofai::Editor::GamePanel panel;
    Mofai::Editor::PanelContext context;
    context.GameImage = gameView;
    context.ViewportImage = viewportView;
    auto frame = [&]() {
        REQUIRE(ui.BeginFrame());
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(320, 240), ImGuiCond_Always);
        panel.Render(context);
        REQUIRE(ui.EndFrame());
        REQUIRE(glGetError() == GL_NO_ERROR);
    };
    auto usesTexture = [](std::uintptr_t texture) {
        const ImDrawData* data = ImGui::GetDrawData();
        if (!data)
            return false;
        for (const ImDrawList* list : data->CmdLists)
            for (const ImDrawCmd& command : list->CmdBuffer)
                if (command.ElemCount && command.GetTexID() == static_cast<ImTextureID>(texture))
                    return true;
        return false;
    };
    frame();
    frame();
    REQUIRE(usesTexture(gameView.Texture));
    REQUIRE_FALSE(usesTexture(viewportView.Texture));
    context.GameImage = {};
    frame();
    REQUIRE_FALSE(usesTexture(gameView.Texture));
    REQUIRE_FALSE(usesTexture(viewportView.Texture));
    ui.Shutdown();
    renderer.DestroyRenderTarget(game);
    renderer.DestroyRenderTarget(viewport);
}

TEST_CASE("Content Browser renders embedded icons and real texture thumbnails")
{
    if (!IsViewportGraphicsTestEnabled())
        SKIP("No desktop display is available for the Content Browser graphics test.");

    Mofai::Window window;
    std::string error;
    REQUIRE(window.Create(Mofai::WindowProperties{
        .Title = "Mofai Content Browser Test",
        .Width = 900,
        .Height = 600,
        .Resizable = false,
        .OpenGL = true
    }, &error));
    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    Mofai::UI::ImGuiLayer ui;
    REQUIRE(ui.Initialize(window, {}, &error));

    // Renderer memory textures expose a UI view and reject invalid uploads.
    const std::array<std::uint8_t, 16> whitePixels = {
        255, 255, 255, 255, 255, 255, 255, 255,
        255, 255, 255, 255, 255, 255, 255, 255
    };
    Mofai::TextureHandle memoryTexture;
    REQUIRE(renderer.CreateTexture(2, 2, whitePixels, memoryTexture, &error));
    Mofai::TextureView memoryView;
    REQUIRE(renderer.GetTextureView(memoryTexture, memoryView));
    REQUIRE(memoryView.Width == 2);
    REQUIRE(memoryView.Height == 2);
    REQUIRE(memoryView.Texture != 0);
    REQUIRE(renderer.DestroyTexture(memoryTexture, &error));
    REQUIRE_FALSE(renderer.GetTextureView(memoryTexture, memoryView));
    REQUIRE_FALSE(renderer.CreateTexture(0, 2, whitePixels, memoryTexture, &error));
    REQUIRE_FALSE(error.empty());

    const std::filesystem::path projectDir =
        std::filesystem::temp_directory_path() / "mofai_asset_browser_graphics_test";
    std::error_code cleanupError;
    std::filesystem::remove_all(projectDir, cleanupError);
    std::filesystem::create_directories(projectDir, cleanupError);

    Mofai::Editor::Editor editor;
    REQUIRE(editor.CreateProject(projectDir, "Content Browser Test", &error));
    Mofai::AssetRegistry& registry = *editor.GetAssetRegistry();
    auto writeText = [](const std::filesystem::path& path, std::string_view contents) {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    };
    writeText(projectDir / "audio.wav", "audio");
    writeText(projectDir / "material.artmat",
        "vertex = missing.vert\n"
        "fragment = missing.frag\n");
    writeText(projectDir / "mesh.obj", "mesh");
    writeText(projectDir / "shader.vert", "void main() {}");
    writeText(projectDir / "script.cpp", "int main() { return 0; }\n");
    writeText(projectDir / "font.ttf", "font");
    writeText(projectDir / "mystery.xyz", "mystery");
    writeText(projectDir / "code/script.cpp", "int value = 1;\n");
    writeText(projectDir / "plain/readme.txt", "readme");
    REQUIRE(std::filesystem::copy_file(
        std::filesystem::path{MF_TEST_ASSET_DIR} / "textures/checker.ppm",
        projectDir / "texture.ppm",
        std::filesystem::copy_options::overwrite_existing,
        cleanupError));
    REQUIRE(registry.Scan(&error));
    REQUIRE(registry.Save(&error));

    Mofai::Editor::AssetsBrowserPanel panel;
    std::vector<std::string> consoleMessages;
    Mofai::Editor::PanelContext context;
    context.Owner = &editor;
    context.ActiveProject = editor.GetActiveProject();
    context.Assets = &registry;
    context.ConsoleMessages = &consoleMessages;
    context.ActiveRenderer = &renderer;
    context.Viewport = &editor.GetViewportController();

    int outputWidth = 0;
    int outputHeight = 0;
    REQUIRE(renderer.GetOutputSize(outputWidth, outputHeight));
    const bool dumpScreenshot = std::getenv("MF_BROWSER_SCREENSHOT") != nullptr;
    auto renderFrame = [&]() {
        REQUIRE(renderer.BeginFrame({0.09f, 0.082f, 0.075f, 1.0f}));
        REQUIRE(ui.BeginFrame());
        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(900.0f, 600.0f), ImGuiCond_Always);
        panel.Render(context);
        REQUIRE(ui.EndFrame());
        if (dumpScreenshot)
        {
            std::vector<unsigned char> pixels(
                static_cast<std::size_t>(outputWidth) * static_cast<std::size_t>(outputHeight) * 4u);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadBuffer(GL_BACK);
            glReadPixels(0, 0, outputWidth, outputHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
            std::ofstream image("/tmp/opencode/asset_browser.ppm", std::ios::binary | std::ios::trunc);
            image << "P6\n" << outputWidth << " " << outputHeight << "\n255\n";
            for (int y = outputHeight - 1; y >= 0; --y)
            {
                for (int x = 0; x < outputWidth; ++x)
                {
                    const std::size_t offset =
                        (static_cast<std::size_t>(y) * static_cast<std::size_t>(outputWidth) +
                         static_cast<std::size_t>(x)) * 4u;
                    image.write(reinterpret_cast<const char*>(&pixels[offset]), 3);
                }
            }
        }
        REQUIRE(renderer.EndFrame());
        REQUIRE(glGetError() == GL_NO_ERROR);
    };
    renderFrame();
    renderFrame();

    const ImDrawData* drawData = ImGui::GetDrawData();
    REQUIRE(drawData != nullptr);
    std::vector<ImTextureID> usedTextures;
    for (const ImDrawList* list : drawData->CmdLists)
    {
        for (const ImDrawCmd& command : list->CmdBuffer)
        {
            if (!command.ElemCount)
                continue;
            const ImTextureID texture = command.GetTexID();
            if (std::find(usedTextures.begin(), usedTextures.end(), texture) == usedTextures.end())
                usedTextures.push_back(texture);
        }
    }
    // Font atlas plus the category icons and the decoded checker thumbnail.
    REQUIRE(usedTextures.size() >= 7);

    // Software rendering can take longer than ImGui's default 300 ms click window.
    // Widen the simulated click window so the two injected clicks register deterministically.
    const float previousDoubleClickTime = ImGui::GetIO().MouseDoubleClickTime;
    const float previousSingleClickDelay = ImGui::GetIO().MouseSingleClickDelay;
    ImGui::GetIO().MouseDoubleClickTime = 5.0f;
    ImGui::GetIO().MouseSingleClickDelay = 6.0f;

    // Drive the real panel: double-click the first folder tile ("code") to navigate into it,
    // then double-click its first asset tile to open code/script.cpp in the C++ Editor.
    auto resetClickHistory = [&]() {
        ImGuiIO& io = ImGui::GetIO();
        io.MouseClickedLastCount[ImGuiMouseButton_Left] = 0;
        io.MouseClickedTime[ImGuiMouseButton_Left] = -1.0e9;
    };
    auto pressMouse = [&](float x, float y, bool down) {
        ImGui::GetIO().AddMousePosEvent(x, y);
        ImGui::GetIO().AddMouseButtonEvent(0, down);
    };
    auto doubleClickTile = [&](float x, float y) {
        resetClickHistory();
        pressMouse(x, y, false);
        renderFrame();
        pressMouse(x, y, true);
        renderFrame();
        pressMouse(x, y, false);
        renderFrame();
        pressMouse(x, y, true);
        renderFrame();
        pressMouse(x, y, false);
        renderFrame();
    };
    doubleClickTile(67.0f, 130.0f);
    REQUIRE(editor.GetCodeEditorPanel() == nullptr);
    doubleClickTile(67.0f, 130.0f);
    REQUIRE(editor.GetCodeEditorPanel() != nullptr);
    REQUIRE(editor.GetCodeEditorPanel()->GetDocument(
        std::filesystem::canonical(projectDir / "code/script.cpp")) != nullptr);
    REQUIRE(editor.GetCodeEditorPanel()->GetDocument(
        std::filesystem::canonical(projectDir / "script.cpp")) == nullptr);

    // Single click "Up" in the breadcrumb row, then double-click the root script.cpp tile.
    resetClickHistory();
    pressMouse(19.0f, 33.0f, false);
    renderFrame();
    pressMouse(19.0f, 33.0f, true);
    renderFrame();
    pressMouse(19.0f, 33.0f, false);
    renderFrame();
    doubleClickTile(67.0f, 250.0f);
    REQUIRE(editor.GetCodeEditorPanel()->GetDocument(
        std::filesystem::canonical(projectDir / "script.cpp")) != nullptr);

    ImGui::GetIO().MouseDoubleClickTime = previousDoubleClickTime;
    ImGui::GetIO().MouseSingleClickDelay = previousSingleClickDelay;
    panel.ReleaseGraphicsResources(renderer);
    REQUIRE(glGetError() == GL_NO_ERROR);
    ui.Shutdown();
    renderer.Destroy();
    std::filesystem::remove_all(projectDir, cleanupError);
}

TEST_CASE("Editor default dock layout matches the reference workspace arrangement")
{
    if (!IsViewportGraphicsTestEnabled())
        SKIP("No desktop display is available for the editor layout test.");

    Mofai::Window window;
    std::string error;
    REQUIRE(window.Create(Mofai::WindowProperties{
        .Title = "Mofai Editor Layout Test",
        .Width = 1280,
        .Height = 720,
        .Resizable = false,
        .OpenGL = true
    }, &error));
    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));
    Mofai::UI::ImGuiLayer ui;
    REQUIRE(ui.Initialize(window, {}, &error));

    const std::filesystem::path projectDir =
        std::filesystem::temp_directory_path() / "mofai_layout_project_test";
    std::error_code cleanupError;
    std::filesystem::remove_all(projectDir, cleanupError);
    std::filesystem::create_directories(projectDir, cleanupError);

    {
        Mofai::Editor::Editor editor;
        Mofai::Scene scene;
        const Mofai::Entity mixerEntity = scene.CreateEntity("Mixer Source");
        scene.GetRegistry().Emplace<Mofai::AudioSourceComponent>(mixerEntity);
        editor.SetActiveScene(&scene);
        REQUIRE(editor.CreateProject(projectDir, "Layout Test", &error));
        // The workspace is rendered directly when no Project Hub is open.
        REQUIRE(editor.GetProjectHub() == nullptr);
        REQUIRE(editor.GetCodeEditorPanel() == nullptr);
        REQUIRE_FALSE(editor.HasGamePanel());
        REQUIRE_FALSE(editor.IsPanelVisible("Asset Tree"));
        REQUIRE(editor.IsPanelVisible("Asset Browser"));
        REQUIRE_FALSE(editor.IsPanelVisible("C++ Editor"));

        auto renderFrame = [&]() {
            REQUIRE(renderer.BeginFrame({0.02f, 0.03f, 0.05f, 1.0f}));
            REQUIRE(ui.BeginFrame());
            editor.PrepareFrame(ui);
            editor.Render(ui);
            REQUIRE(ui.EndFrame());
            REQUIRE(renderer.EndFrame());
        };
        renderFrame();
        renderFrame();
        renderFrame();

        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_S, true);
        renderFrame();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_S, false);
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
        // Untitled scenes open the save dialog at the project root instead of creating a scenes folder.
        REQUIRE(editor.GetSceneSaveDialog().IsOpen());
        REQUIRE_FALSE(std::filesystem::exists(projectDir / "scenes"));
        REQUIRE_FALSE(std::filesystem::exists(projectDir / "assets"));
        REQUIRE_FALSE(std::filesystem::exists(projectDir / "scripts"));
        REQUIRE(editor.GetSceneSaveDialog().GetBrowser().GetCurrentFolder().empty());
        renderFrame();
        REQUIRE(ImGui::FindWindowByName("Save Scene##SceneSaveDialog") != nullptr);
        std::string saveError;
        REQUIRE(editor.SaveSceneAs("CustomScene.scene", &saveError));
        editor.CloseSceneSaveDialog();
        renderFrame();
        REQUIRE(std::filesystem::is_regular_file(projectDir / "CustomScene.scene"));
        REQUIRE_FALSE(std::filesystem::exists(projectDir / "scenes"));

        // Ctrl+Shift+S always opens the Save Scene dialog for an existing scene too, with the
        // Set as Primary Scene checkbox unchecked by default.
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, true);
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, true);
        ImGui::GetIO().AddKeyEvent(ImGuiKey_S, true);
        renderFrame();
        ImGui::GetIO().AddKeyEvent(ImGuiKey_S, false);
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, false);
        ImGui::GetIO().AddKeyEvent(ImGuiMod_Ctrl, false);
        REQUIRE(editor.GetSceneSaveDialog().IsOpen());
        REQUIRE(editor.GetSceneSaveDialog().GetFilename() == "CustomScene.scene");
        REQUIRE_FALSE(editor.GetSceneSaveDialog().GetSetAsPrimary());
        editor.CloseSceneSaveDialog();
        renderFrame();

        ImGuiWindow* hierarchy = ImGui::FindWindowByName("Hierarchy");
        ImGuiWindow* inspector = ImGui::FindWindowByName("Inspector");
        ImGuiWindow* viewport = ImGui::FindWindowByName("Viewport");
        ImGuiWindow* console = ImGui::FindWindowByName("Console");
        ImGuiWindow* browser = ImGui::FindWindowByName("Asset Browser");
        REQUIRE(hierarchy != nullptr);
        REQUIRE(inspector != nullptr);
        REQUIRE(viewport != nullptr);
        REQUIRE(console != nullptr);
        REQUIRE(browser != nullptr);
        REQUIRE(hierarchy->DockNode != nullptr);
        REQUIRE(inspector->DockNode != nullptr);
        REQUIRE(viewport->DockNode != nullptr);
        REQUIRE(console->DockNode != nullptr);
        REQUIRE(browser->DockNode != nullptr);
        REQUIRE(console->DockNode == browser->DockNode);
        REQUIRE(ImGui::FindWindowByName("Asset Tree") == nullptr);
        REQUIRE(ImGui::FindWindowByName("C++ Editor") == nullptr);
        REQUIRE(ImGui::FindWindowByName("Game") == nullptr);

        const ImGuiViewport* mainViewport = ImGui::GetMainViewport();
        const ImVec2 workspacePos = mainViewport->Pos;
        const ImVec2 workspaceSize = mainViewport->Size;
        const ImVec2 hierarchyPos = hierarchy->DockNode->Pos;
        const ImVec2 hierarchySize = hierarchy->DockNode->Size;
        const ImVec2 inspectorPos = inspector->DockNode->Pos;
        const ImVec2 inspectorSize = inspector->DockNode->Size;
        const ImVec2 viewportPos = viewport->DockNode->Pos;
        const ImVec2 viewportSize = viewport->DockNode->Size;
        const ImVec2 consolePos = console->DockNode->Pos;
        const ImVec2 consoleSize = console->DockNode->Size;

        // The Viewport occupies the large centre region; there is no left column.
        REQUIRE(viewportPos.x <= workspacePos.x + 12.0f);
        REQUIRE(viewportSize.x > workspaceSize.x * 0.6f);
        REQUIRE(viewportSize.y > workspaceSize.y * 0.5f);
        // Hierarchy (upper ~54%) and Inspector (lower ~46%) share the right column (~30%).
        REQUIRE(hierarchyPos.x > viewportPos.x + viewportSize.x - 4.0f);
        REQUIRE(std::abs(hierarchyPos.x - inspectorPos.x) < 4.0f);
        REQUIRE(std::abs(hierarchySize.x - inspectorSize.x) < 4.0f);
        REQUIRE(hierarchyPos.y + hierarchySize.y <= inspectorPos.y + 4.0f);
        REQUIRE(inspectorPos.y + inspectorSize.y <= workspacePos.y + workspaceSize.y + 4.0f);
        // Asset Browser and Console share the bottom-left dock below the Viewport.
        REQUIRE(consolePos.y >= viewportPos.y + viewportSize.y - 4.0f);
        REQUIRE(std::abs(consolePos.x - viewportPos.x) < 4.0f);
        REQUIRE(consoleSize.x < viewportSize.x * 0.6f);
        REQUIRE(console->DockNode->TabBar != nullptr);
        REQUIRE(browser->DockNode == console->DockNode);

        // On-demand panels open as docks, not floating windows, from the Panels menu.
        // Game View docks beside the Viewport; Asset Tree docks beside the Hierarchy.
        REQUIRE(editor.SetPanelVisible("Game", true));
        REQUIRE(editor.HasGamePanel());
        REQUIRE(editor.SetPanelVisible("Asset Tree", true));
        renderFrame();
        renderFrame();
        ImGuiWindow* onDemandGame = ImGui::FindWindowByName("Game");
        REQUIRE(onDemandGame != nullptr);
        REQUIRE(onDemandGame->DockNode != nullptr);
        REQUIRE(onDemandGame->DockNode == viewport->DockNode);
        ImGuiWindow* onDemandAssetTree = ImGui::FindWindowByName("Asset Tree");
        REQUIRE(onDemandAssetTree != nullptr);
        REQUIRE(onDemandAssetTree->DockNode != nullptr);
        REQUIRE(onDemandAssetTree->DockNode == hierarchy->DockNode);

        // Closing the selected Game tab returns the centre dock to the Viewport.
        REQUIRE(editor.SetPanelVisible("Game", false));
        for (int frame = 0; frame < 3; ++frame)
            renderFrame();
        REQUIRE_FALSE(editor.IsPanelVisible("Game"));
        REQUIRE(onDemandGame->DockNode == nullptr);
        REQUIRE(viewport->DockNode != nullptr);
        REQUIRE(viewport->DockNode->SelectedTabId == viewport->TabId);
        REQUIRE_FALSE(viewport->Hidden);

        // Re-opening from the Panels menu re-docks the panel and selects its tab.
        REQUIRE(editor.SetPanelVisible("Game", true));
        for (int frame = 0; frame < 2; ++frame)
            renderFrame();
        REQUIRE(ImGui::FindWindowByName("Game") != nullptr);
        REQUIRE(ImGui::FindWindowByName("Game")->DockNode == viewport->DockNode);
        REQUIRE(viewport->DockNode->SelectedTabId == ImGui::FindWindowByName("Game")->TabId);

        // Asset Tree also closes back to the Hierarchy tab and reopens docked.
        REQUIRE(editor.SetPanelVisible("Asset Tree", false));
        for (int frame = 0; frame < 3; ++frame)
            renderFrame();
        REQUIRE(onDemandAssetTree->DockNode == nullptr);
        REQUIRE(hierarchy->DockNode != nullptr);
        REQUIRE(hierarchy->DockNode->SelectedTabId == hierarchy->TabId);
        REQUIRE(editor.SetPanelVisible("Asset Tree", true));
        for (int frame = 0; frame < 2; ++frame)
            renderFrame();
        REQUIRE(onDemandAssetTree->DockNode == hierarchy->DockNode);
        REQUIRE(editor.SetPanelVisible("Asset Tree", false));

        REQUIRE(editor.SetPanelVisible("Audio", true));
        for (int frame = 0; frame < 2; ++frame)
            renderFrame();
        ImGuiWindow* mixer = ImGui::FindWindowByName("Audio");
        REQUIRE(mixer != nullptr);
        REQUIRE(mixer->DockNode != nullptr);
        REQUIRE(editor.SetPanelVisible("Audio", false));
        for (int frame = 0; frame < 3; ++frame)
            renderFrame();
        REQUIRE(mixer->DockNode == nullptr);
        REQUIRE_FALSE(editor.IsPanelVisible("Audio"));

        // Reset Layout brings the default docked workspace back after panels are closed.
        REQUIRE(editor.SetPanelVisible("Game", false));
        for (const char* panel : {"Viewport", "Hierarchy", "Inspector", "Console", "Asset Browser"})
            REQUIRE(editor.SetPanelVisible(panel, false));
        for (int frame = 0; frame < 3; ++frame)
            renderFrame();
        editor.ResetLayout();
        for (int frame = 0; frame < 4; ++frame)
            renderFrame();
        for (const char* panel : {"Viewport", "Hierarchy", "Inspector", "Console", "Asset Browser"})
        {
            REQUIRE(editor.IsPanelVisible(panel));
            ImGuiWindow* restored = ImGui::FindWindowByName(panel);
            INFO("panel: " << panel);
            REQUIRE(restored != nullptr);
            REQUIRE(restored->DockNode != nullptr);
        }
        // Reset Layout does not reopen on-demand panels that were closed.
        REQUIRE_FALSE(editor.IsPanelVisible("Game"));

        // Build creates and shows the closed Game Panel docked beside the Viewport.
        editor.TriggerProjectBuild();
        REQUIRE(editor.HasGamePanel());
        REQUIRE(editor.IsPanelVisible("Game"));
        renderFrame();
        renderFrame();
        ImGuiWindow* game = ImGui::FindWindowByName("Game");
        REQUIRE(game != nullptr);
        REQUIRE(game->DockNode != nullptr);
        REQUIRE(game->DockNode == viewport->DockNode);

        // While the Project Hub is visible only the hub renders; success destroys it and restores the workspace.
        const std::filesystem::path switchDir = projectDir / "switch_project";
        std::filesystem::create_directories(switchDir, cleanupError);
        editor.ShowProjectHub(true);
        REQUIRE(editor.IsProjectHubVisible());
        renderFrame();
        REQUIRE(editor.GetViewportRenderSize() == std::pair<int, int>{0, 0});
        REQUIRE(ImGui::FindWindowByName("Project Hub") != nullptr);
        REQUIRE(ImGui::FindWindowByName("Project Hub")->Active);
        Mofai::Editor::ProjectHub* hub = editor.GetProjectHub();
        REQUIRE(hub != nullptr);
        hub->ShowCreateTab();
        hub->SetCreateName("Switch Project");
        hub->SetCreateLocation(switchDir);
        REQUIRE(hub->SubmitCreate(editor, &error));
        REQUIRE(error.empty());
        editor.PollProjectHubLifecycle();
        REQUIRE(editor.GetProjectHub() == nullptr);
        renderFrame();
        REQUIRE(editor.GetViewportRenderSize().first > 0);
        REQUIRE(editor.GetViewportRenderSize().second > 0);
    }

    ui.Shutdown();
    renderer.Destroy();
    std::filesystem::remove_all(projectDir, cleanupError);
}

TEST_CASE("Editor Play Mode isolates scene changes and restores selection")
{
    if (!IsViewportGraphicsTestEnabled())
        SKIP("No desktop display is available for the Play Mode test.");
    if (!std::filesystem::is_directory(MF_TEST_DEMO_DIR))
        SKIP("OrbitDemo project fixture is not present in this checkout.");

    Mofai::Window window;
    std::string error;
    REQUIRE(window.Create({.Title="Mofai Play Mode Test", .Width=320, .Height=240,
        .Resizable=false, .OpenGL=true}, &error));
    Mofai::Renderer renderer;
    REQUIRE(renderer.Create(window, &error));

    const auto root = std::filesystem::temp_directory_path() /
        ("mofai-play-test-" + Mofai::AssetId::Generate().ToString());
    struct Cleanup {
        std::filesystem::path Path;
        ~Cleanup() { std::error_code ignored; std::filesystem::remove_all(Path, ignored); }
    } cleanup{root};
    std::filesystem::copy(MF_TEST_DEMO_DIR, root, std::filesystem::copy_options::recursive);

    {
        Mofai::Scene scene;
        Mofai::Editor::Editor editor;
        editor.SetActiveScene(&scene);
        REQUIRE(editor.InitializeViewportRenderer(renderer, &error));
        REQUIRE(editor.OpenProject(root / "Orbit.mofai", &error));
        editor.TickPlay(0);
        const auto player = scene.FindEntityByName("Player");
        REQUIRE(player);
        REQUIRE(scene.GetRegistry().Has<Mofai::MeshRenderer>(*player));
        REQUIRE(editor.SetSelection(*player));
        const float originalY = scene.GetRegistry().Get<Mofai::Transform>(*player).Position.y;

        REQUIRE(editor.StartPlay(&error));
        REQUIRE(editor.GetPlayState() == Mofai::Editor::PlayState::Playing);
        REQUIRE(editor.GetActiveScene() != &scene);
        auto* playing = editor.GetActiveScene();
        const auto runtimePlayer = playing->FindEntityByName("Player");
        REQUIRE(runtimePlayer);
        REQUIRE_FALSE(editor.SaveScene(&error));
        for (int i = 0; i < 10; ++i) editor.TickPlay(0.1f);
        const float fallingY = playing->GetRegistry().Get<Mofai::Transform>(*runtimePlayer).Position.y;
        REQUIRE(fallingY < originalY);
        REQUIRE(scene.GetRegistry().Get<Mofai::Transform>(*player).Position.y == Catch::Approx(originalY));

        editor.PausePlay();
        REQUIRE(editor.GetPlayState() == Mofai::Editor::PlayState::Paused);
        editor.TickPlay(0.25f);
        REQUIRE(playing->GetRegistry().Get<Mofai::Transform>(*runtimePlayer).Position.y == Catch::Approx(fallingY));
        REQUIRE(editor.StartPlay(&error));
        editor.TickPlay(0.1f);
        editor.StopPlay();
        REQUIRE(editor.GetPlayState() == Mofai::Editor::PlayState::Editing);
        REQUIRE(editor.GetActiveScene() == &scene);
        REQUIRE(editor.GetSelection() == *player);
        REQUIRE(scene.GetRegistry().Get<Mofai::Transform>(*player).Position.y == Catch::Approx(originalY));
        REQUIRE(editor.SaveScene(&error));
        auto& renderable = scene.GetRegistry().Get<Mofai::RenderableComponent>(*player);
        const auto model = renderable.Model;
        renderable.Model = {};
        REQUIRE_FALSE(editor.StartPlay(&error));
        REQUIRE_FALSE(error.empty());
        REQUIRE(editor.GetPlayState() == Mofai::Editor::PlayState::Editing);
        REQUIRE(editor.GetActiveScene() == &scene);
        renderable.Model = model;
        editor.ShutdownViewportRenderer(renderer);
    }
    renderer.Destroy();
}
