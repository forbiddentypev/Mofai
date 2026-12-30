#pragma once

#include "ActionMapPanel.h"
#include "AnimatorPanel.h"
#include "AssetsBrowserPanel.h"
#include "AudioMixerPanel.h"
#include "AssetTreePanel.h"
#include "CinematicsPanel.h"
#include "MofaiTheme.h"
#include "ConsolePanel.h"
#include "CodeEditorPanel.h"
#include "GamePanel.h"
#include "GameProcess.h"
#include "InspectorPanel.h"
#include "MaterialEditorPanel.h"
#include "ObjectCreationWindow.h"
#include "ParticlePreviewPanel.h"
#include "NavigationPanel.h"
#include "ProductionPanel.h"
#include "TerrainPanel.h"
#include "UIEditorPanel.h"
#include "PrimitiveAssets.h"
#include "ProjectHub.h"
#include "UndoHistory.h"
#include "ProjectSettingsPanel.h"
#include "SceneSaveDialog.h"
#include "SceneHierarchyPanel.h"
#include "ViewportPanel.h"
#include "ViewportRenderer.h"

#include <Project/Project.h>
#include <Runtime/SceneRuntime.h>
#include <UI/UI.h>
#include <Scripting/Scripting.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Mofai
{
    class Input;
}

namespace Mofai::Editor
{
}

namespace Mofai::Editor
{
    enum class PlayState { Editing, Playing, Paused };

    enum class EditorWorkspaceMode
    {
        Mode2D,
        Mode3D,
        Script,
        WorldSpace
    };

    enum class BottomToolTab
    {
        None,
        Cinematic,
        Animator,
        Audio,
        Particles
    };

    enum class FocusedEditorPanel
    {
        None,
        Viewport,
        Hierarchy,
        Inspector,
        AssetsBrowser,
        CodeEditor,
        Other
    };

    enum class ClipboardContentKind
    {
        None,
        Entities,
        Asset
    };

    // Editor tools borrow the Scene and UI layer. They do not own application or rendering systems.
    class Editor
    {
    public:
        Editor();
        ~Editor();

