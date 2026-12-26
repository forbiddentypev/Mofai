#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Mofai::Editor
{
    enum class TimelineTrackKind : std::uint8_t
    {
        Camera,
        Transform,
        Audio,
        Animation
    };

    struct TimelineClipView
    {
        std::uint64_t Id = 0;
        std::string Label;
        float StartTime = 0.0f;
        float Duration = 1.0f;
        unsigned int ColorHex = 0x3B6EA5;
        bool Selected = false;
    };

    struct TimelineKeyframeView
    {
        std::uint64_t Id = 0;
        float Time = 0.0f;
        bool Selected = false;
    };

    struct TimelineTrackView
    {
        std::uint64_t Id = 0;
        std::string Name;
        TimelineTrackKind Kind = TimelineTrackKind::Transform;
        bool Muted = false;
        std::vector<TimelineClipView> Clips;
        std::vector<TimelineKeyframeView> Keyframes;
    };

    struct TimelineState
    {
        float CurrentTime = 0.0f;
        float Duration = 6.0f;
        float PixelsPerSecond = 90.0f;
        float ScrollX = 0.0f;
        bool Playing = false;
        bool Looping = true;
        bool Recording = false;
        std::uint64_t SelectedTrackId = 0;
        std::uint64_t SelectedClipId = 0;
        std::uint64_t SelectedKeyframeId = 0;
    };

    struct TimelineInteractionResult
    {
        bool TimeChanged = false;
        bool ClipMoved = false;
        bool ClipResized = false;
        bool KeyframeMoved = false;
        bool SelectionChanged = false;
        bool AddTrackRequested = false;
        bool AddKeyframeRequested = false;
        std::uint64_t ModifiedTrackId = 0;
        std::uint64_t ModifiedClipId = 0;
        std::uint64_t ModifiedKeyframeId = 0;
        float NewStartTime = 0.0f;
        float NewDuration = 0.0f;
    };

    [[nodiscard]] std::string FormatTimecode(float seconds);

    // Draws transport bar (record/skip/prev/play/stop/timecode/zoom/add).
    void DrawTimelineTransport(
        const char* id,
        TimelineState& state,
        TimelineInteractionResult& outResult,
        bool showRecord = true,
        bool showAddTrack = true);

    // Draws the interactive track headers + ruler + clips + keyframes + orange playhead.
    void DrawTimelineGrid(
        const char* id,
        TimelineState& state,
        std::vector<TimelineTrackView>& tracks,
        TimelineInteractionResult& outResult,
        float height = 0.0f);
}
