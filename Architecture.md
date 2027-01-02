# Mofai Game Engine — Architecture

## 1. Introduction

Mofai is a native, modular, general-purpose game engine written in C++20. It provides an engine runtime, editor, project workflow, asset pipeline, and the systems needed to build and run games.

Mofai is organised around independent systems with clear responsibilities, controlled dependencies, and public interfaces.

The project prioritises:

- Performance and efficient resource use.
- Clear system responsibilities.
- Modular architecture.
- Maintainability.
- Reusable engine components.
- Well-defined public interfaces.
- Portability across supported platforms.
- Extensibility without unnecessary complexity.

The engine is built from subsystem libraries and composed into runtime and editor targets. Game projects consume the public Mofai runtime through its CMake package rather than compiling engine internals as part of each game.

---

## 2. Repository Structure

```text
Mofai/
├── AGENTS.md
├── Architecture.md
├── NewTask.md
├── README.md
├── LICENSE
├── CMakeLists.txt
├── Docs/
│   ├── Architecture/
│   └── Progress/
├── Engine/
│   ├── CMakeLists.txt
│   ├── External/
│   ├── cmake/
│   └── Mofai/
│       ├── Animation/
│       ├── Assets/
│       ├── Audio/
│       ├── Core/
│       ├── ECS/
│       ├── Editor/
│       ├── Graphics/
│       ├── Input/
│       ├── Math/
│       ├── Navigation/
│       ├── Particles/
│       ├── Physics/
│       ├── Project/
│       ├── Reflection/
│       ├── Renderer/
│       ├── Resources/
│       ├── Runtime/
│       ├── Scene/
│       ├── Scripting/
│       ├── Terrain/
│       ├── UI/
│       ├── Window/
│       ├── PCH/
│       └── Mofai.h
├── Sandbox/
│   ├── CMakeLists.txt
│   ├── assets/
│   └── src/
├── Tests/
├── Tools/
│   └── MofaiHeaderTool/
└── packaging/
```

This is the authoritative current top-level organisation. Subsystem contents may evolve, but new directories must have a clear owner and purpose.

| File / Directory | Responsibility |
|---|---|
| AGENTS.md | Mandatory contributor and agent instructions. |
| Architecture.md | Authoritative architecture documentation. |
| NewTask.md | Current task specification. |
| README.md | Introduction, build and SDK usage. |
| LICENSE | Project and third-party licensing. |
| CMakeLists.txt | Root build configuration. |
| Docs/ | Architecture, progress and supporting documentation. |
| Engine/ | Engine source, dependencies and CMake integration. |
| Engine/Mofai/ | Mofai-owned engine systems and public umbrella. |
| Engine/External/ | Third-party dependencies and submodules. |
| Engine/cmake/ | Engine CMake helpers and package configuration. |
| Sandbox/ | Development/editor application and bundled development assets. |
| Tests/ | Automated engine, runtime, editor and graphics tests. |
| Tools/ | Build-time and development tools. |
| packaging/ | Platform packaging and installation assets. |

The repository's actual structure takes precedence over speculative future layouts. Do not create empty directories for systems that have not been approved.

---

## 3. Systems and Responsibilities

The following systems describe the current engine architecture. A subsystem may contain smaller modules and helper classes. The existence of a system does not require speculative subdirectories or features that are not needed.

### 3.1 Core

**Purpose:** Fundamental infrastructure used by the rest of the engine.

```text
Core/
├── Application/
├── Events/
├── Jobs/
├── Logging/
├── Memory/
├── Time/
└── Core.h
```

| Subsystem | Responsibility |
|---|---|
| Application | Application lifecycle and engine-level application composition. |
| Events | Event definitions, dispatching and queuing. |
| Jobs | CPU worker pool and task scheduling primitives. |
| Logging | Logging and diagnostics. |
| Memory | Allocation and memory management. |
| Time | Frame timing and time-step utilities. |

