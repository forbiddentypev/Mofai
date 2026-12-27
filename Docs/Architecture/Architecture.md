Mofai Game Engine --- Architecture

## 1. Architectural Overview

Mofai is a modular, general-purpose C++ game engine designed around
performance, portability, extensibility, and maintainability.

The engine is organized into independent systems with clearly defined
responsibilities. Systems communicate through public interfaces and
controlled dependencies rather than relying on one another's internal
implementations.

### Architectural Principles

-   **Modularity:** Each system has a distinct responsibility.
-   **Separation of Concerns:** Engine, platform, application, and
    third-party code remain separate.
-   **Performance:** Avoid unnecessary abstractions and overhead.
-   **Portability:** Isolate platform-specific functionality.
-   **Consistency:** Maintain predictable naming, organization, and
    interfaces.
-   **Maintainability:** Keep systems understandable and independently
    testable.
-   **Extensibility:** Allow systems to evolve without unnecessary
    architectural changes.

### System Architecture

  System          Responsibility
  --------------- -------------------------------------------------------
  Core            Fundamental engine infrastructure
  Platform        Operating-system abstraction
  Window          Native window management
  Input           Keyboard, mouse, and gamepad input
  Math            Mathematical operations and types
  Graphics        Low-level graphics infrastructure
  Renderer        High-level rendering orchestration
  Assets          Asset identification, importing, and metadata
  Project         Project settings, lifecycle, and active project state
  Resources       Runtime resource loading and management
  ECS             Entity Component System
  Scene           World and scene management
  Audio           Audio playback and processing
  Physics         Physical simulation and collision
  Animation       Animation playback, blending, and animation graphs
  Navigation      Navmeshes, pathfinding, and movement queries
  Networking      Multiplayer communication and state replication
  Particles       CPU/GPU particle simulation
  Terrain         Terrain data, generation, and editing
  Serialization   Shared data serialization and versioning
  Scripting       Script runtime and engine bindings
  UI              Runtime user interfaces
  Editor          Visual development tools
  Engine          Central engine interface and orchestration

## 2. Subsystems and Modules

The following defines the responsibilities and intended internal
organization of each subsystem. Modules represent architectural
boundaries, not a requirement to create empty directories or implement
everything immediately.

### 2.1 Core

Provides fundamental infrastructure used throughout the engine.

-   **Application:** Application lifecycle and execution.
-   **Events:** Event definitions, dispatching, and queuing.
-   **Logging:** Logging and diagnostics.
-   **Memory:** Allocation and memory management.
-   **Time:** Time measurement and frame timing.
-   **Containers:** Fundamental engine data structures.
-   **Jobs:** Multithreaded task scheduling, worker execution, task
    dependencies, and synchronization primitives built on Platform
    threading services.
-   **Profiling:** CPU instrumentation, scoped measurements, frame
    statistics, and profiling data collection. GPU timing is exposed
    through controlled Graphics integration rather than coupling Core to
    a graphics API.

Core must remain independent of higher-level engine systems. Jobs and
Profiling provide foundational services and must not absorb the
implementation of higher-level systems.

`Core/Jobs/JobSystem` implements a fixed-size FIFO CPU worker pool. A zero
worker count selects a hardware-derived count capped at eight. `Submit`
returns a `std::future`, so task results and exceptions reach the caller.
`WaitIdle` blocks until queued and active work completes. `Shutdown` stops
accepting work, drains the queue, and joins workers. Repeated shutdown is
safe. Jobs must not synchronously wait for child tasks on a saturated pool.
Cancellation, priorities, and automatic scheduling of existing engine work
are not provided.

### 2.2 Platform

Provides abstractions over operating-system functionality.

-   **Filesystem:** File and directory operations.
-   **Threading:** Threads and synchronization.
-   **DynamicLibrary:** Dynamic library loading.
-   **SystemInfo:** Operating-system and hardware information.
-   **FileDialogs:** Native file selection dialogs.
-   **Implementations:** Platform-specific implementations.

Platform-specific code must remain isolated behind cross-platform
interfaces.

### 2.3 Window

Manages application windows and their properties.

-   **Window:** Creation, destruction, and lifecycle.
-   **WindowConfig:** Window configuration and properties.
-   **WindowEvents:** Window-related events.
-   **Monitor:** Monitor information and management.

### 2.4 Input

Provides unified input handling.

-   **Keyboard:** Keyboard input.
-   **Mouse:** Mouse input and movement, including per-frame deltas and scroll.
-   **Gamepad:** Standard gamepad button and axis input from SDL3.
-   **ActionMap:** Asset-backed action maps that translate low-level input into
    logical gameplay actions.
-   **InputActions:** Action-based input handling.
-   **InputMapping:** Configurable low-level input mappings retained for
    compatibility.

`Input` remains the low-level state source: keys, mouse buttons/position/deltas,
scroll deltas, gamepad buttons/axes and frame text input are updated from engine
events and cleared on focus loss. `InputMapping` continues to provide legacy
named action bindings over that state.

Action Maps are defined separately from their evaluated runtime state.
`ActionMapDefinition` holds serialized map, action and binding data;
`ActionMapRuntime` owns evaluated `ActionState` values, active/consumed state,
priorities and events. Actions support `Bool`, `Axis1D`, `Axis2D` and `Axis3D`
values normalized to `Math::Vector3`, with `Started`, `Triggered` and
`Completed` lifecycle phases. Bindings cover keyboard keys, mouse buttons,
mouse deltas, scroll deltas, gamepad buttons and gamepad axes, with per-binding
scale, deadzone and `InputControlScheme` (`Any`, `KeyboardMouse`, `Gamepad`).
Maps can be enabled/disabled, layered by priority, and consuming actions can
claim their active sources from lower-priority layers. Evaluating an existing
map name replaces its definition while preserving matching action state.

`.actionmap` files use a versioned text format (`version = 1`) parsed and
written by `Input/ActionMapFile.h`. `ActionMapAsset` helpers create, read and
save them through the existing `AssetRegistry` (registered as
`AssetType::ActionMap`), validating definitions and refreshing the registry on
change. The Editor and standalone runtime use the same `ActionMapRuntime` API.

### 2.5 Math

Provides mathematical functionality used throughout the engine.

-   **Vectors:** Vector types and operations.
-   **Matrices:** Matrix operations and transformations.
-   **Quaternions:** Rotation representation and operations.
-   **Geometry:** Mathematical geometric primitives.
-   **Algorithms:** Common mathematical algorithms.

### 2.6 Graphics

Provides the current low-level graphics implementation. The engine
currently targets OpenGL 3.3 through `GraphicsDevice`; it does not yet
provide a cross-API RHI.

-   **Device:** OpenGL context-bound operations and GPU object lifetime.
-   **Buffers:** Persistent indexed mesh vertex and index buffers.
-   **Textures:** Persistent 2D RGBA textures.
-   **Programs:** Compiled and linked shader programs.

`GraphicsDevice` owns its GPU objects and destroys any remaining objects
before its OpenGL context is released. A broader API boundary should be
introduced when a second graphics backend is actually needed.

### 2.7 Renderer

Coordinates rendering operations using the current OpenGL
`GraphicsDevice` implementation.

-   **RenderGraph:** Rendering dependency management.
-   **RenderPass:** Individual rendering operations.
-   **RenderQueue:** Renderable object organization.
-   **RenderTarget:** Rendering destinations.
-   **Camera:** Camera configuration and projections.
-   **Shaders:** Shader management and compilation.
-   **Materials:** Material properties and configuration.
-   **Geometry:** Mesh and vertex data.
-   **Lighting:** Lights and shadow management.

The current Renderer loads vertex/fragment GLSL files and image files,
and reads a small line-oriented `.artmat` description through the shared
`Resources/MaterialFile.h` parser/serializer. Material paths are relative
to the material file; `vertex` and `fragment` are required, while
`texture` (base color), `normal` (normal map), four-component `tint`,
`emissive`, `metallic`, `roughness`, and `opacity` are optional. Legacy
`tint`-only files remain valid. Materials created from files own their
loaded shader, base texture, and normal-map dependencies. Manually
assembled materials borrow these handles, and the Renderer prevents
referenced shaders or textures (including normal maps) from being
destroyed. `GraphicsMaterial` draws bind base color to texture unit 0,
the shadow depth map to unit 1, and the normal map to unit 2 while
supplying `u_NormalMap`, `u_HasNormalMap`, `u_EmissiveColor`,
`u_Metallic`, `u_Roughness`, and `u_Opacity` when the shader declares
them. The built-in `DefaultLit` shaders implement normal mapping,
metallic/roughness shading, emissive output, opacity, and filtered
directional shadow reception. `Renderer::DrawScene` splits visible
`MeshRenderer` entries into opaque and translucent queues: opaque meshes
draw front-to-back, while materials whose tint alpha or `Opacity` is below
`0.999` draw back-to-front with blending enabled and depth writes disabled.
`Renderer::GetRenderStatistics` reports per-frame shadow-caster, opaque,
transparent, and skipped draw counts, reset by `BeginFrame` or
`ResetRenderStatistics`. Render graphs and queue extensibility remain
future work. Runtime resource caching is provided by `ResourceManager`.

Graphics handles low-level GPU infrastructure; Renderer handles how the
scene is rendered.

### Directional lighting and shadows

