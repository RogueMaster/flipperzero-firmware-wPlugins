#include "radio.h"
#include "audio.h"
#include "channels.h"

#include <furi.h>
#include <furi_hal.h>
#include <storage/storage.h>

#include <lib/drivers/cc1101_regs.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/protocols/raw.h>
#include <lib/subghz/subghz_file_encoder_worker.h>
#include <lib/subghz/subghz_worker.h>

#define TAG "WalkieScout"

#define RECORDING_NAME "walkie_scout"
#define RECORDING_PATH SUBGHZ_RAW_FOLDER "/" RECORDING_NAME SUBGHZ_APP_FILENAME_EXTENSION

/* Earlier recordings are moved here, so that a new one does not erase them. */
#define OLDER_FOLDER SUBGHZ_RAW_FOLDER "/" RECORDING_NAME
#define OLDER_NAME   "recording"

#define BUSY_RSSI_DBM (-85.0f)
#define LEAD_IN_US    400000

/* Automatic tuning: steps in Hz, and how long to listen before each step. */
#define FOLLOW_STEP_MAX 1600
#define FOLLOW_STEP_MIN 400
#define LOG_TICKS       60 /* radio_follow() calls between status lines, 3 s */
#define FOLLOW_LIMIT    8000
#define FOLLOW_SAMPLES  19200 /* 0.3 s */
#define FOLLOW_STUCK    10 /* this many one-sided results in a row undo a lock */

typedef enum {
    RadioStateIdle,
    RadioStateReceive,
    RadioStateSend,
} RadioState;

struct Radio {
    const SubGhzDevice* device;
    SubGhzWorker* worker;
    SubGhzProtocolDecoderRAW* recorder;
    SubGhzFileEncoderWorker* player;
    Audio* audio;
    Storage* storage;

    RadioState state;
    uint32_t hz;
    RadioFilter filter;
    bool clear;
    bool has_speaker;
    bool audio_on;
    bool recording;

    int32_t offset_hz;
    int32_t good_offset_hz; /* the last one that centred a signal */
    int log_ticks;
    bool follow_fresh;
    bool follow_paused;
    bool follow_locked;
    int follow_stuck;
    int32_t follow_step;
    int32_t follow_low; /* the sender is above this offset */
    int32_t follow_high_end; /* and below this one */
    uint32_t follow_high;
    uint32_t follow_total;

    volatile bool lead_in_sent;
};

/* The firmware's FM238 preset, for receiving only, with these changes:
 * - MDMCFG4: receive filter narrowed from 270 kHz to 58 kHz, so that channels
 *   100 kHz apart stay separate and less noise gets in.
 * - FOCCFG: the chip's own frequency tracking is off. It is made for data and
 *   chases the voice; radio_follow() does the job slowly instead.
 * The two differ in data rate, which also sets how much treble gets through. */
#define PRESET_58KHZ(mdmcfg4)    \
    {                            \
        CC1101_IOCFG0,           \
        0x0D,                    \
        CC1101_FSCTRL1,          \
        0x06,                    \
        CC1101_PKTCTRL0,         \
        0x32,                    \
        CC1101_PKTCTRL1,         \
        0x04,                    \
        CC1101_MDMCFG0,          \
        0x00,                    \
        CC1101_MDMCFG1,          \
        0x02,                    \
        CC1101_MDMCFG2,          \
        0x04,                    \
        CC1101_MDMCFG3,          \
        0x83,                    \
        CC1101_MDMCFG4,          \
        (mdmcfg4),               \
        CC1101_DEVIATN,          \
        0x04,                    \
        CC1101_MCSM0,            \
        0x18,                    \
        CC1101_FOCCFG,           \
        0x14,                    \
        CC1101_AGCCTRL0,         \
        0x91,                    \
        CC1101_AGCCTRL1,         \
        0x00,                    \
        CC1101_AGCCTRL2,         \
        0x07,                    \
        CC1101_WORCTRL,          \
        0xFB,                    \
        CC1101_FREND0,           \
        0x10,                    \
        CC1101_FREND1,           \
        0x56,                    \
        0,                       \
        0,                       \
        /* power table: */ 0xC0, \
        0x00,                    \
        0x00,                    \
        0x00,                    \
        0x00,                    \
        0x00,                    \
        0x00,                    \
        0x00,                    \
    }
