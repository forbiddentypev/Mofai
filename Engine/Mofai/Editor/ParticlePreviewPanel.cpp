#include "ParticlePreviewPanel.h"
#include "Editor.h"
#include "EditorDock.h"
#include "EditorTheme.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>

namespace Mofai::Editor
{
    namespace
    {
        ImU32 ParticleColor(const Math::Vector4& color) noexcept
        {
            return IM_COL32(
                static_cast<int>(std::clamp(color.r, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(color.g, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(color.b, 0.0f, 1.0f) * 255.0f),
                static_cast<int>(std::clamp(color.a, 0.0f, 1.0f) * 255.0f));
        }
    }

    void ParticlePreviewPanel::Render(PanelContext& context)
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

        if (!context.ActiveScene)
        {
            ImGui::TextDisabled("Open a scene to author and preview particle emitters.");
            ImGui::End();
            return;
        }
        if (m_Scene != context.ActiveScene)
        {
            m_Particles.Reset();
            m_Scene = context.ActiveScene;
        }
        if (m_Playing)
            m_Particles.Update(*context.ActiveScene, context.DeltaSeconds);

        auto& registry = context.ActiveScene->GetRegistry();
        ParticleEmitterComponent* selectedEmitter = nullptr;
        if (context.Selection && *context.Selection && registry.IsAlive(*context.Selection) &&
            registry.Has<ParticleEmitterComponent>(*context.Selection))
        {
            selectedEmitter = &registry.Get<ParticleEmitterComponent>(*context.Selection);
        }

        // Left: Live particle canvas matching the warm orange glow preview in Agent/NewEditor.webp.
        const float controlsW = std::min(190.0f, std::max(130.0f, ImGui::GetContentRegionAvail().x * 0.45f));
        const float canvasW = std::max(100.0f, ImGui::GetContentRegionAvail().x - controlsW - 8.0f);
        ImGui::BeginChild("##particle_canvas", ImVec2{canvasW, 0.0f}, true);
        const ImVec2 minimum = ImGui::GetWindowPos();
        const ImVec2 maximum{minimum.x + ImGui::GetWindowSize().x, minimum.y + ImGui::GetWindowSize().y};
        const ImVec2 center{(minimum.x + maximum.x) * 0.5f, (minimum.y + maximum.y) * 0.5f};
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(minimum, maximum, true);
        draw->AddRectFilled(minimum, maximum, ColorU32FromHex(EditorColors::BackgroundBase));

        std::size_t liveCount = 0;
        const float scale = std::max(12.0f, std::min(maximum.x - minimum.x, maximum.y - minimum.y) * 0.22f);
        registry.Each<ParticleEmitterComponent>([&](Entity entity, ParticleEmitterComponent&) {
            for (const Particle& particle : m_Particles.GetParticles(entity))
            {
                ++liveCount;
                const ImVec2 position{center.x + particle.Position.x * scale,
                    center.y - particle.Position.y * scale};
                if (position.x < minimum.x || position.x > maximum.x ||
                    position.y < minimum.y || position.y > maximum.y)
                    continue;
                draw->AddCircleFilled(position,
                    std::clamp(particle.Size * scale, 2.0f, 14.0f), ParticleColor(particle.Color));
            }
        });

        // Subtle ambient preview spark display when scene has no emitter yet.
        if (liveCount == 0 && m_Playing)
        {
            const float t = static_cast<float>(ImGui::GetTime());
            draw->AddCircleFilled(center, 22.0f, ColorU32FromHex(EditorColors::AccentOrange, 0.16f), 24);
            draw->AddCircleFilled(center, 10.0f, ColorU32FromHex(EditorColors::AccentOrangeHover, 0.35f), 16);
            const int count = std::clamp(static_cast<int>(m_PreviewRate * 0.45f), 6, 36);
            for (int i = 0; i < count; ++i)
            {
                const float angle = static_cast<float>(i) * 2.39996f + t * 0.4f;
                const float life = std::fmod(t * (0.6f / std::max(0.2f, m_PreviewLifetime)) + static_cast<float>(i) * 0.17f, 1.0f);
                const float dist = life * std::min(maximum.x - minimum.x, maximum.y - minimum.y) * 0.38f;
                const ImVec2 p{center.x + std::cos(angle) * dist, center.y + std::sin(angle) * dist * 0.7f - life * 8.0f};
                draw->AddCircleFilled(p, std::clamp(m_PreviewStartSize * (1.0f - life) * 3.0f, 1.0f, 6.0f),
                    ColorU32FromHex(EditorColors::AccentOrangeHover, 1.0f - life));
            }
        }
        draw->PopClipRect();
        ImGui::EndChild();

        ImGui::SameLine();
        // Right: Emitter authoring controls matching Agent/NewEditor.webp.
        ImGui::BeginChild("##particle_controls", ImVec2{0.0f, 0.0f}, true);
        if (selectedEmitter)
        {
            bool changed = false;
            changed = ImGui::DragFloat("Rate", &selectedEmitter->EmissionRate, 0.5f, 0.0f, 500.0f, "%.1f") || changed;
            changed = ImGui::DragFloat("Lifetime", &selectedEmitter->Lifetime, 0.05f, 0.05f, 20.0f, "%.2f") || changed;
            changed = ImGui::DragFloat("Start Size", &selectedEmitter->Size, 0.02f, 0.01f, 5.0f, "%.2f") || changed;
            changed = ImGui::DragFloat3("Velocity", &selectedEmitter->Velocity.x, 0.1f) || changed;
            changed = ImGui::DragFloat3("Gravity", &selectedEmitter->Acceleration.x, 0.1f) || changed;
            changed = ImGui::ColorEdit4("Start Color", &selectedEmitter->StartColor.x, ImGuiColorEditFlags_NoInputs) || changed;
            changed = ImGui::ColorEdit4("End Color", &selectedEmitter->EndColor.x, ImGuiColorEditFlags_NoInputs) || changed;
            changed = ImGui::Checkbox("Playing", &selectedEmitter->Playing) || changed;
            if (changed && context.Owner)
                context.Owner->NotifySceneChangedDeferred("Edit Particle Emitter");
        }
        else
        {
            ImGui::DragFloat("Rate", &m_PreviewRate, 1.0f, 0.0f, 200.0f, "%.1f");
            ImGui::DragFloat("Lifetime", &m_PreviewLifetime, 0.05f, 0.1f, 10.0f, "%.1f");
            ImGui::DragFloat("Start Size", &m_PreviewStartSize, 0.05f, 0.1f, 5.0f, "%.1f");
            if (context.Selection && *context.Selection && registry.IsAlive(*context.Selection) &&
                ImGui::Button("Add Emitter", ImVec2(-1.0f, 0.0f)))
            {
                ParticleEmitterComponent emitter;
                emitter.EmissionRate = m_PreviewRate;
                emitter.Lifetime = m_PreviewLifetime;
                emitter.Size = m_PreviewStartSize;
                registry.Emplace<ParticleEmitterComponent>(*context.Selection, emitter);
                if (context.Owner)
                    context.Owner->NotifySceneChanged("Add Particle Emitter");
            }
        }
        ImGui::Spacing();
        if (ImGui::Button(m_Playing ? "Pause Preview" : "Play Preview", ImVec2(-1.0f, 0.0f)))
            m_Playing = !m_Playing;
        ImGui::EndChild();
        ImGui::End();
    }
}