`SceneDrawSettings` enables ambient and directional lighting for shaders
that opt into the standard uniforms. The default draw path supplies
white ambient and zero directional color, with shadows disabled.
Existing shaders that omit these uniforms continue to work. The
direction is the world-space direction in which light rays travel.

  -----------------------------------------------------------------------
  Uniform                         GLSL type           Meaning
  ------------------------------- ------------------- -------------------
  `u_AmbientColor`                `vec3`              Ambient light color
                                                      and intensity

  `u_DirectionalLightDirection`   `vec3`              Direction of light
                                                      rays in world space

  `u_DirectionalLightColor`       `vec3`              Directional light
                                                      color and intensity

  `u_ShadowMatrix`                `mat4`              World-to-light
                                                      clip-space matrix

  `u_ShadowMap`                   `sampler2D`         Depth texture on
                                                      texture unit 1

  `u_HasShadowMap`                `bool`              Whether the depth
                                                      texture is
                                                      available

  `u_ShadowBias`                  `float`             Depth/normal bias
                                                      scale for shadow
                                                      lookups

  `u_ShadowStrength`              `float`             Shadow darkening
                                                      amount in `[0, 1]`
  -----------------------------------------------------------------------

Shaders transform world positions with `u_ShadowMatrix`, divide by W,
then map clip coordinates from \[-1, 1\] to \[0, 1\] for depth
comparison. Apply a small depth bias and disregard samples outside the
light frustum. Material textures remain on unit 0. Mesh vertices contain
position, color, UV, normal, tangent, and bitangent data; lit shaders use
vertex normals when present and can still derive flat normals from
world-position derivatives as a fallback. The built-in `DefaultLit` and
viewport ground shaders perform 3x3 PCF shadow lookups and accept the
bias and strength uniforms.

Active lighting uniforms are optional, but their types must match the
table. Shader creation reports a named error for an incompatible type or
size, which file-backed material loading can surface in the Editor
Console.

The Renderer draws visible, opaque `MeshRenderer` components with
`CastShadows` enabled into a depth-only target before the scene target
begins; translucent materials are excluded from shadow casting. The
viewport owns its shadow map and uses a camera-pivot-centered
orthographic light volume. Its ground shader and the built-in
`DefaultLit` material receive shadows, while arbitrary material shaders
must implement the lighting contract to receive them. Shadow coverage is
limited to that single directional volume.

### Post-processing and render statistics

`Renderer::PostProcess` copies a color render target to a distinct color
render target through a built-in fullscreen shader while applying
`PostProcessSettings`: exposure, gamma encoding, tone mapping (`None`,
`Reinhard`, or `ACES`), saturation, and vignette strength. Both targets
must be idle and have color attachments; invalid ranges or identical
source/destination handles are rejected with an error. The device owns
and reuses the post-processing shader and mesh for its lifetime and
restores the previous OpenGL draw state after the pass.

`ViewportRenderer` can enable `PostProcessSettings` in its
`ViewportEnvironmentSettings`. When enabled, all viewport passes render to
a reusable offscreen scene target sized to the output target, which is
resized with the viewport; a final post-processing pass writes to the
requested viewport target. The default is disabled so existing viewport
colors remain unchanged. `RenderStatistics` provides lightweight draw
counters for profiling; it does not collect GPU timestamps or CPU
frame-time breakdowns.

### 2.8 Assets

Manages the identity and source representation of engine assets.

-   **Asset:** Asset definitions and identification.
-   **Metadata:** Asset information and dependencies.
-   **Importers:** Importing external asset formats.
-   **Registry:** Asset registration and tracking.
-   **Metadata:** Asset metadata encoding and decoding through the
    shared Serialization interfaces.

Assets represent source content independently of runtime usage. Assets
must not depend on the Editor, UI, ImGui, or OpenGL.

-   **Asset identity:** `AssetId` is a persistent 128-bit UUID (version
    4 layout when generated). `AssetRecord` stores the GUID,
    project-root-relative normalized path, classified `AssetType`, size,
    content hash, last-write marker, and dependency GUIDs.
    `ValidateAssetRelativePath` rejects absolute paths, root/drive
    names, traversal, empty paths, and line-breaking characters.
-   **Classification and hashing:** `ClassifyAssetType` maps common
    extensions case-insensitively (including `.artmat` materials,
    shaders, textures, models, scripts, plain text `.txt` as
    `AssetType::Text`, scenes, audio, and fonts). `AssetType::Text`
    remains distinct from C/C++ source files (`AssetType::Script`), so
    folders containing only `.txt` files are not treated as code
    folders. `AssetHash` computes a deterministic content hash used to
    reconcile records.
-   **AssetCatalog:** The older read-only recursive file index remains
    available. It returns sorted relative paths with basic type and size
    metadata, ignores configured directories/extensions, rejects path
    traversal, and preserves its previous index when a scan fails.
-   **AssetImporter:** Extracts metadata and dependency references from
    source files without touching the database or GPU. For `.artmat`
    material files it uses the shared `MaterialFile` parser to validate
    `vertex`/`fragment`/`texture`/`normal`/`tint`/`emissive`/`metallic`/
    `roughness`/`opacity` entries and resolves shader, base texture, and
    normal-map paths relative to the material file. Unresolved references
    are reported as warnings rather than silently rewritten.
-   **AssetDatabase:** Versioned (format 1), line-oriented persistent
    metadata stored at the project's database path (default
    `.mofai/assets.artdb`) with the `mofai_assets 1` header; existing
    `artnae_assets 1` databases remain readable. Loading validates
    records and dependency edges transactionally, distinguishes
    unsupported versions, corrupt data, and I/O errors, and preserves
    the in-memory database on failure. Malformed or corrupt files are
    copied to a unique `.corrupt` backup before recovery. Saving is
    atomic: a flushed temporary file is paired with a `.bak` copy of the
    previous valid database before replacement.
-   **AssetRegistry:** Owns the active database plus project-root/ignore
    rules. Initialization starts empty in memory; loading reconciles
    with an existing database and recovers from corrupt databases with a
    warning. `Scan` reconciles files on disk with records, preserves
    GUIDs for unchanged assets by content reconciliation, extracts
    dependencies, rebuilds warnings, and updates dirty state
    transactionally. `MoveAsset`/`RenameAsset` move or rename a file
    inside the project root, preserve the asset's GUID and dependency
    edges, update type/path metadata, report affected dependents as
    warnings, and save the database. Moving or renaming a dependency
    asset does not rewrite references inside source files such as
    `.artmat` files; those paths can remain broken until edited
    manually. The default ignore rules skip VCS/build directories,
    `.mofai` (and legacy `.artnae`), hidden entries, `.mofai` (and
    legacy `.art`) project files, and their `.bak` project-file backups.

Assets provide identity, metadata, dependency tracking, and persistence.
The runtime resource manager resolves these identities, and renderer bindings
own GPU uploads.

### 2.9 Project

Manages project settings and lifecycle without depending on the Editor,
UI, ImGui, or OpenGL.

-   **ProjectSettings:** Persisted project metadata stored in a
    human-readable `.mofai` file at the project root: project GUID, name,
    version, optional `EngineVersion` (`engine_version`) recording the
    Mofai engine version used to create or target the project, optional
    startup scene, asset database path (default `.mofai/assets.artdb`),
    and optional project-relative resource locations for materials,
    shaders, textures, models, scenes, scripts, terrain, and optional
    `BuildConfiguration` (`build_configuration`) build settings. Project
    builds always use the project-root `CMakeLists.txt` and build into
    the hidden `.build/` directory inside the project root. Optional
    values are omitted when empty, preserving compatibility with existing
    project files. The `.mofai` file uses the `mofai_project 1` header
    and `key = value` lines. Legacy `.art` files with the
    `artnae_project 1` header remain supported; saving a legacy `.art`
    project keeps its legacy extension and header.
-   **EngineVersion:** Single-source-of-truth engine version defined on
    the root `MofaiWorkspace` CMake project (`VERSION 0.1.0`), generated
    into `<Core/EngineVersionConfig.h>`, and exposed via
    `Core/EngineVersion.h` (`GetEngineVersionString`,
    `ParseEngineVersion`, `CheckEngineVersionCompatibility`).
    Compatibility distinguishes `Match`, `Unspecified` (legacy files
    without `engine_version`), `DifferentPatch`, `DifferentMinor`,
    `DifferentMajor`, `NewerThanEngine`, and `Invalid`.
-   **ProjectFile:** Validates and atomically reads/writes `.mofai` files
    (and legacy `.art` files), requiring a valid project GUID, name,
    version, relative root, asset database path, and startup scene key.
    Optional `engine_version` is validated when present and preserved
    without modification on load. Optional `*_directory` keys must be
    relative, non-empty when present, and free of traversal,
    absolute/root paths, and line breaks or nulls. Legacy `cmake_root`
    keys in existing `.mofai` files are ignored safely on load and
    omitted on save. `build_configuration` accepts CMake configuration
    characters. Writes go through a temporary file before replacement and
    keep a `.bak` copy of an existing project file.
-   **ProjectLayout:** `ResolveProjectLocations` computes effective
    project-relative resource directories from explicit settings first,
    then detects existing conventional folders (for example `materials`,
    `assets/materials`, `shaders`, `textures`, `models`, `src`/`scripts`,
    existing scene folders, `terrain`), and otherwise uses compatibility
    fallbacks (`assets/materials`, `assets/shaders`, `assets/textures`,
    `assets/models`, project root for scenes, `src`, `assets/terrain`).
    The `Build` location always resolves to `.build`
    (`DefaultProjectBuildDirectory`) inside the project root. Resolution
    is pure and creates no directories; asset- and editor-authoring paths
    create directories only when writing a file. Helpers derive
    imported-material, imported-texture, primitive-model, and
    relative-reference paths from the resolved locations.
    `ValidateProjectBuildDirectory` verifies a build directory resolves
    strictly inside the project root (rejecting traversal, root itself,
    external absolute paths, and symlink escapes),
    `GetProjectCMakeListsFile` returns `<project>/CMakeLists.txt`, and
    `GetProjectBuildDirectory` returns `<project>/.build`.
