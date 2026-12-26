#pragma once

#include "AssetBrowserModel.h"
#include "AssetIconCache.h"
#include "EditorPanel.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Mofai::Editor
{
    class AssetsBrowserPanel final : public EditorPanel
    {
    public:
        AssetsBrowserPanel();
        ~AssetsBrowserPanel() override;

        void Render(PanelContext& context) override;
        [[nodiscard]] const AssetId& GetSelectedAsset() const noexcept { return m_SelectedAsset; }
        [[nodiscard]] const std::filesystem::path& GetCurrentFolder() const noexcept { return m_CurrentFolder; }
        // Must be called before the borrowed Renderer/OpenGL context is destroyed.
        void ReleaseGraphicsResources(Renderer& renderer) noexcept;
        // Forget resources without touching GL; used only after the context is already gone.
        void ReleaseGraphicsResources() noexcept;

    private:
        struct FolderTile
        {
            std::filesystem::path Folder;
            std::string Name;
            std::string PathText;
            bool CodeFolder = false;
        };

        struct AssetTile
        {
            const AssetRecord* Record = nullptr;
            std::string Name;
            std::string PathText;
            std::string GuidText;
        };

        void SyncProjectScope(const AssetRegistry& registry);
        void ClearBrowsingCache() noexcept;
        void RebuildBrowsingData(const AssetRegistry& registry, std::uint64_t fingerprint);
        void RefreshSelectedText(const AssetRecord& record);
        void SelectAsset(const AssetRecord& record);
        void NavigateToFolder(const std::filesystem::path& folder);
        void RenderDetails(PanelContext& context, AssetRegistry& registry, const AssetRecord*& selected);
        void RenderCreateMaterialPopup(PanelContext& context, AssetRegistry& registry);
        void RenderCreateShaderPopup(PanelContext& context, AssetRegistry& registry);

        char m_Filter[128]{};
        AssetId m_SelectedAsset;
        AssetId m_BufferAsset;
        char m_RenameBuffer[256]{};
        char m_MoveBuffer[256]{};
        std::filesystem::path m_CurrentFolder;
        std::filesystem::path m_SelectedFolder;
        std::filesystem::path m_ProjectRoot;
        const AssetRegistry* m_Registry = nullptr;
        std::vector<AssetBrowserModel::Breadcrumb> m_Breadcrumbs;
        std::vector<FolderTile> m_Folders;
        std::vector<AssetTile> m_Assets;
        std::uint64_t m_RegistryFingerprint = 0;
        std::string m_SelectedDisplayName;
        std::string m_SelectedDisplayPath;
        std::string m_SelectedDisplayGuid;
        bool m_BrowsingDataValid = false;
        char m_NewMaterialPath[160] = "NewMaterial.artmat";
        bool m_RequestNewMaterialPopup = false;
        std::string m_CreateMaterialError;
        char m_NewShaderPath[160] = "NewShader";
        bool m_RequestNewShaderPopup = false;
        std::string m_CreateShaderError;
        AssetIconCache m_IconCache;
    };
}
