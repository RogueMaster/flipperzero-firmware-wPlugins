#pragma once

// Test tag's ISO 14443-A poller on the NFC HAL, one frame at a time, plus the reader's lone RF
// pause and the receive mask. The firmware's poller leaves no way to act between two frames.
// Call everything from the thread that called scout_poller_acquire(): the HAL mutex and its
// events belong to that thread.

#include "scout_tag.h"

#include <furi_hal_nfc.h>
#include <toolbox/bit_buffer.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 1 ms: REQA, the select steps and every Ultralight command but WRITE. */
#define SCOUT_POLLER_FWT_FC (FURI_HAL_NFC_CARRIER_HZ / 1000U)

/** One Miller pause: 32/fc, 2.36 us. */
#define SCOUT_POLLER_PAUSE_FC (32U)

bool scout_poller_acquire(void);
void scout_poller_release(void);

/** Field on, then the 5 ms guard time. */
bool scout_poller_field_on(void);
/** Field off and wait, so the tag loses power. Also ends the receive mask. */
void scout_poller_field_off(uint32_t off_ms);
/** The field did not come on, or the HAL timed out, since the last scout_poller_field_on(). */
bool scout_poller_failed(void);

ScoutTagReply scout_poller_reqa(BitBuffer* rx);
ScoutTagReply scout_poller_trx(const BitBuffer* tx, BitBuffer* rx, uint32_t fwt_fc);

/** Field off for width_cycles CPU cycles and nothing else, through the chip's transparent mode. */
void scout_poller_pause(uint32_t width_cycles);

/** From the next frame on, the receiver ignores the tag for steps * SCOUT_TAG_MASK_STEP_FC
 *  after each frame sent, until the field goes off. A reply that starts meanwhile is lost or
 *  comes out cut. 0 keeps the HAL's mask: called first in a field, it leaves one register write
 *  for later, so the gap before the masked frame stays short. */
void scout_poller_mask(uint8_t steps);

#ifdef __cplusplus
}
#endif