Core must not depend on higher-level engine systems. It provides foundational services without absorbing the responsibilities of systems such as Renderer, Assets, or Editor.

### 3.2 Window

**Purpose:** Native application window management and platform window integration.

```text
Window/
└── Window.h / Window.cpp
```

| Module | Responsibility |
|---|---|
| Window | Window creation, properties, events and lifecycle integration. |

Window provides the native window/context boundary used by the application and graphics systems. Platform-specific details should remain behind the existing SDL3 integration.

### 3.3 Input

**Purpose:** Collect and expose keyboard, mouse and gamepad input.

```text
Input/
├── ActionMap.h / ActionMap.cpp
├── ActionMapFile.h
└── Input.h / Input.cpp
```

| Module | Responsibility |
|---|---|
| Input | Low-level keyboard, mouse, gamepad and text-input state. |
| ActionMap | Logical actions, bindings, priorities and evaluated action state. |
| ActionMapFile | Versioned action-map file parsing and writing. |

Input remains the low-level state source. Action maps translate device state into logical gameplay actions. Editor and standalone runtime should use the same action-map runtime API.

### 3.4 Math

**Purpose:** Mathematical types and operations used throughout Mofai.

```text
Math/
└── Math.h
```

| Module | Responsibility |
|---|---|
| Math | Vector, matrix, quaternion, geometry and common mathematical operations. |

Math is currently primarily header-based and exposes GLM-backed functionality through the Mofai math interface. It must not acquire dependencies on higher-level engine systems.

### 3.5 Graphics

**Purpose:** Low-level graphics-device infrastructure.

```text
Graphics/
├── GraphicsDevice.h
├── GraphicsDevice.cpp
└── Graphics.h
```

| Module | Responsibility |
|---|---|
| GraphicsDevice | Graphics context-bound operations and GPU object lifetime. |

The current graphics implementation targets OpenGL 3.3 through `GraphicsDevice`. It does not yet provide a cross-API rendering abstraction or a second graphics backend.

Graphics owns low-level GPU infrastructure. Higher-level scene rendering belongs to Renderer.

### 3.6 Renderer

**Purpose:** Coordinate rendering of scenes, meshes, materials, lighting and render targets.

```text
Renderer/
├── Camera.h
├── Renderer.h
├── Renderer.cpp
└── StbImage.cpp
```

| Module | Responsibility |
|---|---|
| Renderer | Scene drawing, render submission and rendering state. |
| Camera | Camera configuration and projection data. |
| Render targets | Offscreen rendering destinations and viewport output. |
| Materials and shaders | Material configuration and shader-driven rendering. |
| Lighting | Ambient and directional lighting and shadow rendering. |

Renderer uses the low-level Graphics system. It must not become responsible for asset identity, project management, or editor interaction.

The current renderer supports the existing OpenGL path, lit and unlit material workflows, directional lighting, shadow rendering, transparency handling, post-processing and render statistics as implemented. Do not document or introduce a render graph, cross-API RHI, or other future renderer architecture as if it already exists.

### 3.7 Assets

**Purpose:** Identify, import, catalogue and track project assets independently of runtime use.

```text
Assets/
├── Asset.h / Asset.cpp
├── AssetCatalog.h / AssetCatalog.cpp
├── AssetDatabase.h / AssetDatabase.cpp
├── AssetHash.h / AssetHash.cpp
├── AssetImporter.h / AssetImporter.cpp
├── AssetRegistry.h / AssetRegistry.cpp
├── ActionMapAsset.h / ActionMapAsset.cpp
└── Assets.h
```

| Module | Responsibility |
|---|---|
| Asset | Asset types, identity and records. |
| AssetCatalog | Cataloguing and querying project assets. |
| AssetDatabase | Persistent asset database and record management. |
| AssetHash | Deterministic content hashing. |
| AssetImporter | Importing supported source formats and creating engine-side records. |
| AssetRegistry | Runtime/editor asset registration and lookup. |
| ActionMapAsset | Action-map asset integration. |

