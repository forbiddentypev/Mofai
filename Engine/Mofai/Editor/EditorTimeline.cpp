#include "EditorTimeline.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Mofai::Editor
{
    namespace
    {
        UiIcon TrackIcon(TimelineTrackKind kind) noexcept
        {
            switch (kind)
            {
                case TimelineTrackKind::Camera: return UiIcon::Camera;
                case TimelineTrackKind::Audio: return UiIcon::Audio;
                case TimelineTrackKind::Animation: return UiIcon::Animator;
                default: return UiIcon::Cube;
            }
        }
    }

    std::string FormatTimecode(float seconds)
    {
        const float clamped = std::max(0.0f, seconds);
        const int minutes = static_cast<int>(clamped) / 60;
        const int wholeSeconds = static_cast<int>(clamped) % 60;
        const int centiseconds = static_cast<int>(std::round((clamped - std::floor(clamped)) * 100.0f)) % 100;
        char buffer[32]{};
        std::snprintf(buffer, sizeof(buffer), "%02d:%02d:%02d.%02d",
            minutes / 60, minutes % 60, wholeSeconds, centiseconds);
        return buffer;
    }

    void DrawTimelineTransport(
        const char* id,
        TimelineState& state,
        TimelineInteractionResult& outResult,
        bool showRecord,
        bool showAddTrack)
    {
        ImGui::PushID(id);
        const ImVec2 btnSize{24.0f, 22.0f};
        if (showRecord)
        {
            if (IconButton("##rec", UiIcon::Record, btnSize, state.Recording, "Toggle Keyframe Record",
                    ColorU32FromHex(EditorColors::Error)))
                state.Recording = !state.Recording;
            ImGui::SameLine(0.0f, 3.0f);
        }
        if (IconButton("##start", UiIcon::SkipStart, btnSize, false, "Jump to Start"))
        {
            state.CurrentTime = 0.0f;
            outResult.TimeChanged = true;
        }
        ImGui::SameLine(0.0f, 3.0f);
        if (IconButton("##prev", UiIcon::StepBack, btnSize, false, "Step Back"))
        {
            state.CurrentTime = std::max(0.0f, state.CurrentTime - 0.1f);
            outResult.TimeChanged = true;
        }
        ImGui::SameLine(0.0f, 3.0f);
        if (IconButton("##play", state.Playing ? UiIcon::Pause : UiIcon::Play, btnSize,
                state.Playing, state.Playing ? "Pause" : "Play"))
            state.Playing = !state.Playing;
        ImGui::SameLine(0.0f, 3.0f);
        if (IconButton("##stop", UiIcon::Stop, btnSize, false, "Stop"))
        {
            state.Playing = false;
            state.CurrentTime = 0.0f;
            outResult.TimeChanged = true;
        }
        ImGui::SameLine(0.0f, 10.0f);
        ImGui::AlignTextToFramePadding();
        const std::string timecode = FormatTimecode(state.CurrentTime);
        ImGui::TextColored(ColorFromHex(EditorColors::TextPrimary), "%s", timecode.c_str());

        if (showAddTrack)
        {
            const float avail = ImGui::GetContentRegionAvail().x;
            if (avail > 30.0f)
                ImGui::SameLine(ImGui::GetCursorPosX() + avail - 26.0f);
            else
                ImGui::SameLine();
            if (IconButton("##add_track", UiIcon::Plus, btnSize, false, "Add Track"))
                outResult.AddTrackRequested = true;
        }
        ImGui::PopID();
    }

    void DrawTimelineGrid(
        const char* id,
        TimelineState& state,
        std::vector<TimelineTrackView>& tracks,
        TimelineInteractionResult& outResult,
        float height)
    {
        ImGui::PushID(id);
        constexpr float HeaderWidth = 132.0f;
        constexpr float RulerHeight = 24.0f;
        constexpr float TrackHeight = 28.0f;

        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const float totalWidth = std::max(240.0f, avail.x);
        const float totalHeight = height > 0.0f ? height : std::max(100.0f, avail.y);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // Outer frame & header gutter.
        dl->AddRectFilled(origin, {origin.x + totalWidth, origin.y + totalHeight},
            ColorU32FromHex(EditorColors::BackgroundBase));
        dl->AddRectFilled(origin, {origin.x + HeaderWidth, origin.y + totalHeight},
            ColorU32FromHex(EditorColors::PanelBackground));
        dl->AddLine({origin.x + HeaderWidth, origin.y},
            {origin.x + HeaderWidth, origin.y + totalHeight},
            ColorU32FromHex(EditorColors::Border));
        dl->AddLine({origin.x, origin.y + RulerHeight},
            {origin.x + totalWidth, origin.y + RulerHeight},
            ColorU32FromHex(EditorColors::Border));

        const float timelineX = origin.x + HeaderWidth;
        const float timelineWidth = std::max(1.0f, totalWidth - HeaderWidth);
        const float pps = std::clamp(state.PixelsPerSecond, 20.0f, 400.0f);

        auto timeToX = [&](float t) -> float {
            return timelineX + (t - state.ScrollX) * pps;
        };
        auto xToTime = [&](float x) -> float {
            return std::clamp((x - timelineX) / pps + state.ScrollX, 0.0f, state.Duration);
        };

        // Ruler interaction (scrubbing).
        ImGui::SetCursorScreenPos({timelineX, origin.y});
        ImGui::InvisibleButton("##ruler", {timelineWidth, RulerHeight});
        if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            state.CurrentTime = xToTime(ImGui::GetIO().MousePos.x);
            outResult.TimeChanged = true;
        }

        // Ruler ticks & labels.
        dl->PushClipRect({timelineX, origin.y}, {origin.x + totalWidth, origin.y + totalHeight}, true);
        const float step = pps < 50.0f ? 2.0f : 1.0f;
        const int maxTick = static_cast<int>(std::ceil(state.Duration / step)) + 1;
        for (int i = 0; i <= maxTick; ++i)
        {
            const float t = static_cast<float>(i) * step;
            const float x = timeToX(t);
            if (x < timelineX - 20.0f || x > origin.x + totalWidth + 20.0f)
                continue;
            dl->AddLine({x, origin.y + RulerHeight - 8.0f}, {x, origin.y + totalHeight},
                ColorU32FromHex(EditorColors::Border, 0.55f));
            char label[16]{};
            std::snprintf(label, sizeof(label), "%ds", static_cast<int>(std::round(t)));
            dl->AddText({x + 3.0f, origin.y + 4.0f}, ColorU32FromHex(EditorColors::TextMuted), label);
        }
        dl->PopClipRect();

        // Track rows, clips, and keyframes.
        for (std::size_t rowIndex = 0; rowIndex < tracks.size(); ++rowIndex)
        {
            TimelineTrackView& track = tracks[rowIndex];
            const float rowY = origin.y + RulerHeight + static_cast<float>(rowIndex) * TrackHeight;
            if (rowY > origin.y + totalHeight)
                break;

            const bool rowSelected = state.SelectedTrackId == track.Id;
            if (rowSelected)
            {
                dl->AddRectFilled({origin.x, rowY}, {origin.x + HeaderWidth, rowY + TrackHeight},
                    ColorU32FromHex(EditorColors::AccentTint, 0.55f));
            }
            dl->AddLine({origin.x, rowY + TrackHeight},
                {origin.x + totalWidth, rowY + TrackHeight},
                ColorU32FromHex(EditorColors::Border, 0.45f));

            // Track header button + icon + name.
            ImGui::SetCursorScreenPos({origin.x, rowY});
            ImGui::PushID(static_cast<int>(rowIndex));
            if (ImGui::InvisibleButton("##track_hdr", {HeaderWidth, TrackHeight}))
            {
                state.SelectedTrackId = track.Id;
                outResult.SelectionChanged = true;
            }
            DrawUiIcon(dl, TrackIcon(track.Kind),
                {origin.x + 8.0f, rowY + 7.0f}, {origin.x + 22.0f, rowY + 21.0f},
                ColorU32FromHex(rowSelected ? EditorColors::AccentOrange : EditorColors::TextSecondary));
            dl->AddText({origin.x + 28.0f, rowY + 6.0f},
                ColorU32FromHex(track.Muted ? EditorColors::TextMuted : EditorColors::TextPrimary),
                track.Name.c_str());

            // Clips.
            dl->PushClipRect({timelineX, rowY}, {origin.x + totalWidth, rowY + TrackHeight}, true);
            for (std::size_t ci = 0; ci < track.Clips.size(); ++ci)
            {
                TimelineClipView& clip = track.Clips[ci];
                const float cx0 = timeToX(clip.StartTime);
                const float cx1 = std::max(cx0 + 12.0f, timeToX(clip.StartTime + clip.Duration));
                const ImVec2 cMin{cx0, rowY + 4.0f};
                const ImVec2 cMax{cx1, rowY + TrackHeight - 4.0f};
                const bool clipSelected = state.SelectedClipId == clip.Id || clip.Selected;
                dl->AddRectFilled(cMin, cMax, ColorU32FromHex(clip.ColorHex, clipSelected ? 0.96f : 0.78f), 3.0f);
                dl->AddRect(cMin, cMax,
                    ColorU32FromHex(clipSelected ? EditorColors::AccentOrange : EditorColors::BorderStrong),
                    3.0f, ImDrawFlags_None, clipSelected ? 1.5f : 1.0f);
                dl->AddText({cMin.x + 6.0f, cMin.y + 3.0f}, ColorU32FromHex(EditorColors::TextPrimary), clip.Label.c_str());

                ImGui::PushID(static_cast<int>(ci));
                ImGui::SetCursorScreenPos(cMin);
                ImGui::InvisibleButton("##clip", {cMax.x - cMin.x, cMax.y - cMin.y});
                if (ImGui::IsItemClicked())
                {
                    state.SelectedTrackId = track.Id;
                    state.SelectedClipId = clip.Id;
                    outResult.SelectionChanged = true;
                }
                if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
                {
                    const float dt = ImGui::GetIO().MouseDelta.x / pps;
                    clip.StartTime = std::clamp(clip.StartTime + dt, 0.0f, std::max(0.0f, state.Duration - clip.Duration));
                    outResult.ClipMoved = true;
                    outResult.ModifiedTrackId = track.Id;
                    outResult.ModifiedClipId = clip.Id;
                    outResult.NewStartTime = clip.StartTime;
                    outResult.NewDuration = clip.Duration;
                }
                ImGui::PopID();
            }

            // Keyframe diamonds.
            for (std::size_t ki = 0; ki < track.Keyframes.size(); ++ki)
            {
                TimelineKeyframeView& key = track.Keyframes[ki];
                const float kx = timeToX(key.Time);
                const float ky = rowY + TrackHeight * 0.5f;
                const float d = 5.0f;
                const bool keySelected = state.SelectedKeyframeId == key.Id || key.Selected;
                const ImVec2 diamond[4] = {{kx, ky - d}, {kx + d, ky}, {kx, ky + d}, {kx - d, ky}};
                dl->AddConvexPolyFilled(diamond, 4,
                    ColorU32FromHex(keySelected ? EditorColors::AccentOrange : EditorColors::TextPrimary));
                dl->AddPolyline(diamond, 4, ColorU32FromHex(EditorColors::BackgroundBase),
                    ImDrawFlags_Closed, 1.0f);

                ImGui::PushID(10000 + static_cast<int>(ki));
                ImGui::SetCursorScreenPos({kx - d - 2.0f, ky - d - 2.0f});
                ImGui::InvisibleButton("##kf", {d * 2.0f + 4.0f, d * 2.0f + 4.0f});
                if (ImGui::IsItemClicked())
                {
                    state.SelectedTrackId = track.Id;
                    state.SelectedKeyframeId = key.Id;
                    outResult.SelectionChanged = true;
                }
                if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
                {
                    key.Time = std::clamp(xToTime(ImGui::GetIO().MousePos.x), 0.0f, state.Duration);
                    outResult.KeyframeMoved = true;
                    outResult.ModifiedTrackId = track.Id;
                    outResult.ModifiedKeyframeId = key.Id;
                    outResult.NewStartTime = key.Time;
                }
                ImGui::PopID();
            }
            dl->PopClipRect();
            ImGui::PopID();
        }

        // Orange vertical playhead line + cap matching Agent/NewEditor.webp.
        const float playheadX = timeToX(state.CurrentTime);
        if (playheadX >= timelineX && playheadX <= origin.x + totalWidth)
        {
            const ImU32 orange = ColorU32FromHex(EditorColors::AccentOrange);
            dl->AddLine({playheadX, origin.y + RulerHeight - 4.0f},
                {playheadX, origin.y + totalHeight}, orange, 2.0f);
            dl->AddRectFilled({playheadX - 5.0f, origin.y + 4.0f},
                {playheadX + 5.0f, origin.y + RulerHeight - 4.0f}, orange, 2.0f);
        }

        ImGui::SetCursorScreenPos({origin.x, origin.y + totalHeight});
        ImGui::Dummy({totalWidth, 0.0f});
        ImGui::PopID();
    }
}
