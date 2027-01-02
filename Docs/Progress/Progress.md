# Mofai Development Progress

## Comprehensive Engine and Editor Refinement — 2027-01-02

### In Progress

- Increased top chrome, toolbar, scene-tab, bottom-tab, status-bar, and frame dimensions to eliminate descender clipping and overlapping text regions.
- Increased Mofai window, panel, popup, tab, scrollbar, grab, and control rounding for a more professional desktop-editor presentation.
- Centralized dock-height calculations for the bottom authoring and status chrome.
- Expanded and centered the Project Hub with a usable minimum size and constrained responsive bounds.
- Replaced implicit Inspector reset-popup IDs with stable explicit IDs to remove ImGui assertions.
- Resolved model asset-GUID churn after imported-material rescans so spawned model renderables retain the current registered model ID.
- Replaced the README with a concise professional project overview, build instructions, SDK workflow, and repository layout.
- Extracted bottom authoring-tab and status-bar rendering into `EditorChrome.cpp` and registered it as part of `MofaiEditor`.

### Verification

- Fresh Debug configure and core target build succeeded in `build-copilot`.
- `MofaiTests` passed.
- `MofaiRuntimeTests` passed.
- The model-spawn regression test passed after the asset-ID lifetime fix.
- `MofaiEditorTests` passed after the Inspector and model-ID fixes.
- `MofaiGraphicsTests` passed after validating the responsive resting dock layout.

Updated: 2026-12-27

## Editor Redesign, Material Uniqueness, Workspaces, Production Export & Release 0.1.3 — 2026-12-27

### Delivered

- **Material Sharing & Uniqueness Fix:**
  - Added `IsDefaultMaterialAsset`, `CountSceneMaterialReferences`, `GenerateUniqueMaterialPath`, and `MakeMaterialUnique` in `Engine/Mofai/Editor/MaterialAuthoring.h/.cpp` (preserving relative shader/texture links cleanly when cloning `.artmat` assets).
  - Added undoable `Editor::AssignMaterialToEntity` and `Editor::MakeMaterialUniqueForEntity` APIs.
  - Protected `DefaultLit.artmat` from accidental global edits in both `InspectorPanel` and `MaterialEditorPanel` (showing a protected badge, shared object reference count, **Make Unique**, **Make Unique & Apply**, and an explicit opt-in toggle to edit the shared default).
  - Added `MOFAI_ASSET_MATERIAL` and `MOFAI_ASSET_TEXTURE` drag-and-drop sources in `AssetsBrowserPanel` and drop targets in `InspectorPanel` (Material slot & texture combos) and `ViewportPanel` (raycast pick onto target entity).
- **Modular Editor Infrastructure & `Agent/NewEditor.webp` Visual Layout:**
  - Added `EditorTheme.h/.cpp` (exact dark slate-obsidian `#111317`/`#181A20`/`#1F222A` + Mofai Orange `#F2821E` palette, metrics, and crisp vector drawlist icons), `EditorCommands.h/.cpp` (centralized command registry), and `EditorTimeline.h/.cpp` (reusable transport, ruler, playhead scrubber, tracks, clips, and draggable keyframes).
  - Updated `MofaiTheme.cpp` to apply the exact `Agent/NewEditor.webp` theme.
  - Restructured `Editor.cpp` dockspace layout (`LayoutSchemaVersion = "4"`): top brand/menu/gizmo-toolbar + `Play`/`Save`/`Export`/`Production` cluster, compact scene tab strip (`MainScene`), right column (`Hierarchy` 54% over `Inspector` 46%), upper-left `Viewport`, bottom-left `Asset Browser` / `Console`, and bottom-right authoring workspace tabs (`Material`, `Terrain`, `Animator`, `UI`, `Particle System`, `Audio`, `Cinematics`).
  - Renamed panel window titles to match the design (`Inspector`, `Asset Browser`, `Particle System`, `Audio`) and updated corresponding test expectations.
- **Authoring Workspaces & New Runtime Systems:**
  - **Material Editor** (`MaterialEditorPanel.h/.cpp`): asset list, live preview sphere, PBR controls, protected default / shared-ref warnings, Make Unique, drag-drop, and New Material.
  - **Terrain Editor** (`TerrainPanel.h/.cpp`): Raise/Lower/Smooth/Flatten brushes, radius/strength/target controls, resolution resize, `.artterrain` save/load, and OBJ export.
  - **Animator** (`AnimatorPanel.h/.cpp`): clip/skeleton info, speed/loop controls, and timeline scrubber using `EditorTimeline`.
  - **Visual UI Editor** (`Engine/Mofai/UI/UICanvas.h/.cpp` + `Editor/UIEditorPanel.h/.cpp`): `.mofaiui` serializable runtime widget document (`Panel`, `Text`, `Button`, `Image`, `Slider`, `ProgressBar`) with interactive drag canvas, hierarchy, and property inspector.
  - **Particle System Editor** (`ParticlePreviewPanel.h/.cpp`): live preview canvas plus `EmissionRate`, `Lifetime`, `Size`, `Velocity`, `Acceleration`, colors, and playback controls.
  - **Audio Editor** (`AudioMixerPanel.h/.cpp`): master volume, clip dropdown selector, volume/pitch/loop/3D spatial toggles, playback buttons, and live level bar.
  - **Cinematics / Sequencer** (`Engine/Mofai/Animation/Sequence.h/.cpp` + `Editor/CinematicsPanel.h/.cpp`): `.mofaisec` serializable runtime sequence (Camera, Transform, Audio tracks; clips; keyframes with Linear/Step/Smooth interpolation; `Evaluate(Scene&, float)`) paired with `EditorTimeline` authoring UI.
- **Production Export Workflow:**
  - Added `Engine/Mofai/Project/ExportPipeline.h/.cpp` (`ExportGameBundle`) and `ProductionPanel.h/.cpp`, cleanly separating **Project Build** (compilation into `.build/`) from **Game Export** (distributable bundle staging executable, `.mofai`, non-source assets, optional `.mofai` metadata, startup-scene warnings, and `export_manifest.json`).
- **Release Preparation (`0.1.3`):**
  - Bumped root workspace version and fallback engine version in `CMakeLists.txt` and `Engine/CMakeLists.txt` to `0.1.3`. Git tag `0.1.3` is intentionally left for the user to create and push.
- **Tests Added:**
  - Added uniqueness/protection/undo/save-load round-trip test in `Tests/MaterialPipelineTests.cpp`.
  - Added `Tests/NewEditorWorkspacesTests.cpp` covering `EditorCommandRegistry`, `CinematicSequence`, `UICanvas`, and `ExportGameBundle`.

### Verification

- Full workspace build succeeded (all libraries, `Sandbox`, and 4 test executables).
- Updated `Tests/GraphicsTests.cpp` layout assertions to verify the new `Agent/NewEditor.webp` proportions.
- All 4 offscreen CTest suites passed (see final verification report below).

## Editor Workflow, ECS Scripting, Physics Menu, `.txt` Assets, Clipboard & Scene Instancing — 2026-12-26

### Delivered

- **Extensible Component Registry & Physics Menu:** Added `Engine/Mofai/Scene/ComponentRegistry.h/.cpp` (`ComponentDescriptor`, `RegisterComponentDescriptor`, `GetComponentDescriptors`, `AddComponentToEntity`) and registered descriptors alongside serializers in `Scene` (`Camera`), `PhysicsWorld` (`Rigid Body`, `Box Collider`, `Sphere Collider`, `Capsule Collider`, `Plane Collider`, `Mesh Collider`, `Character Controller` under `"Physics"` with uniqueness/mutual-exclusion checks), `AudioSystem`, `ParticleSystem`, `NavigationSystem`, and `SceneRuntime` (`Animator`). Rebuilt `InspectorPanel`'s `Add Component` popup dynamically from registered descriptors grouped by category (with `"Physics"` prioritized first).
- **ECS & Runtime Scripting System:** Added `Engine/Mofai/Scripting/Script.h/.cpp` (included from `Scripting/Scripting.h`, compiled in `MofaiScene`) providing `Mofai::Script` (`OnAttach`, `OnStart`, `OnUpdate(float)`, `OnFixedUpdate(float)`, `OnDestroy`), context accessors (`GetEntity`, `GetScene`, `GetRuntime`, `GetTransform`, `HasComponent<T>`, `GetComponent<T>`, `AddComponent<T>`), `ScriptComponent` (ordered vector of `{Name, Enabled}` entries supporting multiple scripts per entity with v2 serialization), global `RegisterScript` / `MOFAI_REGISTER_SCRIPT`, and `ScriptRuntime` integrated into `SceneRuntime` (disabled during Edit Mode preview via `RuntimeOptions::Scripts = false`). Faulting/missing scripts are caught and recorded without crashing sibling scripts, and instances tear down cleanly on disable, destruction, or shutdown. Added Inspector `Scripts` drawer and `Add Component → Script` submenu.
- **Plain `.txt` Asset Support & Safe Text Editing:** Added `AssetType::Text` (`"text"`) keeping C/C++ source files strictly as `AssetType::Script` so folders containing only `.txt` files are never flagged as code folders. Added UTF-8 and binary-null validation in `AssetImporter`, Content Browser display/tooltip/double-click open support, and plain-text mode in `CodeEditorPanel` (`IsSupportedTextPath` vs. `IsSupportedSourcePath` / `IsSupportedDocumentPath`) that validates UTF-8, preserves exact contents (including line endings and UTF-8 BOM), disables C++ syntax highlighting/symbols/auto-indent for `.txt`, and reports encoding/file errors safely.
- **Panel-Aware `Ctrl+C` / `Ctrl+V` Shortcuts & Clipboard:** Added `FocusedEditorPanel` tracking across `Hierarchy`, `Viewport`, `Inspector`, `Content Browser`, and `CodeEditorPanel`, clipboard state in `Editor`, entity subtree copy/paste preserving hierarchy/components/Undo (clearing duplicate `Primary` on pasted cameras and regenerating nested `InstanceId`s), and non-overwriting asset copy/paste (`_Copy`, `_Copy2`, …) with new `AssetId` registration. Shortcuts respect focused panels, `WantTextInput`, open popups, and `CodeEditorPanel` focus.
- **Reusable Scene Instancing / Composition:** Added `SceneInstanceComponent` and `Engine/Mofai/Scene/SceneInstancing.h/.cpp` (`InstantiateSceneAsset`, `RefreshSceneInstance`, `RefreshSceneInstances`, `UnpackSceneInstance`, `CopyEntitySubtree`, `DestroyEntitySubtree`), plus `Editor` instance APIs with auto-refresh on `Editor::OpenScene` (for `AutoRefresh == true`) and direct/indirect recursive cycle rejection (`std::filesystem::equivalent` against `m_SceneFile`). Added drag-and-drop (`MOFAI_ASSET_SCENE`) from Content Browser to Hierarchy and Viewport, `[Instance]` badges/tooltips/context actions in Hierarchy, and a `Scene Instance` Inspector section.
- **Fixes & Tests:** Fixed an unsigned upper-bound overflow check in `ComponentReader::Int<T>` (`ComponentSerialization.h`), preserved descendant `" Copy"` naming in `Editor::DuplicateEntitySubtree`, updated four legacy `.txt == Unknown` assertions in `Tests/AssetCatalogTests.cpp`, `Tests/AssetRegistryTests.cpp`, and `Tests/ModelImportTests.cpp`, and added comprehensive coverage in `Tests/WorkflowFeaturesTests.cpp`. Updated `Docs/Architecture/Architecture.md`.

### Verification

- Full workspace build succeeded with `CCACHE_DISABLE=1 cmake --build build --parallel` (including `Sandbox`, `MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`).
- Offscreen CTest passed 100% (4/4 suites, 49.81s total) against the final binaries (`MofaiTests` 28.97s, `MofaiEditorTests` 7.04s, `MofaiGraphicsTests` 12.95s, `MofaiRuntimeTests` 0.81s).

## Precompiled Runtime SDK & Project Engine Versioning — 2026-12-26

### Delivered

- Defined the single source of truth for Mofai's engine version on the root `MofaiWorkspace` CMake project (`VERSION 0.1.0 LANGUAGES C CXX`), generated `<Core/EngineVersionConfig.h>` from `Engine/Mofai/Core/EngineVersionConfig.h.in`, and added `Engine/Mofai/Core/EngineVersion.h` (included by `Core/Core.h`) with semantic version parsing, ordering, and compatibility classification (`Match`, `Unspecified`, `DifferentPatch`, `DifferentMinor`, `DifferentMajor`, `NewerThanEngine`, `Invalid`).
- Added optional `EngineVersion` (`engine_version`) to `ProjectSettings` and `ProjectFile`. Newly created and newly imported projects record the running engine version; legacy `.mofai` files without `engine_version` remain valid and are never silently modified.
- Added `ProjectManager::InspectProjectVersion`, `ProjectOpenOptions::AllowEngineVersionMismatch`, and `Project::GetVersionCheck()`. Opening a project whose recorded `engine_version` differs from the running engine is blocked unless explicitly allowed, never silently migrating or overwriting `engine_version`. `Editor::OpenProject` stores pending mismatch state so `ProjectHub` offers an explicit **Open Anyway (Keep Recorded Version)** / **Cancel** decision, and `ProjectSettingsPanel` displays both recorded and running engine versions.
- Added `Engine/cmake/MofaiPackage.cmake` and `Engine/cmake/MofaiConfig.cmake.in` to export the precompiled `Mofai::Runtime` (alias `Mofai::MofaiRuntime`) static SDK package without modifying `Engine/External/`. Generated a build-tree `MofaiConfig.cmake` / `MofaiConfigVersion.cmake` under `<build>/cmake/Mofai/` (zero archive copying during engine dev) and relocatable `cmake --install` rules (`include/mofai`, `include/mofai/third_party/glm`, `lib*/mofai`, `lib*/cmake/Mofai`, and `bin/MofaiHeaderTool`) using `GNUInstallDirs` with `SameMinorVersion` compatibility.
- Updated `ProjectTemplate` (`DiscoverEngineSdkDirectory`, `ResolveMofaiPackageDirectory`, `GenerateCppProjectTemplate`) so generated C++ game projects use `find_package(Mofai REQUIRED)` and `target_link_libraries(<Target> PRIVATE Mofai::Runtime)` instead of `add_subdirectory()` on the engine source tree. Updated `BuildSystem::Configure` and `ScriptEngine` to pass `-DMofai_DIR=<sdk>` and locate `MofaiHeaderTool` from the discovered SDK or build tree.
- Added tests in `Tests/ProjectFileTests.cpp`, `Tests/ProjectWorkflowTests.cpp`, and `Tests/ProjectWorkflowEditorTests.cpp` covering `engine_version` round-trip, parsing/compatibility classification, mismatch blocking and explicit opt-in without file modification, legacy project compatibility, `find_package(Mofai REQUIRED)` template generation without `add_subdirectory`, and `ResolveMofaiPackageDirectory`.

