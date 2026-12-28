#!/usr/bin/env python3
"""GUI transport and local installer tests without serial hardware or package downloads."""
import os
import pathlib
import shlex
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
import flipperpass_gui as gui
import flipperpass_usb_input as protocol


class Connection:
    def __init__(self, hello, stop=None, short_frame=False):
        self.hello = hello
        self.stop = stop
        self.short_frame = short_frame
        self.writes = []
        self.closed = False

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.closed = True

    def reset_input_buffer(self):
        pass

    def flush(self):
        pass

    def write(self, data):
        self.writes.append(data)
        return len(data) - 1 if self.short_frame and len(self.writes) > 1 else len(data)

    def read(self, length):
        if self.stop:
            self.stop.set()
        return self.hello[:length]


class DesktopTests(unittest.TestCase):
    def setUp(self):
        self.sid = bytes(range(16))
        self.secret = bytes(range(16, 32))
        self.stop = threading.Event()
        self.events = []

    def hello(self, mode):
        return b"FPSI" + bytes([1, mode]) + self.sid

    def run_transfer(self, connection, payload, mode):
        def factory(port, speed, **kwargs):
            self.assertEqual(port, "test-port")
            self.assertEqual(speed, 115200)
            return connection

        return gui.transfer(
            factory,
            "test-port",
            self.secret,
            mode,
            payload,
            self.stop,
            lambda kind, value: self.events.append(kind),
            hold_seconds=0,
        )

    def test_record_and_password_frames(self):
        for mode, payload in (
            (
                protocol.MODE_RECORD,
                protocol.record_payload(
                    "Example", "user", "fake-test-password", "example.test"
                ),
            ),
            (protocol.MODE_PASSWORD, b"test-password"),
        ):
            connection = Connection(self.hello(mode))
            self.events.clear()
            self.assertTrue(self.run_transfer(connection, payload, mode))
            self.assertTrue(connection.closed)
            self.assertEqual(self.events, ["sent"])
            self.assertEqual(connection.writes[0], b"?\n")
            self.assertEqual(len(connection.writes), 2)
            frame = connection.writes[1]
            self.assertNotIn(payload, frame)
            key = HKDF(
                algorithm=hashes.SHA256(), length=32, salt=self.sid, info=protocol.INFO
            ).derive(self.secret)
            self.assertEqual(
                AESGCM(key).decrypt(frame[24:36], frame[36:], frame[:36]), payload
            )
            self.assertNotIn("saved", self.events)

    def test_wrong_mode_sends_no_encrypted_frame(self):
        connection = Connection(self.hello(protocol.MODE_PASSWORD))
        with self.assertRaises(ValueError):
            self.run_transfer(connection, b"abcdef", protocol.MODE_RECORD)
        self.assertEqual(connection.writes, [b"?\n"])
        self.assertTrue(connection.closed)
        self.assertEqual(self.events, [])

    def test_cancel_during_handshake(self):
        connection = Connection(self.hello(protocol.MODE_PASSWORD), stop=self.stop)
        self.assertFalse(
            self.run_transfer(connection, b"password", protocol.MODE_PASSWORD)
        )
        self.assertEqual(connection.writes, [b"?\n"])
        self.assertTrue(connection.closed)
        self.assertEqual(self.events, [])

    def test_cancel_before_open(self):
        self.stop.set()
        connection = Connection(self.hello(protocol.MODE_PASSWORD))
        self.assertFalse(
            self.run_transfer(connection, b"password", protocol.MODE_PASSWORD)
        )
        self.assertFalse(connection.writes)

    def test_short_write_no_success(self):
        connection = Connection(self.hello(protocol.MODE_PASSWORD), short_frame=True)
        with self.assertRaises(OSError):
            self.run_transfer(connection, b"password", protocol.MODE_PASSWORD)
        self.assertTrue(connection.closed)
        self.assertEqual(self.events, [])

    def test_pairing_and_generation(self):
        self.assertEqual(gui.pairing_secret(self.secret.hex()), self.secret)
        for code in ("", "z" * 32, "1" * 31, "1" * 33):
            with self.assertRaises(ValueError):
                gui.pairing_secret(code)
        for _ in range(20):
            password = gui.generate_password()
            self.assertEqual(len(password), 32)
            protocol.printable_ascii(password, 64, required=True)

    def test_cli_dispatch(self):
        with patch.object(
            sys, "argv", ["flipperpass", "--cli", "--record"]
        ), patch.object(gui, "cli_main") as cli:
            gui.main()
            cli.assert_called_once_with()
            self.assertEqual(sys.argv, ["flipperpass", "--record"])


@unittest.skipUnless(os.name == "posix", "POSIX installer smoke test")
class InstallerTest(unittest.TestCase):
    def test_install_launcher_and_path_are_idempotent(self):
        # Fake the venv/dependency installation; use the actual Python for the
        # installer launcher generator and GUI --help dispatch. No network.
        with tempfile.TemporaryDirectory(prefix="flipperpass installer ") as folder:
            temp = pathlib.Path(folder)
            home = temp / "test home"
            home.mkdir()
            fake = temp / "python shim"
            fake.write_text(
                "#!" + sys.executable + "\n"
                "import os, pathlib, sys\n"
                "args=sys.argv[1:]\n"
                "if args[:2]==['-m','venv']:\n"
                "    path=pathlib.Path(args[2])/'bin'/'python'\n"
                "    path.parent.mkdir(parents=True,exist_ok=True)\n"
                "    path.write_text("
                + repr(
                    "#!/bin/sh\n"
                    'case "$*" in *"pip install"*) exit 0;; *"import tkinter, serial, cryptography"*) exit 0;; esac\n'
                    "exec " + shlex.quote(sys.executable) + ' "$@"\n'
                )
                + ")\n"
                "    path.chmod(0o700)\n"
                "else:\n"
                "    os.execv("
                + repr(sys.executable)
                + ",["
                + repr(sys.executable)
                + ",*args])\n"
            )
            fake.chmod(0o700)
            env = dict(
                os.environ,
                HOME=str(home),
                XDG_DATA_HOME=str(home / "user data"),
                PYTHON=str(fake),
                SHELL="/bin/zsh",
            )
            env.pop("ZDOTDIR", None)
            for _ in range(2):
                result = subprocess.run(
                    ["sh", str(ROOT / "install-desktop.sh"), "--add-path"],
                    env=env,
                    cwd=temp,
                    capture_output=True,
                    text=True,
                )
                self.assertEqual(result.returncode, 0, result.stderr)
            launcher = home / ".local/bin/flipperpass"
            result = subprocess.run(
                [str(launcher), "--help"],
                cwd=temp,
                env=env,
                capture_output=True,
                text=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("Open the local desktop GUI", result.stdout)
            self.assertEqual(
                (home / ".zshrc").read_text().count("# FlipperPass Desktop PATH"), 1
            )
            launcher.write_text("unrelated command\n")
            result = subprocess.run(
                ["sh", str(ROOT / "install-desktop.sh")],
                env=env,
                cwd=temp,
                capture_output=True,
                text=True,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual(launcher.read_text(), "unrelated command\n")


if __name__ == "__main__":
    unittest.main(verbosity=2)
