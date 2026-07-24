# rmlui-accessibility

`rmlui-accessibility` is an accessibility plugin for [RmlUi]. It bridges RmlUi
elements and documents to [AccessKit], providing accessible roles, names,
states, relations, focus, actions, text editing, document text, and live
announcements while preserving RmlUi's normal rendering and input behavior.

## Build

Configure and build the example and plugin with the CMake presets:

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/rmlui_accessibility_example
```

Use `cmake --preset release` for an optimized build. Dependencies are managed
with CPM.cmake and prefer compatible system packages before downloading pinned
sources. The plugin target is `RmlUi::Accessibility`; the SDL example backend
is `RmlUi::AccessibilitySDLBackend`.

Image support currently subclasses RmlUi's internal `ElementImage` class, so
`AccessibleElementImage.h` remains a source-build header until the corresponding
RmlUi upstream API is public.

## Tests

On Linux, run the isolated AT-SPI integration suite:

```sh
ctest --test-dir build/debug --output-on-failure
```

The harness launches a private Xvfb, D-Bus session, AT-SPI registry, and (when
available) Orca so tests do not affect the desktop session.

[RmlUi]: https://github.com/mikke89/RmlUi
[AccessKit]: https://github.com/AccessKit/accesskit
