# Repository Guidelines

## Project Structure

- `src/` contains the LEGE application and the RmlUi ↔ AccessKit bridge.
- `src/accessibility/` contains accessible element subclasses, state tracking, relation handling, and the bridge implementation.
- `tests/accessibility/` contains Python AT-SPI tests, the private Xvfb/DBus session runner, and the Orca test harness.
- `assets/` contains runtime resources such as fonts.
- `third_party/rmlui_sdl_gpu_backend/` contains the SDL3/SDL_gpu RmlUi backend snapshot.
- `cmake/` and `CMakeLists.txt` define CPM dependencies and the build.
- `docs/future-patches/` records proposed upstream RmlUi, AccessKit, and AT-SPI improvements.

## Build and Development Commands

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/lege
```

Use `cmake --preset release` for an optimized build. CPM prefers compatible system packages and downloads pinned dependencies when unavailable.

Run the complete Linux accessibility suite with:

```sh
ctest --test-dir build/debug --output-on-failure
```

The tests create isolated Xvfb, DBus, and AT-SPI sessions; ensure `xvfb`, AT-SPI, and Orca test dependencies are installed.

## Coding Style and Naming

Use C++20, tabs in RmlUi-style implementation files, and braces for control statements. Keep compiler warnings enabled (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow`). Use `PascalCase` for classes and methods, `snake_case` for local variables, and RmlUi terminology such as `AccessibleElementFormControlTextArea` and `ElementAccessibilityState`.

## Testing Guidelines

Add focused AT-SPI regression coverage in `tests/accessibility/test_accessibility.py`; add Orca speech and keyboard-flow coverage in `test_orca.py`. Tests should assert observable roles, names, values, focus, selection, actions, and incremental updates rather than implementation details.

## Commits and Pull Requests

Use imperative, concise subjects matching existing history (for example, `Expose RmlUi text areas through AccessKit`). Explain architectural or accessibility protocol decisions in the body. Pull requests should describe behavior changes, test commands and results, dependency implications, and any manual Orca verification.
