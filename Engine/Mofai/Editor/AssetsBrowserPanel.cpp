#include "AssetsBrowserPanel.h"
#include "EditorDock.h"

#include "AssetBrowserModel.h"
#include "CodeEditorPanel.h"
#include "Editor.h"
#include "EditorTheme.h"
#include "MaterialAuthoring.h"
#include "ShaderAuthoring.h"

#include <Runtime/RuntimeComponents.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

namespace Mofai::Editor
{
    namespace
    {
        // Palette mirrors EditorColors so Asset Browser matches Agent/NewEditor.webp.
        constexpr unsigned int WarmGraphite = EditorColors::ElevatedSurface;
        constexpr unsigned int DarkBronze = EditorColors::BackgroundBase;
        constexpr unsigned int MutedCopper = EditorColors::BorderStrong;
        constexpr unsigned int MofaiOrange = EditorColors::AccentOrange;
        constexpr unsigned int Amber = EditorColors::AccentOrangeHover;
        constexpr unsigned int WarmIvory = EditorColors::TextPrimary;

        constexpr unsigned int TileBackground = EditorColors::ElevatedSurface;
        constexpr unsigned int TileHovered = EditorColors::HoverSurface;
        constexpr unsigned int TileSelected = EditorColors::AccentTint;
        constexpr unsigned int IconDefault = EditorColors::TextSecondary;

        constexpr float TileHeight = 112.0f;
        constexpr float IconBoxSize = 54.0f;
        constexpr float MinTileWidth = 104.0f;
        constexpr float TileSpacing = 10.0f;
        constexpr float DetailsProjectHeight = 146.0f;
        constexpr float DetailsProjectNarrowHeight = 204.0f;
        constexpr float DetailsTransientHeight = 102.0f;
        constexpr float DetailsHintHeight = 24.0f;

        ImU32 PackColor(unsigned int hex, float alpha = 1.0f) noexcept
        {
            return IM_COL32(
                static_cast<int>((hex >> 16) & 0xFF),
                static_cast<int>((hex >> 8) & 0xFF),
                static_cast<int>(hex & 0xFF),
                static_cast<int>(std::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f));
        }

        const char* TypeName(AssetType type) noexcept
        {
            switch (type)
            {
                case AssetType::Scene: return "Scene";
                case AssetType::Shader: return "Shader";
                case AssetType::Material: return "Material";
                case AssetType::Texture: return "Texture";
                case AssetType::Model: return "Model";
                case AssetType::Audio: return "Audio";
                case AssetType::Font: return "Font";
                case AssetType::Script: return "Script";
                case AssetType::Text: return "Text";
                case AssetType::ActionMap: return "Action Map";
                default: return "File";
            }
        }

        char TypeInitial(AssetType type) noexcept
        {
            const char* name = TypeName(type);
            return name && *name ? *name : '?';
        }

        void CopyToBuffer(char* buffer, std::size_t bufferSize, std::string_view value)
        {
            if (!buffer || bufferSize == 0)
                return;
            const std::size_t length = std::min(value.size(), bufferSize - 1);
            std::copy_n(value.data(), length, buffer);
            buffer[length] = '\0';
        }

        std::uint64_t ComputeRegistryFingerprint(const AssetRegistry& registry) noexcept
        {
            std::uint64_t hash = 1469598103934665603ULL;
            auto mix = [&hash](std::uint64_t value) noexcept {
                hash ^= value;
                hash *= 1099511628211ULL;
            };
            const auto records = registry.GetRecords();
            mix(records.size());
            for (const AssetRecord& record : records)
            {
                mix(record.Id.GetHash());
                mix(static_cast<std::uint64_t>(record.Type));
                const auto& path = record.RelativePath.native();
                mix(path.size());
                for (const char character : path)
                    mix(static_cast<unsigned char>(character));
                mix(record.Size);
                mix(record.Dependencies.size());
            }
            return hash;
        }

        void LogWarnings(
            const AssetRegistry& registry,
            std::vector<std::string>* consoleMessages)
        {
            if (!consoleMessages)
                return;
            for (const std::string& warning : registry.GetWarnings())
            {
                if (std::find(consoleMessages->begin(), consoleMessages->end(), warning) ==
                    consoleMessages->end())
                {
                    consoleMessages->push_back(warning);
                }
            }
        }

        void DrawFallbackIcon(ImDrawList* drawList, const ImVec2& min, const ImVec2& max, char label)
        {
            drawList->AddRectFilled(min, max, PackColor(WarmGraphite), 5.0f);
            const char text[2]{label, '\0'};
            const ImVec2 textSize = ImGui::CalcTextSize(text);
            drawList->AddText(
                ImVec2(
                    min.x + (max.x - min.x - textSize.x) * 0.5f,
                    min.y + (max.y - min.y - textSize.y) * 0.5f),
                PackColor(WarmIvory),
                text);
        }

        void DrawIconImage(
            ImDrawList* drawList,
            const TextureView& view,
            const ImVec2& min,
            const ImVec2& max,
            ImU32 tint)
        {
            if (!view)
                return;
            drawList->AddImage(
                ImTextureRef{static_cast<ImTextureID>(view.Texture)},
                min,
                max,
                ImVec2(0.0f, 0.0f),
                ImVec2(1.0f, 1.0f),
                tint);
        }

