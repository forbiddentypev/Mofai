#include "Scene.h"

#include "CameraUtils.h"
#include "ComponentRegistry.h"
#include <Scripting/Script.h>

#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <mutex>
#include <sstream>
#include <string_view>
#include <system_error>
#include <unordered_map>

namespace Mofai
{
    namespace
    {
        constexpr std::string_view SceneSignature = "MF_SCENE";
        constexpr std::string_view LegacySceneSignature = "ARTNAE_SCENE";
        constexpr std::uint32_t SceneFormatVersion = 2;
        constexpr std::uint32_t MinimumSupportedVersion = 1;
        constexpr std::size_t NoParent = std::numeric_limits<std::size_t>::max();

        struct EntityRecord
        {
            std::size_t Parent = NoParent;
            Transform LocalTransform;
            std::string Name;
            bool HasName = false;
        };

        struct ComponentRecord
        {
            std::size_t Entity = 0;
            std::string Name;
            std::uint32_t Version = 0;
            std::string Payload;
        };

        std::uint64_t EntityKey(Entity entity) noexcept
        {
            return (static_cast<std::uint64_t>(entity.GetIndex()) << 32) | entity.GetGeneration();
        }

        bool IsFinite(const Transform& transform) noexcept
        {
            return std::isfinite(transform.Position.x) && std::isfinite(transform.Position.y) &&
                std::isfinite(transform.Position.z) && std::isfinite(transform.Rotation.x) &&
                std::isfinite(transform.Rotation.y) && std::isfinite(transform.Rotation.z) &&
                std::isfinite(transform.Rotation.w) && std::isfinite(transform.Scale.x) &&
                std::isfinite(transform.Scale.y) && std::isfinite(transform.Scale.z);
        }

        bool ValidateHierarchy(const std::vector<EntityRecord>& records)
        {
            std::vector<std::uint8_t> state(records.size(), 0);
            std::vector<std::size_t> path;
            for (std::size_t start = 0; start < records.size(); ++start)
            {
                if (state[start] == 2)
                    continue;
                path.clear();
                std::size_t current = start;
                while (current != NoParent && state[current] == 0)
                {
                    state[current] = 1;
                    path.push_back(current);
                    current = records[current].Parent;
                }
                if (current != NoParent && state[current] == 1)
                    return false;
                for (const std::size_t visited : path)
                    state[visited] = 2;
            }
            return true;
        }

        void AddWarning(std::vector<std::string>* warnings, std::string message)
        {
            if (warnings)
                warnings->push_back(std::move(message));
        }
    }

    // Registers the scene-owned components once. Runtime systems register their own components.
    void RegisterSceneComponentSerializers()
    {
        static std::once_flag once;
        std::call_once(once, [] {
            RegisterComponentSerializer(MakeComponentSerializer<CameraComponent>(
                "Camera",
                1,
                [](const CameraComponent& camera, ComponentWriter& writer, std::string&) {
                    writer.Bool("orthographic", camera.Orthographic);
                    writer.Bool("primary", camera.Primary);
                    writer.Float("verticalFov", camera.VerticalFovDegrees);
                    writer.Float("orthographicHeight", camera.OrthographicHeight);
                    writer.Float("nearPlane", camera.NearPlane);
                    writer.Float("farPlane", camera.FarPlane);
                    return true;
                },
                [](CameraComponent& camera, const ComponentReader& reader, std::string& error) {
                    if (!reader.Bool("orthographic", camera.Orthographic) ||
                        !reader.Bool("primary", camera.Primary) ||
                        !reader.Float("verticalFov", camera.VerticalFovDegrees) ||
                        !reader.Float("orthographicHeight", camera.OrthographicHeight) ||
                        !reader.Float("nearPlane", camera.NearPlane) ||
                        !reader.Float("farPlane", camera.FarPlane))
                    {
                        error = "Camera component is missing or has invalid fields.";
                        return false;
                    }
                    if (!reader.Finish(error))
                        return false;
                    if (!std::isfinite(camera.VerticalFovDegrees) ||
                        !std::isfinite(camera.OrthographicHeight) ||
                        !std::isfinite(camera.NearPlane) || !std::isfinite(camera.FarPlane) ||
                        camera.VerticalFovDegrees <= 0.0f || camera.VerticalFovDegrees >= 180.0f ||
                        camera.OrthographicHeight <= 0.0f || camera.NearPlane <= 0.0f ||
                        camera.FarPlane <= camera.NearPlane)
                    {
                        error = "Camera component contains invalid projection values.";
                        return false;
                    }
                    return true;
                }));
            RegisterComponentSerializer(MakeComponentSerializer<SceneInstanceComponent>(
                "SceneInstance",
                1,
                [](const SceneInstanceComponent& instance, ComponentWriter& writer, std::string&) {
                    writer.String("sourceScene", instance.SourceScene);
                    writer.String("instanceId", instance.InstanceId);
                    writer.Bool("autoRefresh", instance.AutoRefresh);
                    writer.Bool("wrapperRoot", instance.WrapperRoot);
                    return true;
                },
                [](SceneInstanceComponent& instance, const ComponentReader& reader, std::string& error) {
                    if (!reader.String("sourceScene", instance.SourceScene) ||
                        !reader.String("instanceId", instance.InstanceId) ||
                        !reader.Bool("autoRefresh", instance.AutoRefresh))
                    {
                        error = "SceneInstance component is missing or has invalid fields.";
                        return false;
                    }
                    if (reader.Has("wrapperRoot") && !reader.Bool("wrapperRoot", instance.WrapperRoot))
                    {
                        error = "SceneInstance component has an invalid wrapperRoot field.";
                        return false;
                    }
                    if (!reader.Finish(error))
                        return false;
                    if (instance.SourceScene.empty())
                    {
                        error = "SceneInstance component has an empty source scene.";
                        return false;
                    }
                    return true;
                }));
            RegisterComponentDescriptor(ComponentDescriptor{
                .Name = "Camera",
                .Category = "General",
                .Order = 10,
                .CanAdd = [](const Registry& registry, Entity entity) {
                    return registry.IsAlive(entity) && !registry.Has<CameraComponent>(entity);
                },
                .Add = [](Registry& registry, Entity entity) {
                    CameraComponent camera;
                    bool hasPrimary = false;
                    registry.Each<CameraComponent>([&hasPrimary](Entity, const CameraComponent& existing) {
                        if (existing.Primary)
                            hasPrimary = true;
                    });
                    camera.Primary = !hasPrimary;
                    registry.Emplace<CameraComponent>(entity, camera);
                },
            });
        });
    }

