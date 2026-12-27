include(CMakePackageConfigHelpers)
include(GNUInstallDirs)

option(MOFAI_INSTALL_SDK "Install the Mofai precompiled Runtime SDK and CMake package config" ON)

# Topological dependency order for static linking Mofai::Runtime (caller before callee).
set(MOFAI_RUNTIME_DEP_TARGETS
    MofaiApplication
    MofaiInput
    MofaiAudio
    OpenAL::OpenAL
    MofaiNavigation
    MofaiPhysics
    BulletDynamics
    BulletCollision
    LinearMath
    MofaiParticles
    MofaiTerrain
    MofaiReflection
    MofaiScripting
    MofaiProject
    MofaiRenderer
    MofaiGraphics
    glad_gl_core_33
    MofaiResources
    MofaiAnimation
    MofaiStbImage
    assimp::assimp
    MofaiScene
    MofaiAssets
    MofaiUI
    MofaiWindow
    MofaiCore
    spdlog::spdlog
    MofaiImGui
    SDL3::SDL3
)

# Resolve archive filenames matching the built static libraries.
function(_mofai_resolve_archive_name target out_var)
    if(WIN32 AND MSVC)
        set(_prefix "")
        set(_suffix ".lib")
    else()
        set(_prefix "lib")
        set(_suffix ".a")
    endif()
    get_target_property(_aliased ${target} ALIASED_TARGET)
    if(_aliased)
        set(_real "${_aliased}")
    else()
        set(_real "${target}")
    endif()
    get_target_property(_out_name ${_real} OUTPUT_NAME)
    if(NOT _out_name)
        set(_out_name "${_real}")
    endif()
    set(${out_var} "${_prefix}${_out_name}${_suffix}" PARENT_SCOPE)
endfunction()

set(MOFAI_BUILD_CMAKE_DIR "${CMAKE_BINARY_DIR}/cmake/Mofai")

# Generate a build-tree MofaiConfig.cmake so source builds also support
# find_package(Mofai REQUIRED) without copying static libraries.
set(_mofai_gen_dep_files "")
foreach(_dep IN LISTS MOFAI_RUNTIME_DEP_TARGETS)
    list(APPEND _mofai_gen_dep_files "$<TARGET_FILE:${_dep}>")
endforeach()
string(REPLACE ";" ";" _mofai_gen_dep_files_joined "${_mofai_gen_dep_files}")

