#pragma once

#include "EditorPanel.h"
#include "EditorTimeline.h"

#include <Animation/Sequence.h>

#include <string>
#include <vector>

namespace Mofai::Editor
{
    class CinematicsPanel final : public EditorPanel
    {
    public:
        CinematicsPanel();
        void Render(PanelContext& context) override;
        [[nodiscard]] CinematicSequence& GetSequence() noexcept { return m_Sequence; }
        [[nodiscard]] const CinematicSequence& GetSequence() const noexcept { return m_Sequence; }

    private:
        void SyncTimelineViews();

        CinematicSequence m_Sequence;
        TimelineState m_Timeline;
        std::vector<TimelineTrackView> m_TrackViews;
        bool m_Dirty = false;
        std::string m_Status;
        char m_FilePath[160] = "assets/sequences/MainSequence.mofaisec";
    };
}
