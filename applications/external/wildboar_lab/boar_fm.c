#include "boar_fm.h"

#include <furi_hal.h>
#include <stdio.h>
#include <storage/storage.h>

#define FM_SETTINGS APP_DATA_PATH("fm_settings.v1")

enum {
    FmAddress = 0x11 << 1,
    FmChipId = 0x5804,
    FmPower = 0x02,
    FmChannel = 0x03,
    FmConfig = 0x04,
    FmVolume = 0x05,
    FmReadChannel = 0x0A,
    FmSignal = 0x0B,
    FmStationReady = 0x0180,
    FmChannelMask = 0x03ff,
    FmEnable = 0x0001,
    FmReset = 0x0002,
    FmAudioEnable = 0xC000,
    FmTune = 0x0010,
    FmDeemphasis50us = 0x0800,
    FmMinChannel = 5, // 87.5 MHz, relative to the 87.0 MHz band base.
    FmMaxChannel = 210,
    FmRefreshMs = 250,
    FmTimeoutMs = 20,
};

static bool fm_read(uint8_t reg, uint16_t* result) {
    uint8_t data[2];
    furi_hal_i2c_acquire(&furi_hal_i2c_handle_external);
    const bool ok = furi_hal_i2c_trx(
        &furi_hal_i2c_handle_external, FmAddress, &reg, 1, data, sizeof(data), FmTimeoutMs);
    furi_hal_i2c_release(&furi_hal_i2c_handle_external);
    if(ok) *result = ((uint16_t)data[0] << 8) | data[1];
    return ok;
}

static bool fm_write(uint8_t reg, uint16_t value) {
    const uint8_t data[] = {reg, value >> 8, value & 0xff};
    furi_hal_i2c_acquire(&furi_hal_i2c_handle_external);
    const bool ok =
        furi_hal_i2c_tx(&furi_hal_i2c_handle_external, FmAddress, data, sizeof(data), FmTimeoutMs);
    furi_hal_i2c_release(&furi_hal_i2c_handle_external);
    return ok;
}

static bool fm_set_volume(uint8_t volume) {
    uint16_t reg;
    return fm_read(FmVolume, &reg) && fm_write(FmVolume, (reg & 0xfff0) | volume);
}

static bool fm_tune(BoarFm* fm) {
    fm->station = false;
    fm->level = 0;
    fm->sampled_at = furi_get_tick();
    return fm_write(FmChannel, (fm->channel << 6) | FmTune);
}

static bool fm_channel_valid(unsigned channel) {
    return channel >= FmMinChannel && channel <= FmMaxChannel;
}

