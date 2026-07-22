"""Direct AT-SPI integration tests for the accessibility prototype."""

from __future__ import annotations

import os
import subprocess
import time

import gi
import pytest

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib  # noqa: E402


def find_application(pid: int, timeout: float = 15) -> Atspi.Accessible:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            desktop = Atspi.get_desktop(0)
            for index in range(desktop.get_child_count()):
                application = desktop.get_child_at_index(index)
                if application.get_process_id() == pid:
                    return application
        except GLib.GError:
            pass
        time.sleep(0.05)
    raise TimeoutError("LEGE did not register with AT-SPI")


@pytest.fixture
def lege_application():
    process = subprocess.Popen(
        [os.environ["LEGE_TEST_BINARY"]],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    try:
        application = find_application(process.pid)
        yield application
    finally:
        process.terminate()
        try:
            output, _ = process.communicate(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            output, _ = process.communicate()
        if process.returncode not in (-15, 0):
            pytest.fail(f"LEGE exited with {process.returncode}:\n{output}")


def test_application_is_exposed(lege_application: Atspi.Accessible) -> None:
    assert lege_application.get_name() == "lege"
    assert lege_application.get_role() == Atspi.Role.APPLICATION
    assert lege_application.get_child_count() == 1
