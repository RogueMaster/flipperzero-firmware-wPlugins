#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
#
# The app on an emulated Flipper Zero, with a simulated Meshtastic radio on pins 13/14.
# No hardware and no wires:
#
#   FlipperZeroEmu (QEMU, stock firmware)  USART1 = devices/mesh/usart.tty
#        ^ pins 13/14, as a pty                       |
#        '--- meshtastic-mcp replay --serial <that tty>   (the "radio", PROTO mode)
#
#   tools/emu.sh up          boot the Flipper (headless) and start the radio
#   tools/emu.sh launch      build the app, put it on that Flipper, start it  (ufbt launch)
#   tools/emu.sh cli CMD...  CLI commands, all over one USB connection: cli "mesh prof" free
#   tools/emu.sh screen      the LCD as text        (shot FILE.png: as a picture)
#   tools/emu.sh gui         the window that looks like a Flipper
#   tools/emu.sh log         the firmware log, following (FURI_LOG_*)
#   tools/emu.sh radio       what the simulated radio is doing
#   tools/emu.sh fe ARGS...  any other flipperemu command: press ok, gdb, uart, status
#   tools/emu.sh down        stop both
#
# Setup, once (see README, "Without hardware"):
#   FlipperZeroEmu built in $FLIPPEREMU_HOME, with its .venv and the firmware fetched;
#   a meshtastic-mcp checkout with `replay --serial` in $MESHTASTIC_MCP_HOME.
#
# Environment:
#   FLIPPEREMU_HOME      default ~/FlipperEmu
#   MESHTASTIC_MCP_HOME  default ~/Source/meshtastic-mcp
#   EMU_DEVICE           the virtual Flipper's name (default mesh; 8 characters at most).
#                        Another one keeps its radio's pid and log in .emu/<name>/.
#   EMU_SETTLE           seconds the USB console is left alone after a launch (default 10).
#                        Firmware 1.5.1 crashes ("furi_check failed", cli_vcp.c) when the
#                        port is opened and closed while its shell is still busy, as it is
#                        while an app starts; the emulator, being slower, is the likelier.
#   EMU_FIRMWARE         what a new device is flashed with (default: the official 1.5.1 package)
#   REPLAY_ARGS          the radio: a `meshtastic-mcp replay` source and options. The default
#                        is a small synthetic mesh made chatty for development: a text
#                        message every few seconds, some of them direct, many nodes with
#                        sensors, and the radio's own battery every 30 s.
#                        A capture the app wrote to its SD card (Settings: Capture) is a
#                        source too: REPLAY_ARGS=~/walk.mtcap tools/emu.sh up
#   RADIO_LONG, RADIO_SHORT  the radio's own names, as the app shows them (default
#                        "Packet Raccoon" and a raccoon emoji, the screenshots')
set -euo pipefail

FE_HOME="${FLIPPEREMU_HOME:-$HOME/FlipperEmu}"
MCP_HOME="${MESHTASTIC_MCP_HOME:-$HOME/Source/meshtastic-mcp}"
DEVICE="${EMU_DEVICE:-mesh}"
FIRMWARE="${EMU_FIRMWARE:-$FE_HOME/firmware/official-1.5.1/flipper-z-f7-update-1.5.1.tgz}"
DEFAULT_PROFILE='{"text_base_msgs_per_hour":900,"text_dm_fraction":0.2,"env_sensor_fraction":0.5}'
RADIO_LONG="${RADIO_LONG:-Packet Raccoon}"
RADIO_SHORT="${RADIO_SHORT:-$(printf '\xf0\x9f\xa6\x9d')}"  # U+1F99D, a raccoon
REPLAY_ARGS="${REPLAY_ARGS:-meshcon --nodes 40 --days 1 --rate 5 --local-metrics-interval 30 --profile $DEFAULT_PROFILE}"

APP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEV_DIR="$FE_HOME/devices/$DEVICE"
USART="$DEV_DIR/usart.tty"
STATE="$APP_DIR/.emu"
# Another device has its own radio: its pid and log beside the default device's.
[[ "$DEVICE" == mesh ]] || STATE="$APP_DIR/.emu/$DEVICE"
PIDFILE="$STATE/replay.pid"
RADIO_LOG="$STATE/replay.log"
LAUNCHED="$STATE/launched" # when the app was last started: the console is let be a while
SETTLE="${EMU_SETTLE:-10}"

die() { echo "emu: $*" >&2; exit 1; }

