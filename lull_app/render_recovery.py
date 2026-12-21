"""Exit statuses shared by the native renderers and their Python launchers."""
import signal

# EX_CONFIG is reserved by the native renderers for graphics initialization.
GRAPHICS_UNAVAILABLE = 78
GRAPHICS_SIGNALS = (signal.SIGABRT, signal.SIGBUS, signal.SIGSEGV)
MESA_SOFTWARE_ENV = {"LIBGL_ALWAYS_SOFTWARE": "1"}


def retryable_renderer_exit(status):
    return status == GRAPHICS_UNAVAILABLE or any(
        status in (-sig, 128 + sig) for sig in GRAPHICS_SIGNALS
    )
