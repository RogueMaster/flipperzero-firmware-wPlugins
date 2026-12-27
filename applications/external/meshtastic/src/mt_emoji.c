// SPDX-License-Identifier: GPL-3.0-only
#include "mt_emoji.h"
#include "mt_text.h"

#define TAG              "MtEmoji"
#define MT_EMOJI_PATH    APP_ASSETS_PATH("emoji.bin")
#define MT_EMOJI_HEADER  8
#define MT_EMOJI_CACHE   16 // a screen of them
#define MT_EMOJI_LOOKUPS 16 // code points recently looked up, found or not

typedef struct {
    uint16_t index;
    uint32_t used; // a counter's value when it was last asked for; 0 = empty
    uint8_t xbm[MT_EMOJI_BYTES];
} MtEmojiCached;

static struct {
    FuriMutex* mutex; // the file and the cache
    File* file;
    // The code points are looked up in the file (a binary search, a few reads): a table of
    // them in memory would be 2.8 KB the app cannot spare.
    uint16_t count;
    uint32_t clock;
    MtEmojiCached cache[MT_EMOJI_CACHE];
    // Each lookup in the file is a binary search, a dozen reads of the card: the names
    // seen again and again (and the code points that are not there) are remembered.
    uint32_t looked_up[MT_EMOJI_LOOKUPS];
    int16_t looked_up_index[MT_EMOJI_LOOKUPS]; // -1: not an emoji the file has
    uint8_t looked_up_next;
} mt_emoji;

void mt_emoji_init(Storage* storage) {
    memset(&mt_emoji, 0, sizeof(mt_emoji));
    mt_emoji.mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    File* file = storage_file_alloc(storage);
    uint8_t header[MT_EMOJI_HEADER];
    bool ok = storage_file_open(file, MT_EMOJI_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(file, header, sizeof(header)) == sizeof(header) &&
              memcmp(header, "MTEM", 4) == 0 && header[4] == 1 && header[5] == MT_EMOJI_SIZE;
    uint16_t count = ok ? (uint16_t)(header[6] | (header[7] << 8)) : 0;
    if(count && count <= MT_TEXT_EMOJI_MAX + 1) {
        mt_emoji.count = count;
        mt_emoji.file = file;
        FURI_LOG_I(TAG, "%u emoji", count);
        return;
    }
    FURI_LOG_W(TAG, "no emoji: %s is not there or not readable", MT_EMOJI_PATH);
    storage_file_close(file);
    storage_file_free(file);
}

void mt_emoji_deinit(void) {
    if(mt_emoji.file) {
        storage_file_close(mt_emoji.file);
        storage_file_free(mt_emoji.file);
    }
    furi_mutex_free(mt_emoji.mutex);
    memset(&mt_emoji, 0, sizeof(mt_emoji));
}

// Call with the mutex held. The code point of entry i, read from the file; 0 when the read
// fails.
static uint32_t mt_emoji_read_code_point(uint16_t i) {
    uint32_t code_point = 0; // little-endian in the file, as here
    if(!storage_file_seek(mt_emoji.file, MT_EMOJI_HEADER + (uint32_t)i * 4, true) ||
       storage_file_read(mt_emoji.file, &code_point, 4) != 4) {
        return 0;
    }
    return code_point;
}

int32_t mt_emoji_lookup(void* context, uint32_t code_point) {
    UNUSED(context);
    if(!mt_emoji.count) return -1;
    int32_t found = -1;
    furi_mutex_acquire(mt_emoji.mutex, FuriWaitForever);
    for(uint8_t i = 0; i < MT_EMOJI_LOOKUPS; i++) {
        if(mt_emoji.looked_up[i] == code_point) {
            found = mt_emoji.looked_up_index[i];
            furi_mutex_release(mt_emoji.mutex);
            return found;
        }
    }
    bool read_failed = false;
    int32_t low = 0;
    int32_t high = (int32_t)mt_emoji.count - 1;
    while(low <= high) {
        int32_t mid = (low + high) / 2;
        uint32_t at = mt_emoji_read_code_point((uint16_t)mid);
        if(!at) {
            read_failed = true;
            break;
        }
        if(at == code_point) {
            found = mid;
            break;
        }
        if(at < code_point) {
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    }
    if(!read_failed && code_point) {
        uint8_t slot = mt_emoji.looked_up_next++ % MT_EMOJI_LOOKUPS;
        mt_emoji.looked_up[slot] = code_point;
        mt_emoji.looked_up_index[slot] = (int16_t)found;
    }
    furi_mutex_release(mt_emoji.mutex);
    return found;
}

uint32_t mt_emoji_code_point(uint16_t index) {
    if(index >= mt_emoji.count) return 0;
    furi_mutex_acquire(mt_emoji.mutex, FuriWaitForever);
    uint32_t code_point = mt_emoji_read_code_point(index);
    furi_mutex_release(mt_emoji.mutex);
    return code_point;
}

bool mt_emoji_picture(uint16_t index, uint8_t xbm[MT_EMOJI_BYTES]) {
    if(index >= mt_emoji.count) return false;
    bool found = false;
    furi_mutex_acquire(mt_emoji.mutex, FuriWaitForever);
    MtEmojiCached* oldest = &mt_emoji.cache[0];
    for(size_t i = 0; i < MT_EMOJI_CACHE && !found; i++) {
        MtEmojiCached* c = &mt_emoji.cache[i];
        if(c->used && c->index == index) {
            c->used = ++mt_emoji.clock;
            memcpy(xbm, c->xbm, MT_EMOJI_BYTES);
            found = true;
        } else if(c->used < oldest->used) {
            oldest = c;
        }
    }
    if(!found) {
        uint32_t at =
            MT_EMOJI_HEADER + (uint32_t)mt_emoji.count * 4 + (uint32_t)index * MT_EMOJI_BYTES;
        if(storage_file_seek(mt_emoji.file, at, true) &&
           storage_file_read(mt_emoji.file, oldest->xbm, MT_EMOJI_BYTES) == MT_EMOJI_BYTES) {
            oldest->index = index;
            oldest->used = ++mt_emoji.clock;
            memcpy(xbm, oldest->xbm, MT_EMOJI_BYTES);
            found = true;
        } else {
            oldest->used = 0; // the card went away mid-read: nothing half-read is kept
        }
    }
    furi_mutex_release(mt_emoji.mutex);
    return found;
}

size_t mt_emoji_expand(char* dst, size_t dst_size, const char* src) {
    if(!dst_size) return 0;
    size_t n = 0;
    while(*src) {
        uint16_t index;
        if(!mt_text_emoji_at(src, &index)) {
            if(n + 1 >= dst_size) break;
            dst[n++] = *src++;
            continue;
        }
        src += 2;
        uint32_t code_point = mt_emoji_code_point(index);
        if(!code_point) continue;
        // The older symbols are drawn as text unless they are asked for as emoji.
        bool selector = code_point < 0x1F000;
        if(n + 4 + (selector ? 3 : 0) >= dst_size) break;
        n += mt_text_utf8_put(dst + n, code_point);
        if(selector) n += mt_text_utf8_put(dst + n, 0xFE0F);
    }
    dst[n] = '\0';
    return n;
}
