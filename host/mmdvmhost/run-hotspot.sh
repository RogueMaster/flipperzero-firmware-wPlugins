#!/bin/sh
# The Flipper as a networked D-STAR hotspot on this Linux box: MMDVMHost + DStarGateway
# (both GPL, built from ref/ in the test container) against the Flipper's MMDVM port.
#
# usage: run-hotspot.sh CALLSIGN [MODULE] [FREQ_HZ]
#   e.g. run-hotspot.sh N0CALL B 441000000
#
# The gateway never links on its own (no startup reflector, no auto-reconnect, ircDDB,
# APRS and remote control off): link from the radio. On a D75 in DR mode with FROM = the
# hotspot: hold [▲] (TO) -> Reflector -> Echo Test / Link to Reflector / Unlink Reflector.
# CW ID (an 800 Hz MCW tone for FM listeners, on top of the header's digital ID):
# CWID_MINUTES=10 run-hotspot.sh ... Logs: host/out/mmdvmhost-hotspot.log, host/out/dgw-log/. Stop: Ctrl-C, or
# `podman stop flipper-hotspot` (or docker). TX still needs the Flipper armed (hold OK).
set -e
CALL=$(echo "${1:?usage: $0 CALLSIGN [MODULE] [FREQ_HZ]}" | tr a-z A-Z); MOD=$(echo "${2:-B}" | tr a-z A-Z); FREQ=${3:-441000000}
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
  echo "The hotspot is already running. Stop it first: $CONTAINER stop flipper-hotspot" >&2
  exit 1
fi
flipper_preflight || exit 1
[ -x ref/DStarGateway/DStarGateway/dstargateway ] || { echo "Build DStarGateway first (host/mmdvmhost/build.sh)." >&2; exit 1; }

mkdir -p host/out/dgw-data host/out/dgw-log
python3 host/mmdvmhost/make_ini.py ref/MMDVMHost/MMDVM-Host.ini host/out/MMDVM-hotspot.ini $(modem_ini_args) \
  --callsign "$CALL" --module "$MOD" --freq "$FREQ" --gateway --cwid "${CWID_MINUTES:-0}"

# Voice prompts from the repo; reflector host lists refreshed (keep the old copies on failure).
for f in ref/DStarGateway/Data/*.ambe ref/DStarGateway/Data/*.indx ref/DStarGateway/Data/*_Hosts.txt; do
  [ -e "host/out/dgw-data/${f##*/}" ] && ! [ "$f" -nt "host/out/dgw-data/${f##*/}" ] || cp "$f" host/out/dgw-data/
done
# Fetched over plain HTTP (that is all the server offers), so only a file that looks like a
# host list (at least 20 "NAME address" lines, nothing else) replaces the copy we have.
for f in DExtra_Hosts.txt DCS_Hosts.txt DPlus_Hosts.txt; do
  new="host/out/dgw-data/$f.new"
  if curl -fsS --max-time 20 -o "$new" "http://www.pistar.uk/downloads/$f" &&
     [ "$(grep -Ec '^[A-Z0-9]{3,8}[[:space:]]+[A-Za-z0-9.:-]+' "$new")" -ge 20 ] &&
     ! grep -Evq '^(#.*|[A-Z0-9]{3,8}[[:space:]]+[A-Za-z0-9.:-]+.*|[[:space:]]*)$' "$new"; then
    mv "$new" "host/out/dgw-data/$f"
  else
    rm -f "$new"
  fi
done

FREQ_MHZ=$(awk -v f="$FREQ" 'BEGIN { printf "%.4f", f / 1000000 }')
sed -e "s|@CALL@|$CALL|" -e "s|@MODULE@|$MOD|" -e "s|@FREQ_MHZ@|$FREQ_MHZ|" \
    -e "s|@DATA@|/w/host/out/dgw-data/|" -e "s|@LOG@|/w/host/out/dgw-log/|" \
    host/mmdvmhost/dstargateway.cfg.in > host/out/dstargateway.cfg

# label=disable: SELinux denies container_t the host tty. -it only from a terminal.
# The port keeps its host path inside: rootless docker can't rename a device.
TTY=; [ -t 0 ] && TTY=-it
modem_bridge_start flipper-hotspot
[ -z "$MAC_PORT" ] && EXEC=exec || EXEC=
$EXEC "$CONTAINER" run --rm --init $TTY --name flipper-hotspot $(ct_user "$REAL") --security-opt label=disable \
  $(modem_ct_args) -v "$PWD":/w:z flipper-dstar-mmdvm sh -c "
    mosquitto -d -p 1883 2>/dev/null
    /w/ref/DStarGateway/DStarGateway/dstargateway /w/host/out/dstargateway.cfg > /w/host/out/dstargateway.out 2>&1 &
    sleep 2
    kill -0 \$! 2>/dev/null || { echo 'DStarGateway exited: see host/out/dstargateway.out' >&2; exit 1; }
    cd /w/ref/MMDVMHost && ./MMDVM-Host /w/host/out/MMDVM-hotspot.ini 2>&1 | tee /w/host/out/mmdvmhost-hotspot.log"
