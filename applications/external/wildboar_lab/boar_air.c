#include "boar_air.h"

#include <furi.h>
#include <furi_hal.h>
#include <stdio.h>
#include <string.h>
#include <storage/storage.h>
#include <subghz/devices/cc1101_int/cc1101_int_interconnect.h>

#define BOAR_LOG_PATH      APP_DATA_PATH("airlog.v1.csv")
#define BOAR_SETTINGS_PATH APP_DATA_PATH("radio_settings.v1")
#define BOAR_GATE_PATH     APP_DATA_PATH("radio_gate.v1")

enum {
    ScanDwellMs = 120,
    RfSampleMs = 80,
    RfGateOpenDbm = -85,
    RfGateHysteresis = 5,
    RfGateMin = -110,
    RfGateMax = -35,
    TuningStepHz = 25000,
    DefaultFrequencyHz = 433920000,
    LogLineSize = 39
};

static const uint32_t channels[BoarScanChannels] = {
    315000000,
    390000000,
    418000000,
    DefaultFrequencyHz,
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

static void channel_encode(BoarChannel channel, uint8_t bytes[4]) {
    const uint32_t stored = channel.frequency | ((uint32_t)channel.wide << 31);
    for(size_t i = 0; i < 4; ++i)
        bytes[i] = (uint8_t)(stored >> (8 * i));
}

static BoarChannel channel_decode(const uint8_t bytes[4]) {
    const uint32_t stored = (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
                            ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
    return (BoarChannel){stored & UINT32_C(0x7fffffff), (stored >> 31) != 0};
}

static void gate_settings(BoarAir* air, bool save) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    uint8_t data[2] = {(uint8_t)(air->rf_gate_dbm - RfGateMin), air->rf_gate_open_mode};
    bool saved = false;
    if(save) {
        saved = storage_file_open(file, BOAR_GATE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                storage_file_write(file, data, sizeof(data)) == sizeof(data);
    } else if(
        storage_file_open(file, BOAR_GATE_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
        storage_file_size(file) == sizeof(data) &&
        storage_file_read(file, data, sizeof(data)) == sizeof(data) &&
        data[0] <= RfGateMax - RfGateMin && data[1] <= 1) {
        air->rf_gate_dbm = RfGateMin + data[0];
        air->rf_gate_open_mode = data[1];
    }
    if(storage_file_close(file) && saved) air->rf_gate_dirty = false;
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void settings_load(BoarAir* air) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    uint8_t bytes[8];
    if(storage_file_open(file, BOAR_SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_size(file) == sizeof(bytes) &&
           storage_file_read(file, bytes, sizeof(bytes)) == sizeof(bytes)) {
            const BoarChannel channel = channel_decode(bytes);
            if(frequency_valid(channel.frequency) && bytes[4] <= BoarAudioOok &&
               bytes[5] < BoarScanSourceCount && bytes[6] <= 70 && bytes[7] <= 1) {
                air->channel = channel;
                air->rf_audio_preference = bytes[4];
                air->scan_source = bytes[5];
                air->scan_threshold = (int)bytes[6] - 105;
                air->scan_sound = bytes[7] != 0;
                air->settings_writable = true;
            }
        }
    } else {
        air->settings_writable = storage_file_get_error(file) == FSE_NOT_EXIST;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    gate_settings(air, false);
    air->settings_loaded = true;
}

void boar_air_save_settings(BoarAir* air) {
    if(air->rf_gate_dirty) gate_settings(air, true);
    if(!air->settings_dirty || !air->settings_writable) return;

    uint8_t bytes[8];
    channel_encode(air->channel, bytes);
    bytes[4] = (uint8_t)air->rf_audio_preference;
    bytes[5] = (uint8_t)air->scan_source;
    bytes[6] = (uint8_t)(air->scan_threshold + 105);
    bytes[7] = air->scan_sound;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    bool saved = false;
    if(storage_file_open(file, BOAR_SETTINGS_PATH, FSAM_READ_WRITE, FSOM_OPEN_ALWAYS)) {
        const uint64_t size = storage_file_size(file);
        if(size <= sizeof(bytes)) {
            saved = storage_file_write(file, bytes, sizeof(bytes)) == sizeof(bytes);
        }
    }
    if(storage_file_close(file) && saved) air->settings_dirty = false;
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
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
        uint8_t bytes[4];
        if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
            air->memory_occupied[i] = true;
            if(storage_file_size(file) == sizeof(bytes) &&
               storage_file_read(file, bytes, sizeof(bytes)) == sizeof(bytes)) {
                const BoarChannel channel = channel_decode(bytes);
                if(frequency_valid(channel.frequency)) air->memories[i] = channel;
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
        if(!air->memory_occupied[i] && !air->memories[i].frequency && free_slot == BoarMemorySlots)
            free_slot = i;
    }
    if(free_slot == BoarMemorySlots) return "Memory full";

    char path[32];
    memory_path(path, sizeof(path), free_slot);
    uint8_t bytes[4];
    channel_encode(air->channel, bytes);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    const bool created = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW);
    const bool written = created &&
                         storage_file_write(file, bytes, sizeof(bytes)) == sizeof(bytes);
    if(created || storage_file_get_error(file) == FSE_EXIST) {
        air->memory_occupied[free_slot] = true;
    }
    const bool closed = storage_file_close(file);
    storage_file_free(file);
    if(created && !written) {
        // This slot was created by this save, so it is safe to discard a partial record.
        const FS_Error removed = storage_common_remove(storage, path);
        if(removed == FSE_OK || removed == FSE_NOT_EXIST) air->memory_occupied[free_slot] = false;
    }
    furi_record_close(RECORD_STORAGE);
    if(!written || !closed) return "SD write failed";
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
        air->memory_occupied[air->memory_index] = false;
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

static bool log_decode(const char* record, BoarLogEntry* entry) {
    if(record[4] != '-' || record[7] != '-' || record[10] != ' ' || record[13] != ':' ||
       record[16] != ':' || record[19] != ',' || record[29] != ',' || record[34] != ',' ||
       record[36] != ',' || record[38] != '\n') {
        return false;
    }
    for(size_t i = 0; i < 19; ++i) {
        if(i != 4 && i != 7 && i != 10 && i != 13 && i != 16 &&
           (record[i] < '0' || record[i] > '9'))
            return false;
    }
    if((record[30] != '-' && record[30] != '+') || (record[35] != 'M' && record[35] != 'A') ||
       (record[37] != 'N' && record[37] != 'W')) {
        return false;
    }

    uint32_t frequency = 0;
    for(size_t i = 20; i < 29; ++i) {
        if(record[i] < '0' || record[i] > '9') return false;
        frequency = frequency * 10 + (record[i] - '0');
    }
    if(!frequency_valid(frequency)) return false;

    int rssi = 0;
    for(size_t i = 31; i < 34; ++i) {
        if(record[i] < '0' || record[i] > '9') return false;
        rssi = rssi * 10 + (record[i] - '0');
    }
    memcpy(entry->timestamp, record, 19);
    entry->timestamp[19] = '\0';
    entry->channel = (BoarChannel){frequency, record[37] == 'W'};
    entry->rssi = record[30] == '-' ? -rssi : rssi;
    entry->automatic = record[35] == 'A';
    return true;
}

static void log_search(BoarAir* air, uint32_t index, bool newer) {
    const uint32_t previous_index = air->log_index;
    const bool previous_valid = air->log_valid;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    air->log_valid = false;
    air->log_count = 0;
    air->log_index = 0;
    air->status = "SD read failed";

    if(storage_file_open(file, BOAR_LOG_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const uint64_t count = storage_file_size(file) / LogLineSize;
        if(count && count <= UINT32_MAX / LogLineSize) {
            air->log_count = (uint32_t)count;
            air->log_index = index < air->log_count ? index : air->log_count - 1;
            char record[LogLineSize];
            for(;;) {
                const uint32_t offset = (air->log_count - 1 - air->log_index) * LogLineSize;
                if(!storage_file_seek(file, offset, true) ||
                   storage_file_read(file, record, sizeof(record)) != sizeof(record))
                    break;
                BoarLogEntry entry;
                const bool valid = log_decode(record, &entry);
                if(!air->log_frequency ||
                   (valid && entry.channel.frequency == air->log_frequency)) {
                    if(valid) air->log_entry = entry;
                    air->log_valid = valid;
                    air->status = valid ? NULL : "Invalid log entry";
                    break;
                }
                if(newer ? air->log_index == 0 : air->log_index + 1 == air->log_count) {
                    air->log_index = previous_index;
                    air->log_valid = previous_valid;
                    air->status = previous_valid ? NULL : "No matching readings";
                    break;
                }
                if(newer)
                    --air->log_index;
                else
                    ++air->log_index;
            }
        } else if(!count) {
            air->status = "No recorded events";
        }
    } else if(storage_file_get_error(file) == FSE_NOT_EXIST) {
        air->status = "No recorded events";
    }

    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}
static void log_read(BoarAir* air, uint32_t index) {
    log_search(air, index, false);
}

static void pulse_capture(bool level, uint32_t duration, void* context) {
    UNUSED(level);
    UNUSED(duration);
    UNUSED(context);
}

static void ook_stop(BoarAir* air) {
    if(!air->ook_active) return;
    subghz_devices_stop_async_rx(air->device);
    subghz_devices_set_async_mirror_pin(air->device, NULL);
    air->ook_active = false;
}

static void speaker_release(BoarAir* air) {
    if(!air->speaker_owned) return;
    ook_stop(air);
    furi_hal_speaker_release();
    air->speaker_owned = false;
    air->pitch_hz = 0;
    air->audio = BoarAudioOff;
}

static void rf_audio_update(BoarAir* air) {
    if(air->audio == BoarAudioRssi) {
        const unsigned pitch =
            air->rf_signal ? 500 + 60 * (unsigned)((CLAMP(air->rssi, -35, -110) + 110) / 5) : 0;
        if(pitch == air->pitch_hz) return;
        if(air->pitch_hz) furi_hal_speaker_stop();
        if(pitch) furi_hal_speaker_start((float)pitch, 0.55f);
        air->pitch_hz = pitch;
    } else if(air->audio == BoarAudioOok && air->rf_signal != air->ook_active) {
        if(air->rf_signal) {
            subghz_devices_idle(air->device);
            subghz_devices_set_async_mirror_pin(air->device, &gpio_speaker);
            subghz_devices_start_async_rx(air->device, pulse_capture, NULL);
            air->ook_active = true;
        } else {
            ook_stop(air);
            subghz_devices_set_rx(air->device);
        }
    }
}

static bool audio_set(BoarAir* air, BoarAudio mode) {
    const bool was_active = air->ook_active;
    speaker_release(air);
    if(was_active) subghz_devices_set_rx(air->device);
    if(mode == BoarAudioOff) return true;
    if(!furi_hal_speaker_acquire(furi_ms_to_ticks(30))) return false;
    air->speaker_owned = true;
    air->audio = mode;
    rf_audio_update(air);
    return true;
}

static void scan_beep(BoarAir* air) {
    if(!air->scan_sound || air->speaker_owned || !furi_hal_speaker_acquire(0)) return;
    air->speaker_owned = true;
    furi_hal_speaker_start(950.0f, 0.65f);
    air->beep_tick = furi_get_tick();
}

static void tune(BoarAir* air, BoarChannel channel) {
    air->rf_signal = false;
    rf_audio_update(air);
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
    subghz_devices_set_rx(air->device);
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
        if(!count) {
            source = BoarScanDefault;
            count = BoarScanChannels;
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
    air->channel.frequency = DefaultFrequencyHz;
    air->scan_threshold = -75;
    air->rf_gate_dbm = RfGateOpenDbm;
    air->scan_sound = true;
    air->rf_audio_preference = BoarAudioRssi;
}

static bool radio_acquire(BoarAir* air) {
    subghz_devices_init();
    air->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(air->device) return true;

    subghz_devices_deinit();
    air->status = "Radio unavailable";
    return false;
}

void boar_air_open(BoarAir* air, BoarAirView view) {
    if(!air->settings_loaded) settings_load(air);
    air->view = view;
    air->rf_gate_menu = false;
    air->rf_has_parent = false;
    air->status = NULL;
    if(view == BoarAirLog) {
        log_read(air, 0);
    } else if(!air->memories_loaded) {
        memory_read(air);
        air->memories_loaded = true;
    }
    if(view != BoarAirRf && view != BoarAirScan) return;

    if(!radio_acquire(air)) return;
    // The built-in radio has no begin callback. The SDK preset performs the hardware reset.
    if(view == BoarAirScan) {
        air->rf_before_scan = air->channel;
        air->scan_log = false;
        scan_set_source(air, air->scan_source);
    } else {
        tune(air, air->channel);
        if(!audio_set(air, air->rf_audio_preference)) air->status = "Speaker busy";
    }
}

void boar_air_stop(BoarAir* air) {
    if(!air->device) return;
    speaker_release(air);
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
    boar_air_stop(air);
    air->channel = channel;
    air->settings_dirty = true;
    boar_air_open(air, BoarAirRf);
    air->rf_has_parent = true;
    air->rf_parent = origin;
}

bool boar_air_back(BoarAir* air) {
    if(air->view == BoarAirRf && air->rf_gate_menu) {
        air->rf_gate_menu = false;
        return false;
    }
    boar_air_stop(air);
    if(air->view != BoarAirRf || !air->rf_has_parent) return true;

    const BoarAirView origin = air->rf_parent;
    air->rf_has_parent = false;
    air->view = origin;
    air->status = NULL;
    if(origin == BoarAirScan) {
        air->rf_before_scan = air->channel;
        if(radio_acquire(air)) tune(air, scan_channel(air, air->scan_index));
    }
    return false;
}

static uint32_t time_remaining(uint32_t start, uint32_t duration_ms) {
    const uint32_t interval = furi_ms_to_ticks(duration_ms);
    const uint32_t elapsed = furi_get_tick() - start;
    return elapsed >= interval ? 0 : interval - elapsed;
}

static uint32_t sample_wait(const BoarAir* air) {
    return time_remaining(air->sample_tick, air->view == BoarAirScan ? ScanDwellMs : RfSampleMs);
}

uint32_t boar_air_wait(const BoarAir* air) {
    if(!air->device) return FuriWaitForever;
    const uint32_t sample = sample_wait(air);
    if(air->view != BoarAirScan || !air->speaker_owned) return sample;
    const uint32_t beep = time_remaining(air->beep_tick, 65);
    return beep < sample ? beep : sample;
}

bool boar_air_poll(BoarAir* air) {
    if(!air->device) return false;
    const bool scanning = air->view == BoarAirScan;
    if(scanning && air->speaker_owned && !time_remaining(air->beep_tick, 65)) {
        speaker_release(air);
    }
    if(sample_wait(air)) return false;
    const int rssi = (int)subghz_devices_get_rssi(air->device);
    const bool reading_changed = !air->sample_valid || air->rssi != rssi;
    air->rssi = rssi;
    air->sample_valid = true;
    air->sample_tick = furi_get_tick();
    if(!scanning) {
        const bool gate_was_open = air->rf_signal;
        if(air->rf_gate_open_mode) {
            air->rf_signal = true;
        } else if(air->rf_signal) {
            if(rssi <= air->rf_gate_dbm - RfGateHysteresis) air->rf_signal = false;
        } else if(rssi >= air->rf_gate_dbm) {
            air->rf_signal = true;
        }
        rf_audio_update(air);
        return reading_changed || air->rf_signal != gate_was_open;
    }

    bool hit = false;
    uint8_t* high = &air->scan_high[air->scan_index / 8];
    const uint8_t mask = 1u << (air->scan_index % 8);
    if(air->rssi >= air->scan_threshold && !(*high & mask)) {
        hit = true;
        ++air->scan_hits;
        if(!air->last_hit.frequency) air->status = NULL;
        air->last_hit = air->channel;
        air->hit_rssi = air->rssi;
        *high |= mask;
        scan_beep(air);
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
    return hit || air->scan_count > 1;
}

static uint32_t adjacent_preset(uint32_t frequency, bool higher) {
    if(higher) {
        for(size_t i = 0; i < COUNT_OF(channels); ++i) {
            if(channels[i] > frequency) return channels[i];
        }
        return channels[0];
    }
    for(size_t i = COUNT_OF(channels); i > 0; --i) {
        if(channels[i - 1] < frequency) return channels[i - 1];
    }
    return channels[COUNT_OF(channels) - 1];
}

static void rf_input(BoarAir* air, const InputEvent* event) {
    if(!air->device) return;
    if(air->rf_gate_menu) {
        if(event->type != InputTypeShort && event->type != InputTypeRepeat) return;
        if(event->key == InputKeyLeft || event->key == InputKeyRight) {
            const int delta = event->key == InputKeyRight ? 5 : -5;
            air->rf_gate_dbm = CLAMP(air->rf_gate_dbm + delta, RfGateMax, RfGateMin);
            air->rf_gate_open_mode = false;
            air->rf_gate_dirty = true;
        } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
            air->rf_gate_open_mode = !air->rf_gate_open_mode;
            air->rf_gate_dirty = true;
        } else if(event->key == InputKeyUp && event->type == InputTypeShort) {
            BoarChannel channel = air->channel;
            channel.wide = !channel.wide;
            tune(air, channel);
            air->settings_dirty = true;
        }
        return;
    }
    const bool channel_key = event->key == InputKeyUp || event->key == InputKeyDown;
    if(channel_key && event->type == InputTypeRepeat) return;
    BoarChannel channel = air->channel;
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeLong) {
            air->status = memory_save(air);
        } else {
            const BoarAudio next = air->audio == BoarAudioRssi ? BoarAudioOok :
                                   air->audio == BoarAudioOok  ? BoarAudioOff :
                                                                 BoarAudioRssi;
            const bool changed = audio_set(air, next);
            if(changed) {
                air->rf_audio_preference = next;
                air->settings_dirty = true;
            }
            air->status = changed ? NULL : "Speaker busy";
        }
        return;
    }

    const bool tuning = event->key == InputKeyLeft || event->key == InputKeyRight;
    if(event->type == InputTypeLong && !tuning) {
        if(event->key == InputKeyDown) {
            if(air->sample_valid) {
                const bool saved = log_append(channel.frequency, air->rssi, false, channel.wide);
                if(saved && air->rf_has_parent && air->rf_parent == BoarAirLog) {
                    ++air->log_index;
                    ++air->log_count;
                }
                air->status = saved ? "Reading logged" : "SD write failed";
            } else {
                air->status = "Wait for RSSI";
            }
            return;
        }
        if(event->key != InputKeyUp) return;
        air->rf_gate_menu = true;
        return;
    } else if(event->key == InputKeyUp || event->key == InputKeyDown) {
        channel.frequency = adjacent_preset(channel.frequency, event->key == InputKeyUp);
    } else if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        channel.frequency = event->key == InputKeyLeft ? channel.frequency - TuningStepHz :
                                                         channel.frequency + TuningStepHz;
    } else {
        return;
    }

    if(frequency_valid(channel.frequency)) {
        tune(air, channel);
        air->settings_dirty = true;
        air->status = NULL;
    } else {
        air->status = "Band limit";
    }
}

void boar_air_input(BoarAir* air, const InputEvent* event) {
    const InputKey key = event->key;
    switch(air->view) {
    case BoarAirRf:
        rf_input(air, event);
        break;
    case BoarAirScan:
        if(!air->device) break;
        if(event->type == InputTypeLong) {
            if(key == InputKeyOk) {
                air->scan_log = !air->scan_log;
                air->status = NULL;
            } else if(key == InputKeyDown) {
                air->scan_sound = !air->scan_sound;
                air->settings_dirty = true;
                if(!air->scan_sound) speaker_release(air);
            }
            break;
        }
        if(key == InputKeyOk) {
            if(air->last_hit.frequency)
                open_rf_channel(air, air->last_hit);
            else
                air->status = "No hit to open";
        } else if(key == InputKeyLeft || key == InputKeyRight) {
            if(event->type == InputTypeShort) {
                scan_move_source(air, key == InputKeyRight);
                air->settings_dirty = true;
            }
        } else if(event->type != InputTypeShort) {
            break;
        } else if(key == InputKeyUp && air->scan_threshold < -35) {
            air->scan_threshold += 5;
            air->settings_dirty = true;
        } else if(key == InputKeyDown && air->scan_threshold > -105) {
            air->scan_threshold -= 5;
            air->settings_dirty = true;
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
        if(event->type == InputTypeLong) {
            if(key == InputKeyOk && (air->log_frequency || air->log_valid)) {
                air->log_frequency = air->log_frequency ? 0 : air->log_entry.channel.frequency;
            }
            break;
        }
        if(key == InputKeyUp && air->log_index + 1 < air->log_count) {
            log_read(air, air->log_index + 1);
        }
        if(key == InputKeyDown && air->log_index > 0) log_search(air, air->log_index - 1, true);
        if(key == InputKeyOk && air->log_valid) open_rf_channel(air, air->log_entry.channel);
        break;
    }
}

static void draw_rf(Canvas* canvas, const BoarAir* air) {
    char text[24];
    if(air->rf_gate_menu) {
        snprintf(text, sizeof(text), "Gate: %d dBm", air->rf_gate_dbm);
        canvas_draw_str(canvas, 3, 22, air->rf_gate_open_mode ? "Gate: always open" : text);
        canvas_draw_str(canvas, 3, 31, "LR Level    OK Gate on/off");
        canvas_draw_str(
            canvas, 3, 40, air->channel.wide ? "Up Bandwidth: 650 kHz" : "Up Bandwidth: 270 kHz");
        canvas_draw_str(canvas, 3, 49, "Back Return");
        return;
    }
    frequency_text(text, sizeof(text), air->channel.frequency);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 22, text);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, 125, 22, AlignRight, AlignBottom, air->channel.wide ? "650 kHz" : "270 kHz");
    canvas_draw_frame(canvas, 59, 24, 66, 8);
    if(air->sample_valid) {
        snprintf(text, sizeof(text), "%d dBm", air->rssi);
        canvas_draw_str(canvas, 3, 31, text);
        const int level = CLAMP(air->rssi + 110, 64, 0);
        if(level > 0) canvas_draw_box(canvas, 60, 25, level, 6);
    } else {
        canvas_draw_str(canvas, 3, 31, "Tuning...");
    }
    canvas_draw_str(
        canvas,
        3,
        40,
        air->status                 ? air->status :
        air->audio == BoarAudioRssi ? "Sound: RSSI tone" :
        air->audio == BoarAudioOok  ? "Sound: OOK pulses" :
                                      "Sound: off");
    if(!air->status && air->audio != BoarAudioOff) {
        canvas_draw_str_aligned(
            canvas, 125, 40, AlignRight, AlignBottom, air->rf_signal ? "Open" : "Gated");
    }
    canvas_draw_str(canvas, 3, 49, "OK Sound  Hold OK Save");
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
    const bool has_hit = air->last_hit.frequency != 0;
    frequency_text(text, sizeof(text), has_hit ? air->last_hit.frequency : air->channel.frequency);
    canvas_draw_str(canvas, 3, 31, text);
    if(has_hit) {
        snprintf(text, sizeof(text), "%d dBm", air->hit_rssi);
    } else {
        snprintf(
            text, sizeof(text), "%u/%u", (unsigned)air->scan_index + 1, (unsigned)air->scan_count);
    }
    canvas_draw_str_aligned(canvas, 125, 31, AlignRight, AlignBottom, text);

    if(air->status) {
        canvas_draw_str(canvas, 3, 40, air->status);
    } else {
        snprintf(text, sizeof(text), "Hits %lu", (unsigned long)air->scan_hits);
        canvas_draw_str(canvas, 3, 40, text);
        if(air->scan_count) {
            const unsigned progress = 40 * (air->scan_index + 1) / air->scan_count;
            canvas_draw_frame(canvas, 83, 35, 42, 6);
            if(progress) canvas_draw_box(canvas, 84, 36, progress, 4);
        }
    }
    canvas_draw_str(canvas, 3, 49, air->last_hit.frequency ? "OK Radio" : "LR Mode");
    const char* settings = air->scan_log ? (air->scan_sound ? "Log+ Beep+" : "Log+ Beep-") :
                                           (air->scan_sound ? "Log- Beep+" : "Log- Beep-");
    canvas_draw_str_aligned(canvas, 125, 49, AlignRight, AlignBottom, settings);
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
    } else if(air->memory_occupied[air->memory_index]) {
        canvas_draw_str(canvas, 3, 31, "Unreadable favorite");
    } else {
        canvas_draw_str(canvas, 3, 31, "Empty");
        canvas_draw_str(canvas, 3, 49, "Hold OK in BoarRF to save");
    }
    if(air->status) canvas_draw_str(canvas, 3, 40, air->status);
}

static void draw_log(Canvas* canvas, const BoarAir* air) {
    if(!air->log_valid) {
        canvas_draw_str(canvas, 3, 32, air->status ? air->status : "No recorded events");
        if(air->log_count) canvas_draw_str(canvas, 3, 49, "Up / Down: browse");
        return;
    }

    const BoarLogEntry* entry = &air->log_entry;
    char text[28];
    canvas_draw_str(canvas, 3, 22, entry->timestamp);
    frequency_text(text, sizeof(text), entry->channel.frequency);
    canvas_draw_str(canvas, 3, 31, text);
    snprintf(text, sizeof(text), "%d dBm", entry->rssi);
    canvas_draw_str_aligned(canvas, 125, 31, AlignRight, AlignBottom, text);
    snprintf(
        text,
        sizeof(text),
        "%s   %u kHz",
        air->log_frequency ? "Exact" :
        entry->automatic   ? "Auto" :
                             "Manual",
        entry->channel.wide ? 650u : 270u);
    canvas_draw_str(canvas, 3, 40, text);
    snprintf(
        text,
        sizeof(text),
        "%lu/%lu",
        (unsigned long)air->log_index + 1,
        (unsigned long)air->log_count);
    if(canvas_string_width(canvas, text) < 61) {
        canvas_draw_str_aligned(canvas, 125, 40, AlignRight, AlignBottom, text);
    }
    canvas_draw_str(
        canvas, 3, 49, air->log_frequency ? "Filtered  Hold OK Clear" : "UD Browse  OK Open");
}

void boar_air_draw(Canvas* canvas, const BoarAir* air) {
    static const char* const titles[] = {"BoarRF", "BoarScan", "BoarLog", "BoarMemory"};
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 10, titles[air->view]);
    canvas_draw_line(canvas, 0, 13, 127, 13);
    canvas_set_font(canvas, FontSecondary);
    if(air->view == BoarAirLog) {
        canvas_draw_str_aligned(
            canvas,
            125,
            10,
            AlignRight,
            AlignBottom,
            air->log_frequency ? "Exact frequency" : "Hold OK Filter");
    } else if(air->view == BoarAirRf && !air->rf_gate_menu && air->device) {
        canvas_draw_str_aligned(canvas, 125, 10, AlignRight, AlignBottom, "Hold Up: Gate");
    }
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