    bool Scene::SaveToFile(const std::filesystem::path& file, std::string* error) const
    {
        std::ostringstream contents;
        if (!Save(contents, error)) return false;
        std::filesystem::path temporaryPath = file;
        temporaryPath += ".tmp";
        std::filesystem::path backupPath = file;
        backupPath += ".bak";

        std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
        if (!output) {
            if (error) *error = "Could not open temporary scene file for writing: " + temporaryPath.string();
            return false;
        }
        output << contents.str();
        output.flush();
        if (!output) {
            output.close();
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
            if (error) *error = "Could not write temporary scene file: " + temporaryPath.string();
            return false;
        }
        output.close();
        if (!output) {
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
            if (error) *error = "Could not close temporary scene file: " + temporaryPath.string();
            return false;
        }

        std::error_code existsError;
        const bool targetExists = std::filesystem::exists(file, existsError);
        if (existsError) {
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
            if (error) *error = "Could not inspect the existing scene file: " + existsError.message();
            return false;
        }
        if (targetExists) {
            std::error_code backupError;
            std::filesystem::copy_file(file, backupPath,
                std::filesystem::copy_options::overwrite_existing, backupError);
            if (backupError) {
                std::error_code ignored;
                std::filesystem::remove(temporaryPath, ignored);
                if (error) *error = "Could not back up the existing scene file: " + backupError.message();
                return false;
            }
        }

#ifdef _WIN32
        if (targetExists) {
            std::error_code removeError;
            std::filesystem::remove(file, removeError);
            if (removeError) {
                std::error_code ignored;
                std::filesystem::remove(temporaryPath, ignored);
                if (error) *error = "Could not replace the existing scene file: " + removeError.message();
                return false;
            }
        }
#endif
        std::error_code replaceError;
        std::filesystem::rename(temporaryPath, file, replaceError);
        if (replaceError) {
            if (targetExists) {
                std::error_code restoreError;
                if (!std::filesystem::exists(file, restoreError) && !restoreError)
                    std::filesystem::copy_file(backupPath, file,
                        std::filesystem::copy_options::overwrite_existing, restoreError);
            }
            std::error_code ignored;
            std::filesystem::remove(temporaryPath, ignored);
            if (error) *error = "Could not replace the scene file: " + replaceError.message();
            return false;
        }
        if (error)
            error->clear();
        return true;
    }

