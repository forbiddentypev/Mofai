#include "Editor.h"
#include "EditorSelection.h"
#include "EditorTheme.h"
#include "MaterialAuthoring.h"

#include <Core/EngineVersion.h>
#include <Runtime/RuntimeComponents.h>
#include <Input/Input.h>
#include <Scene/CameraUtils.h>
#include <Scene/SceneInstancing.h>
#include <Project/ProjectLayout.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <system_error>
#include <sstream>
#include <cmath>
#include <utility>

namespace Mofai::Editor
{
    namespace
    {
        constexpr const char* DockspaceName = "MofaiEditorDockspace";
        // Increment when the default dock layout changes so persisted layouts migrate once.
        constexpr const char* LayoutSchemaVersion = "6";
        constexpr const char* LayoutVersionSuffix = ".version";


        std::filesystem::path EnvironmentPath(const char* variable)
        {
            const char* value = std::getenv(variable);
            return value && *value ? std::filesystem::path{value} : std::filesystem::path{};
        }

        std::filesystem::path LayoutVersionPath(const std::filesystem::path& layoutFile)
        {
            std::filesystem::path versionFile = layoutFile;
            versionFile += LayoutVersionSuffix;
            return versionFile;
        }

        Transform RelativeModelTransform(const Transform& rootWorld, const Transform& meshWorld)
        {
            return TransformFromMatrix(glm::inverse(rootWorld.GetMatrix()) * meshWorld.GetMatrix());
        }
    }

    Editor::Editor()
        : m_Panels{
            &m_ViewportPanel,
            &m_SceneHierarchyPanel,
            &m_AssetTreePanel,
            &m_InspectorPanel,
            &m_AssetsBrowserPanel,
            &m_ConsolePanel,
            &m_AudioMixerPanel,
            &m_ParticlePreviewPanel,
            &m_NavigationPanel,
            &m_TerrainPanel,
            &m_ActionMapPanel,
            &m_MaterialEditorPanel,
            &m_AnimatorPanel,
            &m_UIEditorPanel,
            &m_CinematicsPanel,
            &m_ProductionPanel
        }
    {
        m_NavigationPanel.SetOpen(false);
        m_ProductionPanel.SetOpen(false);
        // Resting workspace matches Agent/NewEditor.webp: only Viewport, Hierarchy,
        // Inspector, Asset Browser, and Console are open by default.
        // Bottom editor tools open on demand via the bottom tab bar to the right of
        // Asset Browser / Console without duplicating panels.
        m_MaterialEditorPanel.SetOpen(false);
        m_TerrainPanel.SetOpen(false);
        m_AnimatorPanel.SetOpen(false);
        m_UIEditorPanel.SetOpen(false);
        m_ParticlePreviewPanel.SetOpen(false);
        m_AudioMixerPanel.SetOpen(false);
        m_CinematicsPanel.SetOpen(false);
        // The Asset Tree and Action Map are opt-in panels.
        m_AssetTreePanel.SetOpen(false);
        m_ActionMapPanel.SetOpen(false);
    }

    Editor::~Editor()
    {
        StopProject();
        StopPlay();
        m_EditRuntime.reset();
        if (m_ActiveRenderer)
        {
            m_AssetsBrowserPanel.ReleaseGraphicsResources(*m_ActiveRenderer);
            m_InspectorPanel.ReleaseGraphicsResources(*m_ActiveRenderer);
        }
        else
        {
            m_AssetsBrowserPanel.ReleaseGraphicsResources();
            m_InspectorPanel.ReleaseGraphicsResources();
        }
    }

    void Editor::SetActiveScene(Scene* scene) noexcept
    {
        StopPlay();
        m_EditRuntime.reset();
        m_ViewportController.CancelInteraction();
        m_ObjectCreationWindow.Close();
        m_EditScene = m_ActiveScene = scene;
        m_SceneFile.clear();
        m_Selection = {};
        m_SelectedEntities.clear();
        ClearUndoHistory();
        SyncHistoryBaseline();
        ClearSceneDocuments();
        if (scene)
        {
            SceneDocument& document = AddExternalDocument(scene);
            m_ActiveDocument = &document;
        }
    }

    std::size_t Editor::GetActiveSceneDocumentIndex() const noexcept
    {
        return m_ActiveDocument ? FindSceneDocumentIndex(m_ActiveDocument->Id) : static_cast<std::size_t>(-1);
    }

    std::string Editor::GetSceneDocumentTitle(std::size_t index) const
    {
        return index < m_SceneDocuments.size() ? m_SceneDocuments[index]->Title : std::string{};
    }

    bool Editor::IsSceneDocumentModified(std::size_t index) const noexcept
    {
        return index < m_SceneDocuments.size() && m_SceneDocuments[index]->Modified;
    }

    bool Editor::IsActiveSceneModified() const noexcept
    {
        return m_ActiveDocument && m_ActiveDocument->Modified;
    }

    bool Editor::IsEntityVisible(Entity entity) const noexcept
    {
        return !m_ActiveDocument || std::find(m_ActiveDocument->HiddenEntities.begin(),
            m_ActiveDocument->HiddenEntities.end(), entity) == m_ActiveDocument->HiddenEntities.end();
    }

    void Editor::SetEntityVisible(Entity entity, bool visible) noexcept
    {
        if (!m_ActiveDocument || !entity) return;
        auto& hidden = m_ActiveDocument->HiddenEntities;
        const auto found = std::find(hidden.begin(), hidden.end(), entity);
        if (visible && found != hidden.end()) hidden.erase(found);
        else if (!visible && found == hidden.end()) hidden.push_back(entity);
    }

    Scene* Editor::GetSceneDocumentScene(std::size_t index) noexcept
    {
        return index < m_SceneDocuments.size() ? m_SceneDocuments[index]->GetScene() : nullptr;
    }

    const Scene* Editor::GetSceneDocumentScene(std::size_t index) const noexcept
    {
        return index < m_SceneDocuments.size() ? m_SceneDocuments[index]->GetScene() : nullptr;
    }

    Editor::SceneDocument* Editor::FindSceneDocument(std::uint64_t id) noexcept
    {
        for (auto& document : m_SceneDocuments) if (document->Id == id) return document.get();
        return nullptr;
    }

    const Editor::SceneDocument* Editor::FindSceneDocument(std::uint64_t id) const noexcept
    {
        for (const auto& document : m_SceneDocuments) if (document->Id == id) return document.get();
        return nullptr;
    }

    std::size_t Editor::FindSceneDocumentIndex(std::uint64_t id) const noexcept
    {
        for (std::size_t i = 0; i < m_SceneDocuments.size(); ++i) if (m_SceneDocuments[i]->Id == id) return i;
        return static_cast<std::size_t>(-1);
    }

    std::size_t Editor::FindSceneDocumentByPath(const std::filesystem::path& file) const noexcept
    {
        std::error_code ec;
        auto candidate = std::filesystem::weakly_canonical(file, ec);
        if (ec) candidate = file.lexically_normal();
        for (std::size_t i = 0; i < m_SceneDocuments.size(); ++i)
        {
            ec.clear();
            auto path = std::filesystem::weakly_canonical(m_SceneDocuments[i]->FilePath, ec);
            if (ec) path = m_SceneDocuments[i]->FilePath.lexically_normal();
            if (!path.empty() && path == candidate) return i;
        }
        return static_cast<std::size_t>(-1);
    }

    Editor::SceneDocument& Editor::AddOwnedDocument(std::unique_ptr<Scene> scene, std::string title,
        const std::filesystem::path& filePath)
    {
        auto document = std::make_unique<SceneDocument>();
        document->Id = m_NextSceneDocumentId++;
        document->OwnedScene = std::move(scene);
        document->Title = std::move(title);
        document->FilePath = filePath;
        document->HasCameraState = true;
        document->SavedSnapshot = CaptureSceneSnapshotFor(*document->GetScene());
        document->HistoryBaseline = document->SavedSnapshot;
        SceneDocument& result = *document;
        m_SceneDocuments.push_back(std::move(document));
        return result;
    }

    Editor::SceneDocument& Editor::AddExternalDocument(Scene* scene)
    {
        auto document = std::make_unique<SceneDocument>();
        document->Id = m_NextSceneDocumentId++;
        document->ExternalScene = scene;
        document->Title = "MainScene";
        document->Camera = m_ViewportController.GetCamera(); document->HasCameraState = true;
        document->HistoryBaseline = CaptureSceneSnapshotFor(*scene);
        document->SavedSnapshot = document->HistoryBaseline;
        SceneDocument& result = *document;
        m_SceneDocuments.push_back(std::move(document));
        return result;
    }

    void Editor::ClearSceneDocuments() noexcept
    {
        m_SceneDocuments.clear(); m_ActiveDocument = nullptr; m_PendingCloseDocumentId = 0;
    }

    std::string Editor::CaptureSceneSnapshotFor(const Scene& scene) const
    {
        std::ostringstream output; std::string error;
        return scene.Save(output, &error) ? output.str() : std::string{};
    }

    void Editor::StoreActiveDocumentState()
    {
        if (!m_ActiveDocument) return;
        auto& doc = *m_ActiveDocument;
        doc.Selection = m_Selection; doc.SelectedEntities = m_SelectedEntities;
        doc.Camera = m_ViewportController.GetCamera(); doc.HasCameraState = true;
        doc.RenderMode = m_ViewportRenderer.GetRenderMode();
        doc.ShadowsEnabled = m_ViewportRenderer.AreShadowsEnabled();
        doc.GridVisible = m_ViewportRenderer.IsGridVisible();
        doc.SkyVisible = m_ViewportRenderer.IsSkyVisible();
        doc.GroundVisible = m_ViewportRenderer.IsGroundVisible();
        doc.PhysicsDebugVisible = m_ShowPhysicsDebug;
        doc.CameraPreviewVisible = m_ShowCameraPreview;
        doc.HasViewportState = true;
        doc.History = m_History; doc.HistoryBaseline = m_HistoryBaseline;
        doc.HistoryBaselineSelection = m_HistoryBaselineSelection;
        doc.UndoTransactionActive = m_UndoTransactionActive;
        doc.UndoTransactionBefore = m_UndoTransactionBefore;
        doc.UndoTransactionSelection = m_UndoTransactionSelection;
        doc.PendingHistoryLabel = m_PendingHistoryLabel;
        const std::string now = CaptureSceneSnapshotFor(*m_EditScene);
        doc.Modified = !doc.SavedSnapshot.empty() && now != doc.SavedSnapshot;
    }

    void Editor::LoadActiveDocumentState(SceneDocument& doc)
    {
        m_ActiveDocument = &doc; m_EditScene = doc.GetScene(); m_ActiveScene = m_EditScene;
        m_SceneFile = doc.FilePath; m_Selection = doc.Selection; m_SelectedEntities = doc.SelectedEntities;
        if (doc.HasCameraState) m_ViewportController.GetCamera() = doc.Camera;
        if (doc.HasViewportState)
        {
            m_ViewportRenderer.SetRenderMode(doc.RenderMode);
            m_ViewportRenderer.SetShadowsEnabled(doc.ShadowsEnabled);
            m_ViewportRenderer.SetShowGrid(doc.GridVisible);
            m_ViewportRenderer.SetShowSky(doc.SkyVisible);
            m_ViewportRenderer.SetShowGround(doc.GroundVisible);
            m_ShowPhysicsDebug = doc.PhysicsDebugVisible;
            m_ShowCameraPreview = doc.CameraPreviewVisible;
        }
        m_History = doc.History; m_HistoryBaseline = doc.HistoryBaseline;
        m_HistoryBaselineSelection = doc.HistoryBaselineSelection;
        m_UndoTransactionActive = doc.UndoTransactionActive;
        m_UndoTransactionBefore = doc.UndoTransactionBefore;
        m_UndoTransactionSelection = doc.UndoTransactionSelection;
        m_PendingHistoryLabel = doc.PendingHistoryLabel;
        NormalizeSelection();
    }

    void Editor::ActivateSceneDocument(SceneDocument& doc, bool storeCurrent)
    {
        if (storeCurrent) StoreActiveDocumentState();
        m_EditRuntime.reset(); m_PreviewRetry = 0; m_PreviewErrorReported = false;
        m_ViewportController.CancelInteraction(); m_ObjectCreationWindow.Close();
        LoadActiveDocumentState(doc);
    }

    void Editor::RefreshActiveDocumentDirtyFromSnapshot()
    {
        if (!m_ActiveDocument || !m_EditScene) return;
        m_ActiveDocument->Modified = !m_ActiveDocument->SavedSnapshot.empty() &&
            CaptureSceneSnapshotFor(*m_EditScene) != m_ActiveDocument->SavedSnapshot;
    }

    void Editor::MarkActiveDocumentDirty() noexcept { RefreshActiveDocumentDirtyFromSnapshot(); }

    void Editor::SyncActiveDocumentFilePath(const std::filesystem::path& file)
    {
        if (m_ActiveDocument) { m_ActiveDocument->FilePath = file; m_ActiveDocument->Title = file.stem().string(); }
    }

    bool Editor::NewScene(std::string* error)
    {
        if (m_PlayState != PlayState::Editing) { if (error) *error = "Stop Play Mode before creating a scene."; return false; }
        auto scene = std::make_unique<Scene>();
        auto& doc = AddOwnedDocument(std::move(scene), "Untitled Scene");
        ActivateSceneDocument(doc, true);
        if (error) error->clear(); return true;
    }

    bool Editor::OpenSceneDocument(const std::filesystem::path& file, std::string* error)
    {
        const auto resolved = ResolveSceneFilePath(file);
        const auto existing = FindSceneDocumentByPath(resolved);
        if (existing != static_cast<std::size_t>(-1)) return SwitchToSceneDocument(existing, error);
        RegisterRuntimeComponents(); auto scene = std::make_unique<Scene>(); std::vector<std::string> warnings;
        if (!scene->LoadFromFile(resolved, error, &warnings)) return false;
        std::size_t refreshed = 0;
        std::vector<std::string> refreshWarnings;
        std::string refreshError;
        (void)Mofai::RefreshSceneInstances(*scene, GetProjectRoot(), false, refreshed, &refreshWarnings, &refreshError);
        warnings.insert(warnings.end(), refreshWarnings.begin(), refreshWarnings.end());
        if (!refreshError.empty()) warnings.push_back("Scene instance refresh warning: " + refreshError);
        if (refreshed > 0) warnings.push_back("Refreshed " + std::to_string(refreshed) + " scene instance(s).");
        auto& doc = AddOwnedDocument(std::move(scene), resolved.stem().string(), resolved);
        ActivateSceneDocument(doc, true);
        for (const auto& warning : warnings) AddConsoleMessage(warning);
        return true;
    }

    std::filesystem::path Editor::ResolveSceneFilePath(const std::filesystem::path& file) const
    {
        return file.is_relative() && !GetProjectRoot().empty() ? (GetProjectRoot() / file).lexically_normal() : file;
    }

    bool Editor::OpenSceneInNewTab(const std::filesystem::path& file, std::string* error)
    {
        if (m_PlayState != PlayState::Editing) { if (error) *error = "Stop Play Mode before opening a scene."; return false; }
        return OpenSceneDocument(file, error);
    }

    bool Editor::ImportScene(const std::filesystem::path& file, std::string* error)
    {
        if (GetProjectRoot().empty()) { if (error) *error = "Open a project before importing a scene."; return false; }
        std::filesystem::path destination = GetProjectRoot() / "Scenes" / file.filename();
        std::error_code ec; std::filesystem::create_directories(destination.parent_path(), ec);
        if (ec) { if (error) *error = ec.message(); return false; }
        ec.clear();
        const auto sourcePath = std::filesystem::weakly_canonical(file, ec);
        if (ec) { if (error) *error = ec.message(); return false; }
        ec.clear();
        const auto destinationPath = std::filesystem::weakly_canonical(destination, ec);
        if (ec) { if (error) *error = ec.message(); return false; }
        if (sourcePath != destinationPath)
        {
            if (std::filesystem::exists(destination, ec))
            {
                if (error) *error = "A scene with this filename already exists in the project.";
                return false;
            }
            ec.clear();
            std::filesystem::copy_file(file, destination, ec);
        }
        if (ec) { if (error) *error = ec.message(); return false; }
        return OpenSceneDocument(destination, error);
    }

    bool Editor::SwitchToSceneDocument(std::size_t index, std::string* error)
    {
        if (index >= m_SceneDocuments.size()) { if (error) *error = "Scene tab no longer exists."; return false; }
        if (m_ActiveDocument == m_SceneDocuments[index].get()) return true;
        ActivateSceneDocument(*m_SceneDocuments[index], true); if (error) error->clear(); return true;
    }

    bool Editor::CloseSceneDocument(std::size_t index, bool discardChanges, std::string* error)
    {
        if (index >= m_SceneDocuments.size()) return false;
        auto& doc = *m_SceneDocuments[index];
        if (doc.Modified && !discardChanges) { if (error) *error = "Scene has unsaved changes."; return false; }
        const bool active = &doc == m_ActiveDocument;
        const std::size_t next = index + 1 < m_SceneDocuments.size() ? index + 1 : (index ? index - 1 : 0);
        m_SceneDocuments.erase(m_SceneDocuments.begin() + static_cast<std::ptrdiff_t>(index));
        if (active)
        {
            m_ActiveDocument = nullptr;
            if (!m_SceneDocuments.empty()) LoadActiveDocumentState(*m_SceneDocuments[std::min(next, m_SceneDocuments.size()-1)]);
            else { m_EditScene = m_ActiveScene = nullptr; m_SceneFile.clear(); m_Selection = {}; m_SelectedEntities.clear(); m_History.Clear(); }
        }
        if (error) error->clear(); return true;
    }

    bool Editor::SaveDocumentForClose(SceneDocument& document)
    {
        if (&document != m_ActiveDocument)
            ActivateSceneDocument(document, true);
        if (m_SceneFile.empty())
        {
            m_CloseAfterSaveDocumentId = document.Id;
            RequestSaveSceneDialog();
            return false;
        }
        return SaveScene();
    }

    void Editor::OpenProjectSettingsPanel() noexcept
    {
        if (!m_ProjectSettingsPanel) m_ProjectSettingsPanel = std::make_unique<ProjectSettingsPanel>();
        m_ProjectSettingsPanel->SetPanelDockId(m_ProjectSettingsDockId); m_ProjectSettingsPanel->SetOpen(true);
        m_ProjectSettingsPanel->RequestPanelRedock();
    }

    void Editor::RequestSceneFileDialog(bool import)
    {
        m_SceneFileDialogImport = import; m_ScenePathModalRequested = true;
    }