        void SetActiveScene(Scene* scene) noexcept;
        [[nodiscard]] PlayState GetPlayState() const noexcept { return m_PlayState; }
        [[nodiscard]] Scene* GetActiveScene() noexcept { return m_ActiveScene; }
        // Independent scene documents opened in editor tabs.
        [[nodiscard]] std::size_t GetSceneDocumentCount() const noexcept
        {
            return m_SceneDocuments.size();
        }
        [[nodiscard]] std::size_t GetActiveSceneDocumentIndex() const noexcept;
        [[nodiscard]] std::string GetSceneDocumentTitle(std::size_t index) const;
        [[nodiscard]] bool IsSceneDocumentModified(std::size_t index) const noexcept;
        [[nodiscard]] bool IsActiveSceneModified() const noexcept;
        [[nodiscard]] bool IsEntityVisible(Entity entity) const noexcept;
        void SetEntityVisible(Entity entity, bool visible) noexcept;
        [[nodiscard]] Scene* GetSceneDocumentScene(std::size_t index) noexcept;
        [[nodiscard]] const Scene* GetSceneDocumentScene(std::size_t index) const noexcept;
        // Creates an empty scene document in a new active tab.
        [[nodiscard]] bool NewScene(std::string* error = nullptr);
        // Opens a scene file in an independent tab (or focuses its existing tab).
        [[nodiscard]] bool OpenSceneInNewTab(const std::filesystem::path& file, std::string* error = nullptr);
        // Copies an external scene file into the active project and opens it in a new tab.
        [[nodiscard]] bool ImportScene(const std::filesystem::path& file, std::string* error = nullptr);
        // Switches to another scene document, preserving each document's selection and undo history.
        [[nodiscard]] bool SwitchToSceneDocument(std::size_t index, std::string* error = nullptr);
        // Closes one scene document. Modified documents require discardChanges=true; the UI prompts instead.
        [[nodiscard]] bool CloseSceneDocument(
            std::size_t index,
            bool discardChanges = false,
            std::string* error = nullptr);
        [[nodiscard]] bool HasPendingSceneClosePrompt() const noexcept
        {
            return m_PendingCloseDocumentId != 0;
        }
        // Opens the contextual Project Settings panel (Project -> Settings).
        void OpenProjectSettingsPanel() noexcept;
        [[nodiscard]] ProjectSettingsPanel* GetProjectSettingsPanel() noexcept
        {
            return m_ProjectSettingsPanel.get();
        }
        [[nodiscard]] const ProjectSettingsPanel* GetProjectSettingsPanel() const noexcept
        {
            return m_ProjectSettingsPanel.get();
        }
        // Supplies the host application's low-level input used by Action Maps in Play Mode.
        void SetInput(const Input* input) noexcept { m_Input = input; }
        [[nodiscard]] bool StartPlay(std::string* error = nullptr);
        void PausePlay();
        void StopPlay() noexcept;
        void TickPlay(float seconds);
        void DrawPlayScene(int width, int height);
        [[nodiscard]] bool OpenScene(const std::filesystem::path& file, std::string* error = nullptr);
        // Saves to the current scene file. Untitled scenes require SaveSceneAs or the save dialog.
        [[nodiscard]] bool SaveScene(std::string* error = nullptr);
        // Saves to an explicit project-contained destination (relative to project root or absolute).
        // Missing parent directories are created on demand and the .scene extension is added if omitted.
        // The legacy overload automatically registers the destination as Primary Scene when the
        // project has no Primary Scene yet (preserving older workflows).
        [[nodiscard]] bool SaveSceneAs(
            const std::filesystem::path& destination,
            std::string* error = nullptr);
        // Explicit Primary Scene choice: setAsPrimary registers/updates the project's Primary Scene
        // to the destination; false preserves the configured Primary Scene, except that saving the
        // existing Primary Scene under a new name/location updates its path so the reference stays valid.
        [[nodiscard]] bool SaveSceneAs(
            const std::filesystem::path& destination,
            bool setAsPrimary,
            std::string* error = nullptr);
        // Keeps the open scene path and Primary Scene reference synchronized after a project asset
        // is renamed or moved through the Content Browser.
        void HandleAssetPathMoved(
            const std::filesystem::path& oldRelative,
            const std::filesystem::path& newRelative);
        void RequestSaveSceneDialog();
        void CloseSceneSaveDialog() noexcept;
        [[nodiscard]] SceneSaveDialog& GetSceneSaveDialog() noexcept { return m_SceneSaveDialog; }
        [[nodiscard]] const SceneSaveDialog& GetSceneSaveDialog() const noexcept { return m_SceneSaveDialog; }
        // Transient no-.mofai asset root mode for tests and tools.
        [[nodiscard]] bool SetProjectRoot(const std::filesystem::path& root, std::string* error = nullptr);
        [[nodiscard]] bool CreateProject(
            const std::filesystem::path& location,
            std::string_view projectName,
            std::string* error = nullptr);
        [[nodiscard]] bool CreateProject(
            const std::filesystem::path& location,
            std::string_view projectName,
            const ProjectCreationOptions& options,
            std::string* error = nullptr);
        [[nodiscard]] bool UpdateProjectSettings(
            const ProjectSettings& settings,
            std::string* error = nullptr);
        // Resolves configured/detected resource locations for the active project (or transient root).
        [[nodiscard]] ProjectResourceLocations GetProjectLocations() const;
        [[nodiscard]] bool OpenProject(
            const std::filesystem::path& projectFile,
            std::string* error = nullptr);
        [[nodiscard]] bool OpenProject(
            const std::filesystem::path& projectFile,
            const ProjectOpenOptions& options,
            std::string* error = nullptr);
        [[nodiscard]] bool HasPendingVersionMismatch() const noexcept
        {
            return m_HasPendingVersionMismatch;
        }
        [[nodiscard]] const std::filesystem::path& GetPendingVersionMismatchProject() const noexcept
        {
            return m_PendingVersionMismatchProject;
        }
        [[nodiscard]] const EngineVersionCheck& GetPendingVersionMismatch() const noexcept
        {
            return m_PendingVersionMismatch;
        }
        void ClearPendingVersionMismatch() noexcept
        {
            m_HasPendingVersionMismatch = false;
            m_PendingVersionMismatchProject.clear();
            m_PendingVersionMismatch = {};
        }
        [[nodiscard]] bool ImportFolder(
            const std::filesystem::path& folder,
            std::string_view projectName = {},
            std::string* error = nullptr);
        void CloseProject();
        // Creates the Project Hub on demand when visible; hiding keeps the instance alive.
        void ShowProjectHub(bool visible = true) noexcept;
        [[nodiscard]] bool IsProjectHubVisible() const noexcept;
        void SetNativeWindowHandle(void* handle) noexcept;
        [[nodiscard]] void* GetNativeWindowHandle() const noexcept { return m_NativeWindowHandle; }
        [[nodiscard]] ProjectHub* GetProjectHub() noexcept { return m_ProjectHub.get(); }
        [[nodiscard]] const ProjectHub* GetProjectHub() const noexcept { return m_ProjectHub.get(); }
        [[nodiscard]] ProjectHub& GetOrCreateProjectHub();
        // Destroys the Project Hub once a Create/Open/Import operation has completed successfully.
        void PollProjectHubLifecycle() noexcept;
        // Applies a completed native Open/Import Scene dialog result on the main thread.
        [[nodiscard]] bool HasActiveProject() const noexcept;
        [[nodiscard]] bool IsTransientProjectRoot() const noexcept;
        [[nodiscard]] Project* GetActiveProject() noexcept;
        [[nodiscard]] const Project* GetActiveProject() const noexcept;
        [[nodiscard]] AssetRegistry* GetAssetRegistry() noexcept;
        [[nodiscard]] const AssetRegistry* GetAssetRegistry() const noexcept;
        [[nodiscard]] std::filesystem::path GetProjectRoot() const;
        [[nodiscard]] bool SetLayoutFile(const std::filesystem::path& path, std::string* error = nullptr);
        [[nodiscard]] static std::filesystem::path GetDefaultLayoutFilePath();
        void AddConsoleMessage(std::string message);
        void PrepareFrame(const UI::ImGuiLayer& ui);
        void Render(
            const UI::ImGuiLayer& ui,
            RenderTargetView viewportImage = {},
            RenderTargetView gameImage = {},
            float deltaSeconds = 0.0f);
        [[nodiscard]] bool InitializeViewportRenderer(Renderer& renderer, std::string* error = nullptr);
        [[nodiscard]] bool InitializeViewportRenderer(
            Renderer& renderer,
            const ViewportEnvironmentSettings& settings,
            std::string* error = nullptr);
        void ShutdownViewportRenderer(Renderer& renderer) noexcept;
        [[nodiscard]] bool IsViewportRendererInitialized() const noexcept
        {
            return m_ViewportRenderer.IsInitialized();
        }
        [[nodiscard]] bool RenderViewport(
            Renderer& renderer,
            RenderTargetHandle target,
            std::string* error = nullptr);
        [[nodiscard]] bool IsPhysicsDebugVisible() const noexcept { return m_ShowPhysicsDebug; }
        void SetPhysicsDebugVisible(bool visible) noexcept { m_ShowPhysicsDebug = visible; }
        [[nodiscard]] bool IsCameraPreviewVisible() const noexcept { return m_ShowCameraPreview; }
        void SetCameraPreviewVisible(bool visible) noexcept { m_ShowCameraPreview = visible; }
        [[nodiscard]] ViewportRenderMode GetViewportRenderMode() const noexcept
        {
            return m_ViewportRenderer.GetRenderMode();
        }
        void SetViewportRenderMode(ViewportRenderMode mode) noexcept
        {
            m_ViewportRenderer.SetRenderMode(mode);
        }
        [[nodiscard]] bool AreViewportShadowsEnabled() const noexcept
        {
            return m_ViewportRenderer.AreShadowsEnabled();
        }
        void SetViewportShadowsEnabled(bool enabled) noexcept
        {
            m_ViewportRenderer.SetShadowsEnabled(enabled);
        }
        [[nodiscard]] bool IsViewportGridVisible() const noexcept
        {
            return m_ViewportRenderer.IsGridVisible();
        }
        void SetViewportGridVisible(bool visible) noexcept
        {
            m_ViewportRenderer.SetShowGrid(visible);
        }
        [[nodiscard]] bool IsViewportSkyVisible() const noexcept
        {
            return m_ViewportRenderer.IsSkyVisible();
        }
        void SetViewportSkyVisible(bool visible) noexcept
        {
            m_ViewportRenderer.SetShowSky(visible);
        }
        [[nodiscard]] bool IsViewportGroundVisible() const noexcept
        {
            return m_ViewportRenderer.IsGroundVisible();
        }
        void SetViewportGroundVisible(bool visible) noexcept
        {
            m_ViewportRenderer.SetShowGround(visible);
        }
        [[nodiscard]] float GetViewportFovDegrees() const noexcept;
        void SetViewportFovDegrees(float degrees) noexcept;
        [[nodiscard]] Entity GetSelectedCameraEntity() const noexcept;

