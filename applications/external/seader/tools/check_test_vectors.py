#!/usr/bin/env python3
"""Keep tracked conversation vectors tied to host regression tests."""

from pathlib import Path
import re


ROOT = Path(__file__).resolve().parent.parent
VECTOR_DIR = ROOT / "lib/host_tests/vectors"
SOURCES = list((ROOT / "lib/host_tests").glob("test_*.c"))
MAKEFILE = (ROOT / "Makefile").read_text()
SUFFIXES = {".hfvec", ".uhfvec", ".samvec"}


def code_without_comments(source):
    """Keep quoted C strings while masking line and block comments."""
    result = []
    index = 0
    state = "code"
    while index < len(source):
        char = source[index]
        next_char = source[index + 1] if index + 1 < len(source) else ""
        if state == "code":
            if char == '"':
                state = "string"
                result.append(char)
            elif char == "'":
                state = "character"
                result.append(char)
            elif char == "/" and next_char in ("/", "*"):
                state = "line" if next_char == "/" else "block"
                result.extend("  ")
                index += 1
            else:
                result.append(char)
        elif state in ("string", "character"):
            result.append(char)
            if char == "\\" and next_char:
                result.append(next_char)
                index += 1
            elif char == ('"' if state == "string" else "'"):
                state = "code"
        elif state == "line":
            result.append("\n" if char == "\n" else " ")
            if char == "\n":
                state = "code"
        else:
            result.append(" ")
            if char == "*" and next_char == "/":
                result.append(" ")
                index += 1
                state = "code"
        index += 1
    return "".join(result)


def main():
    vectors = {path.name for path in VECTOR_DIR.iterdir() if path.is_file()}
    if not vectors or any(Path(name).suffix not in SUFFIXES for name in vectors):
        raise SystemExit("Only executable HF, UHF, and SAM vectors belong in vectors/")

    used = set()
    for source in SOURCES:
        text = code_without_comments(source.read_text())
        referenced = set(re.findall(r'"lib/host_tests/vectors/([^"\s]+)"', text))
        if referenced:
            if str(source.relative_to(ROOT)) not in MAKEFILE:
                raise SystemExit(
                    f"Vector test is not linked by Makefile: {source.name}"
                )
            used.update(referenced)
    if vectors != used:
        raise SystemExit(
            f"Vector inventory mismatch, unused={sorted(vectors-used)}, missing={sorted(used-vectors)}"
        )
    print(f"{len(vectors)} tracked vectors are consumed by host tests")


if __name__ == "__main__":
    main()
