# AGENTS.md

# Mofai Game Engine — Contributor and Agent Instructions

## 1. Project Introduction

Mofai is a native, modular, general-purpose game engine written in C++20. It provides an engine runtime, editor, project workflow, asset pipeline, and the systems required to build and run games.

Mofai owns the engine, editor, runtime, project tooling, and public C++ interfaces. A game project uses the Mofai SDK/runtime; it must not reimplement or privately compile engine internals when the supported SDK integration is available.

| Mofai owns | Game project owns |
| --- | --- |
| Engine systems and runtime | Game-specific logic and content |
| Editor and authoring tools | Game-specific scenes, assets and settings |
| Asset pipeline and importers | Game-owned source assets |
| Public engine API and CMake package | Its application entry point and build configuration |
| Engine build, tests and packaging | Its game build and distribution configuration |

Do not move game-specific functionality into the engine without a clear reusable engine requirement.

All contributors and AI agents must follow these instructions.

**These rules are mandatory. They are not suggestions.**

Before starting any task, read:

1. `AGENTS.md`
2. `Architecture.md`
3. `NewTask.md`

Also inspect additional documentation relevant to the assigned task, including files under `Docs/`, packaging documentation, and relevant subsystem documentation.

---

## 2. Architecture Compliance

`Architecture.md` is the authoritative description of Mofai's architecture.

Every implementation must respect:

- System responsibilities and subsystem boundaries.
- Existing repository and directory organisation.
- Public umbrella-header and include conventions.
- Precompiled-header configuration.
- CMake target boundaries and dependency direction.
- The distinction between engine runtime, editor, tools, and game projects.
- Asset ownership, project-relative paths, and user/game data boundaries.
- Existing naming conventions and public API compatibility.

Do not introduce architectural changes merely because another approach seems more convenient.

If a genuine architectural change is necessary, explain its justification and document the proposed change before implementing it. Update `Architecture.md` when the change is accepted and implemented.

### 2.1 Language

**Mofai is a C++20 project. Do not write Python for engine, editor, runtime, tools, tests, or build functionality.**

Use C++ and the repository's existing CMake infrastructure. CMake scripts are permitted where required for configuration, code generation, packaging, or build integration. The only other languages permitted are those required by existing engine assets, shaders, platform integration, or third-party dependencies.

Do not introduce a new implementation language or scripting runtime without explicit architectural approval.

### 2.2 Core Boundaries

- Dependencies must follow the direction documented in `Architecture.md`.
- Core infrastructure must not depend on higher-level engine systems.
- Keep platform-specific code behind the existing platform/library boundary; do not spread platform calls throughout engine systems.
- `Graphics` owns low-level graphics-device functionality; `Renderer` owns high-level scene rendering.
- `Assets` owns asset identity, records, importing and registry responsibilities. It must not depend on Editor, ImGui, or rendering implementation details.
- `Project` owns project lifecycle, settings, layout and export workflow.
- `Scene` and `ECS` own scene/entity/component data; Editor panels must use their public interfaces rather than creating parallel scene models.
- `Resources` owns runtime resource loading and management. Do not duplicate its caches or loaders inside Editor.
- `Editor` presents and edits engine functionality; it must not become the owner of runtime systems.
- Game-specific code belongs in a game project, not in the engine.
- Do not introduce a second graphics backend, plugin loader, networking stack, or other major subsystem unless the task explicitly requires and authorises it.

### 2.3 Performance and Portability

- Keep runtime memory use, frame-time overhead, and build times reasonable.
- Avoid unnecessary allocations and copies in frame-critical paths.
- Avoid blocking the main/editor thread with long-running work when an existing job or asynchronous mechanism is appropriate.
- Keep platform-specific functionality isolated.
- Preserve the supported C++20 and CMake toolchain requirements.
- Do not add heavyweight dependencies without a measured or clearly justified need.
- Do not claim a performance improvement without measurements or a clear technical basis.

---

## 3. Mandatory Repository Structure

The current authoritative top-level organisation is:

```text
Mofai/
├── CMakeLists.txt
├── AGENTS.md
├── Architecture.md
├── NewTask.md
├── README.md
├── LICENSE
├── Docs/
│   ├── Architecture/
│   └── Progress/
├── Engine/
│   ├── CMakeLists.txt
│   ├── External/
│   ├── Mofai/
│   │   ├── Core/
│   │   ├── Assets/
│   │   ├── Audio/
│   │   ├── Animation/
│   │   ├── ECS/
│   │   ├── Editor/
│   │   ├── Graphics/
│   │   ├── Input/
│   │   ├── Math/
│   │   ├── Navigation/
│   │   ├── Particles/
│   │   ├── Physics/
│   │   ├── Project/
│   │   ├── Reflection/
│   │   ├── Renderer/
│   │   ├── Resources/
│   │   ├── Runtime/
│   │   ├── Scene/
│   │   ├── Scripting/
│   │   ├── Terrain/
│   │   ├── UI/
│   │   ├── Window/
│   │   ├── PCH/
│   │   └── Mofai.h
│   └── cmake/
├── Sandbox/
│   ├── CMakeLists.txt
│   ├── assets/
│   └── src/
├── Tests/
├── Tools/
│   └── MofaiHeaderTool/
└── packaging/
```

This structure describes the current repository. Additional files and subsystem directories are permitted when they respect the architecture and are required by an assigned task.

Do not create empty placeholder systems merely to match a proposed future architecture. `Networking`, a general serialization system, and other not-yet-established systems must not be introduced unless a task explicitly calls for them and the architecture is updated.

Third-party dependencies and vendored repositories belong in `Engine/External/`.

### 3.1 System and Subsystem File Organisation

Follow the established organisation of the relevant subsystem. Do not impose Rui's directory rules on Mofai where the existing Mofai structure differs.

- Keep implementation files with the subsystem that owns them.
- Keep public headers beside their subsystem implementation.
- Use the subsystem's established umbrella header where one exists.
- Do not add unrelated source or header files directly to `Engine/Mofai/`.
- `Engine/Mofai/Mofai.h` is the engine's public umbrella header.
- `CMakeLists.txt` files are permitted wherever required for build configuration.
- `Engine/Mofai/PCH/` is reserved for the central engine PCH implementation.

Before adding or moving a file, inspect the current directory and its CMake source list.

---

## 4. Public Headers and Umbrella Headers — STRICT

Mofai exposes a public umbrella header at:

```cpp
#include <Mofai/Mofai.h>
```

The umbrella aggregates the public engine interfaces intended for consumers. Keep it updated whenever the public engine surface changes.

Subsystems may also expose their own umbrella headers, such as:

```text
Core/Core.h
Assets/Assets.h
Graphics/Graphics.h
Input/Input.h
Math/Math.h
Renderer/Renderer.h
Scene/Scene.h
```

### 4.1 Cross-System Inclusion

Use the owning subsystem's public header or umbrella interface for cross-system dependencies. Do not reach into another subsystem's private implementation headers merely to avoid defining a proper interface.

Follow the include style already used in the surrounding subsystem. Do not perform a repository-wide include-style rewrite as part of an unrelated task.

### 4.2 Same-System Inclusion

Direct inclusion between headers within the same subsystem is permitted when required. Avoid unnecessary dependencies and circular includes.

### 4.3 Maintenance

Whenever a public header is created, removed, or reorganised:

1. Update the relevant subsystem umbrella, if one exists.
2. Update `Mofai/Mofai.h` when the public engine surface changes.
3. Verify include paths and installed-SDK visibility.
4. Check for circular dependencies.
5. Build affected targets and relevant consumers.
6. Add or update tests for changed public behaviour.

Outdated or misleading public umbrella headers are not acceptable.

---

## 5. Central Precompiled Header — MANDATORY

Mofai's central engine PCH is:

```text
Engine/Mofai/PCH/pch.h
```

The engine's CMake configuration applies this PCH to Mofai-owned targets through the existing target configuration helper.

- Keep standard-library header aggregation in the central PCH.
- Add headers to the PCH only when they are broadly useful and justified.
- Do not create local collections of standard-library headers to work around the PCH.
- Do not place Mofai subsystem headers or third-party implementation headers into the PCH as a substitute for proper target dependencies.
- Do not rename or relocate the PCH without an explicit architectural change.

### 5.1 Inclusion and Source Conventions

Follow the actual inclusion convention used by the target and neighbouring source files. CMake-managed PCH use does not mean every source file should add a second manual PCH include.