        [[nodiscard]] Entity GetSelection() const noexcept { return m_Selection; }
        [[nodiscard]] const std::vector<Entity>& GetSelectedEntities() const noexcept
        {
            return m_SelectedEntities;
        }
        [[nodiscard]] bool IsSelected(Entity entity) const noexcept;
        // An empty entity clears selection. Invalid entities leave it unchanged.
        [[nodiscard]] bool SetSelection(Entity entity) noexcept;
        // Replaces the multi-selection; invalid entities are ignored and order is preserved.
        [[nodiscard]] bool SetSelectedEntities(std::vector<Entity> entities) noexcept;
        [[nodiscard]] bool AddToSelection(Entity entity, bool makePrimary = false) noexcept;
        [[nodiscard]] bool ToggleSelection(Entity entity) noexcept;
        void ClearSelection() noexcept;
        // Deletes every selected entity (children are promoted to roots by Scene semantics).
        [[nodiscard]] bool DeleteSelected(std::string* error = nullptr);
        // Duplicates selected roots and their children; duplicated roots become selected.
        [[nodiscard]] bool DuplicateSelected(std::string* error = nullptr);
        [[nodiscard]] bool DuplicateEntity(Entity entity, Entity& duplicate, std::string* error = nullptr);

        // Panel-aware clipboard and shortcut actions.
        void SetFocusedPanel(FocusedEditorPanel panel) noexcept { m_FocusedPanel = panel; }
        [[nodiscard]] FocusedEditorPanel GetFocusedPanel() const noexcept { return m_FocusedPanel; }
        [[nodiscard]] ClipboardContentKind GetClipboardKind() const noexcept { return m_ClipboardKind; }
        [[nodiscard]] bool HasClipboardEntities() const noexcept
        {
            return m_ClipboardKind == ClipboardContentKind::Entities && !m_ClipboardEntities.empty();
        }
        [[nodiscard]] bool HasClipboardAsset() const noexcept
        {
            return m_ClipboardKind == ClipboardContentKind::Asset && m_ClipboardAssetId.IsValid();
        }
        [[nodiscard]] bool CopySelectedEntities(std::string* error = nullptr);
        [[nodiscard]] bool PasteEntities(Entity parent = {}, std::string* error = nullptr);
        [[nodiscard]] bool CopyAsset(const AssetId& assetId, std::string* error = nullptr);
        [[nodiscard]] bool PasteAsset(
            const std::filesystem::path& destinationFolder,
            AssetId* outNewAssetId = nullptr,
            std::string* error = nullptr);
        [[nodiscard]] bool HandleCopyShortcut(std::string* error = nullptr);
        [[nodiscard]] bool HandlePasteShortcut(std::string* error = nullptr);

