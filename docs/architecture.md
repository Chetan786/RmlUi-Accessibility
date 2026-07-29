# Architecture

This document records the design constraints that should survive implementation
refactors. `rmlui-accessibility` translates an active RmlUi object model into
one AccessKit application tree without changing RmlUi's rendering or ordinary
input semantics.

## Ownership boundaries

`AccessibilityBridge` is both an RmlUi plugin and the AccessKit boundary. It
owns application-wide state:

- the platform adapter and window node;
- monotonically allocated node IDs;
- retained node snapshots and pending update/removal IDs;
- the intrusive dirty-list head;
- currently published document roots and focus;
- direct announcements; and
- the mutex-protected action queue.

Each accessible element owns one `ElementAccessibilityState` in the same
allocation as the RmlUi element. It contains its node identity, dirty flags,
intrusive queue link, relation link, text-run IDs, and canonical text-selection
state. `AccessibleElementSupport` supplies shared behavior to the otherwise
unrelated RmlUi element subclasses. It retrieves state through virtual accessors
instead of storing redundant pointers.

Each `AccessibleElementDocument` owns `DocumentAccessibilityState`. This groups
objects that are naturally destroyed together: bound element pointers, tracked
text values, relation storage and source lookup, radio-group invalidation, and
the observed document title. This makes document teardown direct without
fragmenting global publication state.

## Incremental reconciliation

Element hooks mark one or more `AccessibilityDirtyFlag` bits and insert their
state into a global intrusive list. The `previous_next` link permits constant
time removal, including removal of the head, and also indicates whether an
element is already queued. Repeated mutations before the next update therefore
coalesce without queue allocations.

`AccessibilityBridge::Update()` consumes dirty elements, finds the smallest
affected accessible ancestors, reconciles required subtrees, refreshes retained
snapshots, and publishes only changed or removed nodes. Snapshots are retained
C++ value objects because AccessKit C nodes are opaque, short-lived builders
whose ownership is transferred into a tree update.

Three broader operations are intentional accommodations for current RmlUi APIs:

1. Topology and presentation invalidations may scan a subtree.
2. Text nodes are polled because `ElementText::SetText()` has no observer hook.
3. Geometry is validated for bound accessible elements because not every bounds
   change produces a reliable element callback.

These passes should be replaced with precise invalidation if upstream RmlUi
hooks become available, but not with unconditional whole-tree reconstruction.

## Relations and semantic elements

Accessible subclasses provide compile-time defaults for native controls and
opt-in HTML-like tags. Attribute metadata can override roles and common
ARIA-derived properties. Applications can register these instancers under
standard or custom tag names and can derive complex widgets from the closest
accessible implementation.

RmlUi's native label is not publicly extensible, so label and other relation
sources use document-owned sidecar metadata. Relation edges occupy stable slots
in a deque and are threaded through their source and target for efficient
invalidation and destruction. Relations are strictly document-local.

## Document lifecycle and presentation

The bridge must exist before documents are loaded. RmlUi plugin callbacks detect
accessible documents automatically, bind their subtrees, and detach them before
their local state disappears. Documents not derived from
`AccessibleElementDocument` are warned about and ignored.

Every visible accessible document in the supported RmlUi context is a child of
the AccessKit window. Child order follows the context's document stacking order.
Focus is the context's focused element, regardless of which visible document
owns it. Visibility, stacking, and document destruction update window topology
without rebuilding unaffected document trees.

Application mode exposes native application/control navigation.
`data-a11y-presentation="document"` additionally synthesizes read-only text-run
children for static text so screen readers can browse it. Presentation changes
replace the document node ID because AT-SPI consumers may cache role-dependent
interfaces for an object path.

The current adapter supports multiple documents in one context. Supporting
multiple contexts/windows will require one platform adapter/window root per
context while retaining globally unique node IDs and shared bridge ownership.

## Actions and threading

AccessKit invokes action callbacks on a worker thread. The callback converts the
request into owned `PendingAction` data under a mutex. A host wake notification
is sent only when the queue changes from empty to non-empty, which naturally
coalesces wakeups.

The wake callback must be thread-safe and must not invoke RmlUi. The UI thread
first handles native events and calls `Context::Update()`, then drains pending
actions. If an action mutated RmlUi, a second context update completes widget
state before the bridge snapshots and publishes it. This two-phase ordering is
required for multiline caret and selection correctness.

The stored callback currently uses a function pointer and userdata. An eventual
C++ API cleanup should use owning type erasure (`std::function<void()>` under
C++20, or possibly `std::move_only_function<void()>` after adopting C++23).
`std::function_ref` is non-owning and cannot safely retain a temporary callable
for later worker-thread invocation.

## Platform boundary

AccessKit-specific translation stays inside the bridge. SDL is used only by the
example to provide a window, renderer, native event conversion, and wake event.
Portable code must not assume SDL's event queue or main-thread facilities.
Platform consumers can differ in their role mappings, text models, and event
behavior; observable platform regressions belong in end-to-end tests, while
cross-platform semantics should remain represented in AccessKit terms.
