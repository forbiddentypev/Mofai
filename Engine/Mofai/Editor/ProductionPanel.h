#pragma once

#include "EditorPanel.h"

#include <Project/ExportPipeline.h>

#include <string>

namespace Mofai::Editor
{
    class ProductionPanel final : public EditorPanel
    {
    public:
        ProductionPanel() : EditorPanel("Production") {}
        void Render(PanelContext& context) override;

    private:
        int m_TargetIndex = 0;
        int m_ConfigIndex = 1; // Release default
        bool m_IncludeAssets = true;
        bool m_IncludeMetadata = true;
        bool m_CleanOutput = false;
        char m_OutputDir[256] = ".export/Release";
        ExportResult m_LastExport;
        bool m_HasExportResult = false;
    };
}
