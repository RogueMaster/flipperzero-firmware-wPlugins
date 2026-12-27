#!/bin/sh
# Regenerates lib/meshtastic_pb from meshtastic/protobufs with nanopb 0.4.8,
# the nanopb runtime the Flipper firmware exports to apps (pb_encode/pb_decode).
# usage: tools/gen_protos.sh <path to meshtastic/protobufs> <path to nanopb_generator.py>
set -e
PROTOS=${1:?path to meshtastic/protobufs}
GEN=${2:?path to nanopb 0.4.8 nanopb_generator.py}
OUT="$(cd "$(dirname "$0")/.." && pwd)/lib/meshtastic_pb"
cd "$PROTOS"
python3 "$GEN" -I . -D "$OUT" -S .c \
  meshtastic/mesh.proto meshtastic/channel.proto meshtastic/config.proto \
  meshtastic/module_config.proto meshtastic/portnums.proto meshtastic/telemetry.proto \
  meshtastic/xmodem.proto meshtastic/atak.proto meshtastic/device_ui.proto \
  meshtastic/field_metadata.proto
echo "protobufs $(git -C "$PROTOS" rev-parse --short HEAD)" > "$OUT/VERSION"
