# Mofai Game Engine

Mofai is a modular game engine foundation written in C++20. The project aims to provide a flexible, efficient, and maintainable base for game development.

## Build

Requirements:

- CMake 3.22 or newer.
- A C++20 compiler and a C compiler for the vendored SDL3 build.
- SDL3 platform development dependencies for the native video backend. On Linux, SDL3 detects the available X11 and Wayland development packages during configuration.

Configure and build the engine and Sandbox:

```sh
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

On machines with limited RAM or CPU headroom, build single-threaded instead (`cmake --build build -j 1`).

## Installing the Mofai Runtime SDK

Mofai can be installed as a self-contained, relocatable CMake SDK containing the public runtime headers, GLM headers, precompiled static libraries, `MofaiConfig.cmake`, and `MofaiHeaderTool`:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build --parallel
cmake --install build --prefix /path/to/mofai-sdk
```

To skip installing the SDK during a source build, configure with `-DMOFAI_INSTALL_SDK=OFF`.

Installed layout (using standard `GNUInstallDirs`, so `lib/` or `lib64/` matches your platform):

- `bin/MofaiHeaderTool` — build-time reflection tool
- `include/mofai/` — public engine/runtime headers (excluding Editor internals)
- `include/mofai/Core/EngineVersionConfig.h` — generated engine version header (`0.1.0`)
- `include/mofai/third_party/glm/` — vendored GLM headers required by Mofai public headers
- `lib/mofai/` (or `lib64/mofai/`) — precompiled `libMofaiRuntime.a` and its transitive static dependencies
- `lib/cmake/Mofai/` (or `lib64/cmake/Mofai/`) — `MofaiConfig.cmake` and `MofaiConfigVersion.cmake` (`SameMinorVersion` compatibility)

The installed SDK is relocatable: you can move the entire prefix directory to another location and `find_package(Mofai REQUIRED)` will continue to work. Source builds also generate a build-tree config at `build/cmake/Mofai/MofaiConfig.cmake` so game projects can build directly against a checkout without copying static libraries.

> **Distribution note:** Fedora RPM packaging is described in [packaging/README.md](packaging/README.md). Other native installers, DEB packages and multi-version management are not yet implemented.

### Build a standalone C++ game with the SDK

Generated C++ projects (via **Create Project → Generate C++ CMake project**) use `find_package(Mofai REQUIRED)` and link against `Mofai::Runtime` — they do **not** compile the Mofai engine source via `add_subdirectory()`. Deleting a game's `.build/` directory never requires rebuilding Mofai.

Minimal `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.22)
project(MyGame LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Mofai REQUIRED)

add_executable(MyGame src/main.cpp)
target_link_libraries(MyGame PRIVATE Mofai::Runtime)
```

Configure and build using either the installed SDK or a source build tree:

```sh
# Against an installed (or relocated) SDK:
cmake -S . -B .build -DCMAKE_PREFIX_PATH=/path/to/mofai-sdk
cmake --build .build

# Or point directly at the CMake package directory:
cmake -S . -B .build -DMofai_DIR=/path/to/mofai-sdk/lib64/cmake/Mofai
cmake --build .build

# Or use a Mofai source build tree (no engine rebuild, no archive copy):
cmake -S . -B .build -DMofai_DIR=/path/to/Mofai/build/cmake/Mofai
cmake --build .build
```

You can also set the `MOFAI_SDK_DIR` or `Mofai_DIR` environment variable. When building from inside the Editor, Mofai automatically discovers the matching SDK (checking `MOFAI_SDK_DIR`, `Mofai_DIR`, paths relative to the running executable, and the build-tree config) and passes `-DMofai_DIR=<sdk>` to CMake.

Requirements for linking a game project:

- CMake 3.22+ and a C++20 compiler
- System libraries resolved by `MofaiConfig.cmake`: `Threads` and `ZLIB` (plus standard platform libraries such as `dl`/`m`/`rt`/`atomic` on Linux or `opengl32` and Win32 libs on Windows)

Include `<Runtime/RuntimeApplication.h>` (or `<Runtime/Runtime.h>`) and subclass `Mofai::RuntimeApplication`. Pass the path to your `.mofai` project file as `argv[1]` (or load it from your working directory). The Editor launches built executables with the active `.mofai` file path as `argv[1]`.

