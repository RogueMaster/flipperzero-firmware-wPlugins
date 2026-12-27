#include "playlist.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HOST_TEST
#include <furi.h>
#include <storage/storage.h>
#endif

static uint32_t xorshift32(uint32_t* state) {
    uint32_t x = *state;
    if(x == 0) {
        x = 0xA3C59AC3U;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static int strcasecmp_ascii(const char* a, const char* b) {
    while(*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if(ca != cb) {
            return ca - cb;
        }
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static char* dup_str(const char* src, size_t max_len) {
    size_t len = strlen(src);
    if(len > max_len) {
        len = max_len;
    }
    char* copy = malloc(len + 1);
    if(!copy) {
        return NULL;
    }
    memcpy(copy, src, len);
    copy[len] = '\0';
    return copy;
}

void playlist_init(Playlist* pl, uint32_t seed) {
    memset(pl, 0, sizeof(*pl));
    pl->current_index = UINT16_MAX;
    pl->repeat_mode = RepeatModeAll;
    pl->shuffle = false;
    pl->rng_state = seed ? seed : 0x13579BDFU;
    playlist_set_dir(pl, MP3_DEFAULT_MUSIC_DIR);
}

void playlist_clear(Playlist* pl) {
    for(uint16_t i = 0; i < pl->count; i++) {
        free(pl->names[i]);
        pl->names[i] = NULL;
    }
    pl->count = 0;
    pl->cursor = 0;
    pl->scroll_offset = 0;
    pl->current_index = UINT16_MAX;
    pl->shuffle_pos = 0;
}

void playlist_free(Playlist* pl) {
    playlist_clear(pl);
}

bool playlist_is_mp3_filename(const char* name) {
    if(!name || name[0] == '\0' || name[0] == '.') {
        return false;
    }
    size_t len = strlen(name);
    if(len < 5) { /* minimum "a.mp3" */
        return false;
    }
    const char* ext = name + len - 4;
    return ext[0] == '.' && tolower((unsigned char)ext[1]) == 'm' &&
           tolower((unsigned char)ext[2]) == 'p' && ext[3] == '3';
}

void playlist_set_dir(Playlist* pl, const char* dir) {
    if(!dir || dir[0] == '\0') {
        dir = MP3_DEFAULT_MUSIC_DIR;
    }
    size_t len = strlen(dir);
    if(len >= sizeof(pl->base_dir)) {
        len = sizeof(pl->base_dir) - 1;
    }
    memcpy(pl->base_dir, dir, len);
    pl->base_dir[len] = '\0';

    while(len > 1 && pl->base_dir[len - 1] == '/') {
        pl->base_dir[--len] = '\0';
    }
}

bool playlist_add_track(Playlist* pl, const char* name) {
    if(!pl || !name || pl->count >= MP3_MAX_TRACKS) {
        return false;
    }
    if(!playlist_is_mp3_filename(name)) {
        return false;
    }
    char* copy = dup_str(name, MP3_MAX_NAME_LEN - 1);
    if(!copy) {
        return false;
    }
    pl->names[pl->count++] = copy;
    return true;
}

void playlist_sort(Playlist* pl) {
    if(!pl) {
        return;
    }
    /* Insertion sort: small, non-recursive, avoids firmware-disabled qsort symbol */
    for(uint16_t i = 1; i < pl->count; i++) {
        char* key = pl->names[i];
        int32_t j = (int32_t)i - 1;
        while(j >= 0 && strcasecmp_ascii(pl->names[j], key) > 0) {
            pl->names[j + 1] = pl->names[j];
            j--;
        }
        pl->names[j + 1] = key;
    }
    if(pl->shuffle) {
        playlist_rebuild_shuffle(pl, pl->current_index);
    } else {
        for(uint16_t i = 0; i < pl->count; i++) {
            pl->shuffle_order[i] = i;
        }
        pl->shuffle_pos = (pl->current_index < pl->count) ? pl->current_index : 0;
    }
}

void playlist_rebuild_shuffle(Playlist* pl, uint16_t anchor_index) {
    if(!pl || pl->count == 0) {
        if(pl) {
            pl->shuffle_pos = 0;
        }
        return;
    }

    for(uint16_t i = 0; i < pl->count; i++) {
        pl->shuffle_order[i] = i;
    }

    /* Fisher-Yates shuffle */
    for(uint16_t i = pl->count - 1; i > 0; i--) {
        uint16_t j = (uint16_t)(xorshift32(&pl->rng_state) % (uint32_t)(i + 1));
        uint16_t tmp = pl->shuffle_order[i];
        pl->shuffle_order[i] = pl->shuffle_order[j];
        pl->shuffle_order[j] = tmp;
    }

    /* Pin currently playing track at slot 0 so we don't repeat it immediately */
    if(anchor_index < pl->count) {
        for(uint16_t i = 0; i < pl->count; i++) {
            if(pl->shuffle_order[i] == anchor_index) {
                uint16_t tmp = pl->shuffle_order[0];
                pl->shuffle_order[0] = pl->shuffle_order[i];
                pl->shuffle_order[i] = tmp;
                break;
            }
        }
        pl->shuffle_pos = 0;
    } else {
        pl->shuffle_pos = 0;
    }
}

void playlist_set_shuffle(Playlist* pl, bool enabled) {
    if(!pl) {
        return;
    }
    if(pl->shuffle == enabled) {
        return;
    }
    pl->shuffle = enabled;
    if(enabled) {
        playlist_rebuild_shuffle(pl, pl->current_index);
    } else if(pl->current_index < pl->count) {
        pl->shuffle_pos = pl->current_index;
    }
}

bool playlist_toggle_shuffle(Playlist* pl) {
    playlist_set_shuffle(pl, !pl->shuffle);
    return pl->shuffle;
}

RepeatMode playlist_cycle_repeat(Playlist* pl) {
    pl->repeat_mode = (RepeatMode)((pl->repeat_mode + 1) % RepeatModeCount);
    return pl->repeat_mode;
}

const char* playlist_repeat_label(RepeatMode mode) {
    switch(mode) {
    case RepeatModeAll:
        return "ALL";
    case RepeatModeOne:
        return "ONE";
    case RepeatModeOff:
    default:
        return "OFF";
    }
}

bool playlist_select_track(Playlist* pl, uint16_t index) {
    if(!pl || index >= pl->count) {
        return false;
    }
    pl->current_index = index;
    pl->cursor = index;

    if(pl->cursor < pl->scroll_offset) {
        pl->scroll_offset = pl->cursor;
    } else if(pl->cursor >= pl->scroll_offset + MP3_VISIBLE_ROWS) {
        pl->scroll_offset = (uint16_t)(pl->cursor - MP3_VISIBLE_ROWS + 1);
    }

    if(pl->shuffle) {
        bool found = false;
        for(uint16_t i = 0; i < pl->count; i++) {
            if(pl->shuffle_order[i] == index) {
                pl->shuffle_pos = i;
                found = true;
                break;
            }
        }
        if(!found) {
            playlist_rebuild_shuffle(pl, index);
        }
    } else {
        pl->shuffle_pos = index;
    }
    return true;
}

const char* playlist_get_name(const Playlist* pl, uint16_t index) {
    if(!pl || index >= pl->count) {
        return NULL;
    }
    return pl->names[index];
}

bool playlist_get_full_path(const Playlist* pl, uint16_t index, char* out, size_t out_size) {
    if(!pl || !out || out_size == 0 || index >= pl->count) {
        return false;
    }
    int n;
    if(strcmp(pl->base_dir, "/") == 0) {
        n = snprintf(out, out_size, "/%s", pl->names[index]);
    } else {
        n = snprintf(out, out_size, "%s/%s", pl->base_dir, pl->names[index]);
    }
    return n > 0 && (size_t)n < out_size;
}

bool playlist_next(Playlist* pl, bool auto_advance, uint16_t* out_index) {
    if(!pl || pl->count == 0 || !out_index) {
        return false;
    }

    if(pl->current_index >= pl->count) {
        uint16_t first = pl->shuffle ? pl->shuffle_order[0] : 0;
        playlist_select_track(pl, first);
        *out_index = first;
        return true;
    }

    if(auto_advance && pl->repeat_mode == RepeatModeOne) {
        *out_index = pl->current_index;
        return true;
    }

    if(pl->shuffle) {
        if(pl->shuffle_pos + 1 < pl->count) {
            pl->shuffle_pos++;
            uint16_t next_idx = pl->shuffle_order[pl->shuffle_pos];
            pl->current_index = next_idx;
            *out_index = next_idx;
            return true;
        }
        if(auto_advance && pl->repeat_mode == RepeatModeOff) {
            return false;
        }
        /* Re-shuffle for next round, avoiding immediate repeat of last track when count > 1 */
        uint16_t prev_last = pl->current_index;
        playlist_rebuild_shuffle(pl, UINT16_MAX);
        if(pl->count > 1 && pl->shuffle_order[0] == prev_last) {
            uint16_t tmp = pl->shuffle_order[0];
            pl->shuffle_order[0] = pl->shuffle_order[1];
            pl->shuffle_order[1] = tmp;
        }
        pl->shuffle_pos = 0;
        uint16_t next_idx = pl->shuffle_order[0];
        pl->current_index = next_idx;
        *out_index = next_idx;
        return true;
    }

    if(pl->current_index + 1 < pl->count) {
        uint16_t next_idx = (uint16_t)(pl->current_index + 1);
        playlist_select_track(pl, next_idx);
        *out_index = next_idx;
        return true;
    }

    if(auto_advance && pl->repeat_mode == RepeatModeOff) {
        return false;
    }

    playlist_select_track(pl, 0);
    *out_index = 0;
    return true;
}

bool playlist_prev(Playlist* pl, uint16_t* out_index) {
    if(!pl || pl->count == 0 || !out_index) {
        return false;
    }

    if(pl->current_index >= pl->count) {
        uint16_t first = pl->shuffle ? pl->shuffle_order[0] : 0;
        playlist_select_track(pl, first);
        *out_index = first;
        return true;
    }

    if(pl->shuffle) {
        if(pl->shuffle_pos > 0) {
            pl->shuffle_pos--;
        } else {
            pl->shuffle_pos = (uint16_t)(pl->count - 1);
        }
        uint16_t prev_idx = pl->shuffle_order[pl->shuffle_pos];
        pl->current_index = prev_idx;
        *out_index = prev_idx;
        return true;
    }

    uint16_t prev_idx = (pl->current_index > 0) ? (uint16_t)(pl->current_index - 1) :
                                                  (uint16_t)(pl->count - 1);
    playlist_select_track(pl, prev_idx);
    *out_index = prev_idx;
    return true;
}

void playlist_move_cursor(Playlist* pl, int32_t delta) {
    if(!pl || pl->count == 0) {
        return;
    }
    int32_t next = (int32_t)pl->cursor + delta;
    if(next < 0) {
        next = (int32_t)pl->count - 1;
    } else if(next >= (int32_t)pl->count) {
        next = 0;
    }
    pl->cursor = (uint16_t)next;

    if(pl->cursor < pl->scroll_offset) {
        pl->scroll_offset = pl->cursor;
    } else if(pl->cursor >= pl->scroll_offset + MP3_VISIBLE_ROWS) {
        pl->scroll_offset = (uint16_t)(pl->cursor - MP3_VISIBLE_ROWS + 1);
    }
}

#ifndef HOST_TEST
int32_t playlist_scan_dir(Playlist* pl, const char* dir) {
    if(!pl) {
        return -1;
    }

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* dir_handle = storage_file_alloc(storage);
    FileInfo file_info;
    char name_buf[MP3_MAX_NAME_LEN];

    const char* target = (dir && dir[0] != '\0') ? dir : pl->base_dir;
    playlist_set_dir(pl, target);

    /* Ensure default /ext/music folder exists on first run */
    if(strcmp(pl->base_dir, MP3_DEFAULT_MUSIC_DIR) == 0) {
        storage_simply_mkdir(storage, MP3_DEFAULT_MUSIC_DIR);
    }

    int32_t result = -1;
    if(storage_dir_open(dir_handle, pl->base_dir)) {
        playlist_clear(pl);
        while(storage_dir_read(dir_handle, &file_info, name_buf, sizeof(name_buf))) {
            if(file_info_is_dir(&file_info)) {
                continue;
            }
            if(playlist_is_mp3_filename(name_buf)) {
                if(!playlist_add_track(pl, name_buf)) {
                    break;
                }
            }
        }
        storage_dir_close(dir_handle);
        playlist_sort(pl);
        result = (int32_t)pl->count;
    } else {
        FURI_LOG_W(MP3_PLAYER_TAG, "Cannot open dir: %s", pl->base_dir);
    }

    storage_file_free(dir_handle);
    furi_record_close(RECORD_STORAGE);
    return result;
}
#endif
