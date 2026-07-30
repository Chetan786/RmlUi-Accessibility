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
| `summary` | focusable disclosure control for a parent carrying `open` |

These are opt-in defaults because RmlUi permits applications to assign different
behavior to any tag. `RegisterElement<ElementType>(tag)` can associate the same
implementation with an application-specific tag. Complex custom widgets should
derive from the closest accessible class, or directly from
`AccessibleElementAdapter<RmlElementType>` when adapting their own RmlUi base.
The adapter keeps native widget behavior and embedded accessibility state in
one allocation and does not require language RTTI.

## Attributes

Where both forms are accepted, `data-a11y-*` takes precedence over `aria-*`.
The typed setters on `AccessibleElementSupport` write the standard `role` and
`aria-*` forms through `Element::SetAttribute`; values therefore use the same
invalidation path as markup and remain visible to ordinary RmlUi attribute
queries.

| Purpose | Attributes |
| --- | --- |
| Role and visibility | `data-a11y-role`/`role`, `data-a11y-hidden`/`aria-hidden` |
| Name and description | `data-a11y-label`/`aria-label`, `data-a11y-description`/`aria-description` |
| ID relations | `data-a11y-labelledby`/`aria-labelledby`, `data-a11y-describedby`/`aria-describedby`, `data-a11y-controls`/`aria-controls`, `data-a11y-owns`/`aria-owns` |
| Common state | `data-a11y-disabled`/`aria-disabled`, `data-a11y-required`/`aria-required`, `data-a11y-readonly`/`aria-readonly`, `data-a11y-invalid`/`aria-invalid` |
| Selection and expansion | `data-a11y-selected`/`aria-selected`, `data-a11y-expanded`/`aria-expanded`, `aria-checked` |
| Context | `data-a11y-current`/`aria-current`, `data-a11y-haspopup`/`aria-haspopup`, `data-a11y-busy`/`aria-busy`, `data-a11y-modal`/`aria-modal` |
| Live regions | `data-a11y-live`/`aria-live`, `data-a11y-atomic`/`aria-atomic` |
| Hierarchy and values | `aria-level`, `aria-valuenow`, `aria-valuemin`, `aria-valuemax`, `aria-valuetext` |

Native `<label for="id">` and wrapping labels are resolved automatically.
Relations are restricted to one document; cross-document ID references are not
valid. Elements hidden by RmlUi visibility, `display: none`,
`data-a11y-hidden`, or `aria-hidden` are excluded with their descendants.

## Document modes

The `body` attribute `data-a11y-presentation` accepts:

- `application` (default): expose controls and semantic objects without a
  document-wide virtual cursor; or
- `document`: synthesize read-only text-run children for headings, paragraphs,
  tabs, tab panels, statuses, and alerts.

Document mode does not add visual selection or a native RmlUi document caret.
It supplies the platform accessibility text model needed by screen-reader
browse navigation while leaving visual interaction unchanged.