Do not add direct standard-library includes to engine-owned files when the required header is already supplied by the central PCH. If a source file needs a standard header not present in the PCH, decide whether it belongs in the central PCH based on project-wide use; otherwise document and follow the established local exception rather than silently changing the PCH policy.

### 5.2 PCH Configuration

CMake must continue configuring the central PCH for every applicable Mofai-owned target through the existing helper or an explicitly approved replacement.

Verify PCH configuration for new targets. Do not apply the engine PCH blindly to third-party targets.

---

## 6. Third-Party Management

**All third-party dependencies, vendored repositories and Git submodules must reside inside `Engine/External/`.**

Before introducing a dependency:

1. Check whether it already exists or an integration can be reused.
2. Identify its version or commit and licence.
3. Verify licence compatibility and redistribution requirements.
4. Document it in the root `LICENSE` file.
5. Integrate it through CMake.
6. Link it only to the targets that require it.

Dependency rules:

- Do not add a dependency simply because it is convenient.
- Prefer existing project dependencies and small, focused libraries.
- Prefer header-only libraries when appropriate, but do not choose them automatically when a compiled library is a better fit.
- For compiled libraries, prefer prebuilt or system-installed packages when compatible with Mofai's distribution model.
- Do not build an entire third-party library from source unless required by the current integration or explicitly authorised.
- Keep third-party compile options and configuration scoped to the third-party target.
- Never copy third-party implementation files into Mofai-owned subsystem directories.
- Do not silently change the version or configuration of an existing dependency.

---

## 7. CMake Architecture

The root `CMakeLists.txt` defines the project, language standard, global options, and top-level build directories.

`Engine/CMakeLists.txt` defines engine dependencies and subsystem targets. Preserve the existing target boundaries and dependency direction documented in `Architecture.md`.

Current important targets include:

- `MofaiCore`
- `MofaiInput`
- `MofaiWindow`
- `MofaiApplication`
- `MofaiAssets`
- `MofaiProject`
- `MofaiScene`
- `MofaiReflection`
- `MofaiAnimation`
- `MofaiParticles`
- `MofaiNavigation`
- `MofaiTerrain`
- `MofaiGraphics`
- `MofaiRenderer`
- `MofaiResources`
- `MofaiPhysics`
- `MofaiAudio`
- `MofaiScripting`
- `MofaiImGui`
- `MofaiUI`
- `MofaiRuntime`
- `MofaiEditor`

The exact target list may evolve. Inspect CMake before changing or adding targets.

- Use static libraries where the existing architecture does.
- Keep the public runtime SDK separate from Editor-only implementation.
- Keep `MofaiRuntime` free of Editor-only dependencies.
- Keep `MofaiEditor` linked to the runtime and editor-specific dependencies it actually needs.
- Preserve the `Mofai::Runtime` package interface for generated C++ game projects.
- Do not make a game project compile the engine source directly when the supported `find_package(Mofai REQUIRED)` SDK workflow is available.
- Do not switch to shared libraries, dynamic plugin loading, or a different build architecture without an explicit architectural decision.

`Sandbox` is the editor/development application target in the current repository. Do not rename or repurpose it without an explicit task.

---

## 8. Testing

Tests live in `Tests/` and use the existing test framework and CMake targets.

- Add or update tests for behaviour changed by the task.
- Keep tests focused on the owning subsystem.
- Do not require a live editor window or GPU for tests that can be written as deterministic unit tests.
- Graphics tests may require a supported graphics context; preserve their existing skip behaviour and report when they could not run.
- Test runtime behaviour independently from Editor presentation when possible.
- Test public SDK integration when public headers, exported targets, or package configuration change.
- Test asset import changes with representative supported files and report missing fixtures.
- Do not claim tests passed if they were not executed.

---

## 9. Naming Conventions

Use the naming conventions established by Mofai:

- Project-owned types and identifiers use the existing C++ style, generally PascalCase for classes, structures, enumerations, and functions.
- Project-owned subsystem and source filenames follow the established PascalCase style.
- The primary namespace is `Mofai`; Editor implementation uses the established nested namespace.
- Engine compile definitions and macros use the `MF_` prefix.
- Preserve established file and directory names, including lowercase `pch.h`, where they are already part of the build.
- Tool-required names and third-party code retain their required conventions.

