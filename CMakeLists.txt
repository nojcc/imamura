cmake_minimum_required(VERSION 3.26)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Imamura VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(NOT EXISTS "${CMAKE_SOURCE_DIR}/mm3d-decomp/include/global.h")
    message(FATAL_ERROR "mm3d-decomp is missing; run: git submodule update --init")
endif()

include(CMake/Platform.cmake)

add_executable(imamura src/main.cpp ${IMAMURA_PLATFORM_SOURCES})
target_include_directories(imamura PRIVATE src)
target_compile_definitions(imamura PRIVATE IMAMURA_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(imamura PRIVATE /W4)
else()
    target_compile_options(imamura PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_test(NAME version COMMAND imamura --version)
set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "Imamura ${PROJECT_VERSION}")

add_executable(compat_test tests/compat_test.cpp)
target_include_directories(compat_test PRIVATE src)
add_test(NAME compat COMMAND compat_test)

# compile-report prints how much of the decompilation's matched code compiles.
find_package(Python3 3.9 COMPONENTS Interpreter)
if(Python3_FOUND)
    add_custom_target(compile-report
        COMMAND Python3::Interpreter "${CMAKE_SOURCE_DIR}/tools/compile_report.py"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        USES_TERMINAL
        VERBATIM)
endif()
