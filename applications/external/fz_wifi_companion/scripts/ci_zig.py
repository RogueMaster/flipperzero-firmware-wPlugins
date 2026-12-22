"""Install the checksum-pinned Windows test compiler into .tools only."""

from pathlib import Path
import hashlib
import urllib.request
import zipfile

root = Path(__file__).resolve().parents[1] / ".tools"
root.mkdir(exist_ok=True)
archive = root / "zig-0.14.1.zip"
url = "https://ziglang.org/download/0.14.1/zig-x86_64-windows-0.14.1.zip"
with urllib.request.urlopen(
    url, timeout=120
) as source:  # nosec B310 # fixed HTTPS compiler release
    data = source.read()
if (
    hashlib.sha256(data).hexdigest()
    != "554f5378228923ffd558eac35e21af020c73789d87afeabf4bfd16f2e6feed2c"
):
    raise SystemExit("Zig archive checksum mismatch")
archive.write_bytes(data)
with zipfile.ZipFile(archive) as package:
    for item in package.infolist():
        path = Path(item.filename)
        if path.is_absolute() or ".." in path.parts or "\\" in item.filename:
            raise SystemExit("Unsafe compiler archive member")
    package.extractall(root)  # nosec B202 # pinned archive digest and checked paths
print(root / "zig-x86_64-windows-0.14.1/zig.exe")
