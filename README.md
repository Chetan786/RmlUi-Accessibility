# LEGE

Lower Elements Game Engine.

## Build

Configure and build the SDL3 + RmlUi sample with CMake presets:

```sh
cmake --preset debug
cmake --build --preset debug
```

Run `build/debug/lege`. It opens a resizable SDL3 window and uses SDL_gpu to
render an RmlUi "Hello world" page. The bundled Lato font is copied beside the
executable during the build.

SDL3 is managed by [CPM.cmake](https://github.com/cpm-cmake/CPM.cmake). The
project opts into `CPM_USE_LOCAL_PACKAGES`, so CPM first tries a compatible
system SDL3 CMake package and downloads the pinned SDL 3.4.12 source only when
one is not available. Set `-DCPM_USE_LOCAL_PACKAGES=OFF` when configuring to
always build the pinned copy.

RmlUi and SDL3_image follow the same CPM system-package-first policy. The
project vendors RmlUi's SDL3 + SDL_gpu backend source in
`third_party/rmlui_sdl_gpu_backend`, while RmlUi itself remains a regular CPM
dependency. The backend snapshot is paired with the exact RmlUi commit declared
in `CMakeLists.txt`; see its included license for attribution.
