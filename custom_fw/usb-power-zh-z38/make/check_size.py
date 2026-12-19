#!/usr/bin/env python3
import sys
from pathlib import Path

image = Path(sys.argv[1])
limit = int(sys.argv[2], 0)
size = image.stat().st_size
if size > limit:
    raise SystemExit(f"{image}: {size} bytes exceeds the {limit}-byte limit")
print(f"{image}: {size} bytes (limit {limit})")
