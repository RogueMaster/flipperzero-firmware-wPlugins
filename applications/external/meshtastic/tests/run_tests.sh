#!/bin/sh
# Host tests. NANOPB = path to nanopb 0.4.8 sources (the Flipper firmware's lib/nanopb);
# without it only the tests that need no protobuf code are built.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/.."
OUT="${TMPDIR:-/tmp}"
CFLAGS="-std=c11 -Wall -Wextra -O1 -g -fsanitize=address,undefined"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_text.c" "$ROOT/src/mt_text.c" -o "$OUT/mt_test_text"
"$OUT/mt_test_text"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_contact.c" "$ROOT/src/mt_contact.c" "$ROOT/src/mt_link.c" "$ROOT/src/mt_text.c" -o "$OUT/mt_test_contact"
"$OUT/mt_test_contact"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_channels.c" "$ROOT/src/mt_channels.c" "$ROOT/src/mt_link.c" "$ROOT/src/mt_text.c" -o "$OUT/mt_test_channels"
"$OUT/mt_test_channels"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_geo.c" "$ROOT/src/mt_geo.c" -o "$OUT/mt_test_geo" -lm
"$OUT/mt_test_geo"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_rtttl.c" "$ROOT/src/mt_rtttl.c" -o "$OUT/mt_test_rtttl"
"$OUT/mt_test_rtttl"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_wx.c" "$ROOT/src/mt_wx.c" -o "$OUT/mt_test_wx"
"$OUT/mt_test_wx"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_morse.c" "$ROOT/src/mt_morse.c" -o "$OUT/mt_test_morse"
"$OUT/mt_test_morse"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_sha256.c" "$ROOT/src/mt_sha256.c" -o "$OUT/mt_test_sha256"
"$OUT/mt_test_sha256"

# shellcheck disable=SC2086
cc $CFLAGS "$HERE/test_store.c" "$ROOT/src/mt_store.c" -o "$OUT/mt_test_store"
"$OUT/mt_test_store"

# shellcheck disable=SC2086
cc $CFLAGS -Wno-format -I"$HERE/stub" "$HERE/test_model.c" "$ROOT/src/mt_model.c" -o "$OUT/mt_test_model"
"$OUT/mt_test_model"

# shellcheck disable=SC2086
cc $CFLAGS -DMT_MAP_FIXTURE="\"$HERE/fixtures/vla_z6-10.pmtiles\"" \
  "$HERE/test_map.c" "$ROOT/src/mt_map.c" "$ROOT/src/mt_pmtiles.c" "$ROOT/src/mt_geo.c" -o "$OUT/mt_test_map"
"$OUT/mt_test_map"

if [ -z "${NANOPB:-}" ]; then
  echo "test_frame: skipped (set NANOPB to the nanopb 0.4.8 source folder)"
  exit 0
fi
# shellcheck disable=SC2086
cc $CFLAGS \
  -I "$NANOPB" -I "$ROOT/lib/meshtastic_pb" \
  "$HERE/test_frame.c" "$ROOT/src/mt_frame.c" \
  "$NANOPB/pb_common.c" "$NANOPB/pb_encode.c" "$NANOPB/pb_decode.c" \
  "$ROOT"/lib/meshtastic_pb/meshtastic/*.pb.c \
  -o "$OUT/mt_test_frame"
"$OUT/mt_test_frame"
