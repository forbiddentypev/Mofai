#include "AudioSystem.h"

#include <Scene/ComponentRegistry.h>

#include <mutex>

#include <AL/al.h>
#include <AL/alc.h>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <map>
#include <set>

namespace Mofai
{
    namespace
    {
        std::uint64_t Key(Entity e) { return (std::uint64_t(e.GetGeneration()) << 32) | e.GetIndex(); }
        bool Valid(const AudioSourceComponent& s)
        {
            return std::isfinite(s.Volume) && s.Volume >= 0 && std::isfinite(s.Pitch) && s.Pitch > 0 &&
                std::isfinite(s.ReferenceDistance) && s.ReferenceDistance > 0 &&
                std::isfinite(s.MaxDistance) && s.MaxDistance >= s.ReferenceDistance &&
                std::isfinite(s.Rolloff) && s.Rolloff >= 0;
        }
    }

    struct AudioSystem::Impl
    {
        struct Source { ALuint Id = 0; ResourceHandle Clip; AssetId Asset; AudioPlayback Last = AudioPlayback::Stopped; bool Suspended = false; };
        struct Buffer { ALuint Id = 0; std::size_t References = 0; };
        ALCdevice* Device = nullptr;
        ALCcontext* Context = nullptr;
        ResourceManager* Resources = nullptr;
        std::map<std::uint64_t, Source> Sources;
        std::map<std::uint64_t, Buffer> Buffers;

        void Remove(Source& source)
        {
            if (source.Id) { alSourceStop(source.Id); alDeleteSources(1, &source.Id); }
            if (source.Clip)
            {
                auto it = Buffers.find(source.Clip.Id);
                if (it != Buffers.end() && --it->second.References == 0)
                {
                    alDeleteBuffers(1, &it->second.Id);
                    Buffers.erase(it);
                }
                if (Resources) Resources->Release(source.Clip);
            }
            source = {};
        }
    };

    AudioSystem::AudioSystem() = default;
    AudioSystem::~AudioSystem() { Shutdown(); }

    bool AudioSystem::Initialize(std::string* error)
    {
        if (error) error->clear();
        if (m_Impl) { if (error) *error = "Audio is already initialized."; return false; }
        auto state = std::make_unique<Impl>();
        state->Device = alcOpenDevice(nullptr);
        if (state->Device) state->Context = alcCreateContext(state->Device, nullptr);
        if (!state->Context || !alcMakeContextCurrent(state->Context))
        {
            if (state->Context) alcDestroyContext(state->Context);
            if (state->Device) alcCloseDevice(state->Device);
            if (error) *error = "Could not open the OpenAL audio device or context.";
            return false;
        }
        alDistanceModel(AL_INVERSE_DISTANCE_CLAMPED);
        m_Impl = std::move(state);
        RegisterSerializers();
        return true;
    }

    void AudioSystem::Shutdown() noexcept
    {
        if (!m_Impl) return;
        alcMakeContextCurrent(m_Impl->Context);
        for (auto& [key, source] : m_Impl->Sources) { (void)key; m_Impl->Remove(source); }
        alcMakeContextCurrent(nullptr);
        alcDestroyContext(m_Impl->Context);
        alcCloseDevice(m_Impl->Device);
        m_Impl.reset();
    }

    void AudioSystem::SetPaused(bool paused)
    {
        if (!m_Impl || !alcMakeContextCurrent(m_Impl->Context)) return;
        for (auto& [key, source] : m_Impl->Sources)
        {
            (void)key;
            if (!source.Id) continue;
            if (paused)
            {
                ALint state = AL_INITIAL;
                alGetSourcei(source.Id, AL_SOURCE_STATE, &state);
                if (state == AL_PLAYING) { alSourcePause(source.Id); source.Suspended = true; }
            }
            else if (source.Suspended)
            {
                alSourcePlay(source.Id);
                source.Suspended = false;
            }
        }
    }

