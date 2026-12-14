#pragma once

#include <furi.h>
#include <stdatomic.h>

typedef enum {
    PlaylistPlaybackPass,
    PlaylistPlaybackEntry,
    PlaylistPlaybackEntryDone,
} PlaylistPlaybackEvent;

// Entry text is valid only during PlaylistPlaybackEntry.
typedef void (*PlaylistPlaybackCallback)(
    void* context,
    PlaylistPlaybackEvent event,
    const char* entry,
    uint32_t index,
    uint32_t total);

bool playlist_parse_ir_entry(
    FuriString* line,
    FuriString* entry,
    const char* directory,
    uint32_t* pause,
    FuriString* error);

// A count of zero repeats until cancellation; other counts are total playthroughs.
void playlist_ir_repeat(
    void* context,
    const FuriString* path,
    FuriString* error,
    uint32_t count,
    const atomic_bool* cancel,
    PlaylistPlaybackCallback callback,
    void* callback_context);
