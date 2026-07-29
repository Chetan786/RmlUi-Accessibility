# Accessibility example

This SDL3/SDL_gpu application is both an integration example and the executable
fixture used by the Linux end-to-end tests. It intentionally exercises a broad
set of semantics, dynamic mutations, actions, text editing, announcements, and
document lifecycle behavior in one window.

The host-specific code demonstrates the required separation between:

- SDL input and rendering;
- RmlUi context updates;
- worker-thread AccessKit wake notifications;
- main-thread accessibility action processing; and
- incremental accessibility publication.

Useful keyboard controls:

| Key | Behavior |
| --- | --- |
| F2 | Hide or show the main document |
| F3 | Send a direct announcement while documents may be hidden |
| F4 / F5 | Unload / reload the main document |
| F6 | Hide or show a radio-group member |
| F7 | Load or unload a second overlay document |
| F8 | Hide or show the overlay document |
| F9 | Move the overlay behind or in front of the main document |

Buttons in the document exercise presentation-mode replacement, live regions,
relation invalidation, progress values, subtree visibility, and dynamic text
and topology changes. Keep these interactions deterministic: the AT-SPI tests
drive the same executable by synthesizing input and observing its exported tree.

SDL-specific event delivery must not migrate into the plugin library. Other
hosts may use any thread-safe wake mechanism, provided they drain
`ProcessPendingActions()` on the RmlUi thread using the ordering documented in
the top-level README.
