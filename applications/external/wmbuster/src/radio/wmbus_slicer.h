#pragma once
/*
 * Frame slicer: turns the bytes the CC1101 delivers after a sync word into
 * one CRC-checked link frame. Plain C, no furi, built by the host tests.
 *
 * The chip runs in infinite-length mode: after a sync word it keeps
 * streaming, noise included, and looks for no other sync until RX is
 * restarted. So the slicer says as early as it can that the current stream
 * is finished (a frame) or worthless (a reject), and the caller restarts RX
 * on both.
 *
 *   T1: 3-of-6 chips, Format A.
 *   C1: the C-mode sync is 54 3D 54 CD (Format A) or 54 3D 54 3D (Format B).
 *       The chip matches the first 54 3D, so the stream starts with 54 and
 *       the format byte; plain NRZ from the L byte on. A stream that starts
 *       at the format byte is taken too.
 *   CT: C1 when the stream starts like that, else T1. None of 54, CD, 3D
 *       can start a 3-of-6 stream, so the two never mix up.
 *   S1: Manchester chips, Format A.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../app/settings.h"

/* Longest frame on air: L = 255 in Format A, 256 bytes + 17 block CRCs. */
#define WMBUS_SLICER_FRAME_MAX 290

typedef enum {
    WmbusSliceMore = 0, /* keep feeding                                    */
    WmbusSliceFrame, /* `payload` holds a frame, CRC bytes removed      */
    WmbusSliceReject, /* no frame can come out of this stream            */
} WmbusSliceResult;

typedef enum {
    WmbusRouteNone = 0, /* not decided yet */
    WmbusRoute3of6,
    WmbusRouteNrzA,
    WmbusRouteNrzB,
    WmbusRouteManchester,
} WmbusSliceRoute;

typedef struct {
    WmbusMode mode;
    WmbusSliceRoute route;
    bool busy; /* a stream is partly read               */
    bool c_mark; /* C-mode 54 seen, format byte is next   */
    uint32_t acc; /* chips not decoded yet, newest lowest  */
    uint8_t acc_bits;
    size_t len; /* frame bytes in `data`                 */
    size_t needed; /* frame bytes incl. CRCs, 0 = L unknown */
    bool block1_ok; /* first Format A block passed its CRC   */
    size_t payload_len;
    uint8_t data[WMBUS_SLICER_FRAME_MAX];
    uint8_t payload[WMBUS_SLICER_FRAME_MAX];
} WmbusSlicer;

/* Start waiting for a new stream. Keeps `payload` / `payload_len`. */
void wmbus_slicer_reset(WmbusSlicer* s);
void wmbus_slicer_init(WmbusSlicer* s, WmbusMode mode);

/* Feed the next bytes of the stream. After Frame or Reject the slicer is
 * already reset and the rest of `bytes` is dropped. */
WmbusSliceResult wmbus_slicer_push(WmbusSlicer* s, const uint8_t* bytes, size_t n);

/* Whether a stream is partly read. */
bool wmbus_slicer_busy(const WmbusSlicer* s);