Assets represent source content independently of runtime usage. Asset identity and project-relative paths must remain stable and validated.

Assets must not depend on Editor, ImGui, or OpenGL implementation details. Editor asset browsing and importing must use the Assets interfaces rather than implementing a parallel asset database.

### 3.8 Project

**Purpose:** Own project configuration, lifecycle, layout, templates and export workflow.

```text
Project/
├── ExportPipeline.h / ExportPipeline.cpp
├── Project.h / Project.cpp
├── ProjectFile.h / ProjectFile.cpp
├── ProjectLayout.h / ProjectLayout.cpp
├── ProjectManager.h / ProjectManager.cpp
├── ProjectSettings.h
└── ProjectTemplate.h / ProjectTemplate.cpp
```

| Module | Responsibility |
|---|---|
| Project | Active project state and lifecycle. |
| ProjectFile | Project file parsing and persistence. |
| ProjectLayout | Project directory layout and validation. |
| ProjectManager | Project creation, opening and management. |
| ProjectSettings | Project configuration data. |
| ProjectTemplate | Project templates and initial project generation. |
| ExportPipeline | Game project export and packaging workflow. |

Project owns project-level state and paths. It must not absorb game-specific runtime logic.

### 3.9 ECS

**Purpose:** Provide entity and component storage primitives.

```text
ECS/
├── Entity.h
└── Registry.h
```

| Module | Responsibility |
|---|---|
| Entity | Entity identity and handle definitions. |
| Registry | Entity/component storage and access. |

ECS provides data-oriented entity/component primitives. Scene owns scene-level organisation and component lifecycle. Do not create a second entity registry inside Scene or Editor.

### 3.10 Scene

**Purpose:** Own scene data, entity organisation, engine components and scene persistence.

```text
Scene/
├── Scene.h / Scene.cpp
├── Components.h
├── Transform.h
├── ComponentRegistry.h / ComponentRegistry.cpp
├── ComponentSerialization.h / ComponentSerialization.cpp
├── SceneInstancing.h / SceneInstancing.cpp
└── CameraUtils.h / CameraUtils.cpp
```

| Module | Responsibility |
|---|---|
| Scene | Scene data, entity ownership and scene lifecycle. |
| Components | Engine component definitions. |
| Transform | Transform representation and operations. |
| ComponentRegistry | Component registration and metadata. |
| ComponentSerialization | Component data persistence. |
| SceneInstancing | Scene instancing and related operations. |
| CameraUtils | Scene camera utility functions. |

Scene uses ECS primitives. Scene data must remain independent of Editor panel presentation. Editor changes to scene data must go through Scene's established interfaces.

### 3.11 Resources

**Purpose:** Load and manage runtime resources.

```text
Resources/
├── MaterialFile.h
├── ModelLoader.h / ModelLoader.cpp
├── ResourceManager.h / ResourceManager.cpp
├── ResourceTypes.h
├── WavLoader.h / WavLoader.cpp
└── Resources.h
```

| Module | Responsibility |
|---|---|
| ResourceManager | Runtime resource loading, ownership and caching. |
| ModelLoader | Model and mesh data loading. |
| WavLoader | WAV audio decoding. |
| MaterialFile | Material file parsing and serialization. |
| ResourceTypes | Shared resource type definitions. |

Resources owns runtime loading and resource lifetime. Assets owns source identity, import records and project asset tracking. Do not duplicate either responsibility.

### 3.12 Audio

**Purpose:** Runtime audio playback and audio-system integration.

```text
Audio/
├── AudioSystem.h
├── AudioSystem.cpp
└── Audio.h
```

| Module | Responsibility |
|---|---|
| AudioSystem | Audio device integration, playback and runtime audio operations. |

Audio uses Resources for decoded audio clips and Scene for audio-related scene data. Editor audio authoring and mixer interfaces belong to Editor, not the runtime Audio system.

### 3.13 Physics

