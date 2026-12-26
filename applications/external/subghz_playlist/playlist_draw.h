#pragma once

#include <gui/canvas.h>

typedef enum {
    PlaylistStateNone,
    PlaylistStateOverview,
    PlaylistStateSending,
    PlaylistStateResult,
} PlaylistState;

/** Everything the screens show. The strings are only read during the draw. */
typedef struct {
    PlaylistState state;
    const char* playlist; // file name of the playlist
    const char* file; // file being sent
    const char* failed_file; // the last one that failed, or empty
    const char* unsaved_file; // the last one whose new rolling code could not be saved, or empty
    int32_t total; // files in the playlist, negative if it can't be read
    int32_t current; // 1-based number of the file being sent
    int32_t repetitions; // 0 is forever
    int32_t round; // 1-based
    int32_t sent; // over all rounds
    int32_t failed;
    bool file_failed; // the current file can't be sent
    bool incomplete; // the playlist couldn't be read to its end
    bool paused;
} PlaylistScreen;

void playlist_draw(Canvas* canvas, const PlaylistScreen* screen);