Public game code should use the supported include and namespace style:

```cpp
#include <Mofai/Mofai.h>

using namespace Mofai;
```

Do not introduce `AN_` identifiers or revive the former Artnae Game Engine naming in Mofai-owned code. Do not rename existing APIs or files merely to make a broad naming scheme more uniform.

Mandatory names remain unchanged, including `CMakeLists.txt`, `README.md`, `AGENTS.md`, `Architecture.md`, `NewTask.md`, and `LICENSE`.

---

## 10. Repository Inspection

Before implementing anything, inspect the repository.

You must:

1. Inspect the directory structure.
2. Inspect relevant source and header files.
3. Read relevant documentation.
4. Understand existing interfaces and dependencies.
5. Inspect all relevant CMake configuration.
6. Identify existing implementations related to the task.
7. Check the current Git status and branch.
8. Check relevant tests and fixtures.
9. Confirm whether the feature already exists in another subsystem or editor panel.

Never assume a class, function, feature, panel, utility, or asset type does not exist before checking.

Do not create duplicate implementations.

Do not replace working implementations without a valid reason.

---

## 11. Code Reuse and Implementation Discipline

Follow these rules:

- Reuse existing implementations whenever appropriate.
- Extend existing functionality instead of duplicating it.
- Avoid unnecessary abstractions.
- Avoid speculative systems.
- Do not introduce dependencies without justification.
- Do not create unnecessary files.
- Preserve existing coding conventions.
- Keep classes and functions focused.
- Avoid circular dependencies.
- Keep implementation lightweight and maintainable.
- Respect the subsystem that owns each responsibility.
- Preserve public API and SDK compatibility unless the task explicitly changes it.
- Do not bypass established subsystem interfaces.
- Do not bypass the central PCH/CMake configuration.

Do not rewrite an entire subsystem to implement a small feature.

Only modify what is necessary to complete the assigned task.

Do not create a parallel implementation of an existing engine feature inside the Editor.

---

## 12. Task Scope

`NewTask.md` defines the currently assigned task.

You must:

1. Read the entire task specification.
2. Identify its objectives.
3. Understand its scope.
4. Identify required deliverables.
5. Identify acceptance criteria.
6. Inspect relevant existing code.
7. Implement only what the task requires.

Do not silently expand the task.

Do not skip required deliverables.

Do not overwrite `NewTask.md` unless explicitly instructed.

If the task is incomplete, contradictory, or architecturally impossible, explain the issue before proceeding.

---

## 13. Git Branching and Contribution Workflow

**Every task must be completed in its own separate Git branch.**

Never implement a task directly on `main`.

### 13.1 Starting a Task

Before making changes:

1. Inspect `git status`.
2. Ensure the working tree is clean.
3. Switch to the latest `main`.
4. Fetch the latest remote changes.
5. Synchronise local `main` with `origin/main`.
6. Create a descriptive branch of your choice.

Example:

```bash
git switch main
git fetch origin
git pull --ff-only origin main
git switch -c feature/descriptive-name
```

If the working tree is not clean, do not discard or overwrite changes. Report the state and preserve the user's work.

### 13.2 During Implementation

- Commit changes regularly.
- Use meaningful commit messages.
- Keep commits focused.
- Push the working branch to GitHub regularly.
- Do not accumulate the entire task into one unexplained commit.

Agents have permission to push to GitHub when the connected account and repository permissions allow it.

Never force-push shared branches or rewrite shared history without explicit authorisation.

### 13.3 Testing and Stability

Before merging:

1. Build the affected targets.
2. Run relevant tests.
3. Verify implemented functionality.
4. Check compilation errors and warnings.
5. Inspect the final diff.
6. Check for unrelated modifications.
7. Verify directory organisation.
8. Verify public and subsystem umbrella headers.
9. Verify PCH configuration.
10. Verify cross-system dependencies.
11. Verify CMake target relationships.
12. Verify runtime/editor separation.
13. Verify public SDK/package behaviour when affected.
14. Ensure acceptance criteria are satisfied.

Do not claim tests passed if they were not executed.

Clearly report anything that could not be tested, including environment or hardware limitations.

### 13.4 Merging