        void DrawThumbnailImage(
            ImDrawList* drawList,
            const TextureView& view,
            const ImVec2& boxMin,
            const ImVec2& boxMax)
        {
            if (!view || view.Width <= 0 || view.Height <= 0)
                return;
            const float boxWidth = boxMax.x - boxMin.x;
            const float boxHeight = boxMax.y - boxMin.y;
            const float scale = std::min(
                boxWidth / static_cast<float>(view.Width),
                boxHeight / static_cast<float>(view.Height));
            const float width = static_cast<float>(view.Width) * scale;
            const float height = static_cast<float>(view.Height) * scale;
            const ImVec2 min(boxMin.x + (boxWidth - width) * 0.5f, boxMin.y + (boxHeight - height) * 0.5f);
            const ImVec2 max(min.x + width, min.y + height);
            // CreateTextureFromFile flips rows for mesh UVs, so flip V when previewing it in ImGui.
            drawList->AddImage(
                ImTextureRef{static_cast<ImTextureID>(view.Texture)},
                min,
                max,
                ImVec2(0.0f, 1.0f),
                ImVec2(1.0f, 0.0f));
        }

        bool DrawActionRow(
            const char* id,
            const char* hint,
            char* buffer,
            std::size_t bufferSize,
            const char* buttonText)
        {
            const ImGuiStyle& style = ImGui::GetStyle();
            const float availableWidth = ImGui::GetContentRegionAvail().x;
            const float buttonWidth = ImGui::CalcTextSize(buttonText).x + style.FramePadding.x * 2.0f;
            if (availableWidth >= 240.0f && availableWidth - buttonWidth - style.ItemSpacing.x >= 120.0f)
            {
                ImGui::SetNextItemWidth(availableWidth - buttonWidth - style.ItemSpacing.x);
                bool activated = ImGui::InputTextWithHint(
                    id, hint, buffer, bufferSize, ImGuiInputTextFlags_EnterReturnsTrue);
                ImGui::SameLine();
                activated = ImGui::Button(buttonText) || activated;
                return activated;
            }

            ImGui::SetNextItemWidth(-FLT_MIN);
            bool activated = ImGui::InputTextWithHint(
                id, hint, buffer, bufferSize, ImGuiInputTextFlags_EnterReturnsTrue);
            activated = ImGui::Button(buttonText) || activated;
            return activated;
        }
    }

    AssetsBrowserPanel::AssetsBrowserPanel()
        : EditorPanel("Asset Browser")
    {
    }

    AssetsBrowserPanel::~AssetsBrowserPanel() = default;

    void AssetsBrowserPanel::ReleaseGraphicsResources(Renderer& renderer) noexcept
    {
        m_IconCache.Release(renderer);
    }

    void AssetsBrowserPanel::ReleaseGraphicsResources() noexcept
    {
        m_IconCache.Release();
    }

    void AssetsBrowserPanel::ClearBrowsingCache() noexcept
    {
        m_Breadcrumbs.clear();
        m_Folders.clear();
        m_Assets.clear();
        m_BrowsingDataValid = false;
    }

    void AssetsBrowserPanel::RefreshSelectedText(const AssetRecord& record)
    {
        m_SelectedDisplayName = record.RelativePath.filename().generic_string();
        m_SelectedDisplayPath = record.RelativePath.generic_string();
        m_SelectedDisplayGuid = record.Id.ToString();
    }

    void AssetsBrowserPanel::SelectAsset(const AssetRecord& record)
    {
        m_SelectedAsset = record.Id;
        m_SelectedFolder.clear();
        CopyToBuffer(m_RenameBuffer, sizeof(m_RenameBuffer), record.RelativePath.filename().generic_string());
        CopyToBuffer(m_MoveBuffer, sizeof(m_MoveBuffer), record.RelativePath.generic_string());
        m_BufferAsset = record.Id;
        RefreshSelectedText(record);
    }

    void AssetsBrowserPanel::NavigateToFolder(const std::filesystem::path& folder)
    {
        m_CurrentFolder = AssetBrowserModel::NormalizeFolder(folder);
        m_SelectedFolder.clear();
        m_SelectedAsset = {};
        m_BufferAsset = {};
        m_SelectedDisplayName.clear();
        m_SelectedDisplayPath.clear();
        m_SelectedDisplayGuid.clear();
        ClearBrowsingCache();
    }

    void AssetsBrowserPanel::SyncProjectScope(const AssetRegistry& registry)
    {
        if (m_Registry == &registry && m_ProjectRoot == registry.GetRoot())
            return;
        m_IconCache.ClearThumbnails();
        m_Registry = &registry;
        m_ProjectRoot = registry.GetRoot();
        m_CurrentFolder.clear();
        m_SelectedFolder.clear();
        m_SelectedAsset = {};
        m_BufferAsset = {};
        m_SelectedDisplayName.clear();
        m_SelectedDisplayPath.clear();
        m_SelectedDisplayGuid.clear();
        m_Filter[0] = '\0';
        ClearBrowsingCache();
    }

