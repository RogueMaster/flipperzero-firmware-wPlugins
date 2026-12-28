/* bridge_hw: the firmware-independent rules for the device's own readers (NFC, infrared).
 *
 * Three small state machines, each a struct plus pure functions that take the time as a
 * millisecond count (any monotonic clock; differences are taken modulo 2^32, so a wrapping clock
 * is fine):
 *   - TagDebounce: a tag resting in the field is read several times a second; its UID is reported
 *     once, and again only after it has been away for TAG_ABSENT_MS;
 *   - KeyDebounce: a held remote key sends repeat frames; the key counts once per KEY_HOLD_MS;
 *   - EchoGuard: for IR_ECHO_MS after the app's own transmit, nothing received is a key.
 * No furi dependency, so the host tests build it too (see tests/run.sh).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bridge_msg.h" /* TAG_UID_MIN, TAG_UID_MAX */

#define TAG_ABSENT_MS 2000 /* a tag must be away this long before the same UID is sent again */
#define KEY_HOLD_MS   1500 /* a held (or quickly pressed again) key counts once per this long */
#define IR_ECHO_MS    300 /* after the app's own transmit, received signals are not keys */

/* ---------- tag ---------------------------------------------------------------------- */

typedef struct {
    bool valid; /* uid holds the tag last seen */
    uint8_t len;
    uint8_t uid[TAG_UID_MAX];
    uint32_t seen_ms; /* when it was last seen in the field */
} TagDebounce;

void tag_debounce_reset(TagDebounce* d);
/* A tag was read at now_ms. True when its UID is to be sent: a first tag, another tag than the last
 * one, or the same tag after TAG_ABSENT_MS without a read. Every read of the tag in the field moves
 * the absence clock, sent or not. False, and nothing changes, for NULL or a length outside
 * TAG_UID_MIN..TAG_UID_MAX. */
bool tag_debounce(TagDebounce* d, const uint8_t* uid, size_t len, uint32_t now_ms);
/* Reading starts again at now_ms after a pause (the reader was off on another screen): the tag last
 * seen counts as still in the field, so one left resting on the device is not sent a second time. */
void tag_debounce_resume(TagDebounce* d, uint32_t now_ms);

/* ---------- remote key --------------------------------------------------------------- */

typedef struct {
    bool valid;
    int32_t proto; /* the firmware's protocol number */
    uint32_t addr;
    uint32_t cmd;
    uint32_t sent_ms; /* when this key last counted */
} KeyDebounce;

void key_debounce_reset(KeyDebounce* d);
/* A key was decoded at now_ms. True when it counts: a first key, another key than the last one, or
 * the same key KEY_HOLD_MS or more after it last counted (so a held key counts once per
 * KEY_HOLD_MS). False for NULL. */
bool key_debounce(KeyDebounce* d, int32_t proto, uint32_t addr, uint32_t cmd, uint32_t now_ms);

/* ---------- own transmit ------------------------------------------------------------- */

typedef struct {
    bool active;
    uint32_t start_ms;
} EchoGuard;

void echo_guard_reset(EchoGuard* g);
/* The app's own transmit ended at now_ms. */
void echo_guard_mark(EchoGuard* g, uint32_t now_ms);
/* True while a signal received at now_ms may be the app's own: less than IR_ECHO_MS after the last
 * mark. The guard ends by itself at the first check past the window. False for NULL. */
bool echo_guard_blocks(EchoGuard* g, uint32_t now_ms);
