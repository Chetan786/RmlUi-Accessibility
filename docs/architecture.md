# Architecture

This document records the design constraints that should survive implementation
refactors. `rmlui-accessibility` translates active RmlUi object models into
AccessKit trees without changing RmlUi's rendering or ordinary input semantics.

## Ownership boundaries

`AccessibilityBridge` is the RmlUi plugin-level coordinator. Its
application-wide state is deliberately small:

- monotonically allocated node IDs;
- the map from `Context*` to context accessibility state;
- registered semantic element instancers; and
- the host wake callback.

Each `ContextAccessibilityState` owns one AccessKit adapter/window root and all
state needed to publish that context independently: its documents, node index,
retained snapshots, pending updates and removals, intrusive dirty-list head,
focus, announcements, and mutex-protected action queue. Its embedded
`AccessibilityContext` is the stable application-facing facade. The facade
delegates directly to its state; context operations do not route back through
the bridge.

Accessible RmlUi elements derive from the public
`AccessibleElementAdapter<RmlElement>` template. The adapter derives from the
selected RmlUi element class, intercepts
the common mutation hooks, exposes typed application conveniences over
ordinary `role` and `aria-*` attributes, and owns one embedded
`ElementAccessibilityState`. `AccessibleElementAdapter` is the public API
facade; its private virtual getter reaches that embedded state without storing
a second state pointer. The state is the type-erased internal interface used by
document and context machinery. It retains a non-owning reference to its
element and owns node identity, computed semantics, dirty flags, intrusive queue
linkage, relation target linkage, generated text-run IDs, and canonical
text-selection state.

Each `AccessibleElementDocument` separately owns a
`DocumentAccessibilityState`. This is composition, not inheritance: the
document root's embedded `ElementAccessibilityState` has exactly the same
single-element responsibilities as every other node, while the document state
owns the element registry, tracked text values, relation storage and source
lookup, radio-group invalidation, observed title, and bulk teardown. An adapter
registers its state after it acquires an owner document. Registry lookup then
maps arbitrary `Element*` values to state without language RTTI or a concrete
accessible-element type switch. RmlUi-created implementation children can
identify their adapter through a private, non-bubbling discovery event on the
first lookup. The one document-root cast uses RmlUi's own RTTI hierarchy.
Custom accessible documents must derive from `AccessibleElementDocument`.

Explicit application semantics use RmlUi attributes as their canonical
representation. Typed C++ accessors set or remove those attributes so markup,
data binding, application code, and diagnostics observe the same values.
Native RmlUi controls contribute implicit roles, runtime values, and actions
through compile-time adapter traits. Protocol identities, binding links,
geometry, selection overrides, and generated nodes remain private state rather
than synthetic attributes.

## Incremental reconciliation

Element hooks mark one or more `AccessibilityDirtyFlag` bits and insert their
state into its context's intrusive list. The `previous_next` link permits
constant-time removal, including removal of the head, and also indicates
whether an element is already queued. Repeated mutations before the next update
therefore coalesce without queue allocations.

`AccessibilityContext::Update()` asks its context state to consume dirty
elements, find the smallest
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
opt-in HTML-like tags. `ElementAccessibilityState` combines those defaults,
native control data, and author attributes into retained snapshots. Attribute
metadata can override roles and common ARIA-derived properties. Applications
can register these instancers under standard or custom tag names and can derive
complex widgets from the closest accessible implementation.

RmlUi's native label is not publicly extensible, so label and other relation
sources use document-owned sidecar metadata. Relation edges occupy stable slots
in a deque and are threaded through their source and target for efficient
invalidation and destruction. Relations are strictly document-local.

## Document lifecycle and presentation

The bridge must exist before contexts are created. RmlUi plugin callbacks create
one adapter state per context and detect accessible documents automatically.
They bind document subtrees and detach them before their local state disappears.
Documents not derived from
`AccessibleElementDocument` are warned about and ignored.

Every visible accessible document in an RmlUi context is a child of that
context's AccessKit window. Child order follows the context's document stacking
order. Focus is the context's focused element, regardless of which visible
document owns it. Visibility, stacking, and document destruction update window
topology without rebuilding unaffected document trees.

Application mode exposes native application/control navigation.
`data-a11y-presentation="document"` additionally synthesizes read-only text-run
children for static text so screen readers can browse it. Presentation changes
replace the document node ID because AT-SPI consumers may cache role-dependent
interfaces for an object path.

Contexts are otherwise independent. They have separate adapters, queues,
snapshots, focus, announcements, and publication locks, while node IDs remain
globally unique across the bridge. Destroying one context drains and detaches
only its documents before freeing its adapter.

## Actions and threading

AccessKit invokes action callbacks on a worker thread. The callback converts the
request into owned `PendingAction` data in the target context's queue under a
mutex. A host wake notification is sent only when that queue changes from empty
to non-empty, which naturally coalesces wakeups.

The global `std::function<void(AccessibilityContext*)>` wake callback must be
thread-safe, non-throwing, and must not invoke RmlUi or dereference the facade
pointer. The pointer is identity for routing a host wake event to the
appropriate window. The UI thread first handles native events and calls
`Context::Update()`, then drains pending actions through
`AccessibilityContext`. If an action mutated RmlUi, a second context update
completes widget state before that context snapshots and publishes it. This
two-phase ordering is required for multiline caret and selection correctness.

## Platform boundary

AccessKit-specific translation stays in a private, context-owned platform
adapter. It contains the compile-time selection of the AccessKit Unix, Windows,
macOS, iOS-family, or Android C API; platform types do not appear in installed
headers. Unix adapters have no native host and attach automatically. Other
platforms receive an opaque native window or view from the application through
`AccessibilityContext::AttachPlatformHost()`. There is one attachment per
RmlUi context, and it must be detached before its native host is destroyed.

The host supplies the handle using whichever system backend it already uses.
The renderer is irrelevant. SDL is used only by the example to provide a
window, renderer, native event conversion, and wake event. Portable code must
not assume SDL's event queue or main-thread facilities.

Windows attachment subclasses the supplied `HWND` on its owning thread and must
happen before the window is shown or focused. Apple attachment is performed on
the platform main thread after the macOS content view or iOS root view
controller exists. Android uses AccessKit's
injecting adapter with a `View` JNI reference and a temporary `JNIEnv*`; the
source dependency embeds AccessKit's delegate DEX so no Java subclass is
required. Publication and focus changes remain UI-thread operations. AccessKit
action callbacks remain worker-thread-safe queue producers on every platform.

Platform consumers can differ in their role mappings, text models, and event
behavior; observable platform regressions belong in end-to-end tests, while
cross-platform semantics should remain represented in AccessKit terms.