    void AssetsBrowserPanel::RebuildBrowsingData(
        const AssetRegistry& registry,
        std::uint64_t fingerprint)
    {
        m_Breadcrumbs = AssetBrowserModel::BuildBreadcrumbs(m_CurrentFolder);
        m_Folders.clear();
        m_Assets.clear();

        if (m_Filter[0] != '\0')
        {
            const auto matches = AssetBrowserModel::SearchAssets(registry, m_CurrentFolder, m_Filter);
            m_Assets.reserve(matches.size());
            for (const AssetRecord* record : matches)
            {
                if (!record)
                    continue;
                AssetTile tile;
                tile.Record = record;
                tile.Name = record->RelativePath.filename().generic_string();
                tile.PathText = record->RelativePath.generic_string();
                tile.GuidText = record->Id.ToString();
                m_Assets.push_back(std::move(tile));
            }
        }
        else
        {
            const auto folders = AssetBrowserModel::GetChildFolders(registry, m_CurrentFolder);
            m_Folders.reserve(folders.size());
            for (const auto& folder : folders)
            {
                FolderTile tile;
                tile.Folder = folder;
                tile.Name = folder.filename().generic_string();
                tile.PathText = folder.generic_string();
                tile.CodeFolder = AssetBrowserModel::FolderContainsScript(registry, folder);
                m_Folders.push_back(std::move(tile));
            }

            const auto assets = AssetBrowserModel::GetFolderAssets(registry, m_CurrentFolder);
            m_Assets.reserve(assets.size());
            for (const AssetRecord* record : assets)
            {
                if (!record)
                    continue;
                AssetTile tile;
                tile.Record = record;
                tile.Name = record->RelativePath.filename().generic_string();
                tile.PathText = record->RelativePath.generic_string();
                tile.GuidText = record->Id.ToString();
                m_Assets.push_back(std::move(tile));
            }
        }

        if (!m_SelectedFolder.empty() &&
            AssetBrowserModel::ResolveExistingFolder(registry, m_SelectedFolder) != m_SelectedFolder)
        {
            m_SelectedFolder.clear();
        }

        if (m_SelectedAsset.IsValid())
        {
            if (const AssetRecord* selected = registry.Find(m_SelectedAsset))
                RefreshSelectedText(*selected);
            else
            {
                m_SelectedAsset = {};
                m_BufferAsset = {};
                m_SelectedDisplayName.clear();
                m_SelectedDisplayPath.clear();
                m_SelectedDisplayGuid.clear();
            }
        }

        m_RegistryFingerprint = fingerprint;
        m_BrowsingDataValid = true;
    }