static uint8_t preset_voice[] = PRESET_58KHZ(0xF8); /* 9.6 kBaud */
static uint8_t preset_narrow[] = PRESET_58KHZ(0xF7); /* 4.8 kBaud */

/* Forget what is known about where the sender is. */
static void follow_restart(Radio* radio, int32_t step) {
    radio->follow_low = INT32_MIN;
    radio->follow_high_end = INT32_MAX;
    radio->follow_step = step;
    radio->follow_stuck = 0;
}

Radio* radio_alloc(void) {
    Radio* radio = malloc(sizeof(Radio));
    radio->storage = furi_record_open(RECORD_STORAGE);

    subghz_devices_init();
    radio->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    furi_check(radio->device);

    radio->recorder = subghz_protocol_decoder_raw_alloc(NULL);
    radio->worker = subghz_worker_alloc();
    subghz_worker_set_pair_callback(
        radio->worker, (SubGhzWorkerPairCallback)subghz_protocol_decoder_raw_feed);
    subghz_worker_set_context(radio->worker, radio->recorder);
    radio->audio = audio_alloc(subghz_worker_rx_callback, radio->worker);
    follow_restart(radio, FOLLOW_STEP_MAX);

    furi_hal_power_suppress_charge_enter();
    return radio;
}

void radio_free(Radio* radio) {
    radio_stop(radio);
    subghz_devices_sleep(radio->device);
    audio_free(radio->audio);
    subghz_worker_free(radio->worker);
    subghz_protocol_decoder_raw_free(radio->recorder);
    subghz_devices_deinit();
    furi_record_close(RECORD_STORAGE);
    furi_hal_power_suppress_charge_exit();
    free(radio);
}

bool radio_can_receive(Radio* radio, uint32_t hz) {
    return subghz_devices_is_frequency_valid(radio->device, hz);
}

static int32_t receive_offset(const Radio* radio) {
    return radio->filter == RadioFilterWide ? 0 : radio->offset_hz;
}

static void speaker_take(Radio* radio) {
    radio->has_speaker = furi_hal_speaker_acquire(30);
    /* Set before starting, so that the firmware prepares the buzzer pin. */
    subghz_devices_set_async_mirror_pin(radio->device, radio->has_speaker ? &gpio_speaker : NULL);
}

static void speaker_give(Radio* radio) {
    subghz_devices_set_async_mirror_pin(radio->device, NULL);
    if(radio->has_speaker) furi_hal_speaker_release();
    radio->has_speaker = false;
}

void radio_sound(Radio* radio, bool on) {
    if(!radio->has_speaker || radio->state != RadioStateReceive) return;
    if(radio->audio_on) {
        audio_mute(radio->audio, !on);
        return;
    }
    subghz_devices_set_async_mirror_pin(radio->device, on ? &gpio_speaker : NULL);
    if(!on) furi_hal_gpio_write(&gpio_speaker, false);
}

static void log_status(Radio* radio) {
    radio->log_ticks = 0;
    FURI_LOG_I(
        TAG,
        "%lu Hz: filter %d, %s sound, offset %ld Hz, %d dBm",
        radio->hz,
        radio->filter,
        radio->audio_on ? "clear" : "raw",
        receive_offset(radio),
        (int)radio_rssi(radio));
}

/* Stands in for the worker's callback while audio.c feeds the worker. */
static void ignore_pulse(bool level, uint32_t duration, void* context) {
    UNUSED(level);
    UNUSED(duration);
    UNUSED(context);
}

static void receive_start(Radio* radio) {
    furi_check(radio->state == RadioStateIdle);
    subghz_devices_reset(radio->device);
    subghz_devices_idle(radio->device);
    if(radio->filter == RadioFilterWide) {
        subghz_devices_load_preset(radio->device, FuriHalSubGhzPreset2FSKDev238Async, NULL);
    } else {
        subghz_devices_load_preset(
            radio->device,
            FuriHalSubGhzPresetCustom,
            radio->filter == RadioFilterVoice ? preset_voice : preset_narrow);
    }
    subghz_devices_set_frequency(radio->device, radio->hz + receive_offset(radio));
    subghz_devices_flush_rx(radio->device);

    speaker_take(radio);
    /* Without the speaker's timer there is no filtering, only raw recording. */
    radio->audio_on = radio->clear && radio->has_speaker;
    subghz_worker_start(radio->worker);
    if(radio->audio_on) {
        subghz_devices_set_async_mirror_pin(radio->device, NULL);
        subghz_devices_start_async_rx(radio->device, ignore_pulse, NULL);
        audio_start(radio->audio);
    } else {
        subghz_devices_start_async_rx(radio->device, subghz_worker_rx_callback, radio->worker);
    }
    radio->follow_high = 0;
    radio->follow_total = 0;
    radio->follow_fresh = true;
    radio->follow_paused = false;
    radio->state = RadioStateReceive;
    radio_sound(radio, false);
}

