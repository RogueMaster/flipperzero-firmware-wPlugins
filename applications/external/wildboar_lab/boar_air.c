#include "boar_air.h"

#include <furi.h>
#include <furi_hal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <storage/storage.h>
#include <subghz/devices/cc1101_int/cc1101_int_interconnect.h>

#define BOAR_LOG_PATH APP_DATA_PATH("airlog.v1.csv")

enum {
    ScanDwellMs = 120,
    RfSampleMs = 80,
    TuningStepHz = 25000,
    LogLineSize = 39
};

static const uint32_t channels[BoarScanChannels] = {
    315000000,
    390000000,
    418000000,
    433920000,
    868350000,
    915000000,
};

typedef struct {
    uint32_t minimum;
    uint32_t maximum;
    const char* title;
} BoarBand;

static const BoarBand bands[] = {
    {300000000, 348000000, "300-348 MHz"},
    {387000000, 464000000, "387-464 MHz"},
    {779000000, 928000000, "779-928 MHz"},
};

static bool frequency_valid(uint32_t hz) {
    for(size_t i = 0; i < COUNT_OF(bands); ++i) {
        if(hz >= bands[i].minimum && hz <= bands[i].maximum) {
            return furi_hal_subghz_is_frequency_valid(hz);
        }
    }
    return false;
}

static void frequency_text(char* text, size_t size, uint32_t hz) {
    const unsigned khz = (hz + 500) / 1000;
    snprintf(text, size, "%u.%03u MHz", khz / 1000, khz % 1000);
}

static void memory_path(char* path, size_t size, size_t index) {
    snprintf(path, size, APP_DATA_PATH("favorite-%u.v1"), (unsigned)index);
}