> **Compatibility note:** `Mofai::MofaiRuntime` is provided as an alias for `Mofai::Runtime`. `Mofai::HeaderTool` and `MOFAI_HEADER_TOOL` are exposed when `MofaiHeaderTool` is present in the installation.

### Engine version compatibility

The Mofai engine version is defined once on the root `MofaiWorkspace` CMake project (`0.1.0`) and exposed to C++ via `<Core/EngineVersion.h>` (`Mofai::GetEngineVersionString()`).

- Newly created and newly imported `.mofai` projects record `engine_version = 0.1.0`.
- Legacy `.mofai` files without `engine_version` still open normally with an informational warning and are **never** silently modified.
- Opening a project whose recorded `engine_version` differs from the running engine is blocked until explicitly confirmed. In the Editor, Project Hub shows the recorded and running versions with **Open Anyway (Keep Recorded Version)** and **Cancel** — Mofai never silently migrates or overwrites a project's recorded version.
- The **Project Settings** panel displays both the project's recorded `engine_version` and the running engine version.

### Build troubleshooting

- **`Could not find a package configuration file provided by "Mofai"`:** Set `-DCMAKE_PREFIX_PATH=/path/to/mofai-sdk`, `-DMofai_DIR=/path/to/mofai-sdk/lib64/cmake/Mofai` (or `lib/cmake/Mofai`), or export `MOFAI_SDK_DIR`.
- **Missing `ZLIB`:** Install your distro's zlib development package (for example `zlib-devel` on Fedora or `zlib1g-dev` on Debian/Ubuntu).
- **No audio device in headless/CI environments:** Run with `ALSOFT_DRIVERS=null`.
- **No display in headless/CI environments:** Run with `SDL_VIDEODRIVER=offscreen`.
- **Read-only ccache in restricted environments:** Prefix commands with `CCACHE_DISABLE=1`.

The default build includes SDL3, GLAD, the static `Mofai` library, `Sandbox`, and `OrbitDemo`. Engine sources are split into explicit per-subsystem CMake targets (for example `MofaiCore`, `MofaiRenderer`, `MofaiRuntime`, and `MofaiEditor`), each listing its own sources and linking only the dependencies it uses. Building an individual target such as `OrbitDemo`, `MofaiTests`, or `Sandbox` therefore compiles only the modules and third-party libraries in that target's dependency graph; `Mofai` remains a compatibility aggregate for the engine library. The Sandbox requests an OpenGL 3.3 core context and starts the Editor with an empty scene. On a normal launch the Project Hub is the first interface; once Create, Open, or Import succeeds the hub closes and is destroyed and the Editor workspace appears. Escape cancels an active viewport interaction or closes the application when the key is available to the application. The window close button also exits.

For headless graphics verification on Linux with a usable offscreen OpenGL driver run

```sh
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

## Native runtime and Orbit Demo

The runtime links through `MofaiRuntime` and does not require the Editor. Build
and launch the included game from the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build --target OrbitDemo --parallel
./build/bin/RelWithDebInfo/OrbitDemo
```

Use WASD to move the player. The player falls onto the ground and plays a sound
on contact. The beacon uses a skeletal animation. Pass a different `.mofai`
project file (or a legacy `.art` file) as the first argument to open another
project. For a finite smoke run, pass
`--frames 120`. On Linux without a display or audio device, an available
Mesa offscreen driver and OpenAL's null backend can be used:

```sh
SDL_VIDEODRIVER=offscreen ALSOFT_DRIVERS=null ./build/bin/RelWithDebInfo/OrbitDemo --frames 120
```

### Build a native game

See [Games/OrbitDemo](Games/OrbitDemo) for the game entry point, project files,
assets and CMake integration. A game subclasses `RuntimeApplication` from
`<Runtime/Runtime.h>` and implements the start, frame, fixed-update, collision
and stop hooks as needed. Link against `MofaiRuntime`. Create an empty
project with `ProjectManager::CreateProject` or the Editor, add assets and a
startup scene, and set the project path passed to the application.

## Action Maps, character movement, and gameplay physics

