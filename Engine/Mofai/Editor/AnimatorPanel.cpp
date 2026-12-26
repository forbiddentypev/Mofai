#include "AnimatorPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorTheme.h"

#include <Animation/Animation.h>
#include <Runtime/RuntimeComponents.h>
#include <imgui.h>

namespace Mofai::Editor
{
    void AnimatorPanel::Render(PanelContext& context)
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

        if (!context.ActiveScene || !context.Selection || !*context.Selection ||
            !context.ActiveScene->GetRegistry().IsAlive(*context.Selection))
        {
            ImGui::TextDisabled("Select an entity with an Animator component to inspect and scrub animation clips.");
            ImGui::End();
            return;
        }

        auto& registry = context.ActiveScene->GetRegistry();
        const Entity entity = *context.Selection;
        if (!registry.Has<AnimatorComponent>(entity))
        {
            ImGui::TextDisabled("Selected entity has no Animator component.");
            if (registry.Has<RenderableComponent>(entity) && ImGui::Button("Add Animator Component"))
            {
                AnimatorComponent anim;
                anim.Model = registry.Get<RenderableComponent>(entity).Model;
                registry.Emplace<AnimatorComponent>(entity, std::move(anim));
                if (context.Owner)
                    context.Owner->NotifySceneChanged("Add Animator");
            }
            ImGui::End();
            return;
        }

        AnimatorComponent& animator = registry.Get<AnimatorComponent>(entity);
        m_Timeline.Playing = animator.Playing;
        m_Timeline.Looping = animator.Loop;
        m_Timeline.CurrentTime = animator.Time;
        if (animator.RuntimeClip && animator.RuntimeClip->Duration > 0.0f)
            m_Timeline.Duration = animator.RuntimeClip->Duration;

        TimelineInteractionResult result;
        DrawTimelineTransport("animator_transport", m_Timeline, result, false, false);
        ImGui::SameLine(0.0f, 12.0f);
        ImGui::SetNextItemWidth(90.0f);
        ImGui::DragFloat("Speed", &animator.Speed, 0.05f, 0.0f, 4.0f, "%.2fx");
        ImGui::SameLine();
        ImGui::Checkbox("Loop", &animator.Loop);

        animator.Playing = m_Timeline.Playing;
        if (result.TimeChanged)
            animator.Time = m_Timeline.CurrentTime;
        else if (animator.Playing && animator.RuntimeClip)
        {
            animator.Time += context.DeltaSeconds * animator.Speed;
            if (animator.Loop && animator.RuntimeClip->Duration > 0.0f)
            {
                while (animator.Time > animator.RuntimeClip->Duration)
                    animator.Time -= animator.RuntimeClip->Duration;
            }
            m_Timeline.CurrentTime = animator.Time;
        }

        if (m_LastEntity != entity || m_CachedClipName != animator.ClipName)
        {
            m_LastEntity = entity;
            m_CachedClipName = animator.ClipName;
            m_Tracks.clear();
            TimelineTrackView rootTrack;
            rootTrack.Id = 1;
            rootTrack.Name = animator.ClipName.empty() ? "Active Clip" : animator.ClipName;
            rootTrack.Kind = TimelineTrackKind::Animation;
            rootTrack.Clips.push_back({10, rootTrack.Name, 0.0f, m_Timeline.Duration, EditorColors::TrackAnimation, true});
            m_Tracks.push_back(std::move(rootTrack));
        }

        if (animator.RuntimeSkeleton)
        {
            ImGui::TextDisabled("Skeleton Bones: %d | Clip: %s",
                animator.RuntimeSkeleton->GetBoneCount(),
                animator.ClipName.empty() ? "(default)" : animator.ClipName.c_str());
        }
        else
        {
            ImGui::TextDisabled("Clip: %s (runtime skeleton binds when preview/play is active)",
                animator.ClipName.empty() ? "(none)" : animator.ClipName.c_str());
        }

        DrawTimelineGrid("animator_grid", m_Timeline, m_Tracks, result);
        if (result.TimeChanged)
            animator.Time = m_Timeline.CurrentTime;

        ImGui::End();
    }
}