static void memory_read(BoarAir* air) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    for(size_t i = 0; i < BoarMemorySlots; ++i) {
        char path[32];
        memory_path(path, sizeof(path), i);
        uint32_t stored = 0;
        if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
           storage_file_size(file) == sizeof(stored) &&
           storage_file_read(file, &stored, sizeof(stored)) == sizeof(stored)) {
            const uint32_t frequency = stored & UINT32_C(0x7fffffff);
            if(frequency_valid(frequency)) {
                air->memories[i] = (BoarChannel){frequency, (stored >> 31) != 0};
            }
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static const char* memory_save(BoarAir* air) {
    size_t free_slot = BoarMemorySlots;
    for(size_t i = 0; i < BoarMemorySlots; ++i) {
        if(air->memories[i].frequency == air->channel.frequency &&
           air->memories[i].wide == air->channel.wide) {
            return "Already saved";
        }
        if(!air->memories[i].frequency && free_slot == BoarMemorySlots) free_slot = i;
    }
    if(free_slot == BoarMemorySlots) return "Memory full";

    char path[32];
    memory_path(path, sizeof(path), free_slot);
    const uint32_t stored = air->channel.frequency | ((uint32_t)air->channel.wide << 31);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(file, &stored, sizeof(stored)) == sizeof(stored);
    ok = storage_file_close(file) && ok;
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    if(!ok) return "SD write failed";
    air->memories[free_slot] = air->channel;
    air->memory_index = free_slot;
    return "Favorite saved";
}

static void memory_remove(BoarAir* air) {
    if(!air->memories[air->memory_index].frequency) return;
    char path[32];
    memory_path(path, sizeof(path), air->memory_index);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const FS_Error result = storage_common_remove(storage, path);
    furi_record_close(RECORD_STORAGE);
    if(result == FSE_OK || result == FSE_NOT_EXIST) {
        air->memories[air->memory_index] = (BoarChannel){0};
        air->status = "Favorite deleted";
    } else {
        air->status = "SD delete failed";
    }
}

static bool log_append(uint32_t frequency, int rssi, bool automatic, bool wide) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    char record[64];
    const int length = snprintf(
        record,
        sizeof(record),
        "%04u-%02u-%02u %02u:%02u:%02u,%09u,%+04d,%c,%c\n",
        (unsigned)now.year,
        (unsigned)now.month,
        (unsigned)now.day,
        (unsigned)now.hour,
        (unsigned)now.minute,
        (unsigned)now.second,
        (unsigned)frequency,
        rssi,
        automatic ? 'A' : 'M',
        wide ? 'W' : 'N');
    if(length != LogLineSize) return false;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, BOAR_LOG_PATH, FSAM_READ_WRITE, FSOM_OPEN_ALWAYS)) {
        const uint64_t size = storage_file_size(file);
        if(size <= UINT32_MAX - LogLineSize) {
            const uint32_t end = (uint32_t)(size - size % LogLineSize);
            // A power loss may leave a partial final record. The next append replaces it.
            if(storage_file_seek(file, end, true)) {
                ok = storage_file_write(file, record, LogLineSize) == LogLineSize &&
                     storage_file_sync(file);
            }
        }
    }
    ok = storage_file_close(file) && ok;
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static void log_read(BoarAir* air, uint32_t index) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, BOAR_LOG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t count = storage_file_size(file) / LogLineSize;
        if(index < count && count <= UINT32_MAX / LogLineSize) {
            char record[LogLineSize + 1];
            const uint32_t offset = (uint32_t)((count - 1 - index) * LogLineSize);
            if(storage_file_seek(file, offset, true) &&
               storage_file_read(file, record, LogLineSize) == LogLineSize && record[19] == ',' &&
               record[29] == ',' && record[34] == ',' && record[36] == ',' && record[38] == '\n') {
                record[LogLineSize] = '\0';
                memcpy(air->log_line, record, sizeof(record));
                air->log_index = index;
                air->status = NULL;
            } else {
                air->status = "SD read failed";
            }
        } else if(!count) {
            air->status = "No recorded events";
        }
    } else {
        air->status = storage_file_get_error(file) == FSE_NOT_EXIST ? "No recorded events" :
                                                                      "SD read failed";
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void pulse_capture(bool level, uint32_t duration, void* context) {
    UNUSED(level);
    UNUSED(duration);
    UNUSED(context);
}

static void pulse_monitor_stop(BoarAir* air) {
    if(!air->pulse_monitor) return;
    subghz_devices_stop_async_rx(air->device);
    subghz_devices_set_async_mirror_pin(air->device, NULL);
    furi_hal_speaker_release();
    air->pulse_monitor = false;
}

static void tune(BoarAir* air, BoarChannel channel) {
    if(air->pulse_monitor) subghz_devices_stop_async_rx(air->device);
    subghz_devices_idle(air->device);
    // Reloading the preset resets the chip, so only do it when the bandwidth changes.
    if(!air->tuned || channel.wide != air->channel.wide) {
        subghz_devices_load_preset(
            air->device,
            channel.wide ? FuriHalSubGhzPresetOok650Async : FuriHalSubGhzPresetOok270Async,
            NULL);
    }
    air->channel = channel;
    air->tuned = subghz_devices_set_frequency(air->device, channel.frequency);
    subghz_devices_flush_rx(air->device);
    if(air->pulse_monitor) {
        subghz_devices_start_async_rx(air->device, pulse_capture, NULL);
    } else {
        subghz_devices_set_rx(air->device);
    }
    air->sample_tick = furi_get_tick();
    air->sample_valid = false;
}

static BoarChannel scan_channel(const BoarAir* air, size_t index) {
    if(air->scan_source == BoarScanDefault) return (BoarChannel){channels[index], true};
    if(air->scan_source == BoarScanFavorites) return air->scan_list[index];

    const BoarBand* band = &bands[air->scan_source - BoarScanBand300];
    return (BoarChannel){band->minimum + index * BoarScanStepHz, true};
}

static void scan_set_source(BoarAir* air, BoarScanSource source) {
    size_t count = BoarScanChannels;
    if(source == BoarScanFavorites) {
        count = 0;
        for(size_t slot = 0; slot < BoarMemorySlots; ++slot) {
            if(air->memories[slot].frequency) air->scan_list[count++] = air->memories[slot];
        }
    } else if(source >= BoarScanBand300) {
        const BoarBand* band = &bands[source - BoarScanBand300];
        count = 1 + (band->maximum - band->minimum) / BoarScanStepHz;
    }

    air->scan_source = source;
    air->scan_count = count;
    air->scan_index = 0;
    air->scan_hits = 0;
    air->last_hit = (BoarChannel){0};
    memset(air->scan_high, 0, sizeof(air->scan_high));
    air->status = NULL;
    tune(air, scan_channel(air, 0));
}

static void scan_move_source(BoarAir* air, bool forward) {
    const size_t step = forward ? 1 : BoarScanSourceCount - 1;
    BoarScanSource next = (air->scan_source + step) % BoarScanSourceCount;
    if(next == BoarScanFavorites) {
        bool available = false;
        for(size_t i = 0; i < BoarMemorySlots; ++i) {
            if(air->memories[i].frequency) available = true;
        }
        if(!available) next = (next + step) % BoarScanSourceCount;
    }
    scan_set_source(air, next);
}

void boar_air_init(BoarAir* air) {
    air->preset_index = 3;
    air->channel.frequency = channels[air->preset_index];
    air->scan_threshold = -75;
    memory_read(air);
}

void boar_air_open(BoarAir* air, BoarAirView view) {
    air->view = view;
    air->rf_has_parent = false;
    air->status = NULL;
    if(view == BoarAirLog) {
        air->log_line[0] = '\0';
        air->log_index = 0;
        log_read(air, 0);
    }
    if(view != BoarAirRf && view != BoarAirScan) return;

    subghz_devices_init();
    air->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!air->device) {
        subghz_devices_deinit();
        air->status = "Radio unavailable";
        return;
    }
    // The built-in radio has no begin callback. The SDK preset performs the hardware reset.
    if(view == BoarAirScan) {
        air->rf_before_scan = air->channel;
        air->scan_log = false;
        scan_set_source(air, BoarScanDefault);
    } else {
        tune(air, air->channel);
    }
}

