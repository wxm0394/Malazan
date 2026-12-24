cmake_minimum_required(VERSION 3.20)
project(malazan_3d VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MALAZAN3D_BUILD_APP "Build the Vulkan 1.2 + SDL3 3D interactive executable" ON)
option(MALAZAN3D_BUILD_TESTS "Build headless CPU/math/SPIR-V unit tests" ON)

find_package(glm QUIET)
if(NOT glm_FOUND)
    find_path(GLM_INCLUDE_DIR glm/glm.hpp)
    if(GLM_INCLUDE_DIR)
        add_library(glm::glm INTERFACE IMPORTED)
        set_target_properties(glm::glm PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${GLM_INCLUDE_DIR}")
    else()
        include(FetchContent)
        FetchContent_Declare(
            glm
            GIT_REPOSITORY https://github.com/g-truc/glm.git
            GIT_TAG 1.0.1
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(glm)
    endif()
endif()

find_program(GLSLC_EXECUTABLE NAMES glslc)
find_program(GLSLANG_VALIDATOR_EXECUTABLE NAMES glslangValidator)

if(NOT GLSLC_EXECUTABLE AND NOT GLSLANG_VALIDATOR_EXECUTABLE)
    message(FATAL_ERROR "Neither glslc nor glslangValidator found. Install glslang-tools (Debian/Kali), glslang (Homebrew), or Vulkan SDK.")
endif()

set(SHADER_SOURCES
    shaders/shadow.vert
    shaders/sky.frag
    shaders/pbr_scene.vert
    shaders/pbr_scene.frag
    shaders/magic_particles.comp
    shaders/magic_particles.vert
    shaders/magic_particles.frag
    shaders/fullscreen.vert
    shaders/bloom_bright.frag
    shaders/bloom_blur.frag
    shaders/tonemap.frag
)

set(SHADER_BIN_DIR "${CMAKE_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_BIN_DIR}")
set(COMPILED_SHADERS)

foreach(SHADER_REL ${SHADER_SOURCES})
    get_filename_component(SHADER_NAME "${SHADER_REL}" NAME)
    set(SHADER_SRC "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER_REL}")
    set(SHADER_SPV "${SHADER_BIN_DIR}/${SHADER_NAME}.spv")

    if(GLSLANG_VALIDATOR_EXECUTABLE)
        add_custom_command(
            OUTPUT "${SHADER_SPV}"
            COMMAND "${GLSLANG_VALIDATOR_EXECUTABLE}" --target-env vulkan1.2 -V "${SHADER_SRC}" -o "${SHADER_SPV}"
            DEPENDS "${SHADER_SRC}"
            COMMENT "Compiling GLSL -> SPIR-V (Vulkan 1.2): ${SHADER_NAME}"
            VERBATIM
        )
    else()
        add_custom_command(
            OUTPUT "${SHADER_SPV}"
            COMMAND "${GLSLC_EXECUTABLE}" --target-env=vulkan1.2 "${SHADER_SRC}" -o "${SHADER_SPV}"
            DEPENDS "${SHADER_SRC}"
            COMMENT "Compiling GLSL -> SPIR-V (Vulkan 1.2): ${SHADER_NAME}"
            VERBATIM
        )
    endif()
    list(APPEND COMPILED_SHADERS "${SHADER_SPV}")
endforeach()

add_custom_target(malazan3d_shaders ALL DEPENDS ${COMPILED_SHADERS})

add_library(malazan3d_core STATIC
    src/assets/GltfLoader.cpp
    src/assets/ProceduralTextures.cpp
    src/audio/CombatAudio.cpp
    src/rpg/FirstPersonCombat.cpp
    src/scene/Camera.cpp
    src/scene/ProceduralMesh.cpp
    src/tactical/TacticalBridge.cpp
)
target_include_directories(malazan3d_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../malazan-engine/include"
)
target_include_directories(malazan3d_core SYSTEM PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
)
target_link_libraries(malazan3d_core PUBLIC glm::glm)
target_compile_definitions(malazan3d_core PUBLIC
    GLM_FORCE_RADIANS
    GLM_FORCE_DEPTH_ZERO_TO_ONE
    MALAZAN_HEADLESS_ONLY
)

if(MSVC)
    target_compile_options(malazan3d_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(malazan3d_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(MALAZAN3D_BUILD_APP)
    find_package(Vulkan REQUIRED)

    find_package(SDL3 QUIET)
    if(NOT SDL3_FOUND)
        find_package(PkgConfig QUIET)
        if(PKG_CONFIG_FOUND)
            pkg_check_modules(SDL3_PKG IMPORTED_TARGET sdl3)
        endif()
    endif()

    if(NOT SDL3_FOUND AND NOT TARGET PkgConfig::SDL3_PKG)
        message(FATAL_ERROR "SDL3 not found. Install libsdl3-dev / brew install sdl3 or set CMAKE_PREFIX_PATH / PKG_CONFIG_PATH.")
    endif()

    add_executable(malazan3d_demo
        src/main.cpp
        src/audio/SdlCombatAudio.cpp
        src/rhi/VulkanContext.cpp
    )
    add_dependencies(malazan3d_demo malazan3d_shaders)
    target_link_libraries(malazan3d_demo PRIVATE malazan3d_core Vulkan::Vulkan)
    if(SDL3_FOUND)
        target_link_libraries(malazan3d_demo PRIVATE SDL3::SDL3)
    else()
        target_link_libraries(malazan3d_demo PRIVATE PkgConfig::SDL3_PKG)
    endif()

    if(MSVC)
        target_compile_options(malazan3d_demo PRIVATE /W4 /utf-8)
    else()
        target_compile_options(malazan3d_demo PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(MALAZAN3D_BUILD_TESTS)
    enable_testing()
    add_executable(malazan3d_tests tests/test_malazan3d.cpp)
    add_dependencies(malazan3d_tests malazan3d_shaders)
    target_link_libraries(malazan3d_tests PRIVATE malazan3d_core)
    target_compile_definitions(malazan3d_tests PRIVATE MALAZAN3D_SHADER_BIN_DIR="${SHADER_BIN_DIR}")
    if(MSVC)
        target_compile_options(malazan3d_tests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(malazan3d_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME malazan3d_core_and_spirv COMMAND malazan3d_tests WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif()