-   **Precompiled Runtime SDK (`Engine/cmake/MofaiPackage.cmake`):**
    Exports `Mofai::Runtime` (alias `Mofai::MofaiRuntime`) and optional
    `Mofai::HeaderTool` for consumption via `find_package(Mofai REQUIRED)`
    without compiling engine sources via `add_subdirectory()`. A
    build-tree `MofaiConfig.cmake` / `MofaiConfigVersion.cmake` is
    generated under `<build>/cmake/Mofai/` for source-tree development
    without copying static archives, and `cmake --install` installs a
    relocatable SDK (`include/mofai`, `include/mofai/third_party/glm`,
    `lib*/mofai`, `lib*/cmake/Mofai`, and `bin/MofaiHeaderTool`) using
    `GNUInstallDirs` with `SameMinorVersion` compatibility.
-   **ProjectTemplate:** Optional pure generator for a minimal C++ project:
    writes a root `CMakeLists.txt` that discovers the precompiled Mofai
    SDK (`MOFAI_SDK_DIR`, `Mofai_DIR`, executable-relative, or build-tree
    fallback), calls `find_package(Mofai REQUIRED)`, and links
    `Mofai::Runtime`, plus a minimal `RuntimeApplication` `main.cpp`
    under the configured scripts location. Game projects never invoke
    `add_subdirectory()` on the engine source tree, and deleting
    `.build/` never requires rebuilding Mofai. Existing files are never
    overwritten; creation fails before writing if a target conflicts.
    `ScriptEngine::BuildCurrentProject` passes `-DMofai_DIR=<sdk>` when a
    matching SDK package directory is discovered.
-   **Project:** An active project model combining resolved settings,
    resolved root and project file path, `EngineVersionCheck` status,
    project-level warnings, and an owned `AssetRegistry`. Warnings merge
    project and registry warnings without duplicates.
-   **ProjectManager:** Headless project lifecycle operations:
    -   `CreateProject` validates the name and existing empty directory,
        creates only `.mofai/` and the `.mofai` project file/database
        (without forcing resource folders), records the running engine
        version in `engine_version`, initializes and scans the registry,
        saves the database, and makes the project active. An options
        overload accepts custom resource directories, an optional build
        configuration, and an optional C++ CMake template generation
        flag; failures roll back new files/directories and preserve any
        prior active project. `UpdateProjectSettings` validates and
        persists changed settings for the active project.
    -   `InspectProjectVersion` checks a project file's recorded
        `engine_version` against the running engine without opening or
        modifying it.
    -   `OpenProject` validates the project file, checks
        `engine_version` compatibility (refusing mismatches unless
        `ProjectOpenOptions::AllowEngineVersionMismatch` is explicitly
        set, never silently migrating or overwriting the recorded
        version; legacy files without `engine_version` open with an
        informational warning), resolves the root, loads the asset
        database, reconciles by scanning, saves only when dirty, and
        makes the project active. In the Editor, a mismatch populates
        pending mismatch state so Project Hub presents an explicit
        Cancel / Open Anyway (Keep Recorded Version) choice. Corrupt
        databases are backed up and rebuilt with a warning that GUIDs may
        change; unsupported versions fail without overwriting the database.
    -   `ImportFolder` opens an existing `.mofai` (or legacy `.art`)
        project when exactly one is present, or turns an existing folder
        into a project (recording the running engine version) by adding
        only the `.mofai` file and `.mofai/` metadata directory while
        preserving all existing user files byte-for-byte and scanning
        them read-only. Ambiguous multiple project files and invalid
        folders are rejected; failed imports preserve the active project.
        Importing an existing legacy `.art` project preserves its
        `.art`/`.artnae/` layout unchanged.

The Project system owns project state while Assets owns asset identity
and metadata. The dependency direction is
`Editor -> Project -> Assets -> std::filesystem/Core`.

### 2.10 Resources

Manages resources loaded and used during engine execution.

-   **Resource:** Runtime resource representation.
-   **ResourceLoader:** Resource loading.
-   **ResourceCache:** Resource caching.
-   **ResourceManager:** Resource lifecycle and access. Resources
    handles usable runtime objects, while Assets handles source content.
    `ResourceManager` caches typed CPU payloads by persistent AssetId (or
    normalized path), resolves repeated loads to one shared payload with
    reference counting, and loads single-mesh `MeshData`, complete
    `ModelData`, material, texture, shader, and audio resources.
    `MaterialData` retains base texture, normal map, tint, emissive,
    metallic, roughness, opacity, and source path. `ModelLoader` captures
    Assimp embedded textures (PNG/JPG/BMP/TGA and raw RGBA data) as
    `TextureReference` payloads alongside external references. The
    renderer owns the corresponding GPU handles.

### 2.11 ECS

Provides an Entity Component System architecture.

-   **Entity:** Entity identification.
-   **Component:** Component definitions and storage.
-   **Registry:** Entity and component registration.
-   **System:** Component processing and system execution.
-   **Query:** Component queries.
-   **Events:** ECS-related events.

### 2.12 Scene

Manages worlds, scenes, and object organization.

-   **World:** World management.
-   **SceneGraph:** Object hierarchy.
-   **SceneManager:** Scene lifecycle and switching.
-   **GameObject:** Scene object representation.
-   **Transform:** Position, rotation, and scale. Scene uses its own
    versioned persistence format.

Scene integrates with ECS and other engine systems through defined
interfaces. The current Scene supports parent-child relationships,
cycle-safe reparenting, world-transform evaluation, clear/reset, and
versioned file persistence for hierarchy, transforms, names and registered components.
Reparenting and detaching preserve local transforms; destroying an
entity removes only that entity and promotes its direct children to
roots while retaining their local transforms. Runtime components register
versioned serializers and persist asset references.

-   **Extensible Component Registry (`Scene/ComponentRegistry`):** Subsystems
    register `ComponentDescriptor` entries (name, menu category, ordering,
    uniqueness/compatibility predicate `CanAdd`, and `Add` factory) alongside
    their component serializers. The Inspector's **Add Component** menu builds
    grouped submenus dynamically (including **Physics** for Rigid Body,
    Box/Sphere/Capsule/Plane/Mesh Colliders, and Character Controller),
    preventing duplicate or conflicting physics components without hard-coded
    editor switch tables.
-   **Scene Instancing (`Scene/SceneInstancing`):** `SceneInstanceComponent`
    links an instanced scene root in a destination scene to its source
    `.scene` asset (`SourceScene`, unique `InstanceId`, `AutoRefresh`,
    `WrapperRoot`). `InstantiateSceneAsset` clones hierarchy and registered
    components into fresh unique entity IDs, rejects recursive cycles, clears
    conflicting primary cameras, regenerates nested `InstanceId`s, and never
    modifies the source file. `RefreshSceneInstance` /
    `RefreshSceneInstances` propagate source edits while preserving the
    instance root's local transform, name, parent, and `InstanceId`.
    `Editor::OpenScene` automatically refreshes instances with
    `AutoRefresh` enabled; frozen instances update only on explicit refresh.
    Users can drag `.scene` assets from the Content Browser into the
    Hierarchy or Viewport, inspect/refresh/unpack them, or open their source
    scene independently.

### 2.13 Audio

Provides audio playback and processing.

-   **AudioDevice:** Audio device management.
-   **AudioSource:** Audio playback sources.
-   **AudioListener:** Listener configuration.
-   **AudioBuffer:** Audio data management.
-   **AudioMixer:** Audio mixing and volume control.
-   **AudioEffects:** Audio processing effects.

### 2.14 Physics

Provides physical simulation, collision queries and character movement through
a replaceable backend architecture.

-   **World:** `PhysicsWorld` is Mofai's public simulation API and owns the
    backend through an internal `PhysicsBackend` interface. It initializes
    gravity, validates bodies, synchronizes scene transforms, steps simulation
    and tracks live scene entities.
-   **Backend boundary:** `PhysicsBackend.h` defines the internal backend seam
    (world lifecycle, body creation/removal/transform/velocity, stepping,
    contacts, raycasts, overlaps and shape casts). The in-tree Bullet
    implementation lives in `BulletPhysicsBackend.cpp` and is created by
    `CreateBulletPhysicsBackend()`. This boundary is internal and is not yet a
    stable third-party plugin API; replacing the backend means implementing the
    interface and swapping the internal factory while preserving the public
    `PhysicsWorld` API.
-   **Bodies:** `RigidBodyComponent` stores box half extents, sphere radius,
    capsule radius/height, mass, friction, restitution, linear/angular damping,
    collision group/mask, kinematic flag and per-axis linear/angular factors.
    Mass 0 is static, kinematics follow their Transform and push dynamic bodies.
    Colliding bodies combine restitution with the larger of the two values.
