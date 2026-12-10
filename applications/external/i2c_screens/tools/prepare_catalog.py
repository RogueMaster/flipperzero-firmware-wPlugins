"""Generate a catalog manifest from committed, unmodified qFlipper screenshots."""

import argparse
import io
from pathlib import Path
import subprocess
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
SCREENSHOTS = (
    "main.png",
    "tests.png",
    "diagnostics.png",
    "diagnostics-write.png",
    "glyph-editor.png",
    "pin-mapping.png",
)
ALLOWED_SIZES = {(512, 256), (1024, 512)}


def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args])


def read_blob(commit, name):
    return git("show", f"{commit}:{name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output", type=Path, default=ROOT / "dist/catalog/manifest.yml"
    )
    args = parser.parse_args()
    sha = git("rev-parse", "HEAD").decode().strip()
    if git("status", "--porcelain"):
        raise ValueError(
            "Commit or remove pending changes before generating the manifest."
        )
    tracked = set(git("ls-tree", "-r", "--name-only", sha).decode().splitlines())
    selected = [
        f"screenshots/{name}"
        for name in SCREENSHOTS
        if f"screenshots/{name}" in tracked
    ]
    if "screenshots/main.png" not in selected:
        raise ValueError(
            "Commit the original qFlipper PNG as screenshots/main.png first."
        )
    for name in selected:
        with Image.open(io.BytesIO(read_blob(sha, name))) as img:
            if img.format != "PNG" or img.size not in ALLOWED_SIZES:
                raise ValueError(f"{name}: expected a 512x256 or 1024x512 PNG")
            if img.convert("RGBA").getchannel("A").getextrema() != (255, 255):
                raise ValueError(f"{name}: unexpected transparency")
            img.load()  # The official bundler handles pixel conversion.
    with Image.open(io.BytesIO(read_blob(sha, "icon.png"))) as icon:
        if icon.format != "PNG" or icon.size != (10, 10) or icon.mode != "1":
            raise ValueError("icon.png must be a 10x10 1-bit PNG")
        icon.load()
    template = read_blob(sha, "catalog/manifest.yml.example").decode()
    for name in ("application.fam", "docs/description.md", "docs/changelog.md"):
        read_blob(sha, name)
    text = template.split("screenshots:", 1)[0].replace(
        "REPLACE_WITH_FULL_VALIDATED_SOURCE_COMMIT", sha
    )
    text = (
        "\n".join(line for line in text.splitlines() if not line.startswith("#")) + "\n"
    )
    text += "screenshots:\n" + "".join(f"  - {name}\n" for name in selected)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(text, encoding="utf-8")
    print(f"Manifest: {args.output}\nSource: {sha}\nScreenshots: {len(selected)}")
    print(
        "Confirm original qFlipper provenance and run the official catalog bundler before submission."
    )


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        print(f"Catalog preparation failed: {error}", file=sys.stderr)
        sys.exit(1)
