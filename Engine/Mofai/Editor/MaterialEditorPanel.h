#pragma once

#include "EditorPanel.h"

#include <Resources/MaterialFile.h>

#include <filesystem>
#include <string>

namespace Mofai::Editor
{
    class MaterialEditorPanel final : public EditorPanel
    {
    public:
        MaterialEditorPanel() : EditorPanel("Material") {}
        void Render(PanelContext& context) override;
        void OpenMaterial(const AssetId& materialAsset) noexcept
        {
            m_SelectedAsset = materialAsset;
            m_Loaded = false;
        }

    private:
        void LoadSelected(const AssetRegistry& registry);

        AssetId m_SelectedAsset;
        MaterialFileData m_Data;
        std::filesystem::path m_SourcePath;
        bool m_Loaded = false;
        bool m_Dirty = false;
        bool m_AllowEditDefault = false;
        std::string m_Error;
        char m_NewPath[160] = "assets/materials/NewMaterial.artmat";
    };
}