static void boar_air_close(BoarAir* air) {
    if(!air->device) return;
    pulse_monitor_stop(air);
    subghz_devices_sleep(air->device);
    subghz_devices_deinit();
    air->device = NULL;
    air->tuned = 0;
    if(air->view == BoarAirScan) {
        air->channel = air->rf_before_scan;
    }
}

static void open_rf_channel(BoarAir* air, BoarChannel channel) {
    const BoarAirView origin = air->view;
    boar_air_close(air);
    air->channel = channel;
    boar_air_open(air, BoarAirRf);
    air->rf_has_parent = true;
    air->rf_parent = origin;
}

bool boar_air_back(BoarAir* air) {
    boar_air_close(air);
    if(air->view != BoarAirRf || !air->rf_has_parent) return true;

    const BoarAirView origin = air->rf_parent;
    air->rf_has_parent = false;
    if(origin == BoarAirScan) {
        const BoarScanSource source = air->scan_source;
        boar_air_open(air, BoarAirScan);
        if(air->device && source != BoarScanDefault) scan_set_source(air, source);
    } else {
        air->view = origin;
        air->status = NULL;
    }
    return false;
}

uint32_t boar_air_wait(const BoarAir* air) {
    if(!air->device) return FuriWaitForever;
    const uint32_t interval =
        furi_ms_to_ticks(air->view == BoarAirScan ? ScanDwellMs : RfSampleMs);
    const uint32_t elapsed = furi_get_tick() - air->sample_tick;
    return elapsed >= interval ? 0 : interval - elapsed;
}

bool boar_air_poll(BoarAir* air) {
    if(boar_air_wait(air)) return false;
    const bool scanning = air->view == BoarAirScan;
    air->rssi = (int)subghz_devices_get_rssi(air->device);
    air->sample_valid = true;
    air->sample_tick = furi_get_tick();
    if(!scanning) return true;

    uint8_t* high = &air->scan_high[air->scan_index / 8];
    const uint8_t mask = 1u << (air->scan_index % 8);
    if(air->rssi >= air->scan_threshold && !(*high & mask)) {
        ++air->scan_hits;
        air->last_hit = air->channel;
        air->hit_rssi = air->rssi;
        *high |= mask;
        if(air->scan_log &&
           !log_append(air->channel.frequency, air->rssi, true, air->channel.wide)) {
            air->scan_log = false;
            air->status = "SD write failed";
        }
    } else if(air->rssi <= air->scan_threshold - 5) {
        *high &= (uint8_t)~mask;
    }
    if(air->scan_count > 1) {
        air->scan_index = (air->scan_index + 1) % air->scan_count;
        tune(air, scan_channel(air, air->scan_index));
    }
    return true;
}

