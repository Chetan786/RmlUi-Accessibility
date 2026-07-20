cmake_minimum_required(VERSION 3.25)

project(LEGE
    VERSION 0.1.0
    DESCRIPTION "Lower Elements Game Engine"
    LANGUAGES CXX
)

# CPM normally downloads dependencies.  Opt in to its find_package() pass first
# so a compatible SDL3 installation can be reused when one is already present.
set(CPM_USE_LOCAL_PACKAGES ON CACHE BOOL "Prefer locally installed CMake packages")
include(cmake/CPM.cmake)

CPMAddPackage(
    NAME SDL3
    VERSION 3.4.12
    GITHUB_REPOSITORY libsdl-org/SDL
    GIT_TAG release-3.4.12
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGUMENTS CONFIG
    OPTIONS
        "SDL_SHARED OFF"
        "SDL_STATIC ON"
        "SDL_TEST_LIBRARY OFF"
        "SDL_TESTS OFF"
        "SDL_EXAMPLES OFF"
        "SDL_INSTALL OFF"
        # Keep X11 window creation available without requiring the optional
        # Xcursor, Xrandr, and Xss development packages on minimal Linux build
        # hosts. These optional features are not needed to create a window.
        "SDL_X11_XCURSOR OFF"
        "SDL_X11_XRANDR OFF"
        "SDL_X11_XSCRNSAVER OFF"
)

if(NOT TARGET SDL3::SDL3)
    message(FATAL_ERROR "SDL3 did not provide the expected SDL3::SDL3 target")
endif()

add_executable(lege)
add_executable(LEGE::lege ALIAS lege)

target_sources(lege
    PRIVATE
        src/main.cpp
)

target_compile_features(lege PRIVATE cxx_std_20)
set_target_properties(lege PROPERTIES
    CXX_EXTENSIONS OFF
)

target_link_libraries(lege PRIVATE SDL3::SDL3)

if(MSVC)
    target_compile_options(lege PRIVATE /W4 /permissive-)
else()
    target_compile_options(lege PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()
