#!/usr/bin/env bash
# User-level install of the HiveKey companion. Needs no root and enables nothing.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
mkdir -p "$HOME/.local/bin" "$HOME/.config/systemd/user"
ln -sf "$here/hivekey" "$HOME/.local/bin/hivekey"
install -m644 "$here/hivekey-buzz-off.service" "$HOME/.config/systemd/user/"
systemctl --user daemon-reload
echo "Installed. Next: hivekey learn, then systemctl --user enable --now hivekey-buzz-off"