### Verification

- Full single-threaded workspace build succeeded (`cmake --build build -j 1`, including `Sandbox`, `MofaiHeaderTool`, `MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`).
- Offscreen CTest passed 4/4 (`MofaiTests` 73/73 in 46.84s, `MofaiEditorTests` 1.20s, `MofaiGraphicsTests` 13.08s, `MofaiRuntimeTests` 0.03s) with `CCACHE_DISABLE=1 SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ALSOFT_DRIVERS=null`.
- Relocatable SDK install succeeded (`cmake --install build --prefix /tmp/mofai_sdk_install_test`), was moved to `/tmp/mofai_sdk_relocated`, and a standalone C++ game project (`find_package(Mofai REQUIRED)` + `Mofai::Runtime`, no `add_subdirectory`) built and ran `--version` (`0.1.0`) in three modes:
  1. Relocated installed SDK via `CMAKE_PREFIX_PATH` (configured in 2.1s).
  2. After deleting `.build/` and reconfiguring via `Mofai_DIR` (configured in 1.4s, zero engine rebuild).
  3. Build-tree SDK via `build/cmake/Mofai` (configured in 1.0s).

### Deliberately postponed / known limitations

- Project migration UI/backup workflow, multi-version download/installation, Project Manager redesign, static vs. shared final decision, Editor/runtime deployment packaging, and RPM/DEB/installer packaging remain postponed per `NewTask.md`.
- Editor headers (`Engine/Mofai/Editor/`) are excluded from the Runtime SDK install to avoid exposing ImGui internals.
- No OS-level `mofai` installation path or package repository assumptions were added.

## Simplify Build Directory and CMake Configuration — 2026-12-25

### Delivered

- Set the default project build directory to `.build/` (`DefaultProjectBuildDirectory`) inside the project root and added `".build"` to `AssetIgnoreRules::IgnoredDirectoryNames` so build artifacts are never indexed as assets.
- Removed external CMake root selection and configuration from `ProjectSettings`, `ProjectCreationOptions`, `ProjectLayout`, `ProjectManager`, `Editor`, `ProjectHub`, `ProjectSettingsPanel`, and `ScriptEngine`. Mofai projects always configure and build the `CMakeLists.txt` located at the project root.
- Kept backward compatibility for existing `.mofai` files by safely ignoring obsolete `cmake_root` entries on load and omitting them when saved again. Retained `BuildDirectory` field validation in `ProjectFile` while always resolving project builds to `.build/`.
- Added `ValidateProjectBuildDirectory` in `ProjectLayout` and strict containment validation in `ScriptEngine::BuildCurrentProject` so build directories cannot resolve outside the project root (rejecting traversal, external absolute paths, the project root itself, and symlink escapes).
- Simplified `ProjectHub` and `ProjectSettingsPanel` to remove external CMake root inputs/file dialogs and build-directory customization fields, displaying read-only project-root `CMakeLists.txt` status and `.build/` location alongside the optional build configuration.
- Kept Build, Play, Stop, CMake File API executable discovery, `.mofai/build_metadata.txt`, and build-freshness checks aligned on the project-root `CMakeLists.txt` and `.build/` directory (marking stale metadata referencing a non-`.build` directory or external CMake root as outdated).
- Updated `Tests/ProjectWorkflowTests.cpp` and `Tests/ProjectWorkflowEditorTests.cpp` to verify `.build/` defaults, build-directory containment rejection, legacy `cmake_root` safe loading/dropping, root-`CMakeLists.txt` builds, metadata persistence, freshness checks, Project Hub behavior, and Play/Stop lifecycle.

### Verification

- Full workspace build succeeded (`Sandbox`, `MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`).
- Offscreen CTest passed 4/4 (`MofaiTests` 70.21s, `MofaiEditorTests` 1.21s, `MofaiGraphicsTests` 11.14s, `MofaiRuntimeTests` 1.37s) with `SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ALSOFT_DRIVERS=null`.
- Also fixed a dangling component reference (`auto& a`) in `Tests/CameraTests.cpp` after a second `Emplace` reallocated the `CameraComponent` pool.

## Camera Visualization — 2026-12-25

### Delivered

- Added `Editor/CameraDebug` (pure math/geometry helper, registered in `Engine/CMakeLists.txt`) to generate editor-only wireframe camera icons (body, flared lens hood, upright top indicator, and short forward arrow along `-Z`) and camera frustums (near plane, far plane, apex/side edges, and forward arrow along `-Z`) for both Perspective and Orthographic `CameraComponent` entities. Icons are color-coded for Primary vs. secondary vs. selected states and orthonormalized so non-uniform scale does not distort the visualization.
- Reused `ViewportRenderer`'s existing `MeshPrimitive::Lines` debug-line shader, material, and resizable vertex buffer via a shared `DrawDebugLines` helper for both physics collider wireframes and camera visualization—no duplicate rendering system introduced.
- Icons render for all live `CameraComponent` entities in the editor viewport; full frustums render when selected and update live with transform and camera property changes. `ViewportPicking` includes camera icon bounds so cameras can be clicked directly in the viewport.
- Added optional editor-only camera preview (`ViewportRenderer::RenderCameraPreview`, `m_CameraPreviewTarget`) toggled via **Camera Preview** in the Viewport toolbar or **Show Camera Preview** in Properties. It renders sky, directional lighting/shadows, and scene geometry into a dedicated offscreen target and displays a picture-in-picture overlay in the bottom-right corner of the viewport without any editor overlays (no icons, frustums, grid, ground, physics debug, or gizmos).
- Kept all camera visualization and preview strictly editor-only (`SceneRuntime::Draw` and game targets never draw them), and kept the editor viewport camera separate from scene `Camera3D` entities.
- Added unit tests in `Tests/CameraTests.cpp` covering validation, icon orientation, exact perspective/orthographic frustum math, transform updates, degenerate transforms, selection filtering, primary vs. secondary colors, and preview toggle state. Added an offscreen graphics test in `Tests/GizmoGraphicsTests.cpp` verifying icon/frustum pixel rendering, camera preview contents without debug overlays, invalid camera rejection, and camera pick candidates.

### Verification

- Full workspace build succeeded (note: `CCACHE_DISABLE=1` used inside the read-only sandbox cache environment).
- Offscreen CTest passed 4/4 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`) with `SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ALSOFT_DRIVERS=null`.

### Known limitations

- Camera icons are line-wireframe silhouettes rather than shaded billboards, and very large far-plane distances (such as the default `1000.0`) extend well beyond typical viewport framing while the near plane and forward arrow remain visible up close.
- The picture-in-picture preview follows the primary selected camera entity when multi-selecting multiple cameras.

## Build and Play Workflow — Sub-task 3 (2026-12-25)

### Delivered

- Extended project settings and `.mofai` persistence with optional `CMakeRoot` (`cmake_root`) and `BuildConfiguration` (`build_configuration`), validating CMake roots as existing `CMakeLists.txt` files and storing in-project selections relative and external selections absolute while preserving legacy/default behavior.
- Added CMake root selection to Project creation, opening, importing, and Project Settings, including native SDL3 file dialogs with manual-path fallback, validation feedback, persistence, and conflict rejection when combining generated C++ templates with an explicit CMake root. Project Hub Create also exposes build configuration.
- Updated `BuildSystem` to pass build configuration (`-DCMAKE_BUILD_TYPE=` on configure, `--config` on build). `ScriptEngine` now resolves the configured CMake root (or `<project>/CMakeLists.txt` by default), rejects build caches configured for a different CMake source, reads CMake File API replies to discover executable targets and paths without hardcoded names, and persists build metadata in `.mofai/build_metadata.txt`.
- Added build-freshness checks comparing sources/CMake files against the executable and comparing the configured CMake root, build directory, and build configuration against the recorded build.
- Added `Editor/GameProcess` for non-blocking external executable launch/stop on POSIX and Windows. Build remains asynchronous and reports CMake/compiler output and diagnostics in the Console; Play Built Project launches the latest recorded executable with the active `.mofai` file as `argv[1]` without rebuilding, and gives clear feedback for missing, outdated, or unavailable executables. Stop Game Process terminates it, exit codes are logged, and project switch/close/destruction stops it. In-editor Play Mode remains separate.
- Added tests for CMake root validation/persistence/import/template conflict, configured external CMake builds, metadata reload, outdated root/configuration/directory/source detection, cache source mismatch, Project Hub CMake/build configuration state and submission, and external Play/Stop process lifecycle including missing/outdated executable feedback.

### Verification

- Full workspace build succeeded.
- Offscreen CTest passed 4/4 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`) with `SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ALSOFT_DRIVERS=null`.
- Focused project/build tests passed: `MofaiTests` CMake/build metadata cases (95 assertions), `MofaiEditorTests` Project Hub/Play process cases (87 assertions).

### Known limitations

- Projects with multiple executable targets have all artifacts recorded, but Play selects the newest executable artifact; there is no per-target picker.
- Build freshness uses timestamps and configured root/build directory/configuration rather than source content hashes or a background file watcher.
- Only one external game process can be launched from the Editor; Stop terminates the process directly.

## Primary Scene Selection and Save Workflow — 2026-12-25

### Delivered

- `Ctrl+Shift+S` now always opens the Save Scene dialog for an existing or untitled scene; `Ctrl+S` still saves an existing scene directly and opens the dialog only for untitled scenes.
- Added a `Set as Primary Scene` checkbox to the Save Scene dialog. Saving with it checked writes the scene and persists its project-relative path as `StartupScene` in the project's `.mofai` file; saving unchecked preserves the configured Primary Scene (while still retargeting the path when the currently configured Primary Scene itself is renamed/moved through Save As).
- Added explicit `Editor::SaveSceneAs(destination, setAsPrimary, error)` behavior while retaining the legacy `SaveSceneAs(destination, error)` helper that auto-registers a first Primary Scene. `SaveSceneDialog` owns the resettable checkbox state.
- Content Browser rename/move operations now notify the Editor through `HandleAssetPathMoved`, updating both the open scene file path and any matching Primary Scene reference. Save As already retargets renamed/moved primary scenes and logs the old and new paths.
- Missing Primary Scene files detected on project open are cleared safely from the project settings with clear Console feedback instead of repeatedly failing to open a dangling reference. Project Settings exposes a `Clear Primary Scene` action, and the standalone runtime now reports specific missing/unreadable Primary Scene errors instead of a generic file-open failure.
- Added tests covering the dialog checkbox state, explicit checked/unchecked Save As behavior, switching and renaming/moving Primary Scenes, persistence across project reopen, Content Browser path updates, missing Primary Scene cleanup, and `Ctrl+Shift+S` opening the dialog for an existing scene.
- Updated `Docs/Architecture/Architecture.md` for the Save Scene/Primary Scene workflow and startup reference handling.

### Verification

- Full workspace build succeeded.
- `MofaiEditorTests` passed 78 cases / 44,355 assertions.
- `MofaiRuntimeTests` passed with 816 assertions (2 pre-existing OrbitDemo fixture cases skipped).
- Offscreen `MofaiGraphicsTests` "Editor default dock layout..." case passed 268 assertions including `Ctrl+Shift+S` and default unchecked checkbox.

### Known limitations

- The scene file deletion UI is not part of the Content Browser; deletion of the Primary Scene file is handled safely when the project is next opened or when the runtime starts.
- The dialog checkbox defaults to unchecked on every open rather than pre-checking the currently configured Primary Scene.

## Camera3D and Primary Camera Management — 2026-12-25

### Delivered

- Added shared `Scene/CameraUtils` helpers (`FindPrimaryCamera`, `HasPrimaryCamera`, `SetPrimaryCamera`, `EnforceSinglePrimaryCamera`) and wired them into Scene, Editor, Properties and runtime code. A scene can contain at most one Primary `CameraComponent`; marking a camera Primary clears the previous Primary, and loading a scene with conflicting primaries keeps the first camera in entity order and reports a load warning.
- Added `Create Entity → Cameras → Camera3D` in the Hierarchy context menus and a working Cameras category in the Object Creation window. Created entities are real scene entities with `Transform`, `NameComponent` and `CameraComponent`; the first camera in a scene becomes Primary automatically, later cameras start non-Primary, and creation is undoable.
- Expanded the Properties camera editor with projection mode, Primary toggle, Field of View, Orthographic height, Near plane and Far plane, with clamping/validation. Primary edits commit through the existing undoable scene-change path. Duplicating a camera never copies Primary status, and deleting a Primary camera clears primary state and logs guidance.
- Updated `SceneRuntime::Draw` to render through the scene's primary camera and emit a clear warning once when no Primary camera exists instead of silently drawing an empty screen. Editor Play Mode also logs a warning when the played scene has no Primary camera. Editor viewport cameras remain separate from scene `Camera3D` entities.
- Added `Tests/CameraTests.cpp` covering Camera3D creation and undo, primary switching/clearing/single-primary enforcement, camera serialization round-trip, duplicate/delete behavior, conflict normalization on load, and the Object Creation window path.
- Updated `Docs/Architecture/Architecture.md` for camera helpers, Camera3D creation, Properties editing and runtime primary-camera behavior.

