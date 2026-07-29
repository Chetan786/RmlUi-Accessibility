# Complete AccessKit combo-box semantics on AT-SPI

## Introduction

AccessKit has the data needed to describe a combo box: `Node::value()` for the selected text, `HasPopup::Listbox`, expanded state, selected option nodes, and an active descendant. The Linux AT-SPI adapter currently loses part of that information, so Orca cannot announce the selected value when focus moves to a collapsed combo box.

This is an adapter-mapping issue, not a reason for toolkit integrations to put the selected value into the control's accessible name.

## Current behavior and why it is a problem

`rmlui-accessibility` publishes all of the following:

- role `ComboBox`;
- a label such as “Difficulty”;
- string value such as “Normal”;
- `HasPopup::Listbox`;
- expanded or collapsed state;
- popup and selected-option nodes while expanded; and
- the selected option as active descendant while expanded.

In `accesskit_atspi_common` 0.19.1, the AT-SPI `Accessible` attributes map contains placeholder, set-position, set-size, and braille attributes, but not AccessKit's string value. The AT-SPI `Value` interface is enabled only when `numeric_value()` is present, and its current-value implementation is numeric. The state mapping also does not currently add AT-SPI's collapsed, expanded, expandable, or has-popup states from AccessKit's corresponding properties.

Orca's combo-box value generator first looks for an accessible attribute named `valuetext`. If the collapsed combo has no accessible children, it falls back to the combo's name or text, producing “Difficulty” rather than “Normal.” While expanded, `rmlui-accessibility`'s active-descendant mapping now makes option navigation work correctly, but it cannot repair the missing collapsed value.

AT-SPI also defines a human-readable `Value.Text` property. Upstream discussion should determine whether AccessKit should expose that property, the widely consumed `valuetext` accessible attribute, or both.

References:

- [AccessKit string `value` property](https://docs.rs/accesskit/latest/accesskit/struct.Node.html#method.value)
- [`accesskit_atspi_common` 0.19.1 source](https://docs.rs/accesskit_atspi_common/0.19.1/src/accesskit_atspi_common/node.rs.html)
- [AT-SPI `Value.Text`](https://gnome.pages.gitlab.gnome.org/at-spi2-core/devel-docs/doc-org.a11y.atspi.Value.html)
- [AT-SPI collapsed, expanded, and has-popup states](https://gnome.pages.gitlab.gnome.org/at-spi2-core/libatspi/enum.StateType.html)
- [Orca combo-box value generation](https://github.com/GNOME/orca/blob/main/src/orca/generator.py)

## Possible upstream designs

### 1. Map AccessKit string value to the `valuetext` accessible attribute

Add `valuetext` to the node's AT-SPI attribute map whenever `Node::value()` is present and semantically represents a human-readable control value. This immediately matches Orca's current lookup and the behavior exposed by other application accessibility stacks.

The adapter must decide whether this applies to every AccessKit role with a string value or only roles where AT-SPI consumers expect it. It also needs a change-notification strategy so a focused collapsed combo can announce a newly selected value.

### 2. Implement AT-SPI `Value.Text` for string-valued controls

Expose the `Value` interface when a node has either a numeric or string value, return string values from its `Text` property, and keep numeric properties meaningful only for numeric controls. This follows the current AT-SPI D-Bus interface more directly.

Orca's combo-specific code currently does not query `Value.Text`, so this option may require a coordinated Orca change or may need to be combined with `valuetext` for compatibility. The behavior of setters also needs care: a display value such as an option label is not necessarily an accepted argument for AccessKit's `SetValue` action.

### 3. Expose both forms from one internal mapping

Use one helper for AccessKit's human-readable value and expose it through both `Value.Text` and `valuetext`. This is the most compatible result, at the cost of duplicate protocol representations and defining which one drives change events.

### 4. Keep the selected option reachable while collapsed

If the selected option remains an accessible child, Orca's existing fallback can find it. That changes the accessibility topology to accommodate one consumer, may expose visually hidden popup content, and does not solve string values for other roles. It should be a last resort rather than the adapter contract.

### 5. Fold the value into the name or description

This can make a test application appear to work but corrupts semantics, duplicates speech in consumers which do understand values, and prevents label and value changes from being distinguished. It should not be adopted.

## Adjacent state mappings

The same patch or issue series should audit these AccessKit-to-AT-SPI mappings:

- `expanded = true` to `ATSPI_STATE_EXPANDED`;
- `expanded = false` to `ATSPI_STATE_COLLAPSED` when the role supports expansion;
- support for expansion to `ATSPI_STATE_EXPANDABLE`; and
- any non-empty `has_popup` value to `ATSPI_STATE_HAS_POPUP`.

AT-SPI does not encode the popup subtype in `STATE_HAS_POPUP`, so `HasPopup::Listbox` may need an attribute or relation only if established AT-SPI practice provides one.

## Suggested starting point

Open an AccessKit issue with a minimal Rust tree containing one collapsed combo box with a label and string value. Demonstrate that `Node::value()` is present but `Atspi.Accessible.get_attributes()` lacks `valuetext`, the object lacks a human-readable AT-SPI value, and Orca announces only the label.

The likely compatibility-first patch is to expose `valuetext`, emit an appropriate update event, and add the missing expansion and popup states. Ask the maintainers whether `Value.Text` should be implemented in the same change or tracked separately.

## Acceptance criteria

- A collapsed combo exposes its label and selected value as distinct properties.
- Orca announces both when focus enters the combo.
- Changing selection updates the exposed value and produces one useful consumer notification.
- Expanded keyboard navigation continues to move effective focus through active descendants.
- Expanded, collapsed, expandable, and has-popup states match the AccessKit node.
- Numeric controls retain their current AT-SPI `Value` behavior.
- Tests cover initial cache population as well as incremental updates.
