#!/usr/bin/env python3
"""Keep tracked conversation vectors tied to host regression tests."""

from pathlib import Path
import re


ROOT = Path(__file__).resolve().parent.parent
VECTOR_DIR = ROOT / "lib/host_tests/vectors"
SOURCES = list((ROOT / "lib/host_tests").glob("test_*.c"))
MAKEFILE = (ROOT / "Makefile").read_text()
SUFFIXES = {".hfvec", ".uhfvec", ".samvec"}


def main():
    vectors = {path.name for path in VECTOR_DIR.iterdir() if path.is_file()}
    if not vectors or any(Path(name).suffix not in SUFFIXES for name in vectors):
        raise SystemExit("Only executable HF, UHF, and SAM vectors belong in vectors/")

    used = set()
    for source in SOURCES:
        text = source.read_text()
        referenced = set(re.findall(r"lib/host_tests/vectors/([^\"\s]+)", text))
        if referenced:
            if str(source.relative_to(ROOT)) not in MAKEFILE:
                raise SystemExit(f"Vector test is not linked by Makefile: {source.name}")
            used.update(referenced)
    if vectors != used:
        raise SystemExit(f"Vector inventory mismatch, unused={sorted(vectors-used)}, missing={sorted(used-vectors)}")
    print(f"{len(vectors)} tracked vectors are consumed by host tests")


if __name__ == "__main__":
    main()
