add_executable(MofaiTests
    AssetCatalogTests.cpp
    AssetDatabaseTests.cpp
    AssetRegistryTests.cpp
    CoreTests.cpp
    ECSTests.cpp
    MathTests.cpp
    NavigationTests.cpp
    ParticleTests.cpp
    ProjectFileTests.cpp
    ProjectManagerTests.cpp
    ProjectWorkflowTests.cpp
    RendererTests.cpp
    SceneTests.cpp
    TerrainTests.cpp
    SceneSerializationTests.cpp
    ReflectionTests.cpp
)

if(MF_CLANG_EXECUTABLE)
    mofai_generate_reflection(MofaiTests HEADERS ReflectedFixture.h)
    target_compile_definitions(MofaiTests PRIVATE MF_HAS_GENERATED_REFLECTION=1)
endif()

target_link_libraries(MofaiTests PRIVATE
    MofaiAssets
    MofaiCore
    MofaiMath
    MofaiNavigation
    MofaiParticles
    MofaiProject
    MofaiReflection
    MofaiRenderer
    MofaiScene
    MofaiScripting
    MofaiTerrain
    Catch2::Catch2WithMain
)
target_include_directories(MofaiTests PRIVATE
    ${CMAKE_SOURCE_DIR}/Engine/Mofai
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_compile_definitions(MofaiTests PRIVATE
    "MF_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\""
    "MF_HEADER_TOOL_EXE=\"$<TARGET_FILE:MofaiHeaderTool>\""
)
add_test(NAME MofaiTests COMMAND MofaiTests)

add_executable(MofaiEditorTests CameraTests.cpp EditorTests.cpp MaterialPipelineTests.cpp ModelImportTests.cpp NewEditorWorkspacesTests.cpp ProjectWorkflowEditorTests.cpp SceneEditingTests.cpp TransformMathTests.cpp ViewportPickingTests.cpp TransformGizmoTests.cpp WorkflowFeaturesTests.cpp)
target_link_libraries(MofaiEditorTests PRIVATE MofaiEditor Catch2::Catch2WithMain)
target_include_directories(MofaiEditorTests PRIVATE ${CMAKE_SOURCE_DIR}/Engine/Mofai)
target_compile_definitions(MofaiEditorTests PRIVATE
    "MF_ASSIMP_MODELS_DIR=\"${CMAKE_SOURCE_DIR}/Engine/External/Assimp/test/models\""
)
add_test(NAME MofaiEditorTests COMMAND MofaiEditorTests)

add_executable(MofaiGraphicsTests GraphicsTests.cpp GizmoGraphicsTests.cpp LightingGraphicsTests.cpp MaterialPipelineGraphicsTests.cpp)
target_link_libraries(MofaiGraphicsTests PRIVATE MofaiEditor Catch2::Catch2WithMain)
target_include_directories(MofaiGraphicsTests PRIVATE ${CMAKE_SOURCE_DIR}/Engine/Mofai)
target_compile_definitions(MofaiGraphicsTests PRIVATE
    "MF_TEST_ASSET_DIR=\"${CMAKE_SOURCE_DIR}/Sandbox/assets\""
    "MF_TEST_DEMO_DIR=\"${CMAKE_SOURCE_DIR}/Games/OrbitDemo/Project\""
)

add_test(NAME MofaiGraphicsTests COMMAND MofaiGraphicsTests)
set_tests_properties(MofaiGraphicsTests PROPERTIES SKIP_RETURN_CODE 4)

add_executable(MofaiRuntimeTests RuntimeTests.cpp ActionMapTests.cpp GameplayPhysicsTests.cpp)
target_link_libraries(MofaiRuntimeTests PRIVATE MofaiRuntime Catch2::Catch2WithMain)
target_compile_definitions(MofaiRuntimeTests PRIVATE
    "MF_DEMO_PROJECT_DIR=\"${CMAKE_SOURCE_DIR}/Games/OrbitDemo/Project\""
)
add_test(NAME MofaiRuntimeTests COMMAND MofaiRuntimeTests)
set_tests_properties(MofaiRuntimeTests PROPERTIES ENVIRONMENT "ALSOFT_DRIVERS=null")
