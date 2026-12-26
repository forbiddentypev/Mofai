#pragma once

#include <Math/Math.h>

#include <string>

namespace Mofai
{
    // Optional human-readable entity name used by the runtime and scene persistence.
    struct NameComponent
    {
        std::string Value;
    };

    // Runtime camera description. The runtime turns the primary camera entity into a View matrix.
    struct CameraComponent
    {
        bool Orthographic = false;
        bool Primary = true;
        float VerticalFovDegrees = 45.0f;
        float OrthographicHeight = 10.0f;
        float NearPlane = 0.1f;
        float FarPlane = 1000.0f;
    };

    // Links an instanced scene root in the destination scene to its source scene asset. The
    // source scene file is never modified by instancing; AutoRefresh pulls source changes into
    // the instance when the destination scene is opened or refreshed explicitly.
    struct SceneInstanceComponent
    {
        // Project-relative normalized path to the source .scene asset.
        std::string SourceScene;
        // Unique identifier for this instance, distinct from source entity handles.
        std::string InstanceId;
        // When false the embedded copy stays frozen until refreshed manually.
        bool AutoRefresh = true;
        // True when the source scene has zero or multiple roots and a wrapper entity was created.
        bool WrapperRoot = false;

        friend bool operator==(const SceneInstanceComponent&, const SceneInstanceComponent&) = default;
    };
}
