# Repository Guidelines

## Project Structure

- `include/RmlUi/Accessibility/` contains the plugin's public headers.
- `src/accessibility/` contains bridge implementation and internal source files.
- `examples/accessibility/` contains the SDL3/SDL_gpu example and test vector.
- `tests/accessibility/` contains Python AT-SPI and Orca integration tests.
- `third_party/rmlui_sdl_gpu_backend/` contains the paired RmlUi SDL backend.
- `docs/future-patches/` records proposed upstream improvements.

## Build and Test

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/rmlui_accessibility_example
ctest --test-dir build/debug --output-on-failure
```

The accessibility tests create isolated Xvfb, D-Bus, and AT-SPI sessions.

## Coding Style

Use C++20, tabs in RmlUi-style implementation files, braces for control
statements, and the existing warning set (`-Wall -Wextra -Wpedantic
-Wconversion -Wshadow`). Use `PascalCase` for classes and methods,
`snake_case` for local variables, and RmlUi terminology such as
`AccessibleElementFormControlTextArea` and `ElementAccessibilityState`.

## Testing

Add AT-SPI regression coverage in `tests/accessibility/test_accessibility.py`
and Orca speech or keyboard-flow coverage in `test_orca.py`. Assert observable
roles, names, values, focus, selection, actions, and incremental updates.

## Commits and Pull Requests

Use concise imperative subjects matching the existing history. Explain
accessibility protocol or architectural decisions in the body. Pull requests
should describe behavior changes, test commands and results, dependency
implications, and any manual Orca verification.
