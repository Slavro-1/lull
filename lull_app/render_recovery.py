"""Shared graphics recovery for the native launchers."""
from pathlib import Path
import signal

# EX_CONFIG is reserved by the native renderers for graphics initialization.
GRAPHICS_UNAVAILABLE = 78
GRAPHICS_SIGNALS = (signal.SIGABRT, signal.SIGBUS, signal.SIGSEGV)
MESA_EGL_MANIFESTS = (
    Path("/etc/glvnd/egl_vendor.d/50_mesa.json"),
    Path("/usr/local/share/glvnd/egl_vendor.d/50_mesa.json"),
    Path("/usr/share/glvnd/egl_vendor.d/50_mesa.json"),
)


def mesa_software_environment(env):
    """Route only the retry through Mesa on hybrid and proprietary NVIDIA systems."""
    retry_env = dict(env, LIBGL_ALWAYS_SOFTWARE="1", __GLX_VENDOR_LIBRARY_NAME="mesa")
    retry_env.pop("__NV_PRIME_RENDER_OFFLOAD", None)
    retry_env.pop("__NV_PRIME_RENDER_OFFLOAD_PROVIDER", None)
    for manifest in MESA_EGL_MANIFESTS:
        if manifest.is_file():
            retry_env["__EGL_VENDOR_LIBRARY_FILENAMES"] = str(manifest)
            break
    return retry_env


def retryable_renderer_exit(status):
    return status == GRAPHICS_UNAVAILABLE or any(
        status in (-sig, 128 + sig) for sig in GRAPHICS_SIGNALS
    )
