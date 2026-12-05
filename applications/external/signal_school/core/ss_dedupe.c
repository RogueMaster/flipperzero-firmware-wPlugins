#include "ss_dedupe.h"

#include <string.h>

void ss_dedupe_reset(SsDedupe* dedupe) {
    memset(dedupe, 0, sizeof(*dedupe));
}

bool ss_dedupe_is_new(SsDedupe* dedupe, const char* protocol, uint64_t key, uint32_t now_ms) {
    /* Unsigned subtraction keeps this right when the tick counter wraps. */
    const bool is_repeat = dedupe->has_last && dedupe->key == key &&
                           strncmp(dedupe->protocol, protocol, SS_PROTOCOL_NAME_MAX - 1) == 0 &&
                           (now_ms - dedupe->last_ms) < SS_DEDUPE_WINDOW_MS;

    dedupe->has_last = true;
    dedupe->key = key;
    dedupe->last_ms = now_ms;
    strncpy(dedupe->protocol, protocol, SS_PROTOCOL_NAME_MAX - 1);
    dedupe->protocol[SS_PROTOCOL_NAME_MAX - 1] = '\0';
    return !is_repeat;
}
