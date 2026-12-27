// Packet capture: every frame the radio sends, as it came and when, in a file on the SD
// card that meshtastic-mcp's replay engine reads (`meshtastic-mcp replay FILE.mtcap`). A
// walk through a busy mesh becomes something to run the app against at a desk.
//
// The file, all little-endian: "MTCAP", a version byte of 1, two zero bytes, the start of
// the capture as epoch seconds (UTC; 0 when the Flipper's clock is not known against
// UTC), four reserved bytes; then, a frame each: its time in milliseconds since the
// start, its length (two bytes), and its bytes, a FromRadio protobuf.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi.h>
#include <storage/storage.h>

typedef struct MtCapture MtCapture;

MtCapture* mt_capture_alloc(Storage* storage);
void mt_capture_free(MtCapture* capture);

// Starts a new file, named for the Flipper's date and time. start_epoch is that time in
// UTC, or 0 when it is not known. False when the card would not take it.
bool mt_capture_start(MtCapture* capture, uint32_t start_epoch);
void mt_capture_stop(MtCapture* capture);
bool mt_capture_running(MtCapture* capture);

// A frame from the radio. Any one thread.
void mt_capture_frame(MtCapture* capture, const uint8_t* frame, size_t len);
