cmake_minimum_required(VERSION 3.26)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Imamura VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(NOT EXISTS "${CMAKE_SOURCE_DIR}/mm3d-decomp/include/global.h")
    message(FATAL_ERROR "mm3d-decomp is missing; run: git submodule update --init")
endif()

find_package(Python3 3.9 REQUIRED COMPONENTS Interpreter)

set(LIBIMAMURA_TESTS ON CACHE BOOL "Build libimamura's tests")
set(LIBIMAMURA_SAMPLE ON CACHE BOOL "Build libimamura's sample program")
enable_testing()
add_subdirectory(libimamura)

# Without it, the bindings and the tests build on a system src/platform does not support yet.
option(IMAMURA_PROGRAM "Build the program itself" ON)
if(IMAMURA_PROGRAM)
    include(CMake/Platform.cmake)
    add_executable(imamura src/main.cpp ${IMAMURA_PLATFORM_SOURCES})
    target_link_libraries(imamura PRIVATE assets)
    target_compile_definitions(imamura PRIVATE IMAMURA_VERSION="${PROJECT_VERSION}")
    if(MSVC)
        target_compile_options(imamura PRIVATE /W4)
    else()
        target_compile_options(imamura PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME imamura.version COMMAND imamura --version)
    set_tests_properties(imamura.version PROPERTIES PASS_REGULAR_EXPRESSION "Imamura ${PROJECT_VERSION}")
    add_test(NAME imamura.usage COMMAND imamura --game)
    set_tests_properties(imamura.usage PROPERTIES PASS_REGULAR_EXPRESSION "usage: imamura")
    # A folder like the one imamura_extract makes, with one small file
    set(IMAMURA_TEST_GAME "${CMAKE_CURRENT_BINARY_DIR}/made_up_game")
    file(WRITE "${IMAMURA_TEST_GAME}/manifest.txt" "imamura-game 2\nus-1.1\n4 /made.up\n")
    file(WRITE "${IMAMURA_TEST_GAME}/romfs/made.up" "text")
    add_test(NAME imamura.folder COMMAND imamura --game "${IMAMURA_TEST_GAME}")
    set_tests_properties(imamura.folder PROPERTIES PASS_REGULAR_EXPRESSION "does not run the game yet")
    add_test(NAME imamura.no_folder COMMAND imamura --game no_such_folder)
    set_tests_properties(imamura.no_folder PROPERTIES PASS_REGULAR_EXPRESSION
        "does not hold the game's files.*imamura_extract --output \"no_such_folder\" IMAGE")
endif()

# What reads the game's own formats, and the programs that read the player's copy, show it and play it.
add_library(assets STATIC src/assets/archive.cpp src/assets/compression.cpp src/assets/extract.cpp
    src/assets/material_animation.cpp src/assets/model.cpp src/assets/scene.cpp src/assets/stream.cpp
    src/assets/textures.cpp src/assets/version.cpp src/assets/vertex_colors.cpp)
target_include_directories(assets PUBLIC src)
target_link_libraries(assets PUBLIC libimamura)
add_executable(imamura_extract src/extract/main.cpp)
target_link_libraries(imamura_extract PRIVATE assets)
add_library(drawing STATIC src/drawing/canvas.cpp)
target_include_directories(drawing PUBLIC src)
target_link_libraries(drawing PRIVATE libimamura) # for the options of LIBIMAMURA_SANITIZER
add_library(viewer STATIC src/viewer/collection.cpp src/viewer/viewer.cpp)
target_link_libraries(viewer PUBLIC assets drawing)
add_executable(imamura_textures src/viewer/main.cpp)
target_link_libraries(imamura_textures PRIVATE viewer)
add_library(models STATIC src/models/animation.cpp src/models/commands.cpp src/models/picture.cpp
    src/models/viewer.cpp)
target_link_libraries(models PUBLIC assets)
add_executable(imamura_models src/models/main.cpp)
target_link_libraries(imamura_models PRIVATE models)
add_library(scenes STATIC src/scenes/animation.cpp src/scenes/light.cpp src/scenes/moon.cpp src/scenes/sky.cpp
    src/scenes/viewer.cpp)
target_link_libraries(scenes PUBLIC models drawing)
add_executable(imamura_scenes src/scenes/main.cpp)
target_link_libraries(imamura_scenes PRIVATE scenes)
add_library(sounds STATIC src/sounds/player.cpp src/sounds/playlist.cpp src/sounds/viewer.cpp)
target_link_libraries(sounds PUBLIC assets drawing)
add_executable(imamura_sounds src/sounds/main.cpp)
target_link_libraries(imamura_sounds PRIVATE sounds)
foreach(target assets drawing viewer models scenes sounds imamura_extract imamura_textures imamura_models
        imamura_scenes imamura_sounds)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endforeach()

