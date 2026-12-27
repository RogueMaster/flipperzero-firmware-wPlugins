#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
#
# A video of the app's features, the same every run: an emulated Flipper of its own, a
# scripted radio, and the app driven through its screens while the screen is recorded.
#
#   tools/demo.sh [OUT.gif]        default .emu/demo/features.gif
#   tools/demo.sh --keep [OUT.gif]  leave the demo Flipper and its radio running after
#   tools/demo.sh --gallery         and save the README's gallery (screenshots/*.png) on
#                                   the way, each screen under its name (`snap`)
#
# It uses its own virtual Flipper (EMU_DEVICE, default "demo"), so it does not disturb
# the one `tools/emu.sh` runs for development ("mesh"). Each run starts it again from a
# reset, with the app's data on the SD card removed, so settings left over from a run
# (or from poking at it) do not change the next one. It takes about four minutes.
#
#   tools/demo_radio.py    the radio: a fixed synthetic mesh, plus the messages the
#                          scenes below need at the moment they need them
#   tools/demo_record.py   the recorder: screenshots into a GIF, a caption under each
#   tools/demo/            what the scenes hold to the Flipper (a 433 MHz sensor)
#
# The tour is the `scenes` function. Its steps are timed, not checked: a step that
# lands on the wrong screen shows up in the video. `press` sends one button and waits,
# since buttons pressed in quick succession can be lost on a busy emulator.
#
# Needs what tools/emu.sh needs (FlipperZeroEmu, a meshtastic-mcp checkout).
set -euo pipefail

KEEP=0
GALLERY=""
while [[ "${1:-}" == --* ]]; do
    case "$1" in
    --keep) KEEP=1 ;;
    --gallery) GALLERY=1 ;;
    *) echo "demo: unknown option $1" >&2; exit 2 ;;
    esac
    shift
done

APP_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
FE_HOME="${FLIPPEREMU_HOME:-$HOME/FlipperEmu}"
MCP_HOME="${MESHTASTIC_MCP_HOME:-$HOME/Source/meshtastic-mcp}"
export EMU_DEVICE="${EMU_DEVICE:-demo}"
[[ "$EMU_DEVICE" != mesh ]] || { echo "demo: EMU_DEVICE=mesh is the dev Flipper; use another" >&2; exit 1; }
FIRMWARE="${EMU_FIRMWARE:-$FE_HOME/firmware/official-1.5.1/flipper-z-f7-update-1.5.1.tgz}"
STATE="$APP_DIR/.emu/$EMU_DEVICE"
OUT="${1:-$STATE/features.gif}"
USART="$FE_HOME/devices/$EMU_DEVICE/usart.tty"
COMMANDS="$STATE/commands.txt"
CAPTION="$STATE/caption.txt"
STOP="$STATE/record.stop"
DATA=/ext/apps_data/meshtastic

mkdir -p "$STATE"
[[ -z "$GALLERY" ]] || GALLERY="$APP_DIR/screenshots"
log() { echo "demo: $*" >&2; }
fe() { PATH="$FE_HOME/.venv/bin:/opt/homebrew/sbin:$PATH" "$FE_HOME/flipperemu" -d "$EMU_DEVICE" "$@"; }

# ---- the pieces --------------------------------------------------------------------

radio_stop() {
    local f
    for f in "$STATE/radio.pid" "$STATE/replay.pid"; do  # ours, and one tools/emu.sh started
        [[ -f "$f" ]] && kill "$(cat "$f")" 2>/dev/null || true
        rm -f "$f"
    done
}

radio_start() {
    : >"$COMMANDS"
    (cd "$MCP_HOME" && exec uv run -q python "$APP_DIR/tools/demo_radio.py" "$USART" "$COMMANDS") \
        >"$STATE/radio.log" 2>&1 &
    echo $! >"$STATE/radio.pid"
    for _ in $(seq 1 60); do
        grep -q '^ready' "$STATE/radio.log" 2>/dev/null && return
        kill -0 "$(cat "$STATE/radio.pid")" 2>/dev/null || { cat "$STATE/radio.log" >&2; exit 1; }
        sleep 0.5
    done
    log "the radio did not start"; exit 1
}