[[ -x "$FE_HOME/flipperemu" ]] || die "no FlipperZeroEmu at $FE_HOME (set FLIPPEREMU_HOME)"

fe() {
    PATH="$FE_HOME/.venv/bin:/opt/homebrew/sbin:$PATH" "$FE_HOME/flipperemu" -d "$DEVICE" "$@"
}

# Before anything that opens the USB console: wait out the moments after a launch, when the
# firmware's console thread is still waiting on the launch and a connect or disconnect can
# overflow its event queue (8 deep; full, it crashes the Flipper).
settle() {
    [[ -f "$LAUNCHED" ]] || return 0
    local left=$(($(cat "$LAUNCHED") + SETTLE - $(date +%s)))
    if ((left > 0)); then
        echo "emu: the app is starting; the USB console is let be for ${left}s" >&2
        sleep "$left"
    fi
}

flipper_runs() {
    settle
    fe wait --timeout 5 >/dev/null 2>&1
}

radio_pid() {
    local pid
    [[ -f "$PIDFILE" ]] || return 1
    pid="$(cat "$PIDFILE")"
    kill -0 "$pid" 2>/dev/null || return 1
    echo "$pid"
}

radio_down() {
    local pid
    if pid="$(radio_pid)"; then
        kill "$pid" 2>/dev/null || true
        echo "emu: radio stopped"
    fi
    rm -f "$PIDFILE"
}

radio_up() {
    if radio_pid >/dev/null; then
        echo "emu: radio already runs (tools/emu.sh radio)"
        return
    fi
    [[ -d "$MCP_HOME" ]] || die "no meshtastic-mcp checkout at $MCP_HOME (set MESHTASTIC_MCP_HOME)"
    [[ -e "$USART" ]] || die "$USART is not there: was the Flipper started by 'tools/emu.sh up'?"
    mkdir -p "$STATE"
    # --loop: the radio stays when the Flipper restarts, and takes the new pty behind usart.tty.
    # shellcheck disable=SC2086
    (cd "$MCP_HOME" && exec uv run meshtastic-mcp replay $REPLAY_ARGS \
        --observer-long "$RADIO_LONG" --observer-short "$RADIO_SHORT" --loop --serial "$USART") \
        >"$RADIO_LOG" 2>&1 &
    echo $! >"$PIDFILE"
    for _ in $(seq 1 60); do
        grep -q '^serial (device)' "$RADIO_LOG" 2>/dev/null && break
        radio_pid >/dev/null || { cat "$RADIO_LOG" >&2; die "the radio did not start"; }
        sleep 0.5
    done
    sed -n '1,3p' "$RADIO_LOG"
}

cmd="${1:-help}"
shift || true
case "$cmd" in
up)
    if flipper_runs; then
        echo "emu: Flipper '$DEVICE' already runs"
    else
        # A device that exists boots what it has; a new one is flashed first.
        flash=()
        [[ -f "$DEV_DIR/flash.img" ]] || flash=(-f "$FIRMWARE")
        fe run --detach --headless --audio none --serial pty ${flash[@]+"${flash[@]}"}
        fe wait
    fi
    radio_up
    echo "emu: ready. Next: tools/emu.sh launch"
    ;;
launch)
    flipper_runs || die "the Flipper does not run: tools/emu.sh up"
    (cd "$APP_DIR" && fe ufbt launch "$@")
    mkdir -p "$STATE"
    date +%s >"$LAUNCHED"
    ;;
cli)
    settle
    fe cli "$@"
    ;;
screen)
    fe shot --text
    ;;
shot)
    fe shot "${1:-$APP_DIR/.emu/screen.png}"
    ;;
gui)
    fe gui "$@"
    ;;
log)
    fe log -f "$@"
    ;;
radio)
    if pid="$(radio_pid)"; then
        echo "emu: radio runs (pid $pid), on $USART"
        sed -n '1,3p' "$RADIO_LOG"
        tail -n 1 "$RADIO_LOG"
    else
        echo "emu: radio is not running"
    fi
    fe uart 2>&1 | grep -A1 'pins 13 and 14' || true
    ;;
fe)
    settle
    fe "$@"
    ;;
down)
    radio_down
    if flipper_runs; then fe stop; fi
    ;;
help | -h | --help)
    sed -n '4,40p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
    ;;
*)
    die "unknown command '$cmd' (tools/emu.sh help)"
    ;;
esac
