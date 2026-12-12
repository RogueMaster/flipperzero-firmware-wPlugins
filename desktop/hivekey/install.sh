#!/usr/bin/env bash
# User-level install of the HiveKey companion. Needs no root and enables nothing.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
mkdir -p "$HOME/.local/bin" "$HOME/.config/systemd/user"
ln -sf "$here/hivekey" "$HOME/.local/bin/hivekey"
# Omarchy starts its automatic lock-screen PAM flow only when fprintd-list reports a finger.
python3 - "$here/hivekey" "$HOME/.local/bin/fprintd-list" <<'PY'
import importlib.machinery, sys, types
loader = importlib.machinery.SourceFileLoader("hivekey", sys.argv[1])
hk = types.ModuleType(loader.name)
loader.exec_module(hk)
with open(sys.argv[2], "w") as f:
    f.write(hk.FPRINTD_SHIM)
PY
chmod 755 "$HOME/.local/bin/fprintd-list"
install -m644 "$here/hivekey.service" "$HOME/.config/systemd/user/"
rm -f "$HOME/.config/systemd/user/hivekey-buzz-off.service"
systemctl --user daemon-reload
echo "Installed. Next: hivekey pam install (prints the root steps), hivekey enroll --label flipper,"
echo "then: systemctl --user enable --now hivekey"
