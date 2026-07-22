"""Small end-to-end check that Orca presents LEGE accessibility events."""

from __future__ import annotations

import json
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import sys
import time

import gi
import pytest

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib  # noqa: E402


def wait_for_application(pid: int) -> Atspi.Accessible:
    deadline = time.monotonic() + 15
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


def walk(root: Atspi.Accessible):
    yield root
    for index in range(root.get_child_count()):
        yield from walk(root.get_child_at_index(index))


def wait_for_orca(process: subprocess.Popen[bytes]) -> None:
    deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        if process.poll() is not None:
            raise RuntimeError(f"Orca exited early with status {process.returncode}")
        result = subprocess.run(
            [
                "gdbus", "call", "--session",
                "--dest", "org.gnome.Orca1.Service",
                "--object-path", "/org/gnome/Orca1/Service",
                "--method", "org.gnome.Orca1.Service.GetVersion",
            ],
            capture_output=True,
            check=False,
        )
        if result.returncode == 0:
            return
        time.sleep(0.05)
    raise TimeoutError("Orca did not expose its remote-control service")


def wait_for_speech(log_path: Path, expected: str) -> None:
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        if log_path.exists():
            records = [json.loads(line) for line in log_path.read_text().splitlines()]
            if any(record.get("kind") == "speech" and expected in record.get("text", "")
                   for record in records):
                return
        time.sleep(0.05)
    raise TimeoutError(f"Orca did not speak {expected!r}")


def test_orca_presents_direct_announcement(tmp_path: Path) -> None:
    orca_binary = shutil.which("orca")
    if orca_binary is None:
        pytest.skip("Orca is not installed")

    app = subprocess.Popen([os.environ["LEGE_TEST_BINARY"]])
    orca: subprocess.Popen[bytes] | None = None
    try:
        application = wait_for_application(app.pid)

        environment = os.environ.copy()
        for variable, directory in (
            ("HOME", "home"),
            ("XDG_DATA_HOME", "data"),
            ("XDG_CONFIG_HOME", "config"),
            ("XDG_CACHE_HOME", "cache"),
            ("XDG_STATE_HOME", "state"),
        ):
            path = tmp_path / directory
            path.mkdir()
            environment[variable] = str(path)
        orca_prefix = Path(orca_binary).parent.parent
        orca_modules = orca_prefix / "lib/python3/dist-packages"
        if not (orca_modules / "orca").is_dir():
            pytest.skip("The installed Orca does not expose its Python modules")
        environment.update({
            "BRLAPI_HOST": "127.0.0.1:9999",
            "GDK_BACKEND": "x11",
            "GSETTINGS_BACKEND": "memory",
            "ORCA_TEST_RPC_SECRET": secrets.token_hex(32),
            "ORCA_TEST_SPEECH_SERVER_FACTORY": "orca_dummy_speech",
            "PYTHONPATH": os.pathsep.join((str(Path(__file__).parent), str(orca_modules))),
            "XDG_DATA_DIRS": f"{orca_prefix / 'share'}:/usr/share",
        })

        # Start Orca's main module directly. Its CLI rejects any second Orca
        # process globally, even though this one is isolated on a private bus.
        orca = subprocess.Popen(
            [sys.executable, str(Path(__file__).with_name("orca_test_runner.py"))],
            env=environment,
        )
        wait_for_orca(orca)

        speech_log = tmp_path / "speech.jsonl"
        result = subprocess.run(
            [
                "gdbus", "call", "--session",
                "--dest", "org.gnome.Orca1.Service",
                "--object-path", "/org/gnome/Orca1/Service/SpeechPresenter",
                "--method", "org.gnome.Orca1.SpeechPresenter.SetLogFileForTesting",
                environment["ORCA_TEST_RPC_SECRET"], str(speech_log),
            ],
            capture_output=True,
            text=True,
            check=False,
        )
        assert result.returncode == 0, result.stderr

        button = next(
            node for node in walk(application)
            if node.get_role() == Atspi.Role.PUSH_BUTTON
            and node.get_name() == "Direct announcement"
        )
        assert Atspi.Action.do_action(button, 0)
        wait_for_speech(speech_log, "Direct game announcement")
    finally:
        for process in (orca, app):
            if process is not None and process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