recorder_stop() {
    [[ -f "$STATE/record.pid" ]] || return 0
    touch "$STOP"
    local pid; pid="$(cat "$STATE/record.pid")"
    while kill -0 "$pid" 2>/dev/null; do sleep 0.5; done
    rm -f "$STATE/record.pid"
}

cleanup() {
    recorder_stop
    if [[ $KEEP == 0 ]]; then
        radio_stop
        fe stop >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT

# ---- the script's own words ----------------------------------------------------------

app_runs() { fe app 2>/dev/null | grep -q '"Meshtastic" runs'; }

# Every press goes to the app or nowhere: once it is not in front (a Back too many), the
# script stops instead of pressing on in whatever the Flipper shows instead.
need_app() {
    app_runs && return
    log "the app is not in front any more (at: $(cat "$CAPTION")); stopping"
    exit 1
}

say() { need_app; printf '%s\n' "$*" >"$CAPTION"; }  # the caption from now on

# One button, then a pause for the viewer. demo_press.py waits for the screen to answer
# first, so a slow screen does not push the presses after it out of step.
press() {
    local rc=0
    "$FE_HOME/.venv/bin/python" "$APP_DIR/tools/demo_press.py" \
        "$FE_HOME/flipperemu" "$EMU_DEVICE" "$1" 120 "${3:-4}" || rc=$?
    ((rc == 0 || rc == 3)) || exit "$rc"
    ((rc == 0)) || need_app
    sleep "${2:-0.5}"
}
# A Morse letter of dits on the straight key (OK): 100 ms each, 100 ms apart. Only dits:
# the emulator leaves a longer gap after a long press, which the keyer reads as the end
# of a letter, so a dah ends up a letter of its own (T).
key() {
    case "$1" in
    H) fe press --hold 100 --gap 100 ok ok ok ok >/dev/null ;;
    I) fe press --hold 100 --gap 100 ok ok >/dev/null ;;
    esac
}
radio() { printf '%s\n' "$*" >>"$COMMANDS"; }       # the radio sends something (demo_radio.py)
# The screen as the gallery's NAME.png (512x256, qFlipper's look), with --gallery.
snap() {
    [[ -n "$GALLERY" ]] || return 0
    fe shot --text >"$STATE/snap.txt" 2>/dev/null
    "$FE_HOME/.venv/bin/python" "$APP_DIR/tools/screen_png.py" "$STATE/snap.txt" "$GALLERY/$1.png"
    log "snap $1"
}
wait_s() { sleep "$1"; }
tag() { fe nfc ntag215 04A1B2C3D4E581 "$1" >/dev/null 2>&1; }  # hold a tag to the Flipper
untag() { fe nfc none >/dev/null 2>&1 || true; }

# ---- before the camera rolls ---------------------------------------------------------
# A fresh app has the alarm, the 433 MHz receiver and the Morse keyer off. The menu (Down
# on the home screen) opens on Map, with Settings next, whose list starts at the top. Back
# from Settings is the home screen; from the menu's other screens, the menu.

setup() {
    radio "text 28 the neighbor-info data is in, map's looking good 🗺️"
    radio "text 33 anyone else seeing 40% channel use on LongFast?"
    radio "text 16 heading to the north arm, back by 3"
    radio "text 39 WTS: RAK4631 with a case, DM me 🐝"
    radio "text 7 coffee's on at base camp ☕"
    radio "text 0 hub is up on solar, 101% 🔋"
    wait_s 3
    press down; press down; press ok 1
    snap settings_1
    for _ in 1 2 3 4; do press down 0.2; done
    snap settings_2                              # on Capture
    press down 0.2; press right                  # 433 sensors: On
    press down 0.2; press down 0.2; press right 1  # Morse keyer: On
    snap settings_3
    press down 0.2; press down 0.2
    press right; press right                     # Alarm: + bell
    for _ in 1 2 3 4 5; do press down 0.2; done
    snap settings_4                              # the bottom: Flipper UTC
    press back                                   # Settings goes back to home
}

# ---- the tour -----------------------------------------------------------------------
# From the home screen, just synced, with the messages setup() sent. Menus and lists
# remember their cursor, so each scene starts where the one before it left off: keep
# that in mind when changing one.

