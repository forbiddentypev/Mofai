# Mofai Game Engine

Mofai is a native C++20 game engine and editor for building, testing, and packaging 3D games.

It includes a modular runtime, OpenGL 3.3 renderer, scene and ECS systems, project workflow, asset pipeline, physics, audio, animation, particles, terrain, UI, scripting, and an ImGui-based editor.

![Mofai Editor](Agent/NewEditor.webp)

## Features

- Native editor with viewport, hierarchy, inspector, assets, console, and authoring workspaces
- Project creation, opening, importing, settings, building, and export
- Scene entities, components, serialization, undo/redo, selection, and scene tabs
- OpenGL 3.3 rendering, lighting, shadows, materials, textures, and render targets
- Bullet physics, character movement, collision events, animation, particles, and audio
- C++ CMake runtime SDK for standalone game projects
- Asset catalog, hashing, incremental database updates, and project-relative references
- Reflection metadata and build-time `MofaiHeaderTool`

## Requirements

- CMake 3.22 or newer
- A C++20 compiler
- A C compiler
- SDL3 development dependencies on Linux
- OpenGL-compatible platform and graphics driver

## Build

Configure and build the engine, editor, and development Sandbox:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
```

Run the test suite:

```sh
ctest --test-dir build --output-on-failure
```

For offscreen graphics testing:

```sh
SDL_VIDEODRIVER=offscreen MF_REQUIRE_GRAPHICS_TEST=1 \
  ctest --test-dir build --output-on-failure
```

## Run the Editor

```sh
./build/Sandbox/Sandbox
```

The Project Hub appears first. Create a project, open an existing `.mofai` project, or import an existing folder.

## Build a Standalone Game

Install the relocatable runtime SDK:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build --parallel
cmake --install build --prefix /path/to/mofai-sdk
```

A generated C++ project uses the SDK package:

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

```cpp
#include <Runtime/Runtime.h>

class MyGame : public Mofai::RuntimeApplication
{
public:
    using RuntimeApplication::RuntimeApplication;
};
```

Point CMake at an SDK install or source build tree with `CMAKE_PREFIX_PATH`, `Mofai_DIR`, or `MOFAI_SDK_DIR`.

## Repository Layout

- `Engine/Mofai/` - engine subsystems and public umbrella headers
- `Engine/External/` - third-party dependencies
- `Sandbox/` - editor and development application
- `Tests/` - unit, editor, graphics, and runtime test executables
- `Tools/MofaiHeaderTool/` - reflection metadata generator
- `packaging/` - platform packaging resources
- `Docs/` - architecture and development documentation

## Documentation

- [Architecture](Architecture.md)
- [Development Progress](Docs/Progress/Progress.md)
- [Detailed Architecture Notes](Docs/Architecture/Architecture.md)
- [Build and SDK Guide](README.md)

## Licence

See [LICENSE](LICENSE) for project and third-party licensing information.
