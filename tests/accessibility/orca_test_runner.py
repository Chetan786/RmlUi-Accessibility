"""Start Orca without its global same-user process check."""

# Orca's CLI imports these managers before the main module. Preserve that
# bootstrap order while bypassing only the CLI's global process-name check.
from orca import (  # noqa: F401
    debug,
    debugging_tools_manager,
    extension_loader,
    gsettings_registry,
    messages,
    screen_reader_manager,
    speech_manager,
)
from orca import orca


raise SystemExit(orca.main())