-   **Colliders:** Box, sphere, capsule, plane and mesh shapes are supported.
    Convex shapes honour Transform scale; planes and mesh colliders must be
    static or kinematic. Mesh colliders reference a model asset and mesh index
    and resolve collision triangles through `PhysicsWorld::SetMeshProvider`
    (the runtime wires this to `ResourceManager`). `PhysicsDebug` builds
    world-space wireframe segments for each shape and collects them scene-wide
    for viewport visualization.
-   **Collision:** `PhysicsWorld::Step` emits `CollisionPhase::Started`,
    `Persisted` and `Ended` events with stable First/Second entity ordering.
    Events include the average world-space contact point and a unit normal
    pointing from First toward Second. The legacy `Began` flag remains true
    only for `Started` events. Contacts are filtered by symmetric group/mask
    tests. Games receive events through `RuntimeApplication::OnCollision` or
    `PhysicsWorld::GetCollisionEvents`.
-   **Queries:** `Raycast`, `RaycastAll`, `Overlap` and `ShapeCast` accept
    `PhysicsQueryFilter` layer masks and ignored entities. Raycast and shape-cast
    results are sorted by distance and include hit points and normals.
-   **Character controller:** `CharacterControllerComponent` and
    `CharacterController` provide a dedicated kinematic capsule mover,
    separate from rigid bodies. `Move` performs collide-and-slide shape casts
    with optional step support, skin width, slope limit, ground probe and
    layer/mask filtering, and writes the resulting world position back to the
    entity's local Transform while preserving parent hierarchies. The entity
    Transform represents the capsule center; total capsule height is
    `Height + 2 * Radius`. An entity cannot have both `RigidBodyComponent` and
    `CharacterControllerComponent`.
-   **Runtime API:** Linear and angular velocity get/set, gravity get/set,
    body count and static validation are available; locked axes mask assigned
    velocities.
-   **Serialization:** The registered `RigidBody` version 1 component format is
    backward compatible; appended restitution, damping, factor and mesh keys
    are optional when loading older scenes. Character controllers serialize
    through their own registered version 1 component format.

### 2.15 Animation

Provides animation infrastructure.

-   **Skeleton:** Skeleton and bone management.
-   **AnimationClip:** Animation data.
-   **Animator:** Animation playback.
-   **BlendTree:** Animation blending.
-   **Controllers:** Animation state and control.
-   **Graph:** Animation graph definitions, state machines, transitions,
    parameters, and evaluation. The graph system orchestrates existing
    clips, controllers, and blending facilities rather than duplicating
    animation playback.

### 2.16 Navigation

Provides spatial navigation and pathfinding services for runtime agents
and gameplay systems.

-   **NavMesh:** Navigation mesh data, generation interfaces, and
    runtime access.
-   **Pathfinding:** Path queries and route generation.
-   **Queries:** Nearest-point, reachability, and navigation sampling
    queries.
-   **Movement:** Navigation-related steering or movement queries;
    actual character motion remains owned by the appropriate gameplay or
    physics integration.

Navigation may consume Scene and Physics query interfaces but must not
own scene or physics implementations.

The v0.1.5 foundation currently provides a persistent four-neighbour
walkability grid, A* path queries, and a runtime `NavigationAgentComponent`.
The Editor's Navigation panel edits this grid and previews routes. It does
not yet bake navigation meshes or query Physics for obstacle changes.

### 2.17 Networking

Provides multiplayer communication and synchronized runtime state.

-   **Transport:** Abstract network transport interfaces.
-   **Connection:** Connection, session, and peer lifecycle.
-   **Replication:** Entity and component state replication.
-   **Serialization:** Uses the shared Serialization system for network
    messages and replicated data.
-   **Authority:** Ownership, authority, and synchronization policies.

Networking must keep transport details behind interfaces and must not
make the core ECS or Scene systems depend on a specific networking
backend.

### 2.18 Particles

Provides CPU- and GPU-driven particle simulation.

-   **Emitter:** Particle emission configuration and lifecycle.
-   **Simulation:** CPU particle updates and simulation controls.
-   **GPU Simulation:** GPU-backed simulation where supported.
-   **Rendering:** Integration with Renderer for particle drawing.

Particles may use Graphics and Renderer for GPU execution and rendering,
while keeping simulation and emitter data independent of editor-only
code.

### 2.19 Terrain

Provides terrain data, generation, and editing functionality.

-   **TerrainData:** Height, material, and terrain-region data.
-   **Generation:** Terrain creation and procedural generation
    interfaces.
-   **Editing:** Runtime/editor-facing terrain modification operations.
-   **Streaming:** Optional region or level-of-detail streaming as the
    system matures.
-   **Rendering:** Integration with Renderer for terrain presentation.

Terrain owns terrain representation and operations; Renderer owns the
rendering implementation.

The current terrain foundation is a CPU heightfield with brush falloff,
binary project save/load, and OBJ export. The exported OBJ reuses the
existing Asset Importer and Renderer path; Terrain does not own a separate
GPU resource or rendering implementation.

### 2.20 Serialization

Provides shared, versioned serialization infrastructure used by engine
systems.

-   **Readers/Writers:** Common interfaces for reading and writing
    structured data.
-   **Formats:** Format-specific encoders and decoders.
-   **Versioning:** Schema and format version handling.
-   **Validation:** Input validation and clear error reporting.
-   **References:** Stable identifiers and reference-resolution support
    where required.

Serialization must remain independent of Editor and rendering APIs.
Assets, Project, Scene, Resources, and Networking may use it through
public interfaces. System-specific schemas remain owned by the systems
whose data they describe.

### 2.21 Scripting and Reflection

Keeps reflection metadata, C++ project builds, and editor workflows
separate.

-   **Reflection:** `NObject`, type registry, class inheritance,
    property metadata/access, function metadata/invocation, struct/enum
    descriptors, and object identities are independent of UI.
-   **Header Tool:** `MofaiHeaderTool` is a standalone build executable
    that uses Clang parsing and emits generated output outside
    handwritten sources.
-   **BuildSystem:** Runs CMake configure/build commands and
    captures/parses compiler output. Configure accepts an optional build
    configuration (`-DCMAKE_BUILD_TYPE=`) and build passes the matching
    `--config`.
-   **ScriptEngine:** Coordinates C++ project build operations from the
    project-root `CMakeLists.txt` into the hidden `.build/` directory
    inside the project root with an optional build configuration.
    `BuildCurrentProject` validates that the build directory resolves
    strictly inside the project root, checks `<project>/CMakeLists.txt`,
    verifies any existing build cache belongs to the same project source
    directory, generates reflection metadata, configures and builds, and
    reads CMake File API reply metadata (`codemodel-v2`) to discover
    executable targets and their concrete paths without hardcoding target
    or executable names. The latest successful build is recorded in
    `.mofai/build_metadata.txt` (CMake file, build directory,
    configuration, target, executable(s)); `IsBuildOutdated` reports when
    sources/CMake files are newer than the executable or when the recorded
    CMake file, build directory, or build configuration differ.
-   **ECS Runtime Scripting (`Scripting/Script`):** Coexists with the C++
    project build/reflection tooling above. Reusable gameplay scripts derive
    from `Mofai::Script` (`OnAttach`, `OnStart`, `OnUpdate(float)`,
    `OnFixedUpdate(float)`, `OnDestroy`), access the owning `Entity`, `Scene`,
    `Transform`, components, and `SceneRuntime`, and register via
    `MOFAI_REGISTER_SCRIPT` or `RegisterScript`. `ScriptComponent` stores an
    ordered list of `{Name, Enabled}` entries so multiple scripts can attach to
    one entity, serialize in scene files, copy/paste, and instance cleanly.
    `ScriptRuntime` is owned by `SceneRuntime` (disabled during Edit Mode
    preview), executes lifecycle callbacks in deterministic order, catches and
    records script exceptions and missing registrations without crashing
    sibling scripts, and tears down instances cleanly on disable, destruction,
    or shutdown.
-   **CodeEditorPanel:** Provides dockable, per-file editing and
    unsaved-document state inside the Editor for both C/C++ source files
    (`IsSupportedSourcePath`) and plain `.txt` assets
    (`IsSupportedTextPath`), validating UTF-8 / rejecting binary null bytes,
    preserving exact contents (including line endings and UTF-8 BOM),
    disabling C++ syntax highlighting/symbols for plain text, re-keying open
    documents after asset moves, and warning about externally rewritten
    or removed files with explicit reload.

`ScriptEngine::BuildCurrentProject` always uses `<project>/CMakeLists.txt`
and returns an explicit failure when it is missing instead of walking up
to build an enclosing workspace. Ordinary C++ classes do not inherit
`NObject`. Reflected classes explicitly use `NCLASS()` and reflected
infrastructure.

### 2.22 UI

Provides runtime user-interface functionality.

-   **Elements:** UI elements and components.
-   **Layout:** UI positioning and layout.
-   **Styling:** Visual appearance.
-   **Input:** UI interaction.
-   **Rendering:** UI rendering integration.

The `MofaiUI` target wraps the existing ImGui docking submodule with
the SDL3 platform and OpenGL3 renderer backends. `UI::ImGuiLayer` owns
the ImGui context and backend lifecycle, borrows the application's
Window and current OpenGL context, accepts native events through the
Window callback, and renders draw data without presenting the frame. The
application remains responsible for creating Graphics/Renderer first and
presenting after UI rendering. UI capture state is exposed to the
application; UI does not take ownership of the engine Input or Renderer
systems.

### 2.23 Editor

Provides visual development and engine management tools.