static void fm_settings(BoarFm* fm, bool save) {
    if(save ? !fm->dirty : fm->loaded) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    uint8_t data[6] = {(uint8_t)fm->channel, fm->volume};
    bool saved = false;
    if(save) {
        for(size_t i = 0; i < COUNT_OF(fm->presets); ++i)
            data[i + 2] = fm->presets[i];
        saved = storage_file_open(file, FM_SETTINGS, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                storage_file_write(file, data, sizeof(data)) == sizeof(data);
    } else {
        fm->loaded = true;
        if(storage_file_open(file, FM_SETTINGS, FSAM_READ, FSOM_OPEN_EXISTING) &&
           storage_file_size(file) == sizeof(data) &&
           storage_file_read(file, data, sizeof(data)) == sizeof(data)) {
            if(fm_channel_valid(data[0])) fm->channel = data[0];
            if(data[1] <= 15) fm->volume = data[1];
            for(size_t i = 0; i < COUNT_OF(fm->presets); ++i) {
                if(fm_channel_valid(data[i + 2])) fm->presets[i] = data[i + 2];
            }
        }
    }
    if(storage_file_close(file) && saved) fm->dirty = false;
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static uint16_t fm_step(uint16_t channel, bool up) {
    if(up) return channel == FmMaxChannel ? FmMinChannel : channel + 1;
    return channel == FmMinChannel ? FmMaxChannel : channel - 1;
}

static void fm_connect(BoarFm* fm) {
    uint16_t chip;
    if(!fm_read(0, &chip) || chip != FmChipId) return;
    if(!fm_write(FmPower, FmReset)) return;
    furi_delay_ms(10);
    if(!fm_write(FmPower, FmEnable)) return;
    furi_delay_ms(110);
    if(!fm->loaded) {
        fm->channel = 101;
        fm->volume = 4;
        fm_settings(fm, false);
    }
    fm->notice = NULL;
    uint16_t config;
    fm->connected = fm_read(FmConfig, &config) && fm_write(FmConfig, config | FmDeemphasis50us) &&
                    fm_set_volume(fm->volume) && fm_tune(fm) &&
                    fm_write(FmPower, FmAudioEnable | FmEnable);
    if(!fm->connected) fm_write(FmPower, 0);
}

void boar_fm_stop(BoarFm* fm) {
    if(fm->connected) fm_write(FmPower, 0);
    if(fm->seek) fm->channel = fm->seek_start;
    fm->seek = 0;
    fm->presets_open = false;
    fm_settings(fm, true);
    fm->connected = false;
    fm->station = false;
    fm->level = 0;
}

void boar_fm_input(BoarFm* fm, const InputEvent* event) {
    const bool short_press = event->type == InputTypeShort;
    const bool long_press = event->type == InputTypeLong;
    const InputKey key = event->key;
    if(!short_press && !long_press && event->type != InputTypeRepeat) return;
    if(!fm->connected) {
        if(key == InputKeyOk && short_press) fm_connect(fm);
        return;
    }
    if(fm->seek) {
        if(key == InputKeyOk && short_press) {
            fm->channel = fm->seek_start;
            fm->seek = 0;
            if(!fm_tune(fm) || !fm_write(FmPower, FmAudioEnable | FmEnable)) boar_fm_stop(fm);
        }
        return;
    }
    fm->notice = NULL;
    if(fm->presets_open) {
        if(key == InputKeyLeft || key == InputKeyRight) {
            fm->slot = (fm->slot + (key == InputKeyRight ? 1 : 3)) % COUNT_OF(fm->presets);
        } else if(key == InputKeyOk && long_press) {
            fm->presets[fm->slot] = fm->channel;
            fm->dirty = true;
            fm_settings(fm, true);
            fm->notice = fm->dirty ? "SD write failed" : "Station saved";
        } else if(key == InputKeyOk && short_press) {
            if(fm->presets[fm->slot]) {
                fm->channel = fm->presets[fm->slot];
                fm->dirty = true;
                if(!fm_tune(fm)) boar_fm_stop(fm);
            } else {
                fm->notice = "Empty preset";
                return;
            }
            fm->presets_open = false;
        } else if(key == InputKeyDown && short_press) {
            fm->presets_open = false;
        }
    } else if(key == InputKeyLeft || key == InputKeyRight) {
        if(long_press) {
            fm->seek_start = fm->channel;
            fm->seek = key == InputKeyRight ? 1 : -1;
            if(!fm_write(FmPower, FmEnable)) {
                boar_fm_stop(fm);
                return;
            }
        } else {
            fm->dirty = true;
        }
        fm->channel = fm_step(fm->channel, key == InputKeyRight);
        if(!fm_tune(fm)) boar_fm_stop(fm);
    } else if(!long_press && (key == InputKeyUp || key == InputKeyDown)) {
        if(key == InputKeyUp && fm->volume < 15) ++fm->volume;
        if(key == InputKeyDown && fm->volume > 0) --fm->volume;
        fm->dirty = true;
        if(!fm_set_volume(fm->volume)) boar_fm_stop(fm);
    } else if(key == InputKeyOk && short_press) {
        fm->presets_open = true;
    }
}

uint32_t boar_fm_wait(const BoarFm* fm) {
    if(!fm->connected) return FuriWaitForever;
    const uint32_t interval = furi_ms_to_ticks(FmRefreshMs);
    const uint32_t elapsed = furi_get_tick() - fm->sampled_at;
    return elapsed >= interval ? 0 : interval - elapsed;
}

bool boar_fm_poll(BoarFm* fm) {
    if(boar_fm_wait(fm)) return false;
    fm->sampled_at = furi_get_tick();
    uint16_t status;
    if(!fm_read(FmSignal, &status)) {
        boar_fm_stop(fm);
        return true;
    }
    if(fm->seek) {
        // Confirm READCHAN before using station flags from the previous tune.
        uint16_t read_channel;
        if(!fm_read(FmReadChannel, &read_channel)) {
            boar_fm_stop(fm);
            return true;
        }
        if((read_channel & FmChannelMask) == fm->channel &&
           (status & FmStationReady) == FmStationReady) {
            fm->seek = 0;
            fm->dirty = true;
            if(!fm_write(FmPower, FmAudioEnable | FmEnable)) {
                boar_fm_stop(fm);
                return true;
            }
        } else {
            fm->channel = fm_step(fm->channel, fm->seek > 0);
            if(fm->channel == fm->seek_start) {
                fm->seek = 0;
                fm->notice = "No station found";
            }
            if(!fm_tune(fm) || (!fm->seek && !fm_write(FmPower, FmAudioEnable | FmEnable))) {
                boar_fm_stop(fm);
            }
            return true;
        }
    }
    const uint8_t level = status >> 9;
    const bool station = (status & FmStationReady) == FmStationReady;
    const bool changed = level != fm->level || station != fm->station;
    fm->level = level;
    fm->station = station;
    return changed;
}

void boar_fm_draw(Canvas* canvas, const BoarFm* fm) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 10, "External FM");
    canvas_draw_line(canvas, 0, 13, 127, 13);
    if(!fm->connected) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 3, 23, "Connect RDA5807M");
        canvas_draw_str(canvas, 3, 35, "Wiring: see project docs");
        canvas_draw_str(canvas, 3, 48, "OK Detect    Back Return");
        return;
    }
    char text[28];
    if(fm->presets_open) {
        const unsigned preset = fm->presets[fm->slot];
        if(preset) {
            snprintf(
                text,
                sizeof(text),
                "%u: %u.%u MHz",
                fm->slot + 1,
                (870 + preset) / 10,
                preset % 10);
        } else {
            snprintf(text, sizeof(text), "%u: Empty", fm->slot + 1);
        }
        canvas_draw_str(canvas, 3, 27, text);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 3, 39, fm->notice ? fm->notice : "LR Slot   OK Tune");
        canvas_draw_str(canvas, 3, 51, "Hold OK Save   Down Exit");
        return;
    }
    const unsigned frequency = 870 + fm->channel;
    snprintf(text, sizeof(text), "%u.%u MHz", frequency / 10, frequency % 10);
    canvas_draw_str(canvas, 3, 27, text);
    canvas_set_font(canvas, FontSecondary);
    snprintf(
        text,
        sizeof(text),
        "%s  %u/127",
        fm->seek    ? "Seeking" :
        fm->station ? "Station" :
                      "No station",
        fm->level);
    canvas_draw_str(canvas, 3, 39, text);
    snprintf(text, sizeof(text), "Vol %u/15", fm->volume);
    canvas_draw_str_aligned(canvas, 125, 39, AlignRight, AlignBottom, text);
    canvas_draw_str(
        canvas,
        3,
        50,
        fm->notice ? fm->notice :
        fm->seek   ? "OK Cancel seek" :
                     "LR Tune UD Vol OK Preset");
    canvas_draw_str(canvas, 3, 61, "Hold LR Seek    Back Stop");
}
