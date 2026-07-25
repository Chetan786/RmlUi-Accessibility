# Expose AccessKit ARIA state metadata through AT-SPI

## Problem

The bridge publishes AccessKit metadata for `aria-invalid`, `aria-current`, `aria-haspopup`, `aria-busy`, and `aria-modal`. AccessKit retains these values in the node, but the current AT-SPI adapter does not expose them as corresponding AT-SPI states or attributes. An AT-SPI consumer can therefore see the object and its name but cannot discover important validation, navigation, popup, busy, or modal state.

## Why it matters

These states affect how Orca and other assistive technologies announce and navigate controls. Dropping them makes a semantically correct cross-platform provider appear incomplete on Linux and forces applications to duplicate information in labels or live regions. The loss is especially visible for invalid form fields and current-page/current-item navigation.

## Possible upstream fixes

1. Map each AccessKit field to the closest AT-SPI state or `Atspi.Accessible.get_attributes()` key, documenting the exact spelling and value vocabulary.
2. Add a stable AccessKit-specific attribute namespace for metadata with no direct AT-SPI state equivalent, while mapping standard fields where a native representation exists.
3. Expose only fields supported by the target AT-SPI/Orca versions and publish a capability/version policy.

The recommended approach is a normative mapping table in the AT-SPI adapter, with regression tests for true/false and enumerated values. The adapter should avoid fabricating states that AT-SPI cannot represent, but must not silently discard data that has a defined standard mapping.

## Prototype workaround

The bridge still sets the AccessKit fields and AT-SPI tests verify the object identity and name. Tests intentionally document which values are currently lost, so an adapter fix can tighten assertions without changing the RmlUi integration.