### Verification

- Built `MofaiEditorTests` and ran the complete suite: 76 test cases, 44,301 assertions passed.

### Known limitations

- Removing a Primary camera does not auto-promote another camera; the user selects another Camera3D and enables Primary (or creates a new first camera).
- Camera preview thumbnails and frustum visualization in the viewport are not implemented yet.

## Rendering Pipeline Expansion — Sub-task 5 (2026-12-24)

### Delivered

- Added `Renderer::DrawScene` opaque/translucent render queues. Opaque meshes draw front-to-back; materials with tint alpha or `Opacity` below `0.999` draw back-to-front with blending enabled and depth writes disabled. Translucent materials are excluded from the directional shadow-casting pass. `Renderer::GetRenderStatistics` / `ResetRenderStatistics` expose per-frame shadow-caster, opaque, transparent, and skipped draw counters.
- Upgraded the built-in `DefaultLit` shader to receive directional shadows through the existing lighting contract, with 3x3 PCF filtering, normal-aware bias, and `u_ShadowBias` / `u_ShadowStrength` uniforms. Extended `GraphicsLighting` with configurable `ShadowBias` and `ShadowStrength`, added `u_ShadowBias` and `u_ShadowStrength` (`float`) to shader lighting-uniform validation, and wired the viewport ground and default-lit shaders to the new environment settings (`ViewportEnvironmentSettings::ShadowBias` / `ShadowStrength`, validated in `IsValid`).
- Added a built-in render-target post-processing pass to `GraphicsDevice` and `Renderer` (`PostProcessSettings` with `Enabled`, exposure, gamma, `None`/`Reinhard`/`ACES` tone mapping, saturation, and vignette). The device owns and reuses its fullscreen shader/mesh, restores GL state, validates settings, rejects identical/active/depth-only targets, and requires color attachments on both targets.
- Integrated post-processing into `ViewportRenderer`: when enabled in environment settings, viewport passes render into a reusable offscreen color target sized and resized to the output target, then a final pass writes to the requested viewport target. Shutdown destroys the offscreen target with the other viewport resources.
- Updated the `DefaultLit` generated shader tests and added validation/render coverage: `Tests/RendererTests.cpp` checks post-process setting ranges and unready-device rejection; `Tests/EditorTests.cpp` checks new viewport environment validation and default shader shadow uniforms; `Tests/LightingGraphicsTests.cpp` verifies post-process pixel output and rejection paths, opaque/translucent pass ordering and statistics, default-lit shadow reception with bias/strength, and viewport post-processing target reuse/resize.
- Updated `Docs/Architecture/Architecture.md` and `README.md` for the rendering pass, post-processing, statistics, and lighting contracts.

### Verification

- Full workspace build succeeded.
- Offscreen CTest passed 4/4 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`) with `SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ALSOFT_DRIVERS=null`.
- Offscreen `MofaiGraphicsTests` passed 21/22 cases (1 pre-existing skipped OrbitDemo fixture case) with 1372 assertions.

### Known limitations

- `RenderStatistics` provides draw counters only; there are no GPU timestamp queries or CPU frame-time breakdowns yet.
- Post-processing is a single fullscreen pass; bloom, SSAO, depth-of-field, and anti-aliasing are not implemented.
- Shadows come from one directional light with one camera-pivot-centered orthographic shadow map; cascaded shadow maps and multiple lights are not provided.
- Transparency classification uses material tint alpha/opacity; arbitrary custom-shader blend modes are not auto-detected, and translucent meshes do not sort per triangle.
- RenderGraph/declarative pass dependency management and additional graphics backends remain future work.

## Physics Authoring and Debugging — 2026-12-24

- Extended `RigidBodyComponent` and its Bullet integration with restitution, linear/angular damping, and per-axis linear/angular motion factors. Colliding bodies combine restitution using the larger value so a bouncy body can rebound from a non-bouncy floor. `PhysicsWorld` exposes angular velocity get/set, body count and rigid-body validation while keeping the existing linear velocity, gravity, step and filtered contact APIs.
- Enriched `CollisionEvent` with world-space contact `Point` and unit `Normal` fields oriented from `First` toward `Second` (entities ordered by stable runtime key). Existing `RuntimeApplication::OnCollision` and `PhysicsWorld::GetCollisionEvents` delivery is preserved and `RigidBody` serialization remains backward compatible by treating the appended fields as optional when loading v1 scenes.
- Added Properties authoring for Rigid Body components: add/remove component, Box/Sphere/Capsule shape and dimensions, kinematic/static/dynamic state, mass, friction, restitution, damping, collision group/mask and axis constraints. Edits participate in editor undo/redo through the deferred scene-change transaction path.
- Added collider wireframe generation in `Physics/PhysicsDebug` for box, sphere and capsule shapes and scene-wide collection, plus a `MeshPrimitive::Lines` path in `GraphicsDevice`/`Renderer` and a viewport "Physics Debug" toolbar toggle. The viewport draws depth-tested collider wireframes before the gizmo pass, colour-coded for static, dynamic and kinematic bodies.
- Added runtime tests for collision payload orientation/position, restitution, damping, locked axes and angular velocity, validation, settings round-trip and legacy payload defaults, and collider wireframe geometry. Added headless Properties render/undo coverage and an offscreen graphics test for line topology validation and collider wireframe rendering.
- Verified full build and all four CTest suites pass (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`) with offscreen SDL and required graphics tests.

Known limitations: physics constraints (joints) still have no authoring UI, and editor Play Mode does not expose physics debug drawing in the separate Game tab; debug wireframes are editor viewport only. Collision response uses Bullet's default settings beyond the exposed properties.

## Scene Editing and Editor Usability — 2026-12-24

- Added `Editor/UndoHistory` (bounded before/after serialized scene snapshots with selection indices, labels, redo truncation and capacity trimming) and wired `Editor` transactions and `NotifySceneChanged`/deferred notifications for create, spawn, duplicate, delete, transform, rename, reparent, renderable/camera/audio/animator/particle/navigation edits and material assignment. Ctrl+Z/Ctrl+Y/Ctrl+Shift+Z, Ctrl+D and Delete shortcuts plus Edit-menu actions now work in Edit Mode.
- Added multi-entity selection to `Editor` and `PanelContext` (`SelectedEntities`) while preserving the single-selection API. The Hierarchy supports Ctrl/Shift selection with range anchors; the Viewport supports Ctrl/Shift additive picking; `TransformGizmo` and `ViewportController` transform all selected roots about their average pivot with per-entity snapshots, a single commit flag and cancellation restore.
- Added `TransformSnapSettings` with toolbar controls and Properties numeric-field snapping for translation, rotation and scale steps.
- Added duplicate/delete operations (including hierarchy-aware duplicate subtree handling and selection of duplicated roots), drag-and-drop reparenting, context Rename/Focus/Detach/Duplicate/Delete hierarchy actions, and a multi-selection summary with Duplicate/Delete/Clear actions in Properties. Scene operations round-trip through the existing scene serialization format.
- Renamed user-facing panels from "Inspector" to "Properties" and from "Asset Browser"/"Assets Browser" to "Content Browser" across panel titles, menu/layout names, tooltips, tests and documentation. Internal C++ class/file names (`InspectorPanel`, `AssetsBrowserPanel`) and the layout schema were preserved, with the persisted layout schema bumped to version 3 so old layouts migrate to the renamed dock windows.
- Added `Tests/SceneEditingTests.cpp` coverage for undo/redo snapshots and labels, multi-selection APIs and normalization, root-only duplicate subtrees plus serialization round-trip, gizmo multi-selection and snapping, controller multi-drag commit/cancel, and headless renamed panel rendering. Added an offscreen graphics test for additive viewport picking and multi-selection gizmo rendering. Updated existing tests for renamed panel titles/labels.
- Verified full build and all four CTest suites pass (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`) with offscreen SDL and required graphics tests.

Known limitations: undo/redo captures scene snapshots rather than component-level deltas, so external/game-code mutations are not recorded; selection restore after snapshot reload is best-effort by entity index (handles are regenerated by `Scene::Load`); multi-selection Properties shows a summary rather than per-component common-value editing; transform snapping does not constrain camera navigation.

## Material and Texture Pipeline — 2026-12-24

- Unified `.artmat` parsing, validation, and serialization in shared header-only `Engine/Mofai/Resources/MaterialFile.h`, preserving legacy `vertex`/`fragment`/`texture`/`tint` documents and extending the format with `normal`, `emissive`, `metallic`, `roughness`, and `opacity`.
- Extended `TextureReference` and `MaterialData` for embedded texture metadata/data, normal maps, emissive, metallic, roughness, opacity, and source paths. `AssetImporter` and `ResourceManager` share the parser and resolve normal-map dependencies.
- Captured Assimp embedded textures in `ModelLoader` (compressed PNG/JPG/BMP/TGA and raw RGBA8) and preserved per-mesh material indices.
- Extended `Renderer`/`GraphicsDevice` with `GraphicsMaterial`, normal-map texture binding (unit 2), emissive/metallic/roughness/opacity uniforms, and normal-map ownership/destruction checks. Upgraded the built-in `DefaultLit` shaders to support these properties while keeping legacy uniform compatibility.
- Added `Editor/MaterialAuthoring` helpers that create/read/validate/save materials, extract embedded model textures to PNG, preserve project texture references in place, copy external textures into the project, and generate reusable per-material imported `.artmat` assets. `Editor::SpawnModel` now assigns imported materials per mesh instead of forcing the default material.
- Added Properties material editing (albedo/tint, opacity, emissive, metallic, roughness, base texture, normal map, preview, Apply/Revert/Reload), New Material creation, and Content Browser "New Material" and "Assign to Selected Entity" actions. Material edits invalidate runtime bindings so the viewport updates.
- Added `Tests/MaterialPipelineTests.cpp` and `Tests/MaterialPipelineGraphicsTests.cpp` covering parser validation/round-trip, importer/resource loading, embedded texture extraction, imported material assignment/reuse/external texture handling, default material editing, and GPU binding/uniform/ownership behavior.
- Verified full build and all four CTest suites pass (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`) with offscreen SDL and required graphics tests.

Known limitations: new material assets still use the existing `assets/` project convention (configurable resource locations are planned for Sub-task 4); there is no shader-graph editor or material-instance override system.


## Rename to Mofai — 2026-12-22

- Renamed the engine identity from Artnae to Mofai across engine namespaces, public include paths, macros, CMake targets, editor branding, tooling, resources, and documentation:
  - `Mofai` namespace, `#include <Mofai/Mofai.h>`, umbrella `Mofai.h`, and public `Mofai/` include root.
  - `MF_` platform/build macros and `MF_*` reflection markers; `Mofai*` CMake targets including `MofaiCore`, `MofaiEditor`, `MofaiRuntime`, `MofaiUI`, `MofaiHeaderTool`, and the four test targets.
  - `.mofai` project files with `mofai_project 1`, `.mofai/assets.artdb` with `mofai_assets 1`, `.mofai/navigation.artnav`, and `MF_SCENE` scene signatures.
- Preserved compatibility for existing user projects: legacy `.art` files (`artnae_project 1`), `.artnae/assets.artdb` (`artnae_assets 1`), `.artnae/navigation.artnav`, and `ARTNAE_SCENE` scenes remain loadable. Saving a legacy `.art` project keeps its legacy extension/header, and opening/importing an existing legacy project does not overwrite its metadata or assets.
- Updated tests with explicit legacy format coverage; all four CTest suites pass from clean and existing builds.

## Sandbox Empty Scene — 2026-12-20

Removed the rotating demo cube, its animation and its Sandbox-owned mesh and
material setup. The editor environment and Game target remain available with an
empty scene. Shader and texture fixtures remain available to graphics tests.

## Editor Viewport 2.0 — Completed

Stages 0–8 establish the editor camera, procedural environment and grid,
selection synchronization, world/local transform gizmos, and directional
lighting and shadows. The Game tab retains its independent application camera
and render target. Empty scenes can render a cleared Game target.

Clean CMake configuration and build and all three CTest targets passed with
offscreen OpenGL required. Automated checks cover navigation, input capture and
cancellation, selection, gizmo rendering and transforms, environment passes,
shadow read-back, and the separate Game image. The offscreen Sandbox started
successfully. Interactive appearance was not visually inspected.

Picking uses transformed mesh bounds. Scene files do not serialize
`MeshRenderer` components or handles, and per-instance picking bounds are not
available. TRS storage limits operations that require shear. Custom shaders
must opt into lighting and shadows. Undo/redo, multi-selection and snapping remain
future work.

## Editor Viewport 2.0 — Stage 7

The viewport now renders directional shadows into a depth-only map before the scene target. The editor ground receives ambient and directional lighting and filtered shadows from visible entities with shadow casting enabled. Material shaders can opt into the standard lighting uniforms documented in the architecture guide. Existing unlit materials remain compatible.

The shadow volume follows the camera pivot and has a configurable extent and resolution. Mesh vertices currently lack normals, so custom lit materials must derive or supply geometry-specific normals. The full build and all three CTest targets passed with offscreen OpenGL required. Graphics tests cover depth sampling, texture units, shader validation, caster movement and disabling shadows. The offscreen Sandbox started successfully. Interactive appearance was not visually inspected.

## Editor Viewport 2.0 — Stage 6

The viewport now supports translation, rotation and scaling through world and local gizmos. W, E and R select tools, and X switches space. Handles retain a constant screen size, highlight on hover and remain visible while active behind scene geometry.