static void receive_stop(Radio* radio) {
    if(radio->audio_on) audio_stop(radio->audio);
    subghz_worker_stop(radio->worker);
    /* Reconnect the pin, so that the firmware also puts it back to rest. */
    if(radio->has_speaker && !radio->audio_on)
        subghz_devices_set_async_mirror_pin(radio->device, &gpio_speaker);
    radio->audio_on = false;
    subghz_devices_stop_async_rx(radio->device);
    subghz_devices_idle(radio->device);
    speaker_give(radio);
    radio->state = RadioStateIdle;
}

static void send_stop(Radio* radio) {
    subghz_devices_stop_async_tx(radio->device);
    subghz_devices_idle(radio->device);
    speaker_give(radio);
    if(radio->player) {
        subghz_file_encoder_worker_stop(radio->player);
        subghz_file_encoder_worker_free(radio->player);
        radio->player = NULL;
    }
    radio->state = RadioStateIdle;
}

void radio_stop(Radio* radio) {
    if(radio->state == RadioStateReceive) {
        receive_stop(radio);
    } else if(radio->state == RadioStateSend) {
        send_stop(radio);
    }
    if(radio->recording) {
        subghz_protocol_raw_save_to_file_stop(radio->recorder);
        radio->recording = false;
    }
}

void radio_receive(Radio* radio, uint32_t hz, RadioFilter filter, bool clear) {
    if(!radio_can_receive(radio, hz)) return;
    if(radio->state == RadioStateReceive && radio->hz == hz && radio->filter == filter &&
       radio->clear == clear)
        return;
    radio_stop(radio);
    if(radio->hz != hz) audio_forget_tone(radio->audio);
    radio->hz = hz;
    radio->filter = filter;
    radio->clear = clear;
    radio->offset_hz = radio->good_offset_hz;
    receive_start(radio);
}

float radio_rssi(Radio* radio) {
    if(radio->state != RadioStateReceive) return -127.0f;
    return subghz_devices_get_rssi(radio->device);
}

int32_t radio_get_offset(Radio* radio) {
    return radio->good_offset_hz;
}

void radio_set_offset(Radio* radio, int32_t offset_hz) {
    radio->good_offset_hz = CLAMP(offset_hz, FOLLOW_LIMIT, -FOLLOW_LIMIT);
    radio->offset_hz = radio->good_offset_hz;
    /* An offset found earlier only needs small corrections. */
    radio->follow_locked = offset_hz != 0;
    follow_restart(radio, offset_hz ? FOLLOW_STEP_MIN : FOLLOW_STEP_MAX);
}