    bool Scene::Save(std::ostream& output, std::string* error) const
    {
        RegisterSceneComponentSerializers();
        RegisterScriptComponentSerializers();

        std::vector<Entity> entities;
        m_Registry.Each<Hierarchy>([&entities](Entity entity, const Hierarchy&) {
            entities.push_back(entity);
        });
        std::sort(entities.begin(), entities.end(), [](Entity left, Entity right) {
            return left.GetIndex() < right.GetIndex();
        });

        std::unordered_map<std::uint64_t, std::size_t> recordIds;
        recordIds.reserve(entities.size());
        for (std::size_t index = 0; index < entities.size(); ++index)
            recordIds.emplace(EntityKey(entities[index]), index);

        for (const Entity entity : entities)
        {
            if (!m_Registry.Has<Transform>(entity) || !IsFinite(m_Registry.Get<Transform>(entity)))
            {
                if (error)
                    *error = "Cannot save a scene with a missing or non-finite Transform component.";
                return false;
            }
        }

        output.imbue(std::locale::classic());

        output << SceneSignature << ' ' << SceneFormatVersion << '\n';
        output << "entities " << entities.size() << '\n';
        output << std::setprecision(std::numeric_limits<float>::max_digits10);
        for (std::size_t index = 0; index < entities.size(); ++index)
        {
            const Entity entity = entities[index];
            const Entity parent = GetParent(entity);
            const auto parentRecord = recordIds.find(EntityKey(parent));
            const std::int64_t parentIndex = parent && parentRecord != recordIds.end()
                ? static_cast<std::int64_t>(parentRecord->second)
                : -1;
            const Transform& transform = m_Registry.Get<Transform>(entity);
            output << "entity " << index << ' ' << parentIndex << ' '
                << transform.Position.x << ' ' << transform.Position.y << ' ' << transform.Position.z << ' '
                << transform.Rotation.x << ' ' << transform.Rotation.y << ' '
                << transform.Rotation.z << ' ' << transform.Rotation.w << ' '
                << transform.Scale.x << ' ' << transform.Scale.y << ' ' << transform.Scale.z << '\n';
        }

        for (std::size_t index = 0; index < entities.size(); ++index)
        {
            const Entity entity = entities[index];
            if (!m_Registry.Has<NameComponent>(entity))
                continue;
            const std::string& name = m_Registry.Get<NameComponent>(entity).Value;
            if (name.empty())
                continue;
            output << "name " << index << ' ' << EncodeComponentString(name) << '\n';
        }

        for (const Entity entity : entities)
        {
            const auto index = static_cast<std::size_t>(recordIds.at(EntityKey(entity)));
            for (const ComponentSerializer* serializer : GetComponentSerializers())
            {
                ComponentWriter writer;
                std::string componentError;
                if (!serializer->Save(m_Registry, entity, writer, componentError))
                {
                    if (!componentError.empty())
                    {
                        if (error)
                            *error = "Could not save component '" + serializer->Name + "': " + componentError;
                        return false;
                    }
                    continue;
                }
                output << "component " << index << ' ' << serializer->Name << ' ' << serializer->Version << ' '
                    << writer.GetPayload() << '\n';
            }
        }

        if (!output)
        {
            if (error)
                *error = "Failed while writing scene data.";
            return false;
        }
        if (error)
            error->clear();
        return true;
    }

    bool Scene::LoadFromFile(const std::filesystem::path& file, std::string* error,
        std::vector<std::string>* warnings)
    {
        std::ifstream input(file);
        if (!input) {
            if (error) *error = "Could not open scene file for reading: " + file.string();
            return false;
        }
        return Load(input, error, warnings);
    }

    bool Scene::Load(std::istream& input, std::string* error, std::vector<std::string>* warnings)
    {
        RegisterSceneComponentSerializers();
        RegisterScriptComponentSerializers();
        const auto setError = [error](const std::string& message) {
            if (error) *error = message;
        };
        input.imbue(std::locale::classic());

        std::string signature;
        std::uint32_t version = 0;
        std::string entitiesLabel;
        std::size_t entityCount = 0;
        if (!(input >> signature >> version >> entitiesLabel >> entityCount) ||
            (signature != SceneSignature && signature != LegacySceneSignature) ||
            version < MinimumSupportedVersion ||
            version > SceneFormatVersion || entitiesLabel != "entities")
        {
            setError("Scene file has an invalid header or unsupported version.");
            return false;
        }

        std::vector<EntityRecord> records;
        if (entityCount > records.max_size() ||
            entityCount > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()))
        {
            setError("Scene entity count exceeds the supported limit.");
            return false;
        }
        const auto position = input.tellg();
        if (position != std::streampos(-1))
        {
            input.seekg(0, std::ios::end);
            const auto end = input.tellg();
            input.seekg(position);
            if (!input || end < position || entityCount > static_cast<std::uintmax_t>(end - position) / 10)
            {
                setError("Scene entity count is larger than the stream can contain.");
                return false;
            }
        }
        records.resize(entityCount);