-   **Panels:** Editor panels.
-   **Viewport:** Scene visualization.
-   **Properties:** Object and component inspection.
-   **Hierarchy:** Scene hierarchy management.
-   **AssetBrowser:** Asset navigation.
-   **Gizmos:** Visual transformation tools.
-   **Project:** Project management.

The Editor consumes engine functionality through public interfaces
rather than owning engine implementations.

`MofaiEditor` is a separate target layered on `MofaiUI` and the
engine's public Scene, Project, and Assets APIs. Its Viewport, Scene
Hierarchy, Properties, Content Browser, Asset Tree, Console, Project
Settings, Code Editor, Game, and Project Hub are separate classes.
`Editor` owns a `ProjectManager` and exposes the active `Project` and
`AssetRegistry` to panels through `PanelContext`; `SetProjectRoot`
remains a transient in-memory root mode without creating project files.
Panels use registry records/GUIDs, show project metadata, database
state, rescan controls, and warnings, and allow rename/move only for
saved projects while re-keying open code documents. Warnings from
scan/import/dependencies flow into the Console. Project Settings exposes
editable persisted resource locations and resolved effective paths.
The Project Hub collects optional resource locations, build
configuration, and optional C++ CMake template generation. Project
Settings exposes editable persisted resource locations, read-only
project-root `CMakeLists.txt` and `.build/` info, build configuration,
built executable path, and build-freshness state. Content Browser and Properties material/shader creation use
resolved layout defaults, and `ShaderAuthoring` writes default-lit
`.vert`/`.frag` pairs without overwriting existing files.
**Project → Action Map** opens the Action Map panel, which lists registered
`.actionmap` assets, opens one for editing, creates new maps in the project
asset tree, validates and saves action/binding definitions, and reports errors
to the panel and Console. Double-clicking an Action Map in the Content Browser
opens the same panel on that asset. The Properties panel authors Plane and Mesh
colliders and `CharacterControllerComponent` alongside rigid bodies.
Scene saving uses `SceneSaveDialog` and `ProjectFolderBrowser` for
project-scoped folder navigation, folder creation, filename validation,
and `SaveSceneAs` destination normalization. `Ctrl+Shift+S` (or Scene →
Save Scene As) opens the dialog; its `Set as Primary Scene` checkbox
persists the saved scene's project-relative path as the project's
`StartupScene`. Unchecked saves preserve the existing Primary Scene,
except that moving/renaming the Primary Scene through Save As retargets
the reference to its new path. Content Browser asset renames/moves call
`Editor::HandleAssetPathMoved` to keep the open scene path and matching
`StartupScene` reference synchronized. On project open, a missing
Primary Scene file clears the dangling reference with Console feedback;
standalone runtime startup reports a specific Primary Scene error if the
file is missing or unreadable. `ProjectHub` provides
Create/Open/Import tabs with native SDL3 dialogs when available,
text-field fallback in headless environments, and main-thread-only ImGui
result marshaling. The Viewport and Game panels display Renderer-owned
off-screen targets; the panels report their content sizes and the
application resizes, releases, or recreates those targets through
`Renderer` without introducing an Editor-specific rendering system. The
default dock layout places the Viewport across the centre with Game
as an alternate tab, Hierarchy above Properties in an even right column
with Asset Tree and Project Settings as alternate tabs in those docks,
and Content Browser with Console as bottom-centre tabs (Console selected
by default). Asset Tree and Project Settings are hidden by default but
stay registered and toggleable from the Panels menu. Game and C++ Editor
are created on demand when first shown from the Panels menu (or by
Play/Build and opening a source file respectively). Closing a panel
removes it from the workspace; reopening it restores it to its default
dock and focuses its tab. The first workspace frame builds this layout,
the Panels menu's Reset Layout restores the default workspace panels
without forcing hidden opt-in or on-demand panels open, and
`SetLayoutFile` makes ImGui load and save customized docking state
between sessions. A `.version` marker beside the layout file discards
persisted layouts from older schema versions once so the new default
applies.

`EditorSelection.h` provides the display-name, handle, and ancestry
helpers shared by the Hierarchy and Properties panel: named entities show
their NameComponent, unnamed entities use `Entity <index>`, and handles
render as `index:generation`. `PanelContext` carries both the primary
`Selection` pointer and an optional `SelectedEntities` vector; `Editor`
keeps the underlying multi-selection normalized, deduplicated and filtered
against the active scene. The Hierarchy lists live entities under their
display names with per-entity ImGui IDs, tooltip handles, Ctrl/Shift
multi-selection with range anchors, selection synchronization and a context
menu for Focus in Viewport, Rename, Duplicate, Detach from Parent, and
Delete. Drag-and-drop reparenting uses a hierarchy payload and relies on
`Scene::SetParent` to reject cycles. Duplicate and Delete operate through
`Editor` APIs so they are recorded as undoable transactions rather than
mutating the scene directly. The Properties panel follows the selection: for
one entity it shows an editable entity name and handle, Transform editing
with degree-based rotation cached to the quaternion and resynchronized on
external changes, per-field reset context menus and Reset Transform, a parent
picker excluding the entity and its descendants, world position, Focus in
Viewport, and Renderable/Camera/Physics Rigid Body/Audio/Animator/Particle/
Navigation component editors. Add Component offers Rigid Body for entities
without one; the Rigid Body section edits shape and dimensions, kinematic/
static/dynamic state, mass, friction, restitution, damping, collision group/
mask and axis locks, and can remove the component. Physics edits use deferred
undoable scene-change notifications. For a multi-selection it lists the selected entities and exposes
Duplicate, Delete and Clear actions. Transform fields apply the active
snapping steps when snapping is enabled, and property edits commit history
entries as deferred transactions once the active widget releases. Panels
return to their dock through a pending `EditorPanel` redock request applied
before `ImGui::Begin`.

`UndoHistory` stores bounded before/after serialized scene snapshots with
their selected entity indices. `Editor` wraps create, spawn, duplicate, delete
and property mutations in transactions or `NotifySceneChanged` calls, while
`UndoHistory` itself provides the linear cursor, labels, redo truncation and
capacity trimming. Applying a snapshot reloads the edit scene through the
normal `Scene::Load` path and restores selection by entity index; registered
scene components round-trip through the existing serializers. Ctrl+Z/Ctrl+Y
(Ctrl+Shift+Z) and the Edit menu invoke undo/redo, and Ctrl+D/Delete invoke
selection operations. Editor viewport clicks honor Ctrl/Shift additive
selection, and `ViewportController` applies the same transform delta to every
snapshot in the selection. `TransformGizmo` builds its frame around the
average world position of the selected roots, uses the first entity's
orientation for Local space, supports `TransformSnapSettings` for translation,
rotation and scale steps, and reports one commit after a drag releases so the
Editor can record a single transform history entry.

`Editor` owns the Project Hub, Game Panel, and Code Editor through
`std::unique_ptr` and creates them lazily. At normal launch the Project
Hub is present alone: while it is visible only the hub is rendered,
workspace panels are not measured, and render sizes stay empty. A
successful Create/Open/Import marks the hub for deferred destruction
after rendering so member callbacks never destroy the active hub; failed
or cancelled operations keep it alive with inline state. Hiding keeps
the hub instance available, while **Project → Switch Project...**
creates/shows it again after destruction. The Game Panel is created on
demand when first shown from the Panels menu, Start Play, or
TriggerProjectBuild; its instance is reused, it docks as a tab beside
the Viewport, and its render target is released when the panel size
becomes zero or on shutdown. `Editor` also owns a `GameProcess`
(POSIX fork/exec or Windows `CreateProcess`) for the separate Build/Play
workflow: Build configures/builds the project-root `CMakeLists.txt` into
`.build/` with the configured build configuration and tracks executable
metadata;
Play Built Project launches the latest recorded executable with the
active `.mofai` file as `argv[1]` without rebuilding, rejecting missing
or outdated executables with Console feedback; Stop Game Process
terminates it. The process is polled non-blockingly each frame, exit
codes are logged, and switching/closing projects or destroying the
Editor stops it. The existing in-editor Play Mode remains a separate
scene-simulation workflow. The C++ Editor is absent until a
supported source file is opened; `PanelContext::Owner` resolves it
through `Editor::OpenSourceFile`/`OpenSourceAtLocation` (Content Browser
double-click and Console diagnostic jumps), one instance is reused
across files, and it is destroyed once closed with no open documents.
Rename/move re-keying applies only when a C++ Editor instance exists.
`PanelContext` stores `Owner` rather than a raw Code Editor pointer,
avoiding dangling references as lazily owned panels are released.

The Properties panel includes a material editor for the selected renderable's
bound material asset: base/albedo tint, opacity, emissive color, metallic,
roughness, base texture and normal-map references, a generated preview
swatch/thumbnail, Apply/Revert/Reload controls, and an asset creation
dialog for new `.artmat` files. The Content Browser also exposes
New Material and Assign to Selected Entity actions. `MaterialAuthoring`
helpers create, read, validate, and save material assets relative to the
project registry, and material changes reset runtime bindings so the
viewport renderer reflects edits.

The Properties panel exposes the persistent Audio Source fields and transient
Play/Pause/Stop controls. Its audio-clip list comes from registered audio
assets. The Audio Mixer panel edits volume and pitch and controls playback
for all sources in the active scene. `AudioSystem` applies those values to
OpenAL during runtime updates. The Properties panel also selects animation clips
from the selected model's imported clips and edits speed, time, loop and
playing state. The Animator and its renderable must reference the same model.

