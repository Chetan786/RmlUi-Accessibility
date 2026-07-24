#!/usr/bin/env python3
"""Run the accessibility tests in an isolated X11 and AT-SPI session."""

from __future__ import annotations

import os
from pathlib import Path
import signal
import shutil
import subprocess
import sys
import tempfile
import time


SKIP = 77
INSIDE_SESSION = "--inside-session"
BUS_LAUNCHER = Path("/usr/libexec/at-spi-bus-launcher")
REGISTRY = Path("/usr/libexec/at-spi2-registryd")


def skip(reason: str) -> int:
    print(f"SKIP: {reason}", file=sys.stderr)
    return SKIP


def wait_for_bus_name(name: str, address: str | None = None) -> bool:
    bus = ["--address", address] if address else ["--session"]
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        result = subprocess.run(
            [
                "gdbus", "call", *bus,
                "--dest", "org.freedesktop.DBus",
                "--object-path", "/org/freedesktop/DBus",
                "--method", "org.freedesktop.DBus.NameHasOwner",
                name,
            ],
            capture_output=True,
            text=True,
            check=False,
        )
        if result.returncode == 0 and result.stdout.strip() == "(true,)":
            return True
        time.sleep(0.05)
    return False


def get_accessibility_bus_address() -> str | None:
    if not wait_for_bus_name("org.a11y.Bus"):
        return None
    result = subprocess.run(
        [
            "gdbus", "call", "--session",
            "--dest", "org.a11y.Bus",
            "--object-path", "/org/a11y/bus",
            "--method", "org.a11y.Bus.GetAddress",
        ],
        capture_output=True,
        text=True,
        check=False,
    )
    output = result.stdout.strip()
    if result.returncode == 0 and output.startswith("('") and output.endswith("',)"):
        return output[2:-3]
    return None


def start_xvfb(environment: dict[str, str]) -> tuple[subprocess.Popen[bytes], str]:
    read_fd, write_fd = os.pipe()
    process = subprocess.Popen(
        [
            "Xvfb", "-displayfd", str(write_fd),
            "-screen", "0", "1280x720x24", "-nolisten", "tcp",
        ],
        env=environment,
        pass_fds=(write_fd,),
        start_new_session=True,
    )
    os.close(write_fd)
    with os.fdopen(read_fd) as display_pipe:
        display = display_pipe.readline().strip()
    if not display:
        os.killpg(process.pid, signal.SIGTERM)
        raise RuntimeError("Xvfb did not report a display number")
    return process, f":{display}"


def terminate(processes: list[subprocess.Popen[bytes]]) -> None:
    """Terminate each test daemon and any descendants it spawned."""
    for process in reversed(processes):
        if process.poll() is None:
            try:
                os.killpg(process.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass
    for process in reversed(processes):
        try:
            process.wait(timeout=2)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            process.wait()


def run_inside_session(binary: str) -> int:
    environment = os.environ.copy()
    environment.pop("AT_SPI_BUS_ADDRESS", None)
    environment.pop("DISPLAY", None)
    environment.pop("WAYLAND_DISPLAY", None)
    environment.update({
        "GSETTINGS_BACKEND": "memory",
        "SDL_VIDEO_DRIVER": "x11",
        "SDL_GPU_DRIVER": "vulkan",
        "RMLUI_ACCESSIBILITY_TEST_BINARY": str(Path(binary).resolve()),
    })
    lavapipe = Path("/usr/share/vulkan/icd.d/lvp_icd.json")
    if lavapipe.exists():
        environment["VK_DRIVER_FILES"] = str(lavapipe)

    processes: list[subprocess.Popen[bytes]] = []
    try:
        xvfb, environment["DISPLAY"] = start_xvfb(environment)
        processes.append(xvfb)

        launcher = subprocess.Popen(
            [str(BUS_LAUNCHER), "--launch-immediately", "--a11y=1", "--screen-reader=0"],
            env=environment,
            start_new_session=True,
        )
        processes.append(launcher)
        address = get_accessibility_bus_address()
        if address is None:
            raise RuntimeError("Could not obtain the private AT-SPI bus address")
        environment["AT_SPI_BUS_ADDRESS"] = address

        registry = subprocess.Popen([str(REGISTRY)], env=environment, start_new_session=True)
        processes.append(registry)
        if not wait_for_bus_name("org.a11y.atspi.Registry", address):
            raise RuntimeError("The AT-SPI registry did not start")

        test_name = (
            "test_orca.py"
            if environment.get("RMLUI_ACCESSIBILITY_TEST") == "orca"
            else "test_accessibility.py"
        )
        test_file = Path(__file__).with_name(test_name)
        return subprocess.run(
            [sys.executable, "-m", "pytest", "-v", str(test_file)],
            env=environment,
            check=False,
        ).returncode
    finally:
        terminate(processes)


def main() -> int:
    if len(sys.argv) == 3 and sys.argv[1] == INSIDE_SESSION:
        return run_inside_session(sys.argv[2])
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <rmlui-accessibility-example>", file=sys.stderr)
        return 2

    for command in ("Xvfb", "dbus-run-session", "gdbus"):
        if shutil.which(command) is None:
            return skip(f"{command} is not installed")
    for executable in (BUS_LAUNCHER, REGISTRY):
        if not executable.exists():
            return skip(f"{executable} is not installed")

    with tempfile.TemporaryDirectory(
        prefix="rmlui-accessibility-", ignore_cleanup_errors=True
    ) as sandbox:
        environment = os.environ.copy()
        environment["XDG_RUNTIME_DIR"] = str(Path(sandbox) / "runtime")
        Path(environment["XDG_RUNTIME_DIR"]).mkdir(mode=0o700)
        return subprocess.run(
            [
                "dbus-run-session", "--",
                sys.executable, __file__, INSIDE_SESSION, sys.argv[1],
            ],
            env=environment,
            check=False,
        ).returncode


if __name__ == "__main__":
    raise SystemExit(main())
