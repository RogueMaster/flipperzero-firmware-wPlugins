#!/usr/bin/env python3
"""`just launch`: upload and start the app, then prove the upload happened.

`ufbt launch` reports success even when it did not install anything. Its upload
step only sends the .fap when the device's copy differs (FlipperStorageOperations
.recursive_send compares MD5s), and its "close the running app" loop gives up
after ten tries -- but the script's exit status only reflects the final
`loader open`. The result is a stale binary running on the device while `just
launch` prints a happy log, which cost a whole debugging session: a fix was
"confirmed" against an old build.

So this wrapper does what runfap.py should: runs the upload, then asks the device
for the MD5 of the file it is about to run and compares it with the local build.
A mismatch, a missing file or an unparsable log is a hard failure with the port
still closed, so it cannot be mistaken for a good deploy.

Nothing here re-derives ufbt's paths: the local file and its remote target are
read out of ufbt's own log line, so they stay correct if the appid or the app's
category changes.
"""
import argparse
import hashlib
import re
import subprocess
import sys

from flipper_mcp.transport import Flipper

# `Installing "<local>" to <remote>` is runfap.py's first line per file.
INSTALL_LINE = re.compile(r'Installing "(?P<local>[^"]+)" to (?P<remote>\S+)')
# ufbt colours its log, and the reset lands right after the path.
ANSI = re.compile(r"\x1b\[[0-9;]*m")
# march = the command's own echo, then the hash or an error, then the prompt.
MD5_OK = re.compile(r"^[0-9a-f]{32}$", re.M)
MD5_ERR = "Storage error"


def local_md5(path):
    with open(path, "rb") as fh:
        return hashlib.md5(fh.read()).hexdigest()


def run_ufbt(extra):
    cmd = ["ufbt", "launch", *extra]
    print("+ " + " ".join(cmd), file=sys.stderr)
    proc = subprocess.run(cmd, capture_output=True, text=True)
    # ufbt writes its log to stderr; keep both, the install line can be in either.
    output = ANSI.sub("", proc.stdout + proc.stderr)
    print(output, end="" if output.endswith("\n") else "\n", file=sys.stderr)
    return proc.returncode, output


def device_md5(remote):
    """The MD5 the device reports for remote, or None when the file is not there."""
    with Flipper() as f:
        reply = f.cli(f'storage md5 "{remote}"')
    for line in reply.splitlines():
        line = line.strip()
        if MD5_OK.match(line):
            return line
    if MD5_ERR in reply:
        return None
    raise RuntimeError(f"unexpected reply to storage md5: {reply!r}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument(
        "args", nargs=argparse.REMAINDER, help="passed through to `ufbt launch`"
    )
    opts = ap.parse_args()

    code, output = run_ufbt(opts.args)
    if code != 0:
        print(f"ufbt launch failed (exit {code}); nothing to verify", file=sys.stderr)
        return code

    installs = list(INSTALL_LINE.finditer(output))
    if not installs:
        print(
            "ufbt launch printed no install line, so it cannot be verified. "
            "Was the build skipped or the app not found?",
            file=sys.stderr,
        )
        return 1

    # The app that runs is the last one deployed (extra launch args pick a host).
    local, remote = installs[-1].group("local"), installs[-1].group("remote")
    want = local_md5(local)

    try:
        got = device_md5(remote)
    except Exception as exc:  # noqa: BLE001 -- any port problem is a failed deploy
        print(f"cannot verify {remote}: {exc}", file=sys.stderr)
        return 1

    if got is None:
        print(f"VERIFY FAILED: {remote} is not on the device", file=sys.stderr)
        return 1
    if got != want:
        print(
            f"VERIFY FAILED: the device is running a different {remote}\n"
            f"  local  {want}\n"
            f"  device {got}\n"
            "The upload was skipped or blocked. Close the app on the device "
            "(long Back to the desktop) and run this again.",
            file=sys.stderr,
        )
        return 1

    print(f"verified {remote} {want}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