`MofaiParticles` provides a deterministic CPU emitter simulation and a
versioned `ParticleEmitterComponent`. Runtime scenes update it alongside
animation and audio. The Properties panel edits emission rate, lifetime, velocity,
acceleration, size, count, and start/end colors. The optional Particle Preview
panel advances a preview simulation and draws the live particle state in a
2D X/Y canvas. This is an authoring preview and is not a 3D particle renderer.

#### Scene object creation

The Scene menu and Hierarchy open the Object Creation window. Its
Objects category creates an empty entity or one of six unit primitives:
Cube/Box, Sphere, Cylinder, Capsule, Plane, and Quad. Its Cameras category,
the Hierarchy context menu's Create Entity submenu, and the Scene/Hierarchy
Create Entity → Cameras → Camera3D actions create real scene entities with a
Transform and `CameraComponent`; the first camera becomes Primary and later
cameras start non-Primary. Light and UI categories reserve the future
grouping and currently report that no objects are available. Primitive OBJ geometry is generated lazily under
`assets/models/primitives/`; a shared default lit material and its GLSL
files are added under `assets/` when first needed. Existing files are
preserved. The asset registry scans and saves the generated assets, and
`ResourceManager` validates their model and material data before the
Editor creates an entity with a `RenderableComponent` referencing their
persistent asset IDs. Repeated creations reuse the same asset records.
Created entities are selected immediately, so the Hierarchy and Properties
show the new object and its transform/renderable data. Empty entities do
not require a project. Primitive creation requires an initialized project
asset registry. Deleting a scene entity does not delete its shared files.

#### Model asset spawning

The Content Browser keeps single-click selection as inspection/navigation and
uses double-click by type: scenes open, supported source files open in the
C++ Editor, and model assets spawn into the active edit scene. Models are
loaded through the project's `ResourceManager` and the existing Assimp
backend in `ModelLoader`. Enabled and tested formats are `.obj` (including
`.mtl` material references), `.fbx`, `.gltf`, `.glb`, `.dae` (Collada), `.stl`,
`.ply`, and `.3ds`, classified and detected case-insensitively. Unsupported,
missing, malformed, or unknown-format files fail with explicit errors instead
of a partial model.

`ModelData` remains independent of Assimp and preserves positions, normals,
UVs, tangents/bitangents, indices, every static and skinned mesh instance,
the imported node hierarchy with local and accumulated world transforms,
material colors/opacity/shininess/metallic/roughness, texture references
with semantic/path/UV index, skeleton bones/inverse binds, skin influences,
and animation clips. `ResourceType::Mesh` loads a single mesh (static or
skinned) as `MeshData` and rejects multi-mesh models rather than silently
discarding extra meshes; `ResourceType::Model` loads the complete
`ModelData`. Both remain cached by AssetId or normalized path through the
existing `ResourceManager`, and a single path can be cached independently
for each typed resource.

A model with multiple static or skinned meshes becomes a root entity with
one `RenderableComponent` per mesh, using child entities for additional
meshes. Every component keeps the registered model asset GUID and the
selected mesh index. The root receives the first mesh's accumulated imported
node transform, and additional child entities receive transforms relative to
that root, preserving each mesh's imported world placement. The root becomes
the current selection. Spawning a model calls `PrepareImportedModelMaterials`,
which creates or reuses per-material `.artmat` assets under
`assets/materials/imported/`, preserves imported colors, opacity,
metallic/roughness, and texture assignments per mesh's `MaterialIndex`,
extracts embedded textures to PNG under `assets/textures/imported/`,
references project textures in place, copies textures outside the project
root under the project's imported texture folder, and falls back to the
default lit material when an imported material has no usable source.
Imported material assets are reused on subsequent spawns. Vertex normals
and tangents/bitangents are uploaded, and the default lit shader performs
normal mapping when a normal map is assigned. Invalid assets leave the
scene unchanged and report the import error in Console.

#### Editor Viewport 2.0

The application owns the Viewport and Game color targets and presents
the frame. The two tabs have independent images and cameras. The Game
tab uses the application's camera and ordinary scene draw path. The
Viewport uses an `EditorCamera` and `ViewportRenderer` for editor-only
passes.

`GraphicsDevice` owns OpenGL framebuffer, texture, mesh and program
objects. `Renderer` exposes their handles and orchestrates scene draws
and directional shadow passes. A shadow target contains a depth texture
and is rendered before the color target because render targets cannot be
nested. The viewport owns its environment resources, shadow map, and an
optional post-processing scene target, releasing them before Renderer
shutdown. The pass order is directional shadows, sky, scene (opaque then
translucent), lit ground, grid, optional physics debug wireframes and
gizmo, followed by an optional post-processing copy to the requested
viewport target. Shadow bias and strength come from the environment
settings and drive the ground and `DefaultLit` shaders. Each draw supplies
its depth, blend and polygon-offset state, which the device restores after
the draw. Environment initialization failure leaves a clear and scene
fallback and reports the error to the Editor Console.

`ViewportPanel` owns ImGui input capture and supplies a UI-independent
input snapshot to `ViewportController`, including additive selection state
and toolbar snapping controls. The controller owns camera navigation,
selection requests, gizmo modes and drag state. Selection is shared with the
Hierarchy and Properties panel. Picking intersects transformed mesh bounds, so
it approximates the visible triangles. `TransformGizmo` and `TransformMath`
evaluate drags from an initial local transform for one or many selected
entities. Release commits the last valid result and reports a single commit
flag; Escape, focus loss, a hidden panel or a scene change cancels the drag
and restores every snapshot. The renderer draws normal handles with depth
testing and highlighted handles as an overlay. The toolbar exposes editable
translation, rotation and scale snap steps plus a Physics Debug toggle. When
enabled, the viewport uploads `BuildColliderDebugLines` output into a reusable
line-topology mesh and draws depth-tested, colour-coded wireframes (static,
dynamic and kinematic) before the gizmo pass. `MeshPrimitive::Lines` is
supported by `GraphicsDevice`/`Renderer` mesh creation alongside triangles.

Transform storage remains TRS. World rotation requires a rigid or
uniformly scaled parent, and operations requiring shear or singular
transforms are rejected. Scene files do not serialize `MeshRenderer`
handles or settings. Per-instance picking bounds remain future work. Lighting
and shadow reception require shaders to implement the optional uniform
contract in the Renderer section. The editor ground supports it by default.

### 2.24 Engine

Provides the central interface for initializing, coordinating, and
shutting down engine systems.

-   **Configuration:** Engine configuration.
-   **Lifecycle:** Initialization and shutdown.
-   **Systems:** System registration and coordination.
-   **Engine Interface:** Public engine entry point.

The Engine coordinates systems without absorbing their implementations.

## 3. System Relationships

Systems must maintain controlled dependencies.

### Dependency Guidelines

-   Core must not depend on higher-level systems.
-   Platform provides operating-system functionality to other systems.
-   Window uses Platform abstractions.
-   Input integrates with Window and Platform.
-   Math provides reusable mathematical functionality.
-   Graphics provides low-level GPU infrastructure.
-   Renderer builds upon Graphics.
-   Assets manages source content and asset identity; Assets must not
    depend on Editor, UI, ImGui, or OpenGL.
-   Project manages project settings and lifecycle over Assets and
    filesystem/Core; Project must not depend on Editor, UI, ImGui, or
    OpenGL.
-   Editor integrates with Project and Assets through their public APIs
    in the direction
    `Editor -> Project -> Assets -> std::filesystem/Core`.
-   Resources manages runtime resource access and lifecycle.
-   ECS must not depend on Graphics.
-   Scene may integrate with ECS, Assets, and Resources.
-   Audio and Physics must remain independent of Graphics.
-   Animation may integrate with ECS and Scene; Animation Graph is a
    module within Animation.
-   Navigation may consume Scene and Physics query interfaces without
    owning either system.
-   Networking may integrate with ECS, Scene, and Serialization through
    controlled interfaces; core gameplay systems must not depend on a
    specific transport.
-   Particles may integrate with ECS, Graphics, and Renderer while
    keeping simulation data independent of rendering backends.
-   Terrain may integrate with Scene, Assets, Resources, Graphics, and
    Renderer through public interfaces.
-   Serialization provides shared data encoding, decoding, validation,
    and versioning services without depending on the systems that use
    it.
-   Jobs and Profiling are Core services; Jobs may use Platform
    threading primitives, while GPU profiling requires a controlled
    Graphics integration.
-   UI may integrate with Input and Renderer.
-   Scripting communicates through controlled engine bindings.
-   Editor consumes public engine interfaces.
-   Engine coordinates initialization and system dependencies.

Avoid circular dependencies and unnecessary coupling.

## 4. Repository Structure

The repository separates engine implementation, external dependencies,
and consuming applications.

``` text
Mofai/
├── Engine/
│   ├── Mofai/
│   │   ├── Animation/
│   │   │   └── Graph/
│   │   ├── Assets/
│   │   ├── Audio/
│   │   ├── Core/
│   │   │   ├── Jobs/
│   │   │   └── Profiling/
│   │   ├── ECS/
│   │   ├── Editor/
│   │   ├── Graphics/
│   │   ├── Input/
│   │   ├── Math/
│   │   ├── Navigation/
│   │   ├── Networking/
│   │   ├── PCH/
│   │   ├── Particles/
│   │   ├── Physics/
│   │   ├── Project/
│   │   ├── Renderer/
│   │   ├── Resources/
│   │   ├── Scene/
│   │   ├── Scripting/
│   │   ├── Serialization/
│   │   ├── Terrain/
│   │   ├── UI/
│   │   ├── Window/
│   │   └── Mofai.h
│   │
│   ├── External/
│   └── CMakeLists.txt
│
├── Sandbox/
│   ├── src/
│   └── CMakeLists.txt
│
├── Docs/
│   ├── Architecture/
│   └── Progress/
│
├── Tests/
│
└── CMakeLists.txt
```