static void rf_input(BoarAir* air, const InputEvent* event) {
    if(!air->device) return;
    const bool channel_key = event->key == InputKeyUp || event->key == InputKeyDown;
    if(channel_key && event->type == InputTypeRepeat) return;
    BoarChannel channel = air->channel;
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeLong) {
            air->status = memory_save(air);
        } else if(air->sample_valid) {
            const bool saved = log_append(channel.frequency, air->rssi, false, channel.wide);
            if(saved && air->rf_has_parent && air->rf_parent == BoarAirLog) ++air->log_index;
            air->status = saved ? "Reading logged" : "SD write failed";
        } else {
            air->status = "Wait for RSSI";
        }
        return;
    }

    if(event->type == InputTypeLong) {
        if(event->key == InputKeyDown) {
            if(air->pulse_monitor) {
                pulse_monitor_stop(air);
                tune(air, channel);
            } else if(furi_hal_speaker_acquire(furi_ms_to_ticks(30))) {
                subghz_devices_idle(air->device);
                subghz_devices_set_async_mirror_pin(air->device, &gpio_speaker);
                subghz_devices_start_async_rx(air->device, pulse_capture, NULL);
                air->pulse_monitor = true;
            } else {
                air->status = "Speaker busy";
                return;
            }
            air->status = NULL;
            return;
        }
        if(event->key != InputKeyUp) return;
        channel.wide = !channel.wide;
    } else if(event->key == InputKeyUp || event->key == InputKeyDown) {
        const size_t step = event->key == InputKeyUp ? 1 : BoarScanChannels - 1;
        air->preset_index = (air->preset_index + step) % BoarScanChannels;
        channel.frequency = channels[air->preset_index];
    } else if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        channel.frequency = event->key == InputKeyLeft ? channel.frequency - TuningStepHz :
                                                         channel.frequency + TuningStepHz;
    } else {
        return;
    }

    if(frequency_valid(channel.frequency)) {
        tune(air, channel);
        air->status = NULL;
    } else {
        air->status = "Band limit";
    }
}

void boar_air_input(BoarAir* air, const InputEvent* event) {
    const InputKey key = event->key;
    if(event->type == InputTypeLong && key != InputKeyUp && key != InputKeyDown &&
       key != InputKeyOk) {
        return;
    }
    switch(air->view) {
    case BoarAirRf:
        rf_input(air, event);
        break;
    case BoarAirScan:
        if(!air->device) break;
        if(event->type == InputTypeLong) {
            if(key == InputKeyOk && air->last_hit.frequency) open_rf_channel(air, air->last_hit);
            break;
        }
        if(key == InputKeyOk) {
            air->scan_log = !air->scan_log;
            if(air->scan_log) memset(air->scan_high, 0, sizeof(air->scan_high));
            air->status = NULL;
        } else if(key == InputKeyLeft || key == InputKeyRight) {
            if(event->type == InputTypeShort) scan_move_source(air, key == InputKeyRight);
        } else if(key == InputKeyUp && air->scan_threshold < -35) {
            air->scan_threshold += 5;
        } else if(key == InputKeyDown && air->scan_threshold > -105) {
            air->scan_threshold -= 5;
        }
        break;
    case BoarAirMemory:
        if(event->type == InputTypeLong) {
            if(key == InputKeyOk) memory_remove(air);
        } else if(key == InputKeyUp || key == InputKeyDown) {
            const size_t step = key == InputKeyDown ? 1 : BoarMemorySlots - 1;
            air->memory_index = (air->memory_index + step) % BoarMemorySlots;
            air->status = NULL;
        } else if(key == InputKeyOk && air->memories[air->memory_index].frequency) {
            open_rf_channel(air, air->memories[air->memory_index]);
        }
        break;
    case BoarAirLog:
        if(event->type == InputTypeLong) break;
        if(key == InputKeyUp && air->log_line[0]) log_read(air, air->log_index + 1);
        if(key == InputKeyDown && air->log_index > 0) log_read(air, air->log_index - 1);
        if(key == InputKeyOk && air->log_line[0]) {
            const unsigned long hz = strtoul(air->log_line + 20, NULL, 10);
            if(hz <= UINT32_MAX && frequency_valid((uint32_t)hz) &&
               (air->log_line[37] == 'N' || air->log_line[37] == 'W')) {
                open_rf_channel(air, (BoarChannel){(uint32_t)hz, air->log_line[37] == 'W'});
            } else {
                air->status = "Invalid log channel";
            }
        }
        break;
    }
}

static void draw_rf(Canvas* canvas, const BoarAir* air) {
    char text[24];
    frequency_text(text, sizeof(text), air->channel.frequency);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 22, text);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, 125, 22, AlignRight, AlignBottom, air->channel.wide ? "650 kHz" : "270 kHz");
    if(air->sample_valid) {
        snprintf(text, sizeof(text), "%d dBm", air->rssi);
        canvas_draw_str(canvas, 3, 31, text);
        const int level = CLAMP(air->rssi + 110, 64, 0);
        canvas_draw_frame(canvas, 59, 24, 66, 8);
        if(level > 0) canvas_draw_box(canvas, 60, 25, level, 6);
    }
    canvas_draw_str(
        canvas,
        3,
        40,
        air->status ? air->status :
                      (air->pulse_monitor ? "Pulse audio ON" : "Hold Down Pulse audio"));
    canvas_draw_str(canvas, 3, 49, "OK Log  Hold OK Save");
}

