#pragma once

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define MP3_PLAYER_TAG "Mp3Player"

#define MP3_DEFAULT_MUSIC_DIR "/ext/music"
#define MP3_APP_DATA_DIR      "/ext/apps_data/mp3_player"
#define MP3_SETTINGS_PATH     MP3_APP_DATA_DIR "/settings.cfg"

#define MP3_MAX_TRACKS     128
#define MP3_MAX_PATH_LEN   256
#define MP3_MAX_DIR_LEN    160
#define MP3_MAX_NAME_LEN   96
#define MP3_VISIBLE_ROWS   5

#define MP3_DEFAULT_VOLUME 80
#define MP3_VOLUME_STEP    5

/* Audio engine constants: 64 MHz / 1024 = 62.5 kHz PWM carrier, / 4 = 15,625 Hz PCM */
#define MP3_PWM_ARR           1023U
#define MP3_PWM_MID           512U
#define MP3_AUDIO_SAMPLE_RATE 15625U
#define MP3_RING_BUFFER_SIZE  4096U /* Must be power of 2 (~262 ms @ 15.625 kHz) */

typedef enum {
    RepeatModeOff = 0,
    RepeatModeAll = 1,
    RepeatModeOne = 2,
    RepeatModeCount = 3,
} RepeatMode;

typedef enum {
    PlayerViewList = 0,
    PlayerViewNowPlaying = 1,
} PlayerView;

typedef enum {
    PlaybackStateStopped = 0,
    PlaybackStatePlaying = 1,
    PlaybackStatePaused = 2,
    PlaybackStateError = 3,
} PlaybackState;

typedef enum {
    AudioEventNone = 0,
    AudioEventTrackEnded = 1,
    AudioEventOpenError = 2,
    AudioEventDecodeError = 3,
} AudioEvent;

typedef struct {
    RepeatMode repeat_mode;
    bool shuffle;
    uint8_t volume; /* 0..100 */
    char music_dir[MP3_MAX_DIR_LEN];
} PlayerSettings;
