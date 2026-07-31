# Accessible semantics

The bridge combines native RmlUi control state, accessible element defaults,
and author-supplied attributes. Native state is preferred for values such as a
control's disabled, checked, selected, expanded, text-selection, and numeric
range state. Attributes supply semantics RmlUi does not model or intentionally
override the accessible representation.

## Built-in elements

`AccessibilityBridge` always installs accessible instancers for:

- the generic `*` element and `body` document root;
- `button`, `input`, `textarea`, `select`, and their implementation children;
- `progress` and `progressbar`;
- `tabset`, `tabs`, `tab`, and `panel`; and
- `img` in source builds where RmlUi's internal `ElementImage` is available.

Generic `<p>` and `<h1>` through `<h6>` tags receive paragraph and heading
roles. Supported input types are `text`, `password`, `button`, `submit`,
`checkbox`, `radio`, and `range`. Password values are exported as one `*` per
Unicode character; the original value never enters the accessibility tree.

Calling `RegisterStandardElementSemantics()` additionally registers:

| Tags | Semantics |
| --- | --- |
| `a` | link and URL |
| `ul`, `ol`, `li` | list and positioned list items |
| `hr` | separator |
| `fieldset`, `legend`, `form` | grouping and form labels |
| `table`, `caption`, `tr`, `td`, `th`, `thead`, `tbody`, `tfoot` | table structure, row/column indices, and headers |
| `main`, `nav`, `section`, `article`, `aside`, `header`, `footer` | landmarks and structural regions |
| `figure`, `figcaption` | figure and caption-derived name |
| `menu`, `menuitem` | menus and positioned menu items |
| `dl`, `dt`, `dd` | description-list structure |

These are opt-in defaults because RmlUi permits applications to assign different
behavior to any tag. `RegisterElement<ElementType>(tag)` can associate the same
implementation with an application-specific tag. Complex custom widgets should
derive from the closest accessible class, or directly from
`AccessibleElementAdapter<RmlElementType>` when adapting their own RmlUi base.
The adapter keeps native widget behavior and embedded accessibility state in
one allocation and does not require language RTTI.

Custom controls can expose roles, states, values, names, descriptions, and
relations through ordinary attributes or the adapter's typed conveniences.
Editable text semantics are currently limited to adapters derived from
RmlUi's `ElementFormControlInput` or `ElementFormControlTextArea`: selection,
replacement, caret movement, and text-run actions depend on those native
control contracts. A generic text-control interface should be added only when
a concrete custom control can define and exercise its required operations.

## Attributes

The typed setters on `AccessibleElementAdapter` write the standard `role` and
`aria-*` forms through `Element::SetAttribute`; values therefore use the same
invalidation path as markup and remain visible to ordinary RmlUi attribute
queries.

| Purpose | Attributes |
| --- | --- |
| Role and visibility | `role`, `aria-hidden` |
| Name and description | `aria-label`, `aria-description` |
| ID relations | `aria-labelledby`, `aria-describedby`, `aria-controls`, `aria-owns` |
| Common state | `aria-disabled`, `aria-required`, `aria-readonly`, `aria-invalid` |
| Selection and expansion | `aria-selected`, `aria-expanded`, `aria-checked` |
| Context | `aria-current`, `aria-haspopup`, `aria-busy`, `aria-modal` |
| Live regions | `aria-live`, `aria-atomic` |
| Hierarchy and values | `aria-level`, `aria-valuenow`, `aria-valuemin`, `aria-valuemax`, `aria-valuetext` |

Native `<label for="id">` and wrapping labels are resolved automatically.
Relations are restricted to one document; cross-document ID references are not
valid. Elements hidden by RmlUi visibility, `display: none`, or `aria-hidden`
are excluded with their descendants.

## Document modes

The `body` attribute `data-a11y-presentation` accepts:

- `application` (default): expose controls and semantic objects without a
  document-wide virtual cursor; or
- `document`: synthesize read-only text-run children for headings, paragraphs,
  tabs, tab panels, statuses, and alerts.

Document mode does not add visual selection or a native RmlUi document caret.
It supplies the platform accessibility text model needed by screen-reader
browse navigation while leaving visual interaction unchanged.