**Purpose:** Physical simulation, collision and character movement.

```text
Physics/
├── PhysicsBackend.h
├── PhysicsWorld.h / PhysicsWorld.cpp
├── BulletPhysicsBackend.cpp
├── CharacterController.h / CharacterController.cpp
└── PhysicsDebug.h / PhysicsDebug.cpp
```

| Module | Responsibility |
|---|---|
| PhysicsBackend | Backend contract for physics operations. |
| PhysicsWorld | Physics world lifecycle and simulation. |
| BulletPhysicsBackend | Current Bullet-backed implementation. |
| CharacterController | Character movement and collision control. |
| PhysicsDebug | Physics debug drawing and inspection support. |

Physics integrates with Scene components and the current Bullet backend. Do not expose Bullet implementation details through unrelated public interfaces.

### 3.14 Animation

**Purpose:** Animation data, sampling, skeletons, skinning and runtime animation updates.

```text
Animation/
├── Animation.h
├── AnimationClip.h
├── AnimationComponents.h
├── AnimationSampler.h / AnimationSampler.cpp
├── AnimationSystem.h / AnimationSystem.cpp
├── Sequence.h / Sequence.cpp
├── Skeleton.h / Skeleton.cpp
└── Skinning.h / Skinning.cpp
```

| Module | Responsibility |
|---|---|
| Animation data | Clip, skeleton and animation component definitions. |
| AnimationSampler | Sample animation channels and evaluate pose data. |
| AnimationSystem | Runtime animation updates. |
| Sequence | Sequence and timeline-related animation data. |
| Skeleton | Skeleton hierarchy and joint data. |
| Skinning | CPU skinning operations. |

Animation owns runtime animation behaviour. Editor animation authoring panels provide editing interfaces and must use the runtime animation data contracts.

### 3.15 Navigation

**Purpose:** Navigation data and path/movement queries.

```text
Navigation/
├── Navigation.h
└── Navigation.cpp
```

| Module | Responsibility |
|---|---|
| Navigation | Current navigation data and grid-based navigation queries. |

Navigation integrates with scene/world data through defined interfaces. Do not claim a full navmesh generation and navigation stack unless implemented by a task.

### 3.16 Particles

**Purpose:** Particle emitter data and particle simulation.

```text
Particles/
├── ParticleSystem.h / ParticleSystem.cpp
└── Particles.h
```

| Module | Responsibility |
|---|---|
| ParticleSystem | Particle emitter data and CPU particle simulation. |

Particles owns runtime simulation. Editor preview and authoring interfaces belong to Editor and should reuse the runtime particle types.

### 3.17 Terrain

**Purpose:** Terrain data and terrain-system functionality.

```text
Terrain/
├── Terrain.h / Terrain.cpp
└── TerrainSystem.h
```

| Module | Responsibility |
|---|---|
| Terrain | Terrain data and current terrain operations. |
| TerrainSystem | Public terrain system interface. |

Terrain is an engine system. Its authoring UI belongs to Editor. Terrain objects should be created through the engine's scene/entity creation workflow rather than being treated as a permanent editor workspace.

### 3.18 UI

**Purpose:** Runtime UI data and integration.

```text
UI/
├── ImGuiLayer.h / ImGuiLayer.cpp
├── UICanvas.h / UICanvas.cpp
└── UI.h
```

| Module | Responsibility |
|---|---|
| ImGuiLayer | Engine/editor ImGui integration layer. |
| UICanvas | Runtime UI canvas data and behaviour. |

Keep editor-only ImGui usage separate from the game's runtime UI contracts. UI authoring tools belong in Editor. UI objects are created through the scene hierarchy workflow, not through a permanent bottom workspace.

### 3.19 Reflection

**Purpose:** Runtime reflection metadata and registration support.

```text
Reflection/
├── NClass.h
├── NFunction.h
├── NMacros.h
├── NObject.h
├── NProperty.h
├── NRegistry.h
├── NType.h
└── Reflection.h / Reflection.cpp
```

