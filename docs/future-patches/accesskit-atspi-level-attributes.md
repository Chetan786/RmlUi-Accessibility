# Map AccessKit node levels to AT-SPI

## Introduction

AccessKit nodes can carry a hierarchical level. `rmlui-accessibility` derives levels 1 through 6 from RmlUi tags such as `<h1>` and calls `accesskit_node_set_level()`. On Linux, that value is not currently exposed through AT-SPI, so Orca identifies a heading but cannot announce its level.

## Current behavior and why it is a problem

AT-SPI documents that a heading's level may be obtained from the object's accessible attributes. Orca queries the `level` attribute and returns zero when it is absent. In `accesskit_atspi_common` 0.19.1, the accessible attribute map does not include AccessKit's level property.

This affects more than headings. Hierarchical levels can also help consumers present tree items, nested lists, outlines, and other structures where role and parentage alone may not capture the author-provided level.

The problem was first visible in `rmlui-accessibility` when Orca and Accerciser showed a heading with an unknown level despite the AccessKit node containing level 1.

References:

- [AccessKit node properties](https://docs.rs/accesskit/latest/accesskit/struct.Node.html)
- [`accesskit_atspi_common` 0.19.1 attribute mapping](https://docs.rs/accesskit_atspi_common/0.19.1/src/accesskit_atspi_common/node.rs.html)
- [AT-SPI heading role documentation](https://gnome.pages.gitlab.gnome.org/at-spi2-core/libatspi/enum.Role.html)
- [Orca's heading-level lookup](https://github.com/GNOME/orca/blob/main/src/orca/ax_utilities.py)

## Possible upstream designs

### 1. Always map AccessKit level to an AT-SPI `level` attribute

Whenever `Node::level()` is present, add its value to `Accessible.GetAttributes()` as a decimal string. This is simple, preserves the toolkit's explicit semantics, and matches Orca's established lookup.

The adapter should confirm whether AccessKit and AT-SPI use the same one-based convention. It should also decide how to notify clients when a level changes incrementally.

### 2. Restrict the mapping to recognized hierarchical roles

Only expose `level` for headings, tree items, list items, rows, or another reviewed role set. This can prevent nonsensical attributes but risks dropping useful author-provided information and requires the role list to evolve.

### 3. Derive a level when AccessKit does not provide one

The adapter could infer a level from accessible ancestry. This may help platforms which expect levels, but derivation can disagree with author intent and should not be mixed into the minimal mapping patch. A provided AccessKit level should always win.

## Suggested starting point

Add direct mapping of explicit AccessKit levels to the `level` accessible attribute, initially without inference. Review role filtering with AccessKit and Orca maintainers; permissive mapping is preferable unless AT-SPI defines invalid role combinations.

Because attribute changes may not currently have a dedicated notification path in the adapter, the first patch can focus on correct initial and queried state while a follow-up addresses dynamic level changes if necessary.

## Acceptance criteria

- An AccessKit heading with level 1 exposes `level:1` through AT-SPI.
- Orca announces the expected heading level.
- Levels greater than 1 and runtime changes are covered by adapter tests.
- Removing the AccessKit level removes the AT-SPI attribute.
- The mapping documents whether levels are one-based and which roles, if any, are filtered.
