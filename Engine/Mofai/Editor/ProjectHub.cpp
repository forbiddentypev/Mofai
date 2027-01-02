#include "ProjectHub.h"
#include "Editor.h"
#include "EditorTheme.h"

#include <imgui.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <utility>

namespace Mofai::Editor
{
    struct ProjectHub::DialogState
    {
        std::mutex Mutex;
        DialogKind Kind = DialogKind::CreateLocation;
        bool Completed = false;
        bool Cancelled = false;
        std::string Path;
        std::string Error;
    };

    namespace
    {
        void CopyToBuffer(char* buffer, std::size_t bufferSize, std::string_view value)
        {
            if (!buffer || bufferSize == 0)
                return;
            const std::size_t length = std::min(value.size(), bufferSize - 1);
            std::copy_n(value.data(), length, buffer);
            buffer[length] = '\0';
        }

        std::string DeriveProjectFilePreview(std::string_view name)
        {
            if (name.empty())
                return {};
            return ProjectFile::DeriveProjectFileName(name).generic_string();
        }

        std::string TextFromBuffer(const char* buffer)
        {
            const std::string text = buffer ? buffer : "";
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string::npos)
                return {};
            const auto last = text.find_last_not_of(" \t\r\n");
            return text.substr(first, last - first + 1);
        }