| Module | Responsibility |
|---|---|
| Reflection | Reflection metadata, type registration and runtime access. |
| NClass / NType | Class and type descriptions. |
| NFunction | Reflected function metadata. |
| NProperty | Reflected property metadata. |
| NObject | Reflected object base and access. |
| NRegistry | Registration and lookup. |
| NMacros | Reflection declaration macros. |

Reflection supports engine/editor inspection and scripting workflows. Preserve the established `MF_` macro naming and the existing header-tool pipeline.

### 3.20 Scripting

**Purpose:** Game-script integration and build-time/runtime script support.

```text
Scripting/
├── BuildSystem.h / BuildSystem.cpp
├── Script.h / Script.cpp
├── ScriptEngine.h / ScriptEngine.cpp
└── Scripting.h
```

| Module | Responsibility |
|---|---|
| Script | Script component and script data representation. |
| ScriptEngine | Script runtime integration and lifecycle. |
| BuildSystem | Build-time generation and script-related build support. |

Mofai's current game-code workflow is C++ and CMake. Do not introduce a new scripting language or runtime without explicit approval.

### 3.21 Runtime

**Purpose:** Compose engine systems into a standalone game runtime.

```text
Runtime/
├── Runtime.h
├── RuntimeApplication.h / RuntimeApplication.cpp
├── RuntimeComponents.h
└── SceneRuntime.h / SceneRuntime.cpp
```

| Module | Responsibility |
|---|---|
| RuntimeApplication | Standalone runtime application lifecycle. |
| SceneRuntime | Runtime scene setup, updates and execution. |
| RuntimeComponents | Runtime component definitions and integration. |

Runtime composes engine systems without depending on Editor. The installed runtime SDK must not expose or require Editor implementation internals.

### 3.22 Editor

**Purpose:** Provide the visual development environment for creating, inspecting, editing, testing and exporting Mofai projects.

The bottom authoring-tab bar and status bar are implemented in the dedicated
`EditorChrome.cpp` unit. Shared chrome metrics and dock-height calculations
remain in `EditorTheme.h` so clipping and reserved-height behavior stay
consistent across the Editor workspace.

```text
Editor/
├── Editor.h / Editor.cpp
├── EditorTheme.h / EditorTheme.cpp
├── EditorDock.h
├── EditorPanel.h
├── EditorCommands.h / EditorCommands.cpp
├── EditorSelection.h
├── EditorCamera.h / EditorCamera.cpp
├── ViewportPanel.h / ViewportPanel.cpp
├── ViewportRenderer.h / ViewportRenderer.cpp
├── ViewportController.h / ViewportController.cpp
├── SceneHierarchyPanel.h / SceneHierarchyPanel.cpp
├── InspectorPanel.h / InspectorPanel.cpp
├── AssetsBrowserPanel.h / AssetsBrowserPanel.cpp
├── ConsolePanel.h / ConsolePanel.cpp
├── AnimatorPanel.h / AnimatorPanel.cpp
├── CinematicsPanel.h / CinematicsPanel.cpp
├── AudioMixerPanel.h / AudioMixerPanel.cpp
├── ParticlePreviewPanel.h / ParticlePreviewPanel.cpp
├── TerrainPanel.h / TerrainPanel.cpp
├── UIEditorPanel.h / UIEditorPanel.cpp
└── ...
```

