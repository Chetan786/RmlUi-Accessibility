# rmlui-accessibility

`rmlui-accessibility` is an accessibility plugin for [RmlUi]. It translates
RmlUi documents and elements into an [AccessKit] tree while preserving RmlUi's
visual rendering, input handling, and application-defined widget behavior.

The plugin currently provides:

- roles, names, descriptions, states, values, relations, and focus;
- actions for buttons, form controls, selections, and editable text;
- single-line and multiline text editing, selection, and caret metadata;
- application and browsable-document presentation modes;
- incremental live-region and direct announcements;
- semantic elements including images, links, lists, tables, landmarks,
  disclosures, form controls, progress indicators, and tab sets; and
- multiple documents and multiple RmlUi contexts/windows.

The Linux implementation is exercised end to end through AccessKit's AT-SPI
adapter and Orca. Support for additional AccessKit platform adapters remains
future work.

## Integration

Link the `RmlUi::Accessibility` CMake target and construct
`Rml::AccessibilityBridge` after `Rml::Initialise()`, but before creating
contexts. The bridge registers itself as an RmlUi plugin and installs the
accessible instancers required for documents and native controls.

```cpp
Rml::Initialise();

Rml::AccessibilityBridge accessibility_bridge(
    [](Rml::AccessibilityContext* accessibility) {
        WakeHostEventLoop(accessibility);
    });
accessibility_bridge.RegisterStandardElementSemantics();

Rml::Context* context = Rml::CreateContext("main", dimensions);
Rml::AccessibilityContext* accessibility =
    accessibility_bridge.GetAccessibilityContext(*context);
Rml::ElementDocument* document = context->LoadDocument("interface.rml");
document->Show();
```

`RegisterStandardElementSemantics()` opts conventional tags such as `<a>`,
`<ul>`, `<table>`, and landmarks into their HTML-like accessibility semantics.
Applications may instead register only the exact tag names they use, or derive
custom widgets from the corresponding accessible element class.

Documents must be instances of `Rml::AccessibleElementDocument`. The bridge's
default `body` instancer supplies this automatically. A custom document
instancer must derive its document from that class. Inaccessible documents are
reported and ignored so applications can migrate incrementally.

### Event-loop ordering

AccessKit may request actions from a worker thread. The bridge queues those
requests; the wake callback must only notify the host event loop and must not
call RmlUi or dereference its accessibility-context argument. The argument is
an opaque identity that lets a multi-window host route its wake notification.

On the RmlUi thread, process each context in this order:

1. Dispatch native input to RmlUi.
2. Call `Context::Update()`.
3. Call `AccessibilityContext::ProcessPendingActions()`.
4. If actions were handled, call `Context::Update()` again.
5. Call `AccessibilityContext::Update()`.
6. Render normally.

The second context update is intentional. Accessibility actions can mutate
controls, while processing them before the first update can allow stale native
state to overwrite caret or selection changes.

Each RmlUi context owns an independent AccessKit adapter, window root, action
queue, dirty list, snapshots, focus, and announcement state. Node IDs and the
wake callback remain bridge-global. Retrieve a context's stable facade with
`GetAccessibilityContext()`, forward that physical window's focus changes
through `SetWindowFocus()`, and keep the bridge alive until `Rml::Shutdown()`
has delivered plugin shutdown notifications.

## Authoring

Set `data-a11y-presentation="application"` on a document body for native
application-style navigation. Use `"document"` when static text should form a
browsable read-only text stream. Changing the attribute at runtime replaces the
document's accessible identity so platform consumers refresh their interfaces.

The bridge recognizes common ARIA attributes and equivalent `data-a11y-*`
attributes, including labels, descriptions, roles, hidden state, relations,
required/read-only/invalid state, live regions, expanded/selected state, popup
metadata, levels, and numeric values. Native RmlUi state remains authoritative
where a control already supplies it.

See [Accessible semantics](docs/semantics.md) for the supported tags and
attributes, and [Architecture](docs/architecture.md) for ownership,
invalidation, threading, and multi-document design details. Known upstream
limitations and proposed fixes are recorded under
[future patches](docs/future-patches/README.md).

## Build

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/rmlui_accessibility_example
```

Use the `release` preset for an optimized build. CPM.cmake prefers compatible
system packages and otherwise downloads pinned versions of RmlUi, AccessKit,
SDL3, SDL3_image, and FreeType. The SDL3/SDL_gpu example backend is available
as `RmlUi::AccessibilitySDLBackend`; it is not part of the host-independent
plugin architecture.

Image accessibility currently depends on RmlUi's internal `ElementImage`.
Consequently, `AccessibleElementImage.h` is usable in source builds but is
excluded from installation until RmlUi exposes that class publicly.

## Tests

On Linux:

```sh
ctest --preset debug
```

The integration harness starts private Xvfb, D-Bus, and AT-SPI services so it
does not interfere with the desktop session. The AT-SPI suite checks the
observable tree, actions, focus, relations, values, text, selection, document
lifecycle, visibility, and stacking. The separate Orca suite validates speech
and keyboard interaction when Orca and its Python modules are available. The
AT-SPI suite also creates a second context, routes actions and announcements
through its adapter, destroys it, and verifies the first context remains live.

[RmlUi]: https://github.com/mikke89/RmlUi
[AccessKit]: https://github.com/AccessKit/accesskit
