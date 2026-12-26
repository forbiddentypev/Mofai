#pragma once

#include "EditorPanel.h"

#include <UI/UICanvas.h>

#include <cstdint>
#include <string>

namespace Mofai::Editor
{
    class UIEditorPanel final : public EditorPanel
    {
    public:
        UIEditorPanel();
        void Render(PanelContext& context) override;
        [[nodiscard]] UI::UICanvas& GetCanvas() noexcept { return m_Canvas; }

    private:
        UI::UICanvas m_Canvas;
        std::uint64_t m_SelectedWidgetId = 0;
        std::string m_StatusMessage;
        char m_FilePath[160] = "assets/ui/MainHUD.mofaiui";
    };
}
