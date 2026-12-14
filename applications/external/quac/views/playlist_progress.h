#pragma once

#include <gui/view.h>
#include "../actions/playlist_playback.h"

typedef struct PlaylistProgress PlaylistProgress;

PlaylistProgress* playlist_progress_alloc(void);
void playlist_progress_free(PlaylistProgress* progress);
View* playlist_progress_get_view(PlaylistProgress* progress);
void playlist_progress_reset(PlaylistProgress* progress, const char* playlist);
void playlist_progress_report(
    void* context,
    PlaylistPlaybackEvent event,
    const char* entry,
    uint32_t index,
    uint32_t total);
void playlist_progress_stop(PlaylistProgress* progress);
void playlist_progress_tick(PlaylistProgress* progress);