void radio_follow(Radio* radio, bool signal) {
    if(radio->state != RadioStateReceive) return;
    if(++radio->log_ticks >= LOG_TICKS) log_status(radio);
    if(!radio->audio_on) return;
    uint32_t high, total;
    audio_take_balance(radio->audio, &high, &total);
    audio_follow_tone(radio->audio, signal);
    if(!signal) {
        radio->follow_high = 0;
        radio->follow_total = 0;
        radio->follow_fresh = true;
        radio->follow_paused = false;
        return;
    }
    radio->follow_high += high;
    radio->follow_total += total;
    if(radio->follow_total < FOLLOW_SAMPLES) return;
    const int percent = radio->follow_high * 100 / radio->follow_total;
    radio->follow_high = 0;
    radio->follow_total = 0;
    FURI_LOG_I(
        TAG,
        "%lu Hz: balance %d%%, offset %ld Hz, %d dBm",
        radio->hz,
        percent,
        radio->offset_hz,
        (int)radio_rssi(radio));
    if(radio->filter == RadioFilterWide) return; /* the chip tracks by itself */
    if(radio->follow_fresh) {
        radio->follow_fresh = false; /* the start of a transmission is messy */
        return;
    }

    /* The chip tunes in 397 Hz steps, so the sender is usually between two of
     * them and a silent carrier reads fully high or low on either side. That is
     * fine for speech. Changing sides clicks, so once locked stay there, unless
     * not even speech gets near the middle any more. */
    if(radio->follow_locked) {
        if(percent > 15 && percent < 85) {
            radio->follow_stuck = 0;
            return;
        }
        if(++radio->follow_stuck < FOLLOW_STUCK) return;
        radio->follow_locked = false;
        follow_restart(radio, FOLLOW_STEP_MIN);
    }
    if(radio->follow_paused) return;

    if(percent >= 40 && percent <= 60) {
        radio->follow_locked = true;
        radio->good_offset_hz = radio->offset_hz;
        return;
    }
    /* High more often than low means that the sender is above our frequency. */
    const bool above = percent > 50;
    if(above) {
        radio->follow_low = radio->offset_hz;
    } else {
        radio->follow_high_end = radio->offset_hz;
    }

    int32_t offset_hz;
    if(radio->follow_low != INT32_MIN && radio->follow_high_end != INT32_MAX) {
        /* Between two known points: halve the distance until they are neighbours. */
        const int32_t steps = (radio->follow_high_end - radio->follow_low) / FOLLOW_STEP_MIN;
        if(steps <= 1) {
            radio->follow_locked = true;
            radio->good_offset_hz = radio->offset_hz;
            return;
        }
        offset_hz = radio->follow_low + steps / 2 * FOLLOW_STEP_MIN;
    } else if(radio->offset_hz == (above ? FOLLOW_LIMIT : -FOLLOW_LIMIT)) {
        /* It cannot be centred, so it is not on this channel. */
        radio->follow_paused = true;
        follow_restart(radio, FOLLOW_STEP_MAX);
        offset_hz = radio->good_offset_hz;
    } else {
        offset_hz = radio->offset_hz + (above ? radio->follow_step : -radio->follow_step);
        offset_hz = CLAMP(offset_hz, FOLLOW_LIMIT, -FOLLOW_LIMIT);
        radio->follow_step = MIN(radio->follow_step * 2, FOLLOW_STEP_MAX);
    }
    if(offset_hz == radio->offset_hz) return;
    radio->offset_hz = offset_hz;

    subghz_devices_idle(radio->device);
    subghz_devices_set_frequency(radio->device, radio->hz + radio->offset_hz);
    subghz_devices_set_rx(radio->device);
}

static void keep_last_recording(Radio* radio) {
    if(!radio_has_recording(radio)) return;
    storage_simply_mkdir(radio->storage, OLDER_FOLDER);
    FuriString* name = furi_string_alloc();
    storage_get_next_filename(
        radio->storage, OLDER_FOLDER, OLDER_NAME, SUBGHZ_APP_FILENAME_EXTENSION, name, UINT8_MAX);
    FuriString* path = furi_string_alloc_printf(
        "%s/%s%s", OLDER_FOLDER, furi_string_get_cstr(name), SUBGHZ_APP_FILENAME_EXTENSION);
    const FS_Error error =
        storage_common_rename(radio->storage, RECORDING_PATH, furi_string_get_cstr(path));
    if(error == FSE_OK) {
        FURI_LOG_I(TAG, "Last recording kept as %s", furi_string_get_cstr(path));
    } else {
        FURI_LOG_W(TAG, "Last recording not kept: %s", storage_error_get_desc(error));
    }
    furi_string_free(path);
    furi_string_free(name);
}

bool radio_record_start(Radio* radio) {
    if(radio->state != RadioStateReceive || radio->recording) return false;

    /* The worker thread writes to the file, so it must not run while the file
     * is being opened or closed. */
    receive_stop(radio);
    keep_last_recording(radio);
    subghz_protocol_decoder_raw_reset(radio->recorder);
    SubGhzRadioPreset preset = {
        .name = furi_string_alloc_set("FM238"),
        .frequency = radio->hz,
        .data = NULL,
        .data_size = 0,
    };
    radio->recording =
        subghz_protocol_raw_save_to_file_init(radio->recorder, RECORDING_NAME, &preset);
    furi_string_free(preset.name);
    if(radio->recording) subghz_protocol_raw_save_to_file_pause(radio->recorder, true);
    receive_start(radio);
    return radio->recording;
}

