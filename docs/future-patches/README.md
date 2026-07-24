# Future upstream patches

This directory records limitations discovered while developing the RmlUi-to-AccessKit bridge. The work now lives in the `rmlui-accessibility` plugin repository. Each document preserves enough investigation and design context to become an upstream tracking issue after its assumptions have been revalidated and discussed with the relevant maintainers.

These are AI generated, and I intend to refine and rewrite them if/when they are submitted upstream.

These are proposals, not commitments on behalf of either upstream project. The preferred design in each note is a conversation starter; maintainers may reasonably prefer another option.

The observations were last checked against:

- RmlUi 6.3 at commit `3358ef0f4a81f9686d74a81ae10acb0126610cc3`.
- AccessKit C 0.22.3, which uses `accesskit_atspi_common` 0.19.1 on Linux.
- Orca 51.beta at commit `5b8584917`.

## Candidate patches

| Upstream | Proposal | Current `rmlui-accessibility` workaround |
| --- | --- | --- |
| RmlUi | [Notify observers when text nodes change](rmlui-text-change-notifications.md) | Retain every live `ElementText` value and compare them after each context update. |
| RmlUi | [Make native labels safely extensible](rmlui-extensible-label-elements.md) | Keep relation-source metadata in a bridge-owned sidecar map and reproduce label-target resolution. |
| RmlUi | [Expose reliable geometry invalidation](rmlui-geometry-change-notifications.md) | Recalculate bounds for every bound accessible element after every context update. |
| RmlUi | [Implement native radio-group keyboard navigation](rmlui-radio-keyboard-navigation.md) | Expose correct radio semantics while accepting that every radio remains a tab stop and arrow keys do not change the selection. |
| RmlUi | [Make `ElementImage` a public extension point](rmlui-public-element-image.md) | Subclass the source-tree-only image element and exclude the image header from installation. |
| RmlUi | [Provide optional disclosure semantics](rmlui-details-summary-semantics.md) | Implement `<details>`/`<summary>` activation and expanded-state handling in the accessibility plugin. |
| RmlUi | [Notify observers when document titles change](rmlui-document-title-notifications.md) | Poll `ElementDocument::GetTitle()` after every context update. |
| RmlUi | [Provide a host-independent main-thread dispatch hook](rmlui-main-thread-action-dispatch.md) | Maintain a bridge-owned action queue and an SDL-specific wake-up event. |
| AccessKit | [Map combo-box semantics completely to AT-SPI](accesskit-atspi-combobox-semantics.md) | Publish correct AccessKit data, use active descendants for expanded navigation, and accept that Orca cannot read the collapsed value on focus. |
| AccessKit | [Map node levels to AT-SPI](accesskit-atspi-level-attributes.md) | Publish the AccessKit level even though it is currently lost by the Linux adapter. |
| AccessKit | [Expose ARIA state metadata through AT-SPI](accesskit-atspi-aria-state-attributes.md) | Set AccessKit state fields while documenting the corresponding AT-SPI values as unavailable. |
| AccessKit | [Provide word boundaries for AT-SPI text runs](accesskit-atspi-word-boundaries.md) | Verify containing-run word queries and rely on line/newline boundaries for browse-mode navigation. |
| AccessKit | [Provide a portable document text model](accesskit-document-text-model.md) | Expose direct text runs under the document root as a compatibility compromise. |
| AccessKit | [Refresh AT-SPI interfaces on role changes](accesskit-atspi-interface-refresh.md) | Replace the document node identity when switching presentation modes. |
| AccessKit C | [Provide conventional CMake package metadata](accesskit-c-cmake-package.md) | Probe an unversioned system package and repair the source target's include path locally. |

## Observations which are not ready to file

- Orca initially reported `blank` while navigating the prototype document in browse mode. We have not established whether the missing contract is in `rmlui-accessibility`'s text representation, AccessKit's AT-SPI adapter, or Orca. This needs a reduced cross-toolkit comparison before it becomes an upstream proposal.
- RmlUi compound controls can contain non-DOM implementation children. `rmlui-accessibility` currently asks for non-DOM children only for `<select>`, because its popup and options are semantically meaningful. This tag-specific knowledge may become a maintainability problem as more controls are implemented, but the public `include_non_dom_elements` traversal option is sufficient for the prototype. Revisit whether RmlUi needs semantic-child enumeration after at least one more compound control exposes the same problem.
- Direct announcements currently use short-lived AccessKit live-region nodes. This works, releases old nodes, and matches AccessKit's tree-update model, so there is not yet evidence for a separate AccessKit announcement API.

## Before filing an upstream issue

1. Reproduce the limitation against the latest upstream default branch.
2. Reduce it to the smallest test which does not depend on `rmlui-accessibility`.
3. Search for an existing issue or in-progress pull request.
4. Separate required behavior from a suggested API shape.
5. Include platform-consumer evidence where relevant, especially an AT-SPI tree dump and Orca output.
6. Ask whether the maintainer wants one minimal patch or the broader design described here.
