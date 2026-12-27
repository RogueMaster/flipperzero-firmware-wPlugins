#pragma once

#include "mp3_player.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char base_dir[MP3_MAX_DIR_LEN];
    char* names[MP3_MAX_TRACKS]; /* Heap-allocated basenames without directory prefix */
    uint16_t count;

    /* Cursor in the visible sorted file list */
    uint16_t cursor;
    uint16_t scroll_offset;

    /* Currently playing track index in names[] (0..count-1), or UINT16_MAX if none */
    uint16_t current_index;

    /* Playback order */
    RepeatMode repeat_mode;
    bool shuffle;
    uint16_t shuffle_order[MP3_MAX_TRACKS];
    uint16_t shuffle_pos; /* Position inside shuffle_order[] of current_index */
    uint32_t rng_state;
} Playlist;

void playlist_init(Playlist* pl, uint32_t seed);
void playlist_clear(Playlist* pl);
void playlist_free(Playlist* pl);

/* Returns true if filename ends with .mp3 (case-insensitive) and is not a hidden dotfile */
bool playlist_is_mp3_filename(const char* name);

/* Add a track basename (no allocation failure check needed for callers). Returns false if full/invalid. */
bool playlist_add_track(Playlist* pl, const char* name);

/* Sort tracks alphabetically (case-insensitive) and rebuild shuffle order if needed */
void playlist_sort(Playlist* pl);

/* Configure base directory (copies safely, trims trailing slash except root) */
void playlist_set_dir(Playlist* pl, const char* dir);

/* Seed/rebuild Fisher-Yates shuffle order, optionally pinning anchor_index at position 0 */
void playlist_rebuild_shuffle(Playlist* pl, uint16_t anchor_index);

/* Mode controls */
void playlist_set_shuffle(Playlist* pl, bool enabled);
bool playlist_toggle_shuffle(Playlist* pl);
RepeatMode playlist_cycle_repeat(Playlist* pl);
const char* playlist_repeat_label(RepeatMode mode);

/* Track selection & navigation */
bool playlist_select_track(Playlist* pl, uint16_t index);
const char* playlist_get_name(const Playlist* pl, uint16_t index);
bool playlist_get_full_path(const Playlist* pl, uint16_t index, char* out, size_t out_size);

/* Compute next track index.
 * auto_advance = true when called on TrackEnded (respects RepeatModeOff/All/One).
 * auto_advance = false when user presses Next (moves forward; wraps if RepeatAll/One or Shuffle).
 * Returns false if playback should stop (e.g. end of list with RepeatModeOff).
 */
bool playlist_next(Playlist* pl, bool auto_advance, uint16_t* out_index);

/* Compute previous track index. Returns false if playlist is empty. */
bool playlist_prev(Playlist* pl, uint16_t* out_index);

/* UI list cursor movement with scroll window maintenance */
void playlist_move_cursor(Playlist* pl, int32_t delta);

#ifndef HOST_TEST
/* Scan a Flipper SD card directory for .mp3 files (non-recursive, sorted).
 * Returns number of MP3 files found, or -1 if directory cannot be opened. */
int32_t playlist_scan_dir(Playlist* pl, const char* dir);
#endif

#ifdef __cplusplus
}
#endif
