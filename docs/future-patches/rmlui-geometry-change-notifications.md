# Reliable RmlUi geometry-change notifications

## Introduction

Accessibility nodes need current screen-relative bounds for screen-reader mouse routing, touch exploration, magnification, switch control, and hit testing. An accessibility provider should update bounds whenever an element's effective bounding box changes, regardless of whether the cause is its own size, an ancestor's position, scrolling, transforms, a stylesheet change, or a context resize.

RmlUi provides useful `OnResize()` and `OnLayout()` virtual methods, but they do not form a documented notification for every change to an element's final absolute bounds.

## Current behavior and why it is a problem

`Element::SetBox()` invokes `OnResize()` when an element's box changes, and layout code invokes `OnLayout()` for positioned elements. An element's absolute bounds can nevertheless change while its own box remains identical: an ancestor can move, scroll, or transform; a document can be repositioned; or a context-level change can affect the coordinate conversion. A descendant is not guaranteed to receive a distinct virtual call for each such effective movement.

There is also no plugin callback that reports completed geometry changes after layout. Subclass hooks are consequently useful hints but cannot be the sole correctness mechanism.

`rmlui-accessibility` currently keeps a flat collection of bound accessible states. After every `Context::Update()`, it calls `ElementUtilities::GetBoundingBox()` for every visible accessible element and compares the result with the retained snapshot. Only changed nodes are sent to AccessKit, so the operating-system service is not spammed, but bounds calculation and comparison remain O(number of accessible elements) on every update—including idle frames.

Relevant APIs:

- [`Element` layout, resize, and dirty-layout hooks](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Include/RmlUi/Core/Element.h)
- [`Element::SetBox()`](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Source/Core/Element.cpp)
- [`ElementUtilities::GetBoundingBox()`](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Source/Core/ElementUtilities.cpp)

## Possible upstream designs

### 1. Add a post-update plugin callback containing changed elements

RmlUi could accumulate elements whose effective geometry may have changed and deliver a batch after layout is complete:

```cpp
virtual void OnElementGeometryChange(Span<Element* const> elements);
```

The difficult part is defining “geometry.” Reporting only local box changes is insufficient. Reporting every descendant whenever an ancestor moves is correct but may make RmlUi perform the same subtree work the provider was trying to avoid. Callbacks must occur after final geometry is queryable and avoid duplicates within one update.

### 2. Expose per-element geometry generations

Each element could expose a monotonically increasing revision for its effective geometry. The revision would change when its local box, scroll-relative position, transform chain, clip, or relevant ancestor state invalidates its final bounds.

The provider would still visit its accessible elements, but it could avoid calculating bounding boxes and constructing updates unless a cheap integer changes. Making ancestor changes visible without eagerly touching every descendant may require a composite revision derived from ancestor generations.

### 3. Expose a context-wide geometry generation

A context counter could change whenever any operation may alter effective bounds. This is simple and lets providers skip all scanning on truly idle updates. After the counter changes, however, the provider must still scan the whole accessible set to find affected nodes.

This is a valuable minimal improvement if precise per-element tracking is considered too invasive. It also provides a correctness boundary: the counter must cover layout, scroll offsets, transforms, viewport dimensions, density changes, and any other operation affecting `GetBoundingBox()`.

### 4. Report dirty subtree roots

Instead of enumerating every affected descendant, RmlUi could provide coalesced roots whose subtrees may have changed. A provider would scan only accessible states below those roots. This balances notification volume and provider work, but needs ancestor coalescing and a way to query membership efficiently without a full DOM walk.

### 5. Cache absolute bounds inside RmlUi

RmlUi could make effective bounds a cached layout product and expose a revision with that cache. This may benefit rendering and hit testing as well as accessibility, but it is the most intrusive option and must account for transforms, multiple boxes, clipping, and lazy calculations.

## Suggested starting point

Propose a context-wide geometry generation first. It is a small, testable API that eliminates idle-frame scans without forcing RmlUi to enumerate descendants. In parallel, ask whether RmlUi already has internal invalidation generations that could safely support per-element revisions or dirty-subtree roots later.

Do not define `OnResize()` or `OnLayout()` as sufficient after the fact unless upstream can prove they cover changes inherited from every ancestor. Correct bounds are more important than eliminating all scanning.

## Acceptance criteria

- The advertised notification or generation changes for local layout, ancestor movement, scrolling, transforms, context resize, density changes, and stylesheet-driven repositioning.
- It does not change repeatedly on an idle `Context::Update()`.
- Bounds queried after notification represent the completed update, not an intermediate layout state.
- Multiple changes in one update are coalesced.
- A test provider can keep descendant screen-space bounds correct without recalculating every element on every idle frame.
