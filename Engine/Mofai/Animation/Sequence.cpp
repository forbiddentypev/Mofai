#include "Sequence.h"

#include <Scene/Components.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace Mofai
{
    namespace
    {
        std::string_view TrackTypeToString(SequenceTrackType type) noexcept
        {
            switch (type)
            {
                case SequenceTrackType::Camera: return "camera";
                case SequenceTrackType::Audio: return "audio";
                default: return "transform";
            }
        }

        SequenceTrackType ParseTrackType(std::string_view text) noexcept
        {
            if (text == "camera") return SequenceTrackType::Camera;
            if (text == "audio") return SequenceTrackType::Audio;
            return SequenceTrackType::Transform;
        }

        std::string_view InterpToString(SequenceInterpolation interp) noexcept
        {
            switch (interp)
            {
                case SequenceInterpolation::Step: return "step";
                case SequenceInterpolation::Smooth: return "smooth";
                default: return "linear";
            }
        }

        SequenceInterpolation ParseInterp(std::string_view text) noexcept
        {
            if (text == "step") return SequenceInterpolation::Step;
            if (text == "smooth") return SequenceInterpolation::Smooth;
            return SequenceInterpolation::Linear;
        }

        float ApplyInterpolation(float t, SequenceInterpolation interp) noexcept
        {
            t = std::clamp(t, 0.0f, 1.0f);
            if (interp == SequenceInterpolation::Step)
                return 0.0f;
            if (interp == SequenceInterpolation::Smooth)
                return t * t * (3.0f - 2.0f * t);
            return t;
        }

        std::string SanitizeToken(std::string value)
        {
            for (char& ch : value)
            {
                if (ch == '\n' || ch == '\r' || ch == '|')
                    ch = ' ';
            }
            return value;
        }

        std::vector<std::string> SplitPipe(std::string_view line)
        {
            std::vector<std::string> parts;
            std::size_t start = 0;
            while (start <= line.size())
            {
                const std::size_t sep = line.find('|', start);
                if (sep == std::string_view::npos)
                {
                    parts.emplace_back(line.substr(start));
                    break;
                }
                parts.emplace_back(line.substr(start, sep - start));
                start = sep + 1;
            }
            return parts;
        }
    }

    SequenceTrack& CinematicSequence::AddTrack(
        SequenceTrackType type,
        std::string name,
        std::string targetEntityName)
    {
        SequenceTrack track;
        track.Id = m_NextId++;
        track.Type = type;
        track.Name = std::move(name);
        track.TargetEntityName = std::move(targetEntityName);
        Tracks.push_back(std::move(track));
        return Tracks.back();
    }

    bool CinematicSequence::RemoveTrack(std::uint64_t trackId)
    {
        auto it = std::find_if(Tracks.begin(), Tracks.end(),
            [&](const SequenceTrack& track) { return track.Id == trackId; });
        if (it == Tracks.end())
            return false;
        Tracks.erase(it);
        return true;
    }

    SequenceTrack* CinematicSequence::FindTrack(std::uint64_t trackId) noexcept
    {
        auto it = std::find_if(Tracks.begin(), Tracks.end(),
            [&](const SequenceTrack& track) { return track.Id == trackId; });
        return it == Tracks.end() ? nullptr : &(*it);
    }

    const SequenceTrack* CinematicSequence::FindTrack(std::uint64_t trackId) const noexcept
    {
        auto it = std::find_if(Tracks.begin(), Tracks.end(),
            [&](const SequenceTrack& track) { return track.Id == trackId; });
        return it == Tracks.end() ? nullptr : &(*it);
    }

    SequenceClip& CinematicSequence::AddClip(
        SequenceTrack& track,
        std::string name,
        float startTime,
        float duration)
    {
        SequenceClip clip;
        clip.Id = m_NextId++;
        clip.Name = std::move(name);
        clip.StartTime = std::max(0.0f, startTime);
        clip.Duration = std::max(0.1f, duration);
        track.Clips.push_back(std::move(clip));
        return track.Clips.back();
    }

    SequenceKeyframe& CinematicSequence::AddKeyframe(
        SequenceTrack& track,
        SequenceKeyframe keyframe)
    {
        if (keyframe.Id == 0)
            keyframe.Id = m_NextId++;
        else
            EnsureNextIdAfter(keyframe.Id);
        keyframe.Time = std::clamp(keyframe.Time, 0.0f, std::max(0.1f, Duration));
        track.Keyframes.push_back(std::move(keyframe));
        std::sort(track.Keyframes.begin(), track.Keyframes.end(),
            [](const SequenceKeyframe& a, const SequenceKeyframe& b) { return a.Time < b.Time; });
        return track.Keyframes.back();
    }

    SequenceEvaluationSample CinematicSequence::SampleTrack(
        const SequenceTrack& track,
        float time) noexcept
    {
        SequenceEvaluationSample sample;
        if (track.Muted || track.Keyframes.empty())
            return sample;

        std::vector<const SequenceKeyframe*> sorted;
        sorted.reserve(track.Keyframes.size());
        for (const SequenceKeyframe& key : track.Keyframes)
            sorted.push_back(&key);
        std::sort(sorted.begin(), sorted.end(),
            [](const SequenceKeyframe* a, const SequenceKeyframe* b) { return a->Time < b->Time; });

        sample.Valid = true;
        if (time <= sorted.front()->Time || sorted.size() == 1)
        {
            sample.Position = sorted.front()->Position;
            sample.RotationDegrees = sorted.front()->RotationDegrees;
            sample.Scale = sorted.front()->Scale;
            sample.FovDegrees = sorted.front()->FovDegrees;
            return sample;
        }
        if (time >= sorted.back()->Time)
        {
            sample.Position = sorted.back()->Position;
            sample.RotationDegrees = sorted.back()->RotationDegrees;
            sample.Scale = sorted.back()->Scale;
            sample.FovDegrees = sorted.back()->FovDegrees;
            return sample;
        }

        for (std::size_t i = 0; i + 1 < sorted.size(); ++i)
        {
            const SequenceKeyframe& a = *sorted[i];
            const SequenceKeyframe& b = *sorted[i + 1];
            if (time >= a.Time && time <= b.Time)
            {
                const float span = std::max(1e-6f, b.Time - a.Time);
                const float alpha = ApplyInterpolation((time - a.Time) / span, a.Interpolation);
                sample.Position = glm::mix(a.Position, b.Position, alpha);
                sample.RotationDegrees = glm::mix(a.RotationDegrees, b.RotationDegrees, alpha);
                sample.Scale = glm::mix(a.Scale, b.Scale, alpha);
                sample.FovDegrees = a.FovDegrees + (b.FovDegrees - a.FovDegrees) * alpha;
                return sample;
            }
        }
        return sample;
    }

    void CinematicSequence::Evaluate(Scene& scene, float time) const
    {
        auto& registry = scene.GetRegistry();
        for (const SequenceTrack& track : Tracks)
        {
            if (track.Muted || track.TargetEntityName.empty() || track.Type == SequenceTrackType::Audio)
                continue;
            const SequenceEvaluationSample sample = SampleTrack(track, time);
            if (!sample.Valid)
                continue;

            registry.Each<NameComponent, Transform>([&](Entity entity, NameComponent& name, Transform& transform) {
                if (name.Value != track.TargetEntityName)
                    return;
                transform.Position = sample.Position;
                transform.Rotation = Math::Quaternion(glm::radians(sample.RotationDegrees));
                transform.Scale = sample.Scale;
                if (track.Type == SequenceTrackType::Camera && registry.Has<CameraComponent>(entity))
                    registry.Get<CameraComponent>(entity).VerticalFovDegrees =
                        std::clamp(sample.FovDegrees, 5.0f, 170.0f);
            });
        }
    }

    std::string CinematicSequence::Serialize() const
    {
        std::ostringstream out;
        out << std::setprecision(7);
        out << "mofai_sequence 1\n";
        out << "name|" << SanitizeToken(Name) << '\n';
        out << "duration|" << Duration << '\n';
        out << "fps|" << FrameRate << '\n';
        for (const SequenceTrack& track : Tracks)
        {
            out << "track|" << track.Id << '|' << TrackTypeToString(track.Type) << '|'
                << SanitizeToken(track.Name) << '|' << SanitizeToken(track.TargetEntityName) << '|'
                << (track.Muted ? 1 : 0) << '\n';
            for (const SequenceClip& clip : track.Clips)
            {
                out << "clip|" << clip.Id << '|' << SanitizeToken(clip.Name) << '|'
                    << clip.StartTime << '|' << clip.Duration << '|'
                    << SanitizeToken(clip.AudioAssetPath) << '|' << clip.Volume << '\n';
            }
            for (const SequenceKeyframe& kf : track.Keyframes)
            {
                out << "key|" << kf.Id << '|' << kf.Time << '|'
                    << kf.Position.x << '|' << kf.Position.y << '|' << kf.Position.z << '|'
                    << kf.RotationDegrees.x << '|' << kf.RotationDegrees.y << '|' << kf.RotationDegrees.z << '|'
                    << kf.Scale.x << '|' << kf.Scale.y << '|' << kf.Scale.z << '|'
                    << kf.FovDegrees << '|' << InterpToString(kf.Interpolation) << '\n';
            }
        }
        return out.str();
    }

    bool CinematicSequence::Deserialize(std::string_view text, std::string* error)
    {
        if (error)
            error->clear();
        CinematicSequence parsed;
        SequenceTrack* activeTrack = nullptr;

        std::size_t start = 0;
        bool sawHeader = false;
        while (start <= text.size())
        {
            const std::size_t end = text.find('\n', start);
            std::string line{text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start)};
            start = end == std::string_view::npos ? text.size() + 1 : end + 1;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            if (line.empty())
                continue;
            if (!sawHeader)
            {
                if (line != "mofai_sequence 1")
                {
                    if (error) *error = "Unsupported or invalid sequence file header.";
                    return false;
                }
                sawHeader = true;
                continue;
            }
            const auto parts = SplitPipe(line);
            if (parts.empty())
                continue;
            try
            {
                if (parts[0] == "name" && parts.size() >= 2)
                    parsed.Name = parts[1];
                else if (parts[0] == "duration" && parts.size() >= 2)
                    parsed.Duration = std::max(0.1f, std::stof(parts[1]));
                else if (parts[0] == "fps" && parts.size() >= 2)
                    parsed.FrameRate = std::max(1.0f, std::stof(parts[1]));
                else if (parts[0] == "track" && parts.size() >= 6)
                {
                    SequenceTrack track;
                    track.Id = std::stoull(parts[1]);
                    track.Type = ParseTrackType(parts[2]);
                    track.Name = parts[3];
                    track.TargetEntityName = parts[4];
                    track.Muted = parts[5] == "1";
                    parsed.EnsureNextIdAfter(track.Id);
                    parsed.Tracks.push_back(std::move(track));
                    activeTrack = &parsed.Tracks.back();
                }
                else if (parts[0] == "clip" && parts.size() >= 7 && activeTrack)
                {
                    SequenceClip clip;
                    clip.Id = std::stoull(parts[1]);
                    clip.Name = parts[2];
                    clip.StartTime = std::max(0.0f, std::stof(parts[3]));
                    clip.Duration = std::max(0.1f, std::stof(parts[4]));
                    clip.AudioAssetPath = parts[5];
                    clip.Volume = std::clamp(std::stof(parts[6]), 0.0f, 2.0f);
                    parsed.EnsureNextIdAfter(clip.Id);
                    activeTrack->Clips.push_back(std::move(clip));
                }
                else if (parts[0] == "key" && parts.size() >= 14 && activeTrack)
                {
                    SequenceKeyframe kf;
                    kf.Id = std::stoull(parts[1]);
                    kf.Time = std::max(0.0f, std::stof(parts[2]));
                    kf.Position = {std::stof(parts[3]), std::stof(parts[4]), std::stof(parts[5])};
                    kf.RotationDegrees = {std::stof(parts[6]), std::stof(parts[7]), std::stof(parts[8])};
                    kf.Scale = {std::stof(parts[9]), std::stof(parts[10]), std::stof(parts[11])};
                    kf.FovDegrees = std::stof(parts[12]);
                    kf.Interpolation = ParseInterp(parts[13]);
                    parsed.EnsureNextIdAfter(kf.Id);
                    activeTrack->Keyframes.push_back(std::move(kf));
                }
            }
            catch (const std::exception& ex)
            {
                if (error) *error = std::string{"Malformed sequence record: "} + ex.what();
                return false;
            }
        }
        if (!sawHeader)
        {
            if (error) *error = "Sequence file is empty.";
            return false;
        }
        *this = std::move(parsed);
        return true;
    }

    bool CinematicSequence::SaveToFile(const std::filesystem::path& path, std::string* error) const
    {
        std::error_code ec;
        if (!path.parent_path().empty())
            std::filesystem::create_directories(path.parent_path(), ec);
        if (ec)
        {
            if (error) *error = ec.message();
            return false;
        }
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out)
        {
            if (error) *error = "Could not open sequence file for writing: " + path.string();
            return false;
        }
        const std::string data = Serialize();
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        if (!out.good())
        {
            if (error) *error = "Failed writing sequence file: " + path.string();
            return false;
        }
        return true;
    }

    bool CinematicSequence::LoadFromFile(const std::filesystem::path& path, std::string* error)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
        {
            if (error) *error = "Could not open sequence file: " + path.string();
            return false;
        }
        std::ostringstream ss;
        ss << in.rdbuf();
        return Deserialize(ss.str(), error);
    }
}
