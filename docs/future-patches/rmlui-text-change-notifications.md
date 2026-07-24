# RmlUi text-change notifications

## Introduction

An accessibility provider must update accessible names, descriptions, live regions, and document text as soon as visible text changes. RmlUi centralizes raw text in `Rml::ElementText`, but currently provides no public callback which observes every successful `ElementText::SetText()` mutation.

This matters beyond accessibility. Debuggers, automation tools, localization diagnostics, retained semantic indexes, and other plugins may all need an efficient notification at the point of mutation.

## Current behavior and why it is a problem

`ElementText` is `final`, and `SetText()` is non-virtual. Its implementation assigns the new string and dirties layout, but does not call a protected hook or the plugin registry. RmlUi plugins receive element creation and destruction notifications, not content-mutation notifications. Text can change through several routes, including direct `SetText()`, `SetInnerRML()`, data views, and internal form-control widgets.

Replacing the `#text` instancer does not solve the problem cleanly. RmlUi's factory requires it to return an `ElementText` derivative, while the class is final. Even if `final` were removed, calls made through `ElementText*` would still bypass a hidden non-virtual `SetText()` in a subclass.

`rmlui-accessibility` therefore tracks every live text node and compares its current string with a retained copy after each `Context::Update()`. This avoids a DOM traversal but remains O(number of text nodes) per update, retains a second copy of every raw string, and detects the mutation later than the point where RmlUi already knows it occurred.

Relevant current APIs:

- [`ElementText` and `SetText()`](https://github.com/mikke89/RmlUi/blob/3358ef0f4a81f9686d74a81ae10acb0126610cc3/Include/RmlUi/Core/ElementText.h)
- [RmlUi text-element documentation](https://mikke89.github.io/RmlUiDoc/pages/cpp_manual/text_elements.html)
- [Plugin lifecycle callbacks](https://mikke89.github.io/RmlUiDoc/pages/cpp_manual/plugins.html)

## Possible upstream designs

### 1. Add a protected virtual mutation hook

Have `ElementText::SetText()` invoke a protected method after the stored string changes, for example:

```cpp
virtual void OnTextChange(const String& old_text);
```

The hook should only run when the value actually changes. The new value is already available through `GetText()`; passing the old value is useful but potentially constrains how the implementation moves or assigns strings.

This is a small, idiomatic extension matching `Element::OnAttributeChange()` and `OnPropertyChange()`. It requires removing `final` from `ElementText` if subclassing is meant to be useful. It only helps objects whose instancer can create a subclass, and it does not directly help a plugin observing arbitrary text elements created by another integration.

### 2. Add a plugin callback

Extend `Plugin::EventClasses` and `Plugin` with a callback such as:

```cpp
virtual void OnElementTextChange(ElementText* element);
```

`SetText()` would notify the plugin registry after storing the new value. This lets one accessibility plugin observe all text nodes without replacing the global `#text` instancer, and naturally covers internal and data-bound changes.

The tradeoffs are a global callback dispatch for every changed text node, plugin reentrancy rules, and deciding whether observers need the old value. A dedicated event-class bit would ensure applications which do not request mutation events pay only a very small branch cost.

### 3. Add a general mutation-observer API

RmlUi could support scoped observers for text, attributes, properties, and topology, attached to an element, document, or context. This is the most general solution and could support several future tools, but it is substantially larger than the problem demonstrated by `rmlui-accessibility`. Ownership, observer invalidation, callback order, subtree filtering, and mutations from inside callbacks all need explicit contracts.

### 4. Dispatch an RmlUi DOM event

`SetText()` could dispatch a bubbling event such as `textchange`. This is easy for document code to consume but is probably the least suitable core mechanism: it makes an internal mutation observable to script, pays event propagation costs, and introduces prevent-default and reentrancy questions for what should be a notification rather than user input.

## Suggested starting point

Propose the plugin callback as the smallest API that solves the accessibility provider's actual problem without requiring ownership of every text instancer. A protected virtual hook can be added alongside it if upstream wants text elements to be extensible in the same manner as other element classes.

The callback should occur:

1. only when the raw text differs;
2. after `GetText()` returns the new value;
3. once per `SetText()` call, before or after layout dirtiness according to a documented order; and
4. on RmlUi's owning thread, with observers forbidden from destroying the notifying element unless upstream explicitly supports that.

## Acceptance criteria

- Direct `SetText()`, data-bound text updates, `SetInnerRML()`-created text, and internal widget text changes all produce notifications.
- Assigning the same text produces no notification.
- Creation and destruction remain distinguishable from content mutation.
- A test plugin can maintain a current text index without polling or walking the DOM.
- Existing applications which do not request text notifications see no meaningful update-loop overhead.
