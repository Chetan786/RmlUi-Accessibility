# Native keyboard navigation for RmlUi radio groups

## Introduction

A radio group conventionally contributes one stop to sequential keyboard navigation. Tabbing into the group focuses its checked radio, or a predictable member when none is checked; arrow keys then move focus and selection within the group. RmlUi currently treats each radio as an independent form control for focus navigation, even though it already groups them for mutual exclusion.

This behavior affects every keyboard user and belongs in RmlUi's native radio implementation. An accessibility integration can describe radio roles, checked state, group membership, and position to assistive technologies, but those semantics cannot make the host toolkit move keyboard focus or change the selected control.

## Current behavior and why it is a problem

`ElementFormControl` gives every form control `tab-index: auto` by default. Consequently, every enabled radio input is visited by Tab and Shift+Tab. `InputTypeRadio` finds other radio inputs with the same `name` in the nearest form, or in the document outside nested forms, but uses that set only to uncheck the other members after a click. It does not process arrow keys.

`ElementDocument` handles Space and Enter on a focused tabbable element by emulating a click, so Space already checks a focused radio. Its arrow-key handling is instead driven by the focused element's local `nav-left`, `nav-right`, `nav-up`, or `nav-down` RCSS property. These properties implement general spatial navigation and know nothing about radio names, selection, or group order.

The result is internally consistent but differs from established radio-group behavior:

- a group with several members adds several stops to the document's tab sequence;
- arrow keys do not select the previous or next radio unless an application manually wires spatial navigation, and even then navigation only moves focus;
- applications must reproduce radio grouping and maintain navigation declarations as the DOM changes; and
- screen-reader users hear correct AccessKit radio semantics but cannot use the expected radio keyboard interaction.

The WAI-ARIA Authoring Practices radio pattern is a useful platform-neutral description of the established behavior: the checked radio is the group's tab stop, or the first member when no radio is checked; Right/Down selects the next member; Left/Up selects the previous member; and navigation wraps at either end. This is widget behavior rather than screen-reader-specific behavior.

Relevant current implementation and documentation:

