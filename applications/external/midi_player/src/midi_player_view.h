#pragma once

#include "midi_player.h"

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct MidiPlayerView MidiPlayerView;

/** Called for every key except Back, which is left to the view dispatcher. */
typedef void (*MidiPlayerViewInputCallback)(InputKey key, InputType type, void* context);

MidiPlayerView* midi_player_view_alloc(void);
void midi_player_view_free(MidiPlayerView* player_view);
View* midi_player_view_get_view(MidiPlayerView* player_view);
void midi_player_view_set_input_callback(
    MidiPlayerView* player_view,
    MidiPlayerViewInputCallback callback,
    void* context);

void midi_player_view_set_title(MidiPlayerView* player_view, const char* title);
/** Show a new player state. Also advances the title scrolling, so call it regularly. */
void midi_player_view_update(MidiPlayerView* player_view, const MidiPlayerState* state);

#ifdef __cplusplus
}
#endif