| Module | Responsibility |
|---|---|
| Editor | Editor lifecycle, workspace composition and panel orchestration. |
| EditorTheme / MofaiTheme | Editor visual tokens, colours, metrics and icon styling. |
| Viewport | Scene display, editor camera, picking, rendering and transform interaction. |
| SceneHierarchyPanel | Scene entity tree and entity creation entry point. |
| InspectorPanel | Selected entity/component inspection and editing. |
| AssetsBrowserPanel / AssetTreePanel | Project asset navigation and presentation. |
| ConsolePanel | Engine, editor and build output. |
| AnimatorPanel | Animation authoring and inspection. |
| CinematicsPanel | Cinematic/sequence authoring. |
| AudioMixerPanel | Audio authoring and mixer interface. |
| ParticlePreviewPanel | Particle authoring and preview. |
| TerrainPanel | Terrain authoring interface. |
| UIEditorPanel | UI authoring interface. |
| ProjectHub / ProjectSettingsPanel | Project creation, opening and settings. |
| ProductionPanel | Build, export and production workflow. |
| CodeEditorPanel | C++ source/header editing integration. |

The approved editor workspace layout is:

- Large 3D Viewport in the upper-left.
- Hierarchy in the upper-right, with a clear Create action.
- Inspector directly below Hierarchy.
- Asset Browser and Console only in the lower-left workspace.
- A separate, thin, full-width bottom tab bar for Cinematic, Animator, Audio and Particles. At rest these panels remain closed; clicking a tab highlights it in orange and opens its panel in a single reused workspace immediately to the right of Asset Browser and Console (clicking the active tab again closes it).

Do not reintroduce permanent Material, UI or Terrain workspace tabs into that bottom bar. UI and Terrain are accessed through the Hierarchy's Create workflow and contextual menus; their authoring interfaces open on demand.

Editor is a presentation and authoring layer. It must use engine systems for scene, asset, project, animation, audio, terrain, UI and particle behaviour rather than owning duplicate runtime implementations.

### 3.23 Tools

**Purpose:** Build-time and development tools that support the engine.

```text
Tools/
└── MofaiHeaderTool/
```

| Tool | Responsibility |
|---|---|
| MofaiHeaderTool | Build-time reflection metadata processing and generation. |

Tools are not runtime engine systems. They must remain focused and integrate through CMake.

---

## 4. Dependency Direction

The dependency graph is defined by the current CMake target relationships. The following is a responsibility-level guide, not permission to add arbitrary links.

| System | May depend on |
|---|---|
| Core | No higher-level Mofai system |
| Math | No higher-level Mofai system |
| Window | Core and its platform integration |
| Input | Core, Math and Window/event integration as required |
| Graphics | Math and Window/context integration |
| Assets | Its asset contracts and required lower-level asset dependencies; never Editor |
| Project | Assets and Core-level services |
| ECS | Core-level primitives and Math where required |
| Scene | Core, Assets, Math and ECS |
| Reflection | Its own metadata and registration contracts |
| Resources | Assets, Animation, Core and Math |
| Renderer | Graphics, Math, Scene and Window |
| Physics | Scene and its physics backend |
| Animation | Assets, Core, Math and Scene |
| Navigation | Math and Scene |
| Terrain | Math and its required scene integration |
| Particles | Math and Scene |
| Audio | Resources and Scene |
| Scripting | Project and the required reflection/build interfaces |
| UI | Math, Window and the ImGui integration target |
| Runtime | Runtime-required engine systems; never Editor |
| Editor | Runtime and editor-specific systems/dependencies |
| Sandbox | Editor application target |
| Tests | Only the targets required to test the relevant behaviour |

Dependencies must never be added merely to make a symbol convenient to access. If a lower-level system needs functionality from a higher-level system, define a lower-level interface or callback and let the higher-level system supply the implementation.

The exact links in CMake are authoritative. When this table and actual approved CMake architecture diverge, inspect the implementation and update this document as part of the architectural correction.

---

## 5. Runtime and Editor Composition

Mofai separates the reusable game runtime from the visual editor.

```text
Mofai Runtime
    ├── Core
    ├── Application / Window / Input
    ├── Math / ECS / Scene
    ├── Assets / Project / Resources
    ├── Graphics / Renderer
    ├── Physics / Audio
    ├── Animation / Particles / Navigation / Terrain
    ├── UI / Scripting
    └── Runtime

Mofai Editor
    ├── Mofai Runtime
    ├── Editor workspace and docking
    ├── Viewport and scene editing
    ├── Hierarchy and Inspector
    ├── Asset Browser and Console
    ├── Animation / Cinematic / Audio / Particle authoring
    ├── Project Hub and settings
    └── Build and production tools
```