        // Reusable scene instancing / composition.
        [[nodiscard]] bool InstantiateScene(
            const std::filesystem::path& scenePath,
            Entity parent = {},
            Entity* outInstanceRoot = nullptr,
            std::string* error = nullptr);
        [[nodiscard]] bool RefreshSceneInstance(Entity instanceRoot, std::string* error = nullptr);
        [[nodiscard]] bool RefreshAllSceneInstances(
            bool forceAll = false,
            std::size_t* outRefreshed = nullptr,
            std::string* error = nullptr);
        [[nodiscard]] bool UnpackSceneInstance(Entity instanceRoot, std::string* error = nullptr);
        [[nodiscard]] bool OpenInstanceSourceScene(Entity instanceRoot, std::string* error = nullptr);

        [[nodiscard]] bool CanUndo() const noexcept { return m_History.CanUndo(); }
        [[nodiscard]] bool CanRedo() const noexcept { return m_History.CanRedo(); }
        [[nodiscard]] const std::string& GetUndoLabel() const noexcept { return m_History.GetUndoLabel(); }
        [[nodiscard]] const std::string& GetRedoLabel() const noexcept { return m_History.GetRedoLabel(); }
        [[nodiscard]] bool Undo(std::string* error = nullptr);
        [[nodiscard]] bool Redo(std::string* error = nullptr);
        void ClearUndoHistory() noexcept;
        // Records an already-applied change relative to the last history baseline.
        void NotifySceneChanged(std::string label);
        // Marks an in-progress edit; the history entry is committed once widgets release.
        void NotifySceneChangedDeferred(std::string label);
        [[nodiscard]] std::string CaptureSceneSnapshot() const;
        // Creates a primitive-backed entity in Edit Mode, generating and registering project assets on demand.
        [[nodiscard]] bool CreatePrimitive(PrimitiveType type, std::string* error = nullptr);
        // Creates a scene object or hierarchy for every mesh in a registered model asset and selects the root.
        [[nodiscard]] bool SpawnModel(const AssetId& modelAsset, std::string* error = nullptr);
        // Creates an empty scene entity in Edit Mode without requiring a project or model assets.
        [[nodiscard]] bool CreateEmptyEntity(std::string* error = nullptr);
        // Creates a Camera3D entity with a Transform and CameraComponent in Edit Mode. The first
        // camera in a scene becomes Primary automatically; later cameras start non-primary.
        [[nodiscard]] bool CreateCamera3D(std::string* error = nullptr);
        // Drops the editor preview runtime so material/asset edits are reflected in the viewport.
        void NotifyMaterialChanged() noexcept;
        // Assigns a registered material asset to an entity in Edit Mode (undoable).
        [[nodiscard]] bool AssignMaterialToEntity(
            Entity entity,
            const AssetId& materialAsset,
            std::string* error = nullptr);
        // Clones an entity's current material into a new unique .artmat asset and assigns it (undoable).
        [[nodiscard]] bool MakeMaterialUniqueForEntity(
            Entity entity,
            AssetId* outNewMaterial = nullptr,
            const MaterialFileData* overrideData = nullptr,
            std::string* error = nullptr);
        void ShowObjectCreationWindow() noexcept { m_ObjectCreationWindow.Open(); }
        void HideObjectCreationWindow() noexcept { m_ObjectCreationWindow.Close(); }
        [[nodiscard]] bool IsObjectCreationWindowOpen() const noexcept
        {
            return m_ObjectCreationWindow.IsOpen();
        }
        [[nodiscard]] ObjectCreationWindow& GetObjectCreationWindow() noexcept
        {
            return m_ObjectCreationWindow;
        }
        [[nodiscard]] const ObjectCreationWindow& GetObjectCreationWindow() const noexcept
        {
            return m_ObjectCreationWindow;
        }
        [[nodiscard]] const std::vector<std::string>& GetConsoleMessages() const noexcept
        {
            return m_ConsoleMessages;
        }
        // C++ Editor is created on demand; GetCodeEditorPanel returns null until then.
        [[nodiscard]] CodeEditorPanel& GetOrCreateCodeEditorPanel();
        [[nodiscard]] CodeEditorPanel* GetCodeEditorPanel() noexcept { return m_CodeEditorPanel.get(); }
        [[nodiscard]] const CodeEditorPanel* GetCodeEditorPanel() const noexcept
        {
            return m_CodeEditorPanel.get();
        }
        [[nodiscard]] bool OpenSourceFile(
            const std::filesystem::path& path,
            std::string* error = nullptr);
        [[nodiscard]] bool OpenSourceAtLocation(
            const std::filesystem::path& path,
            int line,
            int column = 1,
            std::string* error = nullptr);
        // Destroys the C++ Editor instance once it is closed with no open documents.
        void PollEditorPanelLifecycle() noexcept;
        // Game Panel is created only when a project build is invoked.
        [[nodiscard]] GamePanel* GetGamePanel() noexcept { return m_GamePanel.get(); }
        [[nodiscard]] const GamePanel* GetGamePanel() const noexcept { return m_GamePanel.get(); }
        [[nodiscard]] bool HasGamePanel() const noexcept { return m_GamePanel != nullptr; }
        [[nodiscard]] const std::vector<Scripting::BuildDiagnostic>& GetBuildDiagnostics() const noexcept
        {
            return m_BuildDiagnostics;
        }
        [[nodiscard]] bool IsBuildInProgress() const noexcept { return m_BuildInProgress; }
        void TriggerProjectBuild();
        // Launches the latest successfully built project executable with the active .mofai path.
        // Never rebuilds and reports missing, outdated, or failed executables without blocking.
        [[nodiscard]] bool PlayProject(std::string* error = nullptr);
        // Terminates the game process launched by PlayProject, if one is running.
        void StopProject();
        [[nodiscard]] bool IsGameRunning();
        [[nodiscard]] bool HasBuildMetadata() const noexcept { return m_HasBuildMetadata; }
        [[nodiscard]] const Scripting::ProjectBuildMetadata& GetBuildMetadata() const noexcept
        {
            return m_BuildMetadata;
        }
        [[nodiscard]] const std::filesystem::path& GetLastBuiltExecutable() const noexcept
        {
            return m_BuildMetadata.Executable;
        }
        [[nodiscard]] bool WasLastBuildSuccessful() const noexcept { return m_LastBuildSuccessful; }
        [[nodiscard]] const std::string& GetLastBuildError() const noexcept { return m_LastBuildError; }
        [[nodiscard]] bool IsProjectBuildOutdated() const;
        [[nodiscard]] bool SetPanelVisible(std::string_view panelName, bool visible) noexcept;
        [[nodiscard]] bool IsPanelVisible(std::string_view panelName) const noexcept;
        [[nodiscard]] EditorWorkspaceMode GetWorkspaceMode() const noexcept { return m_WorkspaceMode; }
        void SetWorkspaceMode(EditorWorkspaceMode mode) noexcept;
        [[nodiscard]] BottomToolTab GetActiveBottomTool() const noexcept { return m_ActiveBottomTool; }
        void SetActiveBottomTool(BottomToolTab tab) noexcept;
        void ToggleBottomTool(BottomToolTab tab) noexcept;
        [[nodiscard]] bool IsViewportMaximized() const noexcept { return m_ViewportMaximized; }
        void SetViewportMaximized(bool maximized) noexcept { m_ViewportMaximized = maximized; }
        void ToggleViewportMaximize() noexcept { m_ViewportMaximized = !m_ViewportMaximized; }
        [[nodiscard]] ActionMapPanel& GetActionMapPanel() noexcept { return m_ActionMapPanel; }
        [[nodiscard]] const ActionMapPanel& GetActionMapPanel() const noexcept { return m_ActionMapPanel; }
        // Opens the Project -> Action Map panel, optionally starting the New Action Map dialog.
        void OpenActionMapPanel(bool createNew = false) noexcept;
        // Opens the Action Map panel on a specific registered action map asset.
        void OpenActionMapAsset(const AssetId& actionMapAsset) noexcept;
        void ResetLayout() noexcept;
        [[nodiscard]] std::pair<int, int> GetViewportRenderSize() const noexcept;
        [[nodiscard]] std::pair<int, int> GetGameRenderSize() const noexcept;
        [[nodiscard]] ViewportController& GetViewportController() noexcept { return m_ViewportController; }
        [[nodiscard]] const ViewportController& GetViewportController() const noexcept { return m_ViewportController; }
        [[nodiscard]] ViewportPanel& GetViewportPanel() noexcept { return m_ViewportPanel; }
        [[nodiscard]] const ViewportPanel& GetViewportPanel() const noexcept { return m_ViewportPanel; }
        [[nodiscard]] const EditorCamera& GetViewportCamera() const noexcept
        {
            return m_ViewportController.GetCamera();
        }
        [[nodiscard]] const Math::Matrix4& GetViewportViewMatrix() const noexcept
        {
            return m_ViewportController.GetCamera().GetViewMatrix();
        }
        [[nodiscard]] const Math::Matrix4& GetViewportProjectionMatrix() const noexcept
        {
            return m_ViewportController.GetCamera().GetProjectionMatrix();
        }
        [[nodiscard]] bool IsViewportInteracting() const noexcept
        {
            return m_ViewportController.IsInteracting();
        }
        [[nodiscard]] bool WasViewportEscapeConsumed() const noexcept
        {
            return m_ViewportController.WasEscapeConsumed();
        }