After successful implementation and verification:

1. Push the completed branch.
2. Synchronise `main` with the latest remote state.
3. Merge the completed branch into `main`.
4. Resolve conflicts carefully.
5. Verify the merged result.
6. Push the updated `main` to GitHub.
7. Delete the completed branch locally and remotely.

Never merge untested or unstable work.

Never delete a branch if the merge has failed or the result has not been verified.

### 13.5 Final Repository State

After a successful task:

```text
main
```

The working tree must be clean.

The task branch must no longer exist locally or remotely.

The final checkout must be on `main`, synchronised with `origin/main`.

---

## 14. Commit Requirements and Final Report

Commit changes regularly throughout development.

Use meaningful messages such as:

```text
feat(editor): add scene creation workflow
feat(assets): support FBX import metadata
fix(renderer): correct viewport target resizing
refactor(scene): centralise component registration
test(project): cover project file loading
```

The final merge commit must contain a comprehensive report of the completed task.

If the merge strategy does not create a merge commit, create an appropriate final documentation/report commit on `main`.

The report must contain:

- Task name.
- Implementation summary.
- What was completed.
- Important technical and architectural decisions.
- Every file created.
- Every file modified.
- Every file deleted.
- Tests performed and actual results.
- Build results.
- Known limitations.
- Unfinished work.

The report must accurately describe the actual merged changes.

Provide a final response summarising the task and linking to the relevant commit or pull request when available.

---

## 15. Third-Party Dependencies and Licensing

**Every third-party or externally sourced component introduced into Mofai must be documented in the root `LICENSE` file.**

This includes:

- External libraries.
- Cloned repositories.
- Git submodules.
- Copied or adapted source code.
- Third-party code snippets.
- External tools or bundled components.
- Externally sourced icons, fonts, textures, models, audio, and other assets distributed with Mofai.

For every applicable component, document:

1. Component name.
2. Version or commit reference.
3. Original author or copyright holder.
4. Original source or repository URL.
5. Applicable licence.
6. Required copyright and licence notices.
7. Modifications made, if applicable.
8. Redistribution conditions and restrictions.

Preserve required original licence texts and notices.

Do not assume publicly available code or assets are free to copy.

Do not introduce components with incompatible or unclear licensing without investigation.

**Documentation does not replace permission to use third-party software or assets.**

---

## 16. Quality and Maintenance

Every contribution must prioritise:

- Correctness.
- Maintainability.
- Architectural consistency.
- Readability.
- Performance appropriate to the feature.
- Clear ownership.
- Portability.
- Appropriate testing.
- Long-term stability.
- Public API compatibility.

Do not invent functionality that already exists.

Do not implement features outside the assigned scope.

Do not leave the repository in a broken or undocumented state.

---

## 17. Completion Requirements

A task is not complete until:

- [ ] All task requirements are fulfilled.
- [ ] `Architecture.md` is respected and updated if an approved architectural change was made.
- [ ] All files follow the repository's directory rules.
- [ ] No duplicate implementation has been introduced.
- [ ] Public and subsystem umbrella headers are updated where required.
- [ ] Cross-system dependencies respect the architecture.
- [ ] Central PCH and CMake configuration are correct.
- [ ] No Python has been written for Mofai engine functionality.
- [ ] Dependency direction and CMake targets are correct.
- [ ] Runtime and Editor responsibilities remain separated.
- [ ] Public SDK compatibility is preserved or deliberately updated.
- [ ] No user/game data or generated build output is committed unintentionally.
- [ ] Third-party dependencies are in `Engine/External/`.
- [ ] Third-party licensing is documented.
- [ ] Mofai naming and `MF_` conventions are respected.
- [ ] Existing functionality has been reused where appropriate.
- [ ] No unnecessary duplication has been introduced.
- [ ] Relevant builds and tests have passed.
- [ ] Changes have been committed regularly.
- [ ] The task branch has been pushed.
- [ ] The task has been merged into `main`.
- [ ] The merge has been verified.
- [ ] The task branch has been deleted locally and remotely.
- [ ] The final report has been committed.
- [ ] The working tree is clean.
- [ ] The final checkout is `main`.

**The final repository must be stable, clean, and ready for the next task.**

These instructions apply to every agent and every contribution, without exception.
