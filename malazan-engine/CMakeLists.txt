cmake_minimum_required(VERSION 3.20)
project(MalazanEngine VERSION 0.6.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MALAZAN_HEADLESS_ONLY "Build headless tactical logic runner without SDL3" OFF)
option(MALAZAN_BUILD_TESTS "Build doctest CTest suite" ON)

if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -O2)
endif()

file(GLOB_RECURSE SOURCES "src/*.cpp")
add_executable(darujhistan_slice ${SOURCES})
target_include_directories(darujhistan_slice PRIVATE include)
target_compile_definitions(darujhistan_slice PRIVATE MALAZAN_ENGINE_VERSION="${PROJECT_VERSION}")

if(MALAZAN_HEADLESS_ONLY)
    target_compile_definitions(darujhistan_slice PRIVATE MALAZAN_HEADLESS_ONLY)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL3 REQUIRED sdl3)
    target_include_directories(darujhistan_slice PRIVATE ${SDL3_INCLUDE_DIRS})
    target_link_libraries(darujhistan_slice PRIVATE ${SDL3_LIBRARIES})

    # 可选启用 SDL3_ttf 原生 UTF-8 中文 TrueType 渲染（无此库时自动降级到内置 8x8 点阵字库）
    pkg_check_modules(SDL3_TTF sdl3-ttf)
    if(SDL3_TTF_FOUND)
        message(STATUS "SDL3_ttf found: Native UTF-8 CJK GUI rendering ENABLED")
        target_compile_definitions(darujhistan_slice PRIVATE MALAZAN_HAS_SDL3_TTF)
        target_include_directories(darujhistan_slice PRIVATE ${SDL3_TTF_INCLUDE_DIRS})
        target_link_libraries(darujhistan_slice PRIVATE ${SDL3_TTF_LIBRARIES})
    else()
        message(STATUS "SDL3_ttf not found: Using built-in 8x8 bitmap font fallback (install libsdl3-ttf-dev for native CJK GUI)")
    endif()
endif()

add_custom_command(TARGET darujhistan_slice POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets
        $<TARGET_FILE_DIR:darujhistan_slice>/assets
)

if(MALAZAN_BUILD_TESTS)
    enable_testing()
    add_executable(malazan_tests
        tests/test_main.cpp
        tests/test_core_systems.cpp
        tests/test_combat_and_world.cpp
        tests/test_story_and_saveload.cpp
        tests/test_e2e_playthrough.cpp
    )
    target_include_directories(malazan_tests PRIVATE include third_party)
    target_compile_definitions(malazan_tests PRIVATE MALAZAN_HEADLESS_ONLY MALAZAN_ENGINE_VERSION="${PROJECT_VERSION}")

    add_test(NAME core_systems COMMAND malazan_tests -sf=*test_core_systems.cpp)
    add_test(NAME combat_and_world COMMAND malazan_tests -sf=*test_combat_and_world.cpp)
    add_test(NAME story_and_saveload COMMAND malazan_tests -sf=*test_story_and_saveload.cpp)
    add_test(NAME e2e_playthrough COMMAND malazan_tests -sf=*test_e2e_playthrough.cpp)
    set_tests_properties(core_systems combat_and_world story_and_saveload e2e_playthrough
        PROPERTIES
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            ENVIRONMENT "MALAZAN_SAVE_DIR=${CMAKE_CURRENT_BINARY_DIR}/test_saves"
    )
endif()
