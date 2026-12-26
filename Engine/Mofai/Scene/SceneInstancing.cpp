#include "SceneInstancing.h"

#include "CameraUtils.h"
#include "ComponentSerialization.h"

#include <Assets/Asset.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

namespace Mofai
{
    namespace
    {
        std::string NormalizeSourcePath(std::string_view path)
        {
            std::filesystem::path fsPath(path);
            return fsPath.lexically_normal().generic_string();
        }

        void CollectDescendants(const Scene& scene, Entity root, std::vector<Entity>& out)
        {
            for (const Entity child : scene.GetChildren(root))
            {
                CollectDescendants(scene, child, out);
                out.push_back(child);
            }
        }

        bool HasSceneInstanceAncestor(const Scene& scene, Entity entity)
        {
            const auto& registry = scene.GetRegistry();
            for (Entity parent = scene.GetParent(entity); parent; parent = scene.GetParent(parent))
            {
                if (registry.Has<SceneInstanceComponent>(parent))
                    return true;
            }
            return false;
        }

        void CopyRegisteredComponents(
            const Registry& sourceRegistry,
            Entity sourceEntity,
            Registry& destinationRegistry,
            Entity destinationEntity,
            bool skipSceneInstance,
            bool clearPrimaryCamera,
            bool regenerateInstanceIds,
            std::vector<std::string>* warnings)
        {
            for (const ComponentSerializer* serializer : GetComponentSerializers())
            {
                if (!serializer)
                    continue;
                if (skipSceneInstance && serializer->Name == "SceneInstance")
                    continue;

                ComponentWriter writer;
                std::string componentError;
                if (!serializer->Save(sourceRegistry, sourceEntity, writer, componentError))
                    continue;

                ComponentReader reader;
                if (!reader.Parse(writer.GetPayload(), componentError) ||
                    !serializer->Load(destinationRegistry, destinationEntity, reader, componentError) ||
                    !reader.Finish(componentError))
                {
                    if (warnings)
                        warnings->push_back("Could not copy component '" + serializer->Name +
                            "': " + componentError);
                }
            }

            if (clearPrimaryCamera && destinationRegistry.Has<CameraComponent>(destinationEntity))
                destinationRegistry.Get<CameraComponent>(destinationEntity).Primary = false;

            if (regenerateInstanceIds && destinationRegistry.Has<SceneInstanceComponent>(destinationEntity))
                destinationRegistry.Get<SceneInstanceComponent>(destinationEntity).InstanceId =
                    GenerateSceneInstanceId();
        }

        void CopySubtreeImpl(
            const Scene& source,
            Entity sourceEntity,
            Scene& destination,
            Entity destinationParent,
            bool hasExistingPrimaryCamera,
            bool regenerateInstanceIds,
            std::string_view nameSuffix,
            bool applySuffixToDescendants,
            bool isRoot,
            Entity& outEntity)
        {
            const auto& sourceRegistry = source.GetRegistry();
            if (!sourceRegistry.IsAlive(sourceEntity))
            {
                outEntity = {};
                return;
            }

            std::string name(source.GetName(sourceEntity));
            if ((isRoot || applySuffixToDescendants) && !nameSuffix.empty() && !name.empty())
                name.append(nameSuffix);

            Entity copy = name.empty()
                ? destination.CreateEntity()
                : destination.CreateEntity(std::move(name));

            auto& destinationRegistry = destination.GetRegistry();
            if (sourceRegistry.Has<Transform>(sourceEntity))
                destinationRegistry.Get<Transform>(copy) = sourceRegistry.Get<Transform>(sourceEntity);

            if (destinationParent)
                (void)destination.SetParent(copy, destinationParent);

            CopyRegisteredComponents(
                sourceRegistry,
                sourceEntity,
                destinationRegistry,
                copy,
                false,
                hasExistingPrimaryCamera,
                regenerateInstanceIds,
                nullptr);

            for (const Entity child : source.GetChildren(sourceEntity))
            {
                Entity childCopy;
                CopySubtreeImpl(
                    source, child, destination, copy,
                    hasExistingPrimaryCamera, regenerateInstanceIds,
                    nameSuffix, applySuffixToDescendants, false, childCopy);
            }

            outEntity = copy;
        }

