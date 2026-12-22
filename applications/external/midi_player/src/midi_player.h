#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct Storage Storage;
typedef struct MidiPlayer MidiPlayer;

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MidiPlayerStatusStopped = 0,
    MidiPlayerStatusLoading,
    MidiPlayerStatusPlaying,
    MidiPlayerStatusPaused,
    MidiPlayerStatusDone,
    MidiPlayerStatusError,
} MidiPlayerStatus;

typedef enum {
    MidiPlayerModeMelody = 0, /**< Follow the most melodic channel */
    MidiPlayerModeArpeggio, /**< Cycle quickly through all held notes */
} MidiPlayerMode;

typedef struct {
    MidiPlayerStatus status;
    MidiPlayerMode mode;
    uint32_t position_ms;
    uint32_t duration_ms;
    uint8_t volume_percent;
    uint8_t note;
    bool has_note;
    const char* error; /**< Static string, set when status is MidiPlayerStatusError */
} MidiPlayerState;

MidiPlayer* midi_player_alloc(Storage* storage);
void midi_player_free(MidiPlayer* player);

/** Start a song from the beginning, stopping the current one first. */
void midi_player_start(MidiPlayer* player, const char* path);
/** Stop playback and wait until the speaker and the file are released. */
void midi_player_stop(MidiPlayer* player);

void midi_player_toggle_pause(MidiPlayer* player);
void midi_player_seek(MidiPlayer* player, int32_t offset_ms);
void midi_player_set_volume(MidiPlayer* player, uint8_t volume_percent);
void midi_player_set_mode(MidiPlayer* player, MidiPlayerMode mode);

MidiPlayerState midi_player_get_state(MidiPlayer* player);

#ifdef __cplusplus
}
#endif