    private:
        struct SceneDocument
        {
            std::uint64_t Id = 0;
            std::unique_ptr<Scene> OwnedScene;
            Scene* ExternalScene = nullptr;
            std::filesystem::path FilePath;
            std::string Title;
            bool Modified = false;
            std::string SavedSnapshot;
            Entity Selection;
            std::vector<Entity> SelectedEntities;
            std::vector<Entity> HiddenEntities;
            EditorCamera Camera;
            bool HasCameraState = false;
            ViewportRenderMode RenderMode = ViewportRenderMode::Lit;
            bool ShadowsEnabled = true;
            bool GridVisible = true;
            bool SkyVisible = true;
            bool GroundVisible = true;
            bool PhysicsDebugVisible = false;
            bool CameraPreviewVisible = false;
            bool HasViewportState = false;
            UndoHistory History;
            std::string HistoryBaseline;
            std::vector<std::uint32_t> HistoryBaselineSelection;
            bool UndoTransactionActive = false;
            std::string UndoTransactionBefore;
            std::vector<std::uint32_t> UndoTransactionSelection;
            std::string PendingHistoryLabel;

            [[nodiscard]] Scene* GetScene() const noexcept
            {
                return ExternalScene ? ExternalScene : OwnedScene.get();
            }
            [[nodiscard]] bool IsExternal() const noexcept { return ExternalScene != nullptr; }
        };

