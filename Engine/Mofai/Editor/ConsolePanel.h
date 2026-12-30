#pragma once

#include "EditorPanel.h"

namespace Mofai::Editor
{
    class ConsolePanel final : public EditorPanel
    {
    public:
        ConsolePanel() : EditorPanel("Console") {}
        void Render(PanelContext& context) override;

    private:
        char m_Filter[128]{};
        bool m_ShowInfo = true;
        bool m_ShowWarnings = true;
        bool m_ShowErrors = true;
    };
}