    bool AudioSystem::Update(Scene& scene, ResourceManager& resources, std::string* error)
    {
        if (error) error->clear();
        if (!m_Impl || !alcMakeContextCurrent(m_Impl->Context))
        { if (error) *error = "Audio context is unavailable."; return false; }
        auto& state = *m_Impl;
        if (state.Resources && state.Resources != &resources)
        { if (error) *error = "Audio resources cannot change while sources are active."; return false; }
        state.Resources = &resources;
        std::set<std::uint64_t> active;
        bool ok = true;
        auto& registry = scene.GetRegistry();
        Math::Matrix4 listener{1};
        bool foundListener = false;
        registry.Each<AudioListenerComponent, Transform>([&](Entity e, const auto& l, const auto&) {
            if (l.Primary && !foundListener) { listener = scene.GetWorldTransform(e); foundListener = true; }
        });
        const Math::Vector3 lp = Math::Vector3(listener[3]);
        const Math::Vector3 forward = glm::normalize(-Math::Vector3(listener[2]));
        const Math::Vector3 up = glm::normalize(Math::Vector3(listener[1]));
        const ALfloat orientation[]{forward.x, forward.y, forward.z, up.x, up.y, up.z};
        alListener3f(AL_POSITION, lp.x, lp.y, lp.z);
        alListenerfv(AL_ORIENTATION, orientation);
        registry.Each<AudioSourceComponent, Transform>([&](Entity e, AudioSourceComponent& c, const Transform&) {
            const auto key = Key(e);
            active.insert(key);
            auto& source = state.Sources[key];
            if (source.Asset != c.Clip || !c.Clip.IsValid())
            {
                state.Remove(source);
                source.Asset = c.Clip;
            }
            if (!c.Clip.IsValid()) return;
            if (!Valid(c)) { ok = false; if (error) *error = "Invalid audio source parameters."; return; }
            if (!source.Id)
            {
                source.Clip = resources.LoadAsset<AudioData>(c.Clip, error);
                const auto* data = resources.Get<AudioData>(source.Clip);
                if (!data) { source.Clip = {}; ok = false; return; }
                auto [it, inserted] = state.Buffers.try_emplace(source.Clip.Id);
                auto& buffer = it->second;
                if (inserted)
                {
                    alGenBuffers(1, &buffer.Id);
                    alBufferData(buffer.Id, data->Channels == 1 ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16,
                        data->Samples.data(), static_cast<ALsizei>(data->Samples.size()*sizeof(std::int16_t)), data->SampleRate);
                }
                ++buffer.References;
                alGenSources(1, &source.Id);
                alSourcei(source.Id, AL_BUFFER, static_cast<ALint>(buffer.Id));
                if (alGetError() != AL_NO_ERROR)
                { state.Remove(source); ok = false; if (error) *error = "Could not create OpenAL source or buffer."; return; }
            }
            const auto world = scene.GetWorldTransform(e);
            const auto pos = Math::Vector3(world[3]);
            alSource3f(source.Id, AL_POSITION, c.Spatial ? pos.x : 0, c.Spatial ? pos.y : 0, c.Spatial ? pos.z : 0);
            alSourcei(source.Id, AL_SOURCE_RELATIVE, c.Spatial ? AL_FALSE : AL_TRUE);
            alSourcef(source.Id, AL_GAIN, c.Volume);
            alSourcef(source.Id, AL_PITCH, c.Pitch);
            alSourcei(source.Id, AL_LOOPING, c.Loop ? AL_TRUE : AL_FALSE);
            alSourcef(source.Id, AL_REFERENCE_DISTANCE, c.ReferenceDistance);
            alSourcef(source.Id, AL_MAX_DISTANCE, c.MaxDistance);
            alSourcef(source.Id, AL_ROLLOFF_FACTOR, c.Rolloff);
            if (source.Last != c.Playback)
            {
                if (c.Playback == AudioPlayback::Playing) alSourcePlay(source.Id);
                else if (c.Playback == AudioPlayback::Paused) alSourcePause(source.Id);
                else alSourceStop(source.Id);
                source.Last = c.Playback;
            }
            ALint playback = AL_INITIAL;
            alGetSourcei(source.Id, AL_SOURCE_STATE, &playback);
            if (source.Last == AudioPlayback::Playing && playback == AL_STOPPED)
                source.Last = c.Playback = AudioPlayback::Stopped;
        });
        for (auto it = state.Sources.begin(); it != state.Sources.end();)
            if (!active.contains(it->first)) { state.Remove(it->second); it = state.Sources.erase(it); }
            else ++it;
        if (alGetError() != AL_NO_ERROR) { ok = false; if (error) *error = "OpenAL source update failed."; }
        return ok;
    }

    void AudioSystem::RegisterSerializers()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            RegisterComponentSerializer(MakeComponentSerializer<AudioSourceComponent>("AudioSource", 1,
                [](const auto& c, ComponentWriter& w, std::string&) {
                    w.AssetId("clip", c.Clip); w.Float("volume", c.Volume); w.Float("pitch", c.Pitch);
                    w.Bool("loop", c.Loop); w.Bool("spatial", c.Spatial); w.Float("reference", c.ReferenceDistance);
                    w.Float("maximum", c.MaxDistance); w.Float("rolloff", c.Rolloff); return true;
                },
                [](auto& c, const ComponentReader& r, std::string& error) {
                    if (!r.AssetId("clip", c.Clip) || !r.Float("volume", c.Volume) || !r.Float("pitch", c.Pitch) ||
                        !r.Bool("loop", c.Loop) || !r.Bool("spatial", c.Spatial) || !r.Float("reference", c.ReferenceDistance) ||
                        !r.Float("maximum", c.MaxDistance) || !r.Float("rolloff", c.Rolloff) || !r.Finish(error) || !Valid(c))
                    { if (error.empty()) error = "Invalid audio source."; return false; }
                    return true;
                }));
            RegisterComponentSerializer(MakeComponentSerializer<AudioListenerComponent>("AudioListener", 1,
                [](const auto& c, ComponentWriter& w, std::string&) { w.Bool("primary", c.Primary); return true; },
                [](auto& c, const ComponentReader& r, std::string& error) { return r.Bool("primary", c.Primary) && r.Finish(error); }));
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Audio Source",
                .Category = "Audio",
                .Order = 10,
                .CanAdd = [](const Registry& registry, Entity entity) {
                    return registry.IsAlive(entity) && !registry.Has<AudioSourceComponent>(entity);
                },
                .Add = [](Registry& registry, Entity entity) {
                    registry.Emplace<AudioSourceComponent>(entity);
                },
            });
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Audio Listener",
                .Category = "Audio",
                .Order = 20,
                .CanAdd = [](const Registry& registry, Entity entity) {
                    return registry.IsAlive(entity) && !registry.Has<AudioListenerComponent>(entity);
                },
                .Add = [](Registry& registry, Entity entity) {
                    registry.Emplace<AudioListenerComponent>(entity);
                },
            });
        });
    }
}
