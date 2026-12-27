#!/usr/bin/env python3
"""Download ISS and Tiangong TLEs from Celestrak and write tles.txt."""

from pathlib import Path
from urllib.request import Request, urlopen

URLS = (
    "https://celestrak.org/NORAD/elements/gp.php?CATNR=25544&FORMAT=tle",
    "https://celestrak.org/NORAD/elements/gp.php?CATNR=48274&FORMAT=tle",
)


def fetch(url: str) -> str:
    request = Request(url, headers={"User-Agent": "Nightglass/0.1"})
    with urlopen(request, timeout=30) as response:
        text = response.read().decode("ascii", errors="replace").strip()
    if not text:
        raise SystemExit(f"empty response from {url}")
    lines = [line.rstrip() for line in text.splitlines() if line.strip()]
    if len(lines) < 3:
        raise SystemExit(f"incomplete TLE from {url}")
    return "\n".join(lines)


def main() -> None:
    blocks = [fetch(url) for url in URLS]
    Path("tles.txt").write_text("\n\n".join(blocks) + "\n", encoding="ascii")
    print("wrote tles.txt")


if __name__ == "__main__":
    main()