### Organization Rules

1.  Each subsystem owns its headers and source files.
2.  Related headers and source files should be colocated.
3.  Major subsystems should provide public umbrella headers.
4.  Internal implementation details must not leak through public
    interfaces.
5.  Avoid implementation files directly inside subsystem root
    directories.
6.  External dependencies belong inside `Engine/External/`.
7.  Sandbox must remain separate from engine implementation.
8.  Directories must reflect actual functionality, not speculative
    requirements.

## 5. Build Architecture

Mofai uses CMake and is organized around three primary build
configurations.

  Target    Responsibility
  --------- ---------------------------------------------------------------
  Root      Project configuration and subdirectory management
  Engine    Builds engine subsystem libraries and the `Mofai` aggregate
  Sandbox   Builds an editor application linked against `MofaiEditor`

Engine sources are organized as explicit per-subsystem static library
targets with explicitly listed source files and target-scoped dependencies.
Header-only utilities such as `MofaiMath` use `INTERFACE` targets. The
`MofaiRuntime` target links the runtime subsystems, `MofaiUI` and
`MofaiImGui` provide the interface layer, and `MofaiEditor` links the
subsystems it needs in addition to the runtime. The `Mofai` aggregate target
remains as a compatibility aggregate over the base runtime/engine subsystems so
existing consumers still work. Engine headers are exposed under `Mofai/`, so
the umbrella include is `#include <Mofai/Mofai.h>` with `using namespace Mofai;`.

Sandbox consumes the editor through CMake target linking:

``` cmake
target_link_libraries(Sandbox PRIVATE MofaiEditor)
```

Games consume the runtime through:

``` cmake
target_link_libraries(OrbitDemo PRIVATE MofaiRuntime)
```

Only targets in the selected link graph are compiled; editor sources are not
built for standalone runtime targets, and unrelated third-party implementations
are not required unless a selected module uses them.

### Build Requirements

-   C++20.
-   CMake-managed compilation.
-   Centralized dependency configuration.
-   Target-based include directories and linking.
-   PCH used only as a compilation optimization.
-   Platform-specific definitions and configuration kept controlled.

## 6. External Dependencies

Third-party libraries are maintained separately from engine-owned code
under `Engine/External/`.

Current dependency selections:

-   SDL3 --- Windowing and platform interaction.
-   GLM --- Mathematics.
-   Bullet --- Physics.
-   OpenAL Soft --- Audio.
-   Assimp --- Asset importing.
-   stb --- Image and related utilities.
-   ImGui --- Editor interface.
-   spdlog --- Logging.
-   glad --- OpenGL loading.
-   Catch2 --- Testing.

Dependencies must be managed through CMake targets where appropriate.
Avoid exposing third-party implementation details through public Mofai
interfaces unless required.

## 7. Development Status

The architecture describes both existing organization and intended
future functionality.

-   **Existing:** Directories and files currently present in the
    repository.
-   **In Progress:** Functionality currently being developed.
-   **Planned:** Architecture or functionality intended for future
    implementation.

A directory's existence does not mean its subsystem is implemented.

### Implemented

-   **Core:** spdlog-based logging, aligned allocation with statistics
    and STL-compatible allocator, thread-safe typed event
    queue/dispatcher, frame clock, and explicit time-step value. Jobs
    and Profiling remain planned unless their implementations are
    independently verified.
-   **Math:** GLM-backed vectors, matrices, and quaternions under the
    Mofai Math umbrella.
-   **ECS:** Generational entity handles and dense component storage
    with mutable/read-only multi-component iteration.
-   **Scene:** Entity creation, parent-child hierarchy, cycle-safe
    reparenting, composed world transforms, clear/reset behavior, and
    versioned file persistence for hierarchy and built-in Transform
    values.
-   **Window/Input:** SDL3 window lifecycle/events,
    keyboard/mouse/gamepad input foundations, UTF-8 text events,
    per-frame input state, and bindable named input actions.
-   **Graphics/Renderer:** SDL-managed OpenGL 3.3 core context, GLAD
    loading, depth-tested indexed mesh rendering, shader compilation,
    and persistent Renderer-owned mesh/shader/texture handles. Materials
    load from `.artmat` descriptions with relative shader/texture/normal
    paths and tint, emissive, metallic, roughness, and opacity properties;
    the default lit shader supports normal mapping and these PBR-style
    inputs. Scene drawing sorts opaque and translucent passes, supports
    optional render-target post-processing (exposure, Reinhard/ACES tone
    mapping, saturation, vignette, gamma), exposes per-frame draw
    statistics, and filters directional shadows with 3x3 PCF plus
    configurable bias and strength in the built-in lit shaders. The
    runtime resource layer provides caching. Cross-API rendering and
    RenderGraph remain deferred.
-   **Assets:** Persistent GUID identity, extension classification,
    content hashing, versioned asset database with atomic
    save/`.bak`/`.corrupt` recovery, dependency extraction for `.artmat`
    files, transactional registry scanning and reconciliation,
    dependency-referencing move/rename operations with warnings, and the
    legacy read-only `AssetCatalog`. Imported model materials and embedded
    textures are preserved through the editor authoring/import helpers.
-   **Project:** `.mofai` settings files (`mofai_project 1`), plus
    read/write compatibility for existing `.art`/`.artnae/` projects,
    `ProjectSettings`, `ProjectFile`, `Project`, and `ProjectManager`
    create/open/import flows with rollback and active-project
    preservation. Project and Assets have no Editor/UI/ImGui/OpenGL
    dependencies.
-   **Scripting/Reflection:** Header tool, reflection metadata
    (`NObject`, `NCLASS`, descriptors), build system with build
    configuration flags, and `ScriptEngine` project build coordination
    using the project-root `CMakeLists.txt`, hidden `.build/` output with
    project-root containment validation, missing-`CMakeLists.txt` guard,
    CMake File API executable discovery, persisted build metadata, and
    outdated-build detection.
-   **UI:** Separate `MofaiUI` target wrapping ImGui docking with
    SDL3/OpenGL3 backends, native event forwarding, frame lifecycle, and
    input-capture queries.
-   **Editor:** Separate `MofaiEditor` target with Viewport, on-demand
    Game, Scene Hierarchy, Properties, Content Browser, Asset Tree,
    Action Map, Console, Project Settings, on-demand Code Editor, and lazy Project
    Hub; renderer-owned off-screen targets (released when Game closes),
    centralized theme, default/resettable dock layout (centre Viewport,
    right Hierarchy/Properties split, bottom Content Browser/Console tabs,
    Asset Tree hidden by default), versioned layout migration,
    project/registry-backed panels, warnings, rename/move with
    code-editor re-keying, external file rewrite warnings/reload,
    Project menu with Switch Project, and separate Build Current Project /
    Play Built Project / Stop Game Process actions. The Project Hub is
    the first-launch interface and is destroyed after a successful
    project operation.
-   **Sandbox:** Starts with an empty scene; accepts an optional `.mofai`
    (or legacy `.art`) path argument to open a project and otherwise shows
    only the Project
    Hub. After a successful Create/Open/Import the hub is destroyed and
    the workspace appears.
-   **Tests:** Catch2 suites for Core, ECS, Math, Assets,
    ProjectManager, Editor integration, and an offscreen OpenGL graphics
    smoke test. CI runs the graphics smoke test with Xvfb/Mesa.

### Known limitations and planned work

-   Assets track dependencies but do not rewrite source files on
    rename/move. Renaming or moving a dependency asset (for example a
    shader or texture referenced by `.artmat`) can leave relative
    `.artmat` paths broken; the registry reports dependent assets as
    warnings but requires manual editing. Runtime resource
    loading and scene asset references are described in the v0.1 section below.
-   Project creation/opening/import is headless-safe; Project Hub fields
    are simple text fields, there is no recent-project list or custom
    template gallery, and native SDL3 dialogs require a real windowed
    video driver. Scene saving uses an in-editor project-scoped folder
    browser and filename field rather than a native OS save dialog.
-   Building a user project requires an existing `CMakeLists.txt` at the
    project root by default, or at the configured `CMakeRoot`; Mofai can
    optionally generate a minimal root CMake/C++ starter on request, but
    does not overwrite existing CMake files. Projects with multiple
    executable targets record all discovered executables but Play chooses
    the newest executable artifact. Build freshness uses file timestamps
    and configured root/build directory/configuration rather than content
    hashes or a background watcher.
-   No OS file-association registration/installer is provided; `.mofai`
    (or legacy `.art`) files can be passed to Sandbox via CLI or an
    existing association.
-   External file change detection is refresh/frame based rather than a
    background file watcher.
-   Animation Graph, Navigation, Networking, Particles, Terrain, shared
    Serialization, Jobs, and Profiling remain planned. RenderGraph remains
    planned. The current forward renderer uses a
    single directional shadow map, single-pass fullscreen post-processing
    (no bloom, SSAO, or anti-aliasing), and transparency classification
    based on tint alpha/material opacity rather than arbitrary shader
    blend modes. `RenderStatistics` reports draw counters, not GPU
    timings.
