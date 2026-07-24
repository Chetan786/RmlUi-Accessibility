# Conventional CMake package support for AccessKit C

## Introduction

`rmlui-accessibility` uses CPM to prefer an installed AccessKit C package and fall back to building a pinned source release. AccessKit C provides CMake files and an `accesskit` target, but its installed package currently lacks version metadata, while its source-build Corrosion target does not export the source header directory in the same way as the installed target.

This forces consumers to distinguish installed and source builds and weakens dependency version checking.

## Current behavior and why it is a problem

`rmlui-accessibility` wants to request AccessKit C 0.22.3 while allowing `find_package()` to use a compatible system installation. Without an `accesskit-config-version.cmake` file, a normal versioned config-mode lookup cannot accept the system package. The project instead performs an unversioned `find_package(ACCESSKIT CONFIG QUIET)` before asking CPM to fetch the pinned source.

When CPM builds AccessKit C from source, the imported Corrosion target does not currently expose `${ACCESSKIT_SOURCE_DIR}/include`. `rmlui-accessibility` adds that directory to the `accesskit` interface target conditionally. Consumers should receive the same include and link usage requirements regardless of how the dependency was obtained.

Relevant files:

- [AccessKit C `CMakeLists.txt`](https://github.com/AccessKit/accesskit-c/blob/main/CMakeLists.txt)
- [AccessKit C package configuration](https://github.com/AccessKit/accesskit-c/blob/main/accesskit-config.cmake)
- [CMake package version helpers](https://cmake.org/cmake/help/latest/module/CMakePackageConfigHelpers.html)

## Possible upstream designs

### 1. Generate and install a package version file

Give the CMake project a release version and use `write_basic_package_version_file()` to install `accesskit-config-version.cmake` beside the config file. Choose compatibility semantics deliberately—`SameMajorVersion` may not be appropriate while the C API is pre-1.0, so `SameMinorVersion` or `ExactVersion` may better represent compatibility.

This alone fixes system-package selection but not source-build usage requirements.

### 2. Provide one complete build-tree interface target

Ensure the target consumers link to has build- and install-interface include directories:

```cmake
target_include_directories(accesskit INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${ACCESSKIT_INCLUDE_DIR}>
)
```

The exact target arrangement must account for generated headers when `ACCESSKIT_BUILD_HEADERS` is enabled and for the pre-generated header otherwise. The target should also carry the selected static or shared library and all platform link requirements.

### 3. Export conventional namespaced targets

Install and export targets such as `AccessKit::accesskit`, optionally with explicit `AccessKit::accesskit-static` and `AccessKit::accesskit-shared` variants. Keep compatibility aliases for the existing lowercase names if downstream projects already rely on them.

This gives consumers a familiar contract but is a broader packaging change and may be complicated by Corrosion's imported targets and prebuilt release layout.

### 4. Provide separate build-from-source and prebuilt package configs

The source project could define normal targets, while release archives retain a hand-written imported-target config for platform-specific prebuilt libraries. Both should expose the same public target name and usage requirements. This acknowledges that importing already-built artifacts and building Rust through Corrosion are different implementation paths.

## Suggested starting point

Propose a small two-part patch:

1. install a version file matching the AccessKit C release; and
2. make the source-build `accesskit` target export the public include directory.

That removes both `rmlui-accessibility` workarounds without requiring an immediate target-namespace migration. A later cleanup can adopt exported namespaced targets if upstream wants a more conventional package.

## Acceptance criteria

- `find_package(ACCESSKIT 0.22.3 CONFIG REQUIRED)` succeeds for a matching installed release and rejects an incompatible one.
- A consumer can link only the documented target and include `<accesskit.h>` without adding include directories manually.
- The same consumer project works against an installed package, `add_subdirectory()`, and FetchContent/CPM.
- Static and shared selection remains intentional and documented.
- Install trees are relocatable and do not contain source/build-directory paths.
- A minimal downstream CMake project is exercised in AccessKit C's CI.
