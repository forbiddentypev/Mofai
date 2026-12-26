#include "ParticleSystem.h"

#include <Scene/ComponentRegistry.h>

#include <algorithm>
#include <cmath>
#include <mutex>

namespace Mofai
{
    namespace
    {
        std::uint64_t EntityKey(Entity entity) noexcept
        {
            return (static_cast<std::uint64_t>(entity.GetGeneration()) << 32) | entity.GetIndex();
        }

        bool Valid(const ParticleEmitterComponent& emitter) noexcept
        {
            const auto finite3 = [](const Math::Vector3& value) {
                return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
            };
            const auto finite4 = [](const Math::Vector4& value) {
                return std::isfinite(value.x) && std::isfinite(value.y) &&
                    std::isfinite(value.z) && std::isfinite(value.w);
            };
            return std::isfinite(emitter.EmissionRate) && emitter.EmissionRate >= 0.0f &&
                std::isfinite(emitter.Lifetime) && emitter.Lifetime > 0.0f &&
                std::isfinite(emitter.Size) && emitter.Size > 0.0f && emitter.MaxParticles > 0 &&
                emitter.MaxParticles <= 100000 && finite3(emitter.Velocity) &&
                finite3(emitter.Acceleration) && finite4(emitter.StartColor) && finite4(emitter.EndColor);
        }
    }

    void ParticleSystem::RegisterSerializers()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            RegisterComponentSerializer(MakeComponentSerializer<ParticleEmitterComponent>(
                "ParticleEmitter", 1,
                [](const ParticleEmitterComponent& c, ComponentWriter& w, std::string&) {
                    w.Float("rate", c.EmissionRate);
                    w.Float("lifetime", c.Lifetime);
                    w.Float("size", c.Size);
                    w.Int("maximum", c.MaxParticles);
                    w.Vector3("velocity", c.Velocity);
                    w.Vector3("acceleration", c.Acceleration);
                    w.Float("startR", c.StartColor.r); w.Float("startG", c.StartColor.g);
                    w.Float("startB", c.StartColor.b); w.Float("startA", c.StartColor.a);
                    w.Float("endR", c.EndColor.r); w.Float("endG", c.EndColor.g);
                    w.Float("endB", c.EndColor.b); w.Float("endA", c.EndColor.a);
                    w.Bool("playing", c.Playing);
                    return true;
                },
                [](ParticleEmitterComponent& c, const ComponentReader& r, std::string& error) {
                    if (!r.Float("rate", c.EmissionRate) || !r.Float("lifetime", c.Lifetime) ||
                        !r.Float("size", c.Size) || !r.Int("maximum", c.MaxParticles) ||
                        !r.Vector3("velocity", c.Velocity) || !r.Vector3("acceleration", c.Acceleration) ||
                        !r.Float("startR", c.StartColor.r) || !r.Float("startG", c.StartColor.g) ||
                        !r.Float("startB", c.StartColor.b) || !r.Float("startA", c.StartColor.a) ||
                        !r.Float("endR", c.EndColor.r) || !r.Float("endG", c.EndColor.g) ||
                        !r.Float("endB", c.EndColor.b) || !r.Float("endA", c.EndColor.a) ||
                        !r.Bool("playing", c.Playing) || !r.Finish(error) || !Valid(c))
                    {
                        if (error.empty()) error = "Invalid particle emitter settings.";
                        return false;
                    }
                    return true;
                }));
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Particle Emitter",
                .Category = "Effects",
                .Order = 10,
                .CanAdd = [](const Registry& registry, Entity entity) {
                    return registry.IsAlive(entity) && !registry.Has<ParticleEmitterComponent>(entity);
                },
                .Add = [](Registry& registry, Entity entity) {
                    registry.Emplace<ParticleEmitterComponent>(entity);
                },
            });
        });
    }

    void ParticleSystem::Update(Scene& scene, float deltaSeconds)
    {
        if (!std::isfinite(deltaSeconds) || deltaSeconds <= 0.0f)
            return;
        const float dt = std::min(deltaSeconds, 0.25f);
        auto& registry = scene.GetRegistry();
        std::unordered_map<std::uint64_t, bool> active;
        registry.Each<ParticleEmitterComponent, Transform>([&](Entity entity,
                const ParticleEmitterComponent& emitter, const Transform&) {
            const std::uint64_t key = EntityKey(entity);
            active.emplace(key, true);
            EmitterState& state = m_Emitters[key];
            state.Particles.erase(std::remove_if(state.Particles.begin(), state.Particles.end(),
                [dt, &emitter](Particle& particle) {
                    particle.Age += dt;
                    if (particle.Age >= particle.Lifetime)
                        return true;
                    particle.Velocity += emitter.Acceleration * dt;
                    particle.Position += particle.Velocity * dt;
                    const float t = std::clamp(particle.Age / particle.Lifetime, 0.0f, 1.0f);
                    particle.Color = glm::mix(emitter.StartColor, emitter.EndColor, t);
                    return false;
                }), state.Particles.end());
            if (!emitter.Playing || !Valid(emitter))
                return;

            const std::size_t limit = emitter.MaxParticles;
            if (state.Particles.size() > limit)
                state.Particles.resize(limit);
            const float emission = state.SpawnFraction + emitter.EmissionRate * dt;
            const std::size_t requested = static_cast<std::size_t>(emission);
            state.SpawnFraction = emission - static_cast<float>(requested);
            const Math::Vector3 origin(scene.GetWorldTransform(entity)[3]);
            const std::size_t available = limit - state.Particles.size();
            const std::size_t count = std::min(requested, available);
            state.Particles.reserve(state.Particles.size() + count);
            for (std::size_t index = 0; index < count; ++index)
            {
                state.Particles.push_back({origin, emitter.Velocity, emitter.StartColor,
                    0.0f, emitter.Lifetime, emitter.Size});
            }
        });
        for (auto iterator = m_Emitters.begin(); iterator != m_Emitters.end();)
        {
            if (!active.contains(iterator->first))
                iterator = m_Emitters.erase(iterator);
            else
                ++iterator;
        }
    }

    const std::vector<Particle>& ParticleSystem::GetParticles(Entity emitter) const noexcept
    {
        static const std::vector<Particle> empty;
        const auto iterator = m_Emitters.find(EntityKey(emitter));
        return iterator == m_Emitters.end() ? empty : iterator->second.Particles;
    }
}
