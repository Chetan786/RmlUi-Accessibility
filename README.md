# LEGE

Lower Elements Game Engine.

## Build

Configure and build the SDL3 sample with CMake presets:

```sh
cmake --preset debug
cmake --build --preset debug
```

Run `build/debug/lege`. It opens a blank resizable window and exits when that
window is closed.

SDL3 is managed by [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake). The
project opts into `CPM_USE_LOCAL_PACKAGES`, so CPM first tries a compatible
system SDL3 CMake package and downloads the pinned SDL 3.4.12 source only when
one is not available. Set `-DCPM_USE_LOCAL_PACKAGES=OFF` when configuring to
always build the pinned copy.
