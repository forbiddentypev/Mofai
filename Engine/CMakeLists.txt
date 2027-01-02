project(Mofai)

# Single source of truth for the engine version (inherited from the root project when available).
if(DEFINED MofaiWorkspace_VERSION AND NOT "${MofaiWorkspace_VERSION}" STREQUAL "")
    set(MOFAI_ENGINE_VERSION_MAJOR "${MofaiWorkspace_VERSION_MAJOR}")
    set(MOFAI_ENGINE_VERSION_MINOR "${MofaiWorkspace_VERSION_MINOR}")
    set(MOFAI_ENGINE_VERSION_PATCH "${MofaiWorkspace_VERSION_PATCH}")
    set(MOFAI_ENGINE_VERSION_STRING "${MofaiWorkspace_VERSION}")
else()
    set(MOFAI_ENGINE_VERSION_MAJOR 0)
    set(MOFAI_ENGINE_VERSION_MINOR 1)
    set(MOFAI_ENGINE_VERSION_PATCH 3)
    set(MOFAI_ENGINE_VERSION_STRING "0.1.3")
endif()

set(MF_ENGINE_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Mofai)
set(MF_EXTERNAL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/External)
set(MF_GENERATED_INCLUDE_DIR ${CMAKE_BINARY_DIR}/generated/Mofai)

configure_file(
    "${MF_ENGINE_INCLUDE_DIR}/Core/EngineVersionConfig.h.in"
    "${MF_GENERATED_INCLUDE_DIR}/Core/EngineVersionConfig.h"
    @ONLY
)

# Common target configuration for Mofai engine libraries. Dependencies are
# attached to the subsystem target that actually compiles against them instead
# of being exposed by one monolithic engine target.
function(mofai_configure_target target)
    target_compile_features(${target} PUBLIC cxx_std_20)
    target_include_directories(${target} PUBLIC
        ${MF_ENGINE_INCLUDE_DIR}
        ${MF_GENERATED_INCLUDE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}
    )

    if (WIN32)
        target_compile_definitions(${target} PRIVATE
            MF_PLATFORM_WINDOWS
            MF_BUILD_DLL
            _WINDLL
            _CRT_SECURE_NO_WARNINGS
        )
    elseif(UNIX)
        target_compile_definitions(${target} PRIVATE
            MF_PLATFORM_LINUX
        )
    endif()

    target_compile_definitions(${target} PRIVATE
        $<$<CONFIG:Debug>:MF_DEBUG>
        $<$<CONFIG:Release>:MF_RELEASE>
        $<$<CONFIG:RelWithDebInfo>:MF_RELEASE>
    )

    if (MSVC)
        target_compile_options(${target} PRIVATE /utf-8)
    endif()
endfunction()

function(mofai_enable_pch target)
    target_precompile_headers(${target} PRIVATE ${MF_ENGINE_INCLUDE_DIR}/PCH/pch.h)
endfunction()

### Third-party dependencies ###
# Only dependency targets that are actually required by a selected Mofai
# target are linked below; each subsystem owns the dependencies it uses.

# Logging is the only compiled spdlog implementation used by MofaiCore.
add_subdirectory(External/spdlog)