Drags are evaluated from the initial transform. Release commits the result, including outside the viewport. Escape, focus loss, hiding the panel or changing scenes cancels the drag and restores the original local transform. Operations requiring unsupported shear or invalid transforms are rejected under the Stage 4 math rules.

At this stage, the full build and all three CTest targets passed with offscreen OpenGL required. Focused gizmo tests passed 93 assertions and the graphics overlay test passed 41 assertions. The offscreen Sandbox started successfully. Interactive appearance was not visually inspected.

## Editor Viewport 2.0 — Stage 5

Viewport clicks now select visible objects using the Renderer’s mesh bounds. Selection is shared with the Hierarchy and Properties. Clicks are cancelled on drag, navigation, focus loss or scene changes, and empty clicks clear selection.

The full build and all three CTest targets passed with offscreen OpenGL required. ImGui graphics tests exercised object and empty-space clicks and selection deletion. The offscreen Sandbox started successfully. Picking uses bounds, so it can select empty space inside a mesh’s bounds. Transform gizmos remain for Stage 6.

## Editor Viewport 2.0 — Stage 4

The editor now has a headless `TransformMath` module for hierarchy aware world and local operations and drag snapshots. Translation supports invertible parent matrices. World rotation requires a rigid or uniformly scaled parent, and world scaling rejects results that require shear. The Scene and Transform types remain unchanged.

The new transform tests cover hierarchy composition, world and local operations, invalid inputs and snapshot restoration. The full build and all three CTest targets passed with offscreen OpenGL required. Selection and gizmos remain scheduled for later stages.

## Editor Viewport 2.0 — Stage 3

The procedural sky, horizon, ground reference and world grid use the existing Renderer. The viewport reuses its resources across frames and resizes. Failed environment initialization falls back to scene rendering and reports the error in the Editor Console.

The full build and all three CTest targets passed with offscreen OpenGL required. Graphics tests cover pixel colors, grid axes and fading, scene occlusion, state restoration, resize and failure recovery. The Sandbox started in an offscreen smoke run. Interactive appearance was not visually inspected. Stage 4 transform algebra remains pending.

## Historical UI and Editor Foundation Status

The latest published checkpoint is `27fedf6` (`feat: add engine UI and editor foundation`), pushed to `origin/main`. It implements the UI foundation first with ImGui docking and SDL3/OpenGL3 backends, then adds the separate Editor target with six modular panels and a Sandbox integration.

The CMake build succeeds with GCC. `SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure` passes both CTest targets. The graphics smoke test initializes the UI layer and runs the Editor panel render path on the OpenGL context. CI installs Xvfb and requires the graphics test to create a context, compile/load resources, draw, and release them. The Sandbox was compiled but not visually inspected during this pass.

## Implemented

- Application lifecycle with overridable update and event hooks, a frame clock, and typed `TimeStep` values.
- SDL3 window creation and teardown, plus event translation for close, resize, focus loss, keyboard, mouse movement/buttons/wheel, and opt-in UTF-8 text input.
- Typed events, category flags, a thread-safe event queue, and type-based dispatch.
- Per-application input state for held and per-frame key/button transitions, pointer position, and wheel deltas. Focus loss clears held state.
- Engine-owned key and mouse button codes, plus named action bindings for keys and mouse buttons.
- Aligned allocation, statistics, and an STL-compatible allocator. Event queue storage and ECS component/sparse arrays use `Allocator<T>`. Statistics include allocations made through `MemoryManager` and `Allocator<T>`; they do not count arbitrary standard-library or third-party allocations.
- Generational entity handles, dense component storage, entity destruction, and mutable or read-only typed iteration over one or multiple component types.
- GLM-backed vector, matrix, and quaternion aliases; scene-created `Transform` components; perspective and orthographic camera projections.
- SDL-managed OpenGL 3.3 core context setup and generated GLAD loader.
- Scene parent-child relationships stored as an internal ECS component. Reparenting rejects invalid entities and cycles, and world matrices compose each entity's local Transform from root to leaf.
- Detaching keeps local Transform values and makes the entity a root. Destroying an entity removes only it; direct children are promoted to roots with their local transforms unchanged, and grandchildren remain attached to those children.
- Scene clear/reset invalidates handles for all Scene-created entities. Version 1 scene files save and load entity hierarchy and local Transform values; malformed records and parent cycles are rejected before the current scene is cleared.
- AssetCatalog scans regular files below a root without following symlinks, returns sorted relative paths and basic extension-based types/sizes, rejects path traversal, and keeps the prior catalog intact if a scan fails.
- `MofaiUI` owns ImGui context and SDL3/OpenGL3 backend lifecycle while borrowing Window and Graphics context ownership. It receives native SDL events through an opaque Window callback, exposes capture state, and renders without swapping the application's buffers.
- `MofaiEditor` is a separate consumer of UI and public engine interfaces, with dedicated Viewport, Scene Hierarchy, Properties, Content Browser, Console, and Project Settings panels. The Sandbox demonstrates the dockable panels over the existing scene renderer.
- Renderer shader compilation, indexed mesh upload with vertex color and UV coordinates, depth testing, texture sampling, camera/model matrix uniforms, and buffer swapping.
- Sandbox starts with an empty scene and exits through its named `Exit` action or the window close event.
- GraphicsDevice owns persistent indexed mesh buffers, shader programs, and OpenGL textures. Renderer loads GLSL and image files, parses a small `.artmat` material format, retains material dependencies, rejects destroying referenced shader/texture handles, and releases file-material dependencies when the material is destroyed. Device shutdown releases remaining GPU objects before the context is destroyed.
- Catch2/CTest coverage for Core event queue, timing, and allocation; ECS generation, lifecycle, component iteration; Math vector, transform, and camera behavior; and a separate OpenGL resource smoke test. GitHub Actions builds and runs these tests with Xvfb and Mesa software rendering.
- `.gitmodules` retains the canonical `Engine/External/ImGui` submodule and no longer registers a duplicate lowercase `imgui` path.
- Application shutdown hook releases renderer resources before destroying the window.
- README and architecture documentation updated to distinguish implemented foundations from planned systems.
- Runtime reflection with `NObject`, `NType`, `NClass`, `NProperty`, `NFunction`, `NRegistry`, reflection macros, inheritance lookup, and safe property/function access.
- `MofaiHeaderTool` as an independent executable that invokes Clang for syntax/AST validation and emits generated reflection output separately from handwritten sources.
- `BuildSystem` and `ScriptEngine` for CMake builds, captured compiler output, accurate success/failure reporting, and GCC/MSVC diagnostic parsing.
- A dockable code-editor panel with file tabs, duplicate-path activation, disk loading/saving, unsaved indicators, discard handling, and Content Browser opening.
- Reflection tests for registry lookup, inheritance, ordinary C++ members, property access, and function invocation.

## Commit Checkpoints

- `fd8669d` — SDL window and application event loop.
- `653a214` through `c919262` — input state, engine key/button codes, frame transitions, Sandbox flow, timing, focus-loss recovery, wheel input, and text input.
- `0a8c847` — tracked aligned allocator; `491e406` — build and feature guide.
- `be80d10` and `93fbb6c` — generational ECS registry and multi-component iteration.
- `9532949` — GLM Math aliases; `212ff1f` — Scene transforms.
- `70adf59` and `0b2a86a` — camera projections and view-matrix correction.
- `75688ce` — named input action mappings.
- `34b600e` — tracked allocator integration for ECS storage.
- `8c17160` — read-only multi-component ECS iteration.
- `beb9742` — visible SDL triangle rendering in the Sandbox.
- `0616fac` — initial OpenGL 3.3 core indexed-mesh rendering.
- `6b0dcd6` — explicit GraphicsDevice resource ownership and Core/ECS/Math tests.
- `b854904` — persistent textures, file-backed shaders/materials, textured Sandbox assets, and headless-capable OpenGL smoke-test configuration.
- `d03da45` — parent-child queries, cycle-safe reparenting, world-transform composition, defined detach/destroy semantics, and Scene tests.
- `4a581d1` — deterministic entity enumeration, clear/reset, versioned Transform/hierarchy file persistence, and load validation tests.
- `edd5190` — read-only AssetCatalog indexing and scan/path safety tests.
- `27fedf6` — ImGui docking UI target, native event/frame integration, separate Editor target, six panels, Sandbox wiring, and OpenGL UI smoke coverage.
- `NObject`, `NType`, `NClass`, `NProperty`, `NFunction`, `NRegistry` reflection macros, inheritance lookup, and safe property/function access.
- `MofaiHeaderTool` executable for syntax/AST validation and reflection output.
- `BuildSystem` and `ScriptEngine` for CMake builds, compiler output capture, and diagnostic parsing.
- Dockable code-editor panel with file tabs, disk loading/saving, and Content Browser opening.
- Reflection tests for registry lookup, inheritance, C++ members, property access, and function invocation.

## Remaining Work

- Dedicated Renderer viewport targets, persistent project settings, and richer log capture for the Editor Console.
- Persistent asset IDs, import metadata, and a generic resource cache/manager.
- Serialization for arbitrary ECS components and higher-level scene lifecycle.
- Render graph and broader backend abstraction only if a second graphics API is needed.
- ECS scheduling and broader query/view support.
- Audio, physics, animation, and scripting implementations; iterate on Editor workflows from user-provided instructions.
- Focused tests for input and renderer edge cases; interactive Sandbox verification.

## Build Notes

Configure and build with:

