#pragma once

#include <gui/canvas.h>
#include <input/input.h>
#include <subghz/devices/devices.h>

typedef enum {
    BoarAirRf,
    BoarAirScan,
    BoarAirLog,
    BoarAirMemory,
} BoarAirView;

enum {
    BoarMemorySlots = 8,
    BoarScanChannels = 6,
    BoarScanStepHz = 250000,
    BoarScanMaxPoints = 1 + (928000000 - 779000000) / BoarScanStepHz,
};

typedef enum {
    BoarScanDefault,
    BoarScanFavorites,
    BoarScanBand300,
    BoarScanBand387,
    BoarScanBand779,
    BoarScanSourceCount,
} BoarScanSource;

typedef enum {
    BoarAudioOff,
    BoarAudioRssi,
    BoarAudioOok,
} BoarAudio;

typedef struct {
    uint32_t frequency;
    bool wide;
} BoarChannel;

typedef struct {
    char timestamp[20];
    BoarChannel channel;
    int rssi;
    bool automatic;
} BoarLogEntry;

typedef struct {
    BoarAirView view;
    BoarAirView rf_parent;
    bool rf_has_parent;
    const SubGhzDevice* device;
    BoarChannel channel;
    BoarChannel rf_before_scan;
    BoarChannel memories[BoarMemorySlots];
    bool memory_occupied[BoarMemorySlots];
    size_t memory_index;
    bool memories_loaded;
    bool settings_loaded;
    bool settings_writable;
    bool settings_dirty;
    uint32_t tuned;
    uint32_t sample_tick;
    int rssi;
    bool sample_valid;
    bool rf_signal;
    bool rf_gate_open_mode;
    bool rf_gate_menu;
    bool rf_gate_dirty;
    int rf_gate_dbm;
    bool ook_active;
    BoarAudio audio;
    BoarAudio rf_audio_preference;
    bool speaker_owned;
    unsigned pitch_hz;
    uint32_t beep_tick;
    const char* status;

    BoarChannel scan_list[BoarMemorySlots];
    size_t scan_count;
    size_t scan_index;
    BoarScanSource scan_source;
    int scan_threshold;
    uint8_t scan_high[(BoarScanMaxPoints + 7) / 8];
    bool scan_log;
    bool scan_sound;
    uint32_t scan_hits;
    BoarChannel last_hit;
    int hit_rssi;

    uint32_t log_index;
    uint32_t log_count;
    uint32_t log_frequency;
    BoarLogEntry log_entry;
    bool log_valid;
} BoarAir;

void boar_air_init(BoarAir* air);
void boar_air_open(BoarAir* air, BoarAirView view);
void boar_air_stop(BoarAir* air);
void boar_air_save_settings(BoarAir* air);
bool boar_air_back(BoarAir* air);
void boar_air_input(BoarAir* air, const InputEvent* event);
uint32_t boar_air_wait(const BoarAir* air);
bool boar_air_poll(BoarAir* air);
void boar_air_draw(Canvas* canvas, const BoarAir* air);
