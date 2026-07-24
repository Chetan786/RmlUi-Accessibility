# Provide word boundaries for AccessKit text runs in AT-SPI

## Problem

`rmlui-accessibility` exposes read-only document text as direct AccessKit `TextRun` children of a document node. The AT-SPI adapter exposes the document's `Text` interface and line ranges work when runs contain explicit newline characters. However, `get_string_at_offset(..., WORD)` currently returns the complete containing run rather than the requested word range.

## Why it matters

Screen readers use word boundaries for browse-mode navigation, spelling, review, and announcing the text around a virtual cursor. A consumer can read the complete document, but cannot reliably move through words in a long heading, paragraph, or other run. Splitting every run into one AccessKit node per word in applications would be wasteful and would not solve the adapter's range semantics.

## Possible upstream fixes

1. Implement word-boundary handling in `accesskit_atspi_common` by computing boundaries over the concatenated `TextRun` stream.
2. Add a consumer-independent text-range API to AccessKit which exposes character, word, sentence, and line boundaries from a filtered text container.
3. If the adapter intentionally delegates granularity to AT-SPI, document the required text-node shape and add conformance tests showing how word ranges are derived.

The fix should preserve UTF-8 character offsets and work across adjacent runs and newline delimiters. `rmlui-accessibility` currently records this limitation and verifies that word requests return a valid containing range.
