#!/usr/bin/env python3
"""Release workflow contract: both firmware API targets ship, notes come from changelog.md."""
import pathlib

ROOT = pathlib.Path(__file__).parent
release = (ROOT / ".github/workflows/release.yml").read_text()
build = (ROOT / ".github/workflows/build.yml").read_text()

# Official firmware build (API 88.x) and Momentum build (API 87.x) are both attached.
assert "https://up.momentum-fw.dev/firmware/directory.json" in release
assert "--channel=release" in release
assert "ck42x_passvault-${VERSION}.fap" in release
assert "ck42x_passvault-${VERSION}-momentum.fap" in release
assert "dist/ck42x_passvault-${{ github.ref_name }}-momentum.fap" in release

# Release notes are the tag's changelog.md section, never stale hardcoded highlights.
assert "Removed the 20-entry password vault cap" not in release
assert "keep the same format" not in release
assert "changelog.md" in release
assert "release_notes.py" in release

# Notes extractor behaves.
import importlib.util

spec = importlib.util.spec_from_file_location(
    "release_notes", ROOT / "release_notes.py"
)
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
log = "v0.5.0:\n- a\n- b\n\nv0.4.7:\n- c\n"
assert mod.section(log, "v0.5.0") == "- a\n- b"
assert mod.section(log, "0.4.7") == "- c"
try:
    mod.section(log, "v9.9.9")
except SystemExit:
    pass
else:
    raise AssertionError("missing changelog section must fail the release")
assert mod.section((ROOT / "changelog.md").read_text(), "v0.5.0").startswith(
    "- hardened the vault key"
)

assert "python3 test_release_workflow_contract.py" in build
print("release workflow contract OK")
