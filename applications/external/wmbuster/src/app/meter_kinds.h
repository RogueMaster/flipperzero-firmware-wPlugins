#pragma once
/* Meters that send two telegrams under one ID, one in clear and one
 * encrypted (Techem: CI A2 in T1 and an OMS telegram in C1, seconds
 * apart). Which of them fills the meter's row, and when the next one of
 * either kind is due. No furi includes, so it builds in the host tests. */

#include "meter.h"

/* True when text decoded from a telegram holds values, as opposed to a
 * payload no driver reads (hex dump) or a failed frame. The caller knows
 * whether the telegram stayed locked. */
bool wmbus_text_has_reading(const char* text);

/* Whether a telegram of `kind` whose decoded text is `text` replaces what
 * the row shows. Readings in clear come first, then decrypted ones, then a
 * payload without values, then a locked telegram; within a kind the newest
 * wins, except that a locked telegram never wipes a reading. */
bool meter_takes_row(const WmbusMeter* m, MeterKind kind, bool decrypted, const char* text);

/* The row shows data in clear and the meter also sends encrypted: the
 * encrypted telegram has a page of its own. */
bool meter_has_both(const WmbusMeter* m);

typedef enum {
    MeterLockNone = 0, /* nothing encrypted heard */
    MeterLockClosed, /* no key */
    MeterLockBad, /* a key is on file, it does not fit */
    MeterLockOpen, /* decrypted */
} MeterLock;
MeterLock meter_lock(const WmbusMeter* m);

/* Transmit interval of the kind expected next and the seconds since its
 * last packet, at tick `now_ms`: the countdown runs to the nearest packet
 * of either kind, and a kind that went silent (it may be sent only at
 * times) never hides the other. *interval_s is 0 while no interval is
 * known; *since_s is then the time since any packet. */
void meter_next_packet(
    const WmbusMeter* m,
    uint32_t now_ms,
    uint32_t* interval_s,
    uint32_t* since_s);