void radio_record_gate(Radio* radio, bool open) {
    if(radio->recording) subghz_protocol_raw_save_to_file_pause(radio->recorder, !open);
}

void radio_record_stop(Radio* radio) {
    if(!radio->recording) return;
    radio_stop(radio);
    if(!radio_record_samples(radio)) storage_simply_remove(radio->storage, RECORDING_PATH);
    receive_start(radio);
}

size_t radio_record_samples(Radio* radio) {
    return subghz_protocol_raw_get_sample_write(radio->recorder);
}

bool radio_has_recording(Radio* radio) {
    return storage_file_exists(radio->storage, RECORDING_PATH);
}

/* Runs in an interrupt. */
static LevelDuration tones_yield(void* context) {
    bool level;
    uint32_t duration;
    if(!tones_next(context, &level, &duration)) return level_duration_reset();
    return level_duration_make(level, duration);
}

/* Runs in an interrupt. A still carrier comes first, so that the start of the
 * recording is not lost while the other radio opens its squelch. */
static LevelDuration recording_yield(void* context) {
    Radio* radio = context;
    if(!radio->lead_in_sent) {
        radio->lead_in_sent = true;
        return level_duration_make(true, LEAD_IN_US);
    }
    return subghz_file_encoder_worker_get_level_duration(radio->player);
}

static bool channel_is_busy(Radio* radio) {
    for(int i = 0; i < 6; i++) {
        if(subghz_devices_get_rssi(radio->device) > BUSY_RSSI_DBM) return true;
        furi_delay_ms(5);
    }
    return false;
}

static RadioSendResult send_start(Radio* radio, ToneSequence* seq) {
    /* This is the only place that starts a transmission. Unleashed does not
     * apply regional limits by itself, so keep this check. */
    const uint32_t send_hz = radio->hz + radio->good_offset_hz;
    if(!channel_can_send(radio->hz) || !channel_can_send(send_hz)) return RadioSendNotAllowed;
    if(radio->state != RadioStateReceive || radio->recording) return RadioSendNotAllowed;
    if(!seq && !radio_has_recording(radio)) return RadioSendNoRecording;
    if(channel_is_busy(radio)) return RadioSendBusy;

    receive_stop(radio);
    if(seq) {
        tones_rewind(seq);
    } else {
        radio->lead_in_sent = false;
        radio->player = subghz_file_encoder_worker_alloc();
        subghz_file_encoder_worker_start(
            radio->player, RECORDING_PATH, SUBGHZ_DEVICE_CC1101_INT_NAME);
        furi_delay_ms(100); /* time to read the first part of the file */
    }

    subghz_devices_reset(radio->device);
    subghz_devices_idle(radio->device);
    subghz_devices_load_preset(radio->device, FuriHalSubGhzPreset2FSKDev238Async, NULL);
    subghz_devices_set_frequency(radio->device, send_hz);
    speaker_take(radio);

    const bool started = seq ?
                             subghz_devices_start_async_tx(radio->device, tones_yield, seq) :
                             subghz_devices_start_async_tx(radio->device, recording_yield, radio);
    if(started) {
        radio->state = RadioStateSend;
        FURI_LOG_I(TAG, "Sending on %lu Hz", send_hz);
        return RadioSendOk;
    }

    FURI_LOG_W(TAG, "Firmware refused to send on %lu", send_hz);
    speaker_give(radio);
    if(radio->player) {
        subghz_file_encoder_worker_stop(radio->player);
        subghz_file_encoder_worker_free(radio->player);
        radio->player = NULL;
    }
    receive_start(radio);
    return RadioSendNotAllowed;
}

RadioSendResult radio_send_tones(Radio* radio, ToneSequence* seq) {
    furi_check(seq);
    return send_start(radio, seq);
}

RadioSendResult radio_send_recording(Radio* radio) {
    return send_start(radio, NULL);
}

bool radio_send_finished(Radio* radio) {
    return radio->state != RadioStateSend || subghz_devices_is_async_complete_tx(radio->device);
}
