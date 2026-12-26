#pragma once

#include "Scene.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Mofai
{
    // Generates a unique identifier suitable for SceneInstanceComponent::InstanceId.
    [[nodiscard]] std::string GenerateSceneInstanceId();

    // Copies an entity and its full descendant subtree from source into destination, minting
    // fresh Entity handles and cloning all registered components via ComponentSerialization.
    // The caller is responsible for ensuring required component serializers are registered.
    [[nodiscard]] Entity CopyEntitySubtree(
        const Scene& source,
        Entity sourceEntity,
        Scene& destination,
        Entity destinationParent,
        bool preserveExistingPrimaryCamera = true,
        bool regenerateInstanceIds = true,
        std::string_view rootNameSuffix = {},
        bool applyNameSuffixToDescendants = false);

    // Destroys an entity and every descendant beneath it (unlike Scene::DestroyEntity which
    // promotes children to root).
    bool DestroyEntitySubtree(Scene& scene, Entity root);

    // Instances a source .scene file into destination without modifying the source file.
    // Preserves entity hierarchy and registered component data, prevents duplicate IDs/cycles,
    // and attaches SceneInstanceComponent metadata to the created root (or wrapper root when
    // the source has 0 or multiple roots).
    [[nodiscard]] bool InstantiateSceneAsset(
        Scene& destination,
        const std::filesystem::path& sourceFile,
        std::string sourceScenePath,
        Entity parent,
        std::vector<Entity>& outRoots,
        std::string* error = nullptr,
        bool autoRefresh = true,
        std::vector<std::string>* warnings = nullptr);

    // Reloads a single SceneInstanceComponent entity from its source .scene file while keeping
    // the instance root's local Transform, Name, Parent, InstanceId, and AutoRefresh state.
    [[nodiscard]] bool RefreshSceneInstance(
        Scene& scene,
        Entity instanceRoot,
        const std::filesystem::path& projectRoot,
        std::vector<std::string>* warnings = nullptr,
        std::string* error = nullptr);

    // Refreshes all top-level scene instances in scene. When forceAll is false, only instances
    // with AutoRefresh == true are updated. Individual missing sources produce warnings rather
    // than discarding the destination scene.
    [[nodiscard]] bool RefreshSceneInstances(
        Scene& scene,
        const std::filesystem::path& projectRoot,
        bool forceAll,
        std::size_t& outRefreshed,
        std::vector<std::string>* warnings = nullptr,
        std::string* error = nullptr);

    // Converts a scene instance root into ordinary local entities by removing its instance link.
    bool UnpackSceneInstance(Scene& scene, Entity instanceRoot);
}
