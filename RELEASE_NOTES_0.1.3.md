# Mofai Engine 0.1.3 Release Notes

Release date: 2026-12-27

## Highlights

### Editor Redesign & Modular Infrastructure
- Rebuilt the Editor theme (`EditorTheme.h/.cpp`, `MofaiTheme.cpp`) to match the `Agent/NewEditor.webp` dark slate-obsidian palette with Mofai Orange (`#F2821E`) accents and crisp drawlist vector icons.
- Updated the default dock layout (`LayoutSchemaVersion = "4"`): top brand/menu/gizmo toolbar with `Play`, `Save`, `Export`, and `Production` controls; compact scene tab strip (`MainScene`); right-side `Hierarchy` (54%) over `Inspector` (46%); upper-left `Viewport`; bottom-left `Asset Browser` / `Console`; and bottom-right authoring workspace tabs (`Material`, `Terrain`, `Animator`, `UI`, `Particle System`, `Audio`, `Cinematics`).
- Added reusable `EditorCommandRegistry` (`EditorCommands.h/.cpp`) and `EditorTimeline` (`EditorTimeline.h/.cpp`).

### Material Sharing & Uniqueness Fix
- Added `IsDefaultMaterialAsset`, `CountSceneMaterialReferences`, `GenerateUniqueMaterialPath`, and `MakeMaterialUnique` (`MaterialAuthoring.h/.cpp`).
- Added undoable `Editor::AssignMaterialToEntity` and `Editor::MakeMaterialUniqueForEntity`.
- Protected `DefaultLit.artmat` from accidental global mutation with explicit **Make Unique** and **Make Unique & Apply** actions, shared reference counters, and an opt-in override toggle.
- Added `MOFAI_ASSET_MATERIAL` and `MOFAI_ASSET_TEXTURE` drag-and-drop assignment from `Asset Browser` into `Inspector` and `Viewport`.

### New Authoring Workspaces & Runtime Systems
- **Material Editor** (`MaterialEditorPanel`): asset browser, shaded sphere preview, PBR editing, default-material protection, Make Unique, and creation.
- **Terrain Editor** (`TerrainPanel`): Raise, Lower, Smooth, and Flatten heightfield brushes, resolution resizing, `.artterrain` save/load, and OBJ export.
- **Animator** (`AnimatorPanel`): clip/skeleton info, playback speed/looping, and timeline scrubber.
- **Visual UI Editor** (`UI/UICanvas` + `UIEditorPanel`): `.mofaiui` serializable runtime UI widget document with drag-to-position visual canvas, widget tree, and property editor.
- **Particle System Editor** (`ParticlePreviewPanel`): live preview canvas with emitter property authoring (`EmissionRate`, `Lifetime`, `Size`, `Velocity`, `Acceleration`, colors, playback).
- **Audio Editor** (`AudioMixerPanel`): master volume, clip dropdown selector, loop/3D spatial toggles, playback buttons, and level bar.
- **Cinematics / Sequencer** (`Animation/Sequence` + `CinematicsPanel`): `.mofaisec` serializable runtime sequence with Camera, Transform, and Audio tracks, clips, keyframes (Linear/Step/Smooth interpolation), scene evaluation, and interactive timeline authoring.

### Production Export Workflow
- Added `Project/ExportPipeline` (`ExportGameBundle`) and `ProductionPanel`, cleanly separating project compilation (`.build/`) from distributable game packaging (executable, `.mofai`, non-source assets, optional `.mofai` metadata, startup-scene checks, and `export_manifest.json`).

## Version & Packaging
- Root workspace version bumped to `0.1.3` (`CMakeLists.txt`, `Engine/CMakeLists.txt`).
- Precompiled Runtime SDK package remains exported as `Mofai::Runtime` via `Engine/cmake/MofaiPackage.cmake`.
- Git tag `0.1.3` is intentionally **not** created or pushed; ready for you to tag and publish.

## Verification
- Full workspace build (`Sandbox`, engine libraries, and all 4 test executables) and offscreen CTest suite verification performed against `0.1.3`.
