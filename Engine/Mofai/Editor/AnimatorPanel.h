#pragma once

#include "EditorPanel.h"
#include "EditorTimeline.h"

#include <string>
#include <vector>

namespace Mofai::Editor
{
    class AnimatorPanel final : public EditorPanel
    {
    public:
        AnimatorPanel() : EditorPanel("Animator") {}
        void Render(PanelContext& context) override;

    private:
        TimelineState m_Timeline;
        std::vector<TimelineTrackView> m_Tracks;
        std::string m_CachedClipName;
        Entity m_LastEntity;
    };
}
