#pragma once

// The reader's first frame after a select, taken off the NFC chip's pins in transparent mode,
// and an AUTH in it answered with nT by hand at +0, the earliest slot ISO 14443-A allows: the
// chip's own path answers no sooner than +8, and Iron Logic's OTP 2 looks for +0. Also the RF
// pause of its OTP 1, which the chip never reports

#include "scout_rules.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ScoutXtx ScoutXtx;

typedef struct {
    uint8_t bits; /**< 7 or 36, the frame's length on air; 0 if none came or it made no frame. */
    uint8_t data[4]; /**< 7 bits: data[0]. 36 bits: 4 bytes, the last 2 meant as CRC_A. */
    bool crc_ok; /**< 36 bits: every parity bit and the CRC_A good. */
    bool sent; /**< An AUTH with good parity and CRC_A, answered at +0 with the prepared nT. */
    /** The field went off during the frame wait: the chip in transparent mode misses that. */
    bool field_lost;
    bool lost; /**< A frame came, with the field on, but decoded to none: noise, or a bad take. */
    /** A frame came: its first pause's start after scout_xtx_run's since, in us. Capped at
     *  UINT16_MAX, which the frame wait never reaches. */
    uint16_t start_us;
} ScoutXtxResult;

/** nt as for scout_xtx_prepare. */
ScoutXtx* scout_xtx_alloc(const uint8_t* nt);

void scout_xtx_free(ScoutXtx* xtx);

/** Encode nt for the next run, unless it already is: ~100 us, too slow right after a select. */
void scout_xtx_prepare(ScoutXtx* xtx, const uint8_t* nt);

/** NFC worker, right after the select: waits up to 4 ms for the frame, 4.4 ms in all with
 *  interrupts off. The chip never sees the frame, so the caller hands it to whatever needs it.
 *  @param since DWT cycles the frame's start is timed from: the SAK's
 *  @return valid until the next run. */
const ScoutXtxResult* scout_xtx_run(ScoutXtx* xtx, uint32_t since);

/** NFC worker, right after the emulation sent an ATQA: waits up to 1.2 ms for a pause or a
 *  frame and decodes the frame. The chip never sees either. Interrupts off for at most 2.3 ms.
 *  @return seen ScoutWatchBroken when MISO could not be read, or the field went with no frame. */
ScoutWatchResult scout_xtx_watch(void);

#ifdef __cplusplus
}
#endif
