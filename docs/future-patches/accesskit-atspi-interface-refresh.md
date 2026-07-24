# Refresh AT-SPI interfaces when AccessKit node roles change

## Problem

Changing the `rmlui-accessibility` document root from AccessKit `Application` to `Document` in place updates its role, but an existing AT-SPI object can retain its original interface set (`Accessible` and `Component`). It does not begin exposing the `Text` interface needed for document mode.

## Why it matters

Applications may switch between control-oriented and browse-oriented presentation at runtime, or reuse a window while loading a different document. If interface registration is only performed when the AT-SPI object is first created, consumers see stale capabilities even though the AccessKit tree is correct.

## Possible upstream fixes

1. Have the AccessKit AT-SPI adapter unregister and re-register interfaces when a node's role changes in a way that changes supported interfaces.
2. Publish a documented node-replacement protocol for capability-changing updates, including correct `AddAccessible`/`RemoveAccessible` ordering and object-path behavior.
3. Define interface capability changes as immutable and require providers to replace the node, while documenting that requirement in AccessKit's platform guidance.

`rmlui-accessibility` currently replaces the document node ID when presentation mode changes. This is a safe workaround, but it causes object identity churn and should not be required for ordinary role updates.
