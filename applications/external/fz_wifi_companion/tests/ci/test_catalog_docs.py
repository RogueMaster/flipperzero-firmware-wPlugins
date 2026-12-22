from pathlib import Path
import re
import struct
import unittest

ROOT = Path(__file__).resolve().parents[2]
CATALOG_FILES = [
    ROOT / "docs/catalog/README.md",
    ROOT / "docs/catalog/changelog.md",
]


class CatalogDocsTests(unittest.TestCase):
    def check_strict_markdown(self, path):
        text = path.read_text(encoding="utf-8")
        self.assertTrue(text.strip(), f"{path.name} must not be empty")
        self.assertNotIn(
            "`", text, f"{path.name} must not contain backticks or code fences"
        )
        self.assertNotRegex(
            text, r"(?m)^#{3,}\s", f"{path.name} exceeds max header depth 2"
        )
        self.assertNotRegex(
            text,
            r"(?m)^\s*([-*_])\s*\1\s*\1[\s\1]*$",
            f"{path.name} must not contain horizontal rules",
        )
        self.assertNotRegex(
            text, r"(?m)^\s*>", f"{path.name} must not contain blockquotes"
        )
        self.assertNotRegex(
            text, r"(?m)^    \S", f"{path.name} must not contain indented code blocks"
        )
        self.assertNotRegex(
            text, r"!\[[^\]]*\]\(", f"{path.name} must not contain inline images"
        )
        self.assertNotRegex(
            text, r"<[A-Za-z/][^>]*>", f"{path.name} must not contain HTML tags"
        )
        self.assertNotRegex(
            text, r"&[A-Za-z0-9#]+;", f"{path.name} must not contain HTML entities"
        )
        self.assertNotRegex(
            text,
            r"(?m)^\[[^\]]+\]:\s+\S",
            f"{path.name} must not contain reference-style links",
        )
        return text

    def test_catalog_markdown_matches_flipper_store_rules(self):
        for path in CATALOG_FILES:
            self.assertTrue(path.is_file(), f"Missing {path}")
            self.check_strict_markdown(path)

    def test_catalog_description_covers_firmware_and_limitations(self):
        text = (ROOT / "docs/catalog/README.md").read_text(encoding="utf-8")
        self.assertIn("https://github.com/securecodelabs/fz-wifi", text)
        self.assertIn("https://github.com/securecodelabs/fz-wifi/releases", text)
        self.assertIn("2.4 GHz", text)

    def test_catalog_changelog_includes_current_version(self):
        header = (ROOT / "src/version.h").read_text(encoding="utf-8")
        major = re.search(r"#define FW_VERSION_MAJOR (\d+)", header)[1]
        minor = re.search(r"#define FW_VERSION_MINOR (\d+)", header)[1]
        changelog = (ROOT / "docs/catalog/changelog.md").read_text(encoding="utf-8")
        self.assertRegex(changelog, rf"(?m)^## v{major}\.{minor}\b")

    def test_app_icon_is_10x10_png(self):
        data = (ROOT / "assets/wifi.png").read_bytes()
        self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
        width, height = struct.unpack(">II", data[16:24])
        self.assertEqual((width, height), (10, 10))

    def test_catalog_screenshots_are_valid_flipper_pngs(self):
        shots = sorted((ROOT / "docs/catalog/screenshots").glob("*.png"))
        self.assertGreaterEqual(
            len(shots), 1, "At least one catalog screenshot is required"
        )
        for shot in shots:
            data = shot.read_bytes()
            self.assertEqual(
                data[:8], b"\x89PNG\r\n\x1a\n", f"{shot.name} is not a PNG"
            )
            width, height = struct.unpack(">II", data[16:24])
            self.assertIn(
                (width, height),
                {(512, 256), (1024, 512)},
                f"{shot.name} has unsupported size {width}x{height}",
            )


if __name__ == "__main__":
    unittest.main()
