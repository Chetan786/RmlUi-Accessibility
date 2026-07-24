# Provide a portable document text model for AccessKit consumers

## Problem

AccessKit consumers currently filter `TextRun` nodes from the exposed tree. On AT-SPI, the adapter exposes a `Text` interface for a document only when reachable runs form a supported text container, and it does not expose a browser-like Hypertext/embedded-object model. Nested semantic containers such as paragraphs therefore cannot reliably be used as text containers.

## Why it matters

Small interactive documents need both semantic objects and continuous browse-mode text. `rmlui-accessibility` currently compromises by placing every projected run directly under the document root. This permits reading and line navigation, but loses the natural paragraph/heading hierarchy in the text stream and cannot represent embedded links or objects portably. A different layout would also be needed for Windows UI Automation if consumers interpret nested runs differently.

## Possible upstream fixes

1. Define a portable AccessKit document contract: a text container may contain semantic descendants and text runs, with explicit range and embedded-object relationships.
2. Extend each platform adapter to expose the filtered text model appropriately—for example, AT-SPI Text plus Hypertext and Windows text-range/embedded-element APIs.
3. Document and test a constrained direct-run model as the supported minimum, including ordering, newline, geometry, and dynamic update rules.

The design must specify how ranges cross run boundaries, how hidden/presentational elements are skipped, and how embedded controls participate. `rmlui-accessibility` uses direct root runs until that contract exists.