static void draw_scan(Canvas* canvas, const BoarAir* air) {
    char text[32];
    snprintf(text, sizeof(text), "%d dBm gate", air->scan_threshold);
    canvas_draw_str(canvas, 3, 22, text);
    const char* source = "Default";
    if(air->scan_source == BoarScanFavorites) {
        source = "Favorites";
    } else if(air->scan_source >= BoarScanBand300) {
        source = bands[air->scan_source - BoarScanBand300].title;
    }
    canvas_draw_str_aligned(canvas, 125, 22, AlignRight, AlignBottom, source);
    if(air->last_hit.frequency) {
        frequency_text(text, sizeof(text), air->last_hit.frequency);
        canvas_draw_str(canvas, 3, 31, text);
        snprintf(text, sizeof(text), "%d dBm", air->hit_rssi);
        canvas_draw_str_aligned(canvas, 125, 31, AlignRight, AlignBottom, text);
    } else {
        frequency_text(text, sizeof(text), air->channel.frequency);
        canvas_draw_str(canvas, 3, 31, text);
    }
    snprintf(
        text,
        sizeof(text),
        "Hits %lu   %u/%u",
        (unsigned long)air->scan_hits,
        (unsigned)air->scan_index + 1,
        (unsigned)air->scan_count);
    canvas_draw_str(canvas, 3, 40, air->status ? air->status : text);
    canvas_draw_str(canvas, 3, 49, air->last_hit.frequency ? "Hold OK Tune" : "LR Mode");
    canvas_draw_str_aligned(
        canvas, 125, 49, AlignRight, AlignBottom, air->scan_log ? "OK Log ON" : "OK Log OFF");
}

static void draw_memory(Canvas* canvas, const BoarAir* air) {
    const BoarChannel channel = air->memories[air->memory_index];
    char text[24];
    snprintf(
        text, sizeof(text), "Favorite %u / %u", (unsigned)air->memory_index + 1, BoarMemorySlots);
    canvas_draw_str(canvas, 3, 22, text);
    if(channel.frequency) {
        frequency_text(text, sizeof(text), channel.frequency);
        canvas_draw_str(canvas, 3, 31, text);
        canvas_draw_str_aligned(
            canvas, 125, 31, AlignRight, AlignBottom, channel.wide ? "650 kHz" : "270 kHz");
        canvas_draw_str(canvas, 3, 49, "OK Open  Hold OK Delete");
    } else {
        canvas_draw_str(canvas, 3, 31, "Empty");
        canvas_draw_str(canvas, 3, 49, "Hold OK in BoarRF to save");
    }
    if(air->status) canvas_draw_str(canvas, 3, 40, air->status);
}

static void draw_log(Canvas* canvas, const BoarAir* air) {
    if(air->log_line[0]) {
        char text[28];
        snprintf(text, sizeof(text), "%.19s", air->log_line);
        canvas_draw_str(canvas, 3, 22, text);
        frequency_text(text, sizeof(text), strtoul(air->log_line + 20, NULL, 10));
        canvas_draw_str(canvas, 3, 31, text);
        snprintf(text, sizeof(text), "%ld dBm", strtol(air->log_line + 30, NULL, 10));
        canvas_draw_str_aligned(canvas, 125, 31, AlignRight, AlignBottom, text);
        snprintf(
            text,
            sizeof(text),
            "%s   %u kHz",
            air->log_line[35] == 'A' ? "Auto" : "Manual",
            air->log_line[37] == 'W' ? 650u : 270u);
        canvas_draw_str(canvas, 3, 40, text);
        canvas_draw_str(canvas, 3, 49, air->status ? air->status : "UD Browse  OK Open");
    } else {
        canvas_draw_str(canvas, 3, 34, air->status ? air->status : "No recorded events");
    }
}

void boar_air_draw(Canvas* canvas, const BoarAir* air) {
    static const char* const titles[] = {"BoarRF", "BoarScan", "BoarLog", "BoarMemory"};
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 10, titles[air->view]);
    canvas_draw_line(canvas, 0, 13, 127, 13);
    canvas_set_font(canvas, FontSecondary);
    if((air->view == BoarAirRf || air->view == BoarAirScan) && !air->device) {
        canvas_draw_str(canvas, 3, 34, "Radio unavailable");
        return;
    }
    switch(air->view) {
    case BoarAirRf:
        draw_rf(canvas, air);
        break;
    case BoarAirScan:
        draw_scan(canvas, air);
        break;
    case BoarAirLog:
        draw_log(canvas, air);
        break;
    case BoarAirMemory:
        draw_memory(canvas, air);
        break;
    }
}