-   Existing Project, Assets, and Scene persistence use system-specific
    implementations. Introducing the shared Serialization subsystem is
    an architectural consolidation, not a claim that those systems
    already use a common serialization framework.
-   Imported `ModelData` materials and textures are bound by the editor
    spawner through `.artmat` assets and the default lit shader. A compiled/
    binary model asset format and a shader-graph/material-instance system
    remain future work.
-   Current third-party dependencies are SDL3, GLM, Bullet, OpenAL Soft,
    Assimp, stb, ImGui, spdlog, glad, and Catch2; no additional
    third-party libraries were introduced for the project/asset system.


## Native runtime v0.1

`MofaiRuntime` provides the native game lifecycle through
`RuntimeApplication`. It links the engine UI layer for optional in-game UI
and has no dependency on `MofaiEditor`. The application opens a project,
loads the startup scene, processes input, runs a fixed physics timestep,
evaluates animation and audio, and submits the scene through the existing
OpenGL renderer. Games implement lifecycle hooks and access public engine
services. The editor remains a separate target.

`ResourceManager` resolves persistent AssetIds through the existing registry.
Repeated loads acquire the same typed CPU payload and require matching releases.
Assimp imports `.obj` (with `.mtl` material references), `.fbx`, `.gltf`,
`.glb`, `.dae`, `.stl`, `.ply`, and `.3ds` models, stb decodes textures, WAV
decoding produces PCM, and material descriptions refer to shader and optional
texture files. Imported `ModelData` preserves multi-mesh instancing, node
hierarchy/world transforms, normals, UVs, tangents/bitangents, material
descriptions/texture references, skeletons, and animation clips. Runtime
renderer bindings own GPU meshes, shaders, textures and materials. Static
meshes and materials are shared, while skinned meshes have per-instance
vertex storage updated from sampled poses. Editor model spawning resolves
imported per-mesh materials into project `.artmat` assets, copies or extracts
textures (including embedded Assimp textures), and binds base/normal textures
and material properties through the default lit shader.

Scenes persist names, hierarchy, transforms and registered versioned component
records. Call `RegisterRuntimeComponents` before reading or writing runtime
components outside the application. Unsupported component versions and unknown
components produce load warnings. Camera data is registered by Scene. Shared
`Scene/CameraUtils` helpers locate the single Primary camera, transfer Primary
status without allowing duplicates, and normalize conflicting primaries when a
scene loads (keeping the first camera and recording a warning).
In the editor viewport, `Editor/CameraDebug` generates editor-only wireframe
camera icons (body, flared lens hood, up indicator, and short forward arrow
along `-Z`, color-coded for Primary vs. secondary) for all live
`CameraComponent` entities, plus full near/far clipping-plane frustums and
forward arrows for selected cameras. These overlays reuse `ViewportRenderer`'s
existing `MeshPrimitive::Lines` debug-line pipeline and are excluded from game
rendering. `ViewportPicking` exposes the icon's orthonormalized local bounds so
cameras can be picked directly in the viewport. An optional picture-in-picture
camera preview renders the selected camera through a dedicated offscreen target
(`ViewportRenderer::RenderCameraPreview`) with sky, lighting, and scene geometry
only—no editor icons, frustums, grid, physics debug wireframes, or gizmos.
`SceneRuntime` owns the runtime `PhysicsWorld`, `CharacterController` and
`ActionMapRuntime`, plus the mesh-collider provider backed by
`ResourceManager`. `RuntimeApplication` evaluates action maps from the current
low-level `Input` before `OnGameUpdate`, runs `OnGameFixedUpdate` before each
fixed physics step, and forwards `CollisionEvent` phases to `OnCollision`.
Native games can thus follow `Player Input → Action Map → Character
Controller → Physics World → Scene Transforms → Camera System` through
`GetActionMaps()`, `GetCharacterController()`, `GetPhysics()` and
`AddActionMapFromAsset()`. `SceneRuntime` exposes the same Action Map and
character APIs so Editor Play Mode and standalone executables share one
implementation.

Physics uses the replaceable backend boundary described in Section 2.14;
Bullet remains the initial backend for rigid bodies, queries, contacts and
capsule shape casts. Collision events carry Started/Persisted/Ended phases,
contact point and First-to-Second normal. Colliders include box, sphere,
capsule, plane and mesh; characters use the dedicated kinematic controller
rather than a rigid body. OpenAL owns its device, context, sources and shared
buffers. Shutdown releases audio and physics before resource data, and GPU
bindings before the renderer and window.

The first version uses CPU skinning and a single primary camera. Native games
build with CMake and use the public lifecycle hooks; see `Games/OrbitDemo`.
Networking, terrain, particles, advanced navigation, animation graphs,
RenderGraph, additional graphics backends, profiling and a complete scripting
language are deferred.

## Editor Play Mode

The Editor uses the shared `SceneRuntime` for simulation and renderer bindings.
Opening a project loads its configured Primary Scene (`StartupScene`) when the
file exists; a missing file is cleared with feedback instead of leaving a
dangling reference. Scene assets can also be opened from the Content Browser.
The editable scene owns its preview bindings, which are refreshed without
advancing physics or audio.

Play serializes the registered scene components into an in-memory snapshot and
loads a separate runtime scene. Fixed physics steps, animation and audio run
on that copy. The Game panel renders through the scene's Primary
`Camera3D`, selected via `Scene/CameraUtils`; the runtime and Editor log a
clear warning when no Primary camera exists instead of silently rendering an
empty screen. Pause freezes
simulation and active audio sources, and Resume continues the same copy.
Stop releases runtime resources and restores the original scene and selection.
Saving is available only in Edit mode through Scene → Save Scene.

Editor Play Mode evaluates registered Action Map assets from the editor's
current `Input` when available, drives the shared `SceneRuntime` physics and
character controller, and uses the same public Action Map API as native games.
Native `RuntimeApplication` game hooks run in standalone executables.
Editor Play Mode currently simulates registered scene components. It does not
load or execute a native game's executable or C++ hooks inside the Editor;
the separate **Build → Play Built Project** action launches that standalone
executable as an external process, passing the active `.mofai` file so the
runtime loads the Primary Scene and renders through its Primary Camera.

## Editor 0.1.3 Architecture, Workspaces & Production Export

- **Theme & Layout (`EditorTheme`, `MofaiTheme`):** Palette tokens, metrics, and
  crisp drawlist vector icons reproduce the `Agent/NewEditor.webp` dark
  slate-obsidian theme with Mofai Orange (`#F2821E`) accents. The default dock
  schema (`LayoutSchemaVersion = "4"`) arranges the top menu/toolbar + scene
  tab bar, upper-left `Viewport`, right-hand `Hierarchy` (54%) over
  `Inspector` (46%), bottom-left `Asset Browser` / `Console`, and bottom-right
  authoring workspace dock (`Material`, `Terrain`, `Animator`, `UI`,
  `Particle System`, `Audio`, `Cinematics`).
- **Reusable Infrastructure:** `EditorCommandRegistry` centralizes editor
  actions/shortcuts/predicates; `EditorTimeline` provides shared transport,
  ruler, orange playhead scrubber, tracks, clips, and draggable keyframes for
  `AnimatorPanel` and `CinematicsPanel`.
- **Material Uniqueness & Drag-and-Drop:** `MaterialAuthoring` adds
  `IsDefaultMaterialAsset`, `CountSceneMaterialReferences`,
  `GenerateUniqueMaterialPath`, and `MakeMaterialUnique`. `DefaultLit.artmat`
  is protected against accidental global edits through explicit **Make Unique**
  and **Make Unique & Apply** workflows. `Editor::AssignMaterialToEntity` and
  `Editor::MakeMaterialUniqueForEntity` are undoable and handle
  `MOFAI_ASSET_MATERIAL` drag-and-drop into `Inspector` and `Viewport`.
- **Runtime Sequence & UI Canvas:** `Animation/Sequence` (`CinematicSequence`)
  stores versioned `.mofaisec` Camera/Transform/Audio tracks, clips, and
  keyframes with Linear/Step/Smooth interpolation and evaluates directly onto
  `Scene` entities. `UI/UICanvas` stores versioned `.mofaiui` widget trees
  (`Panel`, `Text`, `Button`, `Image`, `Slider`, `ProgressBar`) edited by
  `UIEditorPanel`.
- **Production Export (`Project/ExportPipeline`):** `ExportGameBundle` stages
  distributable game bundles separately from project compilation (`.build/`),
  copying the built executable, `.mofai` project file, and non-source runtime
  assets while generating `export_manifest.json` and reporting missing startup
  scenes or build artifacts. `ProductionPanel` exposes both build and export
  stages clearly.
# Editor scene documents

The editor maintains one `SceneDocument` per open scene tab. Each document owns a
separate `Scene` (or, for the host-provided initial scene, a non-owning scene
reference), file path, saved snapshot, selection, viewport camera and display
settings, visibility overrides, and undo/redo history. Switching tabs stores the active editor state and binds the editor's
scene-facing panels to the selected document. Scene instances remain serialized
entities inside a document and do not participate in document ownership.
Viewport visibility overrides are stored per document and filter that document's
editor draw list; they do not alter runtime scene data or other open documents.

Saving writes only the active document. The document's saved snapshot is updated
after a successful save; a snapshot comparison drives its modified marker and
close prompt. A document close operates on its own vector entry and restores the
next open document without clearing another scene's registry or history.
