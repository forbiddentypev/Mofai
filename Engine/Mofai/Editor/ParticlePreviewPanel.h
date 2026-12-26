#pragma once

#include "EditorPanel.h"

#include <Particles/Particles.h>

namespace Mofai::Editor
{
    class ParticlePreviewPanel final : public EditorPanel
    {
    public:
        ParticlePreviewPanel() : EditorPanel("Particle System") {}
        void Render(PanelContext& context) override;

    private:
        ParticleSystem m_Particles;
        Scene* m_Scene = nullptr;
        bool m_Playing = true;
        float m_PreviewRate = 50.0f;
        float m_PreviewLifetime = 2.0f;
        float m_PreviewStartSize = 1.0f;
    };
}