    void Editor::RenderSceneFileDialog()
    {
        if (m_ScenePathModalRequested) { ImGui::OpenPopup("Open Scene##SceneDocuments"); m_ScenePathModalRequested = false; }
        if (ImGui::BeginPopupModal("Open Scene##SceneDocuments", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted(m_SceneFileDialogImport ? "Import scene into project" : "Open scene file");
            ImGui::InputText("Path", m_SceneDialogPath, sizeof(m_SceneDialogPath));
            if (ImGui::Button(m_SceneFileDialogImport ? "Import" : "Open"))
            {
                std::string error;
                const bool ok = m_SceneFileDialogImport ? ImportScene(m_SceneDialogPath, &error) : OpenSceneInNewTab(m_SceneDialogPath, &error);
                if (!ok) m_SceneDialogError = error; else { m_SceneDialogError.clear(); ImGui::CloseCurrentPopup(); }
            }
            ImGui::SameLine(); if (ImGui::Button("Cancel")) { m_SceneDialogError.clear(); ImGui::CloseCurrentPopup(); }
            if (!m_SceneDialogError.empty()) ImGui::TextColored({1, .35f, .25f, 1}, "%s", m_SceneDialogError.c_str());
            ImGui::EndPopup();
        }
    }

    void Editor::RenderSceneClosePrompt()
    {
        if (!m_PendingCloseDocumentId) return;
        SceneDocument* doc = FindSceneDocument(m_PendingCloseDocumentId);
        if (!doc) { m_PendingCloseDocumentId = 0; return; }
        ImGui::OpenPopup("Unsaved Scene Changes##SceneDocuments");
        if (ImGui::BeginPopupModal("Unsaved Scene Changes##SceneDocuments", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text("Save changes to %s before closing?", doc->Title.c_str());
            if (ImGui::Button("Save"))
            {
                if (SaveDocumentForClose(*doc))
                { const auto i = FindSceneDocumentIndex(doc->Id); (void)CloseSceneDocument(i, true); m_PendingCloseDocumentId = 0; ImGui::CloseCurrentPopup(); }
            }
            ImGui::SameLine(); if (ImGui::Button("Discard"))
            { const auto i = FindSceneDocumentIndex(doc->Id); (void)CloseSceneDocument(i, true); m_PendingCloseDocumentId = 0; ImGui::CloseCurrentPopup(); }
            ImGui::SameLine(); if (ImGui::Button("Cancel")) { m_PendingCloseDocumentId = 0; ImGui::CloseCurrentPopup(); }
            ImGui::EndPopup();
        }
    }

    void Editor::RenderSceneTabBar()
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ColorFromHex(EditorColors::BackgroundBase));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 0.0f));
        ImGui::BeginChild("##scene_tab_bar", ImVec2(0.0f, EditorMetrics::SceneTabHeight), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 barMin = ImGui::GetWindowPos();
        const ImVec2 barMax(barMin.x + ImGui::GetWindowSize().x, barMin.y + ImGui::GetWindowSize().y);
        dl->AddLine(ImVec2(barMin.x, barMax.y - 1.0f), ImVec2(barMax.x, barMax.y - 1.0f),
            ColorU32FromHex(EditorColors::Border));

        ImGui::SetCursorPos(ImVec2(6.0f, 2.0f));
        for (std::size_t i = 0; i < m_SceneDocuments.size(); ++i)
        {
            if (i > 0)
                ImGui::SameLine(0.0f, 3.0f);
            const auto& doc = *m_SceneDocuments[i];
            const bool active = &doc == m_ActiveDocument;
            const std::string title = doc.Title + (doc.Modified ? " *" : "");
            const float labelW = ImGui::CalcTextSize(title.c_str()).x;
            const float tabW = std::max(118.0f, labelW + 48.0f);

            ImGui::PushID(static_cast<int>(doc.Id));
            const ImVec2 tabMin = ImGui::GetCursorScreenPos();
            const ImVec2 tabMax(tabMin.x + tabW, tabMin.y + 28.0f);

            ImGui::PushStyleColor(ImGuiCol_Button,
                ColorFromHex(active ? EditorColors::PanelBackground : EditorColors::ElevatedSurface, active ? 1.0f : 0.45f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColorFromHex(EditorColors::HoverSurface));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColorFromHex(EditorColors::ActiveSurface));
            ImGui::PushStyleColor(ImGuiCol_Border, ColorFromHex(active ? EditorColors::BorderStrong : EditorColors::Border));
            ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);

            if (ImGui::Button("##scene_tab_btn", ImVec2(tabW, 28.0f)))
                (void)SwitchToSceneDocument(i);

            const float midY = (tabMin.y + tabMax.y) * 0.5f;
            DrawUiIcon(dl, UiIcon::Cube,
                ImVec2(tabMin.x + 7.0f, midY - 6.5f),
                ImVec2(tabMin.x + 20.0f, midY + 6.5f),
                ColorU32FromHex(active ? EditorColors::AccentOrange : EditorColors::TextMuted));
            const ImVec2 ts = ImGui::CalcTextSize(title.c_str());
            dl->AddText(ImVec2(tabMin.x + 26.0f, midY - ts.y * 0.5f),
                ColorU32FromHex(active ? EditorColors::TextPrimary : EditorColors::TextSecondary),
                title.c_str());

            if (active)
            {
                dl->AddLine(ImVec2(tabMin.x + 1.0f, tabMax.y - 1.5f),
                    ImVec2(tabMax.x - 1.0f, tabMax.y - 1.5f),
                    ColorU32FromHex(EditorColors::AccentOrange), 2.0f);
            }

            // Embedded close button on the right edge of the scene tab.
            const ImVec2 closeMin(tabMax.x - 20.0f, midY - 8.0f);
            ImGui::SetCursorScreenPos(closeMin);
            ImGui::PopStyleVar(2);
            ImGui::PopStyleColor(4);

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ColorFromHex(EditorColors::HoverSurface));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ColorFromHex(EditorColors::ActiveSurface));
            if (ImGui::Button("##close_tab", ImVec2(16.0f, 16.0f)))
            {
                if (doc.Modified) RequestCloseSceneDocument(i);
                else (void)CloseSceneDocument(i, true);
            }
            const bool closeHovered = ImGui::IsItemHovered();
            ImGui::PopStyleColor(3);
            DrawUiIcon(dl, UiIcon::Close,
                ImVec2(closeMin.x + 4.0f, closeMin.y + 4.0f),
                ImVec2(closeMin.x + 12.0f, closeMin.y + 12.0f),
                ColorU32FromHex(closeHovered ? EditorColors::TextPrimary : EditorColors::TextMuted));

            ImGui::SetCursorScreenPos(ImVec2(tabMax.x, tabMin.y));
            ImGui::PopID();
        }

        if (!m_SceneDocuments.empty())
            ImGui::SameLine(0.0f, 6.0f);
        else
            ImGui::SetCursorPos(ImVec2(6.0f, 4.0f));
        if (IconButton("##new_scene_tab", UiIcon::Plus, ImVec2(26.0f, 26.0f), false, "New / Open / Import scene"))
            ImGui::OpenPopup("Scene document actions");
        if (ImGui::BeginPopup("Scene document actions"))
        {
            if (ImGui::MenuItem("New Scene")) { std::string e; if (!NewScene(&e)) AddConsoleMessage(e); }
            if (ImGui::MenuItem("Open Scene...")) RequestSceneFileDialog(false);
            if (ImGui::MenuItem("Import Scene...")) RequestSceneFileDialog(true);
            ImGui::EndPopup();
        }

        // Right-aligned engine version badge using actual engine version metadata.
        const std::string versionBadge = "v" + std::string(GetEngineVersionString());
        const float badgeTextW = ImGui::CalcTextSize(versionBadge.c_str()).x;
        const float badgeW = badgeTextW + 14.0f;
        const float badgeX = barMax.x - badgeW - 8.0f;
        if (badgeX > ImGui::GetCursorScreenPos().x + 16.0f)
        {
            const ImVec2 bMin(badgeX, barMin.y + 5.0f);
            const ImVec2 bMax(badgeX + badgeW, barMax.y - 5.0f);
            dl->AddRectFilled(bMin, bMax, ColorU32FromHex(EditorColors::ElevatedSurface), 3.0f);
            dl->AddRect(bMin, bMax, ColorU32FromHex(EditorColors::Border), 3.0f);
            const ImVec2 vSize = ImGui::CalcTextSize(versionBadge.c_str());
            dl->AddText(ImVec2(bMin.x + 7.0f, (bMin.y + bMax.y - vSize.y) * 0.5f),
                ColorU32FromHex(EditorColors::TextMuted), versionBadge.c_str());
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        RenderSceneFileDialog();
        RenderSceneClosePrompt();
    }
    void Editor::RequestCloseSceneDocument(std::size_t index)
    {
        if (index < m_SceneDocuments.size()) m_PendingCloseDocumentId = m_SceneDocuments[index]->Id;
    }

    bool Editor::StartPlay(std::string* error)
    {
        if (m_PlayState == PlayState::Paused)
        {
            m_PlayRuntime->SetPaused(false);
            m_PlayState = PlayState::Playing;
            return true;
        }
        if (m_PlayState == PlayState::Playing) return true;
        auto* assets = GetAssetRegistry();
        if (!m_EditScene || !m_ActiveRenderer || !m_ActiveRenderer->IsReady() || !assets)
        {
            if (error) *error = "Open a project and initialize the renderer before playing.";
            return false;
        }
        RegisterRuntimeComponents();
        std::stringstream snapshot;
        std::string message;
        auto scene = std::make_unique<Scene>();
        std::vector<std::string> warnings;
        if (!m_EditScene->Save(snapshot, &message) || !scene->Load(snapshot, &message, &warnings))
        {
            if (error) *error = message;
            return false;
        }
        if (!warnings.empty())
        {
            if (error) *error = warnings.front();
            return false;
        }
        if (!FindPrimaryCamera(*scene))
            AddConsoleMessage("Play warning: Scene has no Primary camera. Create a Camera3D and enable Primary in Properties.");
        auto runtime = std::make_unique<SceneRuntime>();
        if (!runtime->Initialize(*scene, *m_ActiveRenderer, *assets, GetProjectRoot(), {}, &message))
        {
            if (error) *error = message;
            return false;
        }
        m_ViewportController.CancelInteraction();
        m_ObjectCreationWindow.Close();
        m_EditSelection = m_Selection;
        m_EditSelectedEntities = m_SelectedEntities;
        m_Selection = {};
        m_SelectedEntities.clear();
        m_PlayScene = std::move(scene);
        m_PlayRuntime = std::move(runtime);
        m_ActiveScene = m_PlayScene.get();
        m_PlayAccumulator = 0;
        m_PlayState = PlayState::Playing;
        GamePanel& gamePanel = EnsureGamePanel();
        if (!gamePanel.IsOpen())
            gamePanel.RequestPanelRedock();
        gamePanel.SetOpen(true);
        AddConsoleMessage("Play started.");
        if (error) error->clear();
        return true;
    }

    void Editor::PausePlay()
    {
        if (m_PlayState != PlayState::Playing) return;
        m_PlayRuntime->SetPaused(true);
        m_PlayState = PlayState::Paused;
    }

    void Editor::StopPlay() noexcept
    {
        if (m_PlayState == PlayState::Editing) return;
        m_ViewportController.CancelInteraction();
        m_PlayRuntime.reset();
        m_PlayScene.reset();
        m_ActiveScene = m_EditScene;
        m_Selection = {};
        m_SelectedEntities.clear();
        if (m_EditScene)
        {
            std::vector<Entity> restored;
            for (const Entity entity : m_EditSelectedEntities)
            {
                if (entity && m_EditScene->GetRegistry().IsAlive(entity))
                    restored.push_back(entity);
            }
            if (restored.empty() && m_EditSelection && m_EditScene->GetRegistry().IsAlive(m_EditSelection))
                restored.push_back(m_EditSelection);
            (void)SetSelectedEntities(std::move(restored));
        }
        m_EditSelection = {};
        m_EditSelectedEntities.clear();
        m_PlayAccumulator = 0;
        m_PlayState = PlayState::Editing;
        SyncHistoryBaseline();
        if (m_GamePanel)
            m_GamePanel->SetOpen(false);
    }

    void Editor::TickPlay(float seconds)
    {
        if (!std::isfinite(seconds)) return;
        if (m_PlayState == PlayState::Editing)
        {
            m_PreviewRetry -= std::max(seconds, 0.0f);
            if (!m_EditRuntime && m_PreviewRetry <= 0 && m_EditScene && m_ActiveRenderer && GetAssetRegistry())
            {
                auto preview = std::make_unique<SceneRuntime>();
                std::string error;
                if (preview->Initialize(*m_EditScene, *m_ActiveRenderer, *GetAssetRegistry(), GetProjectRoot(),
                        {.Audio = false, .Scripts = false}, &error))
                {
                    m_EditRuntime = std::move(preview);
                    m_PreviewErrorReported = false;
                }
                else
                {
                    if (!m_PreviewErrorReported) AddConsoleMessage("Scene preview failed: " + error);
                    m_PreviewErrorReported = true;
                    m_PreviewRetry = 2.0f;
                }
            }
            if (m_EditRuntime)
            {
                std::string error;
                if (!m_EditRuntime->Update(0, &error))
                {
                    m_EditRuntime.reset();
                    m_PreviewRetry = 2.0f;
                    if (!m_PreviewErrorReported) AddConsoleMessage("Scene preview failed: " + error);
                    m_PreviewErrorReported = true;
                }
            }
            return;
        }
        if (m_PlayState != PlayState::Playing) return;
        constexpr float fixed = 1.0f / 60.0f;
        const float dt = std::clamp(seconds, 0.0f, 0.25f);
        if (m_Input)
            m_PlayRuntime->EvaluateActionMaps(*m_Input);
        m_PlayAccumulator += dt;
        std::string error;
        while (m_PlayAccumulator >= fixed)
        {
            if (!m_PlayRuntime->StepFixed(fixed, &error)) break;
            m_PlayAccumulator -= fixed;
        }
        if (error.empty() && m_PlayRuntime->Update(dt, &error)) return;
        StopPlay();
        AddConsoleMessage("Play stopped: " + error);
    }

    void Editor::DrawPlayScene(int width, int height)
    {
        if (m_PlayRuntime) m_PlayRuntime->Draw(width, height);
    }

    bool Editor::OpenScene(const std::filesystem::path& file, std::string* error)
    {
        if (!m_EditScene || m_PlayState != PlayState::Editing)
        { if (error) *error = "Stop Play Mode before opening a scene."; return false; }
        std::filesystem::path resolvedFile = file;
        if (resolvedFile.is_relative() && !GetProjectRoot().empty())
            resolvedFile = GetProjectRoot() / resolvedFile;
        RegisterRuntimeComponents();
        Scene validation;
        std::vector<std::string> warnings;
        if (!validation.LoadFromFile(resolvedFile, error, &warnings)) return false;
        m_EditRuntime.reset();
        m_PreviewRetry = 0;
        m_PreviewErrorReported = false;
        if (!m_EditScene->LoadFromFile(resolvedFile, error)) return false;
        for (const auto& warning : warnings) AddConsoleMessage(warning);
        m_ViewportController.CancelInteraction();
        m_Selection = {};
        m_SelectedEntities.clear();
        m_SceneFile = resolvedFile;
        if (!m_ActiveDocument)
        {
            SceneDocument& document = AddExternalDocument(m_EditScene);
            m_ActiveDocument = &document;
        }
        SyncActiveDocumentFilePath(resolvedFile);
        if (m_ActiveDocument)
        {
            m_ActiveDocument->SavedSnapshot = CaptureSceneSnapshotFor(*m_EditScene);
            m_ActiveDocument->Modified = false;
        }
        // Automatically pull updates for scene instances marked AutoRefresh.
        {
            std::size_t refreshed = 0;
            std::vector<std::string> refreshWarnings;
            std::string refreshError;
            (void)Mofai::RefreshSceneInstances(
                *m_EditScene, GetProjectRoot(), false, refreshed, &refreshWarnings, &refreshError);
            for (const std::string& warning : refreshWarnings)
                AddConsoleMessage(warning);
            if (!refreshError.empty())
                AddConsoleMessage("Scene instance refresh warning: " + refreshError);
            if (refreshed > 0)
                AddConsoleMessage("Refreshed " + std::to_string(refreshed) + " scene instance(s).");
        }
        ClearUndoHistory();
        SyncHistoryBaseline();
        return true;
    }

    bool Editor::SaveSceneToFile(const std::filesystem::path& file, std::string* error)
    {
        if (!m_EditScene || m_PlayState != PlayState::Editing || GetProjectRoot().empty())
        { if (error) *error = "An editable scene and project are required."; return false; }
        if (file.empty())
        { if (error) *error = "Enter a scene file name."; return false; }
        std::error_code ec;
        if (!file.parent_path().empty())
        {
            std::filesystem::create_directories(file.parent_path(), ec);
            if (ec) { if (error) *error = ec.message(); return false; }
        }
        RegisterRuntimeComponents();
        if (!m_EditScene->SaveToFile(file, error)) return false;
        m_SceneFile = file;
        SyncActiveDocumentFilePath(file);
        if (m_ActiveDocument)
        {
            m_ActiveDocument->SavedSnapshot = CaptureSceneSnapshotFor(*m_EditScene);
            m_ActiveDocument->Modified = false;
        }
        if (auto* assets = GetAssetRegistry())
        {
            std::string registryError;
            if (!assets->Scan(&registryError) || !assets->Save(&registryError))
                AddConsoleMessage("Scene saved, but asset registry refresh failed: " + registryError);
        }
        AddConsoleMessage("Saved scene: " + file.string());
        return true;
    }

    bool Editor::SaveScene(std::string* error)
    {
        if (!m_EditScene || m_PlayState != PlayState::Editing || GetProjectRoot().empty())
        { if (error) *error = "An editable scene and project are required."; return false; }
        if (m_SceneFile.empty())
        {
            RequestSaveSceneDialog();
            if (error)
                *error = "Choose a destination in the Save Scene dialog.";
            return false;
        }
        return SaveSceneToFile(m_SceneFile, error);
    }

    bool Editor::SaveSceneAs(
        const std::filesystem::path& destination,
        std::string* error)
    {
        return SaveSceneAsInternal(destination, PrimarySceneSaveMode::LegacyAutoWhenUnset, error);
    }

    bool Editor::SaveSceneAs(
        const std::filesystem::path& destination,
        bool setAsPrimary,
        std::string* error)
    {
        return SaveSceneAsInternal(destination,
            setAsPrimary ? PrimarySceneSaveMode::SetAsPrimary : PrimarySceneSaveMode::PreserveExisting,
            error);
    }

    bool Editor::SaveSceneAsInternal(
        const std::filesystem::path& destination,
        PrimarySceneSaveMode primaryMode,
        std::string* error)
    {
        if (!m_EditScene || m_PlayState != PlayState::Editing || GetProjectRoot().empty())
        { if (error) *error = "An editable scene and project are required."; return false; }
        const std::filesystem::path root = GetProjectRoot();
        std::filesystem::path relative;
        if (!NormalizeSceneDestination(root, destination, relative, error))
            return false;
        relative = relative.lexically_normal();

        // Track the previous scene path so renaming/moving the Primary Scene can retarget its
        // reference instead of leaving a dangling StartupScene entry.
        std::filesystem::path previousRelative;
        if (!m_SceneFile.empty())
        {
            std::error_code ec;
            const auto canonicalRoot = std::filesystem::weakly_canonical(root, ec);
            if (!ec)
            {
                const auto canonicalScene = std::filesystem::weakly_canonical(m_SceneFile, ec);
                if (!ec)
                {
                    const auto candidate = canonicalScene.lexically_relative(canonicalRoot).lexically_normal();
                    if (!candidate.empty() && candidate != "." &&
                        !candidate.generic_string().starts_with(".."))
                        previousRelative = candidate;
                }
            }
        }

        Project* project = m_ProjectManager.GetActiveProject();
        const std::filesystem::path previousStartup =
            project ? project->GetSettings().StartupScene.lexically_normal()
                    : std::filesystem::path{};
        const bool wasPrimary = !previousStartup.empty() && !previousRelative.empty() &&
            previousStartup.generic_string() == previousRelative.generic_string();

        const std::filesystem::path absolute = (root / relative).lexically_normal();
        if (!SaveSceneToFile(absolute, error))
            return false;

        if (!project)
        {
            if (primaryMode == PrimarySceneSaveMode::SetAsPrimary)
                AddConsoleMessage(
                    "Scene saved, but no .mofai project is active to register a Primary Scene.");
            return true;
        }

        const bool pathChanged = previousRelative.generic_string() != relative.generic_string();
        bool updatePrimary = false;
        bool primaryPathMoved = false;
        const char* updateLabel = "Updated Primary Scene";
        switch (primaryMode)
        {
            case PrimarySceneSaveMode::SetAsPrimary:
                updatePrimary = true;
                updateLabel = "Primary Scene";
                break;
            case PrimarySceneSaveMode::PreserveExisting:
                // Preserve a different existing Primary Scene, but keep the reference valid if the
                // scene being saved was itself the Primary Scene and moved to a new path.
                updatePrimary = wasPrimary && pathChanged;
                primaryPathMoved = updatePrimary;
                updateLabel = "Updated Primary Scene path";
                break;
            case PrimarySceneSaveMode::LegacyAutoWhenUnset:
                if (previousStartup.empty())
                {
                    updatePrimary = true;
                    updateLabel = "Primary Scene";
                }
                else if (wasPrimary && pathChanged)
                {
                    updatePrimary = true;
                    primaryPathMoved = true;
                    updateLabel = "Updated Primary Scene path";
                }
                break;
        }
        if (!updatePrimary)
            return true;

        if (!previousStartup.empty() &&
            previousStartup.generic_string() == relative.generic_string())
        {
            if (primaryMode == PrimarySceneSaveMode::SetAsPrimary)
                AddConsoleMessage("Primary Scene: " + relative.generic_string());
            return true;
        }

        ProjectSettings updated = project->GetSettings();
        updated.StartupScene = relative;
        std::string settingsError;
        if (!m_ProjectManager.UpdateProjectSettings(updated, &settingsError))
        {
            AddConsoleMessage("Scene saved, but the Primary Scene could not be updated: " +
                settingsError);
            return true;
        }
        if (primaryPathMoved)
        {
            AddConsoleMessage(std::string(updateLabel) + ": " + previousStartup.generic_string() +
                " -> " + relative.generic_string());
        }
        else
        {
            AddConsoleMessage(std::string(updateLabel) + ": " + relative.generic_string());
        }
        return true;
    }

    void Editor::HandleAssetPathMoved(
        const std::filesystem::path& oldRelative,
        const std::filesystem::path& newRelative)
    {
        const std::filesystem::path oldPath = oldRelative.lexically_normal();
        const std::filesystem::path newPath = newRelative.lexically_normal();
        if (oldPath.empty() || newPath.empty() ||
            oldPath.generic_string() == newPath.generic_string())
            return;

        const std::filesystem::path root = GetProjectRoot();
        if (!m_SceneFile.empty() && !root.empty())
        {
            std::error_code ec;
            const auto canonicalRoot = std::filesystem::weakly_canonical(root, ec);
            if (!ec)
            {
                const auto canonicalScene = std::filesystem::weakly_canonical(m_SceneFile, ec);
                if (!ec)
                {
                    const auto sceneRelative =
                        canonicalScene.lexically_relative(canonicalRoot).lexically_normal();
                    if (sceneRelative.generic_string() == oldPath.generic_string())
                        m_SceneFile = (root / newPath).lexically_normal();
                }
            }
        }

        Project* project = m_ProjectManager.GetActiveProject();
        if (!project)
            return;
        const std::filesystem::path startup =
            project->GetSettings().StartupScene.lexically_normal();
        if (startup.empty() || startup.generic_string() != oldPath.generic_string())
            return;

        ProjectSettings updated = project->GetSettings();
        updated.StartupScene = newPath;
        std::string settingsError;
        if (!m_ProjectManager.UpdateProjectSettings(updated, &settingsError))
        {
            AddConsoleMessage("Primary Scene path could not be updated after asset move: " +
                settingsError);
            return;
        }
        AddConsoleMessage("Updated Primary Scene path: " + oldPath.generic_string() + " -> " +
            newPath.generic_string());
    }

    void Editor::RequestSaveSceneDialog()
    {
        if (m_PlayState != PlayState::Editing || !m_EditScene)
            return;
        const std::filesystem::path root = GetProjectRoot();
        if (root.empty())
        {
            AddConsoleMessage("Save scene failed: Open a project before saving scenes.");
            return;
        }
        std::filesystem::path initialFolder;
        std::string initialName = "Untitled.scene";
        if (!m_SceneFile.empty())
        {
            std::error_code ec;
            const auto relative = std::filesystem::weakly_canonical(m_SceneFile, ec)
                .lexically_relative(std::filesystem::weakly_canonical(root, ec));
            if (!ec && !relative.empty() && relative.generic_string().find("..") != 0 &&
                !relative.generic_string().starts_with(".."))
            {
                initialFolder = relative.parent_path();
                if (initialFolder == ".")
                    initialFolder.clear();
                if (!relative.filename().empty())
                    initialName = relative.filename().string();
            }
        }
        else
        {
            initialFolder = GetProjectLocations().Scenes;
        }
        std::string error;
        if (!m_SceneSaveDialog.Open(root, initialFolder, initialName, &error))
        {
            AddConsoleMessage("Could not open Save Scene dialog: " + error);
            return;
        }
        m_SceneSaveDialogError.clear();
        m_NewSceneFolderName[0] = '\0';
    }

    void Editor::CloseSceneSaveDialog() noexcept
    {
        m_SceneSaveDialog.Close();
        m_SceneSaveDialogError.clear();
        m_NewSceneFolderName[0] = '\0';
    }

    void Editor::RenderSceneSaveDialog()
    {
        if (!m_SceneSaveDialog.IsOpen())
            return;
        if (!ImGui::IsPopupOpen("Save Scene##SceneSaveDialog", ImGuiPopupFlags_None))
            ImGui::OpenPopup("Save Scene##SceneSaveDialog");
        ImGui::SetNextWindowSize(ImVec2(520.0f, 420.0f), ImGuiCond_FirstUseEver);
        if (!ImGui::BeginPopupModal("Save Scene##SceneSaveDialog", nullptr,
                ImGuiWindowFlags_NoResize))
        {
            return;
        }
        ProjectFolderBrowser& browser = m_SceneSaveDialog.GetBrowser();
        ImGui::TextWrapped("Project: %s", browser.GetProjectRoot().string().c_str());
        if (ImGui::Button("Up##SceneSave"))
        {
            std::string error;
            if (!browser.NavigateUp(&error))
                m_SceneSaveDialogError = error;
        }
        ImGui::SameLine();
        ImGui::TextUnformatted("/");
        ImGui::SameLine();
        ImGui::TextUnformatted(
            browser.GetCurrentFolder().empty()
                ? "(project root)"
                : browser.GetCurrentFolder().generic_string().c_str());

        ImGui::Separator();
        if (ImGui::BeginChild("##SceneSaveFolders", ImVec2(0.0f, 170.0f), ImGuiChildFlags_Borders))
        {
            const auto& folders = browser.GetChildFolders();
            if (folders.empty())
                ImGui::TextDisabled("No subfolders. Use New Folder below to create one.");
            for (const auto& folder : folders)
            {
                const std::string label = folder.generic_string();
                ImGui::PushID(label.c_str());
                if (ImGui::Selectable(label.c_str(), false,
                        ImGuiSelectableFlags_AllowDoubleClick) &&
                    ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                {
                    std::string error;
                    if (!browser.NavigateInto(folder, &error))
                        m_SceneSaveDialogError = error;
                    else
                        m_SceneSaveDialogError.clear();
                }
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        ImGui::SetNextItemWidth(240.0f);
        ImGui::InputText("New folder name", m_NewSceneFolderName, sizeof(m_NewSceneFolderName));
        ImGui::SameLine();
        if (ImGui::Button("Create Folder"))
        {
            std::string error;
            if (!browser.CreateFolder(m_NewSceneFolderName, &error))
                m_SceneSaveDialogError = error;
            else
            {
                m_SceneSaveDialogError.clear();
                m_NewSceneFolderName[0] = '\0';
            }
        }

        ImGui::Separator();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputText("Scene file name", m_SceneSaveDialog.GetFilenameBuffer(),
            m_SceneSaveDialog.GetFilenameBufferSize());
        bool setAsPrimary = m_SceneSaveDialog.GetSetAsPrimary();
        if (ImGui::Checkbox("Set as Primary Scene", &setAsPrimary))
            m_SceneSaveDialog.SetSetAsPrimary(setAsPrimary);
        ImGui::SetItemTooltip("Save this scene as the project's Primary Scene (used when the game starts).");
        const std::filesystem::path currentPrimary =
            GetActiveProject() ? GetActiveProject()->GetSettings().StartupScene : std::filesystem::path{};
        if (!currentPrimary.empty())
            ImGui::TextDisabled("Current Primary Scene: %s", currentPrimary.generic_string().c_str());
        else
            ImGui::TextDisabled("Current Primary Scene: (not set)");
        if (ImGui::Button("Save"))
        {
            std::filesystem::path relative;
            std::string error;
            if (m_SceneSaveDialog.BuildDestination(relative, &error) &&
                SaveSceneAs(relative, m_SceneSaveDialog.GetSetAsPrimary(), &error))
            {
                CloseSceneSaveDialog();
                ImGui::CloseCurrentPopup();
                if (m_CloseAfterSaveDocumentId)
                {
                    const auto index = FindSceneDocumentIndex(m_CloseAfterSaveDocumentId);
                    if (index != static_cast<std::size_t>(-1)) (void)CloseSceneDocument(index, true);
                    m_CloseAfterSaveDocumentId = 0;
                    m_PendingCloseDocumentId = 0;
                }
            }
            else
            {
                m_SceneSaveDialogError = error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
        {
            CloseSceneSaveDialog();
            m_CloseAfterSaveDocumentId = 0;
            ImGui::CloseCurrentPopup();
        }
        if (!m_SceneSaveDialogError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s",
                m_SceneSaveDialogError.c_str());
        }
        ImGui::EndPopup();
    }

    void Editor::LoadProjectScene()
    {
        if (!m_EditScene) return;
        ClearSceneDocuments();
        CloseSceneSaveDialog();
        m_EditRuntime.reset();
        m_PreviewRetry = 0;
        m_PreviewErrorReported = false;
        m_EditScene->Clear();
        m_Selection = {};
        m_SelectedEntities.clear();
        m_SceneFile.clear();
        ClearUndoHistory();
        SyncHistoryBaseline();
        if (const auto* project = GetActiveProject(); project && !project->GetSettings().StartupScene.empty())
        {
            const std::filesystem::path startupRelative =
                project->GetSettings().StartupScene.lexically_normal();
            const std::filesystem::path root = project->GetRoot();
            std::error_code filesystemError;
            const bool exists = std::filesystem::is_regular_file(root / startupRelative, filesystemError);
            const bool missing = !exists &&
                (!filesystemError ||
                 filesystemError == std::errc::no_such_file_or_directory ||
                 filesystemError == std::errc::not_a_directory);
            if (missing)
            {
                AddConsoleMessage("Primary Scene is missing: " + startupRelative.generic_string() +
                    ". Clear the reference or save a scene with Set as Primary Scene.");
                ProjectSettings updated = project->GetSettings();
                updated.StartupScene.clear();
                std::string settingsError;
                if (!m_ProjectManager.UpdateProjectSettings(updated, &settingsError))
                    AddConsoleMessage("Could not clear the missing Primary Scene reference: " +
                        settingsError);
                else
                    AddConsoleMessage("Cleared missing Primary Scene reference.");
            }
            else
            {
                std::string error;
                if (!OpenScene(root / startupRelative, &error))
                    AddConsoleMessage("Could not open Primary Scene: " + error);
            }
        }
    }

    bool Editor::IsSelected(Entity entity) const noexcept
    {
        if (!entity)
            return false;
        return std::find(m_SelectedEntities.begin(), m_SelectedEntities.end(), entity) !=
            m_SelectedEntities.end();
    }

    bool Editor::SetSelection(Entity entity) noexcept
    {
        if (entity && (!m_ActiveScene || !m_ActiveScene->GetRegistry().IsAlive(entity)))
            return false;
        const bool changed = m_Selection != entity || m_SelectedEntities.size() != (entity ? 1u : 0u) ||
            (entity && (m_SelectedEntities.empty() || m_SelectedEntities.front() != entity));
        if (changed)
        {
            m_ViewportController.CancelInteraction();
            m_Selection = entity;
            m_SelectedEntities.clear();
            if (entity)
                m_SelectedEntities.push_back(entity);
        }
        return true;
    }

    bool Editor::SetSelectedEntities(std::vector<Entity> entities) noexcept
    {
        std::vector<Entity> filtered;
        filtered.reserve(entities.size());
        for (const Entity entity : entities)
        {
            if (!entity || !m_ActiveScene || !m_ActiveScene->GetRegistry().IsAlive(entity))
                continue;
            if (std::find(filtered.begin(), filtered.end(), entity) == filtered.end())
                filtered.push_back(entity);
        }
        const Entity primary = filtered.empty() ? Entity{} : filtered.front();
        const bool changed = primary != m_Selection || filtered != m_SelectedEntities;
        if (changed)
        {
            m_ViewportController.CancelInteraction();
            m_SelectedEntities = std::move(filtered);
            m_Selection = primary;
        }
        return true;
    }

    bool Editor::AddToSelection(Entity entity, bool makePrimary) noexcept
    {
        if (!entity || !m_ActiveScene || !m_ActiveScene->GetRegistry().IsAlive(entity))
            return false;
        if (!IsSelected(entity))
            m_SelectedEntities.push_back(entity);
        if (makePrimary || !m_Selection)
        {
            m_Selection = entity;
            const auto found = std::find(m_SelectedEntities.begin(), m_SelectedEntities.end(), entity);
            if (found != m_SelectedEntities.end() && found != m_SelectedEntities.begin())
                std::rotate(m_SelectedEntities.begin(), found, found + 1);
        }
        return true;
    }

    bool Editor::ToggleSelection(Entity entity) noexcept
    {
        if (!entity || !m_ActiveScene || !m_ActiveScene->GetRegistry().IsAlive(entity))
            return false;
        const auto found = std::find(m_SelectedEntities.begin(), m_SelectedEntities.end(), entity);
        if (found == m_SelectedEntities.end())
        {
            m_SelectedEntities.push_back(entity);
            m_Selection = entity;
            return true;
        }
        m_ViewportController.CancelInteraction();
        m_SelectedEntities.erase(found);
        if (m_Selection == entity)
        {
            m_Selection = m_SelectedEntities.empty() ? Entity{} : m_SelectedEntities.front();
            if (m_Selection)
            {
                const auto primary = std::find(m_SelectedEntities.begin(), m_SelectedEntities.end(), m_Selection);
                if (primary != m_SelectedEntities.end() && primary != m_SelectedEntities.begin())
                    std::rotate(m_SelectedEntities.begin(), primary, primary + 1);
            }
        }
        return true;
    }

    void Editor::ClearSelection() noexcept
    {
        if (m_Selection || !m_SelectedEntities.empty())
            m_ViewportController.CancelInteraction();
        m_Selection = {};
        m_SelectedEntities.clear();
    }

    void Editor::NormalizeSelection() noexcept
    {
        if (!m_ActiveScene)
        {
            if (m_Selection || !m_SelectedEntities.empty())
                m_ViewportController.CancelInteraction();
            m_Selection = {};
            m_SelectedEntities.clear();
            return;
        }
        std::vector<Entity> before = m_SelectedEntities;
        const Entity beforePrimary = m_Selection;
        std::vector<Entity> filtered;
        filtered.reserve(m_SelectedEntities.size());
        for (const Entity entity : m_SelectedEntities)
        {
            if (entity && m_ActiveScene->GetRegistry().IsAlive(entity) &&
                std::find(filtered.begin(), filtered.end(), entity) == filtered.end())
                filtered.push_back(entity);
        }
        if (m_Selection && m_ActiveScene->GetRegistry().IsAlive(m_Selection) &&
            std::find(filtered.begin(), filtered.end(), m_Selection) == filtered.end())
            filtered.insert(filtered.begin(), m_Selection);
        if (filtered.empty() && m_Selection && m_ActiveScene->GetRegistry().IsAlive(m_Selection))
            filtered.push_back(m_Selection);
        if (before != filtered || beforePrimary != m_Selection)
            m_ViewportController.CancelInteraction();
        m_SelectedEntities = std::move(filtered);
        m_Selection = m_SelectedEntities.empty() ? Entity{} : m_SelectedEntities.front();
    }

    bool Editor::CreatePrimitive(PrimitiveType type, std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Primitives can only be created in Edit Mode.";
            return false;
        }

        AssetRegistry* assets = GetAssetRegistry();
        if (!assets || !assets->IsInitialized())
        {
            if (error)
                *error = "Open a project before creating primitives.";
            return false;
        }

        PrimitiveAssetIds assetIds;
        std::string message;
        if (!EnsurePrimitiveAssets(*assets, type, GetProjectLocations(), assetIds, &message))
        {
            if (error)
                *error = message;
            return false;
        }

        BeginUndoTransaction();
        const Entity entity = m_EditScene->CreateEntity(std::string{GetPrimitiveDefaultName(type)});
        auto& registry = m_EditScene->GetRegistry();
        registry.Get<Transform>(entity).Position = GetPrimitiveDefaultPosition(type);
        RenderableComponent renderable;
        renderable.Model = assetIds.Model;
        renderable.Material = assetIds.Material;
        renderable.MeshIndex = 0;
        registry.Emplace<RenderableComponent>(entity, renderable);
        (void)SetSelection(entity);
        CommitUndoTransaction("Create " + std::string{GetPrimitiveDisplayName(type)});
        AddConsoleMessage("Created primitive: " + std::string{GetPrimitiveDisplayName(type)});
        return true;
    }

    bool Editor::SpawnModel(const AssetId& modelAsset, std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Models can only be spawned in Edit Mode.";
            return false;
        }

        AssetRegistry* assets = GetAssetRegistry();
        if (!assets || !assets->IsInitialized())
        {
            if (error)
                *error = "Open a project before spawning model assets.";
            return false;
        }
        const AssetRecord* modelRecord = assets->Find(modelAsset);
        if (!modelRecord || modelRecord->Type != AssetType::Model)
        {
            if (error)
                *error = "The selected asset is not a registered model.";
            return false;
        }
        const std::filesystem::path modelRelativePath = modelRecord->RelativePath;

        ResourceManager resources;
        resources.Initialize(assets, assets->GetRoot());
        std::string message;
        const ResourceHandle modelHandle = resources.LoadAsset<ModelData>(modelAsset, &message);
        if (!modelHandle)
        {
            if (error)
                *error = "Could not import model '" + modelRelativePath.generic_string() +
                    "': " + message;
            return false;
        }
        const ModelData* model = resources.Get<ModelData>(modelHandle);
        const std::size_t meshCount = model
            ? model->Meshes.size() + model->SkinnedMeshes.size()
            : 0;
        if (meshCount == 0)
        {
            (void)resources.Release(modelHandle);
            if (error)
                *error = "The selected model contains no renderable meshes.";
            return false;
        }

        AssetId materialAsset;
        if (!EnsureDefaultPrimitiveMaterial(*assets, GetProjectLocations(), materialAsset, &message))
        {
            (void)resources.Release(modelHandle);
            if (error)
                *error = "Could not prepare a material for the model: " + message;
            return false;
        }

        std::vector<AssetId> importedMaterials;
        if (!PrepareImportedModelMaterials(
                *assets, GetProjectLocations(), modelRelativePath, *model, materialAsset,
                importedMaterials, &message))
        {
            (void)resources.Release(modelHandle);
            if (error)
                *error = "Could not import materials for model '" +
                    modelRelativePath.generic_string() + "': " + message;
            return false;
        }
        AssetId resolvedModelAsset = modelAsset;
        if (const AssetRecord* resolvedModelRecord = assets->FindByPath(modelRelativePath))
        {
            if (resolvedModelRecord->Type == AssetType::Model)
                resolvedModelAsset = resolvedModelRecord->Id;
        }
        const auto materialFor = [&](int materialIndex) -> AssetId {
            if (materialIndex >= 0 &&
                static_cast<std::size_t>(materialIndex) < importedMaterials.size() &&
                importedMaterials[static_cast<std::size_t>(materialIndex)].IsValid())
                return importedMaterials[static_cast<std::size_t>(materialIndex)];
            return materialAsset;
        };

        std::string rootName = modelRelativePath.stem().string();
        if (rootName.empty())
            rootName = "Model";
        BeginUndoTransaction();
        const Entity root = m_EditScene->CreateEntity(rootName);
        auto& registry = m_EditScene->GetRegistry();
        std::vector<Entity> created{root};
        const auto addRenderable = [&](Entity entity, std::uint32_t meshIndex, bool skinned,
                                       const AssetId& meshMaterial) {
            RenderableComponent renderable;
            renderable.Model = resolvedModelAsset;
            renderable.Material = meshMaterial.IsValid() ? meshMaterial : materialAsset;
            renderable.MeshIndex = meshIndex;
            renderable.Skinned = skinned;
            registry.Emplace<RenderableComponent>(entity, renderable);
        };
        bool rootAssigned = false;
        Transform rootWorld;
        const auto applyMeshTransform = [&](Entity entity, const Transform& meshWorld) {
            if (!rootAssigned)
            {
                rootWorld = meshWorld;
                registry.Get<Transform>(entity) = rootWorld;
            }
            else
                registry.Get<Transform>(entity) = RelativeModelTransform(rootWorld, meshWorld);
            rootAssigned = true;
        };
        for (std::size_t index = 0; index < model->Meshes.size(); ++index)
        {
            const Entity entity = rootAssigned
                ? m_EditScene->CreateEntity(rootName + " [Mesh " + std::to_string(index) + "]")
                : root;
            if (rootAssigned)
            {
                created.push_back(entity);
                if (!m_EditScene->SetParent(entity, root))
                {
                    message = "Could not attach an imported mesh to its model root.";
                    break;
                }
            }
            applyMeshTransform(entity, model->Meshes[index].NodeTransform);
            addRenderable(entity, static_cast<std::uint32_t>(index), false,
                materialFor(model->Meshes[index].MaterialIndex));
        }
        if (message.empty())
        {
            for (std::size_t index = 0; index < model->SkinnedMeshes.size(); ++index)
            {
                const Entity entity = rootAssigned
                    ? m_EditScene->CreateEntity(rootName + " [Skinned Mesh " +
                        std::to_string(index) + "]")
                    : root;
                if (rootAssigned)
                {
                    created.push_back(entity);
                    if (!m_EditScene->SetParent(entity, root))
                    {
                        message = "Could not attach an imported skinned mesh to its model root.";
                        break;
                    }
                }
                applyMeshTransform(entity, model->SkinnedMeshes[index].Mesh.NodeTransform);
                addRenderable(entity, static_cast<std::uint32_t>(index), true,
                    materialFor(model->SkinnedMeshes[index].Mesh.MaterialIndex));
            }
        }
        (void)resources.Release(modelHandle);
        if (!message.empty())
        {
            for (const Entity entity : created)
                (void)m_EditScene->DestroyEntity(entity);
            CancelUndoTransaction();
            if (error)
                *error = message;
            return false;
        }

        (void)SetSelection(root);
        CommitUndoTransaction("Spawn Model");
        AddConsoleMessage("Spawned model: " + modelRelativePath.generic_string());
        return true;
    }

    void Editor::NotifyMaterialChanged() noexcept
    {
        m_EditRuntime.reset();
        m_PreviewRetry = 0.0f;
        m_PreviewErrorReported = false;
    }

    bool Editor::AssignMaterialToEntity(
        Entity entity,
        const AssetId& materialAsset,
        std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error) *error = "Materials can only be assigned in Edit Mode.";
            return false;
        }
        auto& registry = m_EditScene->GetRegistry();
        if (!registry.IsAlive(entity) || !registry.Has<RenderableComponent>(entity))
        {
            if (error) *error = "Target entity does not have a Renderable component.";
            return false;
        }
        AssetRegistry* assets = GetAssetRegistry();
        if (!assets || !assets->IsInitialized())
        {
            if (error) *error = "No active asset registry.";
            return false;
        }
        const AssetRecord* record = assets->Find(materialAsset);
        if (!record || record->Type != AssetType::Material)
        {
            if (error) *error = "Asset is not a registered material.";
            return false;
        }
        RenderableComponent& renderable = registry.Get<RenderableComponent>(entity);
        if (renderable.Material == materialAsset)
            return true;

        BeginUndoTransaction();
        renderable.Material = materialAsset;
        NotifyMaterialChanged();
        CommitUndoTransaction("Assign Material");
        AddConsoleMessage("Assigned material: " + record->RelativePath.generic_string());
        return true;
    }

    bool Editor::MakeMaterialUniqueForEntity(
        Entity entity,
        AssetId* outNewMaterial,
        const MaterialFileData* overrideData,
        std::string* error)
    {
        if (outNewMaterial)
            *outNewMaterial = {};
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error) *error = "Materials can only be made unique in Edit Mode.";
            return false;
        }
        auto& registry = m_EditScene->GetRegistry();
        if (!registry.IsAlive(entity) || !registry.Has<RenderableComponent>(entity))
        {
            if (error) *error = "Target entity does not have a Renderable component.";
            return false;
        }
        AssetRegistry* assets = GetAssetRegistry();
        if (!assets || !assets->IsInitialized())
        {
            if (error) *error = "No active asset registry.";
            return false;
        }
        RenderableComponent& renderable = registry.Get<RenderableComponent>(entity);
        if (!renderable.Material.IsValid())
        {
            if (error) *error = "Entity has no material assigned.";
            return false;
        }

        const std::string preferredName = GetEntityDisplayName(*m_EditScene, entity) + "_Material";
        AssetId uniqueId;
        if (!MakeMaterialUnique(*assets, GetProjectLocations(), renderable.Material,
                preferredName, uniqueId, overrideData, error))
            return false;

        BeginUndoTransaction();
        renderable.Material = uniqueId;
        NotifyMaterialChanged();
        CommitUndoTransaction("Make Material Unique");
        if (outNewMaterial)
            *outNewMaterial = uniqueId;
        if (const AssetRecord* record = assets->Find(uniqueId))
            AddConsoleMessage("Created unique material: " + record->RelativePath.generic_string());
        return true;
    }

    bool Editor::CreateEmptyEntity(std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Entities can only be created in Edit Mode.";
            return false;
        }

        BeginUndoTransaction();
        const Entity entity = m_EditScene->CreateEntity();
        (void)SetSelection(entity);
        CommitUndoTransaction("Create Empty Entity");
        AddConsoleMessage("Created empty entity.");
        return true;
    }

    bool Editor::CreateCamera3D(std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Camera3D entities can only be created in Edit Mode.";
            return false;
        }

        BeginUndoTransaction();
        const Entity entity = m_EditScene->CreateEntity("Camera3D");
        CameraComponent camera;
        camera.Primary = !HasPrimaryCamera(*m_EditScene);
        m_EditScene->GetRegistry().Emplace<CameraComponent>(entity, camera);
        (void)SetSelection(entity);
        CommitUndoTransaction("Create Camera3D");
        AddConsoleMessage(camera.Primary
            ? "Created Camera3D (Primary camera)."
            : "Created Camera3D.");
        return true;
    }

    bool Editor::IsDescendantOfAnySelected(Entity entity) const
    {
        if (!m_EditScene)
            return false;
        for (Entity parent = m_EditScene->GetParent(entity); parent; parent = m_EditScene->GetParent(parent))
        {
            if (std::find(m_SelectedEntities.begin(), m_SelectedEntities.end(), parent) != m_SelectedEntities.end())
                return true;
        }
        return false;
    }

    Entity Editor::DuplicateEntitySubtree(Scene& scene, Entity source, Entity parent)
    {
        RegisterRuntimeComponents();
        return Mofai::CopyEntitySubtree(scene, source, scene, parent, true, true, " Copy", true);
    }

    bool Editor::CopySelectedEntities(std::string* error)
    {
        if (error)
            error->clear();
        if (!m_EditScene || m_PlayState != PlayState::Editing)
        {
            if (error)
                *error = "Entities can only be copied in Edit Mode.";
            return false;
        }
        NormalizeSelection();
        if (m_SelectedEntities.empty())
        {
            if (error)
                *error = "Select at least one entity to copy.";
            return false;
        }

        std::vector<Entity> roots;
        for (const Entity entity : m_SelectedEntities)
        {
            if (!IsDescendantOfAnySelected(entity))
                roots.push_back(entity);
        }
        if (roots.empty())
            roots = m_SelectedEntities;

        RegisterRuntimeComponents();
        Scene clipboardScene;
        for (const Entity root : roots)
            (void)Mofai::CopyEntitySubtree(*m_EditScene, root, clipboardScene, {}, false, false);

        std::ostringstream stream;
        if (!clipboardScene.Save(stream, error))
            return false;
        m_ClipboardEntities = stream.str();
        m_ClipboardAssetId = {};
        m_ClipboardAssetRelativePath.clear();
        m_ClipboardKind = ClipboardContentKind::Entities;
        return true;
    }

    bool Editor::PasteEntities(Entity parent, std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Entities can only be pasted in Edit Mode.";
            return false;
        }
        if (!HasClipboardEntities())
        {
            if (error)
                *error = "No copied entities in clipboard.";
            return false;
        }
        if (parent && !m_EditScene->GetRegistry().IsAlive(parent))
        {
            if (error)
                *error = "Destination parent entity is invalid.";
            return false;
        }

        RegisterRuntimeComponents();
        Scene clipboardScene;
        std::istringstream stream(m_ClipboardEntities);
        if (!clipboardScene.Load(stream, error))
            return false;

        std::vector<Entity> roots;
        for (const Entity entity : clipboardScene.GetEntities())
        {
            if (!clipboardScene.GetParent(entity))
                roots.push_back(entity);
        }
        if (roots.empty())
        {
            if (error)
                *error = "Clipboard scene contains no entities.";
            return false;
        }

        BeginUndoTransaction();
        std::vector<Entity> pasted;
        for (const Entity root : roots)
        {
            const Entity copy = Mofai::CopyEntitySubtree(
                clipboardScene, root, *m_EditScene, parent, true, true);
            if (copy)
                pasted.push_back(copy);
        }
        if (pasted.empty())
        {
            CancelUndoTransaction();
            if (error)
                *error = "Could not paste copied entities.";
            return false;
        }
        (void)SetSelectedEntities(std::move(pasted));
        CommitUndoTransaction("Paste Entities");
        return true;
    }

    bool Editor::CopyAsset(const AssetId& assetId, std::string* error)
    {
        if (error)
            error->clear();
        AssetRegistry* registry = GetAssetRegistry();
        if (!registry || !registry->IsInitialized())
        {
            if (error)
                *error = "No active asset registry.";
            return false;
        }
        const AssetRecord* record = registry->Find(assetId);
        if (!record)
        {
            if (error)
                *error = "Selected asset is not registered.";
            return false;
        }
        m_ClipboardAssetId = record->Id;
        m_ClipboardAssetRelativePath = record->RelativePath;
        m_ClipboardEntities.clear();
        m_ClipboardKind = ClipboardContentKind::Asset;
        return true;
    }

    bool Editor::PasteAsset(
        const std::filesystem::path& destinationFolder,
        AssetId* outNewAssetId,
        std::string* error)
    {
        if (error)
            error->clear();
        if (outNewAssetId)
            *outNewAssetId = {};
        AssetRegistry* registry = GetAssetRegistry();
        if (!registry || !registry->IsInitialized())
        {
            if (error)
                *error = "No active asset registry.";
            return false;
        }
        if (!HasClipboardAsset())
        {
            if (error)
                *error = "No copied asset in clipboard.";
            return false;
        }
        const AssetRecord* source = registry->Find(m_ClipboardAssetId);
        if (!source)
        {
            if (error)
                *error = "Copied asset no longer exists in the registry.";
            return false;
        }

        const std::filesystem::path root = registry->GetRoot();
        const std::filesystem::path sourceAbsolute = root / source->RelativePath;
        std::error_code fsError;
        if (!std::filesystem::is_regular_file(sourceAbsolute, fsError) || fsError)
        {
            if (error)
                *error = "Source asset file does not exist: " + sourceAbsolute.string();
            return false;
        }

        std::filesystem::path normalizedFolder = destinationFolder.lexically_normal();
        if (normalizedFolder == ".")
            normalizedFolder.clear();
        if (!normalizedFolder.empty() && !ValidateAssetRelativePath(normalizedFolder, error))
            return false;

        const std::filesystem::path destDir = normalizedFolder.empty() ? root : root / normalizedFolder;
        if (!std::filesystem::exists(destDir, fsError))
        {
            std::filesystem::create_directories(destDir, fsError);
            if (fsError)
            {
                if (error)
                    *error = "Could not create destination folder: " + destDir.string();
                return false;
            }
        }

        const std::string stem = source->RelativePath.stem().string();
        const std::string ext = source->RelativePath.extension().string();
        std::filesystem::path candidateRelative;
        std::filesystem::path candidateAbsolute;
        for (int index = 1; index < 10000; ++index)
        {
            const std::string suffix = index == 1 ? "_Copy" : "_Copy" + std::to_string(index);
            const std::string filename = stem + suffix + ext;
            candidateRelative = normalizedFolder.empty()
                ? std::filesystem::path(filename)
                : normalizedFolder / filename;
            candidateAbsolute = root / candidateRelative;
            if (!std::filesystem::exists(candidateAbsolute, fsError))
                break;
        }
        if (std::filesystem::exists(candidateAbsolute, fsError))
        {
            if (error)
                *error = "Could not find an unused filename for pasted asset.";
            return false;
        }

        std::filesystem::copy_file(
            sourceAbsolute, candidateAbsolute, std::filesystem::copy_options::none, fsError);
        if (fsError)
        {
            if (error)
                *error = "Could not copy asset file: " + fsError.message();
            return false;
        }

        std::string scanError;
        if (!registry->Scan(&scanError))
        {
            if (error)
                *error = scanError;
            return false;
        }
        if (const AssetRecord* created = registry->FindByPath(candidateRelative))
        {
            if (outNewAssetId)
                *outNewAssetId = created->Id;
        }
        AddConsoleMessage("Pasted asset copy: " + candidateRelative.generic_string());
        return true;
    }

    bool Editor::HandleCopyShortcut(std::string* error)
    {
        if (m_PlayState != PlayState::Editing || m_FocusedPanel == FocusedEditorPanel::CodeEditor)
            return false;
        if (m_FocusedPanel == FocusedEditorPanel::AssetsBrowser)
        {
            const AssetId selected = m_AssetsBrowserPanel.GetSelectedAsset();
            if (!selected.IsValid())
                return false;
            return CopyAsset(selected, error);
        }
        if (m_FocusedPanel == FocusedEditorPanel::Hierarchy ||
            m_FocusedPanel == FocusedEditorPanel::Viewport)
            return CopySelectedEntities(error);
        return false;
    }

    bool Editor::HandlePasteShortcut(std::string* error)
    {
        if (m_PlayState != PlayState::Editing || m_FocusedPanel == FocusedEditorPanel::CodeEditor)
            return false;
        if (m_FocusedPanel == FocusedEditorPanel::AssetsBrowser)
            return PasteAsset(m_AssetsBrowserPanel.GetCurrentFolder(), nullptr, error);
        if (m_FocusedPanel == FocusedEditorPanel::Hierarchy ||
            m_FocusedPanel == FocusedEditorPanel::Viewport)
            return PasteEntities({}, error);
        return false;
    }

    bool Editor::InstantiateScene(
        const std::filesystem::path& scenePath,
        Entity parent,
        Entity* outInstanceRoot,
        std::string* error)
    {
        if (error)
            error->clear();
        if (outInstanceRoot)
            *outInstanceRoot = {};
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Scenes can only be instanced in Edit Mode.";
            return false;
        }

        const std::filesystem::path root = GetProjectRoot();
        std::filesystem::path absolutePath = scenePath;
        std::string relativePath;
        if (scenePath.is_relative())
        {
            relativePath = scenePath.lexically_normal().generic_string();
            if (!root.empty())
                absolutePath = root / scenePath;
        }
        else if (!root.empty())
        {
            std::error_code relError;
            const auto rel = std::filesystem::relative(scenePath, root, relError);
            if (!relError && !rel.empty() && ValidateAssetRelativePath(rel))
                relativePath = rel.lexically_normal().generic_string();
            else
                relativePath = scenePath.lexically_normal().generic_string();
        }
        else
        {
            relativePath = scenePath.lexically_normal().generic_string();
        }

        // Prevent directly instancing the currently open scene file into itself.
        if (!m_SceneFile.empty())
        {
            std::error_code eqError;
            if (std::filesystem::equivalent(absolutePath, m_SceneFile, eqError) && !eqError)
            {
                if (error)
                    *error = "Cannot instance scene '" + relativePath +
                        "' into itself because it would create a recursive cycle.";
                return false;
            }
        }

        RegisterRuntimeComponents();
        BeginUndoTransaction();
        std::vector<Entity> createdRoots;
        std::vector<std::string> warnings;
        if (!Mofai::InstantiateSceneAsset(
                *m_EditScene, absolutePath, relativePath, parent, createdRoots, error, true, &warnings))
        {
            CancelUndoTransaction();
            return false;
        }
        for (const std::string& warning : warnings)
            AddConsoleMessage(warning);
        if (!createdRoots.empty())
        {
            if (outInstanceRoot)
                *outInstanceRoot = createdRoots.front();
            (void)SetSelectedEntities(createdRoots);
        }
        CommitUndoTransaction("Instance Scene");
        AddConsoleMessage("Instanced scene: " + relativePath);
        return true;
    }

    bool Editor::RefreshSceneInstance(Entity instanceRoot, std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Scene instances can only be refreshed in Edit Mode.";
            return false;
        }
        RegisterRuntimeComponents();
        BeginUndoTransaction();
        std::vector<std::string> warnings;
        if (!Mofai::RefreshSceneInstance(*m_EditScene, instanceRoot, GetProjectRoot(), &warnings, error))
        {
            CancelUndoTransaction();
            return false;
        }
        for (const std::string& warning : warnings)
            AddConsoleMessage(warning);
        CommitUndoTransaction("Refresh Scene Instance");
        AddConsoleMessage("Refreshed scene instance: " + std::string(m_EditScene->GetName(instanceRoot)));
        return true;
    }

    bool Editor::RefreshAllSceneInstances(
        bool forceAll,
        std::size_t* outRefreshed,
        std::string* error)
    {
        if (error)
            error->clear();
        if (outRefreshed)
            *outRefreshed = 0;
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Scene instances can only be refreshed in Edit Mode.";
            return false;
        }
        RegisterRuntimeComponents();
        std::size_t refreshed = 0;
        std::vector<std::string> warnings;
        BeginUndoTransaction();
        const bool ok = Mofai::RefreshSceneInstances(
            *m_EditScene, GetProjectRoot(), forceAll, refreshed, &warnings, error);
        for (const std::string& warning : warnings)
            AddConsoleMessage(warning);
        if (ok && refreshed > 0)
            CommitUndoTransaction("Refresh Scene Instances");
        else
            CancelUndoTransaction();
        if (outRefreshed)
            *outRefreshed = refreshed;
        return ok;
    }

    bool Editor::UnpackSceneInstance(Entity instanceRoot, std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Scene instances can only be unpacked in Edit Mode.";
            return false;
        }
        BeginUndoTransaction();
        if (!Mofai::UnpackSceneInstance(*m_EditScene, instanceRoot))
        {
            CancelUndoTransaction();
            if (error)
                *error = "Entity is not a scene instance root.";
            return false;
        }
        CommitUndoTransaction("Unpack Scene Instance");
        return true;
    }

    bool Editor::OpenInstanceSourceScene(Entity instanceRoot, std::string* error)
    {
        if (error)
            error->clear();
        if (!m_EditScene || !instanceRoot || !m_EditScene->GetRegistry().IsAlive(instanceRoot) ||
            !m_EditScene->GetRegistry().Has<SceneInstanceComponent>(instanceRoot))
        {
            if (error)
                *error = "Entity is not a scene instance root.";
            return false;
        }
        const std::string sourceScene = m_EditScene->GetRegistry().Get<SceneInstanceComponent>(instanceRoot).SourceScene;
        return OpenScene(sourceScene, error);
    }

    bool Editor::DuplicateEntity(Entity entity, Entity& duplicate, std::string* error)
    {
        if (error)
            error->clear();
        duplicate = {};
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Entities can only be duplicated in Edit Mode.";
            return false;
        }
        if (!entity || !m_EditScene->GetRegistry().IsAlive(entity))
        {
            if (error)
                *error = "Cannot duplicate an invalid entity.";
            return false;
        }
        BeginUndoTransaction();
        duplicate = DuplicateEntitySubtree(*m_EditScene, entity, m_EditScene->GetParent(entity));
        if (!duplicate)
        {
            CancelUndoTransaction();
            if (error)
                *error = "Could not duplicate the entity.";
            return false;
        }
        (void)SetSelection(duplicate);
        CommitUndoTransaction("Duplicate Entity");
        return true;
    }

    bool Editor::DuplicateSelected(std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Entities can only be duplicated in Edit Mode.";
            return false;
        }
        NormalizeSelection();
        if (m_SelectedEntities.empty())
        {
            if (error)
                *error = "Select at least one entity to duplicate.";
            return false;
        }
        const std::vector<Entity> selected = m_SelectedEntities;
        std::vector<Entity> roots;
        for (const Entity entity : selected)
        {
            if (!IsDescendantOfAnySelected(entity))
                roots.push_back(entity);
        }
        if (roots.empty())
            roots = selected;
        BeginUndoTransaction();
        std::vector<Entity> duplicates;
        for (const Entity root : roots)
        {
            const Entity duplicate = DuplicateEntitySubtree(*m_EditScene, root, m_EditScene->GetParent(root));
            if (duplicate)
                duplicates.push_back(duplicate);
        }
        if (duplicates.empty())
        {
            CancelUndoTransaction();
            if (error)
                *error = "Could not duplicate the selected entities.";
            return false;
        }
        (void)SetSelectedEntities(std::move(duplicates));
        CommitUndoTransaction("Duplicate Selection");
        return true;
    }

    bool Editor::DeleteSelected(std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_ActiveScene != m_EditScene)
        {
            if (error)
                *error = "Entities can only be deleted in Edit Mode.";
            return false;
        }
        NormalizeSelection();
        if (m_SelectedEntities.empty())
        {
            if (error)
                *error = "Select at least one entity to delete.";
            return false;
        }
        const std::vector<Entity> selected = m_SelectedEntities;
        BeginUndoTransaction();
        bool removedPrimaryCamera = false;
        bool destroyed = false;
        for (const Entity entity : selected)
        {
            if (m_EditScene->GetRegistry().IsAlive(entity) &&
                m_EditScene->GetRegistry().Has<CameraComponent>(entity) &&
                m_EditScene->GetRegistry().Get<CameraComponent>(entity).Primary)
            {
                removedPrimaryCamera = true;
            }
            if (m_EditScene->GetRegistry().IsAlive(entity))
                destroyed = m_EditScene->DestroyEntity(entity) || destroyed;
        }
        ClearSelection();
        if (!destroyed)
        {
            CancelUndoTransaction();
            if (error)
                *error = "Selected entities could not be deleted.";
            return false;
        }
        CommitUndoTransaction("Delete Selection");
        if (removedPrimaryCamera)
            AddConsoleMessage("Deleted the Primary camera. Select another Camera3D and enable Primary in Properties.");
        return true;
    }

    std::string Editor::CaptureSceneSnapshot() const
    {
        if (!m_EditScene)
            return {};
        RegisterRuntimeComponents();
        std::ostringstream output;
        std::string error;
        if (!m_EditScene->Save(output, &error))
            return {};
        return output.str();
    }

    std::vector<std::uint32_t> Editor::CollectSelectionIndices() const
    {
        std::vector<std::uint32_t> indices;
        const auto add = [&indices](Entity entity) {
            if (!entity)
                return;
            const std::uint32_t index = entity.GetIndex();
            if (std::find(indices.begin(), indices.end(), index) == indices.end())
                indices.push_back(index);
        };
        if (!m_SelectedEntities.empty())
        {
            for (const Entity entity : m_SelectedEntities)
                add(entity);
        }
        else
        {
            add(m_Selection);
        }
        return indices;
    }

    void Editor::RestoreSelectionFromIndices(const std::vector<std::uint32_t>& indices) noexcept
    {
        if (!m_EditScene)
        {
            ClearSelection();
            return;
        }
        std::vector<Entity> restored;
        for (const std::uint32_t index : indices)
        {
            for (const Entity entity : m_EditScene->GetEntities())
            {
                if (entity.GetIndex() == index)
                {
                    restored.push_back(entity);
                    break;
                }
            }
        }
        (void)SetSelectedEntities(std::move(restored));
    }

    void Editor::SyncHistoryBaseline() noexcept
    {
        m_HistoryBaseline = CaptureSceneSnapshot();
        m_HistoryBaselineSelection = CollectSelectionIndices();
        m_UndoTransactionActive = false;
        m_UndoTransactionBefore.clear();
        m_UndoTransactionSelection.clear();
        m_PendingHistoryLabel.clear();
        MarkActiveDocumentDirty();
    }

    void Editor::ClearUndoHistory() noexcept
    {
        m_History.Clear();
        m_UndoTransactionActive = false;
        m_UndoTransactionBefore.clear();
        m_UndoTransactionSelection.clear();
        m_PendingHistoryLabel.clear();
    }

    void Editor::FlushPendingSceneChange()
    {
        if (m_PendingHistoryLabel.empty() || m_UndoTransactionActive ||
            m_PlayState != PlayState::Editing || !m_EditScene)
            return;
        if (ImGui::IsAnyItemActive() || m_ViewportController.IsInteracting())
            return;
        std::string label = std::move(m_PendingHistoryLabel);
        m_PendingHistoryLabel.clear();
        NotifySceneChanged(std::move(label));
    }

    void Editor::NotifySceneChangedDeferred(std::string label)
    {
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_UndoTransactionActive)
            return;
        m_PendingHistoryLabel = std::move(label);
    }

    void Editor::BeginUndoTransaction() noexcept
    {
        if (m_UndoTransactionActive || m_PlayState != PlayState::Editing || !m_EditScene)
            return;
        m_PendingHistoryLabel.clear();
        m_UndoTransactionActive = true;
        m_UndoTransactionBefore = CaptureSceneSnapshot();
        m_UndoTransactionSelection = CollectSelectionIndices();
    }

    void Editor::CommitUndoTransaction(std::string label)
    {
        if (!m_UndoTransactionActive)
            return;
        m_UndoTransactionActive = false;
        std::string before = std::move(m_UndoTransactionBefore);
        std::vector<std::uint32_t> beforeSelection = std::move(m_UndoTransactionSelection);
        m_UndoTransactionBefore.clear();
        m_UndoTransactionSelection.clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene)
            return;
        std::string after = CaptureSceneSnapshot();
        if (!before.empty() && before != after)
        {
            const std::vector<std::uint32_t> afterSelection = CollectSelectionIndices();
            (void)m_History.Push(std::move(label), std::move(before), after,
                std::move(beforeSelection), afterSelection);
        }
        m_HistoryBaseline = std::move(after);
        m_HistoryBaselineSelection = CollectSelectionIndices();
        MarkActiveDocumentDirty();
    }

    void Editor::CancelUndoTransaction() noexcept
    {
        m_UndoTransactionActive = false;
        m_UndoTransactionBefore.clear();
        m_UndoTransactionSelection.clear();
    }

    void Editor::NotifySceneChanged(std::string label)
    {
        if (m_PlayState != PlayState::Editing || !m_EditScene || m_UndoTransactionActive)
            return;
        std::string after = CaptureSceneSnapshot();
        if (after.empty())
            return;
        if (m_HistoryBaseline.empty())
        {
            SyncHistoryBaseline();
            return;
        }
        if (m_HistoryBaseline != after)
        {
            const std::vector<std::uint32_t> afterSelection = CollectSelectionIndices();
            (void)m_History.Push(std::move(label), m_HistoryBaseline, after,
                m_HistoryBaselineSelection, afterSelection);
            m_HistoryBaselineSelection = afterSelection;
        }
        m_HistoryBaseline = std::move(after);
        MarkActiveDocumentDirty();
    }

    bool Editor::ApplySceneSnapshot(const std::string& snapshot, std::string* error)
    {
        if (error)
            error->clear();
        if (!m_EditScene || snapshot.empty())
        {
            if (error)
                *error = "Scene snapshot is empty.";
            return false;
        }
        RegisterRuntimeComponents();
        Scene validation;
        std::string message;
        std::vector<std::string> warnings;
        {
            std::istringstream stream(snapshot);
            if (!validation.Load(stream, &message, &warnings))
            {
                if (error)
                    *error = message;
                return false;
            }
        }
        {
            std::istringstream stream(snapshot);
            if (!m_EditScene->Load(stream, &message, &warnings))
            {
                if (error)
                    *error = message;
                return false;
            }
        }
        for (const std::string& warning : warnings)
            AddConsoleMessage(warning);
        m_EditRuntime.reset();
        m_PreviewRetry = 0.0f;
        m_PreviewErrorReported = false;
        m_ViewportController.CancelInteraction();
        m_ObjectCreationWindow.Close();
        m_PendingHistoryLabel.clear();
        return true;
    }

    bool Editor::Undo(std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene)
        {
            if (error)
                *error = "Undo is only available in Edit Mode.";
            return false;
        }
        if (!m_History.CanUndo())
        {
            if (error)
                *error = "Nothing to undo.";
            return false;
        }
        const std::string label = m_History.GetUndoLabel();
        std::string snapshot;
        std::vector<std::uint32_t> selection;
        if (!m_History.Undo(snapshot, selection) || !ApplySceneSnapshot(snapshot, error))
        {
            if (error && error->empty())
                *error = "Could not restore the undo snapshot.";
            return false;
        }
        RestoreSelectionFromIndices(selection);
        SyncHistoryBaseline();
        AddConsoleMessage("Undo: " + label);
        return true;
    }

    bool Editor::Redo(std::string* error)
    {
        if (error)
            error->clear();
        if (m_PlayState != PlayState::Editing || !m_EditScene)
        {
            if (error)
                *error = "Redo is only available in Edit Mode.";
            return false;
        }
        if (!m_History.CanRedo())
        {
            if (error)
                *error = "Nothing to redo.";
            return false;
        }
        const std::string label = m_History.GetRedoLabel();
        std::string snapshot;
        std::vector<std::uint32_t> selection;
        if (!m_History.Redo(snapshot, selection) || !ApplySceneSnapshot(snapshot, error))
        {
            if (error && error->empty())
                *error = "Could not restore the redo snapshot.";
            return false;
        }
        RestoreSelectionFromIndices(selection);
        SyncHistoryBaseline();
        AddConsoleMessage("Redo: " + label);
        return true;
    }

    bool Editor::SetProjectRoot(const std::filesystem::path& root, std::string* error)
    {
        StopProject();
        StopPlay();
        m_EditRuntime.reset();
        if (error)
            error->clear();
        if (root.empty())
        {
            m_ProjectManager.CloseProject();
            m_TransientRegistry.Clear();
            ClearSceneDocuments();
            return true;
        }

        AssetRegistry replacement;
        std::string scanError;
        if (!replacement.Initialize(root, ".mofai/assets.artdb", &scanError) ||
            !replacement.Scan(&scanError))
        {
            if (error)
                *error = scanError;
            return false;
        }
        m_ProjectManager.CloseProject();
        ClearSceneDocuments();
        m_TransientRegistry = std::move(replacement);
        ResetBuildMetadata();
        AddConsoleMessage("Transient project asset root loaded: " + m_TransientRegistry.GetRoot().string());
        for (const std::string& warning : m_TransientRegistry.GetWarnings())
            AddConsoleMessage(warning);
        return true;
    }

    void Editor::LogProjectWarnings(const Project& project)
    {
        for (const std::string& warning : project.GetWarnings())
            AddConsoleMessage(warning);
    }

    bool Editor::CreateProject(
        const std::filesystem::path& location,
        std::string_view projectName,
        std::string* error)
    {
        return CreateProject(location, projectName, ProjectCreationOptions{}, error);
    }

    bool Editor::CreateProject(
        const std::filesystem::path& location,
        std::string_view projectName,
        const ProjectCreationOptions& options,
        std::string* error)
    {
        StopProject();
        StopPlay();
        m_EditRuntime.reset();
        if (error)
            error->clear();
        std::string message;
        if (!m_ProjectManager.CreateProject(location, projectName, options, &message))
        {
            if (error)
                *error = message;
            return false;
        }
        m_TransientRegistry.Clear();
        const Project* project = m_ProjectManager.GetActiveProject();
        AddConsoleMessage("Created project: " + project->GetSettings().Name + " (" +
            project->GetProjectFilePath().string() + ")");
        LogProjectWarnings(*project);
        RefreshBuildMetadata();
        LoadProjectScene();
        MarkProjectHubCloseRequested();
        return true;
    }

    bool Editor::UpdateProjectSettings(
        const ProjectSettings& settings,
        std::string* error)
    {
        if (!m_ProjectManager.GetActiveProject())
        {
            if (error)
                *error = "No active project to update.";
            return false;
        }
        if (!m_ProjectManager.UpdateProjectSettings(settings, error))
            return false;
        AddConsoleMessage("Project settings updated.");
        return true;
    }

    bool Editor::OpenProject(
        const std::filesystem::path& projectFile,
        std::string* error)
    {
        return OpenProject(projectFile, ProjectOpenOptions{}, error);
    }

    bool Editor::OpenProject(
        const std::filesystem::path& projectFile,
        const ProjectOpenOptions& options,
        std::string* error)
    {
        StopProject();
        StopPlay();
        m_EditRuntime.reset();
        ClearPendingVersionMismatch();
        if (error)
            error->clear();
        std::string message;
        EngineVersionCheck versionCheck;
        if (!options.AllowEngineVersionMismatch &&
            ProjectManager::InspectProjectVersion(projectFile, versionCheck) &&
            versionCheck.RequiresConfirmation())
        {
            m_HasPendingVersionMismatch = true;
            m_PendingVersionMismatchProject = projectFile;
            m_PendingVersionMismatch = versionCheck;
            if (error)
                *error = versionCheck.Message;
            AddConsoleMessage("Version mismatch: " + versionCheck.Message);
            return false;
        }
        if (!m_ProjectManager.OpenProject(projectFile, options, &message))
        {
            if (error)
                *error = message;
            return false;
        }
        m_TransientRegistry.Clear();
        const Project* project = m_ProjectManager.GetActiveProject();
        AddConsoleMessage("Opened project: " + project->GetSettings().Name + " (" +
            project->GetProjectFilePath().string() + ")");
        LogProjectWarnings(*project);
        RefreshBuildMetadata();
        LoadProjectScene();
        MarkProjectHubCloseRequested();
        return true;
    }

    bool Editor::ImportFolder(
        const std::filesystem::path& folder,
        std::string_view projectName,
        std::string* error)
    {
        StopProject();
        StopPlay();
        m_EditRuntime.reset();
        if (error)
            error->clear();
        std::string message;
        if (!m_ProjectManager.ImportFolder(folder, projectName, &message))
        {
            if (error)
                *error = message;
            return false;
        }
        m_TransientRegistry.Clear();
        const Project* project = m_ProjectManager.GetActiveProject();
        AddConsoleMessage("Imported project folder: " + project->GetRoot().string() + " as " +
            project->GetSettings().Name);
        LogProjectWarnings(*project);
        RefreshBuildMetadata();
        LoadProjectScene();
        MarkProjectHubCloseRequested();
        return true;
    }

    void Editor::CloseProject()
    {
        StopProject();
        StopPlay();
        m_EditRuntime.reset();
        const bool hadProject = HasActiveProject() || IsTransientProjectRoot();
        m_ProjectManager.CloseProject();
        m_TransientRegistry.Clear();
        ClearSceneDocuments();
        ResetBuildMetadata();
        m_ObjectCreationWindow.Close();
        if (m_EditScene) m_EditScene->Clear();
        m_SceneFile.clear();
        m_Selection = {};
        m_SelectedEntities.clear();
        ClearUndoHistory();
        SyncHistoryBaseline();
        if (hadProject)
            AddConsoleMessage("Closed project.");
    }

    void Editor::ShowProjectHub(bool visible) noexcept
    {
        if (visible)
        {
            GetOrCreateProjectHub().SetVisible(true);
            return;
        }
        if (m_ProjectHub)
            m_ProjectHub->SetVisible(false);
    }

    bool Editor::IsProjectHubVisible() const noexcept
    {
        return m_ProjectHub && m_ProjectHub->IsVisible();
    }

    void Editor::SetNativeWindowHandle(void* handle) noexcept
    {
        m_NativeWindowHandle = handle;
        if (m_ProjectHub)
            m_ProjectHub->SetNativeWindowHandle(handle);
    }

    ProjectHub& Editor::GetOrCreateProjectHub()
    {
        if (!m_ProjectHub)
        {
            m_ProjectHub = std::make_unique<ProjectHub>();
            m_ProjectHub->SetNativeWindowHandle(m_NativeWindowHandle);
        }
        return *m_ProjectHub;
    }

    void Editor::MarkProjectHubCloseRequested() noexcept
    {
        if (m_ProjectHub)
            m_ProjectHubCloseRequested = true;
    }

    void Editor::PollProjectHubLifecycle() noexcept
    {
        if (!m_ProjectHubCloseRequested)
            return;
        m_ProjectHubCloseRequested = false;
        m_ProjectHub.reset();
    }

    bool Editor::HasActiveProject() const noexcept
    {
        return m_ProjectManager.HasActiveProject();
    }

    bool Editor::IsTransientProjectRoot() const noexcept
    {
        return m_TransientRegistry.IsInitialized();
    }

    Project* Editor::GetActiveProject() noexcept
    {
        return m_ProjectManager.GetActiveProject();
    }

    const Project* Editor::GetActiveProject() const noexcept
    {
        return m_ProjectManager.GetActiveProject();
    }

    AssetRegistry* Editor::GetAssetRegistry() noexcept
    {
        if (Project* project = m_ProjectManager.GetActiveProject())
            return &project->GetAssetRegistry();
        return m_TransientRegistry.IsInitialized() ? &m_TransientRegistry : nullptr;
    }

    const AssetRegistry* Editor::GetAssetRegistry() const noexcept
    {
        if (const Project* project = m_ProjectManager.GetActiveProject())
            return &project->GetAssetRegistry();
        return m_TransientRegistry.IsInitialized() ? &m_TransientRegistry : nullptr;
    }

    std::filesystem::path Editor::GetProjectRoot() const
    {
        const AssetRegistry* registry = GetAssetRegistry();
        return registry ? registry->GetRoot() : std::filesystem::path{};
    }

    ProjectResourceLocations Editor::GetProjectLocations() const
    {
        const std::filesystem::path root = GetProjectRoot();
        if (const Project* project = m_ProjectManager.GetActiveProject())
            return ResolveProjectLocations(project->GetSettings(), project->GetRoot());
        return ResolveProjectLocations(ProjectSettings{}, root);
    }

    std::filesystem::path Editor::GetDefaultLayoutFilePath()
    {
#ifdef _WIN32
        auto root = EnvironmentPath("APPDATA");
        if (root.empty())
            root = std::filesystem::current_path();
        return root / "Mofai" / "EditorLayout.ini";
#elif defined(__APPLE__)
        auto root = EnvironmentPath("HOME");
        if (root.empty())
            root = std::filesystem::current_path();
        return root / "Library" / "Application Support" / "Mofai" / "EditorLayout.ini";
#else
        auto root = EnvironmentPath("XDG_CONFIG_HOME");
        if (root.empty())
        {
            root = EnvironmentPath("HOME");
            if (!root.empty())
                root /= ".config";
        }
        if (root.empty())
            root = std::filesystem::current_path();
        return root / "Mofai" / "EditorLayout.ini";
#endif
    }

    bool Editor::SetLayoutFile(const std::filesystem::path& path, std::string* error)
    {
        if (error)
            error->clear();
        if (path.empty())
        {
            if (error)
                *error = "Editor layout path cannot be empty.";
            return false;
        }
        std::error_code filesystemError;
        const auto parent = path.parent_path();
        if (!parent.empty())
            std::filesystem::create_directories(parent, filesystemError);
        if (filesystemError)
        {
            if (error)
                *error = "Could not create the editor configuration directory: " + filesystemError.message();
            return false;
        }

        const std::filesystem::path versionPath = LayoutVersionPath(path);
        std::string layoutVersion;
        {
            std::ifstream versionInput(versionPath, std::ios::binary);
            if (versionInput)
                std::getline(versionInput, layoutVersion);
        }
        if (layoutVersion != LayoutSchemaVersion)
        {
            // Persisted layouts from an older schema would otherwise keep the old default docking.
            std::error_code removeError;
            if (std::filesystem::exists(path, removeError) && !removeError)
            {
                std::filesystem::remove(path, removeError);
                if (removeError)
                {
                    if (error)
                        *error = "Could not migrate the editor layout file: " + removeError.message();
                    return false;
                }
            }
            std::ofstream versionOutput(versionPath, std::ios::binary | std::ios::trunc);
            versionOutput << LayoutSchemaVersion << '\n';
            if (!versionOutput)
            {
                if (error)
                    *error = "Could not write the editor layout version: " + versionPath.string();
                return false;
            }
        }

        m_LayoutFile = path;
        m_LayoutFileUtf8 = m_LayoutFile.string();
        if (ImGui::GetCurrentContext())
            ImGui::GetIO().IniFilename = m_LayoutFileUtf8.c_str();
        return true;
    }

    void Editor::AddConsoleMessage(std::string message)
    {
        constexpr std::size_t MaximumConsoleMessages = 1000;
        if (m_ConsoleMessages.size() == MaximumConsoleMessages)
            m_ConsoleMessages.erase(m_ConsoleMessages.begin());
        m_ConsoleMessages.push_back(std::move(message));
    }

    std::pair<int, int> Editor::ToPixelSize(PanelSize size) const noexcept
    {
        if (!std::isfinite(size.Width) || !std::isfinite(size.Height) || size.Width <= 1.0f || size.Height <= 1.0f)
            return {};
        const auto width = std::clamp(std::lround(size.Width * m_FramebufferScaleX), 1L, 16384L);
        const auto height = std::clamp(std::lround(size.Height * m_FramebufferScaleY), 1L, 16384L);
        return {static_cast<int>(width), static_cast<int>(height)};
    }

    float Editor::GetViewportFovDegrees() const noexcept
    {
        return m_ViewportController.GetCamera().GetVerticalFovDegrees();
    }

    void Editor::SetViewportFovDegrees(float degrees) noexcept
    {
        m_ViewportController.GetCamera().SetVerticalFovDegrees(degrees);
    }

    std::pair<int, int> Editor::GetViewportRenderSize() const noexcept
    {
        return ToPixelSize(m_ViewportContentSize);
    }

    std::pair<int, int> Editor::GetGameRenderSize() const noexcept
    {
        return ToPixelSize(m_GameContentSize);
    }

    void Editor::TriggerProjectBuild()
    {
        const std::filesystem::path root = GetProjectRoot();
        if (root.empty() || m_BuildInProgress)
            return;

        m_BuildDiagnostics.clear();
        m_LastBuildSuccessful = false;
        m_LastBuildError.clear();
        GamePanel& gamePanel = EnsureGamePanel();
        if (!gamePanel.IsOpen())
            gamePanel.RequestPanelRedock();
        gamePanel.SetOpen(true);
        AddConsoleMessage("Starting project build...");
        const Project* project = GetActiveProject();
        const ProjectSettings settings = project ? project->GetSettings() : ProjectSettings{};
        Scripting::ScriptEngine engine(
            root, DefaultProjectBuildDirectory, settings.BuildConfiguration);
        m_ActiveBuild = engine.BuildCurrentProjectAsync();
        m_BuildInProgress = true;
    }

    void Editor::PollBuildCompletion()
    {
        if (!m_BuildInProgress || !m_ActiveBuild.valid())
            return;
        if (m_ActiveBuild.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready)
            return;

        Scripting::BuildResult result = m_ActiveBuild.get();
        m_BuildInProgress = false;
        m_BuildDiagnostics = std::move(result.Diagnostics);
        m_LastBuildSuccessful = result.Success;
        m_LastBuildError.clear();

        AddConsoleMessage(result.Success ? "Build succeeded." : "Build failed.");
        if (!result.Success)
        {
            if (!result.Diagnostics.empty())
                m_LastBuildError = result.Diagnostics.front().Message;
            if (m_LastBuildError.empty())
                m_LastBuildError = "CMake configure or build failed. See the Console for output.";
            AddConsoleMessage("Build error: " + m_LastBuildError);
        }
        else
        {
            const std::filesystem::path projectRoot = GetProjectRoot();
            Scripting::ProjectBuildMetadata builtMetadata;
            builtMetadata.CMakeRootFile = GetProjectCMakeListsFile(projectRoot);
            builtMetadata.BuildDirectory = GetProjectBuildDirectory(projectRoot);
            builtMetadata.BuildConfiguration = result.BuildConfiguration;
            builtMetadata.TargetName = result.TargetName;
            builtMetadata.Executable = result.Executable;
            builtMetadata.Executables = result.Executables;
            if (!result.Executable.empty())
            {
                AddConsoleMessage("Built executable: " + result.Executable.string());
            }
            else
            {
                AddConsoleMessage(
                    "Build produced no executable target; Play Built Project will report it as unavailable.");
            }
            RefreshBuildMetadata();
            if (!m_HasBuildMetadata)
            {
                m_BuildMetadata = std::move(builtMetadata);
                m_HasBuildMetadata = true;
            }
        }

        if (!result.Output.empty())
        {
            std::istringstream stream(result.Output);
            std::string line;
            while (std::getline(stream, line))
                AddConsoleMessage(line);
        }
    }

    void Editor::RefreshBuildMetadata()
    {
        m_HasBuildMetadata = false;
        m_BuildMetadata = {};
        const std::filesystem::path root = GetProjectRoot();
        if (root.empty() || !HasActiveProject())
            return;
        Scripting::ProjectBuildMetadata loaded;
        std::string metadataError;
        if (Scripting::ScriptEngine::LoadBuildMetadata(root, loaded, &metadataError))
        {
            m_BuildMetadata = std::move(loaded);
            m_HasBuildMetadata = true;
        }
    }

    void Editor::ResetBuildMetadata()
    {
        m_HasBuildMetadata = false;
        m_BuildMetadata = {};
        m_LastBuildSuccessful = false;
        m_LastBuildError.clear();
    }

    void Editor::PollGameProcess()
    {
        if (!m_GameProcess.HasProcess() && !m_GameProcess.HasExitCode())
            return;
        if (m_GameProcess.IsRunning())
            return;
        if (m_GameProcess.HasExitCode())
        {
            const int exitCode = m_GameProcess.GetExitCode();
            AddConsoleMessage("Game process exited with code " + std::to_string(exitCode) + ".");
        }
        m_GameProcess.Reset();
    }

    bool Editor::IsGameRunning()
    {
        PollGameProcess();
        return m_GameProcess.HasProcess() && m_GameProcess.IsRunning();
    }

    bool Editor::IsProjectBuildOutdated() const
    {
        const Project* project = GetActiveProject();
        if (!project || !m_HasBuildMetadata || m_BuildMetadata.Executable.empty())
            return false;
        const ProjectSettings& settings = project->GetSettings();
        const std::filesystem::path expectedBuildDirectory =
            GetProjectBuildDirectory(project->GetRoot());
        return Scripting::ScriptEngine::IsBuildOutdated(
            project->GetRoot(), m_BuildMetadata,
            settings.BuildConfiguration, expectedBuildDirectory);
    }

    bool Editor::PlayProject(std::string* error)
    {
        if (error)
            error->clear();
        auto fail = [&](std::string message) {
            if (error)
                *error = message;
            AddConsoleMessage("Play failed: " + message);
            return false;
        };
        if (!HasActiveProject())
            return fail("No active project. Open a project before playing.");
        if (m_BuildInProgress)
            return fail("A project build is in progress. Wait for the build to finish before playing.");
        PollGameProcess();
        if (m_GameProcess.IsRunning())
            return fail("A game process is already running. Stop it before playing again.");
        m_GameProcess.Reset();
        RefreshBuildMetadata();
        const Project* project = GetActiveProject();
        if (!project || !m_HasBuildMetadata || m_BuildMetadata.Executable.empty())
            return fail("No built executable is available. Build the project before playing.");
        std::error_code filesystemError;
        if (!std::filesystem::is_regular_file(m_BuildMetadata.Executable, filesystemError) ||
            filesystemError)
        {
            return fail("The built executable is missing: " +
                m_BuildMetadata.Executable.string() + ". Rebuild the project before playing.");
        }
        if (IsProjectBuildOutdated())
        {
            return fail("The built executable is outdated because project sources or build settings changed. "
                "Rebuild the project before playing.");
        }
        const std::filesystem::path projectFile = project->GetProjectFilePath();
        const std::filesystem::path workingDirectory = project->GetRoot();
        std::string launchError;
        if (!m_GameProcess.Start(
                m_BuildMetadata.Executable, {projectFile.string()}, workingDirectory, &launchError))
        {
            return fail("Could not start the built executable: " + launchError);
        }
        AddConsoleMessage("Launched game executable: " + m_BuildMetadata.Executable.string() +
            " (project: " + projectFile.string() + ")");
        return true;
    }

    void Editor::StopProject()
    {
        if (!m_GameProcess.HasProcess() && !m_GameProcess.HasExitCode())
            return;
        const bool wasRunning = m_GameProcess.IsRunning();
        if (wasRunning)
        {
            m_GameProcess.Stop();
            AddConsoleMessage("Stopped game process.");
        }
        m_GameProcess.Reset();
    }

    void Editor::PrepareFrame(const UI::ImGuiLayer& ui)
    {
        if (!ui.IsFrameActive())
            return;
        PollBuildCompletion();
        PollGameProcess();
        PollProjectHubLifecycle();
        if (m_ProjectHub)
            m_ProjectHub->PollNativeDialog();
        ApplyMofaiTheme();
        NormalizeSelection();
        if (!m_LayoutFileUtf8.empty())
            ImGui::GetIO().IniFilename = m_LayoutFileUtf8.c_str();

        const ImVec2 framebufferScale = ImGui::GetIO().DisplayFramebufferScale;
        m_FramebufferScaleX = framebufferScale.x > 0.0f ? framebufferScale.x : 1.0f;
        m_FramebufferScaleY = framebufferScale.y > 0.0f ? framebufferScale.y : 1.0f;
        // The Project Hub is the first interface; the workspace is only laid out behind it.
        if (IsProjectHubVisible())
        {
            m_ViewportContentSize = {};
            m_GameContentSize = {};
            return;
        }
        RenderDockspace();
        m_ViewportContentSize = m_ViewportPanel.MeasureContent();
        m_GameContentSize = m_GamePanel ? m_GamePanel->MeasureContent() : PanelSize{};
    }

    void Editor::Render(
        const UI::ImGuiLayer& ui,
        RenderTargetView viewportImage,
        RenderTargetView gameImage,
        float deltaSeconds)
    {
        if (!ui.IsFrameActive())
            return;
        if (m_ProjectHub && m_ProjectHub->IsVisible())
        {
            // Hub-first interface: render only the hub; a successful project op destroys it.
            m_ProjectHub->Render(*this);
            PollProjectHubLifecycle();
            return;
        }
        m_LastDeltaSeconds = deltaSeconds;
        FlushPendingSceneChange();
        if (m_PlayState == PlayState::Editing && HasActiveProject() &&
            !ImGui::GetIO().WantTextInput)
        {
            if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S))
            {
                if (!m_SceneSaveDialog.IsOpen())
                    RequestSaveSceneDialog();
            }
            else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S))
            {
                if (m_SceneFile.empty())
                    RequestSaveSceneDialog();
                else
                {
                    std::string error;
                    if (!SaveScene(&error))
                        AddConsoleMessage("Save scene failed: " + error);
                }
            }
        }
        RenderSceneSaveDialog();
        if (m_PlayState == PlayState::Editing && m_ActiveScene && !ImGui::GetIO().WantTextInput &&
            !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) &&
            !m_ViewportController.IsInteracting())
        {
            std::string error;
            if (CanUndo() && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z))
            {
                if (!Undo(&error))
                    AddConsoleMessage("Undo failed: " + error);
            }
            else if (CanRedo() && (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y) ||
                ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z)))
            {
                if (!Redo(&error))
                    AddConsoleMessage("Redo failed: " + error);
            }
            else if (m_FocusedPanel != FocusedEditorPanel::CodeEditor &&
                ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C))
            {
                if (!HandleCopyShortcut(&error) && !error.empty())
                    AddConsoleMessage("Copy failed: " + error);
            }
            else if (m_FocusedPanel != FocusedEditorPanel::CodeEditor &&
                ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V))
            {
                if (!HandlePasteShortcut(&error) && !error.empty())
                    AddConsoleMessage("Paste failed: " + error);
            }
            else if (!m_SelectedEntities.empty() &&
                ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D))
            {
                if (!DuplicateSelected(&error))
                    AddConsoleMessage("Duplicate failed: " + error);
            }
            else if (!m_SelectedEntities.empty() && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
            {
                if (!DeleteSelected(&error))
                    AddConsoleMessage("Delete failed: " + error);
            }
        }
        RenderTargetView cameraPreviewImage;
        if (m_ShowCameraPreview && m_ActiveRenderer && GetSelectedCameraEntity())
            (void)m_ViewportRenderer.GetCameraPreviewView(*m_ActiveRenderer, cameraPreviewImage);
        PanelContext context{
            .Owner = this,
            .ActiveScene = m_ActiveScene,
            .ActiveProject = GetActiveProject(),
            .Assets = GetAssetRegistry(),
            .Selection = &m_Selection,
            .SelectedEntities = &m_SelectedEntities,
            .ConsoleMessages = &m_ConsoleMessages,
            .BuildDiagnostics = &m_BuildDiagnostics,
            .ViewportImage = viewportImage,
            .GameImage = gameImage,
            .CameraPreviewImage = cameraPreviewImage,
            .Viewport = &m_ViewportController,
            .ActiveRenderer = m_ActiveRenderer,
            .DeltaSeconds = deltaSeconds
        };
        m_PanelRenderInProgress = true;
        m_ViewportPanel.Render(context);
        if (m_ViewportController.ConsumeGizmoCommit())
            NotifySceneChanged("Transform");
        if (!m_ViewportMaximized)
        {
            if (m_GamePanel)
                m_GamePanel->Render(context);
            for (EditorPanel* panel : m_Panels)
            {
                if (panel == &m_ViewportPanel || !panel->IsOpen())
                    continue;
                panel->Render(context);
            }
            if (m_ProjectSettingsPanel && m_ProjectSettingsPanel->IsOpen())
                m_ProjectSettingsPanel->Render(context);
            m_ObjectCreationWindow.Render(context);
            if (m_CodeEditorPanel)
                m_CodeEditorPanel->Render(context);
        }
        m_PanelRenderInProgress = false;
        SyncActiveBottomToolFromPanels();
        FlushPendingSceneChange();
        PollEditorPanelLifecycle();
        if (m_ProjectHub)
            m_ProjectHub->Render(*this);
        PollProjectHubLifecycle();
    }

    bool Editor::InitializeViewportRenderer(Renderer& renderer, std::string* error)
    {
        if (!m_ViewportRenderer.Initialize(renderer, error))
        {
            m_ActiveRenderer = m_ViewportRenderer.IsInitialized() ? &renderer : nullptr;
            if (error && !error->empty())
                AddConsoleMessage("Viewport renderer initialization failed: " + *error);
            return false;
        }
        m_ActiveRenderer = &renderer;
        return true;
    }

    bool Editor::InitializeViewportRenderer(
        Renderer& renderer,
        const ViewportEnvironmentSettings& settings,
        std::string* error)
    {
        if (!m_ViewportRenderer.Initialize(renderer, settings, error))
        {
            m_ActiveRenderer = m_ViewportRenderer.IsInitialized() ? &renderer : nullptr;
            if (error && !error->empty())
                AddConsoleMessage("Viewport renderer initialization failed: " + *error);
            return false;
        }
        m_ActiveRenderer = &renderer;
        return true;
    }

    void Editor::ShutdownViewportRenderer(Renderer& renderer) noexcept
    {
        StopPlay();
        m_EditRuntime.reset();
        m_AssetsBrowserPanel.ReleaseGraphicsResources(renderer);
        m_InspectorPanel.ReleaseGraphicsResources(renderer);
        m_ViewportController.CancelInteraction();
        m_ViewportRenderer.Shutdown(renderer);
        if (m_ActiveRenderer == &renderer)
            m_ActiveRenderer = nullptr;
    }

    Entity Editor::GetSelectedCameraEntity() const noexcept
    {
        if (!m_ActiveScene || !m_Selection)
            return {};
        const auto& registry = m_ActiveScene->GetRegistry();
        if (!registry.IsAlive(m_Selection) ||
            !registry.Has<CameraComponent>(m_Selection) ||
            !registry.Has<Transform>(m_Selection))
            return {};
        return m_Selection;
    }

    bool Editor::RenderViewport(Renderer& renderer, RenderTargetHandle target, std::string* error)
    {
        std::string localError;
        const float aspectRatio = (m_GameContentSize.Width > 0.0f && m_GameContentSize.Height > 0.0f)
            ? (m_GameContentSize.Width / m_GameContentSize.Height)
            : (16.0f / 9.0f);
        if (!m_ViewportRenderer.Render(
                renderer, target, m_ActiveScene, m_ViewportController, &localError, m_Selection,
                &m_SelectedEntities, m_ShowPhysicsDebug, true, aspectRatio,
                m_ActiveDocument ? &m_ActiveDocument->HiddenEntities : nullptr))
        {
            m_ViewportRenderer.ClearCameraPreview(renderer);
            m_ViewportController.CancelInteraction();
            if (error)
                *error = localError;
            else if (!localError.empty())
                AddConsoleMessage("Viewport render failed: " + localError);
            return false;
        }
        const Entity selectedCamera = GetSelectedCameraEntity();
        if (m_ShowCameraPreview && m_ActiveScene && selectedCamera)
        {
            constexpr int previewWidth = 320;
            const int previewHeight = std::clamp(
                static_cast<int>(std::lround(static_cast<float>(previewWidth) / aspectRatio)),
                120, 360);
            std::string previewError;
            if (!m_ViewportRenderer.RenderCameraPreview(
                    renderer, *m_ActiveScene, selectedCamera, previewWidth, previewHeight, &previewError))
            {
                m_ViewportRenderer.ClearCameraPreview(renderer);
                if (!previewError.empty())
                    AddConsoleMessage("Camera preview render failed: " + previewError);
            }
        }
        else
        {
            m_ViewportRenderer.ClearCameraPreview(renderer);
        }
        if (error)
            error->clear();
        return true;
    }

    GamePanel& Editor::EnsureGamePanel()
    {
        if (!m_GamePanel)
        {
            m_GamePanel = std::make_unique<GamePanel>();
            m_GamePanel->SetPanelDockId(m_GameDockId);
            m_GamePanel->SetOpen(true);
            m_GamePanel->RequestPanelRedock();
        }
        return *m_GamePanel;
    }

    CodeEditorPanel& Editor::GetOrCreateCodeEditorPanel()
    {
        if (!m_CodeEditorPanel)
        {
            m_CodeEditorPanel = std::make_unique<CodeEditorPanel>();
            m_CodeEditorPanel->SetDefaultDockId(m_CodeEditorDockId);
            m_CodeEditorPanel->SetPanelDockId(m_CodeEditorDockId);
            m_CodeEditorPanel->SetOpen(true);
            m_CodeEditorPanel->RequestPanelRedock();
        }
        return *m_CodeEditorPanel;
    }

    bool Editor::OpenSourceFile(const std::filesystem::path& path, std::string* error)
    {
        if (error)
            error->clear();
        if (!CodeEditorPanel::IsSupportedDocumentPath(path))
        {
            if (error)
                *error = "Only C/C++ source files or .txt text files can be opened in the editor.";
            return false;
        }
        const bool created = !m_CodeEditorPanel;
        if (!GetOrCreateCodeEditorPanel().OpenSource(path, error))
        {
            if (created)
                m_CodeEditorPanel.reset();
            return false;
        }
        return true;
    }

    bool Editor::OpenSourceAtLocation(
        const std::filesystem::path& path,
        int line,
        int column,
        std::string* error)
    {
        if (error)
            error->clear();
        if (!CodeEditorPanel::IsSupportedDocumentPath(path))
        {
            if (error)
                *error = "Only C/C++ source files or .txt text files can be opened in the editor.";
            return false;
        }
        const bool created = !m_CodeEditorPanel;
        if (!GetOrCreateCodeEditorPanel().OpenAtLocation(path, line, column, error))
        {
            if (created)
                m_CodeEditorPanel.reset();
            return false;
        }
        return true;
    }

    void Editor::PollEditorPanelLifecycle() noexcept
    {
        if (m_PanelRenderInProgress) return;
        if (m_GamePanel && !m_GamePanel->IsOpen() && m_PlayState == PlayState::Editing)
            m_GamePanel.reset();
        if (m_CodeEditorPanel && !m_CodeEditorPanel->IsOpen() &&
            m_CodeEditorPanel->GetOpenDocumentCount() == 0)
        {
            m_CodeEditorPanel.reset();
        }
        if (m_ProjectSettingsPanel && !m_ProjectSettingsPanel->IsOpen())
            m_ProjectSettingsPanel.reset();
    }

    EditorPanel* Editor::FindPanel(std::string_view panelName) noexcept
    {
        if (m_GamePanel && panelName == m_GamePanel->GetName())
            return m_GamePanel.get();
        if (m_CodeEditorPanel && panelName == m_CodeEditorPanel->GetName())
            return m_CodeEditorPanel.get();
        if (m_ProjectSettingsPanel && panelName == m_ProjectSettingsPanel->GetName())
            return m_ProjectSettingsPanel.get();
        for (EditorPanel* panel : m_Panels)
        {
            if (panelName == panel->GetName())
                return panel;
        }
        return nullptr;
    }

    const EditorPanel* Editor::FindPanel(std::string_view panelName) const noexcept
    {
        if (m_GamePanel && panelName == m_GamePanel->GetName())
            return m_GamePanel.get();
        if (m_CodeEditorPanel && panelName == m_CodeEditorPanel->GetName())
            return m_CodeEditorPanel.get();
        if (m_ProjectSettingsPanel && panelName == m_ProjectSettingsPanel->GetName())
            return m_ProjectSettingsPanel.get();
        for (const EditorPanel* panel : m_Panels)
        {
            if (panelName == panel->GetName())
                return panel;
        }
        return nullptr;
    }

    bool Editor::SetPanelVisible(std::string_view panelName, bool visible) noexcept
    {
        for (EditorPanel* panel : m_Panels)
        {
            if (panelName == panel->GetName())
            {
                const bool wasOpen = panel->IsOpen();
                panel->SetOpen(visible);
                if (visible && !wasOpen)
                    panel->RequestPanelRedock();
                return true;
            }
        }
        if (panelName == "Game")
        {
            if (!m_GamePanel)
            {
                if (!visible)
                    return true;
                (void)EnsureGamePanel();
                return true;
            }
            const bool wasOpen = m_GamePanel->IsOpen();
            m_GamePanel->SetOpen(visible);
            if (visible && !wasOpen)
                m_GamePanel->RequestPanelRedock();
            return true;
        }
        if (panelName == "C++ Editor")
        {
            if (!m_CodeEditorPanel)
            {
                if (!visible)
                    return true;
                (void)GetOrCreateCodeEditorPanel();
                return true;
            }
            const bool wasOpen = m_CodeEditorPanel->IsOpen();
            m_CodeEditorPanel->SetOpen(visible);
            if (visible && !wasOpen)
                m_CodeEditorPanel->RequestPanelRedock();
            if (!visible)
                PollEditorPanelLifecycle();
            return true;
        }
        if (panelName == "Project Settings")
        {
            if (visible) OpenProjectSettingsPanel();
            else if (m_ProjectSettingsPanel) m_ProjectSettingsPanel->SetOpen(false);
            return true;
        }
        return false;
    }

    bool Editor::IsPanelVisible(std::string_view panelName) const noexcept
    {
        const EditorPanel* panel = FindPanel(panelName);
        return panel && panel->IsOpen();
    }

    void Editor::OpenActionMapPanel(bool createNew) noexcept
    {
        const bool wasOpen = m_ActionMapPanel.IsOpen();
        m_ActionMapPanel.SetOpen(true);
        if (!wasOpen)
            m_ActionMapPanel.RequestPanelRedock();
        if (createNew)
            m_ActionMapPanel.RequestNewActionMap();
    }

    void Editor::OpenActionMapAsset(const AssetId& actionMapAsset) noexcept
    {
        OpenActionMapPanel(false);
        if (const AssetRegistry* registry = GetAssetRegistry())
            m_ActionMapPanel.OpenAsset(*registry, actionMapAsset);
    }

    void Editor::SetWorkspaceMode(EditorWorkspaceMode mode) noexcept
    {
        m_WorkspaceMode = mode;
        switch (mode)
        {
            case EditorWorkspaceMode::Mode2D:
                m_ViewportMaximized = false;
                m_ViewportController.GetCamera().SetProjectionMode(ProjectionType::Orthographic);
                break;
            case EditorWorkspaceMode::Mode3D:
                m_ViewportMaximized = false;
                m_ViewportController.GetCamera().SetProjectionMode(ProjectionType::Perspective);
                break;
            case EditorWorkspaceMode::Script:
                m_ViewportMaximized = false;
                (void)GetOrCreateCodeEditorPanel();
                break;
            case EditorWorkspaceMode::WorldSpace:
                m_ViewportMaximized = false;
                m_ViewportController.GetCamera().SetProjectionMode(ProjectionType::Perspective);
                m_ViewportController.SetGizmoSpace(GizmoSpace::World);
                break;
        }
    }

    EditorPanel* Editor::FindBottomToolPanel(BottomToolTab tab) noexcept
    {
        switch (tab)
        {
            case BottomToolTab::Cinematic: return &m_CinematicsPanel;
            case BottomToolTab::Animator: return &m_AnimatorPanel;
            case BottomToolTab::Audio: return &m_AudioMixerPanel;
            case BottomToolTab::Particles: return &m_ParticlePreviewPanel;
            case BottomToolTab::None: return nullptr;
        }
        return nullptr;
    }

    void Editor::SetActiveBottomTool(BottomToolTab tab) noexcept
    {
        // Close all other bottom tool panels so switching tabs reuses the single
        // bottom-right workspace without stacking or duplicating panels.
        constexpr std::array<BottomToolTab, 4> allTabs{
            BottomToolTab::Cinematic,
            BottomToolTab::Animator,
            BottomToolTab::Audio,
            BottomToolTab::Particles
        };
        for (const BottomToolTab candidate : allTabs)
        {
            if (EditorPanel* panel = FindBottomToolPanel(candidate))
            {
                if (candidate != tab)
                    panel->SetOpen(false);
            }
        }
        m_ActiveBottomTool = tab;
        if (EditorPanel* active = FindBottomToolPanel(tab))
        {
            if (m_BottomToolDockId != 0)
                active->SetPanelDockId(m_BottomToolDockId);
            active->SetOpen(true);
            active->RequestPanelRedock();
        }
    }

    void Editor::ToggleBottomTool(BottomToolTab tab) noexcept
    {
        if (tab == BottomToolTab::None || m_ActiveBottomTool == tab)
            SetActiveBottomTool(BottomToolTab::None);
        else
            SetActiveBottomTool(tab);
    }

    void Editor::SyncActiveBottomToolFromPanels() noexcept
    {
        if (m_ActiveBottomTool == BottomToolTab::None)
            return;
        if (EditorPanel* active = FindBottomToolPanel(m_ActiveBottomTool); !active || !active->IsOpen())
            m_ActiveBottomTool = BottomToolTab::None;
    }

    void Editor::ResetLayout() noexcept
    {
        m_ResetLayoutRequested = true;
        m_ViewportMaximized = false;
        // Restore the resting workspace matching Agent/NewEditor.webp:
        // Viewport, Hierarchy, Inspector, Asset Browser, and Console.
        // Opt-in and on-demand panels keep their state; bottom tools close cleanly.
        const auto restore = [](EditorPanel& panel) {
            if (!panel.IsOpen())
                panel.RequestPanelRedock();
            panel.SetOpen(true);
        };
        restore(m_ViewportPanel);
        restore(m_SceneHierarchyPanel);
        restore(m_InspectorPanel);
        restore(m_AssetsBrowserPanel);
        restore(m_ConsolePanel);
        SetActiveBottomTool(BottomToolTab::None);
    }

    void Editor::BuildDockLayout(bool reset)
    {
        const ImGuiID dockspaceId = ImGui::GetID(DockspaceName);
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        if (!reset && ImGui::DockBuilderGetNode(dockspaceId))
            return;

        ImGui::DockBuilderRemoveNode(dockspaceId);
        ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodePos(dockspaceId, viewport->Pos);
        ImGui::DockBuilderSetNodeSize(dockspaceId, viewport->Size);

        // Exact proportions matching Agent/NewEditor.webp:
        // Right column (~23%): Hierarchy (upper ~54%) over Inspector (lower ~46%).
        // Left column (~77%): Viewport (upper ~67%) over bottom row (~33%).
        // Bottom row: Asset Browser/Console (left ~49%), active bottom editor (right ~51%)
        // which collapses automatically when no bottom editor tab is selected.
        ImGuiID right = 0;
        ImGuiID left = 0;
        ImGui::DockBuilderSplitNode(dockspaceId, ImGuiDir_Right, 0.23f, &right, &left);

        ImGuiID rightBottom = 0;
        ImGuiID rightTop = 0;
        ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.46f, &rightBottom, &rightTop);

        ImGuiID leftBottom = 0;
        ImGuiID leftTop = 0;
        ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.33f, &leftBottom, &leftTop);

        ImGuiID bottomRight = 0;
        ImGuiID bottomLeft = 0;
        ImGui::DockBuilderSplitNode(leftBottom, ImGuiDir_Right, 0.51f, &bottomRight, &bottomLeft);

        ImGui::DockBuilderDockWindow("Hierarchy", rightTop);
        ImGui::DockBuilderDockWindow("Asset Tree", rightTop);
        ImGui::DockBuilderDockWindow("Inspector", rightBottom);
        ImGui::DockBuilderDockWindow("Project Settings", rightBottom);
        ImGui::DockBuilderDockWindow("Action Map", rightBottom);
        ImGui::DockBuilderDockWindow("Production", rightBottom);
        // Contextual authoring panels live with Inspector rather than as permanent bottom tabs.
        ImGui::DockBuilderDockWindow("Material", rightBottom);
        ImGui::DockBuilderDockWindow("Terrain", rightBottom);
        ImGui::DockBuilderDockWindow("UI", rightBottom);

        ImGui::DockBuilderDockWindow("Viewport", leftTop);
        ImGui::DockBuilderDockWindow("Game", leftTop);
        ImGui::DockBuilderDockWindow("C++ Editor", leftTop);

        ImGui::DockBuilderDockWindow("Asset Browser", bottomLeft);
        ImGui::DockBuilderDockWindow("Console", bottomLeft);

        ImGui::DockBuilderDockWindow("Cinematics", bottomRight);
        ImGui::DockBuilderDockWindow("Animator", bottomRight);
        ImGui::DockBuilderDockWindow("Audio", bottomRight);
        ImGui::DockBuilderDockWindow("Particle System", bottomRight);
        ImGui::DockBuilderDockWindow("Navigation", bottomRight);

        // Ensure Asset Browser is the default active tab beside Console.
        if (ImGuiWindowSettings* s = ImGui::FindWindowSettingsByID(ImHashStr("Asset Browser")))
            s->DockOrder = 0;
        if (ImGuiWindowSettings* s = ImGui::FindWindowSettingsByID(ImHashStr("Console")))
            s->DockOrder = 1;

        m_CodeEditorDockId = static_cast<unsigned int>(leftTop);
        m_GameDockId = static_cast<unsigned int>(leftTop);
        m_BottomLeftDockId = static_cast<unsigned int>(bottomLeft);
        m_BottomToolDockId = static_cast<unsigned int>(bottomRight);
        m_ViewportPanel.SetPanelDockId(m_GameDockId);
        m_SceneHierarchyPanel.SetPanelDockId(static_cast<unsigned int>(rightTop));
        m_AssetTreePanel.SetPanelDockId(static_cast<unsigned int>(rightTop));
        m_InspectorPanel.SetPanelDockId(static_cast<unsigned int>(rightBottom));
        m_ProjectSettingsDockId = static_cast<unsigned int>(rightBottom);
        if (m_ProjectSettingsPanel)
            m_ProjectSettingsPanel->SetPanelDockId(m_ProjectSettingsDockId);
        m_ActionMapPanel.SetPanelDockId(static_cast<unsigned int>(rightBottom));
        m_ProductionPanel.SetPanelDockId(static_cast<unsigned int>(rightBottom));
        m_MaterialEditorPanel.SetPanelDockId(static_cast<unsigned int>(rightBottom));
        m_TerrainPanel.SetPanelDockId(static_cast<unsigned int>(rightBottom));
        m_UIEditorPanel.SetPanelDockId(static_cast<unsigned int>(rightBottom));
        m_AssetsBrowserPanel.SetPanelDockId(m_BottomLeftDockId);
        m_ConsolePanel.SetPanelDockId(m_BottomLeftDockId);
        m_AnimatorPanel.SetPanelDockId(m_BottomToolDockId);
        m_ParticlePreviewPanel.SetPanelDockId(m_BottomToolDockId);
        m_AudioMixerPanel.SetPanelDockId(m_BottomToolDockId);
        m_CinematicsPanel.SetPanelDockId(m_BottomToolDockId);
        m_NavigationPanel.SetPanelDockId(m_BottomToolDockId);
        if (m_GamePanel)
            m_GamePanel->SetPanelDockId(m_GameDockId);
        if (m_CodeEditorPanel)
        {
            m_CodeEditorPanel->SetDefaultDockId(m_CodeEditorDockId);
            m_CodeEditorPanel->SetPanelDockId(m_CodeEditorDockId);
            if (reset)
                m_CodeEditorPanel->QueueDocumentRedock();
        }
        ImGui::DockBuilderFinish(dockspaceId);
    }

    void Editor::RenderMainToolbar()
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ColorFromHex(EditorColors::PanelBackground));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, 0.0f));
        ImGui::BeginChild("##main_toolbar", ImVec2(0.0f, EditorMetrics::ToolbarHeight), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 barMin = ImGui::GetWindowPos();
        const ImVec2 barMax(barMin.x + ImGui::GetWindowSize().x, barMin.y + ImGui::GetWindowSize().y);
        dl->AddLine(ImVec2(barMin.x, barMax.y - 1.0f), ImVec2(barMax.x, barMax.y - 1.0f),
            ColorU32FromHex(EditorColors::Border));

        const float yPad = (EditorMetrics::ToolbarHeight - 28.0f) * 0.5f;
        ImGui::SetCursorPos(ImVec2(8.0f, yPad));

        auto drawSep = [&]() {
            ImGui::SameLine(0.0f, 5.0f);
            const ImVec2 sp = ImGui::GetCursorScreenPos();
            dl->AddLine(ImVec2(sp.x, barMin.y + 7.0f), ImVec2(sp.x, barMax.y - 7.0f),
                ColorU32FromHex(EditorColors::BorderStrong));
            ImGui::Dummy(ImVec2(1.0f, 28.0f));
            ImGui::SameLine(0.0f, 5.0f);
        };

        const auto tool = m_ViewportController.GetGizmoTool();
        // Select / Rotate / Scale group (Select maps to Translate tool with arrow highlight).
        if (IconLabelButton("##tb_select", UiIcon::Cursor, nullptr,
                tool == GizmoTool::Translate, false, true, 28.0f, "Select / Move (W)"))
            m_ViewportController.SetGizmoTool(GizmoTool::Translate);
        ImGui::SameLine(0.0f, 2.0f);
        if (IconLabelButton("##tb_rotate", UiIcon::Rotate, nullptr,
                tool == GizmoTool::Rotate, false, false, 28.0f, "Rotate (E)"))
            m_ViewportController.SetGizmoTool(GizmoTool::Rotate);
        ImGui::SameLine(0.0f, 2.0f);
        if (IconLabelButton("##tb_scale", UiIcon::Scale, nullptr,
                tool == GizmoTool::Scale, false, false, 28.0f, "Scale (R)"))
            m_ViewportController.SetGizmoTool(GizmoTool::Scale);

        drawSep();

        const bool isWorld = m_ViewportController.GetGizmoSpace() == GizmoSpace::World;
        if (IconLabelButton("##tb_pivot", UiIcon::Pivot, "Pivot",
                !isWorld, false, false, 28.0f,
                isWorld ? "Gizmo Space: World (X to toggle)" : "Gizmo Space: Local (X to toggle)"))
            m_ViewportController.SetGizmoSpace(isWorld ? GizmoSpace::Local : GizmoSpace::World);

        drawSep();

        TransformSnapSettings snap = m_ViewportController.GetSnapSettings();
        if (IconLabelButton("##tb_snap", UiIcon::Snap, "Snap",
                snap.Enabled, false, false, 28.0f, "Toggle Transform Snapping"))
        {
            snap.Enabled = !snap.Enabled;
            m_ViewportController.SetSnapSettings(snap);
        }
        ImGui::SameLine(0.0f, 3.0f);
        const bool gridVisible = IsViewportGridVisible();
        if (IconLabelButton("##tb_grid", UiIcon::Grid, "Grid",
                gridVisible, false, false, 28.0f, "Toggle Viewport Grid"))
            SetViewportGridVisible(!gridVisible);

        drawSep();

        if (IconLabelButton("##tb_cam", UiIcon::Camera, nullptr,
                m_ShowCameraPreview, false, false, 28.0f, "Toggle Camera Preview"))
            m_ShowCameraPreview = !m_ShowCameraPreview;
        ImGui::SameLine(0.0f, 3.0f);
        if (IconLabelButton("##tb_prim", UiIcon::Cube, "3D Primitive",
                false, true, false, 28.0f, "Create 3D Primitive"))
            ImGui::OpenPopup("##tb_prim_popup");
        if (ImGui::BeginPopup("##tb_prim_popup"))
        {
            const bool canCreate = m_PlayState == PlayState::Editing && m_ActiveScene;
            for (const PrimitiveType type : PrimitiveTypes)
            {
                const std::string name(GetPrimitiveDisplayName(type));
                if (ImGui::MenuItem(name.c_str(), nullptr, false, canCreate))
                {
                    std::string error;
                    if (!CreatePrimitive(type, &error))
                        AddConsoleMessage("Create primitive failed: " + error);
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Empty Entity", nullptr, false, canCreate))
            {
                std::string error;
                if (!CreateEmptyEntity(&error))
                    AddConsoleMessage("Create entity failed: " + error);
            }
            if (ImGui::MenuItem("Camera3D", nullptr, false, canCreate))
            {
                std::string error;
                if (!CreateCamera3D(&error))
                    AddConsoleMessage("Create camera failed: " + error);
            }
            ImGui::EndPopup();
        }

        drawSep();

        if (IconLabelButton("##tb_engine", UiIcon::Inspector, "Engine",
                false, false, false, 28.0f, "Engine Options"))
            ImGui::OpenPopup("##tb_engine_popup");
        if (ImGui::BeginPopup("##tb_engine_popup"))
        {
            if (ImGui::MenuItem("Physics Debug", nullptr, m_ShowPhysicsDebug))
                m_ShowPhysicsDebug = !m_ShowPhysicsDebug;
            if (ImGui::MenuItem("Camera Preview", nullptr, m_ShowCameraPreview))
                m_ShowCameraPreview = !m_ShowCameraPreview;
            ImGui::Separator();
            if (ImGui::MenuItem("Action Map"))
                OpenActionMapPanel(false);
            if (ImGui::MenuItem("C++ Editor"))
                (void)GetOrCreateCodeEditorPanel();
            ImGui::EndPopup();
        }

        drawSep();

        if (IconLabelButton("##tb_gizmo", UiIcon::Gizmo, "Gizmo",
                m_ShowPhysicsDebug, false, false, 28.0f, "Gizmo & Debug Visualization"))
            ImGui::OpenPopup("##tb_gizmo_popup");
        if (ImGui::BeginPopup("##tb_gizmo_popup"))
        {
            if (ImGui::MenuItem("Translate (W)", nullptr, tool == GizmoTool::Translate))
                m_ViewportController.SetGizmoTool(GizmoTool::Translate);
            if (ImGui::MenuItem("Rotate (E)", nullptr, tool == GizmoTool::Rotate))
                m_ViewportController.SetGizmoTool(GizmoTool::Rotate);
            if (ImGui::MenuItem("Scale (R)", nullptr, tool == GizmoTool::Scale))
                m_ViewportController.SetGizmoTool(GizmoTool::Scale);
            ImGui::Separator();
            if (ImGui::MenuItem("World Space", nullptr, isWorld))
                m_ViewportController.SetGizmoSpace(GizmoSpace::World);
            if (ImGui::MenuItem("Local Space", nullptr, !isWorld))
                m_ViewportController.SetGizmoSpace(GizmoSpace::Local);
            ImGui::Separator();
            if (ImGui::MenuItem("Physics Debug", nullptr, m_ShowPhysicsDebug))
                m_ShowPhysicsDebug = !m_ShowPhysicsDebug;
            ImGui::EndPopup();
        }

        ImGui::SameLine(0.0f, 3.0f);
        if (IconLabelButton("##tb_settings", UiIcon::Settings, nullptr,
                false, false, false, 28.0f, "Project Settings"))
        {
            if (HasActiveProject())
                OpenProjectSettingsPanel();
            else
                AddConsoleMessage("Open a project to edit Project Settings.");
        }

        // Right-aligned action cluster matching Agent/NewEditor.webp:
        // Play | Stop | Save | Export | Production v
        const float rightClusterWidth = 358.0f;
        const float availRight = ImGui::GetContentRegionAvail().x;
        if (availRight > rightClusterWidth)
            ImGui::SameLine(ImGui::GetCursorPosX() + availRight - rightClusterWidth);
        else
            ImGui::SameLine(0.0f, 12.0f);

        const bool isPlaying = m_PlayState == PlayState::Playing;
        const bool isPaused = m_PlayState == PlayState::Paused;
        const bool canPlay = !isPlaying && m_ActiveRenderer && GetAssetRegistry();
        if (isPlaying)
        {
            if (IconLabelButton("##tb_pause", UiIcon::Pause, "Pause",
                    true, false, false, 28.0f, "Pause Play Mode"))
                PausePlay();
        }
        else
        {
            ImGui::BeginDisabled(!canPlay);
            if (IconLabelButton("##tb_play", UiIcon::Play, isPaused ? "Resume" : "Play",
                    isPaused, false, false, 28.0f, "Play Scene"))
            {
                std::string error;
                if (!StartPlay(&error)) AddConsoleMessage("Play failed: " + error);
            }
            ImGui::EndDisabled();
        }
        ImGui::SameLine(0.0f, 3.0f);
        const bool canStop = isPlaying || isPaused;
        ImGui::BeginDisabled(!canStop);
        if (IconLabelButton("##tb_stop", UiIcon::Stop, "Stop",
                canStop, false, false, 28.0f, "Stop Play Mode",
                canStop ? ColorU32FromHex(EditorColors::Error) : 0))
            StopPlay();
        ImGui::EndDisabled();

        drawSep();

        const bool canSave = m_PlayState == PlayState::Editing && HasActiveProject();
        ImGui::BeginDisabled(!canSave);
        if (IconLabelButton("##tb_save", UiIcon::Save, "Save",
                false, false, false, 28.0f, "Save Scene (Ctrl+S)"))
        {
            if (m_SceneFile.empty())
                RequestSaveSceneDialog();
            else
            {
                std::string error;
                if (!SaveScene(&error)) AddConsoleMessage("Save scene failed: " + error);
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, 3.0f);
        if (IconLabelButton("##tb_export", UiIcon::Export, "Export",
                false, false, false, 28.0f, "Export Project"))
            (void)SetPanelVisible("Production", true);
        ImGui::SameLine(0.0f, 4.0f);
        if (IconLabelButton("##tb_production", UiIcon::Production, "Production",
                IsPanelVisible("Production"), true, false, 28.0f, "Build, Run & Export",
                ColorU32FromHex(EditorColors::AccentOrange)))
            ImGui::OpenPopup("##tb_production_popup");
        if (ImGui::BeginPopup("##tb_production_popup"))
        {
            const bool hasProject = !GetProjectRoot().empty();
            if (ImGui::MenuItem("Open Production Panel"))
                (void)SetPanelVisible("Production", true);
            ImGui::Separator();
            if (ImGui::MenuItem(m_BuildInProgress ? "Building Project..." : "Build Project",
                    nullptr, false, hasProject && !m_BuildInProgress))
                TriggerProjectBuild();
            if (ImGui::MenuItem("Play Built Project", nullptr, false,
                    HasActiveProject() && !m_BuildInProgress))
            {
                std::string error;
                if (!PlayProject(&error)) AddConsoleMessage("Play failed: " + error);
            }
            if (ImGui::MenuItem("Stop Game Process", nullptr, false, m_GameProcess.HasProcess()))
                StopProject();
            ImGui::EndPopup();
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void Editor::RenderBottomTabBar()
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ColorFromHex(EditorColors::BackgroundBase));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 0.0f));
        ImGui::BeginChild("##bottom_tool_tab_bar", ImVec2(0.0f, EditorMetrics::BottomTabBarHeight), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 barMin = ImGui::GetWindowPos();
        const ImVec2 barMax(barMin.x + ImGui::GetWindowSize().x, barMin.y + ImGui::GetWindowSize().y);
        dl->AddLine(barMin, ImVec2(barMax.x, barMin.y), ColorU32FromHex(EditorColors::Border));
        dl->AddLine(ImVec2(barMin.x, barMax.y - 1.0f), ImVec2(barMax.x, barMax.y - 1.0f),
            ColorU32FromHex(EditorColors::Border));

        ImGui::SetCursorPos(ImVec2(6.0f, 2.0f));
        struct BottomTabSpec
        {
            BottomToolTab Tab;
            UiIcon Icon;
            const char* Label;
            const char* Id;
            const char* Tooltip;
        };
        constexpr std::array<BottomTabSpec, 4> specs{{
            {BottomToolTab::Cinematic, UiIcon::Cinematics, "Cinematic", "##bt_cinematic", "Toggle Cinematic Timeline"},
            {BottomToolTab::Animator, UiIcon::Animator, "Animator", "##bt_animator", "Toggle Animator Workspace"},
            {BottomToolTab::Audio, UiIcon::Audio, "Audio", "##bt_audio", "Toggle Audio Mixer Workspace"},
            {BottomToolTab::Particles, UiIcon::Particles, "Particles", "##bt_particles", "Toggle Particles Workspace"}
        }};

        for (std::size_t i = 0; i < specs.size(); ++i)
        {
            if (i > 0)
                ImGui::SameLine(0.0f, 4.0f);
            const bool active = m_ActiveBottomTool == specs[i].Tab;
            if (IconLabelButton(specs[i].Id, specs[i].Icon, specs[i].Label,
                    active, false, false, 26.0f, specs[i].Tooltip))
            {
                ToggleBottomTool(specs[i].Tab);
            }
            if (active)
            {
                const ImVec2 a = ImGui::GetItemRectMin();
                const ImVec2 b = ImGui::GetItemRectMax();
                dl->AddLine(ImVec2(a.x + 2.0f, b.y), ImVec2(b.x - 2.0f, b.y),
                    ColorU32FromHex(EditorColors::AccentOrange), 2.0f);
            }
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void Editor::RenderStatusBar()
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ColorFromHex(EditorColors::BackgroundBase));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 0.0f));
        ImGui::BeginChild("##status_bar", ImVec2(0.0f, EditorMetrics::StatusBarHeight), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

        const float midY = ImGui::GetWindowPos().y + EditorMetrics::StatusBarHeight * 0.5f;
        const std::string version(GetEngineVersionString());

        float fps = ImGui::GetIO().Framerate;
        if (fps <= 0.0f && m_LastDeltaSeconds > 1e-6f)
            fps = 1.0f / m_LastDeltaSeconds;
        const int fpsRounded = fps > 0.0f ? static_cast<int>(std::lround(fps)) : 0;

        const char* backend = (m_ActiveRenderer && m_ActiveRenderer->IsReady())
            ? "OpenGL 3.3"
            : "No Renderer";

        std::string leftText = "MOFAI ENGINE v" + version;
        if (HasActiveProject() && GetActiveProject())
            leftText += "  |  " + GetActiveProject()->GetSettings().Name;

        std::string rightText = std::to_string(fpsRounded) + " FPS  |  " + backend + "  |  v" + version;

        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 leftSize = ImGui::CalcTextSize(leftText.c_str());
        dl->AddText(ImVec2(ImGui::GetWindowPos().x + 10.0f, midY - leftSize.y * 0.5f),
            ColorU32FromHex(EditorColors::TextMuted), leftText.c_str());

        const ImVec2 rightSize = ImGui::CalcTextSize(rightText.c_str());
        const float rightX = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - rightSize.x - 10.0f;
        if (rightX > ImGui::GetWindowPos().x + leftSize.x + 28.0f)
        {
            dl->AddText(ImVec2(rightX, midY - rightSize.y * 0.5f),
                ColorU32FromHex(EditorColors::TextSecondary), rightText.c_str());
        }

        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }

    void Editor::RenderAboutDialog()
    {
        if (m_AboutDialogRequested)
        {
            ImGui::OpenPopup("About Mofai Engine##EditorAbout");
            m_AboutDialogRequested = false;
        }
        if (ImGui::BeginPopupModal("About Mofai Engine##EditorAbout", nullptr,
                ImGuiWindowFlags_AlwaysAutoResize))
        {
            DrawInlineIcon(UiIcon::LogoM, 24.0f, ColorU32FromHex(EditorColors::AccentOrange));
            ImGui::SameLine(0.0f, 8.0f);
            ImGui::TextColored(ColorFromHex(EditorColors::TextPrimary),
                "MOFAI ENGINE v%.*s",
                static_cast<int>(GetEngineVersionString().size()),
                GetEngineVersionString().data());
            ImGui::Separator();
            ImGui::TextUnformatted("Native modular C++20 game engine and editor.");
            ImGui::Text("Renderer backend: %s",
                (m_ActiveRenderer && m_ActiveRenderer->IsReady()) ? "OpenGL 3.3" : "Not initialized");
            ImGui::Spacing();
            if (ImGui::Button("Close", ImVec2(90.0f, 0.0f)))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }

    void Editor::RenderDockspace()
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->Pos);
        ImGui::SetNextWindowSize(viewport->Size);
        ImGui::SetNextWindowViewport(viewport->ID);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus |
            ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground;
        ImGui::Begin("Mofai Editor Dockspace", nullptr, flags);
        ImGui::PopStyleVar(3);

        // Row 1: Application Menu Bar + Workspace Mode Selector matching Agent/NewEditor.webp.
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, 6.0f));
        if (ImGui::BeginMenuBar())
        {
            ImGui::Dummy(ImVec2(4.0f, 0.0f));
            DrawInlineIcon(UiIcon::LogoM, 18.0f, ColorU32FromHex(EditorColors::AccentOrange));
            ImGui::SameLine(0.0f, 6.0f);
            ImGui::TextColored(ColorFromHex(EditorColors::TextPrimary), "MOFAI ENGINE");
            ImGui::SameLine(0.0f, 16.0f);

            // Menu order matches NewTask.md Section 4: Scene Project Edit View Build Tools Help.
            if (ImGui::BeginMenu("Scene"))
            {
                if (ImGui::MenuItem("New Scene"))
                {
                    std::string error;
                    if (!NewScene(&error)) AddConsoleMessage("New scene failed: " + error);
                }
                if (ImGui::MenuItem("Open Scene..."))
                    RequestSceneFileDialog(false);
                if (ImGui::MenuItem("Import Scene..."))
                    RequestSceneFileDialog(true);
                ImGui::Separator();
                if (ImGui::MenuItem("Save Scene", "Ctrl+S", false,
                        m_PlayState == PlayState::Editing && HasActiveProject()))
                {
                    if (m_SceneFile.empty())
                        RequestSaveSceneDialog();
                    else
                    {
                        std::string error;
                        if (!SaveScene(&error)) AddConsoleMessage("Save scene failed: " + error);
                    }
                }
                if (ImGui::MenuItem("Save Scene As...", "Ctrl+Shift+S", false,
                        m_PlayState == PlayState::Editing && HasActiveProject()))
                    RequestSaveSceneDialog();
                ImGui::Separator();
                if (ImGui::MenuItem("Create Entity...", nullptr, false,
                        m_PlayState == PlayState::Editing && m_ActiveScene))
                    m_ObjectCreationWindow.Open();
                if (ImGui::MenuItem("Create Empty Entity", nullptr, false,
                        m_PlayState == PlayState::Editing && m_ActiveScene))
                {
                    std::string error;
                    if (!CreateEmptyEntity(&error))
                        AddConsoleMessage("Create entity failed: " + error);
                }
                if (ImGui::MenuItem("Duplicate Selected", "Ctrl+D", false,
                        m_PlayState == PlayState::Editing && m_ActiveScene && !m_SelectedEntities.empty()))
                {
                    std::string error;
                    if (!DuplicateSelected(&error)) AddConsoleMessage("Duplicate failed: " + error);
                }
                if (ImGui::MenuItem("Delete Selected", "Delete", false,
                        m_PlayState == PlayState::Editing && m_ActiveScene && !m_SelectedEntities.empty()))
                {
                    std::string error;
                    if (!DeleteSelected(&error)) AddConsoleMessage("Delete failed: " + error);
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Project"))
            {
                if (ImGui::MenuItem("New Project..."))
                {
                    ProjectHub& hub = GetOrCreateProjectHub();
                    hub.ShowCreateTab();
                    hub.SetVisible(true);
                }
                if (ImGui::MenuItem("Open Project..."))
                {
                    ProjectHub& hub = GetOrCreateProjectHub();
                    hub.ShowOpenTab();
                    hub.SetVisible(true);
                }
                if (ImGui::MenuItem("Import Folder..."))
                {
                    ProjectHub& hub = GetOrCreateProjectHub();
                    hub.ShowImportTab();
                    hub.SetVisible(true);
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Settings", nullptr, false, HasActiveProject()))
                    OpenProjectSettingsPanel();
                ImGui::Separator();
                if (ImGui::MenuItem("Action Map"))
                    OpenActionMapPanel(false);
                if (ImGui::MenuItem("New Action Map..."))
                    OpenActionMapPanel(true);
                if (ImGui::MenuItem("Switch Project..."))
                    ShowProjectHub(true);
                if (ImGui::MenuItem("Close Project", nullptr, false,
                        HasActiveProject() || IsTransientProjectRoot()))
                    CloseProject();
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Edit"))
            {
                const bool editing = m_PlayState == PlayState::Editing && m_ActiveScene;
                if (ImGui::MenuItem(CanUndo() ? ("Undo " + GetUndoLabel()).c_str() : "Undo", "Ctrl+Z",
                        false, editing && CanUndo()))
                {
                    std::string error;
                    if (!Undo(&error)) AddConsoleMessage("Undo failed: " + error);
                }
                if (ImGui::MenuItem(CanRedo() ? ("Redo " + GetRedoLabel()).c_str() : "Redo", "Ctrl+Y",
                        false, editing && CanRedo()))
                {
                    std::string error;
                    if (!Redo(&error)) AddConsoleMessage("Redo failed: " + error);
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Copy", "Ctrl+C", false, editing && !m_SelectedEntities.empty()))
                {
                    std::string error;
                    if (!CopySelectedEntities(&error) && !error.empty())
                        AddConsoleMessage("Copy failed: " + error);
                }
                if (ImGui::MenuItem("Paste", "Ctrl+V", false, editing && HasClipboardEntities()))
                {
                    std::string error;
                    if (!PasteEntities({}, &error) && !error.empty())
                        AddConsoleMessage("Paste failed: " + error);
                }
                if (ImGui::MenuItem("Duplicate Selected", "Ctrl+D", false,
                        editing && !m_SelectedEntities.empty()))
                {
                    std::string error;
                    if (!DuplicateSelected(&error)) AddConsoleMessage("Duplicate failed: " + error);
                }
                if (ImGui::MenuItem("Delete Selected", "Delete", false,
                        editing && !m_SelectedEntities.empty()))
                {
                    std::string error;
                    if (!DeleteSelected(&error)) AddConsoleMessage("Delete failed: " + error);
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("View"))
            {
                if (ImGui::MenuItem("Reset Layout"))
                    ResetLayout();
                if (ImGui::MenuItem("Maximize Viewport", nullptr, m_ViewportMaximized))
                    ToggleViewportMaximize();
                ImGui::Separator();
                for (EditorPanel* panel : m_Panels)
                {
                    bool open = panel->IsOpen();
                    if (ImGui::MenuItem(panel->GetName(), nullptr, open))
                        (void)SetPanelVisible(panel->GetName(), !open);
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Physics Debug", nullptr, m_ShowPhysicsDebug))
                    m_ShowPhysicsDebug = !m_ShowPhysicsDebug;
                if (ImGui::MenuItem("Camera Preview", nullptr, m_ShowCameraPreview))
                    m_ShowCameraPreview = !m_ShowCameraPreview;
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Build"))
            {
                const std::filesystem::path projectRoot = GetProjectRoot();
                const char* buildLabel = m_BuildInProgress ? "Building Project..." : "Build Current Project";
                if (ImGui::MenuItem(buildLabel, nullptr, false, !projectRoot.empty() && !m_BuildInProgress))
                    TriggerProjectBuild();
                if (ImGui::MenuItem("Play Built Project", nullptr, false,
                        HasActiveProject() && !m_BuildInProgress))
                {
                    std::string error;
                    if (!PlayProject(&error))
                        AddConsoleMessage("Play failed: " + error);
                }
                if (ImGui::MenuItem("Stop Game Process", nullptr, false, m_GameProcess.HasProcess()))
                    StopProject();
                if (ImGui::MenuItem("Generate Reflection Metadata", nullptr, false,
                        !projectRoot.empty() && !m_BuildInProgress))
                {
                    Scripting::ScriptEngine engine(projectRoot);
                    const auto result = engine.GenerateProjectReflection(projectRoot);
                    m_BuildDiagnostics = result.Diagnostics;
                    AddConsoleMessage(result.Success
                        ? "Reflection metadata generation succeeded."
                        : "Reflection metadata generation failed.");
                    if (!result.Output.empty())
                    {
                        std::istringstream stream(result.Output);
                        std::string line;
                        while (std::getline(stream, line))
                            AddConsoleMessage(line);
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Production & Export"))
                    (void)SetPanelVisible("Production", true);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Tools"))
            {
                if (ImGui::MenuItem("C++ Editor"))
                    (void)GetOrCreateCodeEditorPanel();
                if (ImGui::MenuItem("Action Map"))
                    OpenActionMapPanel(false);
                if (ImGui::MenuItem("Object Creation..."))
                    m_ObjectCreationWindow.Open();
                ImGui::Separator();
                if (ImGui::MenuItem("Material Editor"))
                    (void)SetPanelVisible("Material", true);
                if (ImGui::MenuItem("Terrain Editor"))
                    (void)SetPanelVisible("Terrain", true);
                if (ImGui::MenuItem("UI Editor"))
                    (void)SetPanelVisible("UI", true);
                if (ImGui::MenuItem("Navigation"))
                    (void)SetPanelVisible("Navigation", true);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Help"))
            {
                if (ImGui::MenuItem("About Mofai Engine"))
                    m_AboutDialogRequested = true;
                ImGui::EndMenu();
            }

            // Workspace mode selector in top menu bar matching Agent/NewEditor.webp:
            // 2D | 3D | Script | World Space
            ImGui::SameLine(0.0f, 18.0f);
            ImGui::PopStyleVar();
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.0f, 3.0f));
            const float menuBarMidY = ImGui::GetWindowPos().y + (ImGui::GetWindowHeight() - 26.0f) * 0.5f;
            ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, menuBarMidY));

            ImDrawList* mbDl = ImGui::GetWindowDrawList();
            const ImVec2 sepPos = ImGui::GetCursorScreenPos();
            mbDl->AddLine(ImVec2(sepPos.x, sepPos.y + 2.0f), ImVec2(sepPos.x, sepPos.y + 20.0f),
                ColorU32FromHex(EditorColors::BorderStrong));
            ImGui::Dummy(ImVec2(8.0f, 26.0f));
            ImGui::SameLine(0.0f, 4.0f);

            if (IconLabelButton("##ws_2d", UiIcon::Mode2D, "2D",
                    m_WorkspaceMode == EditorWorkspaceMode::Mode2D, false, true, 26.0f,
                    "2D Orthographic Workspace"))
                SetWorkspaceMode(EditorWorkspaceMode::Mode2D);
            ImGui::SameLine(0.0f, 3.0f);
            if (IconLabelButton("##ws_3d", UiIcon::Cube, "3D",
                    m_WorkspaceMode == EditorWorkspaceMode::Mode3D, false, true, 26.0f,
                    "3D Perspective Workspace"))
                SetWorkspaceMode(EditorWorkspaceMode::Mode3D);
            ImGui::SameLine(0.0f, 3.0f);
            if (IconLabelButton("##ws_script", UiIcon::Code, "Script",
                    m_WorkspaceMode == EditorWorkspaceMode::Script, false, true, 26.0f,
                    "Script / C++ Editor Workspace"))
                SetWorkspaceMode(EditorWorkspaceMode::Script);
            ImGui::SameLine(0.0f, 3.0f);
            if (IconLabelButton("##ws_world", UiIcon::Globe, "World Space",
                    m_WorkspaceMode == EditorWorkspaceMode::WorldSpace, false, true, 26.0f,
                    "World Space Editing Mode"))
                SetWorkspaceMode(EditorWorkspaceMode::WorldSpace);

            ImGui::EndMenuBar();
        }
        ImGui::PopStyleVar();

        // Row 2: Main Editor Toolbar.
        RenderMainToolbar();

        // Row 3: Scene Tab Bar.
        RenderSceneTabBar();

        // Middle: Main DockSpace reserving exact height for Bottom Tab Bar + Status Bar.
        BuildDockLayout(m_ResetLayoutRequested);
        m_ResetLayoutRequested = false;
        const float dockHeight = ComputeEditorDockHeight(ImGui::GetContentRegionAvail().y);
        if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable)
            ImGui::DockSpace(ImGui::GetID(DockspaceName), ImVec2(0.0f, dockHeight),
                ImGuiDockNodeFlags_PassthruCentralNode);
        else
            ImGui::Dummy(ImVec2(0.0f, dockHeight));

        // Row 4: Thin full-width bottom editor tab bar (Cinematic | Animator | Audio | Particles).
        RenderBottomTabBar();

        // Row 5: Bottom status bar with live engine version, FPS, and renderer backend.
        RenderStatusBar();

        RenderAboutDialog();
        ImGui::End();
    }
}
