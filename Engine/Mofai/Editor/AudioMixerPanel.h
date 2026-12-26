#pragma once

#include "EditorPanel.h"

namespace Mofai::Editor
{
    class AudioMixerPanel final : public EditorPanel
    {
    public:
        AudioMixerPanel() : EditorPanel("Audio") {}
        void Render(PanelContext& context) override;

    private:
        float m_MasterVolume = 1.0f;
    };
}
