# Repository Guidelines

## Project Direction

This repository is the production-bound `rmlui-accessibility` plugin. Treat all
code as correctness-critical library code with readable ownership, maintainable
abstractions, stable public APIs, and regression tests. Do not add shortcuts
justified only by the example application. The SDL3/SDL_gpu application is a
test vector and integration example; the plugin itself must remain
host-independent.

## Project Structure

- `include/RmlUi/Accessibility/`: public plugin and accessible-element headers.
- `src/accessibility/`: bridge implementation and internal translation logic.
- `examples/accessibility/`: SDL3/SDL_gpu example exercised by integration tests.
- `tests/accessibility/`: isolated AT-SPI and Orca end-to-end tests.
- `docs/architecture.md`: design invariants, ownership, and update pipeline.
- `docs/semantics.md`: supported elements, attributes, and authoring behavior.
- `docs/future-patches/`: verified upstream limitations and proposed remedies.
- `third_party/rmlui_sdl_gpu_backend/`: vendored example backend, not plugin code.

## Architecture Invariants

`Rml::AccessibilityBridge` is an RmlUi plugin and the boundary around AccessKit.
It owns application-wide node ID allocation, context discovery, semantic
instancers, and the host wake callback. Each RmlUi context maps to one
`ContextAccessibilityState` and one platform adapter/window root. The context
state owns its documents, intrusive dirty queue, snapshots, pending
removals/updates, focus, announcements, and worker-thread action queue.

Concrete accessible elements derive from the matching RmlUi class and
`AccessibleElementSupport`. Every accessible element owns its embedded
`ElementAccessibilityState`; the support mixin never stores a duplicate state
pointer. `AccessibleElementDocument` additionally owns
`DocumentAccessibilityState`, which contains bound elements, tracked text,
relations, radio invalidation, and observed title state.

Keep node IDs bridge-global, because identities must not collide between
simultaneously exposed adapters. Keep publication and action machinery
context-local: all visible documents in a context contribute to that context's
AccessKit window tree. Keep bulk teardown and naturally document-owned
allocations in `DocumentAccessibilityState`. Relations must never cross
documents.

The intrusive dirty list coalesces semantic, geometry, children, subtree, and
presentation invalidations without allocating queue entries. Do not replace it
with whole-tree diffing. The remaining broad passes are deliberate:

- topology or presentation changes may reconcile a subtree;
- RmlUi exposes no text-node mutation callback, so tracked `ElementText` values
  are polled after `Context::Update()`; and
- RmlUi does not report every geometry change, so bounds of bound accessible
  elements are validated after updates.

Snapshots are canonical retained C++ state used to compare updates and build
short-lived `accesskit_node` objects. AccessKit C nodes are not suitable
retained state because they are opaque builder allocations consumed by updates.

## Documents and Presentation

Plugin lifecycle callbacks automatically attach and detach documents. The
default `body` instancer creates `AccessibleElementDocument`. Custom document
instancers must derive from it; inaccessible documents are warned about and
skipped. Multiple visible documents in one context appear as AccessKit window
children in RmlUi stacking order. Hiding, reordering, or closing a document
updates only the affected topology. Context lifecycle callbacks automatically
create and destroy the corresponding adapter state.

`data-a11y-presentation` is the sole presentation-mode authority. `application`
is the default; `document` enables synthesized static text runs for browse
navigation. There is intentionally no bridge-level mode override.

## Threading and Frame Order

AccessKit action callbacks may run on a worker thread. They may only enqueue
plain action data and invoke the host wake callback when the queue changes from
empty to non-empty. Never touch RmlUi from those callbacks.

On the RmlUi thread, hosts must dispatch native input, call `Context::Update()`,
drain `AccessibilityContext::ProcessPendingActions()`, perform a second context
update when actions changed RmlUi state, and finally call
`AccessibilityContext::Update()`. Repeat this per context. This ordering
prevents stale native caret/selection state from overwriting an
assistive-technology action and publishes its result in the same frame.

The wake API owns a `std::function<void(AccessibilityContext*)>`. Its argument
is for identity/routing only and must not be dereferenced on the AccessKit
worker thread. The callback must be thread-safe, wake-only, and non-throwing.

## Build and Test

```sh
cmake --preset debug
cmake --build --preset debug
./build/debug/rmlui_accessibility_example
ctest --preset debug
```

The tests require Xvfb, the AT-SPI bus launcher/registry, Python GI/pytest, and
a working Vulkan software driver. Isolate the Linux suites with:

```sh
ctest --test-dir build/debug -R '^rmlui-accessibility-atspi$' --output-on-failure
ctest --test-dir build/debug -R '^rmlui-accessibility-orca$' --output-on-failure
```

The private-session harness owns its Xvfb, D-Bus, AT-SPI, and D-Bus-activated
service process groups and must tear them down before removing its runtime
directory. Treat startup or teardown failures as regressions rather than
silently rerunning them.

Synchronize cross-process tests on observable accessibility state. In
particular, an AT-SPI action is queued asynchronously through AccessKit; wait
until its result is exposed before injecting an independent native X11 event.
Never use arbitrary delays as a substitute for this ordering, or weaken
semantic assertions to hide Orca or scheduling nondeterminism.

## Coding and Review Standards

Use C++20, tabs in RmlUi-style library files, braces for control statements,
`PascalCase` for types/methods, and `snake_case` for locals. Preserve the warning
set (`-Wall -Wextra -Wpedantic -Wconversion -Wshadow`). Prefer the simplest
readable data structure that meets measured needs. Keep platform and SDL code
out of the plugin. Public APIs need lifetime, threading, and ownership
documentation; non-obvious protocol workarounds need comments explaining why.

Add AT-SPI coverage for observable roles, names, states, values, focus,
relations, actions, text, selection, lifecycle, and incremental updates. Use
Orca tests where spoken output or keyboard flow is the behavior under test.

Use concise imperative commit subjects matching RmlUi history. Commit one
logical, passing unit at a time and explain accessibility protocol or ownership
decisions in the body. Pull requests must report build/test commands,
dependency implications, platform scope, and any manual Orca verification.