file(GENERATE
    OUTPUT "${MOFAI_BUILD_CMAKE_DIR}/MofaiConfig.cmake"
    CONTENT "
cmake_minimum_required(VERSION 3.22)

include(CMakeFindDependencyMacro)
find_dependency(Threads REQUIRED)
find_dependency(ZLIB REQUIRED)

set(MOFAI_VERSION \"${MOFAI_ENGINE_VERSION_STRING}\")
set(MOFAI_VERSION_STRING \"${MOFAI_ENGINE_VERSION_STRING}\")
set(MOFAI_VERSION_MAJOR ${MOFAI_ENGINE_VERSION_MAJOR})
set(MOFAI_VERSION_MINOR ${MOFAI_ENGINE_VERSION_MINOR})
set(MOFAI_VERSION_PATCH ${MOFAI_ENGINE_VERSION_PATCH})

set(MOFAI_INCLUDE_DIR \"${MF_ENGINE_INCLUDE_DIR}\")
set(MOFAI_GENERATED_INCLUDE_DIR \"${MF_GENERATED_INCLUDE_DIR}\")
set(MOFAI_GLM_INCLUDE_DIR \"${MF_EXTERNAL_DIR}/GLM\")
set(MOFAI_INCLUDE_DIRS
    \"\${MOFAI_INCLUDE_DIR}\"
    \"\${MOFAI_GENERATED_INCLUDE_DIR}\"
    \"\${MOFAI_GLM_INCLUDE_DIR}\"
)
set(MOFAI_SDK_DIR \"${MOFAI_BUILD_CMAKE_DIR}\")

set(_mofai_platform_libs \"\")
if(WIN32)
    set(_mofai_platform_defs MF_PLATFORM_WINDOWS)
    list(APPEND _mofai_platform_libs opengl32 winmm version imm32 setupapi ole32 oleaut32 uuid shell32 user32 gdi32 advapi32)
elseif(UNIX AND NOT APPLE)
    set(_mofai_platform_defs MF_PLATFORM_LINUX)
    find_library(_mofai_atomic_lib atomic)
    if(_mofai_atomic_lib)
        list(APPEND _mofai_platform_libs \"\${_mofai_atomic_lib}\")
    endif()
    list(APPEND _mofai_platform_libs \${CMAKE_DL_LIBS} m rt)
elseif(APPLE)
    set(_mofai_platform_defs MF_PLATFORM_MACOS)
    list(APPEND _mofai_platform_libs \${CMAKE_DL_LIBS} m)
endif()

set(_mofai_runtime_archive \"$<TARGET_FILE:MofaiRuntime>\")
set(_mofai_runtime_dep_archives \"${_mofai_gen_dep_files_joined}\")

if(NOT TARGET Mofai::Runtime)
    add_library(Mofai::Runtime STATIC IMPORTED)
    set_target_properties(Mofai::Runtime PROPERTIES
        IMPORTED_LOCATION \"\${_mofai_runtime_archive}\"
        INTERFACE_COMPILE_FEATURES cxx_std_20
        INTERFACE_INCLUDE_DIRECTORIES \"\${MOFAI_INCLUDE_DIRS}\"
        INTERFACE_COMPILE_DEFINITIONS \"\${_mofai_platform_defs}\"
        INTERFACE_LINK_LIBRARIES \"\${_mofai_runtime_dep_archives};ZLIB::ZLIB;Threads::Threads;\${_mofai_platform_libs}\"
    )
endif()

if(NOT TARGET Mofai::MofaiRuntime)
    add_library(Mofai::MofaiRuntime ALIAS Mofai::Runtime)
endif()

unset(_mofai_platform_libs)
unset(_mofai_platform_defs)
unset(_mofai_atomic_lib)
unset(_mofai_runtime_archive)
unset(_mofai_runtime_dep_archives)

set(Mofai_FOUND TRUE)
"
)

write_basic_package_version_file(
    "${MOFAI_BUILD_CMAKE_DIR}/MofaiConfigVersion.cmake"
    VERSION "${MOFAI_ENGINE_VERSION_STRING}"
    COMPATIBILITY SameMinorVersion
)

# Expose the build-tree SDK config directory to MofaiProject so projects generated
# during source-tree development automatically locate the precompiled SDK.
target_compile_definitions(MofaiProject PRIVATE "MF_ENGINE_SDK_DIR=\"${MOFAI_BUILD_CMAKE_DIR}\"")

if(MOFAI_INSTALL_SDK)
    set(MOFAI_INSTALL_INCLUDE_DIR "${CMAKE_INSTALL_INCLUDEDIR}/mofai")
    set(MOFAI_INSTALL_GLM_INCLUDE_DIR "${CMAKE_INSTALL_INCLUDEDIR}/mofai/third_party")
    set(MOFAI_INSTALL_LIB_DIR "${CMAKE_INSTALL_LIBDIR}/mofai")
    set(MOFAI_INSTALL_CMAKE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/Mofai")

    # Public runtime/engine headers (excluding Editor headers which pull in ImGui internals).
    install(DIRECTORY "${MF_ENGINE_INCLUDE_DIR}/"
        DESTINATION "${MOFAI_INSTALL_INCLUDE_DIR}"
        FILES_MATCHING
            PATTERN "*.h"
            PATTERN "*.hpp"
            PATTERN "*.inl"
            PATTERN "Editor" EXCLUDE
    )

    # Generated engine version header.
    install(FILES "${MF_GENERATED_INCLUDE_DIR}/Core/EngineVersionConfig.h"
        DESTINATION "${MOFAI_INSTALL_INCLUDE_DIR}/Core"
    )

    # GLM headers required by Mofai public math/scene/renderer headers.
    install(DIRECTORY "${MF_EXTERNAL_DIR}/GLM/glm"
        DESTINATION "${MOFAI_INSTALL_GLM_INCLUDE_DIR}"
    )

    # Precompiled Mofai Runtime and transitive third-party static libraries.
    _mofai_resolve_archive_name(MofaiRuntime MOFAI_RUNTIME_ARCHIVE_NAME)
    set(MOFAI_RUNTIME_DEP_ARCHIVE_NAMES "")
    set(_mofai_install_archive_files "$<TARGET_FILE:MofaiRuntime>")
    foreach(_dep IN LISTS MOFAI_RUNTIME_DEP_TARGETS)
        _mofai_resolve_archive_name(${_dep} _dep_archive_name)
        list(APPEND MOFAI_RUNTIME_DEP_ARCHIVE_NAMES "${_dep_archive_name}")
        list(APPEND _mofai_install_archive_files "$<TARGET_FILE:${_dep}>")
    endforeach()

    install(FILES ${_mofai_install_archive_files}
        DESTINATION "${MOFAI_INSTALL_LIB_DIR}"
    )

    if(WIN32)
        set(MOFAI_HEADER_TOOL_NAME "MofaiHeaderTool.exe")
    else()
        set(MOFAI_HEADER_TOOL_NAME "MofaiHeaderTool")
    endif()

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/MofaiConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/install/MofaiConfig.cmake"
        INSTALL_DESTINATION "${MOFAI_INSTALL_CMAKE_DIR}"
        PATH_VARS
            MOFAI_INSTALL_INCLUDE_DIR
            MOFAI_INSTALL_GLM_INCLUDE_DIR
            MOFAI_INSTALL_LIB_DIR
            CMAKE_INSTALL_BINDIR
    )

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/install/MofaiConfigVersion.cmake"
        VERSION "${MOFAI_ENGINE_VERSION_STRING}"
        COMPATIBILITY SameMinorVersion
    )

    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/install/MofaiConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/install/MofaiConfigVersion.cmake"
        DESTINATION "${MOFAI_INSTALL_CMAKE_DIR}"
    )
endif()
