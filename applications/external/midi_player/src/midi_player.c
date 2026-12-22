#include "midi_player.h"

#include "midi_cache_reader.h"
#include "midi_song.h"
#include "midi_synth.h"
#include "midi_voices.h"

#include <furi.h>
#include <storage/storage.h>

#include <stdlib.h>
#include <string.h>

#define MIDI_PLAYER_COMMAND_QUEUE_DEPTH    (8U)
#define MIDI_PLAYER_THREAD_STACK_SIZE      (4096U)
#define MIDI_PLAYER_DEFAULT_VOLUME_PERCENT (80U)
#define MIDI_PLAYER_MIN_AUDIBLE_NOTE_MS    (38U)
#define MIDI_PLAYER_RENDER_PERIOD_MS       (10U)
#define MIDI_PLAYER_ARPEGGIO_STEP_MS       (40U)
#define MIDI_PLAYER_LEAD_REST_MS           (500U)

typedef enum {
    MidiPlayerCommandWake = 0,
    MidiPlayerCommandTogglePause,
    MidiPlayerCommandSeek,
    MidiPlayerCommandSetVolume,
    MidiPlayerCommandSetMode,
} MidiPlayerCommandType;

typedef struct {
    MidiPlayerCommandType type;
    int32_t value;
} MidiPlayerCommand;

struct MidiPlayer {
    Storage* storage;
    FuriThread* thread;
    FuriMessageQueue* commands;
    FuriMutex* mutex;
    FuriString* path;
    MidiPlayerState state; // Guarded by mutex
    volatile bool stop_requested;
};

/** Everything the playback thread needs for one song. */
typedef struct {
    MidiPlayer* player;
    File* file;
    MidiCacheReader cache;
    MidiParser parser;
    MidiSongInfo info;
    MidiSongClock clock;
    MidiVoices voices;
    MidiSynth synth;
    MidiSynthStyle channel_styles[MIDI_SONG_CHANNEL_COUNT];
    MidiPlayerMode mode;

    // Next event to play and the song time it is due at
    bool has_event;
    MidiEvent event;
    uint64_t event_time_us;

    // Song time is measured from this system tick, so delays never add up
    uint32_t start_ms;
    bool paused;
    uint32_t paused_position_ms;
    uint32_t arpeggio_step_ms;

    // Other channels only fill in once the lead has rested for a while
    bool lead_held;
    bool lead_resting;
    uint32_t lead_rest_start_ms;
} MidiPlayback;

typedef enum {
    MidiPlaybackWaitDue, /**< The next event has to be played now */
    MidiPlaybackWaitSeeked, /**< The position changed, the next event is different */
    MidiPlaybackWaitStop,
} MidiPlaybackWait;

static size_t midi_player_file_read(void* context, uint8_t* data, size_t size) {
    return storage_file_read(context, data, size);
}

static bool midi_player_file_seek(void* context, uint32_t position) {
    return storage_file_seek(context, position, true);
}

static void midi_player_set_status(MidiPlayer* player, MidiPlayerStatus status) {
    furi_mutex_acquire(player->mutex, FuriWaitForever);
    player->state.status = status;
    furi_mutex_release(player->mutex);
}

static void midi_player_set_error(MidiPlayer* player, const char* error) {
    furi_mutex_acquire(player->mutex, FuriWaitForever);
    player->state.status = MidiPlayerStatusError;
    player->state.error = error;
    furi_mutex_release(player->mutex);
}

static bool midi_player_should_continue(void* context) {
    const MidiPlayer* player = context;
    return !player->stop_requested;
}

static uint32_t midi_playback_position_ms(const MidiPlayback* playback) {
    return playback->paused ? playback->paused_position_ms : furi_get_tick() - playback->start_ms;
}

static void midi_playback_set_position_ms(MidiPlayback* playback, uint32_t position_ms) {
    playback->start_ms = furi_get_tick() - position_ms;
    playback->paused_position_ms = position_ms;
}

static void midi_playback_publish(MidiPlayback* playback) {
    MidiPlayer* player = playback->player;
    const uint32_t duration_ms = (uint32_t)(playback->info.duration_us / 1000U);
    const uint32_t position_ms = midi_playback_position_ms(playback);

    furi_mutex_acquire(player->mutex, FuriWaitForever);
    player->state.duration_ms = duration_ms;
    player->state.position_ms = MIN(position_ms, duration_ms);
    player->state.has_note = playback->synth.active;
    player->state.note = playback->synth.note;
    furi_mutex_release(player->mutex);
}

static void midi_playback_arpeggio_step(MidiPlayback* playback) {
    MidiVoice voice;
    if(midi_voices_select_next(&playback->voices, playback->synth.note, &voice)) {
        midi_synth_note_on(&playback->synth, voice.note, voice.velocity, voice.style, false);
        playback->arpeggio_step_ms = furi_get_tick();
    }
}

