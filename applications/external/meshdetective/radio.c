#include "radio.h"
#include "detector.h"
#include "lora.h"

#include <furi_hal.h>

/* 2-FSK, async serial output, 135 kHz RX filter, 99.97 kBaud, no offset tracking. */
static const uint8_t radio_preset[] = {
    0x02, 0x0D, /* IOCFG0: serial data on GD0 */
    0x0B, 0x06, /* FSCTRL1: 152 kHz IF */
    0x08, 0x32, /* PKTCTRL0: async serial */
    0x07, 0x04, /* PKTCTRL1 */
    0x10, 0xAB, /* MDMCFG4: 135 kHz filter, DRATE_E = 11 */
    0x11, 0xF8, /* MDMCFG3: DRATE_M */
    0x12, 0x00, /* MDMCFG2: 2-FSK, no sync */
    0x13, 0x02, /* MDMCFG1 */
    0x14, 0x00, /* MDMCFG0 */
    0x15, 0x34, /* DEVIATN */
    0x18, 0x18, /* MCSM0: calibrate from idle */
    0x19, 0x00, /* FOCCFG: compensation off, it would chase the chirp */
    0x1B, 0x07, /* AGCCTRL2 */
    0x1C, 0x00, /* AGCCTRL1 */
    0x1D, 0x91, /* AGCCTRL0 */
    0x20, 0xFB, /* WORCTRL */
    0x21, 0x56, /* FREND1 */
    0x22, 0x10, /* FREND0 */
    0x00, 0x00, /* end of registers */
    0,    0,    0, 0, 0, 0, 0, 0, /* PA table: unused, this app never transmits */
};

typedef enum {
    CaptureIdle,
    CaptureRecording, /* interrupt owns the buffer */
    CaptureFull, /* 2.5 s or the buffer is used up */
} CaptureState;

#define CAPTURE_MAX_US 2500000u

struct Radio {
    volatile CaptureState capture_state;
    volatile size_t capture_len;
    volatile uint32_t capture_us;
    float capture_rssi;
    uint16_t capture[RADIO_CAPTURE_WORDS];
    FuriThread* thread;
    FuriStreamBuffer* stream; /* 8 samples per byte */
    Detector detector;
    volatile uint32_t preambles[2]; /* SF7, SF8 */
    volatile bool running;
    volatile float rssi;
    volatile uint32_t overruns;
    /* used only inside the capture interrupt */
    uint32_t next_sample_us;
    uint8_t byte;
    uint8_t bits;
};

/* Called from the timer interrupt: a pulse of `level` lasting `duration` us just ended. */
static void radio_capture(bool level, uint32_t duration, void* context) {
    Radio* radio = context;

    if(radio->capture_state == CaptureRecording) {
        uint32_t left = duration > CAPTURE_MAX_US ? CAPTURE_MAX_US : duration;
        radio->capture_us += left;
        while(left && radio->capture_len < RADIO_CAPTURE_WORDS) {
            uint32_t part = left > PULSE_MAX ? PULSE_MAX : left;
            radio->capture[radio->capture_len++] = (uint16_t)(part | (level ? PULSE_LEVEL : 0u));
            left -= part;
        }
        if(radio->capture_len >= RADIO_CAPTURE_WORDS || radio->capture_us >= CAPTURE_MAX_US) {
            radio->capture_state = CaptureFull;
        }
    }

    if(duration > 16384) duration = 16384;

    uint32_t t = radio->next_sample_us;
    while(t < duration) {
        radio->byte |= (uint8_t)level << radio->bits;
        if(++radio->bits == 8) {
            if(furi_stream_buffer_send(radio->stream, &radio->byte, 1, 0) != 1) {
                radio->overruns++;
            }
            radio->byte = 0;
            radio->bits = 0;
        }
        t += DETECTOR_SAMPLE_US;
    }
    radio->next_sample_us = t - duration;
}

static int32_t radio_worker(void* context) {
    Radio* radio = context;
    uint8_t chunk[32];
    uint32_t seen_overruns = 0;
    uint32_t last_rssi = 0;

    furi_hal_power_suppress_charge_enter(); /* less RF noise */
    furi_hal_subghz_reset();
    furi_hal_subghz_load_custom_preset(radio_preset);
    furi_hal_subghz_set_frequency_and_path(RADIO_FREQUENCY_HZ);
    furi_hal_subghz_flush_rx();
    furi_hal_subghz_start_async_rx(radio_capture, radio);

    while(radio->running) {
        size_t got = furi_stream_buffer_receive(radio->stream, chunk, sizeof(chunk), 50);

        if(radio->overruns != seen_overruns) {
            /* Samples were lost, so the timing history is no longer usable. */
            seen_overruns = radio->overruns;
            detector_reset(&radio->detector);
        }

        for(size_t i = 0; i < got; i++) {
            for(uint8_t bit = 0; bit < 8; bit++) {
                uint8_t sf = detector_push(&radio->detector, (chunk[i] >> bit) & 1);
                if(!sf) continue;
                radio->preambles[sf - 7]++;
                if(sf == 8 && radio->capture_state == CaptureIdle) {
                    radio->capture_rssi = furi_hal_subghz_get_rssi();
                    radio->capture_len = 0;
                    radio->capture_us = 0;
                    radio->capture_state = CaptureRecording;
                }
            }
        }

        if(furi_get_tick() - last_rssi >= furi_ms_to_ticks(250)) {
            last_rssi = furi_get_tick();
            radio->rssi = furi_hal_subghz_get_rssi();
        }
    }

    furi_hal_subghz_stop_async_rx();
    furi_hal_subghz_sleep();
    furi_hal_power_suppress_charge_exit();
    return 0;
}

Radio* radio_start(void) {
    Radio* radio = malloc(sizeof(Radio));
    memset(radio, 0, sizeof(Radio));
    radio->stream = furi_stream_buffer_alloc(1024, 1);
    radio->running = true;
    radio->rssi = -127.0f;
    detector_reset(&radio->detector);
    radio->thread = furi_thread_alloc_ex("MeshRadio", 2048, radio_worker, radio);
    furi_thread_start(radio->thread);
    return radio;
}

void radio_stop(Radio* radio) {
    radio->running = false;
    furi_thread_join(radio->thread);
    furi_thread_free(radio->thread);
    furi_stream_buffer_free(radio->stream);
    free(radio);
}

float radio_rssi(const Radio* radio) {
    return radio->rssi;
}

uint32_t radio_overruns(const Radio* radio) {
    return radio->overruns;
}

uint32_t radio_preambles(const Radio* radio, uint8_t sf) {
    return radio->preambles[sf - 7];
}

bool radio_capture_get(const Radio* radio, RadioCapture* out) {
    CaptureState state = radio->capture_state; /* read first: the rest can only grow */
    if(state == CaptureIdle) return false;
    out->full = state == CaptureFull;
    out->duration_us = radio->capture_us;
    out->count = radio->capture_len;
    out->pulses = radio->capture;
    out->rssi = radio->capture_rssi;
    return true;
}

void radio_capture_release(Radio* radio) {
    radio->capture_state = CaptureIdle;
}