scenes() {
    say "Meshtastic for Flipper Zero"
    wait_s 3
    say "Home: the radio, its battery, channel use and nodes"
    snap home
    wait_s 3

    say "Messages: the newest 24, emoji and all"
    press right 1.5
    press down; press down 1
    snap messages
    say "OK shows one in full"
    press ok 2.5
    snap message
    press back 1

    say "A direct message: a buzz, the LED, and the screen comes on"
    press left 1                 # home first: a message that comes in on Messages is read
    radio "dm 10 Running late, save me a seat 🦖"
    wait_s 4                     # home: "1 new"
    press ok 1                   # OK reads it: Messages, on the newest
    press ok 2.5
    say "Reply with one of the radio's canned messages"
    press ok 2
    snap canned
    press ok 1
    say "Sent, and followed until the radio reports it delivered"
    wait_s 4

    say "Type from a computer: mesh send, in the Flipper's USB command line"
    fe cli "mesh send Typed on a laptop, sent through the Flipper" >/dev/null
    wait_s 4

    say "Nodes: every node the radio knows, most recently heard first"
    radio "text 25 checking in from the ridge 💡"
    press right 2                # Nodes, on this radio
    press down 1                 # the node just heard
    snap nodes
    say "A node's page: distance and direction, battery, its sensors"
    press ok 3
    say "Its public key as four emoji, to compare with theirs in person"
    snap node_key
    wait_s 3
    if [[ -n "$GALLERY" ]]; then  # and a node further off, without a key
        press down 1.5; snap node; press up 1
    fi
    say "Trace the route: who relayed it there and back, and how well"
    press ok 1
    snap node_menu
    press down 0.3; press down 0.8   # past "Show on map"
    press ok 7
    snap traceroute
    press back 1; press back 1

    say "Add a contact by NFC: hold their tag to the Flipper's back"
    press up 0.3; press up 1     # "+ Add contact (NFC)"
    press ok 1.5
    tag "$(contact_url)"
    wait_s 3
    snap add_contact
    say "OK gives the contact to the radio, public key and all"
    press ok 2.5
    untag
    press back 1                 # Nodes, on the new contact (the last)

    say "Share your contact: as an NFC tag, to a phone, or as a QR code"
    press down 0.3; press down 1 # wraps to the top, then this radio
    press ok 1.5
    snap this_radio
    press ok 1                   # This radio: Share contact
    snap this_radio_menu
    press ok 2
    snap share_tag
    press right 2
    snap share_phone
    press right 4
    snap share_qr
    press back 1
    say "A location tag: where it is, and OK makes it the radio's position"
    press down 0.8               # Location tag
    press ok 1.5
    tag "geo:34.0790,-107.6180"
    wait_s 3.5
    snap location_tag
    untag
    press back 1; press back 1; press back 1

    say "Channels, and the Flipper's own Sub-GHz radio scanning the band"
    press right 2                # Channels, on #Primary
    snap channels
    press up 0.8                 # Band noise scan
    press ok 5
    snap band_scan
    press back 1
    if [[ -n "$GALLERY" ]]; then  # Join by NFC, at the top
        press up 0.3; press up 0.8; press ok 2; snap join; press back 1.5
    fi

    say "433 MHz weather sensors, heard by the Flipper's Sub-GHz radio"
    press right 1.5
    fe subghz "$APP_DIR/tools/demo/nexus.sub" >/dev/null 2>&1 || true
    wait_s 4
    snap sensors

    say "Alarm: a bell character, or a tripwire node, takes the screen"
    radio 'text 5 Storm cell moving in from the west \a'
    wait_s 5
    snap alarm_bell
    press ok 1.5
    radio "detect 4 Gate opened"
    wait_s 4.5
    snap alarm_sensor
    press ok 1.5                 # quiet: the alarm's message, in Messages

    say "The menu: the map, settings, and the tools used now and then"
    press left 1.5               # Messages -> home
    press down 1                 # the menu, on Map
    snap menu
    say "Map: every node on an offline map from the SD card"
    press ok 4
    snap map
    press back 1                 # the menu, on Map
    say "Badge: your name large, your contact for any badge that taps it"
    press down; press down; press ok 4   # past Settings
    snap badge
    press back 1
    say "Poll: ask the channel, and count the answers"
    press down; press ok 3.5
    snap poll
    press back 1
    say "Desk clock: comes up on USB power"
    press down; press ok 3.5
    snap desk_clock
    press back 1
    say "Phrase sets: canned messages for the trail, an event, a festival"
    press down; press ok 3
    snap phrase_sets
    press back 1
    say "Huddle: a private channel for friends, in one tap"
    press down; press ok 3.5
    snap huddle
    press back 1
    say "Crowd gauge: how many nodes were heard today"
    press down; press ok 3.5
    snap crowd_gauge
    press back 1; press back 1

    say "Morse: OK is a straight key, with a sidetone"
    press right 1                # Messages
    fe press --hold 900 ok >/dev/null; sleep 1.5   # held OK: compose to the primary
    if [[ -n "$GALLERY" ]]; then  # the keyboard, at the top
        press up 0.3; press up 0.8; press ok 1.5; snap keyboard; press back 1; press down 0.8
    else
        press up 1               # Key in Morse...
    fi
    press ok 1.5
    # A letter's elements go in one command: each command takes about half a second to
    # start, longer than the gap between letters at 12 wpm (a dit is 100 ms).
    key H; key I
    wait_s 2
    snap morse_keyer
    say "Right sends it"
    press right 3
    press left 1                 # home

    say "Meshtastic for Flipper Zero"
    wait_s 4
}