/** Make the synth follow the held voices. Set note_started if a note was just pressed. */
static void midi_playback_update_synth(MidiPlayback* playback, bool note_started) {
    MidiVoice voice;
    const bool found = midi_voices_select_melody(
        &playback->voices, playback->info.has_lead_channel, playback->info.lead_channel, &voice);

    const bool lead_held = found && voice.channel == playback->info.lead_channel;
    if(lead_held) {
        playback->lead_resting = false;
    } else if(playback->lead_held) {
        playback->lead_resting = true;
        playback->lead_rest_start_ms = furi_get_tick();
    }
    playback->lead_held = lead_held;

    if(!found || (playback->mode == MidiPlayerModeMelody && playback->lead_resting)) {
        midi_synth_release_note(&playback->synth, MIDI_PLAYER_MIN_AUDIBLE_NOTE_MS);
        return;
    }

    if(playback->mode == MidiPlayerModeArpeggio) {
        // While the current note is held, the render loop does the stepping
        if(!playback->synth.active || playback->synth.release_pending ||
           !midi_voices_has_note(&playback->voices, playback->synth.note)) {
            midi_playback_arpeggio_step(playback);
        }
        return;
    }

    // Only a note that has just been pressed may restart the one that is playing
    const bool retrigger = note_started && voice.channel == playback->event.channel &&
                           voice.note == playback->event.note;
    midi_synth_note_on(&playback->synth, voice.note, voice.velocity, voice.style, retrigger);
}

static void midi_playback_render(MidiPlayback* playback) {
    if(playback->lead_resting && !playback->paused &&
       furi_get_tick() - playback->lead_rest_start_ms >= MIDI_PLAYER_LEAD_REST_MS) {
        playback->lead_resting = false;
        midi_playback_update_synth(playback, false);
    }
    if(playback->mode == MidiPlayerModeArpeggio && playback->synth.active &&
       !playback->synth.release_pending &&
       furi_get_tick() - playback->arpeggio_step_ms >= MIDI_PLAYER_ARPEGGIO_STEP_MS) {
        midi_playback_arpeggio_step(playback);
    }
    midi_synth_render(&playback->synth);
}

/** Read the next event unless one is already waiting. */
static MidiParserStatus midi_playback_fetch(MidiPlayback* playback) {
    if(playback->has_event) {
        return MidiParserStatusOk;
    }

    const MidiParserStatus status = midi_parser_next_event(&playback->parser, &playback->event);
    if(status == MidiParserStatusOk) {
        playback->has_event = true;
        playback->event_time_us =
            midi_song_clock_advance(&playback->clock, playback->event.absolute_tick);
    }
    return status;
}

/** Apply the waiting event to the song state without making a sound. */
static void midi_playback_apply_event(MidiPlayback* playback) {
    const MidiEvent* event = &playback->event;
    playback->has_event = false;

    if(event->type == MidiEventTypeTempo) {
        midi_song_clock_set_tempo(&playback->clock, event->tempo_us_per_quarter);
        return;
    }
    if(event->channel == MIDI_SONG_DRUM_CHANNEL) {
        return;
    }

    if(event->type == MidiEventTypeNoteOn) {
        const MidiVoice voice = {
            .channel = event->channel,
            .note = event->note,
            .velocity = event->velocity,
            .style = playback->channel_styles[event->channel],
            .start_tick = event->absolute_tick,
        };
        midi_voices_note_on(&playback->voices, &voice);
    } else if(event->type == MidiEventTypeNoteOff) {
        midi_voices_note_off(&playback->voices, event->channel, event->note);
    } else if(event->type == MidiEventTypeAllNotesOff) {
        midi_voices_channel_off(&playback->voices, event->channel);
    } else if(event->type == MidiEventTypeProgramChange) {
        playback->channel_styles[event->channel] = midi_synth_style_from_program(event->program);
    }
}

static void midi_playback_rewind(MidiPlayback* playback) {
    midi_parser_rewind(&playback->parser);
    midi_song_clock_init(&playback->clock, midi_parser_get_header(&playback->parser));
    midi_voices_clear(&playback->voices);
    playback->has_event = false;
    for(size_t i = 0U; i < MIDI_SONG_CHANNEL_COUNT; i++) {
        playback->channel_styles[i] = MidiSynthStylePiano;
    }
}

