#include "boar_fm.h"

#include <furi_hal.h>
#include <stdio.h>

enum {
    FmAddress = 0x11 << 1,
    FmChipId = 0x5804,
    FmPower = 0x02,
    FmChannel = 0x03,
    FmConfig = 0x04,
    FmVolume = 0x05,
    FmSignal = 0x0B,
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
    const bool ok = furi_hal_i2c_tx(
        &furi_hal_i2c_handle_external, FmAddress, data, sizeof(data), FmTimeoutMs);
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

static void fm_connect(BoarFm* fm) {
    uint16_t chip;
    if(!fm_read(0, &chip) || chip != FmChipId) return;
    if(!fm_write(FmPower, FmReset)) return;
    furi_delay_ms(10);
    if(!fm_write(FmPower, FmEnable)) return;
    furi_delay_ms(110);
    fm->channel = fm->channel ? fm->channel : 101;
    fm->volume = 4;
    uint16_t config;
    fm->connected = fm_read(FmConfig, &config) &&
                    fm_write(FmConfig, config | FmDeemphasis50us) &&
                    fm_set_volume(fm->volume) && fm_tune(fm) &&
                    fm_write(FmPower, FmAudioEnable | FmEnable);
    if(!fm->connected) fm_write(FmPower, 0);
}

void boar_fm_stop(BoarFm* fm) {
    if(fm->connected) fm_write(FmPower, 0);
    fm->connected = false;
    fm->station = false;
    fm->level = 0;
}

void boar_fm_input(BoarFm* fm, const InputEvent* event) {
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return;
    if(!fm->connected) {
        if(event->key == InputKeyOk && event->type == InputTypeShort) fm_connect(fm);
        return;
    }
    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        if(event->key == InputKeyLeft) {
            fm->channel = fm->channel == FmMinChannel ? FmMaxChannel : fm->channel - 1;
        } else {
            fm->channel = fm->channel == FmMaxChannel ? FmMinChannel : fm->channel + 1;
        }
        if(!fm_tune(fm)) boar_fm_stop(fm);
    } else if(event->key == InputKeyUp || event->key == InputKeyDown) {
        if(event->key == InputKeyUp && fm->volume < 15) ++fm->volume;
        if(event->key == InputKeyDown && fm->volume > 0) --fm->volume;
        if(!fm_set_volume(fm->volume)) boar_fm_stop(fm);
    } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
        boar_fm_stop(fm);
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
    const uint8_t level = status >> 9;
    const bool station = (status & 0x0180) == 0x0180;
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
    const unsigned frequency = 870 + fm->channel;
    snprintf(text, sizeof(text), "%u.%u MHz", frequency / 10, frequency % 10);
    canvas_draw_str(canvas, 3, 27, text);
    canvas_set_font(canvas, FontSecondary);
    snprintf(text, sizeof(text), "%s  %u/127", fm->station ? "Station" : "Searching", fm->level);
    canvas_draw_str(canvas, 3, 39, text);
    snprintf(text, sizeof(text), "Vol %u/15", fm->volume);
    canvas_draw_str_aligned(canvas, 125, 39, AlignRight, AlignBottom, text);
    canvas_draw_str(canvas, 3, 50, "LR Tune   UD Vol   OK Stop");
    canvas_draw_str(canvas, 3, 61, "Sound: module audio out");
}