        bool WouldCreateInstanceCycle(
            const Scene& destination,
            Entity parent,
            const Scene& sourceScene,
            const std::string& normalizedSourcePath)
        {
            std::set<std::string> ancestorSources;
            ancestorSources.insert(normalizedSourcePath);
            const auto& destRegistry = destination.GetRegistry();
            for (Entity ancestor = parent; ancestor; ancestor = destination.GetParent(ancestor))
            {
                if (destRegistry.Has<SceneInstanceComponent>(ancestor))
                {
                    ancestorSources.insert(NormalizeSourcePath(
                        destRegistry.Get<SceneInstanceComponent>(ancestor).SourceScene));
                }
            }

            const auto& srcRegistry = sourceScene.GetRegistry();
            for (const Entity entity : sourceScene.GetEntities())
            {
                if (!srcRegistry.Has<SceneInstanceComponent>(entity))
                    continue;
                const std::string nested = NormalizeSourcePath(
                    srcRegistry.Get<SceneInstanceComponent>(entity).SourceScene);
                if (ancestorSources.contains(nested))
                    return true;
            }
            return false;
        }
    }

    std::string GenerateSceneInstanceId()
    {
        return AssetId::Generate().ToString();
    }

    Entity CopyEntitySubtree(
        const Scene& source,
        Entity sourceEntity,
        Scene& destination,
        Entity destinationParent,
        bool preserveExistingPrimaryCamera,
        bool regenerateInstanceIds,
        std::string_view rootNameSuffix,
        bool applyNameSuffixToDescendants)
    {
        RegisterSceneComponentSerializers();
        const bool clearPrimary = preserveExistingPrimaryCamera && HasPrimaryCamera(destination);
        Entity copy;
        CopySubtreeImpl(
            source, sourceEntity, destination, destinationParent,
            clearPrimary, regenerateInstanceIds, rootNameSuffix, applyNameSuffixToDescendants, true, copy);
        return copy;
    }

    bool DestroyEntitySubtree(Scene& scene, Entity root)
    {
        if (!root || !scene.GetRegistry().IsAlive(root))
            return false;
        std::vector<Entity> descendants;
        CollectDescendants(scene, root, descendants);
        for (const Entity entity : descendants)
            (void)scene.DestroyEntity(entity);
        return scene.DestroyEntity(root);
    }