The runtime must not depend on Editor. Editor may depend on runtime interfaces and add authoring/presentation functionality.

The public installed SDK exposes runtime headers and libraries. Editor implementation headers and source files are not part of the public runtime SDK.

---

## 6. Project and Asset Layout

Mofai project layout is owned by `Project` and validated by its project-layout and project-manager interfaces.

A game project is separate from the Mofai engine repository. The current generated C++ project workflow uses CMake and the Mofai runtime package.

A representative project may contain:

```text
MyGame/
├── MyGame.mofai
├── CMakeLists.txt
├── Source/
│   ├── Main.cpp
│   └── Game/
├── Assets/
│   ├── Models/
│   ├── Textures/
│   ├── Materials/
│   ├── Scenes/
│   ├── Audio/
│   └── ...
└── .mofai/
    └── ...
```

The exact folders are governed by `ProjectLayout` and the project template implementation. Do not hardcode a second project layout in Editor or game tooling.

- The `.mofai` project file is the project identity/configuration entry point.
- `Source/` contains game-owned C++ source.
- `Assets/` contains game-owned source assets.
- `.mofai/` is reserved for Mofai project metadata and generated project-local data.
- Build output belongs in the configured build directory and must not be committed as source.
- Project asset references should use validated project-relative paths and stable asset identity where supported.

Do not store user/game project data in the engine repository unless it is an intentional test fixture or bundled Sandbox development asset.

---

## 7. Precompiled Header

Location:

```text
Engine/Mofai/PCH/pch.h
```

CMake configures the PCH for applicable Mofai-owned targets through the existing helper in `Engine/CMakeLists.txt`.

The PCH contains commonly used standard C++ headers and platform definitions required by the engine. It must not contain Mofai subsystem headers or be used to bypass target dependencies.

When changing the PCH:

1. Check existing target usage.
2. Add only justified common headers.
3. Ensure third-party targets do not inherit it unintentionally.
4. Rebuild all affected targets.
5. Check compile-time and dependency effects.

The PCH's lowercase filename is an established repository convention and must not be changed casually.

---

## 8. Public API and Umbrella Headers

The public engine umbrella is:

```cpp
#include <Mofai/Mofai.h>

using namespace Mofai;
```

`Mofai/Mofai.h` aggregates the public engine-facing interfaces. Subsystems may also provide their own umbrella headers.

Rules:

- Keep public headers separate from private implementation details.
- Update the relevant umbrella header when public interfaces change.
- Update the main `Mofai.h` umbrella when the supported public surface changes.
- Do not expose Editor internals through the installed Runtime SDK.
- Do not make public interfaces depend on Editor-only types.
- Preserve compatibility or explicitly document breaking changes.
- Avoid circular dependencies and unnecessary transitive includes.

The source-build `Mofai.h` may expose Editor interfaces when those headers are available; the installed runtime SDK intentionally excludes Editor internals. Preserve this distinction.

---

## 9. Build Architecture

The root CMake file configures the project and adds the engine, tests, tools and development application.

The main engine build is organised in `Engine/CMakeLists.txt`.

Representative targets include:

```text
Engine/CMakeLists.txt
├── MofaiCore
├── MofaiInput
├── MofaiWindow
├── MofaiApplication
├── MofaiAssets
├── MofaiProject
├── MofaiScene
├── MofaiReflection
├── MofaiAnimation
├── MofaiParticles
├── MofaiNavigation
├── MofaiTerrain
├── MofaiGraphics
├── MofaiRenderer
├── MofaiResources
├── MofaiPhysics
├── MofaiAudio
├── MofaiScripting
├── MofaiImGui
├── MofaiUI
├── MofaiRuntime
└── MofaiEditor

Sandbox/CMakeLists.txt
└── Sandbox executable

Tests/CMakeLists.txt
├── MofaiTests
├── MofaiEditorTests
├── MofaiGraphicsTests
└── MofaiRuntimeTests
```

