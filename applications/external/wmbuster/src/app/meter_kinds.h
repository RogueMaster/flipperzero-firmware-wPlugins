#pragma once
/* Meters that send two telegrams under one ID, one in clear and one
 * encrypted (Techem: CI A2 in T1 and an OMS telegram in C1, seconds
 * apart). The row keeps the latest of each: the one in clear is on the Data
 * page and the encrypted one on a page of its own, or on the Data page when
 * nothing came in clear. No furi includes, so it builds in the host tests. */

#include "meter.h"

/* Note an encrypted telegram just heard. False when the row must keep the
 * one it has: a telegram that stays locked never wipes one that opened, as a
 * meter may also send some in a mode the app can't read. */
bool meter_note_encrypted(WmbusMeter* m, bool decrypted, bool key_found);

/* A number of packets for the list, which counts the encrypted ones and those
 * in clear apart: "999", then whole thousands, "1k" to "99k", where it stops, as
 * both have to fit the row. Empty for 0. */
#define METER_COUNT_LEN 4
void meter_count_fmt(uint32_t n, char out[METER_COUNT_LEN]);

/* The meter sends in clear and encrypted: the encrypted telegram has a page
 * of its own. */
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