# The 3DS system calls the game makes itself.
add_library(compat OBJECT src/compat/system_calls.cpp)
target_include_directories(compat PUBLIC src)
target_link_libraries(compat PUBLIC libimamura)

# The table of the 3DS functions the game calls. The build fails when one of them has no binding.
set(IMAMURA_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
add_custom_command(
    OUTPUT "${IMAMURA_GENERATED_DIR}/function_table.inc" "${IMAMURA_GENERATED_DIR}/game_names.inc"
           "${IMAMURA_GENERATED_DIR}/stand_ins.inc"
    COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/bindings.py"
            --output "${IMAMURA_GENERATED_DIR}"
    DEPENDS tools/bindings.py src/bindings/functions.csv src/bindings/game_calls.cpp src/bindings/graphics_calls.cpp
            docs/3ds_functions.csv
            mm3d-decomp/config/us/functions.csv mm3d-decomp/config/us/matched.csv mm3d-decomp/symbols/functions.csv
    VERBATIM)
add_library(bindings STATIC src/bindings/bindings.cpp src/bindings/files.cpp src/bindings/game_calls.cpp
    src/bindings/graphics_allocator.cpp src/bindings/graphics_calls.cpp src/bindings/stand_ins.cpp
    "${IMAMURA_GENERATED_DIR}/function_table.inc" "${IMAMURA_GENERATED_DIR}/game_names.inc"
    "${IMAMURA_GENERATED_DIR}/stand_ins.inc")
target_include_directories(bindings PUBLIC src PRIVATE "${IMAMURA_GENERATED_DIR}")
target_link_libraries(bindings PUBLIC libimamura compat)

# Checks the layout of the game's structures while compiling. Nothing links it.
set(IMAMURA_LAYOUT_OPTIONS -include "${CMAKE_SOURCE_DIR}/src/compat/decomp.h" -fsigned-char -fno-rtti -fno-exceptions
    -Wno-invalid-offsetof)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    list(APPEND IMAMURA_LAYOUT_OPTIONS -Wno-return-type-c-linkage -Wno-deprecated-volatile)
endif()
add_library(layouts OBJECT src/bindings/layouts.cpp)
target_include_directories(layouts PRIVATE src mm3d-decomp/include)
target_link_libraries(layouts PRIVATE libimamura)
target_compile_options(layouts PRIVATE ${IMAMURA_LAYOUT_OPTIONS})
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    # The same checks with the 3DS's 4-byte pointers
    add_test(NAME layouts_3ds
        COMMAND "${CMAKE_CXX_COMPILER}" --target=armv6k-none-eabi -std=c++20 -fsyntax-only ${IMAMURA_LAYOUT_OPTIONS}
                -I "${CMAKE_SOURCE_DIR}/src" -I "${CMAKE_SOURCE_DIR}/libimamura/include"
                -I "${CMAKE_SOURCE_DIR}/mm3d-decomp/include" "${CMAKE_SOURCE_DIR}/src/bindings/layouts.cpp")
endif()

add_executable(compat_test tests/compat_test.cpp $<TARGET_OBJECTS:compat>)
target_link_libraries(compat_test PRIVATE compat)
add_test(NAME compat COMMAND compat_test)

add_executable(bindings_test tests/bindings_test.cpp)
target_include_directories(bindings_test PRIVATE "${IMAMURA_GENERATED_DIR}")
target_link_libraries(bindings_test PRIVATE bindings)
add_test(NAME bindings COMMAND bindings_test)

add_executable(headers_test tests/headers_test.cpp)
target_include_directories(headers_test PRIVATE mm3d-decomp/include)
target_link_libraries(headers_test PRIVATE libimamura)
add_test(NAME headers COMMAND headers_test)

add_subdirectory(tests/assets)
add_subdirectory(tests/game)
add_subdirectory(tests/models)
add_subdirectory(tests/scenes)
add_subdirectory(tests/sounds)
add_subdirectory(tests/viewer)

add_test(NAME bindings_check
    COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tests/bindings_check_test.py")
add_test(NAME check_game_files
    COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tests/check_game_files_test.py")

# compile-report prints how much of the decompilation's matched code compiles.
add_custom_target(compile-report
    COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/compile_report.py"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    USES_TERMINAL
    VERBATIM)
