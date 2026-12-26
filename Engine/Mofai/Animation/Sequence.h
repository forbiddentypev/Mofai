#pragma once

#include <Math/Math.h>
#include <Scene/Scene.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai
{
    enum class SequenceTrackType : std::uint8_t
    {
        Camera,
        Transform,
        Audio
    };

    enum class SequenceInterpolation : std::uint8_t
    {
        Linear,
        Step,
        Smooth
    };

    struct SequenceKeyframe
    {
        std::uint64_t Id = 0;
        float Time = 0.0f;
        Math::Vector3 Position{0.0f};
        Math::Vector3 RotationDegrees{0.0f};
        Math::Vector3 Scale{1.0f};
        float FovDegrees = 60.0f;
        SequenceInterpolation Interpolation = SequenceInterpolation::Linear;
    };

    struct SequenceClip
    {
        std::uint64_t Id = 0;
        std::string Name;
        float StartTime = 0.0f;
        float Duration = 2.0f;
        std::string AudioAssetPath;
        float Volume = 1.0f;
    };

    struct SequenceTrack
    {
        std::uint64_t Id = 0;
        std::string Name;
        SequenceTrackType Type = SequenceTrackType::Transform;
        std::string TargetEntityName;
        bool Muted = false;
        std::vector<SequenceClip> Clips;
        std::vector<SequenceKeyframe> Keyframes;
    };

    struct SequenceEvaluationSample
    {
        bool Valid = false;
        Math::Vector3 Position{0.0f};
        Math::Vector3 RotationDegrees{0.0f};
        Math::Vector3 Scale{1.0f};
        float FovDegrees = 60.0f;
    };

    // Runtime-serializable cinematic sequence (.mofaisec format, version 1).
    class CinematicSequence
    {
    public:
        std::string Name = "MainSequence";
        float Duration = 6.0f;
        float FrameRate = 60.0f;
        std::vector<SequenceTrack> Tracks;

        SequenceTrack& AddTrack(SequenceTrackType type, std::string name, std::string targetEntityName = {});
        bool RemoveTrack(std::uint64_t trackId);
        [[nodiscard]] SequenceTrack* FindTrack(std::uint64_t trackId) noexcept;
        [[nodiscard]] const SequenceTrack* FindTrack(std::uint64_t trackId) const noexcept;
        SequenceClip& AddClip(SequenceTrack& track, std::string name, float startTime, float duration);
        SequenceKeyframe& AddKeyframe(SequenceTrack& track, SequenceKeyframe keyframe);

        [[nodiscard]] static SequenceEvaluationSample SampleTrack(
            const SequenceTrack& track,
            float time) noexcept;

        // Evaluates Camera and Transform tracks against matching named entities in scene.
        void Evaluate(Scene& scene, float time) const;

        [[nodiscard]] std::string Serialize() const;
        [[nodiscard]] bool Deserialize(std::string_view text, std::string* error = nullptr);
        [[nodiscard]] bool SaveToFile(const std::filesystem::path& path, std::string* error = nullptr) const;
        [[nodiscard]] bool LoadFromFile(const std::filesystem::path& path, std::string* error = nullptr);

        void EnsureNextIdAfter(std::uint64_t id) noexcept
        {
            if (id >= m_NextId)
                m_NextId = id + 1;
        }

    private:
        std::uint64_t m_NextId = 1;
    };
}
