#pragma once

#include "Components.h"

#include <Assets/Assets.h>
#include <ECS/ECS.h>
#include <Math/Math.h>

#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace Mofai
{
    // Writes a component payload as whitespace-separated key=percent-encoded tokens.
    class ComponentWriter
    {
    public:
        void Bool(std::string_view key, bool value)
        {
            Add(key, value ? "1" : "0");
        }

        template<typename T>
        void Int(std::string_view key, T value)
        {
            static_assert(std::is_integral_v<T>, "ComponentWriter::Int requires an integral type");
            Add(key, std::to_string(value));
        }

        void Float(std::string_view key, float value);
        void String(std::string_view key, std::string_view value);
        void AssetId(std::string_view key, const AssetId& value);
        void Vector3(std::string_view key, const Math::Vector3& value);
        void Quaternion(std::string_view key, const Math::Quaternion& value);

        [[nodiscard]] const std::string& GetPayload() const noexcept { return m_Payload; }

    private:
        void Add(std::string_view key, std::string value);

        std::string m_Payload;
    };

    // Parses a component payload produced by ComponentWriter. Unknown keys are rejected by Finish().
    class ComponentReader
    {
    public:
        [[nodiscard]] bool Parse(std::string_view payload, std::string& error);

        [[nodiscard]] bool Has(std::string_view key) const;
        [[nodiscard]] bool GetBool(std::string_view key, bool& out) const;
        [[nodiscard]] bool GetInt(std::string_view key, std::int64_t& out) const;
        [[nodiscard]] bool GetFloat(std::string_view key, float& out) const;
        [[nodiscard]] bool GetString(std::string_view key, std::string& out) const;
        [[nodiscard]] bool GetAssetId(std::string_view key, AssetId& out) const;
        [[nodiscard]] bool GetVector3(std::string_view key, Math::Vector3& out) const;
        [[nodiscard]] bool GetQuaternion(std::string_view key, Math::Quaternion& out) const;

        // Typed convenience overloads using defaults for optional fields.
        [[nodiscard]] bool Bool(std::string_view key, bool& out) const { return GetBool(key, out); }
        [[nodiscard]] bool Float(std::string_view key, float& out) const { return GetFloat(key, out); }
        [[nodiscard]] bool String(std::string_view key, std::string& out) const { return GetString(key, out); }

        template<typename T>
        [[nodiscard]] bool Int(std::string_view key, T& out) const
        {
            static_assert(std::is_integral_v<T>, "ComponentReader::Int requires an integral type");
            std::int64_t value = 0;
            if (!GetInt(key, value))
                return false;
            if constexpr (std::is_unsigned_v<T>)
            {
                if (value < 0)
                    return false;
                if (static_cast<std::uint64_t>(value) >
                    static_cast<std::uint64_t>((std::numeric_limits<T>::max)()))
                    return false;
            }
            else
            {
                if (value < static_cast<std::int64_t>((std::numeric_limits<T>::min)()) ||
                    value > static_cast<std::int64_t>((std::numeric_limits<T>::max)()))
                    return false;
            }
            out = static_cast<T>(value);
            return true;
        }

        [[nodiscard]] bool AssetId(std::string_view key, Mofai::AssetId& out) const { return GetAssetId(key, out); }
        [[nodiscard]] bool Vector3(std::string_view key, Math::Vector3& out) const { return GetVector3(key, out); }
        [[nodiscard]] bool Quaternion(std::string_view key, Math::Quaternion& out) const { return GetQuaternion(key, out); }

        // Returns true when every key in the payload was read.
        [[nodiscard]] bool Finish(std::string& error) const;
        [[nodiscard]] const std::string& GetLastError() const noexcept { return m_Error; }

    private:
        [[nodiscard]] const std::string* Find(std::string_view key) const;

        std::map<std::string, std::string> m_Entries;
        mutable std::set<std::string> m_Used;
        mutable std::string m_Error;
    };

    struct ComponentSerializer
    {
        std::string Name;
        std::uint32_t Version = 1;
        // Returns false with an empty error when the entity does not have this component.
        std::function<bool(const Registry&, Entity, ComponentWriter&, std::string&)> Save;
        std::function<bool(Registry&, Entity, const ComponentReader&, std::string&)> Load;
        std::function<void(Registry&, Entity)> Remove;
    };

    // Component serializers are global type metadata shared by every Scene instance.
    void RegisterComponentSerializer(ComponentSerializer serializer);
    [[nodiscard]] const ComponentSerializer* FindComponentSerializer(std::string_view name);
    // Returns registered serializers ordered by name. Pointers remain valid while no new serializer is registered.
    [[nodiscard]] std::vector<const ComponentSerializer*> GetComponentSerializers();

    // Percent-encoding used for scene names and component payload tokens.
    [[nodiscard]] std::string EncodeComponentString(std::string_view text);
    [[nodiscard]] bool DecodeComponentString(std::string_view encoded, std::string& out, std::string& error);

    template<typename T>
    ComponentSerializer MakeComponentSerializer(
        std::string name,
        std::uint32_t version,
        std::function<bool(const T&, ComponentWriter&, std::string&)> save,
        std::function<bool(T&, const ComponentReader&, std::string&)> load)
    {
        ComponentSerializer serializer;
        serializer.Name = std::move(name);
        serializer.Version = version;
        serializer.Save = [save = std::move(save)](const Registry& registry, Entity entity, ComponentWriter& writer, std::string& error) {
            if (!registry.Has<T>(entity))
                return false;
            return save(registry.Get<T>(entity), writer, error);
        };
        serializer.Load = [load = std::move(load)](Registry& registry, Entity entity, const ComponentReader& reader, std::string& error) {
            T value{};
            if (!load(value, reader, error))
                return false;
            if (registry.Has<T>(entity))
                registry.Remove<T>(entity);
            registry.Emplace<T>(entity, std::move(value));
            return true;
        };
        serializer.Remove = [](Registry& registry, Entity entity) {
            if (registry.IsAlive(entity) && registry.Has<T>(entity))
                registry.Remove<T>(entity);
        };
        return serializer;
    }
}
