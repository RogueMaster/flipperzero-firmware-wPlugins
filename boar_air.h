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

typedef struct {
    uint32_t frequency;
    bool wide;
} BoarChannel;

typedef struct {
    BoarAirView view;
    BoarAirView rf_parent;
    bool rf_has_parent;
    const SubGhzDevice* device;
    BoarChannel channel;
    BoarChannel rf_before_scan;
    BoarChannel memories[BoarMemorySlots];
    size_t memory_index;
    size_t preset_index;
    uint32_t tuned;
    uint32_t sample_tick;
    int rssi;
    bool sample_valid;
    bool pulse_monitor;
    const char* status;

    BoarChannel scan_list[BoarMemorySlots];
    size_t scan_count;
    size_t scan_index;
    BoarScanSource scan_source;
    int scan_threshold;
    uint8_t scan_high[(BoarScanMaxPoints + 7) / 8];
    bool scan_log;
    uint32_t scan_hits;
    BoarChannel last_hit;
    int hit_rssi;

    uint32_t log_index;
    char log_line[40];
} BoarAir;

void boar_air_init(BoarAir* air);
void boar_air_open(BoarAir* air, BoarAirView view);
bool boar_air_back(BoarAir* air);
void boar_air_input(BoarAir* air, const InputEvent* event);
uint32_t boar_air_wait(const BoarAir* air);
bool boar_air_poll(BoarAir* air);
void boar_air_draw(Canvas* canvas, const BoarAir* air);