- [`ElementFormControl` default tab index](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Source/Core/Elements/ElementFormControl.cpp)
- [`InputTypeRadio` grouping and default action](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Source/Core/Elements/InputTypeRadio.cpp)
- [`ElementDocument` keyboard navigation](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Source/Core/ElementDocument.cpp)
- [RmlUi tab-index and spatial-navigation properties](https://mikke89.github.io/RmlUiDoc/pages/rcss/user_interface.html)
- [WAI-ARIA Authoring Practices radio-group pattern](https://www.w3.org/WAI/ARIA/apg/patterns/radio/)

## Required behavior

The exact policy should be agreed with RmlUi's maintainers, but a conventional non-toolbar radio group should behave as follows:

1. Tab or Shift+Tab enters the group at the checked, enabled, visible member.
2. If no member is checked, forward entry chooses the first enabled, visible member. Whether reverse entry chooses the first or last member should be explicit and tested, because native browser behavior differs here.
3. Only that entry member participates in sequential tab navigation; every radio remains independently focusable by pointer, script, spatial navigation, and accessibility actions.
4. Right and Down focus and check the next enabled, visible member in group order, wrapping to the first.
5. Left and Up focus and check the previous enabled, visible member, wrapping to the last.
6. Space retains its current behavior of checking the focused member.
7. Focus, checked pseudo-classes, `change` events, form submission, and data binding continue to follow the same paths as pointer activation.
8. Group membership continues to use RmlUi's existing name and form/document boundary rules.

Home and End could optionally select the first and last members, but they are not necessary for the minimal conventional behavior.

## Possible upstream designs

### 1. Give `InputTypeRadio` native group navigation and a roving tab stop

Factor its existing group lookup into reusable helpers, then handle arrow-key default actions inside `InputTypeRadio`. Whenever the checked member or group topology changes, set the effective tab participation so only the selected member, or the fallback member for an unselected group, is in the sequential order.

This keeps radio-specific behavior with the control implementation and allows arrow events to be consumed before `ElementDocument` considers generic spatial navigation. However, mutating the `tab-index` RCSS property internally may overwrite an application's explicit styling or leave stale state after `name`, `type`, `disabled`, visibility, form ancestry, or document topology changes. The implementation needs a distinction between an author's declared tab policy and RmlUi's effective radio-group policy.

### 2. Make document tab traversal understand radio groups

Leave each radio's computed `tab-index` unchanged, but teach `FindNextTabElement()` and its subtree search to treat a native radio group as one sequential stop. The search would skip non-entry members and choose the checked or fallback member when entering a group. `InputTypeRadio` would still handle arrows and selection.

This avoids dynamically rewriting RCSS properties and preserves programmatic focusability. It also makes the focus-search algorithm aware of a specific form-control type and requires shared, authoritative group helpers so tab traversal and mutual exclusion cannot disagree. Care is needed when forward and reverse searches encounter members that are separated in tree order by unrelated elements.

### 3. Introduce an internal effective sequential-focus policy

Add a focusability layer separate from the computed `tab-index`: an element may remain focusable while being suppressed from sequential traversal by its native widget implementation. Radio inputs can then maintain a group entry member without changing author-visible RCSS. Other composite controls could reuse the same mechanism later.

This gives the cleanest separation between focusability and tab-sequence membership, but it is a broader core API change. Invalidation rules and the interaction with `FindNextTabElement()`, spatial navigation, scripted `Focus()`, modal focus, and custom element types must be defined.

### 4. Require applications to opt in through RCSS navigation properties

Document a recipe in which applications set one radio's `tab-index` to `auto`, the others to `none`, and connect every member with `nav-*`. This needs no core change, but it does not automatically change checked state, does not follow dynamic group membership, and makes authors recreate behavior that RmlUi already has enough information to provide. It is useful as a temporary workaround, not a satisfactory native implementation.

### 5. Implement the behavior only in an accessibility integration

`rmlui-accessibility` could intercept key events in `AccessibleElementFormControlInput` and update local tab-index properties. That would validate the interaction quickly, but it would make ordinary keyboard behavior depend on installing an accessibility bridge and would mix semantic exposure with widget mechanics. This should not become the permanent solution.

## Interaction with spatial navigation

Radio arrow handling competes directly with RmlUi's four-way `nav-*` feature. Widget-local interaction should normally take precedence while a radio has focus: the arrows change selection within its group rather than leaving the control. This matches how sliders, select popups, and other composite controls reserve keys that manipulate their value.

Games may nevertheless use directional input as their primary navigation model and expect every arrow or directional-pad press to leave the current control. Upstream discussion should determine whether native radio behavior is always enabled, can be disabled by a focused-element property, or participates in a more general input-modality policy. An opt-out should be explicit and should not require applications to disable accessibility semantics.

The initial patch should cover keyboard identifiers. Mapping gamepad or controller directions onto the same operation can remain a separate host-input decision unless RmlUi already normalizes them into key events.

## State and mutation cases to define

Whichever design is selected must keep the group entry point valid when:

- a radio is checked by pointer, keyboard, script, data binding, or an accessibility action;
- `checked`, `name`, `type`, or `disabled` changes;
- members are inserted, removed, reparented, hidden, or shown;
- a radio moves into or out of a form;
- the checked member becomes unavailable while it owns focus;
- no member is checked, or malformed markup initially checks several members; and
- author-supplied `tab-index` or `nav-*` properties conflict with native behavior.

Visibility deserves particular care because computed visibility may change through an ancestor or stylesheet without an attribute mutation on the radio itself. A minimal patch could select a valid entry member at traversal time rather than eagerly maintaining one across every style change.

## Suggested starting point

First factor radio-set discovery and ordered enabled-member enumeration out of `PopRadioSet()`. Reuse those helpers for mutual exclusion and arrow navigation, ensuring that selection still flows through the checked attribute and existing change-event machinery.

For sequential focus, begin by special-casing native radio groups during tab traversal rather than writing dynamic local RCSS properties. This confines the policy to the operation it modifies and avoids destroying author state. If that makes `ElementDocument` too dependent on form-control internals, use the experiment to motivate a small internal effective-sequential-focus hook which `InputTypeRadio` can answer.

The patch should be developed and tested in RmlUi without AccessKit. `rmlui-accessibility` can then remove no bridge code—the bridge already exposes all group members and their checked states—and simply verify that assistive technologies observe the resulting native focus and selection events.

## Acceptance criteria

- A three-member radio group contributes exactly one stop to forward and reverse sequential tab navigation.
- Entry focuses the checked enabled and visible member, or the documented fallback when none is checked.
- Left/Up and Right/Down select and focus the previous and next members, including wraparound.
- Disabled and hidden members are skipped.
- Arrow selection dispatches the same useful checked-state and change events as pointer activation, exactly once.
- Pointer, Space, script, data-binding, and accessibility activation update which member is used on the next tab entry.
- Changing names, types, form ancestry, visibility, disabled state, and DOM topology cannot leave the group without a valid entry member when one is available.
- Tabbing out of the group proceeds to the next unrelated tabbable element rather than another radio in the same group.
- Scripted focus and pointer focus can still target any available member.
- The chosen precedence between native radio keys and `nav-*` spatial navigation is documented and covered by tests.
- Existing checkbox, slider, text-input, select, and custom form-control navigation remains unchanged.