```sh
cmake -S . -B build
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

On the current Linux build, SDL3 was configured with X11 screensaver and X11 testing support disabled because their development packages are unavailable. SDL also reported missing ALSA and Wayland decoration development packages; the build completed with those optional capabilities unavailable. The graphics smoke test passed using SDL's offscreen OpenGL driver. Local execution skips the test only if no usable display is available; CI runs it under Xvfb with the display marked as required. Configure the project with CMake and build normally on systems where the default compiler cache is writable.

## Reflection, Scripting, and Code Editor Checkpoint — 2026-12-17

### Summary

- Added runtime reflection with `NObject`, `NType`, `NClass`, `NProperty`, `NFunction`, `NRegistry`, reflection macros, inheritance lookup, and safe property/function access.
- Added `MofaiHeaderTool` as an independent executable that invokes Clang for syntax/AST validation and emits generated reflection output separately from handwritten sources.
- Added `BuildSystem` and `ScriptEngine` for CMake builds, captured compiler output, accurate success/failure reporting, and GCC/MSVC diagnostic parsing.
- Added a dockable code-editor panel with file tabs, duplicate-path activation, disk loading/saving, unsaved indicators, discard handling, and Content Browser opening.
- Added reflection tests for registry lookup, inheritance, ordinary C++ members, property access, and function invocation.

### Files and directories created or modified

- Created `Engine/Mofai/Reflection/*`.
- Created `Engine/Mofai/Editor/CodeEditorPanel.{h,cpp}`.
- Created `Engine/Mofai/Scripting/BuildSystem.{h,cpp}` and `ScriptEngine.{h,cpp}`.
- Created `Tools/MofaiHeaderTool/*`.
- Modified public Engine/Scripting umbrellas, Editor assembly/context, Content Browser, CMake configuration, and test registration.
- Added `Tests/ReflectionTests.cpp`.

### Verification

- Full configure and parallel build succeeds.
- CTest passes both `MofaiTests` and `MofaiGraphicsTests` (2/2).
- The Header Tool was smoke-executed successfully against a C++ header.

### Known limitations

- `MofaiHeaderTool` validates with Clang but does not yet emit complete per-class/property/function registration metadata.
- Runtime reflection descriptors are explicit; generated descriptors are future work.
- The editor is an ImGui multiline text buffer without semantic C++ highlighting, line numbers, or autocomplete.
- Unsaved close currently uses an in-panel discard confirmation rather than a native modal.
- Build diagnostics are parsed but the Editor does not yet select source locations from a diagnostic panel.
- Reflection invocation is currently strongest for no-argument methods; overload and parameter metadata remain future work.

## Remaining Work

## Stage 0 Checkpoint — Baseline Build and Test Run (2026-12-18)

### Summary

- Established a known-good baseline before implementing the Project Management and Asset System plan in `Agents/Stages.md`.
- Configured the workspace with CMake and confirmed the existing build is up to date.
- Ran the full test suite with the offscreen SDL driver and required graphics smoke test.

### Commands and Verification

```sh
cmake -S . -B build
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- CMake configure succeeded. SDL3 reported optional unavailable dependencies (ALSA, JACK, PipeWire, PulseAudio, sndio, fribidi, libthai, gbm, libdecor, dbus, ibus, libusb) and configured with the available dummy/offscreen/X11/Wayland paths.
- `cmake --build build --parallel` completed with no work required (`ninja: no work to do`), confirming the baseline was already built.
- CTest passed 2/2:
  - `MofaiTests` — Passed (30.94 s)
  - `MofaiGraphicsTests` — Passed (10.28 s)

### Files and directories created or modified

- None; Stage 0 is verification-only.
- Recorded this checkpoint in `Docs/Progress/Progress.md`.

### Known limitations

- No code changes were made in Stage 0. Baseline warnings/errors were not recompiled from clean; a clean rebuild will be performed in later stages if source changes require it.
- The optional SDL3 backend dependencies listed above remain unavailable on this system, consistent with the existing build notes.

## Stage 1 Checkpoint — Asset Identity and Persistent Database (2026-12-18)

### Summary

- Moved `AssetType` into a shared public `Assets/Asset.h` header (with string parsing/formatting helpers); `AssetCatalog` now consumes it and existing behavior/tests remain unchanged.
- Added `AssetId` as a 128-bit UUID with generation, strict parsing, canonical formatting, validity checks, ordering, and hash support.
- Added FNV-1a 64-bit content hashing (`ContentHasher`, `HashBytes`, `HashFile`, hash format/parse helpers) for move detection. Documented as non-cryptographic.
- Added `AssetRecord` metadata model: ID, relative path, type, size, content hash, last-write marker, dependency GUIDs.
- Added relative-path validation/normalization rejecting empty paths, absolute/rooted paths, `..` traversal, and line-breaking characters.
- Added `AssetDatabase` persistent `.artdb` format (`mofai_assets 1`):
  - `asset <guid> <type> <size> <hash> <last-write-marker> <path>`
  - `dep <guid> <dependency-guid>`
  - Deterministic save ordering by relative path, strict load validation, duplicate ID/path/edge rejection, dependency validation, add/set dependency APIs.
  - Atomic save through `<file>.tmp` with existing file copied to `<file>.bak` before replacement.
  - Failed loads preserve previous in-memory state; missing files and unsupported versions are rejected without backup; malformed/corrupt files are copied to a unique `<file>.corrupt[.N]` backup and reported for rebuild.
- Fixed pre-existing reflection test isolation flakiness: manual reflection tests no longer call `NRegistry::ClearForTests()`, which could wipe generated reflection registrations when Catch2 ran tests in a different order.

### Files and directories created or modified

- Created `Engine/Mofai/Assets/Asset.h`, `Asset.cpp`.
- Created `Engine/Mofai/Assets/AssetHash.h`, `AssetHash.cpp`.
- Created `Engine/Mofai/Assets/AssetDatabase.h`, `AssetDatabase.cpp`.
- Modified `Engine/Mofai/Assets/AssetCatalog.h` (removed local `AssetType`, includes `Asset.h`).
- Modified `Engine/Mofai/Assets/Assets.h` umbrella to expose the new headers.
- Modified `Engine/CMakeLists.txt` to compile the new Asset sources.
- Created `Tests/AssetDatabaseTests.cpp`; registered it in `Tests/CMakeLists.txt`.
- Modified `Tests/ReflectionTests.cpp` to keep global reflection registry entries test-order independent.

### Verification

```sh
cmake -S . -B build
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Configure and parallel build succeeded.
- New tests cover GUID generation/parse/uniqueness, FNV-1a vectors/file hashing, `.artdb` save/load round-trips with paths containing spaces and dependencies, `.bak` recovery copies, empty databases, invalid record/dependency mutations, missing/unsupported/malformed database handling, corrupt backup creation and unique backup naming, and preservation of previous state on failed loads.
- CTest passed 2/2 (`MofaiTests`, `MofaiGraphicsTests`).

### Known limitations

- Asset records are not yet populated by scanning or importing; `AssetRegistry` and `AssetImporter` arrive in Stage 2.
- The `.artdb` `asset` line includes the persisted last-write marker between content hash and path so later rescans can reuse stored hashes; this extends the minimal example in `Process.md`.
- Corrupt-file backup is a copy; the original corrupt file remains in place until a rebuild scan saves over it.
- Path comparison is lexical/case-sensitive in v1; case-insensitive Windows matching remains future work.

## Stage 2 Checkpoint — Asset Registry, Importers, and Safe File Operations (2026-12-18)

### Summary

- Kept `AssetCatalog` as the raw file scanner and added configurable ignore rules:
  - Default ignored directory names (case-insensitive): `.mofai`, `.git`, `.svn`, `.hg`, `build`, `bin`, `obj`.
  - Hidden entries (names starting with `.`) ignored by default; both defaults can be overridden with `AssetIgnoreRules`.
  - Symlinks skipped; results normalized and deterministically sorted.
  - Shared `ClassifyAssetType` extension classification with common scene/shader/material/texture/model/audio/font/script extensions.
- Added `AssetRegistry` as a live project-scoped index over `AssetCatalog`, `AssetDatabase`, and `AssetImporter`:
  - `Initialize` (empty database) and `Load` (load existing or start empty when missing, preserve prior state on malformed/unsupported database).
  - `Scan` reconciles files with stored records transactionally:
    - Existing paths keep their GUID; stored content hashes are reused when size and last-write marker are unchanged.
    - External moves are recovered only for an unambiguous one-to-one match on `(size, content hash)`; ambiguous or content-changed moves get new GUIDs.
    - Deleted files drop out of the database; new files receive fresh GUIDs in deterministic order.
    - Imports all assets, stores material dependency paths as GUID edges, reports missing dependencies and self-reference warnings.
    - On any catalog/import/hash/database failure, the previous records, warnings, and dirty flag stay untouched.
  - `Save` persists the database and clears the dirty flag on success.
  - `GetDependents` provides reverse dependency lookups.
- Added `AssetImporter`:
  - Extracts `.artmat` `vertex`, `fragment`, and optional `texture` references, resolving them relative to the material file and rejecting traversal/absolute paths.
  - Validates required vertex/fragment keys, duplicate keys, unknown keys, malformed `tint` values, empty values, and IO failures.
  - Other asset types currently produce no extracted dependencies.
- Added safe `MoveAsset` / `RenameAsset`:
  - Rejects traversal, absolute paths, multi-component rename names, database path collisions, and existing target files without overwriting.
  - Preserves GUID and dependency edges, updates path/type/write marker, creates destination directories, warns about dependents and cross-directory material moves, and saves the updated database.
  - Rolls the filesystem move back if updating/saving the database fails.

### Files and directories created or modified

- Created `Engine/Mofai/Assets/AssetImporter.h`, `AssetImporter.cpp`.
- Created `Engine/Mofai/Assets/AssetRegistry.h`, `AssetRegistry.cpp`.
- Modified `Engine/Mofai/Assets/Asset.h`, `Asset.cpp` (shared type classification).
- Modified `Engine/Mofai/Assets/AssetCatalog.h`, `AssetCatalog.cpp` (ignore rules, APIs).
- Modified `Engine/Mofai/Assets/Assets.h` umbrella to expose importer and registry.
- Modified `Engine/CMakeLists.txt` to compile the new Asset sources.
- Created `Tests/AssetRegistryTests.cpp`; registered it in `Tests/CMakeLists.txt`.

### Verification

```sh
cmake -S . -B build
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Configure and parallel build succeeded.
- New tests cover empty-root scans, deterministic ordering, ignore rules, stable GUIDs, hash reuse across rescans, deletion, unique external move recovery, ambiguous move rejection, material dependency extraction/errors, GUID dependency edges, reverse lookups, missing-dependency warnings, safe rename/move validation, rollback on save failure, and transactional failed rescans.
- CTest passed 2/2 (`MofaiTests`, `MofaiGraphicsTests`).

### Known limitations

- Dependency extraction is implemented for `.artmat` materials only; scene/model/audio metadata importers remain minimal.
- Cross-directory material moves do not rewrite `.artmat` relative paths; a warning is emitted and the next scan revalidates dependencies.
- `.artmat` parsing rejects unknown keys, matching the current Renderer material format; additions such as normal maps will need importer updates.
- Path comparison remains lexical/case-sensitive in v1.

## Stage 3 Checkpoint — `.mofai` Project File and Settings (2026-12-18)

### Summary

- Added the engine-level `Project` system under `Engine/Mofai/Project/`, independent of Editor, UI, ImGui, and OpenGL, with the dependency direction `Project -> Assets`.
- Added `ProjectSettings`: project UUID (`AssetId`), display name, version, startup scene, and asset database relative path.
- Added `ProjectFile` with versioned line-oriented `.mofai` I/O (`mofai_project 1`):
  - Persists `id`, `name`, `version`, `root = .`, `asset_database`, and `startup_scene`.
  - Resolves the project root from the containing folder at load time, so moved project folders remain valid.
  - Validates project names (non-empty ASCII letters/digits/spaces/`_`/`-`), versions, UUID validity, and relative in-root paths for `asset_database` and `startup_scene`.
  - Rejects unknown keys, malformed or blank lines, missing keys, duplicate keys, invalid `root`, unsupported versions, wrong file extensions, and invalid path escapes with clear errors.
  - Saves atomically via `<file>.tmp` with a `<file>.bak` copy of the previous `.mofai` file.
  - Failed loads leave the caller's previous `ProjectFileData` unchanged.
- Added `ProjectFile::DeriveProjectFileName` (spaces replaced with `-`, `.mofai` suffix) and `ValidateNewProjectLocation` (existing empty directory only).
- Added `Project.h` umbrella exposing `ProjectSettings.h` and `ProjectFile.h`.

### Files and directories created or modified

- Created `Engine/Mofai/Project/ProjectSettings.h`.
- Created `Engine/Mofai/Project/ProjectFile.h`, `ProjectFile.cpp`.
- Created `Engine/Mofai/Project/Project.h` umbrella.
- Created `Tests/ProjectFileTests.cpp`; registered it in `Tests/CMakeLists.txt`.
- Modified `Engine/CMakeLists.txt` to compile `ProjectFile.cpp`.

### Verification

```sh
cmake -S . -B build
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Configure and parallel build succeeded.
- Added 5 test cases (148 assertions) covering round-trip read/write, `.bak` backups, moved project folders, name/version/filename validation, location validation, malformed/unknown/duplicate/missing keys, unsupported versions, invalid IDs, absolute/traversal paths, and save-time validation without replacing existing files.
- CTest passed 2/2 (`MofaiTests`, `MofaiGraphicsTests`).

### Known limitations

- `Project` and `ProjectManager` lifecycle (create/open/import, active project, registry integration) arrive in Stage 4.
- `Mofai.h` does not yet export the `Project` umbrella; that wiring is part of Stage 4.
- Project IDs are validated UUIDs generated by callers at creation time; no creation helper exists until Stage 4.

## Stage 4 Checkpoint — `Project` and `ProjectManager` Lifecycle (2026-12-19)

### Summary

- Expanded `Project` (`Project.h/.cpp`) into the active project model:
  - Holds `ProjectSettings`, canonical `.mofai` path, resolved root, owned `AssetRegistry`, and project-level warnings.
  - Exposes database path, mutable/const registry access, `IsValid`, and combined project/registry warnings.
- Added `ProjectManager` (`ProjectManager.h/.cpp`) for headless project lifecycle:
  - **CreateProject**: validates name and empty existing directory, creates `assets/`, `scenes/`, `scripts/`, `.mofai/`, writes the derived `.mofai`, initializes the registry, scans, saves the database, and makes the project active. Rolls back newly created files/directories on failure and preserves any prior active project.
  - **OpenProject**: validates the `.mofai`, resolves the root from its folder, loads the database, rescans, saves only when dirty, and makes the project active. Failed opens preserve the previous active project.
  - **Corrupt database recovery**: detects corrupt databases through the new typed load status, backs them up via `.corrupt`, rebuilds from a scan, saves a fresh database, and exposes a warning that asset GUIDs may change. Unsupported database versions still fail without overwriting the file.
  - **ImportFolder**: opens an existing `.mofai` when one is present (and rejects ambiguous multiple `.mofai` files); otherwise derives a validated name from the folder when needed, creates only the `.mofai` and `.mofai/`, scans existing files read-only into the database, preserves all user files byte-for-byte, and makes the project active.
- Added typed load-status reporting to `AssetDatabase` (`AssetDatabaseLoadStatus`) and `AssetRegistry` (`AssetRegistryLoadStatus`) while keeping existing call sites compatible.
- Extended `AssetIgnoreRules` with `IgnoredFileExtensions` defaulting to `.mofai` so project metadata files are not indexed as assets.
- Updated `Mofai.h` to export the `Project` umbrella.

### Files and directories created or modified

- Created `Engine/Mofai/Project/Project.cpp`.
- Created `Engine/Mofai/Project/ProjectManager.h`, `ProjectManager.cpp`.
- Expanded `Engine/Mofai/Project/Project.h` with the active project model and umbrella exports.
- Modified `Engine/Mofai/Assets/AssetDatabase.h`, `AssetDatabase.cpp` (load status).
- Modified `Engine/Mofai/Assets/AssetRegistry.h`, `AssetRegistry.cpp` (load status).
- Modified `Engine/Mofai/Assets/AssetCatalog.h`, `AssetCatalog.cpp` (ignored file extensions).
- Modified `Engine/Mofai/Mofai.h` (Project export).
- Modified `Engine/CMakeLists.txt` to compile `Project.cpp` and `ProjectManager.cpp`.
- Created `Tests/ProjectManagerTests.cpp`; registered it in `Tests/CMakeLists.txt`.
- Updated `Tests/AssetRegistryTests.cpp` to cover `.mofai` extension ignoring.

### Verification

```sh
cmake -S . -B build
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Configure and parallel build succeeded.
- Added 7 `ProjectManager` test cases (153 assertions) covering create structure/`.mofai` content/database/active state, open with assets and moved folders, import preserving existing files and byte contents with only `.mofai`/`.mofai` added, existing `.mofai` opening during import, derived import names, corrupt database recovery with GUID warning, unsupported database rejection, and invalid/non-empty path rejection while preserving the active project.
- Full CTest passed 2/2 (`MofaiTests`, `MofaiGraphicsTests`).

### Known limitations

- Corrupt database rebuild assigns fresh GUIDs for all recovered assets; external references to old GUIDs are not preserved.
- Multiple `.mofai` files in one folder are rejected as ambiguous rather than selecting one.
- Import uses the default `.mofai/assets.artdb` location and `0.1.0` version; templates and custom settings UI arrive in later stages.
- Editor/UI integration and Project Hub remain Stage 5 and Stage 6 work.

## Stage 5 Checkpoint — Editor Integration (2026-12-19)

### Summary

- Replaced the Editor's raw `AssetCatalog`/`ProjectRoot` panel contract with `Project*` and `AssetRegistry*` in `PanelContext`.
- `Editor` now owns a `ProjectManager` and a transient `AssetRegistry` compatibility mode:
  - Added `CreateProject`, `OpenProject`, `ImportFolder`, `CloseProject`, and active project/registry/root accessors.
  - Preserved `SetProjectRoot` as an in-memory, no-`.mofai`, no-`.mofai` transient root mode for tests and tools.
  - Console logging now records project creation/open/import events and project/registry warnings, including missing dependencies.
- Updated panels:
  - **ProjectSettingsPanel**: shows real project name, version, ID, `.mofai` path, root, startup scene, database path/state/file presence, indexed asset count, rescan with save-when-dirty, and project/registry warnings. Removed the "not persisted" placeholder.
  - **AssetsBrowserPanel**: lists registry records with paths, GUIDs, type/size tooltips, double-click source opening, and safe rename/move actions for saved projects; re-keys open code documents and logs warnings after moves.
  - **AssetTreePanel**: shows registry-backed assets grouped by directory with GUIDs and filter support.
  - **ConsolePanel**: continues to surface warnings through the existing console message flow.
- Updated **CodeEditorPanel**:
  - `HandlePathMoved` re-keys open documents after asset rename/move while preserving unsaved edits.
  - `RefreshExternalChanges` detects externally rewritten, removed, or replaced open files and shows an external-change warning with a "Reload from disk" action.
  - `ReloadDocument` refreshes text and clears the warning.
- Added the Scripting build guard: `ScriptEngine::BuildCurrentProject` now fails clearly when the active project root has no `CMakeLists.txt` instead of walking up and building the Mofai workspace.
- Added `ProjectManager.h` to the `Project.h` umbrella so Editor consumes the Project system through its umbrella header.

### Files and directories created or modified

- Modified `Engine/Mofai/Editor/EditorPanel.h`, `Editor.h`, `Editor.cpp`.
- Modified `Engine/Mofai/Editor/ProjectSettingsPanel.cpp`.
- Modified `Engine/Mofai/Editor/AssetsBrowserPanel.h`, `AssetsBrowserPanel.cpp`.
- Modified `Engine/Mofai/Editor/AssetTreePanel.cpp`.
- Modified `Engine/Mofai/Editor/CodeEditorPanel.h`, `CodeEditorPanel.cpp`.
- Modified `Engine/Mofai/Project/Project.h` (umbrella now exports `ProjectManager`).
- Modified `Engine/Mofai/Scripting/ScriptEngine.cpp` (build guard).
- Created `Tests/EditorTests.cpp`; registered `MofaiEditorTests` in `Tests/CMakeLists.txt`.
- Updated `Tests/GraphicsTests.cpp` to use the Editor project creation flow while keeping render and code-editor smoke coverage.

### Verification

```sh
cmake -S . -B build
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Configure and parallel build succeeded.
- Added 4 Editor-level test cases (72 assertions) covering transient root mode, create/open/import and dependency warning logging, code-editor document re-keying/external rewrite warnings/reload, and the Scripting build guard.
- Full CTest passed 3/3 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`).

### Known limitations

- External file changes are detected on refresh/frame checks rather than through a background file watcher.
- Panel rename/move actions are disabled in transient project-root mode to avoid writing `.mofai` metadata without a project.
- Project Hub UI, native file/folder dialogs, Project menu, and Sandbox `.mofai` CLI startup remain Stage 6 work.
- Editor panels still use ImGui rendering; headless tests cover Editor/Project/CodeEditor logic without constructing an ImGui frame.

## Stage 6 Checkpoint — Project Hub, Project Menu, Sandbox/CLI (2026-12-19)

### Summary

- Added `ProjectHub` (`ProjectHub.h/.cpp`) to `MofaiEditor`:
  - Tabbed Create / Open / Import window with inline validation and error messages.
  - Create tab fields for Project Name and Location, derived `.mofai` filename preview, and native folder Browse.
  - Open tab with `.mofai` file Browse and text field.
  - Import tab with folder Browse, optional project name, and text fields.
  - Native SDL3 open-file/folder dialogs via `SDL_ShowOpenFileDialog`/`SDL_ShowOpenFolderDialog` with `.mofai` filter, disabled when no native window handle is available (including offscreen/dummy video drivers), falling back to manual path entry.
  - Dialog callbacks write results under a mutex and never touch ImGui; completed results are polled and applied on the main thread.
  - Headless-testable `SubmitCreate`/`SubmitOpen`/`SubmitImport` entry points.
- Updated `Editor`:
  - Owns `ProjectHub`, exposes visibility/native window handle/project hub accessors.
  - Added Project menu with New Project, Open Project, Import Folder, Project Hub toggle, and Close Project.
  - Renders the hub through the Editor frame flow, including when a project fails to open at startup.
- Updated `Sandbox`:
  - `Main.cpp` accepts an optional first argument `.mofai` path and passes it to `SandboxApplication`.
  - Removed hardcoded `Sandbox/assets` as the Editor project root; demo cube resources still load separately from `MF_SANDBOX_ASSET_DIR`.
  - With a valid `.mofai` argument the project opens and the hub is hidden; with no argument the Project Hub is shown over the working cube scene; failed opens log an error and show the hub prefilled with the failed path.
- Documented project usage and command-line `.mofai` launching/OS association caveat in `README.md` (CLI invocation only, no installer or registry changes).
- Added `ProjectHub.cpp` to `Engine/CMakeLists.txt` (`MofaiEditor`).

### Files and directories created or modified

- Created `Engine/Mofai/Editor/ProjectHub.h`, `ProjectHub.cpp`.
- Modified `Engine/Mofai/Editor/Editor.h`, `Editor.cpp`.
- Modified `Sandbox/src/Main.cpp`, `SandboxApplication.cpp`.
- Modified `Engine/CMakeLists.txt`.
- Modified `Tests/EditorTests.cpp` (added ProjectHub create/open/import and inline error test).
- Modified `Tests/GraphicsTests.cpp` (exercises ProjectHub rendering in the offscreen frame and project startup flow).
- Modified `README.md` (project hub and `.mofai` CLI/association notes).

### Verification

```sh
cmake -S . -B build
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Configure and parallel build succeeded.
- Editor tests passed 5 cases (110 assertions), including ProjectHub create/open/import submission, spaces-to-`-` `.mofai` naming, invalid name/location inline errors, existing `.mofai` open, import preserving existing files and bytes, and failed operations preserving the active project.
- Full CTest passed 3/3 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`).
- CLI smoke: `SDL_VIDEODRIVER=offscreen ./build/bin/Sandbox /tmp/mofai_smoke_project/Smoke.mofai` started the application, opened the project, and wrote `.mofai/assets.artdb` containing the indexed `assets/smoke.txt` record. Interactive manual dialog clicking was not available in this headless environment.

### Known limitations

- Native SDL3 dialogs are unavailable under offscreen/dummy video drivers; the hub falls back to text fields.
- OS double-click `.mofai` association requires the user to configure an association that invokes `Sandbox` with the `.mofai` path; no installer or registry changes are performed.
- Project Hub fields are simple single-line text fields (no recent-project list or templates yet).
- User-project building with no `CMakeLists.txt` still fails with the Stage 5 guard rather than generating one.


## Stage 7 Checkpoint — Documentation and Final Verification (2026-12-19)

### Summary

- Synchronized `Docs/Architecture/Architecture.md` with the implemented system:
  - Added the `Project` subsystem (settings, `.mofai` file, `Project`, `ProjectManager`, rollback/active-project preservation, corrupt-database recovery).
  - Replaced the stale Assets description with the implemented identity (`AssetId` UUID), metadata, content hashing, `AssetImporter`, versioned/atomic `AssetDatabase` with `.bak`/`.corrupt` handling, transactional `AssetRegistry` scanning, ignore rules, dependency warnings, and GUID-preserving rename/move behavior.
  - Documented dependency direction `Editor -> Project -> Assets -> std::filesystem/Core` and the rule that Assets/Project must not depend on Editor, UI, ImGui, or OpenGL.
  - Updated Scripting/Editor/Sandbox status, repository/build layout notes, and the development-status section with implemented systems and known limitations.
  - Documented the `.artmat` caveat: moving/renaming a dependency preserves GUID/dependency edges and reports affected dependents, but does not rewrite relative paths inside `.artmat` or source files.
- Updated `README.md`:
  - Added Create/Open/Import project workflow, `.mofai` settings and `.mofai/assets.artdb` persistence details, Project Hub/Project menu usage, and the `.artmat` dependency path caveat.
  - Added asset identity/database/registry/importer, Project system, Project Hub, Code Editor re-keying/external-change warnings, and Scripting build-guard bullets.
  - Replaced stale “AssetCatalog only / project settings not persisted” text with current implemented behavior and current limitations.
- Architectural review:
  - Verified Assets and Project contain no Editor/UI/ImGui/OpenGL/SDL includes (`grep` check returned no matches).
  - Confirmed no new third-party libraries were added during Stages 0–7.
  - Confirmed no out-of-scope systems (Physics/Audio/Animation runtime, Resource System, asset references in scenes, background watcher, installer/registry file associations) were implemented.

### Files created or modified

- Modified `Docs/Architecture/Architecture.md`.
- Modified `README.md`.
- Modified `Docs/Progress/Progress.md` (this checkpoint).

### Verification

```sh
rm -rf build
cmake -S . -B build
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Clean configure and full parallel build succeeded with no build errors or compiler warnings reported.
- Full CTest passed 3/3:
  - `MofaiTests` — Passed (22.48 s).
  - `MofaiEditorTests` — Passed (0.01 s; 5 cases / 110 assertions).
  - `MofaiGraphicsTests` — Passed (9.56 s; offscreen graphics/UI smoke).
- `git diff --check` clean.

### Final known limitations

- Renaming or moving a dependency asset (such as a shader or texture referenced by a `.artmat`) preserves its GUID and reports dependent assets as warnings, but does not rewrite `.artmat`/source files; relative paths can remain broken until edited manually.
- External file rewrite detection in `CodeEditorPanel` is refresh/frame-based rather than a background file watcher.
- Building a user project requires `CMakeLists.txt` at the project root; Mofai does not generate build configuration and does not walk up to build an enclosing workspace.
- Native SDL3 file/folder dialogs require a real windowed video driver; offscreen/dummy/headless modes fall back to text fields.
- No recent-project list, project templates, simultaneous multi-project editing, or OS file-association installer/registry changes are provided. `.mofai` CLI launching requires the path as the Sandbox's first argument or an existing user-configured association.
- Runtime resource loading/caching, asset references in scenes, arbitrary ECS component serialization, RenderGraph/render hardware abstraction, Audio, Physics, Animation, and broader scripting bindings remain future work.

## Editor Layout and Workspace Lifecycle Redesign (2026-12-20)

### Summary

- Redesigned the default Mofai Editor dock layout to match the Unreal-inspired reference while retaining the existing warm charcoal/copper-orange/ivory theme:
  - Centre: Viewport occupying the majority of the workspace, with the Game Panel docking as a tab beside it once created.
  - Right column: Hierarchy over Properties in an even vertical split.
  - Bottom centre: Console and Content Browser tabs, with Console selected by default; Content Browser remains part of the default workspace with its existing functionality.
  - Removed the left column and kept Asset Tree hidden by default while leaving it registered and toggleable from the Panels menu.
  - Added a layout-schema `.version` marker beside `EditorLayout.ini` so persisted layouts from the previous schema are discarded once and the new default layout is built.
- Made the C++ Editor on demand:
  - `Editor` now owns `CodeEditorPanel` through `std::unique_ptr`; `GetCodeEditorPanel()` returns null until needed.
  - Added `Editor::GetOrCreateCodeEditorPanel`, `OpenSourceFile`, `OpenSourceAtLocation`, and `PollEditorPanelLifecycle`.
  - `PanelContext` now carries `Editor* Owner` instead of a raw code-editor pointer; Content Browser double-click opens supported `.cpp`/`.h` (and existing supported source extensions) on demand and Console diagnostic jumps open at the requested location.
  - One editor instance is reused across files and destroyed once closed with no open documents; open document windows are re-docked after Reset Layout. Syntax highlighting, line numbers, editing, save/reload, external-change warnings, and rename/move re-keying remain intact.
- Made the Game Panel lifecycle lazy:
  - `Editor` owns `GamePanel` through `std::unique_ptr`; no instance exists at startup or before Build.
  - `TriggerProjectBuild` creates and shows the Game Panel once (reusing it on repeated builds) and the panel docks beside the Viewport.
  - Sandbox releases the Game render target when the reported panel size becomes zero (panel closed/hidden), alongside existing shutdown cleanup.
- Made the Project Hub the first interface with lazy lifetime:
  - `Editor` owns `ProjectHub` through `std::unique_ptr`; `GetProjectHub()` is nullable and `ShowProjectHub(true)` / `GetOrCreateProjectHub` create it on demand.
  - While the hub is visible, only the Project Hub renders: workspace dock layout and panel measuring are skipped and render target sizes are zero, so no render targets are created behind it.
  - Successful Create/Open/Import mark the hub for deferred destruction after rendering (`PollProjectHubLifecycle`), avoiding destroying it inside its own callback; failed or cancelled operations keep the hub alive with inline state.
  - Project menu replaces the old Project Hub visibility toggle with **Switch Project...**, which recreates/shows the hub; New Project/Open Project/Import Folder open their respective hub tabs.
  - Sandbox startup unchanged in workflow: valid `.mofai` CLI argument opens directly, no argument shows only the Project Hub, failed open prefills the hub and keeps it alive.
- Added tests:
  - Default visibility of every panel, Asset Tree/Browser toggles, and unknown-panel handling.
  - C++ Editor lazy creation, reuse across files, release after closing with no documents, diagnostic goto, and Panels-menu creation/release.
  - Game Panel absent before Build, creation on Build, reuse across repeated Build calls, visibility toggles, and scope release.
  - Project Hub creation, deferred destruction after successful Create/Open/Import, failed operations retaining the hub, hiding retaining the instance, and recreation after destruction.
  - Layout schema migration discarding stale layout files once while preserving later user layouts.
  - Offscreen graphics layout test asserting Viewport centre position, right-side Hierarchy/Properties split, bottom-centre Console/Content Browser tabs with Console selected, absence of Asset Tree/C++ Editor/Game at startup, Game docking beside Viewport after Build, hub-only rendering with zero viewport size, and workspace restoration after successful hub submission.
- Updated `README.md` and `Docs/Architecture/Architecture.md` for the new default layout, versioned layout migration, on-demand panel ownership/lifecycles, and Project Hub first-launch flow.

### Files modified

- `Engine/Mofai/Editor/Editor.h`, `Editor.cpp`
- `Engine/Mofai/Editor/EditorPanel.h`
- `Engine/Mofai/Editor/CodeEditorPanel.h`, `CodeEditorPanel.cpp`
- `Engine/Mofai/Editor/AssetsBrowserPanel.cpp`
- `Engine/Mofai/Editor/ConsolePanel.cpp`
- `Sandbox/src/SandboxApplication.cpp`
- `Tests/EditorTests.cpp`, `Tests/GraphicsTests.cpp`
- `README.md`, `Docs/Architecture/Architecture.md`, `Docs/Progress/Progress.md`
- Planning document kept locally at `Agents/Stages.md` (the `Agents/` folder is git-ignored).

### Verification

```sh
cmake --build build --clean-first -j
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Clean rebuild succeeded with no compiler warnings.
- Full CTest passed 3/3 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`).
- `MofaiEditorTests`: 36 test cases / 702 assertions passed.
- `MofaiGraphicsTests`: 13 test cases / 854 assertions passed under offscreen OpenGL.
- New graphics layout test verifies the reference arrangement, default tab selection, lazy panel absence, Game docking, and Hub/workspace transition.

### Known limitations

- The layout version migration deliberately discards customized layouts written before this schema change once; later user layouts are preserved.
- The C++ Editor placeholder window remains until closed by the user when no documents are open; closing it releases the panel instance.
- Build is still required to create the Game Panel, so the Game tab is not available before the first Build invocation.

## Native runtime v0.1 (2026-12-20)

### Delivered

- Added typed runtime resource caching and ownership using the existing asset
  registry, with OBJ/glTF import through Assimp, texture and material loading,
  and WAV decoding.
- Extended scene persistence with names, versioned component records and
  asset references. Existing version 1 scenes remain loadable.
- Integrated Bullet rigid bodies, fixed steps, collision filtering and
  contact transitions, OpenAL Soft sources/listeners and shared buffers, and
  skeletal sampling and CPU skinning.
- Added `MofaiRuntime` and native game lifecycle hooks. It uses the existing
  renderer and optional engine UI without linking the Editor.
- Added the standalone-capable Orbit Demo in `Games/OrbitDemo`, including
  scene, assets, native game code and a finite verification mode.
- Added runtime tests for resource ownership, imported animation, scene
  round trips, physics synchronization and audio lifecycle.

### Decisions and limitations

- GPU resources remain owned by the existing OpenGL renderer. Static meshes
  and materials are shared, and skinned meshes use per-instance vertex data.
- Assimp import is limited to OBJ and glTF/GLB in this build. Audio clips
  use WAV PCM decoding. Audio device availability depends on the host.
- The runtime uses one primary camera and CPU skinning. Advanced animation
  graphs, networking, terrain, particles, navigation, RenderGraph, additional
  graphics backends, profiling and full scripting bindings remain deferred.

### Verification

- Full RelWithDebInfo workspace configuration and build succeeded.
- CTest passed all four suites with offscreen OpenGL and the OpenAL null
  backend, including the existing graphics tests and new runtime tests.
- `OrbitDemo --verify` ran with offscreen OpenGL and null audio and confirmed
  player motion, collision and animation. Physical audio output and a visible
  desktop window were not verified in this environment.
- The standalone Orbit Demo configuration, build and offscreen verification
  passed. This uncovered a missing public C++20 target requirement, which is
  now propagated through the Mofai library target.

## Editor Play Mode (2026-12-21)

- Extracted shared scene simulation and GPU binding ownership into
  `SceneRuntime`, used by standalone games and the Editor.
- Added Play, Pause, Resume and Stop controls. Play uses an in-memory scene
  snapshot, and Stop restores the edit scene and selection.
- Added startup-scene loading, scene opening from the Content Browser and
  Scene → Save Scene. Edit previews use runtime resource bindings without
  stepping simulation.
- Added tests for invalid starts and graphics-backed scene isolation,
  pause/resume and restoration.
- Editor simulation currently runs registered scene components. Native game
  application hooks remain available through standalone execution.
- Verification passed for the full workspace build, all four CTest suites,
  the graphics-backed Play Mode test (26 assertions), and the standalone
  Orbit Demo offscreen verification with null audio.

## Stage 1 — Editor Foundation & Visible UI (2026-12-21)

### Delivered

- Made the Game View reachable on demand from the Panels menu (as well as Play and Build) instead of waiting for a build, and docked it beside the Viewport. Panels reopened from the Panels menu now return to their default dock and focus their tab; the C++ Editor and its open document windows follow the same redock path.
- Wired **Panels → Reset Layout** to `Editor::ResetLayout`, which restores the default workspace panels (Viewport, Hierarchy, Properties, Console, Content Browser) without forcing hidden opt-in or on-demand panels open. Asset Tree and Project Settings remain hidden by default but dock into the right column when toggled.
- Added `EditorSelection.h` display-name, handle, and ancestry helpers shared by Hierarchy and Properties: named entities show their name, unnamed entities use `Entity <index>`, and handles use `index:generation`.
- Improved the Scene Hierarchy with display names, per-entity ImGui IDs, tooltip handles, dead-entity filtering, and a context menu for Focus in Viewport and Delete (clearing selection when the selected entity is deleted).
- Improved the Properties panel to follow `PanelContext::Selection` with an editable entity name and handle, Transform editing with degree-based rotation synchronized against external quaternion changes, per-field reset context menus and Reset Transform, a parent picker excluding self and descendants, world position, Focus in Viewport, and Renderable/Camera component summaries.
- Added headless ImGui panel-render tests and layout tests covering live, cleared, destroyed, and stale selections; selection helpers; ResetLayout; on-demand Game/Asset Tree docking, tab selection, reopen, and reset behavior.

### Affected files

- `Engine/Mofai/Editor/Editor.h`, `Editor.cpp`, `EditorPanel.h`, `EditorDock.h` (new), `EditorSelection.h` (new)
- `Engine/Mofai/Editor/GamePanel.cpp`, `InspectorPanel.h`, `InspectorPanel.cpp`, `SceneHierarchyPanel.cpp`
- `Engine/Mofai/Editor/AssetTreePanel.cpp`, `AssetsBrowserPanel.cpp`, `CodeEditorPanel.cpp`, `ConsolePanel.cpp`, `ProjectSettingsPanel.cpp`, `ViewportPanel.cpp`
- `Tests/EditorTests.cpp`, `Tests/GraphicsTests.cpp`, `Tests/RuntimeTests.cpp`
- `README.md`, `Docs/Architecture/Architecture.md`, `Docs/Progress/Progress.md`

### Verification

```sh
cmake --build build --parallel
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 ctest --test-dir build --output-on-failure
```

- Workspace build succeeded.
- Full CTest passed 4/4 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`).
- `MofaiEditorTests`: 42 test cases / 944 assertions passed.
- `MofaiGraphicsTests`: 15 test cases / 1107 assertions passed; 14 passed and 1 skipped (Editor Play Mode requires the removed OrbitDemo fixture).
- `MofaiRuntimeTests`: 4 test cases / 257 assertions passed; 2 passed and 2 skipped (OrbitDemo fixture).
- Layout test created a project, rendered the editor workspace offscreen, and verified default docking, on-demand Game/Asset Tree visibility and redocking, tab selection, Reset Layout, and Hub-to-workspace transition.
- Offscreen Sandbox launch initialized and started the application; interactive desktop appearance was not visually inspected.

### Known limitations

- OrbitDemo-dependent graphics/runtime tests skip cleanly because `Games/OrbitDemo/Project` is not present in this checkout.
- Interactive appearance and pointer-driven menu clicks were not manually inspected; verification used offscreen OpenGL and headless ImGui panel tests.

## Stage 2 — Scene Authoring & Primitive Objects (2026-12-22)

### Delivered

- Added an Object Creation window with Objects, Lights, Cameras, and UI categories. The latter three are visibly reserved and explain that their object types are not yet available.
- Added Cube/Box, Sphere, Cylinder, Capsule, Plane, and Quad as lazy, triangulated OBJ assets. A shared default lit material and GLSL shaders are created under the project `assets/` directory when needed. Existing files are preserved, registry metadata is refreshed, and the generated resources are loaded through `ResourceManager` before an entity is created.
- Added editor creation paths that attach persistent model/material IDs through `RenderableComponent`, set a ground-aware default transform and name, and select the new entity. Empty entities remain independently available, including without an open project.
- Added chooser entry points to Scene and Scene Hierarchy. The Properties shows the selected object's transform and renderable asset references.
- Added tests for all generated mesh formats and resource loads, asset reuse and persistence, primitive entity defaults and selection, save/reopen references, empty entities, and chooser lifecycle/error behavior.

### Affected files

- `Engine/Mofai/Editor/ObjectCreationWindow.h`, `ObjectCreationWindow.cpp`, `PrimitiveAssets.h`, `PrimitiveAssets.cpp`
- `Engine/Mofai/Editor/Editor.h`, `Editor.cpp`, `SceneHierarchyPanel.cpp`, `InspectorPanel.h`, `InspectorPanel.cpp`
- `Engine/CMakeLists.txt`, `Tests/EditorTests.cpp`, `README.md`, `Docs/Architecture/Architecture.md`, `Docs/Progress/Progress.md`

### Verification

- `CCACHE_DISABLE=1 cmake --build build --target Sandbox MofaiTests MofaiEditorTests MofaiGraphicsTests MofaiRuntimeTests --parallel 4` succeeded. Caching was disabled because the configured cache directory is read-only in this environment.
- The final offscreen CTest run passed all four suites: `MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, and `MofaiRuntimeTests` (100%). `MofaiEditorTests` passed 45 cases and 7,209 assertions.
- The scene round-trip test verifies that the saved scene is indexed as an asset after reopening. The chooser test checks its explicit open state because ImGui retains window metadata after a window stops rendering.
- Verification used offscreen rendering. A human-driven desktop walkthrough of each primitive is still pending.

### Known limitations

- Lights, Cameras, and UI are category placeholders for future object types.
- Primitive geometry is stored as OBJ source assets and shares one default material. There is no primitive-specific material editing or mesh parameter UI yet.
- The current test suite validates mesh/resource validity and scene round-tripping. It does not visually compare every primitive in a desktop viewport.

## Stage 3 — Content Browser & Model-to-Scene Workflow (2026-12-22)

### Delivered

- Added model double-click handling in the Content Browser. Ordinary click still selects the asset. Scenes open, C/C++ source files open in the C++ Editor, and supported model assets spawn into the active edit scene.
- Added `Editor::SpawnModel`, which loads the selected registered model through `ResourceManager` and the existing Assimp importer. It creates one root and one renderable entity per static or skinned mesh, using child entities for additional meshes. Every component retains the model GUID and mesh index. The root uses the identity transform at world origin and is selected for Properties editing.
- Validated model data before scene mutation. Invalid/unreadable models leave the scene unchanged and report the import error in Console. The existing project default lit material is prepared and reused.
- Added two-mesh OBJ coverage for registry import, mesh spawning, root/child relationships, selection, invalid-file handling, and scene save/reopen.

### Affected files

- `Engine/Mofai/Editor/Editor.h`, `Editor.cpp`, `AssetsBrowserPanel.cpp`, `PrimitiveAssets.h`, `PrimitiveAssets.cpp`
- `Tests/EditorTests.cpp`, `README.md`, `Docs/Architecture/Architecture.md`, `Docs/Progress/Progress.md`

### Verification

- `MofaiEditorTests` passed, including the imported multi-mesh model round-trip test (38 assertions).
- Model source format validation uses the existing ResourceManager importer. Current supported formats are OBJ and glTF/GLB.

### Known limitations

- Imported model submesh material assignments are not carried by `ModelData`; spawned meshes use the project's default lit material.
- Source node transforms are not represented independently by the current model format. The documented placement convention is identity root at world origin with imported mesh coordinates left in local space.

## Stage 4 — Serialization & Project Persistence (2026-12-22)

### Delivered

- Made scene file saves use a flushed temporary file, preserve the previous scene as `.bak`, and replace the destination with error reporting and cleanup. Scene format and component serialization remain versioned and retain hierarchy and persistent asset GUIDs.
- Added Ctrl+S for scene saving and show the shortcut beside **Scene → Save Scene**. The shortcut reports failures in Console and is available in edit mode for an active project.
- Added a save/reopen test that verifies the backup holds the prior scene, the replacement scene loads, and no temporary file remains. Existing primitive and imported-model tests cover component and asset-reference round trips.

### Verification

- Scene serialization and editor model/primitive round-trip tests passed.
- The offscreen editor layout test simulated Ctrl+S and confirmed that `scenes/Untitled.scene` was written.

### Known limitations

- `.bak` is a recovery copy of the immediately previous scene version. The editor does not yet display a dedicated recovery UI; users can restore the file manually if needed.

## Stage 5 — Job System (2026-12-22)

### Delivered

- Added `Core/Jobs/JobSystem` with a bounded worker pool, FIFO task queue, `std::future` completion and exception propagation, idle synchronization, drain-on-shutdown semantics, and safe repeated shutdown. The default worker count is hardware-derived and capped at eight.
- Exposed the API through the Core umbrella. The system remains independent of Editor and is available to engine subsystems without moving existing work onto worker threads.
- Added tests for concurrent worker use, result delivery, failures, idle synchronization, queued-work completion at shutdown, rejected submissions after shutdown, and bounded default worker count.

### Verification

- `MofaiTests` passed with the new JobSystem cases.

### Known limitations

- Jobs should not block waiting for child jobs submitted to the same saturated pool. The current API does not provide cancellation or priorities.

## Stage 6 — Audio, Animation & Visual Authoring (2026-12-22)

### Delivered

- Expanded the Properties panel with Audio Source clip selection, gain, pitch, looping, spatial attenuation and playback controls. Added Add Component entries for Audio Source, Audio Listener, Animator, and Particle Emitter.
- Added an Audio Mixer panel that lists scene sources and edits volume, pitch, and playback. It docks with the Console/Content Browser group and is available from Panels.
- Added Animator inspection and controls for selecting imported model clips, playback speed/time, loop and play state. Model references are checked against the entity Renderable binding.
- Added `MofaiParticles` with a deterministic CPU emitter simulation, finite-range validated and versioned scene component serialization, and runtime update integration.
- Added particle emitter authoring controls and an optional live X/Y Particle Preview panel backed by the same simulation API.
- Added tests for particle emission, motion, lifetime, capacity, serialization and entity cleanup, and graphics coverage for the Audio Mixer dock lifecycle.

### Verification

- Workspace build succeeded for Sandbox and all test executables.
- Full offscreen CTest passed 4/4 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, and `MofaiRuntimeTests`).

### Known limitations

- Audio Mixer currently edits per-source volume and pitch. Mixer buses, effects and DSP authoring are not implemented.
- Animation tooling selects and previews imported clips and controls runtime playback. Editing keyframes or writing animation assets is not implemented.
- Particle Preview is a 2D X/Y authoring simulation. Particles update in runtime, but there is no 3D GPU particle rendering path yet.

## Stage 7 — Navigation, Terrain & Final Integration (2026-12-22)

### Delivered

- Added a bounded, persistent navigation grid with walkability editing, four-direction A* pathfinding, route previews, and a `NavigationAgentComponent` with destination, speed, and enabled state. The runtime loads the project grid from `.mofai/navigation.artnav` and moves enabled agents along computed paths. Agent data is registered with scene serialization.
- Added a terrain heightfield with bounded dimensions, brush-based height edits and falloff, binary project persistence, and OBJ mesh export. The Terrain panel previews the edited heightfield and writes the exported model to `Assets/Terrain/Terrain.obj` so the existing asset importer and renderable workflow can consume it.
- Added Navigation and Terrain panels to the existing modular editor and Panels menu, plus Properties controls for navigation agents.
- Added tests covering navigation routes around obstacles, walkability persistence, agent movement and scene serialization, terrain brush edits, heightfield persistence, and OBJ output.

### Verification

- Rebuilt Sandbox, all engine/editor test targets, and the runtime test target after adding Stage 7. The first test run exposed an incorrect movement expectation in the new test; the expectation was corrected to verify incremental movement toward the next path waypoint.
- Final full CTest passed 4/4 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, and `MofaiRuntimeTests`). The general engine suite includes the new navigation and terrain tests.

### Known limitations

- Navigation uses a four-neighbour grid and does not yet bake meshes, query physics obstacles, smooth paths, or provide a 3D overlay in the scene viewport. The editor grid is a 2D authoring/debug view.
- Terrain authoring edits a CPU heightfield and exports OBJ through the existing importer. Terrain does not yet have a native GPU resource or direct renderer submission; after export, refresh/import the OBJ as a normal model asset to spawn it in a scene.
- Audio mixer buses/DSP, animation keyframe authoring, and 3D particle drawing remain outside this release foundation.

## Assimp Model Import Expansion — Stages 1–6 (2026-12-22)

### Stage 1 — Audit

- Audited `ModelLoader`, `ResourceTypes`, `ResourceManager`, asset classification/registry, Content Browser/Editor spawning, graphics vertex upload, and the pinned Assimp 6.0.6 build options.
- Confirmed the existing linker used only OBJ/glTF importers, stored only positions/colors/UVs, lacked node transforms/materials, and `ResourceType::Mesh` silently selected the first static mesh.

### Stage 2 — Format Support

- Enabled Assimp importers for 3DS, Collada, FBX, glTF/GLB, OBJ, PLY, and STL while leaving exporters and Draco disabled.
- Expanded case-insensitive `ClassifyAssetType` to classify `.obj`, `.fbx`, `.gltf`, `.glb`, `.dae`, `.stl`, `.ply`, and `.3ds` as model assets.
- Added explicit `LoadModelFile` validation/errors for empty paths, unsupported extensions, missing/non-regular files, and Assimp import failures (including the Assimp error string).

### Stage 3 — Model Data Importing

- Extended internal `ResourceVertex`, `MeshData`, `ModelData`, and `Transform` with optional normals, tangents/bitangents, per-instance `NodeTransform`/`NodeIndex`/`MaterialIndex`, imported `ModelNode` hierarchy, `ModelMaterial` descriptions, and texture references.
- Updated `ModelLoader` to load every mesh instance in the node hierarchy, accumulate node world transforms, decompose affine transforms with `TransformFromMatrix` (including reflected scales), import material colors/opacity/shininess/metallic/roughness and texture semantics/paths/UV indices, and continue importing skeletons, bone influences, and animation clips.
- Added `GraphicsVertex` normal/tangent/bitangent fields and OpenGL vertex attributes; the default lit shader now uses imported vertex normals when present and falls back to derivative normals.

### Stage 4 — Resource Manager Integration

- Kept `ResourceType::Mesh` (single `MeshData`) and `ResourceType::Model` (complete `ModelData`) distinct in the existing cache.
- Single static or single skinned models load as `MeshData`; multi-mesh models explicitly reject `MeshData` loads with an error pointing to `ModelData` instead of silently dropping extra meshes.
- Preserved AssetId/path cache sharing, reference counting, and error propagation.

### Stage 5 — Editor Integration

- Content Browser recognition uses the expanded model classification; double-click spawning uses the existing `Editor::SpawnModel` workflow and logs `Spawn model failed: <error>` in Console for failed imports.
- Updated spawning to place the model root at the first mesh's accumulated imported transform and additional meshes as children at transforms relative to that root, preserving every mesh's imported world placement.

### Stage 6 — Testing and Verification

- Added `Tests/ModelImportTests.cpp` to `MofaiEditorTests` with fixture access to Assimp's test models.
- Coverage includes every enabled format (including GLB), invalid/unsupported/missing/case-insensitive files, FBX attributes/materials/multi-mesh hierarchy, FBX skeleton/skinning/animation, glTF/GLB textured material data, 3DS multi-mesh textured materials, PLY UV/tangents, glTF multi-instance node transforms, Content Browser classification/model, ResourceManager single-mesh vs full-model semantics, Editor spawning/placement/failure feedback, and a headless Content Browser double-click test.
- Full build and CTest passed 4/4: `MofaiTests`, `MofaiEditorTests` (56 cases, 43,764 assertions), `MofaiGraphicsTests`, and `MofaiRuntimeTests`.

### Affected files

- `Engine/CMakeLists.txt`
- `Engine/Mofai/Assets/Asset.cpp`
- `Engine/Mofai/Resources/ResourceTypes.h`, `ModelLoader.h`, `ModelLoader.cpp`, `ResourceManager.cpp`
- `Engine/Mofai/Scene/Transform.h`
- `Engine/Mofai/Graphics/GraphicsDevice.h`, `GraphicsDevice.cpp`
- `Engine/Mofai/Runtime/SceneRuntime.cpp`
- `Engine/Mofai/Editor/Editor.cpp`, `PrimitiveAssets.cpp`
- `Tests/CMakeLists.txt`, `Tests/ModelImportTests.cpp`
- Documentation: `README.md`, `Docs/Architecture/Architecture.md`, `Docs/Progress/Progress.md`, `Agents/NewTask.md` (task specification)

### Known limitations

- Imported `ModelMaterial` colors and texture references are preserved in `ModelData` but are not yet bound by the renderer/spawner; spawned meshes still use the project default lit material, and referenced texture files/embedded textures are not automatically decoded.
- Tangents and bitangents are preserved in CPU/GPU vertex data, but the default lit shader does not yet perform normal mapping.
- No compiled/binary model asset format was added; `.mofai` remains the native project/scene format and external models are imported from source assets on demand.
- Most test fixtures use Assimp's bundled sample models; interactive desktop visual inspection of imported models was not performed.


## Project Workflow Flexibility — Sub-task 4 (2026-12-24)

### Delivered

- Added optional project-relative resource locations to `ProjectSettings` and `.mofai` persistence (`materials_directory`, `shaders_directory`, `textures_directory`, `models_directory`, `scenes_directory`, `scripts_directory`, `terrain_directory`, `build_directory`). Empty fields are omitted to keep existing project files and legacy `.art` headers compatible; invalid absolute/traversal keys are rejected transactionally.
- Added `ProjectLayout` resolution with explicit settings first, detection of existing conventional project folders second, and compatibility fallbacks last. Resolution never creates directories; asset/editor authoring creates missing parents only when writing files. Layout-aware overloads now drive primitive assets, default materials/shaders, imported model materials/textures, material authoring, terrain export, Content Browser/Properties defaults, and build output paths while preserving existing call signatures.
- Changed project creation to stop imposing `assets/`, `scenes/`, and `scripts/`. `ProjectManager` now creates only `.mofai/` metadata and the project file/database, supports custom location options, persists settings through `UpdateProjectSettings`, and can optionally generate a minimal C++ CMake starter (`CMakeLists.txt` plus `RuntimeApplication` `main.cpp`) without overwriting existing files; failures roll back generated files.
- Added `ProjectFolderBrowser` and `SceneSaveDialog` for project-scoped navigation, folder creation, filename validation, and explicit scene destinations. Replaced untitled scene auto-saving to `scenes/Untitled.scene`: `SaveScene` now opens the dialog, `SaveSceneAs` normalizes and writes explicit destinations, and the menu exposes `Save Scene As...` while `Ctrl+S` opens the dialog for unsaved scenes. Saving updates an unset startup scene and refreshes the asset registry.
- Made Project Settings resource locations editable and persisted, Project Hub creation fields configurable (including resource locations and C++ template generation), Content Browser support `New Shader` `.vert`/`.frag` pair creation, and build coordination honor configured build directories while retaining the no-walk-up `CMakeLists.txt` guard.
- Asset catalog scanning now ignores `.mofai.bak`/`.art.bak` project backups as metadata.

### Verification

- Added `Tests/ProjectWorkflowTests.cpp` (MofaiTests) and `Tests/ProjectWorkflowEditorTests.cpp` (MofaiEditorTests) covering layout detection/fallbacks, persisted settings and legacy minimal files, invalid path rejection, backup ignore, template generation/non-overwrite/rollback, folder browser/save dialog validation, custom scene save/reopen/startup-scene restoration, layout-aware material/shader/primitive authoring, and Project Hub options.
- Updated prior manager/editor/graphics tests that asserted imposed directories or untitled save paths to assert the new flexible behavior.
- Full workspace build succeeded; offscreen CTest passed 4/4 (`MofaiTests`, `MofaiEditorTests`, `MofaiGraphicsTests`, `MofaiRuntimeTests`).

### Known limitations

- Resource locations are project-relative directories edited in text fields (Project Hub or Project Settings); there is no per-asset relocation browser or native OS save dialog for scenes.
- Automatic folder detection covers conventional names only. Unusual existing layouts should set explicit locations in Project Settings.
- The generated C++ CMake template is a single built-in starter; it does not offer multiple templates or overwrite existing build files. Arbitrary build configuration remains user-managed, and `ScriptEngine` still requires a root `CMakeLists.txt` rather than walking up to a parent.
- Scene save dialog navigation is headless-testable state in the Editor modal; interactive desktop visual inspection was not performed.


## Action Maps, Replaceable Physics Backend, and Gameplay Foundations (2026-12-26)

### Delivered

- Added asset-backed Action Maps (`ActionMapDefinition`, `ActionMapRuntime`, `ActionMapFile.h`, `.actionmap` text format version 1, `ActionMapAsset` helpers, `AssetType::ActionMap`). Actions support Bool/1D/2D/3D values, Started/Triggered/Completed phases, keyboard/mouse/gamepad bindings, deadzones, scales, control schemes, priorities, enable/disable, consumption, and state-preserving map replacement.
- Extended low-level Input and SDL3 Window with gamepad button/axis state, mouse deltas, scroll deltas, text input, and focus-loss clearing while retaining existing `InputMapping`.
- Added the Editor Action Map panel under **Project → Action Map** with create/list/open/edit/save/reload, Content Browser classification and double-click opening, and Play Mode input evaluation.
- Split physics internals behind the replaceable `PhysicsBackend` boundary with the in-tree `BulletPhysicsBackend` implementation. Public `PhysicsWorld` now provides raycasts, overlap tests, shape casts, layer masks/ignored entities, Plane and Mesh colliders, Started/Persisted/Ended collision phases, and a dedicated kinematic capsule `CharacterController` with collide-and-slide, step, slope, ground and layer handling. Properties authors Plane/Mesh colliders and Character Controller components.
- Integrated Action Maps, Character Controller, mesh-collider resolution through `ResourceManager`, and gameplay update ordering into `SceneRuntime` and `RuntimeApplication`, shared by Editor Play Mode and standalone games.
- Added `Tests/ActionMapTests.cpp`, `Tests/GameplayPhysicsTests.cpp`, and Editor Action Map tests; full build and CTest passed 4/4.

### Known limitations

- `PhysicsBackend` is an internal replacement seam, not a stable third-party plugin API; only the Bullet backend is provided.
- Mesh colliders are static/kinematic triangle meshes; convex decomposition and dynamic mesh colliders are not implemented.
- Character movement is caller-driven capsule collide-and-slide without built-in gravity, animation, or moving-platform parenting.
- Action Map input handling covers keyboard/mouse/gamepad bindings and control-scheme filtering but does not include runtime rebinding gestures or touch input.
