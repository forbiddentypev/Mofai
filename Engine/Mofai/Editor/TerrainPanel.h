#pragma once

#include "EditorPanel.h"

#include <Terrain/Terrain.h>

namespace Mofai::Editor
{
    class TerrainPanel final : public EditorPanel
    {
    public:
        TerrainPanel() : EditorPanel("Terrain") {}
        void Render(PanelContext& context) override;

    private:
        enum class BrushMode
        {
            Raise,
            Lower,
            Smooth,
            Flatten
        };

        TerrainHeightfield m_Terrain;
        unsigned m_Radius = 3;
        float m_Strength = 0.25f;
        float m_FlattenHeight = 0.0f;
        BrushMode m_BrushMode = BrushMode::Raise;
        int m_GridResolution = 32;
    };
}
