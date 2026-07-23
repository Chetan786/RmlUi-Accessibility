cmake_minimum_required(VERSION 3.25)

project(LEGE
    VERSION 0.1.0
    DESCRIPTION "Lower Elements Game Engine"
    LANGUAGES CXX
)

include(CTest)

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
)

if(NOT TARGET SDL3::SDL3)
    message(FATAL_ERROR "SDL3 did not provide the expected SDL3::SDL3 target")
endif()

# RmlUi's SDL_gpu renderer uses SDL_image to load textures referenced by RML.
CPMAddPackage(
    NAME SDL3_image
    VERSION 3.4.4
    GITHUB_REPOSITORY libsdl-org/SDL_image
    GIT_TAG release-3.4.4
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGUMENTS CONFIG
    OPTIONS
        "BUILD_SHARED_LIBS OFF"
        "SDL3IMAGE_SAMPLES OFF"
        "SDL3IMAGE_TESTS OFF"
        "SDL3IMAGE_INSTALL OFF"
        "SDL3IMAGE_VENDORED ON"
)

if(NOT TARGET SDL3_image::SDL3_image)
    message(FATAL_ERROR "SDL3_image did not provide the expected SDL3_image::SDL3_image target")
endif()

# RmlUi uses FreeType for the bundled font that makes the sample self-contained.
CPMAddPackage(
    NAME Freetype
    VERSION 2.14.3
    GITHUB_REPOSITORY freetype/freetype
    GIT_TAG VER-2-14-3
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGUMENTS CONFIG
)

if(TARGET freetype AND NOT TARGET Freetype::Freetype)
    add_library(Freetype::Freetype ALIAS freetype)
endif()

if(NOT TARGET Freetype::Freetype)
    message(FATAL_ERROR "Freetype did not provide the expected Freetype::Freetype target")
endif()

# This commit is the source of the vendored SDL3 + SDL_gpu backend below. Keep
# the RmlUi API and the backend implementation in lockstep.
CPMAddPackage(
    NAME RmlUi
    VERSION 6.3
    GITHUB_REPOSITORY mikke89/RmlUi
    GIT_TAG 3358ef0f4a81f9686d74a81ae10acb0126610cc3
    GIT_SHALLOW TRUE
    FIND_PACKAGE_ARGUMENTS EXACT CONFIG
    OPTIONS
        "RMLUI_SAMPLES OFF"
        "RMLUI_LUA_BINDINGS OFF"
        "RMLUI_PRECOMPILED_HEADERS OFF"
)

if(NOT TARGET RmlUi::RmlUi)
    message(FATAL_ERROR "RmlUi did not provide the expected RmlUi::RmlUi target")
endif()

# AccessKit does not currently install a package-version file, so probe for a
# system package without a version constraint before asking CPM to build the
# pinned release from source.
find_package(ACCESSKIT CONFIG QUIET)

if(NOT TARGET accesskit)
    CPMAddPackage(
        NAME ACCESSKIT
        VERSION 0.22.3
        GITHUB_REPOSITORY AccessKit/accesskit-c
        GIT_TAG 0.22.3
        GIT_SHALLOW TRUE
        OPTIONS
            "ACCESSKIT_BUILD_HEADERS OFF"
            "ACCESSKIT_BUILD_LIBRARIES ON"
    )
endif()

if(NOT TARGET accesskit)
    message(FATAL_ERROR "AccessKit did not provide the expected accesskit target")
endif()

# The source build's Corrosion target does not currently export the include
# directory, unlike AccessKit's installed package target.
if(ACCESSKIT_ADDED)
    target_include_directories(accesskit SYSTEM INTERFACE "${ACCESSKIT_SOURCE_DIR}/include")
endif()

add_library(lege_rmlui_sdl_gpu_backend STATIC)
add_library(LEGE::rmlui_sdl_gpu_backend ALIAS lege_rmlui_sdl_gpu_backend)

target_sources(lege_rmlui_sdl_gpu_backend
    PRIVATE
        third_party/rmlui_sdl_gpu_backend/RmlUi_Backend_SDL_GPU.cpp
        third_party/rmlui_sdl_gpu_backend/RmlUi_Platform_SDL.cpp
        third_party/rmlui_sdl_gpu_backend/RmlUi_Renderer_SDL_GPU.cpp
)

target_include_directories(lege_rmlui_sdl_gpu_backend
    SYSTEM PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rmlui_sdl_gpu_backend"
)

target_compile_features(lege_rmlui_sdl_gpu_backend PUBLIC cxx_std_20)
target_compile_definitions(lege_rmlui_sdl_gpu_backend PUBLIC RMLUI_SDL_VERSION_MAJOR=3)
target_link_libraries(lege_rmlui_sdl_gpu_backend
    PUBLIC
        RmlUi::RmlUi
        SDL3::SDL3
        SDL3_image::SDL3_image
)

add_executable(lege)
add_executable(LEGE::lege ALIAS lege)

target_sources(lege
    PRIVATE
        src/accessibility/AccessibilityBridge.cpp
        src/accessibility/AccessibleElement.cpp
        src/accessibility/AccessibleElementSupport.cpp
        src/accessibility/AccessibleElementSemantic.cpp
        src/accessibility/AccessibleElementFormControlInput.cpp
        src/accessibility/AccessibleElementFormControlSelect.cpp
        src/accessibility/AccessibleElementFormControlTextArea.cpp
        src/accessibility/AccessibleElementImage.cpp
        src/accessibility/AccessibleElementProgress.cpp
        src/accessibility/AccessibleElementTabSet.cpp
        src/accessibility/ElementAccessibilityState.cpp
        src/application.cpp
        src/main.cpp
)

# ElementImage is not currently installed as a public RmlUi header. The
# prototype subclasses it through the source tree when CPM builds RmlUi.
if(DEFINED RmlUi_SOURCE_DIR)
    target_include_directories(lege PRIVATE "${RmlUi_SOURCE_DIR}/Source")
endif()

target_compile_features(lege PRIVATE cxx_std_20)
set_target_properties(lege PROPERTIES
    CXX_EXTENSIONS OFF
)

target_link_libraries(lege
    PRIVATE
        LEGE::rmlui_sdl_gpu_backend
        accesskit
)

add_custom_command(TARGET lege POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:lege>/assets/fonts"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/LatoLatin-Regular.ttf"
        "$<TARGET_FILE_DIR:lege>/assets/fonts/LatoLatin-Regular.ttf"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/accessibility-image.svg"
        "$<TARGET_FILE_DIR:lege>/assets/accessibility-image.svg"
    VERBATIM
)

if(MSVC)
    target_compile_options(lege PRIVATE /W4 /permissive-)
else()
    target_compile_options(lege PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

if(BUILD_TESTING AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Python3 COMPONENTS Interpreter REQUIRED)

    add_test(
        NAME lege-accessibility
        COMMAND
            "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/accessibility/private_session.py"
            "$<TARGET_FILE:lege>"
    )
    set_tests_properties(lege-accessibility PROPERTIES
        LABELS accessibility
        SKIP_RETURN_CODE 77
        TIMEOUT 60
    )

    add_test(
        NAME lege-accessibility-orca
        COMMAND
            "${CMAKE_COMMAND}" -E env "LEGE_ACCESSIBILITY_TEST=orca"
            "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/accessibility/private_session.py"
            "$<TARGET_FILE:lege>"
    )
    set_tests_properties(lege-accessibility-orca PROPERTIES
        LABELS "accessibility;accessibility-orca"
        SKIP_RETURN_CODE 77
        TIMEOUT 90
    )
endif()
