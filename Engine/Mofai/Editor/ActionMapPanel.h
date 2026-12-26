#pragma once

#include "EditorPanel.h"

#include <Input/ActionMap.h>

#include <array>
#include <filesystem>
#include <string>

namespace Mofai::Editor
{
    // Project -> Action Map: creates, locates, opens, and edits .actionmap assets.
    class ActionMapPanel final : public EditorPanel
    {
    public:
        ActionMapPanel() : EditorPanel("Action Map") {}
        void Render(PanelContext& context) override;

        void RequestNewActionMap() noexcept;
        // Loads an existing registered action map asset for editing.
        bool OpenAsset(const AssetRegistry& registry, const AssetId& asset);

    private:
        void RenderCreatePopup(PanelContext& context, AssetRegistry& registry);
        void LoadAsset(const AssetRegistry& registry, const AssetId& asset);
        void DrawActionList();
        void DrawBindingList(ActionDefinition& action);

        AssetId m_LoadedAsset;
        std::filesystem::path m_LoadedPath;
        ActionMapDefinition m_Definition;
        bool m_Loaded = false;
        bool m_Dirty = false;
        std::string m_Error;
        char m_NewPath[160] = "assets/actionmaps/Player.actionmap";
        char m_NewName[128] = "Player";
        bool m_RequestNewPopup = false;
        std::string m_CreateError;
    };
}