        enum class PrimarySceneSaveMode
        {
            LegacyAutoWhenUnset,
            PreserveExisting,
            SetAsPrimary
        };

        void LoadProjectScene();
        [[nodiscard]] SceneDocument* FindSceneDocument(std::uint64_t id) noexcept;
        [[nodiscard]] const SceneDocument* FindSceneDocument(std::uint64_t id) const noexcept;
        [[nodiscard]] std::size_t FindSceneDocumentIndex(std::uint64_t id) const noexcept;
        [[nodiscard]] std::size_t FindSceneDocumentByPath(const std::filesystem::path& file) const noexcept;
        SceneDocument& AddOwnedDocument(
            std::unique_ptr<Scene> scene,
            std::string title,
            const std::filesystem::path& filePath = {});
        SceneDocument& AddExternalDocument(Scene* scene);
        void StoreActiveDocumentState();
        void LoadActiveDocumentState(SceneDocument& document);
        void ActivateSceneDocument(SceneDocument& document, bool storeCurrent);
        void ResetActiveDocumentFields() noexcept;
        void ClearSceneDocuments() noexcept;
        [[nodiscard]] std::filesystem::path ResolveSceneFilePath(const std::filesystem::path& file) const;
        [[nodiscard]] bool OpenSceneDocument(const std::filesystem::path& file, std::string* error);
        void RefreshActiveDocumentDirtyFromSnapshot();
        void MarkActiveDocumentDirty() noexcept;
        void SyncActiveDocumentFilePath(const std::filesystem::path& file);
        [[nodiscard]] std::string CaptureSceneSnapshotFor(const Scene& scene) const;
        void RenderSceneTabBar();
        void RenderMainToolbar();
        void RenderBottomTabBar();
        void RenderStatusBar();
        void RenderAboutDialog();
        void SyncActiveBottomToolFromPanels() noexcept;
        [[nodiscard]] EditorPanel* FindBottomToolPanel(BottomToolTab tab) noexcept;
        void RenderSceneClosePrompt();
        void RenderSceneFileDialog();
        void RequestCloseSceneDocument(std::size_t index);
        void RequestSceneFileDialog(bool import);
        [[nodiscard]] bool SaveDocumentForClose(SceneDocument& document);
        [[nodiscard]] bool SaveSceneToFile(const std::filesystem::path& file, std::string* error);
        [[nodiscard]] bool SaveSceneAsInternal(
            const std::filesystem::path& destination,
            PrimarySceneSaveMode primaryMode,
            std::string* error);
        void RenderSceneSaveDialog();
        void RenderDockspace();
        void PollBuildCompletion();
        void PollGameProcess();
        void RefreshBuildMetadata();
        void ResetBuildMetadata();
        void BuildDockLayout(bool reset);
        void NormalizeSelection() noexcept;
        [[nodiscard]] std::vector<std::uint32_t> CollectSelectionIndices() const;
        void RestoreSelectionFromIndices(const std::vector<std::uint32_t>& indices) noexcept;
        void SyncHistoryBaseline() noexcept;
        void FlushPendingSceneChange();
        [[nodiscard]] bool ApplySceneSnapshot(const std::string& snapshot, std::string* error);
        void BeginUndoTransaction() noexcept;
        void CommitUndoTransaction(std::string label);
        void CancelUndoTransaction() noexcept;
        [[nodiscard]] Entity DuplicateEntitySubtree(Scene& scene, Entity source, Entity parent);
        [[nodiscard]] bool IsDescendantOfAnySelected(Entity entity) const;
        GamePanel& EnsureGamePanel();
        [[nodiscard]] EditorPanel* FindPanel(std::string_view panelName) noexcept;
        [[nodiscard]] const EditorPanel* FindPanel(std::string_view panelName) const noexcept;
        void MarkProjectHubCloseRequested() noexcept;
        [[nodiscard]] std::pair<int, int> ToPixelSize(PanelSize size) const noexcept;
        void LogProjectWarnings(const Project& project);

