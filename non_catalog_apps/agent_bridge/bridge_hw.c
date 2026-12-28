/* bridge_hw: debounce rules for the NFC reader and the infrared receiver, no furi dependency. See
 * bridge_hw.h. */
#include "bridge_hw.h"

#include <string.h>

void tag_debounce_reset(TagDebounce* d) {
    if(d) memset(d, 0, sizeof(*d));
}

bool tag_debounce(TagDebounce* d, const uint8_t* uid, size_t len, uint32_t now_ms) {
    if(!d || !uid || len < TAG_UID_MIN || len > TAG_UID_MAX) return false;
    bool same = d->valid && d->len == len && memcmp(d->uid, uid, len) == 0;
    bool present = same && (uint32_t)(now_ms - d->seen_ms) < TAG_ABSENT_MS;
    d->valid = true;
    d->len = (uint8_t)len;
    memset(d->uid, 0, sizeof(d->uid));
    memcpy(d->uid, uid, len);
    d->seen_ms = now_ms;
    return !present;
}

void tag_debounce_resume(TagDebounce* d, uint32_t now_ms) {
    if(d && d->valid) d->seen_ms = now_ms;
}

void key_debounce_reset(KeyDebounce* d) {
    if(d) memset(d, 0, sizeof(*d));
}

bool key_debounce(KeyDebounce* d, int32_t proto, uint32_t addr, uint32_t cmd, uint32_t now_ms) {
    if(!d) return false;
    bool same = d->valid && d->proto == proto && d->addr == addr && d->cmd == cmd;
    if(same && (uint32_t)(now_ms - d->sent_ms) < KEY_HOLD_MS) return false;
    d->valid = true;
    d->proto = proto;
    d->addr = addr;
    d->cmd = cmd;
    d->sent_ms = now_ms;
    return true;
}

void echo_guard_reset(EchoGuard* g) {
    if(g) memset(g, 0, sizeof(*g));
}

void echo_guard_mark(EchoGuard* g, uint32_t now_ms) {
    if(!g) return;
    g->active = true;
    g->start_ms = now_ms;
}

bool echo_guard_blocks(EchoGuard* g, uint32_t now_ms) {
    if(!g || !g->active) return false;
    if((uint32_t)(now_ms - g->start_ms) < IR_ECHO_MS) return true;
    g->active = false; /* past the window: a wrapped clock never brings it back */
    return false;
}
