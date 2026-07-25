# Make `ElementImage` a public extension point

## Problem

RmlUi's built-in `ElementImage` implementation lives in `Core/Elements/ElementImage.h`, which is a source-tree header and is not installed as part of the public SDK. The accessibility plugin must subclass it to attach image semantics and observe image/layout changes, so its public header currently includes an internal RmlUi path and the plugin has to add RmlUi's source directory to its include path. The plugin therefore cannot install a usable `AccessibleElementImage` header for consumers using an installed RmlUi package.

## Why it matters

Images are a normal semantic element, not an implementation detail of one application. A downstream accessibility, inspection, testing, or analytics plugin should be able to extend the image element without depending on RmlUi's source checkout. The current arrangement also couples the plugin to private headers and makes ABI/API compatibility harder to reason about.

## Possible upstream fixes

1. Move `ElementImage.h` into the installed public include tree, retain its existing class, and document the protected lifecycle hooks needed by extensions.
2. Keep the implementation private but expose a public `ElementImageBase` (or equivalent) containing the extensible element contract, with the stock renderer deriving from it.
3. Add a public image observer/semantic callback API so plugins do not need to subclass the renderer at all.

The first option is the smallest and best matches the existing public `Element`, form-control, and tab-set extension model. The upstream patch should also add an installed-header compile test and make clear which virtual methods are stable extension hooks.

## Prototype workaround

`AccessibleElementImage` subclasses the private class and is only usable when RmlUi is built in-tree. Its header is deliberately excluded from installation. This is sufficient for the example and AT-SPI tests, but is not acceptable for a distributable plugin.
