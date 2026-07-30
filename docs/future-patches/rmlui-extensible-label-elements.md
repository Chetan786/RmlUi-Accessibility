# Extensible native label elements in RmlUi

## Introduction

RmlUi implements native `<label>` behavior with an internal `ElementLabel` class. The public factory permits applications to replace the `label` instancer, but the built-in class itself is not in RmlUi's public headers and is not exported from the core library. An integration therefore cannot subclass the native implementation while preserving its behavior.

The accessibility bridge wants each relevant element allocation to contain its `ElementAccessibilityState`. A native label is especially important because changes to its text and target association invalidate the accessible name of another control.

## Current behavior and why it is a problem

The built-in `ElementLabel` handles label activation, forwards clicks and focus to its target, and mirrors target pseudo-classes. Its target lookup supports both a `for` attribute and an implicitly nested labelable control. The class and its `GetTarget()` helper live under `Source/Core/Elements`, and `GetTarget()` is private.

`Factory::RegisterElementInstancer("label", ...)` can replace the built-in instancer, but a replacement must reimplement that behavior from source or silently change label semantics. Copying the implementation also ties an integration to private details and makes fixes in RmlUi's native label behavior easy to miss.

`rmlui-accessibility` leaves labels as native RmlUi objects and keeps relation-source state in a document-owned sidecar map. It separately reproduces native target resolution. Relation edges still appropriately belong to the relation graph, but label-specific source metadata and lifecycle bookkeeping could live in the label allocation if the native class were extensible.

Relevant implementation:

- [Factory registration of the built-in label instancer](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Source/Core/Factory.cpp)
- [`ElementLabel` internal declaration](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Source/Core/Elements/ElementLabel.h)
- [`ElementLabel` target and event behavior](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Source/Core/Elements/ElementLabel.cpp)

## Possible upstream designs

### 1. Make `ElementLabel` a public, exported element class

Move its declaration to `Include/RmlUi/Core/Elements/ElementLabel.h`, apply `RMLUICORE_API`, and keep registering the same implementation by default. Make `GetTarget()` protected, or expose a const-safe public query with clearly documented lifetime.

An accessibility integration could then derive `AccessibleElementLabel`, embed its state, call all base implementations, and register an `ElementInstancerGeneric<AccessibleElementLabel>` for `label`. This mirrors the existing public extension model for input and select controls and is the most direct solution.

The main costs are expanding the supported public API and ABI, choosing which current private details become contractual, and preserving subclass compatibility if native label behavior evolves.

### 2. Expose label behavior as a reusable helper or mixin

Keep `ElementLabel` internal, but extract target resolution and event forwarding into a public helper that a custom label element can delegate to. This exposes less class layout but introduces a second way to construct label behavior and requires careful ownership of any event listeners.

At minimum, a public `ElementUtilities::GetLabelTarget(Element&)` would prevent integrations from duplicating target resolution. It would not by itself preserve the native event and pseudo-class behavior.

### 3. Add per-element extension storage

Allow plugins to attach one or more typed extension objects to arbitrary elements, with destruction automatically tied to the element. The accessibility bridge could attach state to native labels without subclassing.

This generalizes to other internal or final element types, but it is effectively a managed sidecar owned by RmlUi rather than truly same-allocation storage. The API needs collision-free keys, ownership rules across shared libraries, destruction order, and potentially an allocation for each attachment.

### 4. Add label-specific plugin notifications and queries

RmlUi could notify plugins whenever a label's resolved target changes and expose a public target query. This would let an accessibility provider maintain relations correctly without subclassing. It solves behavior, not allocation locality, and leaves label metadata in provider-owned storage.

## Suggested starting point

Ask whether upstream is willing to make `ElementLabel` public like `ElementFormControlInput` and `ElementFormControlSelect`. This is the smallest design that preserves native behavior, follows RmlUi's established instancer pattern, and lets integrations compose functionality through normal C++ inheritance.

The initial patch need not expose mutable internals. A protected `GetTarget()` is enough for a derived label to invalidate the correct dependent control, while normal base calls retain click forwarding and pseudo-class behavior.

## Acceptance criteria

- A downstream `ElementLabel` subclass can be instantiated for the `label` tag using only installed public headers.
- The subclass can call base lifecycle and event methods without reproducing native label logic.
- Explicit `for` labels and implicitly nested controls resolve exactly as the built-in implementation does.
- Clicking a custom label still focuses and activates its control once.
- Destruction through the instancer is safe across shared-library boundaries.
- RmlUi has tests showing that a registered subclass retains behavior when the target, `for` attribute, or relevant subtree changes.