        std::filesystem::path PathFromBuffer(const char* buffer)
        {
            const std::string text = TextFromBuffer(buffer);
            return text.empty() ? std::filesystem::path{} : std::filesystem::path{text};
        }
    }

    ProjectHub::ProjectHub() = default;

    ProjectHub::~ProjectHub() = default;

    void ProjectHub::SetActiveTab(ProjectHubTab tab) noexcept
    {
        m_ActiveTab = tab;
        m_RequestTabSelection = true;
    }

    void ProjectHub::SetCreateName(std::string_view name)
    {
        CopyToBuffer(m_CreateName, sizeof(m_CreateName), name);
        m_CreateError.clear();
    }

    void ProjectHub::SetCreateLocation(const std::filesystem::path& location)
    {
        CopyToBuffer(m_CreateLocation, sizeof(m_CreateLocation), location.string());
        m_CreateError.clear();
    }

    void ProjectHub::SetCreateOptions(const ProjectCreationOptions& options)
    {
        CopyToBuffer(m_CreateMaterials, sizeof(m_CreateMaterials), options.MaterialsDirectory.generic_string());
        CopyToBuffer(m_CreateShaders, sizeof(m_CreateShaders), options.ShadersDirectory.generic_string());
        CopyToBuffer(m_CreateTextures, sizeof(m_CreateTextures), options.TexturesDirectory.generic_string());
        CopyToBuffer(m_CreateModels, sizeof(m_CreateModels), options.ModelsDirectory.generic_string());
        CopyToBuffer(m_CreateScenes, sizeof(m_CreateScenes), options.ScenesDirectory.generic_string());
        CopyToBuffer(m_CreateScripts, sizeof(m_CreateScripts), options.ScriptsDirectory.generic_string());
        CopyToBuffer(m_CreateTerrain, sizeof(m_CreateTerrain), options.TerrainDirectory.generic_string());
        CopyToBuffer(m_CreateBuildConfiguration, sizeof(m_CreateBuildConfiguration),
            options.BuildConfiguration);
        m_CreateGenerateCpp = options.GenerateCppCMakeProject;
        m_CreateError.clear();
    }

    ProjectCreationOptions ProjectHub::GetCreateOptions() const
    {
        ProjectCreationOptions options;
        options.MaterialsDirectory = PathFromBuffer(m_CreateMaterials);
        options.ShadersDirectory = PathFromBuffer(m_CreateShaders);
        options.TexturesDirectory = PathFromBuffer(m_CreateTextures);
        options.ModelsDirectory = PathFromBuffer(m_CreateModels);
        options.ScenesDirectory = PathFromBuffer(m_CreateScenes);
        options.ScriptsDirectory = PathFromBuffer(m_CreateScripts);
        options.TerrainDirectory = PathFromBuffer(m_CreateTerrain);
        options.BuildConfiguration = TextFromBuffer(m_CreateBuildConfiguration);
        options.GenerateCppCMakeProject = m_CreateGenerateCpp;
        return options;
    }

    void ProjectHub::SetCreateBuildConfiguration(std::string_view configuration)
    {
        CopyToBuffer(m_CreateBuildConfiguration, sizeof(m_CreateBuildConfiguration), configuration);
        m_CreateError.clear();
    }

    std::string ProjectHub::GetCreateBuildConfiguration() const
    {
        return TextFromBuffer(m_CreateBuildConfiguration);
    }

    void ProjectHub::SetOpenProjectPath(const std::filesystem::path& projectPath)
    {
        CopyToBuffer(m_OpenProjectFile, sizeof(m_OpenProjectFile), projectPath.string());
        m_OpenError.clear();
    }

    void ProjectHub::SetImportFolder(const std::filesystem::path& folder)
    {
        CopyToBuffer(m_ImportFolder, sizeof(m_ImportFolder), folder.string());
        m_ImportError.clear();
    }

    void ProjectHub::SetImportName(std::string_view name)
    {
        CopyToBuffer(m_ImportName, sizeof(m_ImportName), name);
        m_ImportError.clear();
    }

    bool ProjectHub::SubmitCreate(Editor& editor, std::string* error)
    {
        std::string message;
        if (!editor.CreateProject(std::filesystem::path{m_CreateLocation}, m_CreateName,
                GetCreateOptions(), &message))
        {
            m_CreateError = message;
            m_Visible = true;
            if (error)
                *error = std::move(message);
            return false;
        }
        m_CreateError.clear();
        m_Visible = false;
        if (error)
            error->clear();
        return true;
    }

    bool ProjectHub::SubmitOpen(Editor& editor, std::string* error)
    {
        std::string message;
        if (!editor.OpenProject(std::filesystem::path{m_OpenProjectFile}, &message))
        {
            m_OpenError = message;
            m_Visible = true;
            if (error)
                *error = std::move(message);
            return false;
        }
        m_OpenError.clear();
        m_Visible = false;
        if (error)
            error->clear();
        return true;
    }

    bool ProjectHub::SubmitImport(Editor& editor, std::string* error)
    {
        std::string message;
        if (!editor.ImportFolder(std::filesystem::path{m_ImportFolder}, m_ImportName, &message))
        {
            m_ImportError = message;
            m_Visible = true;
            if (error)
                *error = std::move(message);
            return false;
        }
        m_ImportError.clear();
        m_Visible = false;
        if (error)
            error->clear();
        return true;
    }

    bool ProjectHub::CanUseNativeDialogs() const noexcept
    {
        if (!m_NativeWindowHandle)
            return false;
        const char* driver = SDL_GetCurrentVideoDriver();
        if (!driver)
            return false;
        return std::strcmp(driver, "offscreen") != 0 && std::strcmp(driver, "dummy") != 0;
    }

    void ProjectHub::RequestFolderDialog(DialogKind kind, const char* defaultLocation)
    {
        if (m_PendingDialog)
            return;
        if (!CanUseNativeDialogs())
        {
            const std::string message =
                "Native folder dialog is unavailable; enter the folder path manually.";
            if (kind == DialogKind::CreateLocation)
                m_CreateError = message;
            else
                m_ImportError = message;
            return;
        }

        auto state = std::make_shared<DialogState>();
        state->Kind = kind;
        m_PendingDialog = state;
        auto* holder = new std::shared_ptr<DialogState>(state);
        SDL_ShowOpenFolderDialog(
            [](void* userdata, const char* const* filelist, int) {
                std::unique_ptr<std::shared_ptr<DialogState>> holder(
                    static_cast<std::shared_ptr<DialogState>*>(userdata));
                std::shared_ptr<DialogState> state = *holder;
                std::lock_guard<std::mutex> lock(state->Mutex);
                if (!filelist)
                {
                    state->Error = SDL_GetError();
                }
                else if (!filelist[0])
                {
                    state->Cancelled = true;
                }
                else
                {
                    state->Path = filelist[0];
                }
                state->Completed = true;
            },
            holder,
            static_cast<SDL_Window*>(m_NativeWindowHandle),
            defaultLocation && *defaultLocation ? defaultLocation : nullptr,
            false);
    }

    void ProjectHub::RequestFileDialog(
        DialogKind kind,
        const char* defaultLocation)
    {
        if (m_PendingDialog)
            return;
        if (!CanUseNativeDialogs())
        {
            const std::string message =
                "Native file dialog is unavailable; enter the .mofai path manually.";
            if (kind == DialogKind::OpenProjectFile)
                m_OpenError = message;
            else
                m_CreateError = message;
            return;
        }

        static const SDL_DialogFileFilter projectFilters[] = {
            {"Mofai Project", "mofai;art"},
            {"All Files", "*"}
        };
        auto state = std::make_shared<DialogState>();
        state->Kind = kind;
        m_PendingDialog = state;
        auto* holder = new std::shared_ptr<DialogState>(state);
        SDL_ShowOpenFileDialog(
            [](void* userdata, const char* const* filelist, int) {
                std::unique_ptr<std::shared_ptr<DialogState>> holder(
                    static_cast<std::shared_ptr<DialogState>*>(userdata));
                std::shared_ptr<DialogState> state = *holder;
                std::lock_guard<std::mutex> lock(state->Mutex);
                if (!filelist)
                {
                    state->Error = SDL_GetError();
                }
                else if (!filelist[0])
                {
                    state->Cancelled = true;
                }
                else
                {
                    state->Path = filelist[0];
                }
                state->Completed = true;
            },
            holder,
            static_cast<SDL_Window*>(m_NativeWindowHandle),
            projectFilters,
            2,
            defaultLocation && *defaultLocation ? defaultLocation : nullptr,
            false);
    }

    void ProjectHub::PollNativeDialog()
    {
        if (!m_PendingDialog)
            return;

        bool completed = false;
        bool cancelled = false;
        std::string path;
        std::string error;
        DialogKind kind = DialogKind::CreateLocation;
        {
            std::lock_guard<std::mutex> lock(m_PendingDialog->Mutex);
            if (!m_PendingDialog->Completed)
                return;
            completed = true;
            cancelled = m_PendingDialog->Cancelled;
            path = m_PendingDialog->Path;
            error = m_PendingDialog->Error;
            kind = m_PendingDialog->Kind;
        }
        m_PendingDialog.reset();
        if (!completed)
            return;
        ApplyDialogResult(kind, cancelled, path, error);
    }

    void ProjectHub::ApplyDialogResult(
        DialogKind kind,
        bool cancelled,
        const std::string& path,
        const std::string& error)
    {
        if (!error.empty())
        {
            const std::string message = "Dialog failed: " + error;
            if (kind == DialogKind::CreateLocation)
                m_CreateError = message;
            else if (kind == DialogKind::OpenProjectFile)
                m_OpenError = message;
            else
                m_ImportError = message;
            return;
        }
        if (cancelled || path.empty())
            return;
        switch (kind)
        {
            case DialogKind::CreateLocation:
                CopyToBuffer(m_CreateLocation, sizeof(m_CreateLocation), path);
                m_CreateError.clear();
                break;
            case DialogKind::OpenProjectFile:
                CopyToBuffer(m_OpenProjectFile, sizeof(m_OpenProjectFile), path);
                m_OpenError.clear();
                break;
            case DialogKind::ImportFolder:
                CopyToBuffer(m_ImportFolder, sizeof(m_ImportFolder), path);
                m_ImportError.clear();
                break;
        }
    }

    void ProjectHub::RenderCreateTab(Editor& editor)
    {
        ImGui::TextWrapped("Create a new project in an existing empty folder. Spaces in the name become '-' in the .mofai file name.");
        ImGui::Spacing();
        ImGui::TextUnformatted("Project Name");
        if (ImGui::InputTextWithHint("##CreateName", "Infernal Halo", m_CreateName, sizeof(m_CreateName)))
            m_CreateError.clear();
        ImGui::TextUnformatted("Location");
        if (ImGui::InputTextWithHint("##CreateLocation", "/path/to/empty/folder", m_CreateLocation, sizeof(m_CreateLocation)))
            m_CreateError.clear();
        ImGui::SameLine();
        ImGui::BeginDisabled(IsNativeDialogPending());
        if (ImGui::Button("Browse##CreateLocation"))
            RequestFolderDialog(DialogKind::CreateLocation, m_CreateLocation);
        ImGui::EndDisabled();
        const std::string preview = DeriveProjectFilePreview(m_CreateName);
        if (!preview.empty())
            ImGui::TextDisabled("Project file: %s", preview.c_str());
        if (ImGui::CollapsingHeader("Resource Locations (optional)"))
        {
            ImGui::TextDisabled("Leave empty to detect existing folders or use defaults when assets are created.");
            ImGui::TextDisabled("No resource folders are created unless assets or the C++ template need them.");
            ImGui::InputTextWithHint("Materials", "materials", m_CreateMaterials, sizeof(m_CreateMaterials));
            ImGui::InputTextWithHint("Shaders", "shaders", m_CreateShaders, sizeof(m_CreateShaders));
            ImGui::InputTextWithHint("Textures", "textures", m_CreateTextures, sizeof(m_CreateTextures));
            ImGui::InputTextWithHint("Models", "models", m_CreateModels, sizeof(m_CreateModels));
            ImGui::InputTextWithHint("Scenes", "scenes (empty = project root)", m_CreateScenes, sizeof(m_CreateScenes));
            ImGui::InputTextWithHint("Scripts", "src", m_CreateScripts, sizeof(m_CreateScripts));
            ImGui::InputTextWithHint("Terrain", "terrain", m_CreateTerrain, sizeof(m_CreateTerrain));
        }
        ImGui::Spacing();
        ImGui::TextUnformatted("CMake Build");
        ImGui::TextDisabled("Projects build from CMakeLists.txt at the project root into .build/.");
        if (ImGui::InputTextWithHint("Build Configuration", "Debug, Release, or custom (optional)",
                m_CreateBuildConfiguration, sizeof(m_CreateBuildConfiguration)))
            m_CreateError.clear();
        ImGui::Checkbox("Generate C++ CMake project", &m_CreateGenerateCpp);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Writes CMakeLists.txt at the project root and a minimal main source in the Scripts location.");
        ImGui::Spacing();
        if (ImGui::Button("Create Project") || ImGui::IsKeyPressed(ImGuiKey_Enter))
            (void)SubmitCreate(editor);
        if (!m_CreateError.empty())
            ImGui::TextWrapped("%s", m_CreateError.c_str());
    }

    void ProjectHub::RenderOpenTab(Editor& editor)
    {
        ImGui::TextWrapped("Open an existing Mofai project (.mofai, or legacy .art). The project root is the folder containing the file.");
        ImGui::Spacing();
        ImGui::TextUnformatted("Project File");
        if (ImGui::InputTextWithHint("##OpenProjectFile", "/path/to/Project.mofai", m_OpenProjectFile, sizeof(m_OpenProjectFile)))
            m_OpenError.clear();
        ImGui::SameLine();
        ImGui::BeginDisabled(IsNativeDialogPending());
        if (ImGui::Button("Browse##OpenProjectFile"))
            RequestFileDialog(DialogKind::OpenProjectFile, m_OpenProjectFile);
        ImGui::EndDisabled();
        ImGui::Spacing();
        if (ImGui::Button("Open Project") || ImGui::IsKeyPressed(ImGuiKey_Enter))
            (void)SubmitOpen(editor);
        if (editor.HasPendingVersionMismatch())
        {
            ImGui::Spacing();
            ImGui::Separator();
            const EngineVersionCheck& mismatch = editor.GetPendingVersionMismatch();
            ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.25f, 1.0f),
                "Engine Version Mismatch (Recorded: %s, Running: %s)",
                mismatch.RecordedVersion.c_str(), mismatch.RunningVersion.c_str());
            ImGui::TextWrapped("%s", mismatch.Message.c_str());
            if (ImGui::Button("Open Anyway (Keep Recorded Version)"))
            {
                std::string message;
                const std::filesystem::path pendingPath = editor.GetPendingVersionMismatchProject();
                if (editor.OpenProject(
                        pendingPath, ProjectOpenOptions{.AllowEngineVersionMismatch = true}, &message))
                {
                    m_OpenError.clear();
                    m_Visible = false;
                }
                else
                {
                    m_OpenError = message;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel##VersionMismatch"))
            {
                editor.ClearPendingVersionMismatch();
                m_OpenError.clear();
            }
        }
        else if (!m_OpenError.empty())
            ImGui::TextWrapped("%s", m_OpenError.c_str());
    }

    void ProjectHub::RenderImportTab(Editor& editor)
    {
        ImGui::TextWrapped("Import an existing folder without moving, overwriting, or deleting its files. Only the .mofai project file and .mofai folder are added.");
        ImGui::Spacing();
        ImGui::TextUnformatted("Folder");
        if (ImGui::InputTextWithHint("##ImportFolder", "/path/to/existing/folder", m_ImportFolder, sizeof(m_ImportFolder)))
            m_ImportError.clear();
        ImGui::SameLine();
        ImGui::BeginDisabled(IsNativeDialogPending());
        if (ImGui::Button("Browse##ImportFolder"))
            RequestFolderDialog(DialogKind::ImportFolder, m_ImportFolder);
        ImGui::EndDisabled();
        ImGui::TextUnformatted("Project Name (optional)");
        if (ImGui::InputTextWithHint("##ImportName", "Leave empty to derive from folder name", m_ImportName, sizeof(m_ImportName)))
            m_ImportError.clear();
        ImGui::Spacing();
        if (ImGui::Button("Import Folder") || ImGui::IsKeyPressed(ImGuiKey_Enter))
            (void)SubmitImport(editor);
        if (!m_ImportError.empty())
            ImGui::TextWrapped("%s", m_ImportError.c_str());
    }

    void ProjectHub::Render(Editor& editor)
    {
        PollNativeDialog();
        if (!m_Visible)
            return;

        bool open = m_Visible;
        ImGui::SetNextWindowSizeConstraints(ImVec2(720.0f, 520.0f), ImVec2(1400.0f, 900.0f));
        ImGui::SetNextWindowSize(ImVec2(820.0f, 620.0f), ImGuiCond_FirstUseEver);
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(
            ImVec2(viewport->Pos.x + (viewport->Size.x - 820.0f) * 0.5f,
                   viewport->Pos.y + (viewport->Size.y - 620.0f) * 0.5f),
            ImGuiCond_FirstUseEver);
        if (!ImGui::Begin("Project Hub", &open))
        {
            ImGui::End();
            m_Visible = open;
            return;
        }
        if (!open)
            m_Visible = false;

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 8.0f));
        ImGui::TextColored(ColorFromHex(EditorColors::AccentOrange), "MOFAI PROJECT HUB");
        ImGui::TextWrapped("Create, open, or import a Mofai project.");
        if (IsNativeDialogPending())
            ImGui::TextDisabled("Waiting for native dialog...");
        ImGui::Separator();

        if (ImGui::BeginTabBar("##ProjectHubTabs", ImGuiTabBarFlags_Reorderable))
        {
            if (ImGui::BeginTabItem("Create",
                    nullptr,
                    m_RequestTabSelection && m_ActiveTab == ProjectHubTab::Create
                        ? ImGuiTabItemFlags_SetSelected
                        : ImGuiTabItemFlags_None))
            {
                m_ActiveTab = ProjectHubTab::Create;
                RenderCreateTab(editor);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Open",
                    nullptr,
                    m_RequestTabSelection && m_ActiveTab == ProjectHubTab::Open
                        ? ImGuiTabItemFlags_SetSelected
                        : ImGuiTabItemFlags_None))
            {
                m_ActiveTab = ProjectHubTab::Open;
                RenderOpenTab(editor);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Import",
                    nullptr,
                    m_RequestTabSelection && m_ActiveTab == ProjectHubTab::Import
                        ? ImGuiTabItemFlags_SetSelected
                        : ImGuiTabItemFlags_None))
            {
                m_ActiveTab = ProjectHubTab::Import;
                RenderImportTab(editor);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
            m_RequestTabSelection = false;
        }
        ImGui::PopStyleVar();
        ImGui::End();
    }
}