static void midi_playback_seek(MidiPlayback* playback, int32_t offset_ms) {
    const int64_t duration_ms = playback->info.duration_us / 1000U;
    const int64_t position_ms = midi_playback_position_ms(playback);
    const int64_t target_ms = CLAMP(position_ms + offset_ms, duration_ms, 0);

    midi_synth_stop(&playback->synth);
    playback->lead_held = false;
    playback->lead_resting = false;
    if(target_ms < position_ms) {
        midi_playback_rewind(playback);
    }

    // Run through skipped events so that notes, instruments and tempo stay correct
    while(!playback->player->stop_requested &&
          midi_playback_fetch(playback) == MidiParserStatusOk &&
          playback->event_time_us < (uint64_t)target_ms * 1000U) {
        midi_playback_apply_event(playback);
    }

    midi_playback_set_position_ms(playback, (uint32_t)target_ms);
    if(!playback->paused) {
        midi_playback_update_synth(playback, false);
    }
}

static void midi_playback_toggle_pause(MidiPlayback* playback) {
    const uint32_t position_ms = midi_playback_position_ms(playback);
    playback->paused = !playback->paused;
    midi_playback_set_position_ms(playback, position_ms);

    if(playback->paused) {
        midi_synth_stop(&playback->synth);
        midi_player_set_status(playback->player, MidiPlayerStatusPaused);
    } else {
        midi_playback_update_synth(playback, false);
        midi_player_set_status(playback->player, MidiPlayerStatusPlaying);
    }
}

/** Returns true if the playback position changed. */
static bool
    midi_playback_handle_command(MidiPlayback* playback, const MidiPlayerCommand* command) {
    switch(command->type) {
    case MidiPlayerCommandTogglePause:
        midi_playback_toggle_pause(playback);
        return false;
    case MidiPlayerCommandSeek:
        midi_playback_seek(playback, command->value);
        return true;
    case MidiPlayerCommandSetVolume:
        midi_synth_set_volume(&playback->synth, (float)command->value / 100.0f);
        return false;
    case MidiPlayerCommandSetMode:
        playback->mode = (MidiPlayerMode)command->value;
        if(!playback->paused) {
            midi_playback_update_synth(playback, false);
        }
        return false;
    default:
        return false;
    }
}

/** Keep the sound and the controls going until the next event is due. */
static MidiPlaybackWait midi_playback_wait(MidiPlayback* playback) {
    const uint32_t due_ms = (uint32_t)(playback->event_time_us / 1000U);

    while(!playback->player->stop_requested) {
        midi_playback_publish(playback);

        uint32_t timeout = FuriWaitForever;
        if(!playback->paused) {
            const uint32_t position_ms = midi_playback_position_ms(playback);
            const uint32_t remaining_ms = due_ms > position_ms ? due_ms - position_ms : 0U;
            timeout = MIN(remaining_ms, MIDI_PLAYER_RENDER_PERIOD_MS);
        }

        MidiPlayerCommand command;
        if(furi_message_queue_get(playback->player->commands, &command, timeout) == FuriStatusOk) {
            if(midi_playback_handle_command(playback, &command)) {
                return MidiPlaybackWaitSeeked;
            }
        } else if(timeout == 0U) {
            return MidiPlaybackWaitDue;
        }
        midi_playback_render(playback);
    }

    return MidiPlaybackWaitStop;
}

