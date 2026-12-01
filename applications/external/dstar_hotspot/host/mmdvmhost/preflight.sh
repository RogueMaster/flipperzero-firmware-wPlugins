# Sourced by run-hotspot.sh / run-flipper.sh: find the Flipper's MMDVM port and make sure
# it answers before MMDVMHost opens it.
#
# Why: rarely (about 1 launch in 35, seen only while another program had an RPC session
# open on the Flipper's CLI port during the app's USB switch), the app's second USB port
# comes up dead: the host's open/write time out and MMDVMHost reports "Unable to read
# the firmware version". Relaunching the app fixes it, so do that once, automatically.
#
# Sets DEV (by-id path) and REAL (/dev/ttyACMn). Never touches a bare ttyACM by number.

APP_FAP=/ext/apps/Sub-GHz/dstar_hotspot.fap
MAC_PORT=   # set only by the macOS flipper_preflight below

flipper_port() { # $1 = if00 (CLI) or if02 (MMDVM)
  ls /dev/serial/by-id/ 2>/dev/null | grep -i '^usb-Flipper_Devices' | grep -- "-$1\$" | head -1
}

mmdvm_probe() { # $1 = by-id path; true if GET_VERSION gets an MMDVM frame back
  timeout 15 sh -c '
    stty -F "$1" raw -echo 115200 2>/dev/null || exit 1
    exec 3<>"$1" || exit 1
    printf "\340\003\000" >&3
    r=$(timeout 2 dd bs=1 count=3 <&3 2>/dev/null | od -An -tx1 | tr -d " \n")
    case "$r" in e0??00) exit 0 ;; *) exit 1 ;; esac' sh "$1"   # frame start, any length, GET_VERSION
}

cli_send() { # one line to the Flipper CLI; the port may vanish (app exit re-enumerates USB)
  cli=$(flipper_port if00)
  [ -n "$cli" ] || return 1
  # Raw, no echo: a fresh tty echoes the Flipper's own output back at it otherwise.
  stty -F "/dev/serial/by-id/$cli" raw -echo 2>/dev/null
  printf '\r%s\r' "$1" > "/dev/serial/by-id/$cli" 2>/dev/null
}

wait_ports() { # $1 = how many Flipper ports to wait for (1 = CLI only, 2 = app running)
  i=0
  while [ $i -lt 30 ]; do
    [ "$(ls /dev/serial/by-id/ 2>/dev/null | grep -ci '^usb-Flipper_Devices')" -eq "$1" ] && { sleep 1; return 0; }
    sleep 0.5; i=$((i + 1))
  done
  return 1
}

port_access() { # $1 = device path; explains a permission problem instead of a timeout
  [ -r "$1" ] && [ -w "$1" ] && return 0
  echo "Your user can't open $1 ($(ls -l "$(readlink -f "$1")" 2>/dev/null))." >&2
  echo "Add yourself to the group that owns it (usually: sudo usermod -aG dialout \$USER)," >&2
  echo "log out and in again, then run this again." >&2
  return 1
}

flipper_preflight() {
  PORT=$(flipper_port if02)
  if [ -z "$PORT" ]; then
    # The app's Settings > USB = "Pi-Star": its modem is the Flipper's only port.
    one=$(flipper_port if00)
    if [ -n "$one" ]; then port_access "/dev/serial/by-id/$one" || return 1; fi
    if [ -n "$one" ] && mmdvm_probe "/dev/serial/by-id/$one"; then
      DEV=/dev/serial/by-id/$one
      REAL=$(readlink -f "$DEV")
      echo "Flipper MMDVM port: $DEV -> $REAL (answering; the app's USB setting is Pi-Star)"
      return 0
    fi
    echo "No Flipper MMDVM port (/dev/serial/by-id/usb-Flipper_Devices*-if02)." >&2
    echo "Start the D-STAR Hotspot app on the Flipper (Apps > Sub-GHz)." >&2
    return 1
  fi
  DEV=/dev/serial/by-id/$PORT
  port_access "$DEV" || return 1
  # PREFLIGHT_FORCE_RELAUNCH=1 exercises the recovery path (testing).
  if [ -n "$PREFLIGHT_FORCE_RELAUNCH" ] || ! mmdvm_probe "$DEV"; then
    echo "The Flipper's MMDVM port isn't answering; relaunching the app once..." >&2
    cli_send "loader close"; wait_ports 1
    cli_send "loader open $APP_FAP"; wait_ports 2
    PORT=$(flipper_port if02)
    DEV=/dev/serial/by-id/$PORT
    if [ -z "$PORT" ] || ! mmdvm_probe "$DEV"; then
      echo "Still no answer. Close qFlipper or any other program using the Flipper," >&2
      echo "exit and restart the D-STAR Hotspot app on the Flipper, then run this again." >&2
      return 1
    fi
  fi
  REAL=$(readlink -f "$DEV")
  echo "Flipper MMDVM port: $DEV -> $REAL (answering)"
}

# macOS: the container runs in a Linux VM that can't see the Mac's USB serial ports, so the
# Flipper stays on the Mac and host/mac/flipper_bridge.py relays it to MMDVMHost's UDP modem
# transport. Its check does the same as flipper_preflight above (find, probe, relaunch once).
# Sets MAC_PORT instead of DEV and REAL.
if [ "$(uname -s)" = Darwin ]; then
  flipper_preflight() {
    MAC_PORT=$(python3 host/mac/flipper_bridge.py check) || return 1
  }
fi

# The modem for make_ini.py: the serial port, or on a Mac the bridge, which the container
# reaches as "flipper-modem" (an /etc/hosts entry for the Mac, from modem_ct_args).
modem_ini_args() {
  if [ -n "$MAC_PORT" ]; then echo "udp --udp-modem flipper-modem:3334"; else echo "$REAL"; fi
}
modem_ct_args() {
  if [ -n "$MAC_PORT" ]; then echo "--add-host flipper-modem:host-gateway"; else echo "--device $REAL"; fi
}

# On a Mac, start the bridge for container $1, and stop that container if the bridge ends
# (the app exited or the Flipper was unplugged), as MMDVMHost would otherwise retry forever.
modem_bridge_start() {
  [ -n "$MAC_PORT" ] || return 0
  python3 host/mac/flipper_bridge.py relay --port "$MAC_PORT" --listen 127.0.0.1:3334 &
  BRIDGE=$!
  trap 'kill $BRIDGE 2>/dev/null' EXIT
  ( while kill -0 "$BRIDGE" 2>/dev/null; do sleep 1; done
    "$CONTAINER" stop -t 2 "$1" >/dev/null 2>&1 ) &
}
