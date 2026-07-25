# Notify observers when a document title changes

## Problem

`ElementDocument::SetTitle()` stores the new title but emits no notification. RmlUi plugins receive document-load and document-unload callbacks, yet a title can change later through script, data binding, or application code. The accessibility bridge must compare `GetTitle()` with a cached value during every update to discover changes.

## Why it matters

The document title is the accessible name of a document/window in many platform APIs. Polling every update is unnecessary work, delays notification until the next update, and forces every observer that cares about titles to retain duplicate state. It is particularly awkward for applications that render only when invalidated.

## Possible upstream fixes

1. Add a protected virtual `OnTitleChange` hook on `ElementDocument`, called by `SetTitle()` after the value changes.
2. Dispatch a documented `titlechange` event through the normal RmlUi event system.
3. Extend `Plugin` with a document-title callback.

The event/hook should include the document and both old and new titles, and should have deterministic ordering relative to the document's load event. A protected element hook is the least global API and mirrors existing element mutation callbacks; a plugin callback is useful for observers that cannot subclass documents. The upstream design should specify whether repeated assignments of the same title are suppressed.

## Prototype workaround

The bridge caches the title and compares it after `Context::Update()`, marking the document node dirty when it changes. This is correct but adds a document poll to every update and is unsuitable as a general observer pattern.