The exact target composition is maintained in CMake. Each compiled subsystem should have a clear target and link only the dependencies it requires.

The root build supports C++20 and the CMake version documented in `README.md`.

### 9.1 Runtime SDK

Mofai provides a CMake package for game projects:

```cmake
find_package(Mofai REQUIRED)
target_link_libraries(MyGame PRIVATE Mofai::Runtime)
```

Generated C++ game projects should consume the runtime package. They must not compile Mofai engine source directly through `add_subdirectory()` when the supported SDK workflow is available.

The SDK contains the public runtime headers, required public third-party headers, static runtime libraries and CMake package configuration. Editor internals are excluded.

### 9.2 Development Application

`Sandbox` is the current development/editor application target and links the editor target. It is not the public game runtime and should not be treated as a generated game project.

---

## 10. Third-Party Dependencies

All third-party dependencies are located in:

```text
Engine/External/
```

The current repository includes integrations such as SDL3, GLM, GLAD, ImGui, Assimp, Bullet, OpenAL Soft, spdlog, stb, nanosvg and Catch2.

The exact versions, licences and notices are recorded in the root `LICENSE` file.

Rules:

- Keep third-party code inside `Engine/External/`.
- Configure and link dependencies through CMake.
- Link each dependency only to the targets that need it.
- Preserve required licence notices.
- Do not modify vendored code unless required and documented.
- Do not copy third-party implementation code into Mofai subsystem directories.
- Do not add a dependency without checking whether the existing stack already provides the required capability.

---

## 11. Naming Convention

Mofai uses the following conventions:

- Namespace: `Mofai`.
- Project-owned C++ types and identifiers generally use PascalCase.
- Project-owned source and header filenames generally use PascalCase.
- Engine macros and compile definitions use the `MF_` prefix.
- Existing established names such as `pch.h` remain unchanged.
- Third-party code retains its upstream naming conventions.
- Mandatory tool and repository names remain unchanged.

Example:

```cpp
#include <Mofai/Mofai.h>

using namespace Mofai;

class GameApplication;
void CreateScene();
```

Do not introduce legacy `AN_` naming into Mofai-owned code.

---

## 12. Testing Architecture

Tests live in `Tests/` and are organised by the target and subsystem being tested.

Current test targets include:

- `MofaiTests` — core engine systems and data-oriented functionality.
- `MofaiEditorTests` — editor, project workflow and scene-editing behaviour.
- `MofaiGraphicsTests` — graphics and rendering behaviour.
- `MofaiRuntimeTests` — runtime, input/action-map and gameplay integration.

Testing principles:

- Prefer deterministic unit tests for subsystem logic.
- Use integration tests where system boundaries need verification.
- Do not require a live editor window or graphics context for tests that can be isolated.
- Preserve graphics test skip behaviour on unsupported environments.
- Test asset import using representative fixtures.
- Test public SDK consumption when public headers or package configuration change.
- Do not claim a test passed unless it was actually executed.

---

## 13. Architectural Evolution

Mofai evolves through practical implementation, not speculative infrastructure.

- New systems are introduced only when a concrete task requires them.
- New subsystems must have a clear owner, public interface, CMake target and dependency position.
- Do not create empty placeholder directories or umbrella headers for hypothetical systems.
- Do not introduce a cross-API RHI, networking stack, plugin framework, new scripting language or dynamic module loader without an explicit architectural decision.
- Keep runtime and Editor responsibilities separate.
- Preserve the public SDK contract.
- Update this document when an approved architectural change is implemented.
- Keep documentation aligned with the actual repository and CMake graph.

The architecture should remain understandable, testable, efficient and suitable for a serious general-purpose game engine.
