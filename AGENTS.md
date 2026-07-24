# Repository Guidelines

## Project Structure

- `include/RmlUi/Accessibility/` contains the plugin's public headers.
- `src/accessibility/` contains bridge implementation and internal source files.
- `examples/accessibility/` contains the SDL3/SDL_gpu example and test vector.
- `tests/accessibility/` contains Python AT-SPI and Orca integration tests.
- `third_party/rmlui_sdl_gpu_backend/` contains the paired RmlUi SDL backend.
- `docs/future-patches/` records proposed upstream improvements.

## Architecture Notes

`Rml::AccessibilityBridge` is an RmlUi plugin and owns the AccessKit adapter,
document lifecycle, relation graph, action queue, and incremental snapshots.
Accessible element subclasses embed `ElementAccessibilityState`, which uses an
intrusive dirty list to coalesce semantic, geometry, child, and subtree
invalidations. `Update()` publishes only changed or removed nodes. Broad scans
are intentional for topology changes, geometry validation, and `ElementText`
changes because unmodified RmlUi does not provide a text mutation callback.
Keep AccessKit/platform code behind the bridge; do not put SDL assumptions in
the plugin library.

The example is deliberately host-specific. It processes normal SDL/RmlUi input
first, drains `ProcessPendingActions()` on the RmlUi thread, then calls
`Context::Update()` so accessibility actions cannot be overwritten by stale
native state. Hosts provide a wake callback when their event loop supports
sleeping until accessibility actions arrive.

RmlUi does not expose every useful element as an extensible public class. The
bridge therefore uses sidecar relation bookkeeping for native labels and
polls text elements. `ElementImage` is still an internal RmlUi header, so
`AccessibleElementImage.h` is source-build-only and excluded from installation.

## Build and Test

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/rmlui_accessibility_example
ctest --test-dir build/debug --output-on-failure
```

The accessibility tests create isolated Xvfb, D-Bus, and AT-SPI sessions.
They require Xvfb, the AT-SPI bus launcher/registry, Python GI/pytest, and a
working Vulkan software driver. If startup fails, rerun the single test before
debugging code: the multiline-text test has a known intermittent timeout and
the private-session daemons can occasionally collide with stale X/AT-SPI
processes. Use the renamed target explicitly when isolating it:

```sh
ctest --test-dir build/debug -R '^rmlui-accessibility-atspi$' --output-on-failure
```

The Orca suite is separate (`rmlui-accessibility-orca`) and may be skipped when
Orca or its Python modules are unavailable.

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
