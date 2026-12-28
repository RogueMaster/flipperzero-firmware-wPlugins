#!/bin/sh
# Install only the local desktop client on Linux or macOS; no sudo.
set -eu
umask 077

add_path=0
case "${1:-}" in
    --add-path) add_path=1; shift ;;
    --help) printf '%s\n' 'Usage: sh install-desktop.sh [--add-path]' 'PYTHON may point to a Python 3.10+ executable.'; exit 0 ;;
esac
[ "$#" -eq 0 ] || { printf '%s\n' 'Unknown option. See --help.' >&2; exit 1; }

src=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
data_dir="${XDG_DATA_HOME:-$HOME/.local/share}/flipperpass-desktop"
bin_dir="$HOME/.local/bin"
launcher="$bin_dir/flipperpass"
python="${PYTHON:-python3}"

if ! command -v "$python" >/dev/null 2>&1 || ! "$python" -c 'import sys, tkinter, venv; assert sys.version_info >= (3, 10)' >/dev/null 2>&1; then
    printf '%s\n' 'Python 3.10+ with Tkinter and venv is required.' \
        'Artix/Arch: install python and tk with pacman.' \
        'macOS with Homebrew: brew install python-tk@3.13' \
        'Then use PYTHON="$(brew --prefix python@3.13)/bin/python3.13" sh install-desktop.sh --add-path.' >&2
    exit 1
fi

if [ -e "$launcher" ] || [ -L "$launcher" ]; then
    if [ -L "$launcher" ] || [ ! -f "$launcher" ] || ! grep -Fxq '# FlipperPass Desktop managed launcher v1' "$launcher"; then
        printf '%s\n' "Refusing to overwrite an existing unrelated command: $launcher" >&2
        exit 1
    fi
fi
found=$(command -v flipperpass 2>/dev/null || :)
if [ -n "$found" ] && [ "$found" != "$launcher" ]; then
    printf '%s\n' "Refusing to shadow the existing command: $found" >&2
    exit 1
fi
if [ ! -f "$src/tools/flipperpass_gui.py" ] || [ ! -f "$src/tools/flipperpass_usb_input.py" ]; then
    printf '%s\n' 'Run this script from the extracted FlipperPass project.' >&2
    exit 1
fi

mkdir -p "$data_dir" "$bin_dir"
# Isolated user environment; dependencies downloaded from pip's configured index.
"$python" -m venv "$data_dir/venv"
"$data_dir/venv/bin/python" -m pip install --disable-pip-version-check 'pyserial>=3.5,<4' 'cryptography>=42'
"$data_dir/venv/bin/python" -E -s -c 'import tkinter, serial, cryptography'
install -m 600 "$src/tools/flipperpass_gui.py" "$data_dir/flipperpass_gui.py"
install -m 600 "$src/tools/flipperpass_usb_input.py" "$data_dir/flipperpass_usb_input.py"

# Atomic launcher write with correct quoting, even if the install path contains spaces.
"$python" - "$data_dir" "$launcher" <<'PY'
import os
import pathlib
import shlex
import sys
import tempfile

base, target = pathlib.Path(sys.argv[1]).absolute(), pathlib.Path(sys.argv[2])
source = """#!/bin/sh
# FlipperPass Desktop managed launcher v1
set -eu
base=""" + shlex.quote(str(base)) + """
exec "$base/venv/bin/python" -E -s "$base/flipperpass_gui.py" "$@"
"""
fd, name = tempfile.mkstemp(prefix=".flipperpass-", dir=target.parent)
try:
    with os.fdopen(fd, "w") as stream:
        stream.write(source)
    os.chmod(name, 0o700)
    os.replace(name, target)
finally:
    if os.path.exists(name):
        os.unlink(name)
PY

case ":$PATH:" in
    *":$bin_dir:"*) path_ready=1 ;;
    *) path_ready=0 ;;
esac
if [ "$path_ready" -eq 0 ] && [ "$add_path" -eq 1 ]; then
    shell_name="${SHELL:-/bin/sh}"
    shell_name="${shell_name##*/}"
    case "$shell_name" in
        zsh) rc="${ZDOTDIR:-$HOME}/.zshrc" ;;
        bash)
            if [ "$(uname -s)" = Darwin ]; then rc="$HOME/.bash_profile"; else rc="$HOME/.bashrc"; fi ;;
        fish) rc="$HOME/.config/fish/config.fish" ;;
        *) rc="$HOME/.profile" ;;
    esac
    mkdir -p "$(dirname "$rc")"
    if ! grep -Fxq '# FlipperPass Desktop PATH' "$rc" 2>/dev/null; then
        case "$shell_name" in
            fish) printf '\n%s\n%s\n' '# FlipperPass Desktop PATH' 'fish_add_path "$HOME/.local/bin"' >> "$rc" ;;
            *) printf '\n%s\n%s\n' '# FlipperPass Desktop PATH' 'case ":$PATH:" in *":$HOME/.local/bin:"*) ;; *) export PATH="$HOME/.local/bin:$PATH";; esac' >> "$rc" ;;
        esac
    fi
    printf '%s\n' "PATH configuration added to $rc (open a new terminal)."
fi
printf '\nInstalled FlipperPass Desktop.\n'
if [ "$path_ready" -eq 0 ]; then
    printf '%s\n' 'For this shell: export PATH="$HOME/.local/bin:$PATH" (sh/bash/zsh)' 'Or run: "$HOME/.local/bin/flipperpass"'
fi
printf '%s\n' 'GUI: flipperpass' 'CLI: flipperpass --cli --record' 'USB ports: flipperpass --cli --list'
