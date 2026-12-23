# Selects the sources in src/platform/<name> for the system being built for.
# A platform is supported when its directory implements src/platform/platform.h.

if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(IMAMURA_PLATFORM "macos")
else()
    string(TOLOWER "${CMAKE_SYSTEM_NAME}" IMAMURA_PLATFORM)
endif()

set(IMAMURA_PLATFORM_DIR "${CMAKE_SOURCE_DIR}/src/platform/${IMAMURA_PLATFORM}")
if(NOT IS_DIRECTORY "${IMAMURA_PLATFORM_DIR}")
    message(FATAL_ERROR "${CMAKE_SYSTEM_NAME} is not supported: src/platform/${IMAMURA_PLATFORM} does not exist")
endif()

file(GLOB IMAMURA_PLATFORM_SOURCES CONFIGURE_DEPENDS "${IMAMURA_PLATFORM_DIR}/*.cpp")
