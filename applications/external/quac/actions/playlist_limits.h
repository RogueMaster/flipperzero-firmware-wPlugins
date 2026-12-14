#pragma once

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

// Leave room for the draft, menu labels, and the rest of the app on the Flipper.
#define PLAYLIST_MAX_BYTES   (8U * 1024U)
#define PLAYLIST_MAX_ENTRIES 64U
#define PLAYLIST_LIMIT_ERROR "Playlist too large.\nMax 64 entries / 8 KiB."

static inline bool playlist_parse_number(const char* text, uint32_t* result) {
    if(*text < '0' || *text > '9') return false;
    char* end;
    errno = 0;
    unsigned long value = strtoul(text, &end, 10);
    if(errno || *end || value > UINT32_MAX) return false;
    *result = (uint32_t)value;
    return true;
}

// Zero is invalid for both the pause and play count keyboards.
static inline uint32_t playlist_positive_number(const char* text) {
    uint32_t value;
    return playlist_parse_number(text, &value) ? value : 0;
}
