import contextlib
import hashlib
import importlib.util
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location(
    "device_package", ROOT / "scripts/package-device.py"
)
package = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package)


class DevicePackageTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.tag = "v1.2.3"
        self.commit = "a" * 40
        self.addCleanup(patch.stopall)
        patch.object(package, "ROOT", self.root).start()
        patch.object(
            package.subprocess,
            "check_output",
            side_effect=[self.commit + "\n", self.tag + "\n"],
        ).start()
        (self.root / "README.md").write_text("Test device release")
        for name in ["LICENSE", "NOTICE", "THIRD_PARTY_NOTICES.md"]:
            (self.root / name).write_text("Test notice: " + name)
        upstream = self.root / "third_party/licenses/test-LICENSE"
        upstream.parent.mkdir(parents=True)
        upstream.write_text("Upstream notice")

    def prepare(self, project):
        (self.root / "release.json").write_text(
            json.dumps(
                {"project": project, "version": "1.2.3", "firmware_sdk": "1.5.1"}
            )
        )
        if project == "fz-wifi":
            for profile in ["wifi", "wifi_legacy"]:
                folder = self.root / ".pio/build" / profile
                folder.mkdir(parents=True)
                for name in ["bootloader.bin", "firmware.bin", "partitions.bin"]:
                    (folder / name).write_bytes((profile + name).encode())
                (folder / "flasher_args.json").write_text(
                    json.dumps(
                        {
                            "bootloader": {"offset": "0x1000"},
                            "partition-table": {"offset": "0x8000"},
                            "app": {"offset": "0x10000"},
                            "write_flash_args": ["--flash_mode", "dio"],
                        }
                    )
                )
        else:
            (self.root / "dist").mkdir()
            (self.root / "dist/fz_wifi_companion.fap").write_bytes(b"test fap")

    def run_package(self, tag=None):
        with patch("sys.argv", ["package-device.py", "--tag", tag or self.tag]):
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(
                io.StringIO()
            ):
                package.main()

    def verify(self, path):
        self.assertEqual(
            path.with_name(path.name + ".sha256").read_text().split()[0],
            hashlib.sha256(path.read_bytes()).hexdigest(),
        )
        with zipfile.ZipFile(path) as archive:
            self.assertEqual(archive.read("LICENSE"), b"Test notice: LICENSE")
            self.assertEqual(archive.read("NOTICE"), b"Test notice: NOTICE")
            self.assertEqual(
                archive.read("THIRD_PARTY_NOTICES.md"),
                b"Test notice: THIRD_PARTY_NOTICES.md",
            )
            self.assertEqual(
                archive.read("third_party/licenses/test-LICENSE"), b"Upstream notice"
            )
            self.assertEqual(
                json.loads(archive.read("component.json"))["commit"], self.commit
            )
            for line in archive.read("SHA256SUMS").decode().splitlines():
                digest, name = line.split("  ")
                self.assertEqual(digest, hashlib.sha256(archive.read(name)).hexdigest())
            return {name: archive.read(name) for name in archive.namelist()}

    def test_both_board_profiles_preserve_sdk_offsets_and_exact_images(self):
        self.prepare("fz-wifi")
        self.run_package()
        archives = sorted((self.root / "release-dist").glob("*.zip"))
        self.assertEqual(len(archives), 2)
        for path in archives:
            data = self.verify(path)
            manifest = json.loads(data["flash-manifest.json"])
            self.assertEqual(
                manifest["flash_files"],
                {
                    "0x1000": "bootloader.bin",
                    "0x8000": "partitions.bin",
                    "0x10000": "firmware.bin",
                },
            )
            self.assertEqual(manifest["after"], "no_reset")
            profile = json.loads(data["component.json"])["variant"]
            self.assertEqual(data["firmware.bin"], (profile + "firmware.bin").encode())
            self.assertIn(b"--after no_reset", data["INSTALL.txt"])

    def test_flipper_has_sdk_and_verifiable_fap(self):
        self.prepare("fz-wifi-companion")
        self.run_package()
        data = self.verify(next((self.root / "release-dist").glob("*.zip")))
        self.assertEqual(data["fz_wifi_companion.fap"], b"test fap")
        self.assertIn(b"1.5.1", data["INSTALL.txt"])

    def test_version_mismatch_fails_before_reading_images(self):
        self.prepare("fz-wifi")
        with self.assertRaises(SystemExit):
            self.run_package("v9.0.0")
        self.assertFalse((self.root / "release-dist").exists())

    def test_tag_must_identify_current_commit(self):
        self.prepare("fz-wifi-companion")
        package.subprocess.check_output.side_effect = [self.commit, "v9.0.0"]
        with self.assertRaises(SystemExit):
            self.run_package()

    def test_missing_image_does_not_create_archive(self):
        self.prepare("fz-wifi")
        (self.root / ".pio/build/wifi/firmware.bin").unlink()
        with self.assertRaises(FileNotFoundError):
            self.run_package()
        self.assertEqual(list((self.root / "release-dist").glob("*.zip")), [])

    def test_existing_archive_is_not_overwritten(self):
        self.prepare("fz-wifi-companion")
        self.run_package()
        path = next((self.root / "release-dist").glob("*.zip"))
        before = path.read_bytes()
        package.subprocess.check_output.side_effect = [self.commit, self.tag]
        with self.assertRaises(FileExistsError):
            self.run_package()
        self.assertEqual(path.read_bytes(), before)


if __name__ == "__main__":
    unittest.main()