    bool InstantiateSceneAsset(
        Scene& destination,
        const std::filesystem::path& sourceFile,
        std::string sourceScenePath,
        Entity parent,
        std::vector<Entity>& outRoots,
        std::string* error,
        bool autoRefresh,
        std::vector<std::string>* warnings)
    {
        if (error)
            error->clear();
        outRoots.clear();

        if (parent && !destination.GetRegistry().IsAlive(parent))
        {
            if (error)
                *error = "Destination parent entity is invalid.";
            return false;
        }

        if (sourceScenePath.empty())
            sourceScenePath = sourceFile.filename().generic_string();
        const std::string normalizedSource = NormalizeSourcePath(sourceScenePath);

        std::error_code fsError;
        if (!std::filesystem::is_regular_file(sourceFile, fsError) || fsError)
        {
            if (error)
                *error = "Source scene file does not exist: " + sourceFile.string();
            return false;
        }

        RegisterSceneComponentSerializers();
        Scene sourceScene;
        std::vector<std::string> loadWarnings;
        if (!sourceScene.LoadFromFile(sourceFile, error, &loadWarnings))
            return false;
        if (warnings)
        {
            for (std::string& w : loadWarnings)
                warnings->push_back(std::move(w));
        }

        if (WouldCreateInstanceCycle(destination, parent, sourceScene, normalizedSource))
        {
            if (error)
                *error = "Cannot instance scene '" + normalizedSource +
                    "' because it would create a recursive scene instance cycle.";
            return false;
        }

        std::vector<Entity> sourceRoots;
        for (const Entity entity : sourceScene.GetEntities())
        {
            if (!sourceScene.GetParent(entity))
                sourceRoots.push_back(entity);
        }

        const bool destHasPrimaryCamera = HasPrimaryCamera(destination);
        const bool singleDirectRoot = sourceRoots.size() == 1 &&
            !sourceScene.GetRegistry().Has<SceneInstanceComponent>(sourceRoots.front());

        Entity instanceRoot;
        if (singleDirectRoot)
        {
            CopySubtreeImpl(
                sourceScene,
                sourceRoots.front(),
                destination,
                parent,
                destHasPrimaryCamera,
                true,
                {},
                false,
                true,
                instanceRoot);
            if (!instanceRoot)
            {
                if (error)
                    *error = "Failed to copy root entity from source scene.";
                return false;
            }
            destination.GetRegistry().Emplace<SceneInstanceComponent>(
                instanceRoot,
                SceneInstanceComponent{
                    .SourceScene = normalizedSource,
                    .InstanceId = GenerateSceneInstanceId(),
                    .AutoRefresh = autoRefresh,
                    .WrapperRoot = false,
                });
        }
        else
        {
            const std::string wrapperName = sourceFile.stem().string().empty()
                ? std::string{"SceneInstance"}
                : sourceFile.stem().string();
            instanceRoot = destination.CreateEntity(wrapperName);
            if (parent)
                (void)destination.SetParent(instanceRoot, parent);
            for (const Entity sourceRoot : sourceRoots)
            {
                Entity childCopy;
                CopySubtreeImpl(
                    sourceScene,
                    sourceRoot,
                    destination,
                    instanceRoot,
                    destHasPrimaryCamera,
                    true,
                    {},
                    false,
                    true,
                    childCopy);
            }
            destination.GetRegistry().Emplace<SceneInstanceComponent>(
                instanceRoot,
                SceneInstanceComponent{
                    .SourceScene = normalizedSource,
                    .InstanceId = GenerateSceneInstanceId(),
                    .AutoRefresh = autoRefresh,
                    .WrapperRoot = true,
                });
        }

        outRoots.push_back(instanceRoot);
        return true;
    }