Action Maps are `.actionmap` assets edited under **Project → Action Map** or by
double-clicking an Action Map in the Content Browser. Each map defines named
actions with `Bool`, `Axis1D`, `Axis2D` or `Axis3D` values and bindings for
keyboard keys, mouse buttons/deltas/scroll, and gamepad buttons/axes. Bindings
have scale, deadzone and control-scheme (`Any`, `Keyboard & Mouse`, `Gamepad`)
settings; actions can consume their sources, and maps can be enabled/disabled
and layered by priority. Action definitions and evaluated runtime state are
separate (`ActionMapDefinition` and `ActionMapRuntime`), and both the Editor
and standalone runtime use the same public API.

The Editor Play Mode and `RuntimeApplication` share `SceneRuntime`, which owns
the `PhysicsWorld`, `ActionMapRuntime` and `CharacterController`. Standalone
runtime update order is input/action-map evaluation, game frame update, fixed
game update and physics step with collision callbacks, then scene/render
updates.

```cpp
class PlayerGame final : public Mofai::RuntimeApplication
{
public:
    using RuntimeApplication::RuntimeApplication;

protected:
    bool OnGameStart(std::string& error) override
    {
        const Mofai::AssetRecord* map = GetResources().GetAssetRegistry()->
            FindByPath("assets/actionmaps/Player.actionmap");
        if (!map)
        {
            error = "Missing assets/actionmaps/Player.actionmap";
            return false;
        }
        return AddActionMapFromAsset(map->Id, 0, true, &error);
    }

    void OnGameFixedUpdate(float) override
    {
        const Mofai::Entity player = GetScene().FindEntityByName("Player");
        if (!player)
            return;
        const Mofai::Math::Vector2 move = GetActionMaps().GetActionAxis2D("Player", "Move");
        const Mofai::Math::Vector3 desired{move.x * 4.0f / 60.0f, -0.1f,
            move.y * 4.0f / 60.0f};
        Mofai::CharacterMoveResult result;
        std::string error;
        (void)GetCharacterController().Move(player, desired, &result, &error);
        // Ask rays or shapes through GetPhysics().Raycast / ShapeCast as needed.
    }

    void OnCollision(const Mofai::CollisionEvent& event) override
    {
        if (event.IsStarted()) { /* began */ }
        if (event.IsPersisted()) { /* staying in contact */ }
        if (event.IsEnded()) { /* separated */ }
    }
};
```

