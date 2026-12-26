#include "CinematicsPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorSelection.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <algorithm>

namespace Mofai::Editor
{
    CinematicsPanel::CinematicsPanel() : EditorPanel("Cinematics")
    {
        m_Sequence.Name = "MainSequence";
        m_Sequence.Duration = 6.0f;
        SequenceTrack& cam = m_Sequence.AddTrack(SequenceTrackType::Camera, "Camera", "Camera");
        m_Sequence.AddClip(cam, "Camera Move", 0.0f, 5.0f);
        m_Sequence.AddKeyframe(cam, {0, 0.0f, {0.0f, 2.5f, 8.0f}, {-10.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 60.0f, SequenceInterpolation::Smooth});
        m_Sequence.AddKeyframe(cam, {0, 5.0f, {4.0f, 2.0f, 5.0f}, {-6.0f, 30.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 55.0f, SequenceInterpolation::Smooth});

        SequenceTrack& obj = m_Sequence.AddTrack(SequenceTrackType::Transform, "Track 1", "Cube");
        m_Sequence.AddClip(obj, "Cube Move", 0.5f, 2.8f);
        m_Sequence.AddKeyframe(obj, {0, 0.5f, {0.0f, 0.5f, 0.0f}, {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 60.0f, SequenceInterpolation::Linear});
        m_Sequence.AddKeyframe(obj, {0, 3.3f, {2.0f, 0.5f, 0.0f}, {0.0f, 180.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 60.0f, SequenceInterpolation::Linear});

        SequenceTrack& bgm = m_Sequence.AddTrack(SequenceTrackType::Audio, "Track 2", "");
        m_Sequence.AddClip(bgm, "BGM_Main", 0.0f, 3.6f);

        m_Timeline.Duration = m_Sequence.Duration;
        m_Timeline.CurrentTime = 3.2f;
        SyncTimelineViews();
    }

    void CinematicsPanel::SyncTimelineViews()
    {
        m_TrackViews.clear();
        m_TrackViews.reserve(m_Sequence.Tracks.size());
        for (const SequenceTrack& track : m_Sequence.Tracks)
        {
            TimelineTrackView view;
            view.Id = track.Id;
            view.Name = track.Name;
            view.Muted = track.Muted;
            unsigned int clipColor = EditorColors::TrackObject;
            switch (track.Type)
            {
                case SequenceTrackType::Camera:
                    view.Kind = TimelineTrackKind::Camera;
                    clipColor = EditorColors::TrackCamera;
                    break;
                case SequenceTrackType::Audio:
                    view.Kind = TimelineTrackKind::Audio;
                    clipColor = EditorColors::TrackAudio;
                    break;
                default:
                    view.Kind = TimelineTrackKind::Transform;
                    clipColor = EditorColors::TrackObject;
                    break;
            }
            for (const SequenceClip& clip : track.Clips)
            {
                view.Clips.push_back({clip.Id, clip.Name, clip.StartTime, clip.Duration,
                    clipColor, m_Timeline.SelectedClipId == clip.Id});
            }
            for (const SequenceKeyframe& kf : track.Keyframes)
            {
                view.Keyframes.push_back({kf.Id, kf.Time, m_Timeline.SelectedKeyframeId == kf.Id});
            }
            m_TrackViews.push_back(std::move(view));
        }
    }

    void CinematicsPanel::Render(PanelContext& context)
    {
        if (!IsOpen())
            return;
        ApplyPanelRedock(*this);
        bool open = true;
        if (!ImGui::Begin(GetName(), &open))
        {
            SetOpen(open);
            ImGui::End();
            return;
        }
        SetOpen(open);

        if (m_Timeline.Playing)
        {
            m_Timeline.CurrentTime += context.DeltaSeconds;
            if (m_Timeline.CurrentTime > m_Sequence.Duration)
            {
                if (m_Timeline.Looping)
                    m_Timeline.CurrentTime = 0.0f;
                else
                {
                    m_Timeline.CurrentTime = m_Sequence.Duration;
                    m_Timeline.Playing = false;
                }
            }
            if (context.ActiveScene)
                m_Sequence.Evaluate(*context.ActiveScene, m_Timeline.CurrentTime);
        }

        TimelineInteractionResult result;
        DrawTimelineTransport("cinematics_transport", m_Timeline, result, true, true);

        ImGui::SameLine(0.0f, 10.0f);
        if (ImGui::SmallButton("+ Key"))
        {
            SequenceTrack* track = m_Sequence.FindTrack(m_Timeline.SelectedTrackId);
            if (!track && !m_Sequence.Tracks.empty())
                track = &m_Sequence.Tracks.front();
            if (track)
            {
                SequenceKeyframe kf;
                kf.Time = m_Timeline.CurrentTime;
                if (context.ActiveScene && context.Selection && *context.Selection &&
                    context.ActiveScene->GetRegistry().IsAlive(*context.Selection) &&
                    context.ActiveScene->GetRegistry().Has<Transform>(*context.Selection))
                {
                    const auto& t = context.ActiveScene->GetRegistry().Get<Transform>(*context.Selection);
                    kf.Position = t.Position;
                    kf.RotationDegrees = glm::degrees(glm::eulerAngles(t.Rotation));
                    kf.Scale = t.Scale;
                    if (track->TargetEntityName.empty())
                        track->TargetEntityName = GetEntityDisplayName(*context.ActiveScene, *context.Selection);
                }
                m_Sequence.AddKeyframe(*track, kf);
                m_Dirty = true;
                SyncTimelineViews();
            }
        }
        if (context.Owner && context.Owner->HasActiveProject())
        {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(160.0f);
            ImGui::InputText("##seq_path", m_FilePath, sizeof(m_FilePath));
            ImGui::SameLine();
            if (ImGui::SmallButton("Save"))
            {
                std::string error;
                if (m_Sequence.SaveToFile(context.Owner->GetProjectRoot() / m_FilePath, &error))
                {
                    m_Dirty = false;
                    m_Status = "Saved";
                }
                else
                    m_Status = error;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Load"))
            {
                std::string error;
                if (m_Sequence.LoadFromFile(context.Owner->GetProjectRoot() / m_FilePath, &error))
                {
                    m_Timeline.Duration = m_Sequence.Duration;
                    m_Dirty = false;
                    m_Status = "Loaded";
                    SyncTimelineViews();
                }
                else
                    m_Status = error;
            }
        }
        if (!m_Status.empty())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("%s", m_Status.c_str());
        }

        if (result.AddTrackRequested)
            ImGui::OpenPopup("AddSequenceTrack");
        if (ImGui::BeginPopup("AddSequenceTrack"))
        {
            if (ImGui::MenuItem("Camera Track"))
            {
                auto& t = m_Sequence.AddTrack(SequenceTrackType::Camera, "Camera Track", "Camera");
                m_Sequence.AddClip(t, "Camera Clip", m_Timeline.CurrentTime, 2.0f);
                m_Dirty = true;
                SyncTimelineViews();
            }
            if (ImGui::MenuItem("Object Transform Track"))
            {
                std::string target = "Object";
                if (context.ActiveScene && context.Selection && *context.Selection &&
                    context.ActiveScene->GetRegistry().IsAlive(*context.Selection))
                    target = GetEntityDisplayName(*context.ActiveScene, *context.Selection);
                auto& t = m_Sequence.AddTrack(SequenceTrackType::Transform, target, target);
                m_Sequence.AddClip(t, target + " Move", m_Timeline.CurrentTime, 2.0f);
                m_Dirty = true;
                SyncTimelineViews();
            }
            if (ImGui::MenuItem("Audio Track"))
            {
                auto& t = m_Sequence.AddTrack(SequenceTrackType::Audio, "Audio Track");
                m_Sequence.AddClip(t, "Audio Clip", m_Timeline.CurrentTime, 2.5f);
                m_Dirty = true;
                SyncTimelineViews();
            }
            ImGui::EndPopup();
        }

        m_Timeline.Duration = std::max(1.0f, m_Sequence.Duration);
        DrawTimelineGrid("cinematics_grid", m_Timeline, m_TrackViews, result);

        if (result.TimeChanged && context.ActiveScene)
            m_Sequence.Evaluate(*context.ActiveScene, m_Timeline.CurrentTime);

        if (result.ClipMoved)
        {
            if (SequenceTrack* track = m_Sequence.FindTrack(result.ModifiedTrackId))
            {
                for (SequenceClip& clip : track->Clips)
                {
                    if (clip.Id == result.ModifiedClipId)
                    {
                        clip.StartTime = result.NewStartTime;
                        m_Dirty = true;
                        break;
                    }
                }
            }
        }
        if (result.KeyframeMoved)
        {
            if (SequenceTrack* track = m_Sequence.FindTrack(result.ModifiedTrackId))
            {
                for (SequenceKeyframe& kf : track->Keyframes)
                {
                    if (kf.Id == result.ModifiedKeyframeId)
                    {
                        kf.Time = result.NewStartTime;
                        m_Dirty = true;
                        break;
                    }
                }
            }
        }

        ImGui::End();
    }
}