    void AssetsBrowserPanel::RenderCreateMaterialPopup(
        PanelContext& context,
        AssetRegistry& registry)
    {
        const ProjectResourceLocations locations = context.Owner
            ? context.Owner->GetProjectLocations()
            : ResolveProjectLocations(ProjectSettings{}, registry.GetRoot());
        if (m_RequestNewMaterialPopup)
        {
            const std::filesystem::path suggestion = m_CurrentFolder.empty()
                ? (locations.Materials / "NewMaterial.artmat")
                : (m_CurrentFolder / "NewMaterial.artmat");
            CopyToBuffer(m_NewMaterialPath, sizeof(m_NewMaterialPath),
                suggestion.generic_string());
            m_CreateMaterialError.clear();
            ImGui::OpenPopup("Create Material##ContentBrowser");
            m_RequestNewMaterialPopup = false;
        }
        if (!ImGui::BeginPopupModal("Create Material##ContentBrowser", nullptr,
                ImGuiWindowFlags_AlwaysAutoResize))
            return;
        ImGui::TextUnformatted("Create a new .artmat material asset.");
        ImGui::InputText("Asset path", m_NewMaterialPath, sizeof(m_NewMaterialPath));
        ImGui::TextDisabled("Paths are relative to the project root; .artmat is added if omitted.");
        if (ImGui::Button("Create"))
        {
            MaterialFileData data;
            AssetId created;
            std::string error;
            if (CreateMaterialAsset(registry, locations, m_NewMaterialPath, data, created, &error))
            {
                const AssetRecord* record = registry.Find(created);
                if (record)
                {
                    SelectAsset(*record);
                    m_CurrentFolder = record->RelativePath.parent_path();
                    ClearBrowsingCache();
                    if (context.ConsoleMessages)
                        context.ConsoleMessages->push_back(
                            "Created material: " + record->RelativePath.generic_string());
                    if (context.Owner)
                        context.Owner->NotifyMaterialChanged();
                }
                ImGui::CloseCurrentPopup();
            }
            else
            {
                m_CreateMaterialError = error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        if (!m_CreateMaterialError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s",
                m_CreateMaterialError.c_str());
        }
        ImGui::EndPopup();
    }

    void AssetsBrowserPanel::RenderCreateShaderPopup(
        PanelContext& context,
        AssetRegistry& registry)
    {
        const ProjectResourceLocations locations = context.Owner
            ? context.Owner->GetProjectLocations()
            : ResolveProjectLocations(ProjectSettings{}, registry.GetRoot());
        if (m_RequestNewShaderPopup)
        {
            const std::filesystem::path suggestion = m_CurrentFolder.empty()
                ? (locations.Shaders / "NewShader")
                : (m_CurrentFolder / "NewShader");
            CopyToBuffer(m_NewShaderPath, sizeof(m_NewShaderPath), suggestion.generic_string());
            m_CreateShaderError.clear();
            ImGui::OpenPopup("Create Shader##ContentBrowser");
            m_RequestNewShaderPopup = false;
        }
        if (!ImGui::BeginPopupModal("Create Shader##ContentBrowser", nullptr,
                ImGuiWindowFlags_AlwaysAutoResize))
            return;
        ImGui::TextUnformatted("Create a vertex/fragment shader pair (.vert and .frag).");
        ImGui::InputText("Shader path", m_NewShaderPath, sizeof(m_NewShaderPath));
        ImGui::TextDisabled("Path is relative to the project root; .vert and .frag are appended.");
        if (ImGui::Button("Create"))
        {
            AssetId vertex;
            AssetId fragment;
            std::string error;
            if (CreateShaderPairAsset(registry, locations, m_NewShaderPath, vertex, fragment, &error))
            {
                if (const AssetRecord* record = registry.Find(vertex))
                {
                    SelectAsset(*record);
                    m_CurrentFolder = record->RelativePath.parent_path();
                    ClearBrowsingCache();
                    if (context.ConsoleMessages)
                        context.ConsoleMessages->push_back(
                            "Created shader: " + record->RelativePath.generic_string());
                    if (context.Owner)
                        context.Owner->NotifyMaterialChanged();
                }
                ImGui::CloseCurrentPopup();
            }
            else
            {
                m_CreateShaderError = error;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel"))
            ImGui::CloseCurrentPopup();
        if (!m_CreateShaderError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s",
                m_CreateShaderError.c_str());
        }
        ImGui::EndPopup();
    }

    void AssetsBrowserPanel::RenderDetails(
        PanelContext& context,
        AssetRegistry& registry,
        const AssetRecord*& selected)
    {
        if (!selected)
        {
            if (!m_SelectedFolder.empty())
                ImGui::TextDisabled("Folder selected: %s", m_SelectedDisplayPath.c_str());
            else
                ImGui::TextDisabled("Select an asset to view details and manage files.");
            return;
        }

        if (m_BufferAsset != selected->Id)
        {
            CopyToBuffer(m_RenameBuffer, sizeof(m_RenameBuffer),
                selected->RelativePath.filename().generic_string());
            CopyToBuffer(m_MoveBuffer, sizeof(m_MoveBuffer),
                selected->RelativePath.generic_string());
            m_BufferAsset = selected->Id;
            RefreshSelectedText(*selected);
        }

        const AssetId selectedId = selected->Id;
        const std::filesystem::path& root = registry.GetRoot();

        ImGui::TextColored(ImVec4(1.0f, 0.678f, 0.314f, 1.0f), "%s", m_SelectedDisplayName.c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("%s", TypeName(selected->Type));
        ImGui::Text("Path: %s", m_SelectedDisplayPath.c_str());
        ImGui::Text("GUID: %s  |  %llu bytes  |  Dependencies: %zu",
            m_SelectedDisplayGuid.c_str(),
            static_cast<unsigned long long>(selected->Size),
            selected->Dependencies.size());

        if (selected->Type == AssetType::Material && context.ActiveScene &&
            (context.Selection || context.SelectedEntities))
        {
            auto& entityRegistry = context.ActiveScene->GetRegistry();
            std::vector<Entity> targets;
            if (context.SelectedEntities && !context.SelectedEntities->empty())
                targets = *context.SelectedEntities;
            else if (context.Selection && *context.Selection)
                targets.push_back(*context.Selection);
            bool anyRenderable = false;
            bool allAssigned = true;
            for (const Entity entity : targets)
            {
                if (!entity || !entityRegistry.IsAlive(entity) ||
                    !entityRegistry.Has<RenderableComponent>(entity))
                    continue;
                anyRenderable = true;
                if (entityRegistry.Get<RenderableComponent>(entity).Material != selectedId)
                    allAssigned = false;
            }
            if (anyRenderable)
            {
                ImGui::BeginDisabled(allAssigned);
                if (ImGui::Button("Assign to Selected Entity"))
                {
                    for (const Entity entity : targets)
                    {
                        if (entity && entityRegistry.IsAlive(entity) &&
                            entityRegistry.Has<RenderableComponent>(entity))
                            entityRegistry.Get<RenderableComponent>(entity).Material = selectedId;
                    }
                    if (context.Owner)
                    {
                        context.Owner->NotifyMaterialChanged();
                        context.Owner->NotifySceneChanged("Assign Material");
                    }
                    if (context.ConsoleMessages)
                        context.ConsoleMessages->push_back(
                            "Assigned material: " + selected->RelativePath.generic_string());
                }
                ImGui::EndDisabled();
                if (allAssigned)
                    ImGui::TextDisabled("Assigned to the selected entity.");
            }
        }

        if (!context.ActiveProject)
        {
            ImGui::TextDisabled("Rename and move require an active project (.mofai file).");
            return;
        }

        if (DrawActionRow("##Rename", "New file name", m_RenameBuffer, sizeof(m_RenameBuffer), "Rename Asset"))
        {
            const std::filesystem::path oldRelative = selected->RelativePath;
            const std::filesystem::path oldAbsolute = root / oldRelative;
            std::string error;
            if (!registry.RenameAsset(selectedId, m_RenameBuffer, &error))
            {
                if (context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back(error);
            }
            else
            {
                const AssetRecord* updated = registry.Find(selectedId);
                if (updated && context.Owner)
                    context.Owner->HandleAssetPathMoved(oldRelative, updated->RelativePath);
                CodeEditorPanel* codeEditor = context.Owner ? context.Owner->GetCodeEditorPanel() : nullptr;
                if (updated && codeEditor)
                {
                    std::string moveError;
                    if (!codeEditor->HandlePathMoved(
                            oldAbsolute, root / updated->RelativePath, &moveError) &&
                        context.ConsoleMessages && !moveError.empty())
                    {
                        context.ConsoleMessages->push_back(moveError);
                    }
                }
                if (updated)
                {
                    CopyToBuffer(m_RenameBuffer, sizeof(m_RenameBuffer),
                        updated->RelativePath.filename().generic_string());
                    CopyToBuffer(m_MoveBuffer, sizeof(m_MoveBuffer),
                        updated->RelativePath.generic_string());
                    RefreshSelectedText(*updated);
                    if (context.ConsoleMessages)
                    {
                        context.ConsoleMessages->push_back("Renamed asset " +
                            oldRelative.generic_string() + " to " +
                            updated->RelativePath.generic_string() + ".");
                    }
                }
                LogWarnings(registry, context.ConsoleMessages);
                selected = registry.Find(selectedId);
                m_BrowsingDataValid = false;
            }
        }

        if (!selected)
            return;

        if (DrawActionRow("##MoveTo", "Project-relative destination path", m_MoveBuffer, sizeof(m_MoveBuffer), "Move Asset"))
        {
            const std::filesystem::path oldRelative = selected->RelativePath;
            const std::filesystem::path oldAbsolute = root / oldRelative;
            std::string error;
            if (!registry.MoveAsset(selectedId, m_MoveBuffer, &error))
            {
                if (context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back(error);
            }
            else
            {
                const AssetRecord* updated = registry.Find(selectedId);
                if (updated && context.Owner)
                    context.Owner->HandleAssetPathMoved(oldRelative, updated->RelativePath);
                CodeEditorPanel* codeEditor = context.Owner ? context.Owner->GetCodeEditorPanel() : nullptr;
                if (updated && codeEditor)
                {
                    std::string moveError;
                    if (!codeEditor->HandlePathMoved(
                            oldAbsolute, root / updated->RelativePath, &moveError) &&
                        context.ConsoleMessages && !moveError.empty())
                    {
                        context.ConsoleMessages->push_back(moveError);
                    }
                }
                if (updated)
                {
                    CopyToBuffer(m_RenameBuffer, sizeof(m_RenameBuffer),
                        updated->RelativePath.filename().generic_string());
                    CopyToBuffer(m_MoveBuffer, sizeof(m_MoveBuffer),
                        updated->RelativePath.generic_string());
                    RefreshSelectedText(*updated);
                    if (context.ConsoleMessages)
                    {
                        context.ConsoleMessages->push_back("Moved asset " +
                            oldRelative.generic_string() + " to " +
                            updated->RelativePath.generic_string() + ".");
                    }
                }
                LogWarnings(registry, context.ConsoleMessages);
                selected = registry.Find(selectedId);
                m_BrowsingDataValid = false;
            }
        }
    }

    void AssetsBrowserPanel::Render(PanelContext& context)
    {
        if (!IsOpen())
            return;
        ApplyPanelRedock(*this);
        if (!ImGui::Begin(GetName()))
        {
            ImGui::End();
            return;
        }
        if (context.Owner && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
            context.Owner->SetFocusedPanel(FocusedEditorPanel::AssetsBrowser);

        m_IconCache.BeginFrame();
        if (!context.Assets || !context.Assets->IsInitialized())
        {
            m_IconCache.ClearThumbnails();
            m_Registry = nullptr;
            ClearBrowsingCache();
            ImGui::TextDisabled("No project asset registry.");
            ImGui::End();
            return;
        }

        AssetRegistry& registry = *context.Assets;
        Renderer* renderer = context.ActiveRenderer && context.ActiveRenderer->IsReady()
            ? context.ActiveRenderer
            : nullptr;
        SyncProjectScope(registry);
        const std::uint64_t fingerprint = ComputeRegistryFingerprint(registry);
        if (!m_BrowsingDataValid || fingerprint != m_RegistryFingerprint)
        {
            // Only canonicalize and validate the folder when cached data is actually rebuilt;
            // the common steady-state frame avoids per-frame path normalization.
            const auto resolvedFolder = AssetBrowserModel::ResolveExistingFolder(registry, m_CurrentFolder);
            if (resolvedFolder != m_CurrentFolder)
                m_CurrentFolder = resolvedFolder;
            RebuildBrowsingData(registry, fingerprint);
        }

        const ImGuiStyle& style = ImGui::GetStyle();
        const float toolbarRight = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;

        // Navigation invalidates the browsing cache, so defer applying it until every
        // cached list used by this frame's UI has finished being drawn.
        std::filesystem::path pendingFolder;
        bool hasPendingNavigation = false;

        // Navigation row: parent button and breadcrumbs.
        // The asset root is represented by an empty relative path, so a depth-one folder's
        // parent is the root (empty) while only root itself has no parent to navigate to.
        const std::filesystem::path parentFolder = AssetBrowserModel::GetParentFolder(m_CurrentFolder);
        const bool canGoUp = !m_CurrentFolder.empty();
        ImGui::BeginDisabled(!canGoUp);
        if (ImGui::SmallButton("Up"))
        {
            pendingFolder = parentFolder;
            hasPendingNavigation = true;
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("%s", canGoUp ? "Go to parent folder" : "Already at the asset root");
        ImGui::SameLine();

        bool firstCrumb = true;
        for (std::size_t i = 0; i < m_Breadcrumbs.size(); ++i)
        {
            const auto& crumb = m_Breadcrumbs[i];
            const bool isCurrent = i + 1 == m_Breadcrumbs.size();
            const float labelWidth = ImGui::CalcTextSize(crumb.Label.c_str()).x;
            const float itemWidth = isCurrent ? labelWidth : labelWidth + style.FramePadding.x * 2.0f;
            if (!firstCrumb)
            {
                const float separatorWidth = ImGui::CalcTextSize("/").x;
                const float previousRight = ImGui::GetItemRectMax().x;
                if (previousRight + separatorWidth + style.ItemSpacing.x * 2.0f + itemWidth <= toolbarRight)
                {
                    ImGui::SameLine(0.0f, 4.0f);
                    ImGui::TextDisabled("/");
                    ImGui::SameLine(0.0f, 4.0f);
                }
            }

            if (isCurrent)
            {
                ImGui::TextColored(ImVec4(0.949f, 0.894f, 0.847f, 1.0f), "%s", crumb.Label.c_str());
                if (i == 0 && ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", registry.GetRoot().generic_string().c_str());
            }
            else
            {
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::SmallButton(crumb.Label.c_str()))
                {
                    pendingFolder = crumb.Folder;
                    hasPendingNavigation = true;
                }
                if (i == 0 && ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", registry.GetRoot().generic_string().c_str());
                ImGui::PopID();
            }
            firstCrumb = false;
            if (hasPendingNavigation)
                break;
        }

        // Search / filter row.
        const bool hasFilter = m_Filter[0] != '\0';
        const float filterAvailable = ImGui::GetContentRegionAvail().x;
        if (hasFilter)
        {
            const float clearWidth = ImGui::CalcTextSize("Clear").x + style.FramePadding.x * 2.0f + style.ItemSpacing.x;
            if (filterAvailable > clearWidth + 60.0f)
            {
                ImGui::SetNextItemWidth(filterAvailable - clearWidth);
                if (ImGui::InputTextWithHint(
                        "##AssetFilter", "Search assets in this folder and below...", m_Filter, sizeof(m_Filter)))
                {
                    ClearBrowsingCache();
                }
                ImGui::SameLine();
                if (ImGui::Button("Clear"))
                {
                    m_Filter[0] = '\0';
                    ClearBrowsingCache();
                }
            }
            else
            {
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::InputTextWithHint(
                        "##AssetFilter", "Search assets in this folder and below...", m_Filter, sizeof(m_Filter)))
                {
                    ClearBrowsingCache();
                }
                if (ImGui::Button("Clear"))
                {
                    m_Filter[0] = '\0';
                    ClearBrowsingCache();
                }
            }
        }
        else
        {
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::InputTextWithHint(
                    "##AssetFilter", "Search assets in this folder and below...", m_Filter, sizeof(m_Filter)))
            {
                ClearBrowsingCache();
            }
        }
        if (ImGui::Button("New Material"))
            m_RequestNewMaterialPopup = true;
        ImGui::SameLine();
        if (ImGui::Button("New Shader"))
            m_RequestNewShaderPopup = true;
        RenderCreateMaterialPopup(context, registry);
        RenderCreateShaderPopup(context, registry);
        if (!context.ActiveProject)
        {
            ImGui::TextColored(ImVec4(0.902f, 0.706f, 0.314f, 1.0f), "Transient asset root: rename and move are disabled.");
        }

        // Apply navigation and filter edits before laying out this frame's grid.
        if (!m_BrowsingDataValid)
            RebuildBrowsingData(registry, fingerprint);

        const bool hasSelectionAtStart = registry.Find(m_SelectedAsset) != nullptr;
        const ImVec2 available = ImGui::GetContentRegionAvail();
        const bool narrowActions = available.x < 260.0f;
        float detailsHeight = hasSelectionAtStart
            ? (context.ActiveProject
                    ? (narrowActions ? DetailsProjectNarrowHeight : DetailsProjectHeight)
                    : DetailsTransientHeight)
            : DetailsHintHeight;
        const float minGridHeight = 48.0f;
        detailsHeight = std::min(detailsHeight,
            std::max(0.0f, available.y - minGridHeight - style.ItemSpacing.y));
        const float gridHeight = std::max(minGridHeight, available.y - detailsHeight - style.ItemSpacing.y);
        const bool searching = m_Filter[0] != '\0';

        ImGui::BeginChild("##AssetGrid", ImVec2(0.0f, gridHeight), ImGuiChildFlags_None, ImGuiWindowFlags_None);
        const float gridWidth = ImGui::GetContentRegionAvail().x;
        const int columns = std::max(1,
            static_cast<int>((gridWidth + TileSpacing) / (MinTileWidth + TileSpacing)));
        const float tileWidth = std::max(72.0f,
            std::floor((gridWidth - TileSpacing * static_cast<float>(columns - 1)) / static_cast<float>(columns)));
        const float wrapWidth = std::max(20.0f, tileWidth - 12.0f);
        int tileIndex = 0;
        auto prepareCell = [&](int index) {
            if (index > 0 && index % columns != 0)
                ImGui::SameLine(0.0f, TileSpacing);
        };

        // Folder tiles.
        for (const FolderTile& tile : m_Folders)
        {
            prepareCell(tileIndex);
            ++tileIndex;
            ImGui::PushID(tile.Name.c_str());
            const ImVec2 tileMin = ImGui::GetCursorScreenPos();
            const ImVec2 tileMax(tileMin.x + tileWidth, tileMin.y + TileHeight);
            ImGui::InvisibleButton("##FolderTile", ImVec2(tileWidth, TileHeight));
            const bool hovered = ImGui::IsItemHovered();
            const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
            const bool doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
            const bool selected = m_SelectedFolder == tile.Folder;
            const EditorIcon icon = tile.CodeFolder
                ? EditorIcon::CodeFolder
                : ((hovered || selected) ? EditorIcon::OpenFolder : EditorIcon::Folder);

            const ImU32 borderColor = selected ? PackColor(MofaiOrange) : PackColor(MutedCopper, 0.75f);
            const ImU32 backgroundColor = selected ? PackColor(TileSelected) : (hovered ? PackColor(TileHovered) : PackColor(TileBackground));
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->AddRectFilled(tileMin, tileMax, backgroundColor, 5.0f);
            if (selected || hovered)
                drawList->AddRect(tileMin, tileMax, borderColor, 5.0f, 0, selected ? 1.8f : 1.0f);

            const ImVec2 iconMin(
                tileMin.x + (tileWidth - IconBoxSize) * 0.5f,
                tileMin.y + 10.0f);
            const ImVec2 iconMax(iconMin.x + IconBoxSize, iconMin.y + IconBoxSize);
            TextureView iconView;
            if (renderer && m_IconCache.GetIconView(*renderer, icon, iconView))
            {
                DrawIconImage(drawList, iconView, iconMin, iconMax,
                    selected ? PackColor(Amber) : (hovered ? PackColor(WarmIvory) : PackColor(IconDefault)));
            }
            else
            {
                DrawFallbackIcon(drawList, iconMin, iconMax, 'F');
            }

            const ImVec2 nameSize = ImGui::CalcTextSize(tile.Name.c_str(), nullptr, false, wrapWidth);
            const float nameX = tileMin.x + std::max(6.0f, (tileWidth - std::min(nameSize.x, wrapWidth)) * 0.5f);
            drawList->PushClipRect(tileMin, ImVec2(tileMax.x, tileMax.y - 4.0f), true);
            drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                ImVec2(nameX, tileMin.y + 70.0f),
                PackColor(selected ? Amber : WarmIvory),
                tile.Name.c_str(), nullptr, wrapWidth);
            drawList->PopClipRect();

            if (hovered)
            {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(tile.Name.c_str());
                ImGui::Separator();
                ImGui::TextUnformatted("Type: Folder");
                ImGui::Text("Path: %s", tile.PathText.c_str());
                ImGui::TextDisabled("Double-click to open");
                ImGui::EndTooltip();
            }
            if (clicked)
            {
                m_SelectedFolder = tile.Folder;
                m_SelectedAsset = {};
                m_BufferAsset = {};
                m_SelectedDisplayName = tile.Name;
                m_SelectedDisplayPath = tile.PathText;
                m_SelectedDisplayGuid.clear();
            }
            if (doubleClicked)
            {
                pendingFolder = tile.Folder;
                hasPendingNavigation = true;
            }
            ImGui::PopID();
        }

        // Asset tiles (current folder contents, or recursive search matches).
        for (const AssetTile& tile : m_Assets)
        {
            const AssetRecord* record = tile.Record;
            if (!record)
                continue;
            prepareCell(tileIndex);
            ++tileIndex;
            ImGui::PushID(record);
            const ImVec2 tileMin = ImGui::GetCursorScreenPos();
            const ImVec2 tileMax(tileMin.x + tileWidth, tileMin.y + TileHeight);
            ImGui::InvisibleButton("##AssetTile", ImVec2(tileWidth, TileHeight));
            const bool hovered = ImGui::IsItemHovered();
            const bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left);
            const bool doubleClicked = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
            const bool selected = m_SelectedAsset == record->Id;

            const ImU32 borderColor = selected ? PackColor(MofaiOrange) : PackColor(MutedCopper, 0.75f);
            const ImU32 backgroundColor = selected ? PackColor(TileSelected) : (hovered ? PackColor(TileHovered) : PackColor(TileBackground));
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            drawList->AddRectFilled(tileMin, tileMax, backgroundColor, 5.0f);
            if (selected || hovered)
                drawList->AddRect(tileMin, tileMax, borderColor, 5.0f, 0, selected ? 1.8f : 1.0f);

            const ImVec2 iconMin(
                tileMin.x + (tileWidth - IconBoxSize) * 0.5f,
                tileMin.y + 10.0f);
            const ImVec2 iconMax(iconMin.x + IconBoxSize, iconMin.y + IconBoxSize);

            TextureView thumbnailView;
            const bool hasThumbnail = renderer && record->Type == AssetType::Texture &&
                m_IconCache.GetThumbnailView(*renderer, registry.GetRoot(), *record, thumbnailView);
            if (hasThumbnail)
            {
                drawList->AddRectFilled(iconMin, iconMax, PackColor(DarkBronze, 0.65f), 4.0f);
                DrawThumbnailImage(drawList, thumbnailView, iconMin, iconMax);
            }
            else
            {
                const EditorIcon icon = AssetBrowserModel::IconForAssetType(record->Type);
                TextureView iconView;
                if (renderer && m_IconCache.GetIconView(*renderer, icon, iconView))
                {
                    DrawIconImage(drawList, iconView, iconMin, iconMax,
                        selected ? PackColor(Amber) : (hovered ? PackColor(WarmIvory) : PackColor(IconDefault)));
                }
                else
                {
                    DrawFallbackIcon(drawList, iconMin, iconMax, TypeInitial(record->Type));
                }
            }

            const ImVec2 nameSize = ImGui::CalcTextSize(tile.Name.c_str(), nullptr, false, wrapWidth);
            const float nameX = tileMin.x + std::max(6.0f, (tileWidth - std::min(nameSize.x, wrapWidth)) * 0.5f);
            drawList->PushClipRect(tileMin, ImVec2(tileMax.x, tileMax.y - 4.0f), true);
            drawList->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                ImVec2(nameX, tileMin.y + 70.0f),
                PackColor(selected ? Amber : WarmIvory),
                tile.Name.c_str(), nullptr, wrapWidth);
            drawList->PopClipRect();

            if (hovered)
            {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(tile.Name.c_str());
                ImGui::Separator();
                ImGui::Text("Type: %s", TypeName(record->Type));
                ImGui::Text("Path: %s", tile.PathText.c_str());
                ImGui::Text("Size: %llu bytes", static_cast<unsigned long long>(record->Size));
                ImGui::Text("GUID: %s", tile.GuidText.c_str());
                if (record->Type == AssetType::Model)
                    ImGui::TextDisabled("Double-click to spawn in the active scene");
                else if (record->Type == AssetType::Scene)
                    ImGui::TextDisabled("Double-click to open | Drag into Hierarchy/Viewport to instance");
                else if (record->Type == AssetType::ActionMap)
                    ImGui::TextDisabled("Double-click to open in Action Map");
                else if (CodeEditorPanel::IsSupportedTextPath(record->RelativePath))
                    ImGui::TextDisabled("Double-click to open text file");
                else if (CodeEditorPanel::IsSupportedSourcePath(record->RelativePath))
                    ImGui::TextDisabled("Double-click to open source");
                else
                    ImGui::TextDisabled("Click to select");
                ImGui::EndTooltip();
            }
            if (record->Type == AssetType::Scene &&
                ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
            {
                const std::string relative = record->RelativePath.generic_string();
                ImGui::SetDragDropPayload("MOFAI_ASSET_SCENE", relative.c_str(), relative.size() + 1);
                ImGui::Text("Instance %s", tile.Name.c_str());
                ImGui::EndDragDropSource();
            }
            if (record->Type == AssetType::Material &&
                ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
            {
                const std::string idText = record->Id.ToString();
                ImGui::SetDragDropPayload("MOFAI_ASSET_MATERIAL", idText.c_str(), idText.size() + 1);
                ImGui::Text("Assign Material: %s", tile.Name.c_str());
                ImGui::EndDragDropSource();
            }
            if (record->Type == AssetType::Texture &&
                ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
            {
                const std::string idText = record->Id.ToString();
                ImGui::SetDragDropPayload("MOFAI_ASSET_TEXTURE", idText.c_str(), idText.size() + 1);
                ImGui::Text("Texture: %s", tile.Name.c_str());
                ImGui::EndDragDropSource();
            }
            if (clicked)
                SelectAsset(*record);
            if (doubleClicked && context.Owner && record->Type == AssetType::Scene)
            {
                std::string error;
                if (!context.Owner->OpenScene(registry.GetRoot() / record->RelativePath, &error) && context.ConsoleMessages)
                    context.ConsoleMessages->push_back("Open scene failed: " + error);
            }
            if (doubleClicked && context.Owner && record->Type == AssetType::Model)
            {
                std::string error;
                if (!context.Owner->SpawnModel(record->Id, &error))
                    context.Owner->AddConsoleMessage("Spawn model failed: " + error);
            }
            if (doubleClicked && context.Owner && record->Type == AssetType::ActionMap)
                context.Owner->OpenActionMapAsset(record->Id);
            if (doubleClicked && context.Owner &&
                CodeEditorPanel::IsSupportedDocumentPath(record->RelativePath))
            {
                std::string error;
                if (!context.Owner->OpenSourceFile(registry.GetRoot() / record->RelativePath, &error) &&
                    context.ConsoleMessages && !error.empty())
                {
                    context.ConsoleMessages->push_back(error);
                }
            }
            if (ImGui::BeginPopupContextItem("##AssetTileContext"))
            {
                if (context.Owner && ImGui::MenuItem("Copy Asset", "Ctrl+C"))
                {
                    SelectAsset(*record);
                    std::string error;
                    if (!context.Owner->CopyAsset(record->Id, &error) && context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back(error);
                }
                if (context.Owner && record->Type == AssetType::Scene &&
                    ImGui::MenuItem("Instance in Active Scene"))
                {
                    std::string error;
                    if (!context.Owner->InstantiateScene(record->RelativePath, {}, nullptr, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Instance scene failed: " + error);
                }
                if (context.Owner && record->Type == AssetType::Scene &&
                    ImGui::MenuItem("Open Scene"))
                {
                    std::string error;
                    if (!context.Owner->OpenScene(registry.GetRoot() / record->RelativePath, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back("Open scene failed: " + error);
                }
                if (context.Owner && CodeEditorPanel::IsSupportedDocumentPath(record->RelativePath) &&
                    ImGui::MenuItem(CodeEditorPanel::IsSupportedTextPath(record->RelativePath)
                        ? "Open Text File" : "Open Source"))
                {
                    std::string error;
                    if (!context.Owner->OpenSourceFile(registry.GetRoot() / record->RelativePath, &error) &&
                        context.ConsoleMessages && !error.empty())
                        context.ConsoleMessages->push_back(error);
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }

        if (tileIndex == 0)
        {
            ImGui::Dummy(ImVec2(0.0f, 8.0f));
            if (searching)
            {
                ImGui::TextColored(ImVec4(0.902f, 0.706f, 0.314f, 1.0f),
                    "No assets match \"%s\".", m_Filter);
                ImGui::TextDisabled("Try a different search or clear the filter.");
            }
            else if (m_CurrentFolder.empty())
            {
                ImGui::TextDisabled("This project has no assets yet.");
            }
            else
            {
                ImGui::TextDisabled("This folder is empty.");
            }
        }
        ImGui::EndChild();
        if (context.Owner && ImGui::BeginPopupContextWindow("##AssetGridContext",
                ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if (ImGui::MenuItem("Paste Asset Here", "Ctrl+V", false, context.Owner->HasClipboardAsset()))
            {
                std::string error;
                if (!context.Owner->PasteAsset(m_CurrentFolder, nullptr, &error) &&
                    context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back("Paste asset failed: " + error);
            }
            ImGui::EndPopup();
        }

        const AssetRecord* selected = registry.Find(m_SelectedAsset);
        if (!selected)
        {
            m_SelectedAsset = {};
            m_BufferAsset = {};
        }
        ImGui::BeginChild("##AssetDetails", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        RenderDetails(context, registry, selected);
        ImGui::EndChild();
        if (context.Owner && ImGui::BeginPopupContextWindow("##AssetGridContext",
                ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if (ImGui::MenuItem("Paste Asset Here", "Ctrl+V", false, context.Owner->HasClipboardAsset()))
            {
                std::string error;
                if (!context.Owner->PasteAsset(m_CurrentFolder, nullptr, &error) &&
                    context.ConsoleMessages && !error.empty())
                    context.ConsoleMessages->push_back("Paste asset failed: " + error);
            }
            ImGui::EndPopup();
        }

        if (hasPendingNavigation)
            NavigateToFolder(pendingFolder);

        ImGui::End();
    }
}
