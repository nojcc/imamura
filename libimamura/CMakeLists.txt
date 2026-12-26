cmake_minimum_required(VERSION 3.26)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(libimamura VERSION 0.1.0 LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(LIBIMAMURA_TESTS "Build libimamura's tests" ${PROJECT_IS_TOP_LEVEL})
option(LIBIMAMURA_SAMPLE "Build libimamura's sample program" ${PROJECT_IS_TOP_LEVEL})
set(LIBIMAMURA_SANITIZER "" CACHE STRING "Sanitizer for libimamura and its tests, such as thread or address")

include(cmake/SDL3.cmake)

if(WIN32)
    set(LIBIMAMURA_SAVE_SYSTEM src/save/system_windows.cpp)
else()
    set(LIBIMAMURA_SAVE_SYSTEM src/save/system_posix.cpp)
endif()

add_library(libimamura STATIC
    src/applet/requests.cpp
    src/audio/audio.cpp
    src/audio/chip.cpp
    src/audio/filter.cpp
    src/audio/mixer.cpp
    src/audio/requests.cpp
    src/audio/resampler.cpp
    src/audio/reverb.cpp
    src/audio/samples.cpp
    src/audio/voice.cpp
    src/file/file.cpp
    src/graphics/commands.cpp
    src/graphics/copies.cpp
    src/graphics/device.cpp
    src/graphics/draw.cpp
    src/graphics/finish.cpp
    src/graphics/list.cpp
    src/graphics/metal.cpp
    src/graphics/pictures.cpp
    src/graphics/program.cpp
    src/graphics/requests.cpp
    src/graphics/screens.cpp
    src/graphics/settings.cpp
    src/graphics/shader_file.cpp
    src/graphics/vertices.cpp
    src/graphics/work.cpp
    src/image/image.cpp
    src/image/sha256.cpp
    src/input/input.cpp
    src/input/map.cpp
    src/input/motion.cpp
    src/keyboard/keyboard.cpp
    src/keyboard/letters.cpp
    src/keyboard/panel.cpp
    src/memory/memory.cpp
    src/os/handles.cpp
    src/os/light.cpp
    src/os/scheduler.cpp
    src/record/record.cpp
    src/save/disk.cpp
    src/save/requests.cpp
    src/save/save.cpp
    ${LIBIMAMURA_SAVE_SYSTEM}
    src/storage/storage.cpp
    src/system/system.cpp
    src/time/time.cpp
    src/video/texture.cpp
    src/video/window.cpp
)
set_target_properties(libimamura PROPERTIES
    OUTPUT_NAME imamura
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)
target_include_directories(libimamura PUBLIC include PRIVATE src)
target_link_libraries(libimamura PRIVATE SDL3::SDL3-static)
if(MSVC)
    target_compile_options(libimamura PRIVATE /W4)
else()
    target_compile_options(libimamura PRIVATE -Wall -Wextra)
endif()
if(LIBIMAMURA_SANITIZER)
    target_compile_options(libimamura PUBLIC -fsanitize=${LIBIMAMURA_SANITIZER} -g)
    target_link_options(libimamura PUBLIC -fsanitize=${LIBIMAMURA_SANITIZER})
    # The sanitizers miss an index just past the end of a string or vector that has reserved more memory than it uses.
    # The standard library's own checks do not: the first setting is for Clang's library, the second for GCC's.
    target_compile_definitions(libimamura PUBLIC
        _LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE _GLIBCXX_ASSERTIONS)
endif()

if(LIBIMAMURA_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(LIBIMAMURA_SAMPLE)
    add_subdirectory(sample)
endif()