# SDL3 provides the native window, input, events, OpenGL context and dialogs.
# Joystick support is enabled for gamepad events; the engine does not use SDL
# audio, haptic, camera, GPU/render, power, sensor, tray, notification, Vulkan
# or GLES subsystems.
set(SDL_SHARED OFF CACHE BOOL "Build SDL3 as a shared library" FORCE)
set(SDL_STATIC ON CACHE BOOL "Build SDL3 as a static library" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "Build the SDL3 test support library" FORCE)
set(SDL_TESTS OFF CACHE BOOL "Build SDL3 tests" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "Build SDL3 examples" FORCE)
set(SDL_X11_XSCRNSAVER OFF CACHE BOOL "Build SDL3 X11 screensaver support" FORCE)
set(SDL_X11_XTEST OFF CACHE BOOL "Build SDL3 X11 testing support" FORCE)
set(SDL_AUDIO OFF CACHE BOOL "Build SDL3 audio support" FORCE)
set(SDL_GPU OFF CACHE BOOL "Build SDL3 GPU support" FORCE)
set(SDL_RENDER OFF CACHE BOOL "Build SDL3 2D render support" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "Build SDL3 camera support" FORCE)
set(SDL_JOYSTICK ON CACHE BOOL "Build SDL3 joystick/gamepad support" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "Build SDL3 haptic support" FORCE)
set(SDL_HIDAPI OFF CACHE BOOL "Build SDL3 HIDAPI support" FORCE)
set(SDL_POWER OFF CACHE BOOL "Build SDL3 power support" FORCE)
set(SDL_SENSOR OFF CACHE BOOL "Build SDL3 sensor support" FORCE)
set(SDL_TRAY OFF CACHE BOOL "Build SDL3 tray support" FORCE)
set(SDL_NOTIFICATION OFF CACHE BOOL "Build SDL3 notification support" FORCE)
set(SDL_OPENGLES OFF CACHE BOOL "Build SDL3 OpenGL ES support" FORCE)
set(SDL_VULKAN OFF CACHE BOOL "Build SDL3 Vulkan support" FORCE)
add_subdirectory(External/SDL3)

# GLAD generates the OpenGL 3.3 core loader used by GraphicsDevice.
add_subdirectory(External/glad/cmake glad_cmake)
glad_add_library(glad_gl_core_33 STATIC REPRODUCIBLE API gl:core=3.3 EXTENSIONS NONE)

# Build only the vendor libraries used by the runtime. Keep their options local
# so their defaults do not change the rest of the workspace.
function(mofai_runtime_dependencies)
    set(BUILD_SHARED_LIBS OFF)
    set(ASSIMP_BUILD_TESTS OFF)
    set(ASSIMP_BUILD_SAMPLES OFF)
    set(ASSIMP_BUILD_ASSIMP_TOOLS OFF)
    set(ASSIMP_INSTALL OFF)
    set(ASSIMP_WARNINGS_AS_ERRORS OFF)
    set(ASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT OFF)
    set(ASSIMP_BUILD_3DS_IMPORTER ON)
    set(ASSIMP_BUILD_COLLADA_IMPORTER ON)
    set(ASSIMP_BUILD_FBX_IMPORTER ON)
    set(ASSIMP_BUILD_GLTF_IMPORTER ON)
    set(ASSIMP_BUILD_OBJ_IMPORTER ON)
    set(ASSIMP_BUILD_PLY_IMPORTER ON)
    set(ASSIMP_BUILD_STL_IMPORTER ON)
    set(ASSIMP_BUILD_ALL_EXPORTERS_BY_DEFAULT OFF)
    set(ASSIMP_BUILD_DRACO OFF)
    add_subdirectory(External/Assimp EXCLUDE_FROM_ALL)

    set(BULLET_PHYSICS_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/External/Bullet)
    set(BULLET_VERSION 3.25)
    set(INSTALL_LIBS OFF)
    add_subdirectory(External/Bullet/src/LinearMath EXCLUDE_FROM_ALL)
    add_subdirectory(External/Bullet/src/BulletCollision EXCLUDE_FROM_ALL)
    add_subdirectory(External/Bullet/src/BulletDynamics EXCLUDE_FROM_ALL)

    set(LIBTYPE STATIC)
    set(ALSOFT_ENABLE_MODULES OFF)
    set(ALSOFT_EXAMPLES OFF)
    set(ALSOFT_UTILS OFF)
    set(ALSOFT_INSTALL OFF)
    set(ALSOFT_TESTS OFF)
    add_subdirectory(External/OpenALSoft EXCLUDE_FROM_ALL)
endfunction()
mofai_runtime_dependencies()

### Engine subsystems ###