/** Open and analyze the song. Returns NULL on success or an error message. */
static const char* midi_playback_open(MidiPlayback* playback) {
    MidiPlayer* player = playback->player;
    if(!storage_file_open(
           playback->file, furi_string_get_cstr(player->path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        return "Cannot open file";
    }

    const MidiByteReader file_reader = {
        .read = midi_player_file_read,
        .seek = midi_player_file_seek,
        .context = playback->file,
    };
    midi_cache_reader_init(
        &playback->cache, &file_reader, (uint32_t)storage_file_size(playback->file));
    const MidiByteReader reader = midi_cache_reader_get(&playback->cache);

    MidiParserStatus status = midi_parser_open(&playback->parser, &reader);
    if(status == MidiParserStatusOk) {
        status = midi_parser_read_header(&playback->parser);
    }
    if(status == MidiParserStatusOk) {
        status = midi_song_analyze(
            &playback->parser, &playback->info, midi_player_should_continue, player);
    }
    if(status != MidiParserStatusOk) {
        return midi_parser_status_string(status);
    }
    if(playback->info.note_count == 0U) {
        return "No playable notes";
    }
    if(!midi_synth_acquire(&playback->synth)) {
        return "Speaker is busy";
    }
    return NULL;
}

static void midi_playback_run(MidiPlayback* playback) {
    MidiPlayer* player = playback->player;

    midi_playback_rewind(playback);
    midi_playback_set_position_ms(playback, 0U);
    midi_player_set_status(player, MidiPlayerStatusPlaying);

    while(true) {
        const MidiParserStatus status = midi_playback_fetch(playback);
        if(status == MidiParserStatusEof) {
            midi_playback_publish(playback);
            midi_player_set_status(player, MidiPlayerStatusDone);
            return;
        }
        if(status != MidiParserStatusOk) {
            midi_player_set_error(player, midi_parser_status_string(status));
            return;
        }

        const MidiPlaybackWait result = midi_playback_wait(playback);
        if(result == MidiPlaybackWaitStop) {
            return;
        }
        if(result == MidiPlaybackWaitDue) {
            midi_playback_apply_event(playback);
            midi_playback_update_synth(playback, playback->event.type == MidiEventTypeNoteOn);
        }
    }
}

static int32_t midi_player_thread(void* context) {
    MidiPlayer* player = context;

    // Too big for the stack
    MidiPlayback* playback = malloc(sizeof(MidiPlayback));
    memset(playback, 0, sizeof(*playback));
    playback->player = player;
    playback->file = storage_file_alloc(player->storage);
    midi_synth_init(&playback->synth);

    const MidiPlayerState state = midi_player_get_state(player);
    playback->mode = state.mode;
    midi_synth_set_volume(&playback->synth, (float)state.volume_percent / 100.0f);

    const char* error = midi_playback_open(playback);
    if(player->stop_requested) {
        midi_player_set_status(player, MidiPlayerStatusStopped);
    } else if(error) {
        midi_player_set_error(player, error);
    } else {
        midi_playback_run(playback);
    }

    midi_synth_release(&playback->synth);
    storage_file_close(playback->file);
    storage_file_free(playback->file);
    free(playback);

    furi_mutex_acquire(player->mutex, FuriWaitForever);
    player->state.has_note = false;
    furi_mutex_release(player->mutex);
    return 0;
}

static void midi_player_send(MidiPlayer* player, MidiPlayerCommandType type, int32_t value) {
    const MidiPlayerCommand command = {.type = type, .value = value};
    furi_message_queue_put(player->commands, &command, 0U);
}

MidiPlayer* midi_player_alloc(Storage* storage) {
    MidiPlayer* player = malloc(sizeof(MidiPlayer));
    memset(player, 0, sizeof(*player));
    player->storage = storage;
    player->commands =
        furi_message_queue_alloc(MIDI_PLAYER_COMMAND_QUEUE_DEPTH, sizeof(MidiPlayerCommand));
    player->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    player->path = furi_string_alloc();
    player->state.volume_percent = MIDI_PLAYER_DEFAULT_VOLUME_PERCENT;
    return player;
}

void midi_player_free(MidiPlayer* player) {
    midi_player_stop(player);
    furi_string_free(player->path);
    furi_mutex_free(player->mutex);
    furi_message_queue_free(player->commands);
    free(player);
}

void midi_player_start(MidiPlayer* player, const char* path) {
    midi_player_stop(player);

    furi_string_set_str(player->path, path);
    furi_message_queue_reset(player->commands);
    player->stop_requested = false;

    furi_mutex_acquire(player->mutex, FuriWaitForever);
    player->state.status = MidiPlayerStatusLoading;
    player->state.position_ms = 0U;
    player->state.duration_ms = 0U;
    player->state.error = NULL;
    furi_mutex_release(player->mutex);

    player->thread = furi_thread_alloc_ex(
        "MidiPlayback", MIDI_PLAYER_THREAD_STACK_SIZE, midi_player_thread, player);
    furi_thread_start(player->thread);
}

void midi_player_stop(MidiPlayer* player) {
    if(!player->thread) {
        return;
    }

    player->stop_requested = true;
    // Wakes the thread if it is paused. A full queue means it is already awake.
    midi_player_send(player, MidiPlayerCommandWake, 0);
    furi_thread_join(player->thread);
    furi_thread_free(player->thread);
    player->thread = NULL;
    midi_player_set_status(player, MidiPlayerStatusStopped);
}

void midi_player_toggle_pause(MidiPlayer* player) {
    midi_player_send(player, MidiPlayerCommandTogglePause, 0);
}

void midi_player_seek(MidiPlayer* player, int32_t offset_ms) {
    midi_player_send(player, MidiPlayerCommandSeek, offset_ms);
}

void midi_player_set_volume(MidiPlayer* player, uint8_t volume_percent) {
    volume_percent = MIN(volume_percent, 100U);
    furi_mutex_acquire(player->mutex, FuriWaitForever);
    player->state.volume_percent = volume_percent;
    furi_mutex_release(player->mutex);
    midi_player_send(player, MidiPlayerCommandSetVolume, volume_percent);
}

void midi_player_set_mode(MidiPlayer* player, MidiPlayerMode mode) {
    furi_mutex_acquire(player->mutex, FuriWaitForever);
    player->state.mode = mode;
    furi_mutex_release(player->mutex);
    midi_player_send(player, MidiPlayerCommandSetMode, (int32_t)mode);
}

MidiPlayerState midi_player_get_state(MidiPlayer* player) {
    furi_mutex_acquire(player->mutex, FuriWaitForever);
    const MidiPlayerState state = player->state;
    furi_mutex_release(player->mutex);
    return state;
}