contact_url() {
    (cd "$MCP_HOME" && uv run -q python "$APP_DIR/tools/demo_radio.py" --contact-url)
}

# ---- run it -------------------------------------------------------------------------

log "the Flipper ($EMU_DEVICE)"
radio_stop
if fe wait --timeout 5 >/dev/null 2>&1; then
    fe reset >/dev/null
else
    flash=()
    [[ -f "$FE_HOME/devices/$EMU_DEVICE/flash.img" ]] || flash=(-f "$FIRMWARE")
    fe run --detach --headless --audio none --serial pty ${flash[@]+"${flash[@]}"} >/dev/null
fi
fe wait >/dev/null
fe rm -r -f "$DATA" >/dev/null 2>&1 || true
# A map for the map's scene: the test fixture, the country around the mesh (DEMO_MAP for
# another file).
mkdir -p "$STATE/card/meshtastic"
cp "${DEMO_MAP:-$APP_DIR/tests/fixtures/vla_z6-10.pmtiles}" "$STATE/card/meshtastic/map.pmtiles"
fe push "$STATE/card/meshtastic" /ext/apps_data >/dev/null

launch() {
    log "the app (ufbt launch)"
    (cd "$APP_DIR" && fe ufbt launch >"$STATE/launch.log" 2>&1) || { tail "$STATE/launch.log" >&2; exit 1; }
}
if [[ -n "$GALLERY" ]]; then
    # The app first, with nothing on its pins: "No radio". Then the radio, and the first
    # screen whose header is not "No radio"'s, before the handshake is done: "Syncing".
    launch
    sleep 8
    snap no_radio
    # The title only: Chirpy's antenna, moving, reaches into the header's right end.
    head -6 "$STATE/snap.txt" | cut -c1-80 >"$STATE/none.head"
    log "the radio"
    radio_start
    for i in $(seq 1 400); do
        grep -q '^synced' "$STATE/radio.log" && break
        fe shot --text >"$STATE/sync.txt" 2>/dev/null || continue
        if ! head -6 "$STATE/sync.txt" | cut -c1-80 | cmp -s - "$STATE/none.head"; then
            "$FE_HOME/.venv/bin/python" "$APP_DIR/tools/screen_png.py" "$STATE/sync.txt" "$GALLERY/syncing.png"
            log "snap syncing"
            break
        fi
    done
else
    log "the radio"
    radio_start
    launch
fi
# The handshake, then the mesh's quarter hour played out (demo_radio.py): the app is on
# its home screen, and its lists hold still from here on.
for _ in $(seq 1 240); do
    grep -q '^quiet' "$STATE/radio.log" && break
    sleep 0.5
done
grep -q '^quiet' "$STATE/radio.log" || { log "the app did not sync with the radio"; exit 1; }
app_runs || { log "the app did not start"; exit 1; }
setup

log "recording to $OUT"
rm -f "$STOP"
say ""
"$FE_HOME/.venv/bin/python" "$APP_DIR/tools/demo_record.py" \
    "$FE_HOME/flipperemu" "$EMU_DEVICE" "$OUT" "$CAPTION" "$STOP" &
echo $! >"$STATE/record.pid"
sleep 1
scenes
recorder_stop
log "done: $OUT"
