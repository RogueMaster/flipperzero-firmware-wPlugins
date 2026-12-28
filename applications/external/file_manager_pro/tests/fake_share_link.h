/* Host-test fake for the BLE link (replaces fmp_share_ble.c in the test build). */
#pragma once
#include "fake_platform.h"

/* Resets the fake link: instant acknowledgement, link starts succeed. */
void fake_share_link_reset(void);

/* When true, fmp_share_link_start() fails (as if Bluetooth were unavailable). */
void fake_share_link_set_fail_start(bool fail);

/* When true, accepted frames stay "in flight" (tx_busy) until
 * fake_share_link_ack() is called, like a BLE indication awaiting confirmation. */
void fake_share_link_set_hold(bool hold);

/* Number of fmp_share_link_start / fmp_share_link_stop calls so far. */
int fake_share_link_starts(void);
int fake_share_link_stops(void);
bool fake_share_link_started(void);

/* Reject the next N transmit attempts (the transport returns false). */
void fake_share_link_reject_next(int attempts);

/* Frames accepted by the transport. `fake_share_link_tx_seq()` increases by one
 * for every accepted frame; the last frame is copied into `out`. */
int fake_share_link_tx_seq(void);
uint16_t fake_share_link_last_tx(uint8_t* out, uint16_t max);

/* Confirms the in-flight frame (clears tx_busy) when hold mode is on. */
void fake_share_link_ack(FmpApp* app);

/* Phone frames built the same way the web sender page (tools/phone/fmp_receive.html) builds them. */
uint16_t fake_share_build_phone_frame(
    uint8_t type,
    const uint8_t* payload,
    uint16_t plen,
    uint8_t* out,
    uint16_t max);