# Header-only math and ECS utilities are exposed as usage requirements without
# turning any compiled subsystem into header-only code.
add_library(MofaiMath INTERFACE)
target_include_directories(MofaiMath INTERFACE
    ${MF_ENGINE_INCLUDE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${MF_EXTERNAL_DIR}/GLM
)
target_compile_features(MofaiMath INTERFACE cxx_std_20)

# Core foundation: events, logging and memory management.
add_library(MofaiCore STATIC
    Mofai/Core/Events/Event.cpp
    Mofai/Core/Jobs/JobSystem.cpp
    Mofai/Core/Logging/Logger.cpp
    Mofai/Core/Memory/MemoryManager.cpp
)
mofai_configure_target(MofaiCore)
target_link_libraries(MofaiCore PRIVATE spdlog::spdlog)
if (UNIX)
    target_link_libraries(MofaiCore PUBLIC ${CMAKE_DL_LIBS})
endif()

# Input and window platform services.
add_library(MofaiInput STATIC
    Mofai/Input/Input.cpp
    Mofai/Input/ActionMap.cpp
)
mofai_configure_target(MofaiInput)
target_link_libraries(MofaiInput PUBLIC MofaiCore MofaiMath)

add_library(MofaiWindow STATIC
    Mofai/Window/Window.cpp
)
mofai_configure_target(MofaiWindow)
target_link_libraries(MofaiWindow PUBLIC MofaiCore SDL3::SDL3)

# Application lifecycle composes window and input services.
add_library(MofaiApplication STATIC
    Mofai/Core/Application/Application.cpp
)
mofai_configure_target(MofaiApplication)
target_link_libraries(MofaiApplication PUBLIC MofaiCore MofaiInput MofaiWindow)

# Asset identity, database, importer and registry.
add_library(MofaiAssets STATIC
    Mofai/Assets/ActionMapAsset.cpp
    Mofai/Assets/Asset.cpp
    Mofai/Assets/AssetCatalog.cpp
    Mofai/Assets/AssetDatabase.cpp
    Mofai/Assets/AssetHash.cpp
    Mofai/Assets/AssetImporter.cpp
    Mofai/Assets/AssetRegistry.cpp
)
mofai_configure_target(MofaiAssets)
target_link_libraries(MofaiAssets PUBLIC MofaiInput)

# Project settings and lifecycle.
add_library(MofaiProject STATIC
    Mofai/Project/ExportPipeline.cpp
    Mofai/Project/Project.cpp
    Mofai/Project/ProjectFile.cpp
    Mofai/Project/ProjectLayout.cpp
    Mofai/Project/ProjectManager.cpp
    Mofai/Project/ProjectTemplate.cpp
)
mofai_configure_target(MofaiProject)
get_filename_component(MF_ENGINE_SOURCE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
target_compile_definitions(MofaiProject PRIVATE "MF_ENGINE_SOURCE_DIR=\"${MF_ENGINE_SOURCE_ROOT}\"")
target_link_libraries(MofaiProject PUBLIC MofaiAssets)

# Scene, ECS components and component serialization.
add_library(MofaiScene STATIC
    Mofai/Scene/Scene.cpp
    Mofai/Scene/ComponentRegistry.cpp
    Mofai/Scene/ComponentSerialization.cpp
    Mofai/Scene/CameraUtils.cpp
    Mofai/Scene/SceneInstancing.cpp
    Mofai/Scripting/Script.cpp
)
mofai_configure_target(MofaiScene)
target_link_libraries(MofaiScene PUBLIC MofaiCore MofaiAssets MofaiMath)

# Reflection runtime support.
add_library(MofaiReflection STATIC
    Mofai/Reflection/Reflection.cpp
)
mofai_configure_target(MofaiReflection)

# Animation sampling, systems and CPU skinning.
add_library(MofaiAnimation STATIC
    Mofai/Animation/Skeleton.cpp
    Mofai/Animation/AnimationSampler.cpp
    Mofai/Animation/AnimationSystem.cpp
    Mofai/Animation/Sequence.cpp
    Mofai/Animation/Skinning.cpp
)
mofai_configure_target(MofaiAnimation)
target_link_libraries(MofaiAnimation PUBLIC MofaiAssets MofaiCore MofaiMath MofaiScene)

# Deterministic CPU particle simulation and persistent emitter components.
add_library(MofaiParticles STATIC
    Mofai/Particles/ParticleSystem.cpp
)
mofai_configure_target(MofaiParticles)
target_link_libraries(MofaiParticles PUBLIC MofaiMath MofaiScene)

# Grid based navigation and authorable heightfield terrain data.
add_library(MofaiNavigation STATIC Mofai/Navigation/Navigation.cpp)
mofai_configure_target(MofaiNavigation)
target_link_libraries(MofaiNavigation PUBLIC MofaiMath MofaiScene)
add_library(MofaiTerrain STATIC Mofai/Terrain/Terrain.cpp)
mofai_configure_target(MofaiTerrain)
target_link_libraries(MofaiTerrain PUBLIC MofaiMath)

# Low-level OpenGL device.
add_library(MofaiGraphics STATIC
    Mofai/Graphics/GraphicsDevice.cpp
)
mofai_configure_target(MofaiGraphics)
target_link_libraries(MofaiGraphics PUBLIC MofaiMath MofaiWindow glad_gl_core_33)
if (WIN32)
    target_link_libraries(MofaiGraphics PUBLIC opengl32)
endif()

# Shared stb_image implementation used by Renderer and ResourceManager.
add_library(MofaiStbImage STATIC
    Mofai/Renderer/StbImage.cpp
)
mofai_configure_target(MofaiStbImage)
target_include_directories(MofaiStbImage PRIVATE ${MF_EXTERNAL_DIR}/stb)

# High-level renderer.
add_library(MofaiRenderer STATIC
    Mofai/Renderer/Renderer.cpp
)
mofai_configure_target(MofaiRenderer)
target_link_libraries(MofaiRenderer PUBLIC MofaiGraphics MofaiMath MofaiScene MofaiWindow)
target_link_libraries(MofaiRenderer PRIVATE MofaiStbImage)
target_include_directories(MofaiRenderer PRIVATE ${MF_EXTERNAL_DIR}/stb)

# Resource loading: Assimp model import, stb image decoding and WAV decoding.
add_library(MofaiResources STATIC
    Mofai/Resources/ModelLoader.cpp
    Mofai/Resources/ResourceManager.cpp
    Mofai/Resources/WavLoader.cpp
)
mofai_configure_target(MofaiResources)
target_link_libraries(MofaiResources PUBLIC MofaiAnimation MofaiAssets MofaiCore MofaiMath)
target_link_libraries(MofaiResources PRIVATE MofaiStbImage assimp::assimp)
target_include_directories(MofaiResources PRIVATE
    ${MF_EXTERNAL_DIR}/Assimp/include
    ${MF_EXTERNAL_DIR}/stb
)

# Bullet-backed physics.
add_library(MofaiPhysics STATIC
    Mofai/Physics/PhysicsWorld.cpp
    Mofai/Physics/BulletPhysicsBackend.cpp
    Mofai/Physics/CharacterController.cpp
    Mofai/Physics/PhysicsDebug.cpp
)
mofai_configure_target(MofaiPhysics)
target_link_libraries(MofaiPhysics PUBLIC MofaiScene)
target_link_libraries(MofaiPhysics PRIVATE BulletDynamics BulletCollision LinearMath)
target_include_directories(MofaiPhysics PRIVATE
    ${MF_EXTERNAL_DIR}/Bullet
    ${MF_EXTERNAL_DIR}/Bullet/src
)

# OpenAL-backed audio. Audio needs Resources for decoded clips.
add_library(MofaiAudio STATIC
    Mofai/Audio/AudioSystem.cpp
)
mofai_configure_target(MofaiAudio)
target_link_libraries(MofaiAudio PUBLIC MofaiResources MofaiScene)
target_link_libraries(MofaiAudio PRIVATE OpenAL::OpenAL)

# Build-time reflection metadata generation helpers.
add_library(MofaiScripting STATIC
    Mofai/Scripting/BuildSystem.cpp
    Mofai/Scripting/ScriptEngine.cpp
)
mofai_configure_target(MofaiScripting)
target_link_libraries(MofaiScripting PRIVATE MofaiProject)

######################################

# ImGui docking and the Engine-owned UI integration layer.
set(MF_IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/External/ImGui)
add_library(MofaiImGui STATIC
    ${MF_IMGUI_DIR}/imgui.cpp
    ${MF_IMGUI_DIR}/imgui_draw.cpp
    ${MF_IMGUI_DIR}/imgui_tables.cpp
    ${MF_IMGUI_DIR}/imgui_widgets.cpp
    ${MF_IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${MF_IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)
target_compile_features(MofaiImGui PUBLIC cxx_std_20)
target_include_directories(MofaiImGui PUBLIC ${MF_IMGUI_DIR})
target_link_libraries(MofaiImGui PUBLIC SDL3::SDL3)

add_library(MofaiUI STATIC
    Mofai/UI/ImGuiLayer.cpp
    Mofai/UI/UICanvas.cpp
)
mofai_configure_target(MofaiUI)
target_link_libraries(MofaiUI PUBLIC MofaiMath MofaiWindow MofaiImGui)

add_library(MofaiRuntime STATIC
    Mofai/Runtime/RuntimeApplication.cpp
    Mofai/Runtime/SceneRuntime.cpp
)
mofai_configure_target(MofaiRuntime)
target_link_libraries(MofaiRuntime PUBLIC
    MofaiAnimation
    MofaiApplication
    MofaiAssets
    MofaiAudio
    MofaiCore
    MofaiMath
    MofaiNavigation
    MofaiPhysics
    MofaiParticles
    MofaiProject
    MofaiRenderer
    MofaiResources
    MofaiScene
    MofaiUI
)

set(MF_EDITOR_ICON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/Mofai/Editor/Icons)
set(MF_EDITOR_ICON_FILES
    ${MF_EDITOR_ICON_DIR}/Audio.svg
    ${MF_EDITOR_ICON_DIR}/CodeFolder.svg
    ${MF_EDITOR_ICON_DIR}/Folder.svg
    ${MF_EDITOR_ICON_DIR}/Material.svg
    ${MF_EDITOR_ICON_DIR}/Mesh.svg
    ${MF_EDITOR_ICON_DIR}/OpenFolder.svg
    ${MF_EDITOR_ICON_DIR}/Script.svg
    ${MF_EDITOR_ICON_DIR}/Shader.svg
    ${MF_EDITOR_ICON_DIR}/Texture.svg
)
set(MF_EDITOR_ICON_SOURCE ${CMAKE_CURRENT_BINARY_DIR}/generated/EditorIconsGenerated.cpp)
add_custom_command(
    OUTPUT ${MF_EDITOR_ICON_SOURCE}
    COMMAND ${CMAKE_COMMAND}
        -DICON_DIR=${MF_EDITOR_ICON_DIR}
        -DOUTPUT=${MF_EDITOR_ICON_SOURCE}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedEditorIcons.cmake
    DEPENDS ${MF_EDITOR_ICON_FILES} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedEditorIcons.cmake
    VERBATIM
)

add_library(MofaiEditor STATIC
    Mofai/Editor/TransformGizmo.cpp
    Mofai/Editor/UndoHistory.cpp
    Mofai/Editor/ViewportPicking.cpp
    Mofai/Editor/TransformMath.cpp
    Mofai/Editor/MofaiTheme.cpp
    Mofai/Editor/EditorTheme.cpp
    Mofai/Editor/EditorCommands.cpp
    Mofai/Editor/EditorTimeline.cpp
    Mofai/Editor/EditorChrome.cpp
    Mofai/Editor/AssetBrowserModel.cpp
    Mofai/Editor/AssetIconCache.cpp
    Mofai/Editor/Editor.cpp
    Mofai/Editor/EditorCamera.cpp
    ${MF_EDITOR_ICON_SOURCE}
    Mofai/Editor/ActionMapPanel.cpp
    Mofai/Editor/AnimatorPanel.cpp
    Mofai/Editor/CinematicsPanel.cpp
    Mofai/Editor/GamePanel.cpp
    Mofai/Editor/GameProcess.cpp
    Mofai/Editor/AssetTreePanel.cpp
    Mofai/Editor/ViewportController.cpp
    Mofai/Editor/ViewportPanel.cpp
    Mofai/Editor/CameraDebug.cpp
    Mofai/Editor/ViewportRenderer.cpp
    Mofai/Editor/SceneHierarchyPanel.cpp
    Mofai/Editor/InspectorPanel.cpp
    Mofai/Editor/MaterialAuthoring.cpp
    Mofai/Editor/MaterialEditorPanel.cpp
    Mofai/Editor/ShaderAuthoring.cpp
    Mofai/Editor/ObjectCreationWindow.cpp
    Mofai/Editor/PrimitiveAssets.cpp
    Mofai/Editor/ProductionPanel.cpp
    Mofai/Editor/ProjectFolderBrowser.cpp
    Mofai/Editor/SceneSaveDialog.cpp
    Mofai/Editor/AssetsBrowserPanel.cpp
    Mofai/Editor/ConsolePanel.cpp
    Mofai/Editor/CodeEditorPanel.cpp
    Mofai/Editor/ProjectHub.cpp
    Mofai/Editor/ProjectSettingsPanel.cpp
    Mofai/Editor/AudioMixerPanel.cpp
    Mofai/Editor/ParticlePreviewPanel.cpp
    Mofai/Editor/NavigationPanel.cpp
    Mofai/Editor/TerrainPanel.cpp
    Mofai/Editor/UIEditorPanel.cpp
)
mofai_configure_target(MofaiEditor)
# PCH is worthwhile for the larger editor translation-unit set. The small
# subsystem libraries avoid regenerating the same precompiled header per module.
mofai_enable_pch(MofaiEditor)
target_include_directories(MofaiEditor PRIVATE
    ${MF_EXTERNAL_DIR}/nanosvg
    ${MF_EXTERNAL_DIR}/stb
)
target_link_libraries(MofaiEditor PUBLIC
    MofaiAssets
    MofaiCore
    MofaiMath
    MofaiNavigation
    MofaiProject
    MofaiRenderer
    MofaiRuntime
    MofaiTerrain
    MofaiScene
    MofaiScripting
    MofaiUI
)
target_link_libraries(MofaiEditor PRIVATE MofaiStbImage)

# Monolithic compatibility target. It aggregates every non-UI/non-editor engine
# subsystem for consumers of the original aggregate library, while modular
# targets above can be selected individually for smaller builds.
add_library(Mofai STATIC
    Mofai/PCH/pch.cpp
)
mofai_configure_target(Mofai)
target_include_directories(Mofai PUBLIC
    ${MF_ENGINE_INCLUDE_DIR}
    ${MF_EXTERNAL_DIR}/Assimp/include
    ${MF_EXTERNAL_DIR}/Bullet
    ${MF_EXTERNAL_DIR}/Catch2
    ${MF_EXTERNAL_DIR}/glad/include
    ${MF_EXTERNAL_DIR}/GLM
    ${MF_EXTERNAL_DIR}/ImGui
    ${MF_EXTERNAL_DIR}/OpenALSoft
    ${MF_EXTERNAL_DIR}/SDL3/include
    ${MF_EXTERNAL_DIR}/spdlog/include
    ${MF_EXTERNAL_DIR}/stb
)
target_link_libraries(Mofai PUBLIC
    MofaiAnimation
    MofaiApplication
    MofaiAssets
    MofaiAudio
    MofaiCore
    MofaiGraphics
    MofaiInput
    MofaiMath
    MofaiNavigation
    MofaiPhysics
    MofaiProject
    MofaiReflection
    MofaiRenderer
    MofaiResources
    MofaiScene
    MofaiTerrain
    MofaiScripting
    MofaiWindow
)

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/MofaiPackage.cmake)