`PhysicsWorld` exposes `Raycast`, `RaycastAll`, `Overlap` and `ShapeCast`
queries with layer masks and ignored entities. `RigidBodyComponent` supports
box, sphere, capsule, plane and mesh colliders (planes and meshes are static or
kinematic; mesh colliders use the runtime's `ResourceManager` provider).
Collision events report `Started`, `Persisted` and `Ended` phases with contact
point and normal. `CharacterController::Move` performs collide-and-slide capsule
movement with step support, slope limits, ground probing and layer/mask
filtering; its entity Transform is the capsule center and total capsule height
is `Height + 2 * Radius`. At the architecture level, `PhysicsWorld` is Mofai's
public API and Bullet sits behind the internal `PhysicsBackend` boundary in
`Physics/PhysicsBackend.h` and `BulletPhysicsBackend.cpp`.

The demo also builds independently against this checkout:

```sh
cmake -S Games/OrbitDemo -B build-orbit -DMF_ROOT="$PWD"
cmake --build build-orbit --target OrbitDemo --parallel
./build-orbit/OrbitDemo
```

For a separate game, adapt the demo CMake file and provide the Mofai checkout
as `MF_ROOT`. The demo copies its project assets beside the executable on
build. OpenAL requires a working device unless the null backend is selected
for testing. Runtime scene formats and ownership are described in the
[architecture guide](Docs/Architecture/Architecture.md#native-runtime-v01).

## Editor Play Mode

Open a project in Sandbox. Its startup scene loads automatically, or double-click
a scene in the Content Browser. Use **Play**, **Pause**, **Resume** and **Stop**
on the workspace menu bar. Play simulates an isolated scene copy. Stop restores
the edit scene and selection. Use **Scene → Save Scene** or **Ctrl+S** to
save edits. Scene files are written through a temporary file and keep the
previous version in a `.bak` recovery copy.

Use **Scene → Create Entity...** or **Hierarchy → Create Entity...** to open
the object chooser. The **Objects** category offers Cube/Box, Sphere, Cylinder,
Capsule, Plane, Quad, and Empty Entity. A primitive creates or reuses project
assets under `assets/`, creates a renderable scene entity, and selects it for
editing in the Properties panel. Primitive creation requires an open project. Empty
entities can also be created without project assets. Lights, Cameras, and UI
are visible chooser categories reserved for later object types.

The Game panel uses the primary camera in the scene. Editor Play Mode runs
registered scene systems. Native C++ game hooks currently run in standalone
game executables. See [the architecture guide](Docs/Architecture/Architecture.md#editor-play-mode).

The Properties panel edits Audio Source clips, volume, pitch, looping and spatial
settings, and provides playback controls. **Panels → Audio Mixer** edits the
volume and pitch of all scene sources. Animator components can select an
imported model clip and edit playback time, speed and looping. Add audio,
listener, animator, particle emitter, Rigid Body and Character Controller
components through **Add Component** in the Properties panel. The Rigid Body
section authors box, sphere, capsule, plane and mesh colliders with mass,
friction, restitution, damping, collision group/mask, kinematic state,
per-axis motion/rotation locks, and mesh asset/index for mesh colliders. The
Character Controller section authors radius, height, step height, skin width,
slope limit, collision group/mask and enabled state.
**Panels → Particle Preview** shows the live CPU emitter simulation on an X/Y
canvas. Particle emitters, rigid bodies and character controllers are stored
in scene files.

Use **Project → Action Map** to create, locate, open and edit `.actionmap`
assets. The panel validates names, bindings, scales, deadzones and control
schemes before saving and refreshes the asset registry; Action Map assets also
open from the Content Browser by double-click.

The Viewport toolbar includes a **Physics Debug** toggle that overlays
colour-coded collider wireframes (static, dynamic and kinematic) on the scene.
Runtime games can inspect collision transitions and contact points/normals via
`PhysicsWorld::GetCollisionEvents` or `RuntimeApplication::OnCollision`.
Play Mode evaluates Action Maps from the editor's current input and uses the
same `SceneRuntime` physics and Character Controller as standalone games.

## Editor Viewport 2.0

The default editor workspace places the Viewport across the centre with the
Game tab beside it, Hierarchy above Properties in an even split down the right
column, and Console with Content Browser as bottom-centre tabs (Console selected
by default). Asset Tree and Project Settings are hidden by default and remain
available from the **Panels** menu. Closing and reopening a panel returns it to
its default dock, and **Panels → Reset Layout** restores the default workspace
panels without forcing hidden opt-in panels open. Persisted layouts from older
schema versions are discarded once so the new default applies.

The C++ Editor is created on demand when a supported source file is opened
(for example by double-clicking a `.cpp` or `.h` file in the Content Browser, or
by clicking a Console diagnostic); further files reuse the same editor and
closing it with no open documents releases it. The Game Panel is created on
demand from the **Panels** menu, **Play**, or **Build**, docks beside the
Viewport, reuses its instance, and releases its render target when closed and
on shutdown.

The Viewport tab provides an editor camera, procedural sky and grid, lit ground,
scene picking and transform gizmos. The Game tab displays the application camera
in its own render target. Select an object in the Viewport or Hierarchy to
inspect it: the Hierarchy shows entity names with Focus in Viewport, Rename,
Duplicate, Detach, and Delete actions plus drag-and-drop reparenting, and the
Properties panel edits the name and Transform (including reset and parent
selection), shows world position and component details, and can focus the
Viewport camera on the selection. Ctrl/Shift selection in the Hierarchy and the
Viewport builds a multi-entity selection; the Properties panel summarizes it
and exposes Duplicate/Delete/Clear actions while the shared gizmo transforms all
selected entities about their average pivot.

| Control | Action |
|---|---|
| Alt + left drag | Orbit |
| Middle drag | Pan |
| Mouse wheel | Zoom |
| Right drag | Fly look |
| Right mouse + WASD / Q / E | Fly movement |
| Shift while flying | Boost |
| W / E / R | Translate / rotate / scale |
| X | Toggle world and local space |
| Ctrl / Shift + click | Toggle entities into the multi-selection |
| Ctrl+Z / Ctrl+Y (Ctrl+Shift+Z) | Undo / redo scene edits |
| Ctrl+D / Delete | Duplicate / delete selected entities |
| Escape during a drag | Cancel and restore the initial transform |

The Viewport toolbar exposes snapping with editable translation, rotation and
scale steps; Properties transform fields apply the same snapping. Undo/redo
uses bounded serialized scene snapshots with selection snapshots for editor
operations (create, spawn, duplicate, delete, transform, rename, reparent,
component edits and material assignment).

Tool shortcuts apply when the Viewport is focused and input is available.
Picking uses transformed mesh bounds, which can include empty space within a
mesh. Transform storage is TRS, so operations requiring shear or singular
transforms are rejected. World rotation under a nonuniformly scaled parent is
unsupported. Scene files persist runtime asset references through registered components;
transient `MeshRenderer` handles are not serialized. Per-instance picking bounds
remain future work.

The editor ground and built-in `DefaultLit` material receive directional
shadows with 3x3 PCF filtering, configurable bias/strength, and normal-aware
offsetting. Custom material shaders must implement the optional lighting
uniforms to receive lighting and shadows. The shadow volume is finite and
follows the editor camera pivot. See the
[lighting contract](Docs/Architecture/Architecture.md#directional-lighting-and-shadows)
for shader types and conventions.

Scene drawing sorts opaque meshes front-to-back and translucent meshes
(alpha/opacity below `0.999`) back-to-front with blending and no depth writes;
translucent materials do not cast shadows. `Renderer::PostProcess` provides
exposure, gamma, saturation, vignette, and `None`/`Reinhard`/`ACES` tone mapping
between color render targets, and `ViewportEnvironmentSettings::PostProcess`
routes the viewport through a reusable offscreen target before writing the
final image. `Renderer::GetRenderStatistics` exposes shadow-caster, opaque,
translucent, and skipped draw counters for profiling. Render graphs, cascaded
or multiple shadow lights, and effects such as bloom, SSAO, or anti-aliasing
remain future work.

## Projects

Mofai projects store human-readable settings in a `.mofai` file at the project root and generated asset metadata in `.mofai/`.

- **Create:** In the Editor's **Project** menu or **Project Hub**, enter a **Project Name** and an existing **Location** folder. The location must be empty; Mofai creates only `.mofai/` metadata and the `.mofai` project file and database. It does not impose `assets/`, `scenes/`, or `scripts/` folders. Optional resource locations can be entered during creation or later in Project Settings, and an optional C++ CMake project template writes a root `CMakeLists.txt` plus a minimal `RuntimeApplication` `main.cpp` under the configured scripts location without overwriting existing files. Spaces in the project name become `-` in the `.mofai` filename.
- **Open:** Choose an existing `.mofai` file (or a legacy `.art` project file). Its containing folder is the project root. The asset registry reconciles the database with files on disk. Corrupt databases are backed up and rebuilt with a warning; unsupported database versions fail without overwriting the file.
- **Import:** Choose an existing folder. If it already contains one project file (`.mofai`, or a legacy `.art` file), that project is opened. Otherwise Mofai adds only a `.mofai` file and `.mofai/` metadata folder, scans existing files without moving, overwriting, or deleting them, and preserves their bytes. An optional project name can be supplied; otherwise a valid name is derived from the folder name.

Project settings persist in the `.mofai` file (GUID, name, version, optional `engine_version`, asset database path, optional startup scene, optional build configuration, and optional resource locations) using the `mofai_project 1` format. New and newly imported projects record the running engine's `engine_version`; existing files without it remain valid and unmodified. Project builds always use the project-root `CMakeLists.txt` and output to `.build/` inside the project root (legacy `cmake_root` keys are safely ignored on load and omitted on save). Optional location keys cover materials, shaders, textures, models, scenes, scripts, terrain, and build output; omitted keys mean Mofai detects existing conventional folders (`materials`, `shaders`, `assets/materials`, `src`, `scenes`, and similar) or falls back to `assets/...`/`src` on demand without creating folders eagerly. Configured paths must stay project-relative and outside traversal. New asset databases default to `.mofai/assets.artdb` with the `mofai_assets 1` header and store GUIDs, paths, types, sizes, hashes, and dependency edges. The Editor's Project Settings, Content Browser, Asset Tree, and Console panels use this data; rename/move actions are available only for saved projects and keep open code-editor documents in sync. Native SDL3 file/folder dialogs are used when available; otherwise the same flows work through the text fields.

**Scene saving:** Saving an untitled scene opens a project-scoped Save Scene dialog instead of writing into a fixed `scenes/` folder. The dialog lets you navigate existing project folders, create a new folder, and enter a `.scene` filename; `Save Scene As...` also uses it. Missing destination folders are created only when you save, the selected scene path becomes the active scene file, and an unset project startup scene is updated to the saved path. `Scene → Save Scene` and `Ctrl+S` save to that chosen file. Materials and shaders use the same resolved locations: creating a material or shader writes into the configured/current location, and Content Browser **New Shader** creates a default-lit `.vert`/`.frag` pair at a project-relative path.

**Legacy project compatibility:** Existing `.art` projects remain usable. Mofai recognizes `artnae_project 1` project files, `.artnae/` metadata directories, `artnae_assets 1` asset databases, `.artnae/navigation.artnav` navigation grids, and `ARTNAE_SCENE` scene files. Opening or importing an existing legacy project does not overwrite its project file, metadata, or assets; saving a legacy `.art` project keeps its legacy `.art`/`artnae_project 1` identity so older data is not silently replaced.

The Content Browser presents the registry as a folder-based icon grid with breadcrumbs, parent navigation, recursive case-insensitive search, type/path/size/GUID tooltips, descriptions of the empty and no-results states, and compact asset details. Its category icons are the checked-in SVGs embedded at build time and rasterized with NanoSVG, while texture assets display cached GPU thumbnails decoded through the existing renderer and fall back to the texture icon when no real preview is available. The Asset Tree remains a separate panel.

Single-clicking an asset selects it for inspection. Double-clicking a scene
opens it, double-clicking C/C++ source opens it in the C++ Editor, and
double-clicking a supported model spawns its meshes into the active scene.
Model import uses Assimp and supports `.obj` (including `.mtl` material
references), `.fbx`, `.gltf`, `.glb`, `.dae`, `.stl`, `.ply`, and `.3ds`
case-insensitively. Imported models retain vertex positions, normals, UVs,
tangents/bitangents, triangle indices, material colors and texture references,
node hierarchy/world transforms, and existing skeleton/animation data.
Multi-mesh models use a root entity with the first mesh's accumulated transform
and child entities with relative transforms preserving each mesh's imported
world placement; every entity keeps persistent model GUIDs and mesh indices.
Spawned meshes preserve imported material assignments per mesh/submesh.
The editor creates or reuses per-material `.artmat` assets under the resolved
materials location's `imported/` folder (default `assets/materials/imported/`),
extracts embedded model textures (PNG/JPG/BMP/TGA or raw RGBA) to PNG files
under the resolved textures location's `imported/` folder (default
`assets/textures/imported/`), references
existing project textures in place, and falls back to the default lit material
when no usable imported material exists. The default lit shader supports normal
maps, metallic/roughness, emissive output, and opacity. The selected renderable's
material can be edited in the Properties panel (tint, opacity, emissive, metallic,
roughness, base texture, normal map, live preview, Apply/Revert/Reload), and
new materials can be created from the Properties panel or Content Browser.
Failed model imports leave the scene unchanged and write a useful message to
Console.

**`.artmat` dependency caveat:** Renaming or moving an asset preserves its GUID and updates the asset database, and affected dependent assets are reported as warnings in the Editor/Console. Mofai does not rewrite source files on rename/move, so relative `vertex`, `fragment`, `texture`, or `normal` paths inside `.artmat` files can become broken if a referenced dependency is moved or renamed. Edit the `.artmat` file manually to repair the path.

Launch the Sandbox directly into an existing project:

```sh
./build/bin/Sandbox path/to/Project.mofai
```

A legacy `.art` project path is also accepted. The project path can also come from an operating-system file association that launches the executable with the project path as its first argument. Mofai only supports this command-line invocation; it does not register OS file associations or install an association handler. With no project argument, the Sandbox opens with only the Project Hub; a failed project open keeps the hub alive with the error and prefilled path, while a successful Create/Open/Import closes and destroys the hub and shows the workspace. Use **Project → Switch Project...** in the workspace to return to the Project Hub.

## Implemented foundation

- Application lifecycle with update and event hooks.
- SDL-backed window creation, teardown, and event translation.
- Typed window, keyboard, mouse, and UTF-8 text events with a thread-safe queue and dispatcher.
- Per-application keyboard and mouse state, including per-frame transitions and focus-loss recovery.
- Named input actions bindable to engine keys and mouse buttons.
- Frame timing through `FrameClock` and `TimeStep`.
- Aligned allocation with allocation statistics and an STL-compatible allocator.
- Generational entity handles and dense component storage with mutable and read-only multi-component iteration.
- GLM-backed vector, matrix, and quaternion types through the Mofai Math umbrella.
- Scene entity creation, parent-child hierarchy, cycle-safe reparenting, composed world transforms, clear/reset behavior, and versioned file persistence for built-in transforms and hierarchy.
- Asset identity and persistence: persistent UUID `AssetId`s, `AssetRecord` metadata (path, type, size, content hash, last-write marker, dependency GUIDs), extension classification, content hashing, and path validation.
- Versioned asset database (`.mofai/assets.artdb`, format 1, `mofai_assets 1`; reads legacy `artnae_assets 1` databases) with atomic save, `.bak` recovery copy, `.corrupt` backups, typed load statuses, and corrupt-database recovery warnings.
- `AssetImporter` for `.artmat` dependency extraction and validation; `AssetRegistry` transactional disk scanning, GUID-preserving rename/move with dependent warnings, ignore rules (`.mofai` and legacy `.artnae`, VCS/build directories, hidden entries, `.mofai` and legacy `.art` project files), and legacy read-only `AssetCatalog` scanning.
- Project system: `.mofai` project files (`mofai_project 1`), `ProjectSettings`, `ProjectFile`, `Project`, and headless `ProjectManager` create/open/import flows with rollback and active-project preservation, plus read/write compatibility for existing `.art`/`.artnae/` projects.
- Project Hub and Project menu for Create/Open/Import, native SDL3 dialogs with headless text-field fallback, Project Settings displaying real persisted settings and database state, and project/registry warnings surfaced in the Console. The hub is the first-launch interface and is destroyed after a successful project operation; failed or cancelled operations keep it alive.
- ImGui docking UI infrastructure in the separate `MofaiUI` target, with SDL3/OpenGL3 backends, native event forwarding, frame lifecycle, and input-capture queries.
- A separate `MofaiEditor` target with a default Unreal-inspired docking layout: centre Viewport over bottom-centre Console/Content Browser tabs, right-column Hierarchy over Properties, and hidden-but-toggleable Asset Tree and Project Settings in those docks. It includes Viewport, on-demand Game, Scene Hierarchy, Properties, Content Browser, Asset Tree, Console, Project Settings, on-demand Code Editor, and lazy Project Hub panels. Its centralized Mofai theme styles ImGui surfaces, docking, tabs, controls, tables, and interaction states in a restrained charcoal-and-copper palette. The Sandbox starts with an empty scene.
- Code Editor re-keys open documents after asset rename/move while preserving unsaved edits, and warns about externally rewritten or removed files with an explicit reload action.
- Scripting build guard: `ScriptEngine::BuildCurrentProject` refuses a project without a root `CMakeLists.txt` instead of walking up to build the Mofai workspace.
- Perspective and orthographic cameras with transform-based view matrices.
- SDL-managed OpenGL 3.3 core context creation and GLAD function loading.
- OpenGL shader compilation, depth-tested indexed mesh rendering, and scene transform/camera matrix submission.
- Sandbox starts with an empty scene and displays the editor environment.
- Renderer-managed persistent mesh, shader, and texture resources. Shaders load from GLSL files, and `.artmat` files describe shader paths, optional texture paths, and tint; materials keep their dependencies alive. Scene rendering uses sorted opaque/translucent passes, 3x3 PCF directional shadows with configurable bias/strength, optional fullscreen post-processing (exposure, tone mapping, saturation, vignette, gamma), and per-frame draw statistics.
- Catch2 tests for Core timing/events/memory, ECS entity/component behavior, Math/Transform/Camera behavior, asset identity/import/database/registry behavior, ProjectManager lifecycle, Editor project/registry/ProjectHub/CodeEditor and lazy panel lifecycle integration, Content Browser folder/search/icon/browser interaction behavior, default layout placement, and an OpenGL resource/offscreen UI smoke test. GitHub Actions runs the graphics smoke test with Xvfb and Mesa software rendering.
- Core logging through spdlog.
- A bounded Core JobSystem with futures, exception propagation, idle waits, and drain-on-shutdown semantics.
- Runtime Audio Source and Animator controls, per-source mixer controls, deterministic CPU particle simulation and an editor preview; current audio mixing and particle rendering do not include DSP buses or a 3D GPU particle path.
- A persistent A* navigation grid with runtime Navigation Agents, plus editable heightfield terrain with brush operations, project persistence, and OBJ export into the existing model-import workflow.
- Assimp model importing for `.obj` (including `.mtl` material references), `.fbx`, `.gltf`, `.glb`, `.dae`, `.stl`, `.ply`, and `.3ds` assets. `ModelData` preserves multi-mesh instances, node hierarchy/world transforms, vertex normals, UVs, tangents/bitangents, imported material data and texture references, skeletons, and animation clips; single-mesh `MeshData` and full-model `ModelData` caches are kept distinct.

The current OpenGL 3.3 renderer is a focused implementation with persistent mesh, shader, and texture ownership; it is not a broad render hardware interface. Scene files persist hierarchy, transforms, names and registered components with asset references. The runtime resolves these references into cached resources and renderer bindings. Project settings and asset metadata are persisted in `.mofai` and `.mofai/assets.artdb`, with compatibility for legacy `.art` and `.artnae/assets.artdb` projects; the Editor supports creating, opening, importing, and working with projects, including rename/move and open-code-document re-keying.

Current limitations:
- Renaming/moving a dependency asset can leave relative `.artmat` paths broken. Dependency tracking reports affected assets as warnings but does not rewrite source files.
- External file rewrite detection is refresh/frame-based (no background file watcher).
- Building a user project requires a root `CMakeLists.txt`. Mofai can optionally generate a minimal CMake/C++ starter when creating a project, but it does not manage arbitrary build configurations or custom template selection; the build system still refuses to walk up to a parent project's `CMakeLists.txt`.
- Undo/redo tracks editor-originated scene mutations through serialized snapshots; it does not capture arbitrary game-code or external scene changes, and selection restoration after snapshot reload is best-effort by entity index.
- Native dialogs require a real windowed video driver; headless modes use text fields.
- No recent-project list, configurable template gallery, multi-project editing, or OS file-association installer is provided. The generated C++ template uses the built-in minimal runtime `main.cpp` and does not overwrite an existing `CMakeLists.txt` or `main.cpp`.
- Resource locations are configured as project-relative directories in Project Settings (or during project creation) and persist in `.mofai`; they are not managed through per-asset move dialogs, and the scene save dialog is an in-editor project-scoped browser rather than a native OS file picker.
- There is no compiled/binary model asset format; `.mofai` remains the native project/scene format.
- Material changes are applied by reloading resource/GPU bindings; there is no advanced shader-graph editor or material-instance override layer.
- Rendering is a forward pass with one directional shadow map and single-pass post-processing; render graphs, cascaded/multiple shadow lights, bloom/SSAO/anti-aliasing, and GPU timestamp profiling remain future work. Translucency is inferred from tint alpha or material opacity, so custom shaders with other blend modes are not auto-sorted.
- Render graphs, advanced animation graphs and keyframe authoring, networking, terrain GPU integration, 3D particle rendering, and full scripting bindings remain future work.

The presence of a subsystem header does not mean that subsystem is implemented.

For detailed design principles, subsystem boundaries, and development status, see [Architecture.md](Docs/Architecture/Architecture.md).

## License

Mofai is licensed under the [Apache License 2.0](LICENSE). Bundled third-party
libraries keep their own licenses.