        for (std::size_t index = 0; index < entityCount; ++index)
        {
            std::string label;
            std::size_t recordId = 0;
            std::int64_t parentId = -1;
            Transform transform;
            if (!(input >> label >> recordId >> parentId
                >> transform.Position.x >> transform.Position.y >> transform.Position.z
                >> transform.Rotation.x >> transform.Rotation.y >> transform.Rotation.z >> transform.Rotation.w
                >> transform.Scale.x >> transform.Scale.y >> transform.Scale.z) ||
                label != "entity" || recordId != index || parentId < -1 ||
                (parentId >= 0 && static_cast<std::uint64_t>(parentId) >= entityCount) ||
                (parentId >= 0 && static_cast<std::size_t>(parentId) == index) || !IsFinite(transform))
            {
                setError("Scene file contains an invalid entity record at index " + std::to_string(index) + ".");
                return false;
            }
            records[index].Parent = parentId < 0 ? NoParent : static_cast<std::size_t>(parentId);
            records[index].LocalTransform = transform;
        }

        std::vector<ComponentRecord> componentRecords;
        if (version == 1)
        {
            std::string trailing;
            if (input >> trailing)
            {
                setError("Scene file contains unexpected data after its entity records.");
                return false;
            }
            if (!input.eof())
            {
                setError("Scene file could not be parsed completely.");
                return false;
            }
        }
        else
        {
            std::string line;
            while (std::getline(input, line))
            {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (line.empty())
                    continue;

                std::istringstream parser(line);
                std::string label;
                parser >> label;
                if (label == "name")
                {
                    std::size_t entityIndex = 0;
                    std::string encoded;
                    std::string trailing;
                    if (!(parser >> entityIndex >> encoded) || (parser >> trailing) ||
                        entityIndex >= entityCount)
                    {
                        setError("Scene file contains an invalid entity name record.");
                        return false;
                    }
                    std::string name;
                    std::string decodeError;
                    if (!DecodeComponentString(encoded, name, decodeError))
                    {
                        setError("Scene file contains an invalid entity name: " + decodeError);
                        return false;
                    }
                    records[entityIndex].Name = std::move(name);
                    records[entityIndex].HasName = true;
                }
                else if (label == "component")
                {
                    std::size_t entityIndex = 0;
                    std::string componentName;
                    std::uint32_t componentVersion = 0;
                    if (!(parser >> entityIndex >> componentName >> componentVersion) ||
                        entityIndex >= entityCount || componentName.empty())
                    {
                        setError("Scene file contains an invalid component record.");
                        return false;
                    }
                    std::string payload;
                    std::getline(parser, payload);
                    if (!payload.empty() && payload.front() == ' ')
                        payload.erase(payload.begin());
                    componentRecords.push_back({entityIndex, componentName, componentVersion, std::move(payload)});
                }
                else
                {
                    setError("Scene file contains an unknown record '" + label + "'.");
                    return false;
                }
            }
            if (!input.eof())
            {
                setError("Scene file could not be parsed completely.");
                return false;
            }
        }

        if (!ValidateHierarchy(records))
        {
            setError("Scene file contains a parent cycle.");
            return false;
        }

        Clear();
        std::vector<Entity> entities;
        entities.reserve(records.size());
        try
        {
            for (const EntityRecord& record : records)
            {
                const Entity entity = CreateEntity();
                m_Registry.Get<Transform>(entity) = record.LocalTransform;
                if (record.HasName)
                    m_Registry.Emplace<NameComponent>(entity, NameComponent{record.Name});
                entities.push_back(entity);
            }
            for (std::size_t index = 0; index < records.size(); ++index)
            {
                if (records[index].Parent != NoParent && !SetParent(entities[index], entities[records[index].Parent]))
                    throw std::logic_error("Validated scene hierarchy could not be restored.");
            }

            for (const ComponentRecord& record : componentRecords)
            {
                const ComponentSerializer* serializer = FindComponentSerializer(record.Name);
                if (!serializer)
                {
                    AddWarning(warnings, "Scene component '" + record.Name + "' is not registered and was skipped.");
                    continue;
                }
                if (serializer->Version != record.Version)
                {
                    AddWarning(warnings, "Scene component '" + record.Name + "' version " +
                        std::to_string(record.Version) + " is unsupported (expected " +
                        std::to_string(serializer->Version) + ") and was skipped.");
                    continue;
                }

                ComponentReader reader;
                std::string componentError;
                if (!reader.Parse(record.Payload, componentError) ||
                    !serializer->Load(m_Registry, entities[record.Entity], reader, componentError) ||
                    !reader.Finish(componentError))
                {
                    throw std::runtime_error("Could not restore component '" + record.Name + "': " + componentError);
                }
            }
        }
        catch (const std::exception& exception)
        {
            Clear();
            setError(std::string("Could not load scene data: ") + exception.what());
            return false;
        }

        std::string primaryWarning;
        if (EnforceSinglePrimaryCamera(*this, &primaryWarning) > 0)
            AddWarning(warnings, std::move(primaryWarning));

        if (error)
            error->clear();
        return true;
    }
}