        const Input* m_Input = nullptr;
        Scene* m_ActiveScene = nullptr;
        Scene* m_EditScene = nullptr;
        std::unique_ptr<Scene> m_PlayScene;
        std::unique_ptr<SceneRuntime> m_PlayRuntime;
        std::unique_ptr<SceneRuntime> m_EditRuntime;
        float m_PreviewRetry = 0;
        bool m_PreviewErrorReported = false;
        PlayState m_PlayState = PlayState::Editing;
        Entity m_EditSelection;
        std::vector<Entity> m_EditSelectedEntities;
        float m_PlayAccumulator = 0;
        std::filesystem::path m_SceneFile;
        std::vector<std::unique_ptr<SceneDocument>> m_SceneDocuments;
        SceneDocument* m_ActiveDocument = nullptr;
        std::uint64_t m_NextSceneDocumentId = 1;
        std::uint64_t m_PendingCloseDocumentId = 0;
        std::uint64_t m_CloseAfterSaveDocumentId = 0;
        bool m_ClosePromptRequested = false;
        SceneSaveDialog m_SceneSaveDialog;
        std::string m_SceneSaveDialogError;
        char m_NewSceneFolderName[128]{};
        Entity m_Selection;
        std::vector<Entity> m_SelectedEntities;
        FocusedEditorPanel m_FocusedPanel = FocusedEditorPanel::None;
        ClipboardContentKind m_ClipboardKind = ClipboardContentKind::None;
        std::string m_ClipboardEntities;
        AssetId m_ClipboardAssetId;
        std::filesystem::path m_ClipboardAssetRelativePath;
        UndoHistory m_History;
        std::string m_HistoryBaseline;
        std::vector<std::uint32_t> m_HistoryBaselineSelection;
        bool m_UndoTransactionActive = false;
        std::string m_UndoTransactionBefore;
        std::vector<std::uint32_t> m_UndoTransactionSelection;
        std::string m_PendingHistoryLabel;
        std::filesystem::path m_LayoutFile;
        std::string m_LayoutFileUtf8;
        ProjectManager m_ProjectManager;
        bool m_HasPendingVersionMismatch = false;
        std::filesystem::path m_PendingVersionMismatchProject;
        EngineVersionCheck m_PendingVersionMismatch;
        AssetRegistry m_TransientRegistry;
        std::unique_ptr<ProjectHub> m_ProjectHub;
        bool m_ProjectHubCloseRequested = false;
        void* m_NativeWindowHandle = nullptr;
        std::vector<std::string> m_ConsoleMessages;
        std::vector<Scripting::BuildDiagnostic> m_BuildDiagnostics;
        std::future<Scripting::BuildResult> m_ActiveBuild;
        bool m_BuildInProgress = false;
        bool m_LastBuildSuccessful = false;
        std::string m_LastBuildError;
        Scripting::ProjectBuildMetadata m_BuildMetadata;
        bool m_HasBuildMetadata = false;
        GameProcess m_GameProcess;

