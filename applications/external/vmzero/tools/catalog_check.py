#!/usr/bin/env python3
"""Check this repo against the Flipper Apps Catalog's submission rules.

`tools/bundle.py` in flipper-application-catalog is the authority, but it clones
`sourcecode.origin` and checks out `commit_sha`, so it cannot run until the repo
is public and pushed. This re-implements the same checks against the working
tree, using the catalog's own Markdown filter, so failures surface before the
pull request instead of after it.

    uv run python tools/catalog_check.py

Exit code 0 means the app would bundle. Needs scratch/catalog (just catalog).
"""
import sys
from pathlib import Path

import yaml
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scratch" / "catalog" / "tools"))

try:
    from markdown import Markdown

    from flipp_catalog.markdown_filter import BasicFormattingEnforcingExtension
except ImportError:
    sys.exit("missing catalog tools: run `just catalog` first")

# Mirrors AppBundler's constants.
SCREEN = (128, 64)
ICON = (10, 10)
DOWNSCALE_FACTORS = (4, 8)
BLACK_THRESHOLD = (15, 15, 15)
PIXEL_BLACK = (0, 0, 0, 255)
PIXEL_TRANSPARENT = (255, 255, 255, 0)


def pixels(img):
    """getdata() is deprecated in Pillow 13; get_flattened_data() is the successor."""
    return (
        img.get_flattened_data()
        if hasattr(img, "get_flattened_data")
        else img.getdata()
    )


class Checker:
    def __init__(self):
        self.failures = []
        self.notes = []

    def fail(self, msg):
        self.failures.append(msg)

    def note(self, msg):
        self.notes.append(msg)

    # -- the checks -------------------------------------------------------

    def manifest(self):
        path = ROOT / "manifest.yml"
        if not path.exists():
            return self.fail("manifest.yml is missing")
        data = yaml.safe_load(path.read_text())
        if not isinstance(data, dict):
            return self.fail("manifest.yml is not a mapping")

        loc = (data.get("sourcecode") or {}).get("location") or {}
        if (data.get("sourcecode") or {}).get("type") != "git":
            self.fail("sourcecode.type must be 'git'")
        sha = loc.get("commit_sha", "")
        if len(sha) != 40:
            self.fail(f"commit_sha must be 40 characters, got {len(sha)}")
        elif set(sha) == {"0"}:
            self.fail(
                "commit_sha is still the placeholder -- set it to the pushed commit"
            )
        if not str(loc.get("origin", "")).startswith(("http", "git@")):
            self.fail(f"sourcecode.origin looks wrong: {loc.get('origin')!r}")

        if not data.get("description"):
            self.fail("description is empty")
        if not data.get("changelog"):
            self.fail("changelog is empty")
        if not data.get("screenshots"):
            self.fail("screenshots is empty; at least one is required")

        # Every "@file" include must exist; @ means "relative to the repo".
        for field in ("description", "changelog"):
            value = str(data.get(field, ""))
            if value.startswith("@"):
                target = ROOT / value[1:]
                if not target.exists():
                    self.fail(f"{field} includes missing file {value[1:]}")
                    continue
                self.markdown(field, target)

        self.manifest_data = data

    def markdown(self, field, path):
        try:
            Markdown(extensions=[BasicFormattingEnforcingExtension()]).convert(
                path.read_text()
            )
        except Exception as e:
            self.fail(
                f"{path.name} (used as {field}) is not catalog-safe Markdown: {e}"
            )

    def application_fam(self):
        # Not a full FAM parse: just pull the few fields the bundler cross-checks.
        text = (ROOT / "application.fam").read_text()
        self.fam = {}
        for key in (
            "appid",
            "name",
            "fap_category",
            "fap_version",
            "fap_author",
            "fap_icon",
            "fap_description",
        ):
            marker = f"{key}="
            i = text.find(marker)
            if i < 0:
                continue
            rest = text[i + len(marker) :].lstrip()
            if rest[:1] in "\"'":
                q = rest[0]
                self.fam[key] = rest[1 : rest.index(q, 1)]
            else:
                self.fam[key] = rest.split(",")[0].split(")")[0].strip()

        for key in ("appid", "name", "fap_category", "fap_version", "fap_icon"):
            if not self.fam.get(key):
                self.fail(f"application.fam: {key} is required by the catalog")

        appid = self.fam.get("appid", "")
        if not appid.replace("_", "").isalnum() or appid != appid.lower():
            self.fail(
                f"appid {appid!r} must be lowercase letters, digits or underscores"
            )
        if not self.fam.get("fap_description"):
            self.note(
                "fap_description is empty; short_description will need to come from manifest.yml"
            )

    def icon(self):
        name = self.fam.get("fap_icon")
        if not name:
            return
        path = ROOT / name
        if not path.exists():
            return self.fail(f"icon {name} does not exist")

        im = Image.open(path)
        if im.size != ICON:
            self.fail(
                f"icon {name} is {im.size[0]}x{im.size[1]}, must be {ICON[0]}x{ICON[1]}"
            )
        if im.mode != "1":
            self.note(
                f"icon {name} mode is {im.mode!r}; 1-bit is what the catalog asks for"
            )

        rgba = im.convert("RGBA")
        bad = [
            p
            for p in pixels(rgba)
            if p[:3] != PIXEL_TRANSPARENT[:3] and p[:3] != PIXEL_BLACK[:3]
        ]
        if bad:
            self.fail(
                f"icon {name} is not purely black and white ({len(bad)} off-colour pixels, e.g. {bad[0]})"
            )

    def screenshots(self):
        for entry in self.manifest_data.get("screenshots", []):
            path = ROOT / entry
            if not path.exists():
                self.fail(f"screenshot {entry} does not exist")
                continue

            im = Image.open(path)
            if im.width < im.height:
                self.fail(f"screenshot {entry} is portrait; only landscape is allowed")
                continue

            fx, fy = im.width // SCREEN[0], im.height // SCREEN[1]
            if fx != fy or fx not in DOWNSCALE_FACTORS:
                self.fail(
                    f"screenshot {entry} is {im.width}x{im.height}; expected a "
                    f"{DOWNSCALE_FACTORS} multiple of {SCREEN[0]}x{SCREEN[1]} (512x256 or 1024x512)"
                )
                continue

            # The bundler thresholds each pixel to transparent-or-black. A shot
            # whose ink is grey would survive here but render oddly, so report it.
            rgba = im.convert("RGBA")
            grey = sum(
                1
                for p in pixels(rgba)
                if p[:3] != (0, 0, 0)
                and p[:3] != (255, 255, 255)
                and all(c == p[0] for c in p[:3])
                and BLACK_THRESHOLD[0] < p[0] < 240
            )
            if grey:
                self.note(
                    f"screenshot {entry} has {grey} mid-grey pixels; the catalog flattens them to black"
                )
            if im.mode not in ("RGB", "RGBA", "P"):
                self.note(f"screenshot {entry} mode is {im.mode!r}")

    def run(self):
        self.manifest()
        if not hasattr(self, "manifest_data"):
            self.report()
            return
        self.application_fam()
        self.icon()
        self.screenshots()
        self.report()

    def report(self):
        for n in self.notes:
            print(f"note: {n}")
        for f in self.failures:
            print(f"FAIL: {f}")
        if not self.failures:
            print("OK: repo satisfies the catalog's submission checks")
        print(f"--- {len(self.failures)} failure(s), {len(self.notes)} note(s)")
        sys.exit(1 if self.failures else 0)


if __name__ == "__main__":
    Checker().run()
