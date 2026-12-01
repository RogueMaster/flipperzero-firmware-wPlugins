#!/bin/sh
# Run MMDVMHost (test container, every network off) against the real Flipper
# on this Linux box. The Flipper must be running the D-STAR Hotspot app. With its USB
# setting on "PC" that's two serial ports (if00 = Flipper CLI, if02 = MMDVM); on "Pi-Star"
# it's one (if00 = MMDVM). preflight.sh takes either.
#
# usage: run-flipper.sh CALLSIGN [MODULE] [FREQ_HZ]
#   e.g. run-flipper.sh N0CALL B 441000000
# Point the D75's DR-mode entry at RPT1 = "CALLSIGN MODULE", RPT2 = "CALLSIGN G".
# Logs: host/out/mmdvmhost-flipper.log. Ctrl-C stops it.
set -e
CALL=${1:?usage: $0 CALLSIGN [MODULE] [FREQ_HZ]}; MOD=${2:-B}; FREQ=${3:-441000000}
cd "$(dirname "$0")/../.."

# Only ever the Flipper's MMDVM interface by id, never a bare ttyACM number; checked
# to be answering (relaunching the app once if not) before MMDVMHost opens it.
. host/container.sh
. host/mmdvmhost/preflight.sh
# Arguments end up in configuration files: accept only what a callsign, a module and a
# frequency can look like.
echo "$CALL" | grep -Eq '^[A-Z0-9]{3,7}$' || { echo "Callsign: 3-7 letters and digits (got '$CALL')." >&2; exit 1; }
echo "$MOD" | grep -Eq '^[A-Z]$' || { echo "Module: one letter, usually B (got '$MOD')." >&2; exit 1; }
echo "$FREQ" | grep -Eq '^[0-9]{9}$' || { echo "Frequency in Hz, e.g. 441000000 (got '$FREQ')." >&2; exit 1; }
[ "$(id -u)" != 0 ] || { echo "Run this as yourself, not root." >&2; exit 1; }
# One at a time: a second copy would grab the port from the first and restart the app under it.
if "$CONTAINER" ps --format '{{.Names}}' 2>/dev/null | grep -Eqx 'flipper-hotspot|flipper-mmdvmhost'; then
  echo "The hotspot is already running. Stop it first: $CONTAINER stop flipper-mmdvmhost" >&2
  exit 1
fi
flipper_preflight || exit 1

mkdir -p host/out
python3 host/mmdvmhost/make_ini.py ref/MMDVMHost/MMDVM-Host.ini host/out/MMDVM-flipper.ini $(modem_ini_args) \
  --callsign "$CALL" --module "$MOD" --freq "$FREQ" --cwid "${CWID_MINUTES:-0}"

# label=disable: SELinux (Fedora and friends) denies container_t access to host ttys (tty_device_t).
# -it only from a terminal (so it also runs from scripts); a fixed name so
# `podman stop flipper-mmdvmhost` (or docker) ends it from elsewhere.
TTY=; [ -t 0 ] && TTY=-it
modem_bridge_start flipper-mmdvmhost
[ -z "$MAC_PORT" ] && EXEC=exec || EXEC=
$EXEC "$CONTAINER" run --rm --init $TTY --name flipper-mmdvmhost $(ct_user "$REAL") --security-opt label=disable $(modem_ct_args) \
  -v "$PWD":/w:z -w /w/ref/MMDVMHost flipper-dstar-mmdvm sh -c "
    mosquitto -d -p 1883 2>/dev/null
    ./MMDVM-Host /w/host/out/MMDVM-flipper.ini 2>&1 | tee /w/host/out/mmdvmhost-flipper.log"