        ViewportPanel m_ViewportPanel;
        std::unique_ptr<GamePanel> m_GamePanel;
        ViewportController m_ViewportController;
        ViewportRenderer m_ViewportRenderer;
        Renderer* m_ActiveRenderer = nullptr;
        SceneHierarchyPanel m_SceneHierarchyPanel;
        ObjectCreationWindow m_ObjectCreationWindow;
        AssetTreePanel m_AssetTreePanel;
        InspectorPanel m_InspectorPanel;
        AssetsBrowserPanel m_AssetsBrowserPanel;
        ActionMapPanel m_ActionMapPanel;
        ConsolePanel m_ConsolePanel;
        std::unique_ptr<ProjectSettingsPanel> m_ProjectSettingsPanel;
        AudioMixerPanel m_AudioMixerPanel;
        ParticlePreviewPanel m_ParticlePreviewPanel;
        NavigationPanel m_NavigationPanel;
        TerrainPanel m_TerrainPanel;
        MaterialEditorPanel m_MaterialEditorPanel;
        AnimatorPanel m_AnimatorPanel;
        UIEditorPanel m_UIEditorPanel;
        CinematicsPanel m_CinematicsPanel;
        ProductionPanel m_ProductionPanel;
        std::unique_ptr<CodeEditorPanel> m_CodeEditorPanel;
        unsigned int m_CodeEditorDockId = 0;
        unsigned int m_GameDockId = 0;
        unsigned int m_ProjectSettingsDockId = 0;
        unsigned int m_BottomToolDockId = 0;
        unsigned int m_BottomLeftDockId = 0;
        EditorWorkspaceMode m_WorkspaceMode = EditorWorkspaceMode::Mode3D;
        BottomToolTab m_ActiveBottomTool = BottomToolTab::None;
        bool m_ViewportMaximized = false;
        bool m_AboutDialogRequested = false;
        float m_LastDeltaSeconds = 0.0f;
        std::array<EditorPanel*, 16> m_Panels;
        bool m_PanelRenderInProgress = false;
        bool m_SceneFileDialogImport = false;
        bool m_ScenePathModalRequested = false;
        bool m_ScenePathModalImport = false;
        char m_SceneDialogPath[512]{};
        std::string m_SceneDialogError;
        PanelSize m_ViewportContentSize;
        PanelSize m_GameContentSize;
        float m_FramebufferScaleX = 1.0f;
        float m_FramebufferScaleY = 1.0f;
        bool m_ResetLayoutRequested = false;
        bool m_ShowPhysicsDebug = false;
        bool m_ShowCameraPreview = false;
    };
}