    bool RefreshSceneInstance(
        Scene& scene,
        Entity instanceRoot,
        const std::filesystem::path& projectRoot,
        std::vector<std::string>* warnings,
        std::string* error)
    {
        if (error)
            error->clear();
        auto& registry = scene.GetRegistry();
        if (!instanceRoot || !registry.IsAlive(instanceRoot) ||
            !registry.Has<SceneInstanceComponent>(instanceRoot))
        {
            if (error)
                *error = "Entity is not a scene instance root.";
            return false;
        }

        SceneInstanceComponent metadata = registry.Get<SceneInstanceComponent>(instanceRoot);
        const std::string normalizedSource = NormalizeSourcePath(metadata.SourceScene);
        std::filesystem::path sourceFile(metadata.SourceScene);
        if (sourceFile.is_relative() && !projectRoot.empty())
            sourceFile = projectRoot / sourceFile;

        std::error_code fsError;
        if (!std::filesystem::is_regular_file(sourceFile, fsError) || fsError)
        {
            if (error)
                *error = "Source scene file is missing: " + sourceFile.string();
            return false;
        }

        RegisterSceneComponentSerializers();
        Scene sourceScene;
        std::vector<std::string> loadWarnings;
        if (!sourceScene.LoadFromFile(sourceFile, error, &loadWarnings))
            return false;
        if (WouldCreateInstanceCycle(scene, scene.GetParent(instanceRoot), sourceScene, normalizedSource))
        {
            if (error)
                *error = "Refreshing scene instance '" + normalizedSource +
                    "' would create a recursive cycle.";
            return false;
        }
        if (warnings)
        {
            for (std::string& w : loadWarnings)
                warnings->push_back(std::move(w));
        }

        std::vector<Entity> sourceRoots;
        for (const Entity entity : sourceScene.GetEntities())
        {
            if (!sourceScene.GetParent(entity))
                sourceRoots.push_back(entity);
        }

        // Preserve instance root identity and placement.
        const Transform savedTransform = registry.Get<Transform>(instanceRoot);
        const std::string savedName(scene.GetName(instanceRoot));
        const Entity savedParent = scene.GetParent(instanceRoot);

        // Destroy previous child subtree bottom-up.
        std::vector<Entity> oldDescendants;
        CollectDescendants(scene, instanceRoot, oldDescendants);
        for (const Entity child : oldDescendants)
            (void)scene.DestroyEntity(child);

        // Remove old non-instance components on the root when refreshing a direct single-root instance.
        const bool singleDirectRoot = !metadata.WrapperRoot && sourceRoots.size() == 1 &&
            !sourceScene.GetRegistry().Has<SceneInstanceComponent>(sourceRoots.front());
        const bool destHasPrimaryCamera = HasPrimaryCamera(scene);

        if (singleDirectRoot)
        {
            for (const ComponentSerializer* serializer : GetComponentSerializers())
            {
                if (!serializer || serializer->Name == "SceneInstance")
                    continue;
                if (serializer->Remove)
                    serializer->Remove(registry, instanceRoot);
            }

            const Entity srcRoot = sourceRoots.front();
            CopyRegisteredComponents(
                sourceScene.GetRegistry(),
                srcRoot,
                registry,
                instanceRoot,
                true,
                destHasPrimaryCamera,
                true,
                warnings);
            for (const Entity srcChild : sourceScene.GetChildren(srcRoot))
            {
                Entity childCopy;
                CopySubtreeImpl(
                    sourceScene,
                    srcChild,
                    scene,
                    instanceRoot,
                    destHasPrimaryCamera,
                    true,
                    {},
                    false,
                    true,
                    childCopy);
            }
        }
        else
        {
            metadata.WrapperRoot = true;
            for (const ComponentSerializer* serializer : GetComponentSerializers())
            {
                if (!serializer || serializer->Name == "SceneInstance")
                    continue;
                if (serializer->Remove)
                    serializer->Remove(registry, instanceRoot);
            }
            for (const Entity srcRoot : sourceRoots)
            {
                Entity childCopy;
                CopySubtreeImpl(
                    sourceScene,
                    srcRoot,
                    scene,
                    instanceRoot,
                    destHasPrimaryCamera,
                    true,
                    {},
                    false,
                    true,
                    childCopy);
            }
        }

        registry.Get<Transform>(instanceRoot) = savedTransform;
        if (!savedName.empty())
            scene.SetName(instanceRoot, savedName);
        if (savedParent && scene.GetParent(instanceRoot) != savedParent)
            (void)scene.SetParent(instanceRoot, savedParent);
        metadata.SourceScene = normalizedSource;
        if (registry.Has<SceneInstanceComponent>(instanceRoot))
            registry.Get<SceneInstanceComponent>(instanceRoot) = metadata;
        else
            registry.Emplace<SceneInstanceComponent>(instanceRoot, metadata);

        return true;
    }

    bool RefreshSceneInstances(
        Scene& scene,
        const std::filesystem::path& projectRoot,
        bool forceAll,
        std::size_t& outRefreshed,
        std::vector<std::string>* warnings,
        std::string* error)
    {
        if (error)
            error->clear();
        outRefreshed = 0;

        const auto& registry = scene.GetRegistry();
        std::vector<Entity> targets;
        for (const Entity entity : scene.GetEntities())
        {
            if (!registry.Has<SceneInstanceComponent>(entity))
                continue;
            if (HasSceneInstanceAncestor(scene, entity))
                continue;
            const auto& metadata = registry.Get<SceneInstanceComponent>(entity);
            if (!forceAll && !metadata.AutoRefresh)
                continue;
            targets.push_back(entity);
        }

        for (const Entity target : targets)
        {
            if (!registry.IsAlive(target) || !registry.Has<SceneInstanceComponent>(target))
                continue;
            std::string instanceError;
            if (RefreshSceneInstance(scene, target, projectRoot, warnings, &instanceError))
            {
                ++outRefreshed;
            }
            else if (warnings)
            {
                warnings->push_back("Could not refresh scene instance '" +
                    std::string(scene.GetName(target)) + "': " + instanceError);
            }
        }

        return true;
    }

    bool UnpackSceneInstance(Scene& scene, Entity instanceRoot)
    {
        auto& registry = scene.GetRegistry();
        if (!instanceRoot || !registry.IsAlive(instanceRoot) ||
            !registry.Has<SceneInstanceComponent>(instanceRoot))
            return false;
        registry.Remove<SceneInstanceComponent>(instanceRoot);
        return true;
    }
}
