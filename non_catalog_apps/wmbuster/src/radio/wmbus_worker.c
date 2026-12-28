#include "wmbus_worker.h"
#include "wmbus_presets.h"
#include "wmbus_radio.h"
#include "wmbus_slicer.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_subghz.h>
#include <furi_hal_light.h>
#include <furi_hal_resources.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/preset.h>

/* RX-FIFO hooks. Weak defaults for host builds; wmbus_hal_rx.c overrides
 * them on-device. `external` picks the SPI handle. drain sets *restarted
 * when the FIFO overflowed and RX was restarted: the stream read so far is
 * broken. rearm drops the FIFO and starts a new sync search. is_set_up is
 * false when the chip lost the preset, as after a loss of power. answers is
 * false when there is no chip on the bus. */
__attribute__((weak)) size_t
    wmbus_hal_rx_drain(uint8_t* dst, size_t cap, bool external, bool* restarted) {
    (void)dst;
    (void)cap;
    (void)external;
    *restarted = false;
    return 0;
}
__attribute__((weak)) void wmbus_hal_rx_rearm(bool external) {
    (void)external;
}
__attribute__((weak)) bool wmbus_hal_rx_is_set_up(bool external) {
    (void)external;
    return true;
}
__attribute__((weak)) bool wmbus_hal_rx_answers(bool external) {
    (void)external;
    return true;
}

struct WmbusWorker {
    WmbusApp* app;
    FuriThread* thread;
    volatile bool running;
    WmbusMode mode;
    /* External CC1101 in use; NULL = internal. Set before the thread starts;
     * the thread clears it when it gives the module back. */
    const SubGhzDevice* volatile ext;
    volatile bool retry_ext; /* internal, but worth one more try: the USB
                                 * port was open, or the module got lost */

    WmbusSlicer slicer;
};

_Static_assert(WMBUS_SLICER_FRAME_MAX == WMBUS_MAX_FRAME, "slicer frame size");

bool wmbus_worker_is_external(const WmbusWorker* w) {
    return w && w->ext;
}

static int32_t worker_thread(void* ctx);

/* Measured on real telegrams with the SD log on: 1.2 KB in use. The deepest
 * path by the disassembly, over all drivers: about 1.6 KB. */
#define WORKER_STACK         2560
#define EXTERNAL_CHECK_MS    1000
/* Checks in a row that find the module without the preset before it is given
 * up: 3 to 4 s after the loss. One that is back within 2 s is always kept, well
 * over the 1 s without power after USB is unplugged. */
#define EXTERNAL_CHECKS_LOST 4

/* On top of the two sizes: the FuriThread, its name and the block headers. */
size_t wmbus_worker_heap(void) {
    return sizeof(WmbusWorker) + WORKER_STACK + 416;
}

WmbusWorker* wmbus_worker_alloc(WmbusApp* app) {
    WmbusWorker* w = malloc(sizeof(WmbusWorker));
    memset(w, 0, sizeof(*w));
    w->app = app;
    w->thread = furi_thread_alloc_ex("WmbusWorker", WORKER_STACK, worker_thread, w);
    furi_thread_set_priority(w->thread, FuriThreadPriorityLow);
    return w;
}

void wmbus_worker_free(WmbusWorker* w) {
    if(!w) return;
    wmbus_worker_stop(w);
    furi_thread_free(w->thread);
    free(w);
}

void wmbus_worker_start(WmbusWorker* w, WmbusMode mode) {
    if(w->running) return;
    w->mode = mode;
    /* Here and not in the thread: loading the plugin needs more stack than
     * the worker has to spare. */
    const WmbusModuleSetting module = w->app->settings.module;
    w->ext = wmbus_radio_open_external(module);
    w->retry_ext = !w->ext && module != WmbusModuleInternal && wmbus_radio_usb_port_open();
    w->running = true;
    furi_thread_start(w->thread);
}

void wmbus_worker_stop(WmbusWorker* w) {
    if(!w->running) return;
    w->running = false;
    furi_thread_join(w->thread);
    wmbus_radio_close_external(w->ext);
    w->ext = NULL;
}

void wmbus_worker_retry_external(WmbusWorker* w) {
    if(!w->retry_ext || wmbus_radio_usb_port_open()) return;
    wmbus_worker_stop(w);
    wmbus_worker_start(w, w->mode);
}

/* Set up the radio, `dev` or the internal one for NULL, and start RX. */
static void radio_start(const WmbusWorker* w, const SubGhzDevice* dev) {
    uint32_t f = w->app->settings.freq_hz;
    if(f < 868000000 || f > 869500000) f = wmbus_freq_for(w->mode);

    if(dev) {
        subghz_devices_reset(dev);
        subghz_devices_idle(dev);
        subghz_devices_load_preset(
            dev, FuriHalSubGhzPresetCustom, (uint8_t*)wmbus_preset_for(w->mode));
        subghz_devices_set_frequency(dev, f);
        subghz_devices_flush_rx(dev);
        subghz_devices_set_rx(dev);
    } else {
        furi_hal_subghz_reset();
        furi_hal_subghz_load_custom_preset((uint8_t*)wmbus_preset_for(w->mode));
        furi_hal_subghz_set_frequency_and_path(f);
        furi_hal_subghz_flush_rx();
        furi_hal_subghz_rx();
    }
}

static void radio_stop(const SubGhzDevice* dev) {
    if(dev) {
        /* The official firmware crashes in idle when the module is gone. */
        if(!wmbus_hal_rx_answers(true)) return;
        subghz_devices_idle(dev);
        subghz_devices_sleep(dev);
    } else {
        furi_hal_subghz_idle();
        furi_hal_subghz_sleep();
    }
}

/* Give the external module back and go on with the internal radio. */
static void switch_to_internal(WmbusWorker* w, const SubGhzDevice* dev) {
    radio_stop(dev);
    w->ext = NULL;
    w->retry_ext = true;
    wmbus_radio_close_external(dev);
    wmbus_slicer_reset(&w->slicer);
    radio_start(w, NULL);
    wmbus_app_on_radio_change(w->app);
}

static int32_t worker_thread(void* ctx) {
    WmbusWorker* w = (WmbusWorker*)ctx;
    wmbus_slicer_init(&w->slicer, w->mode);

    /* Which radio is active (RSSI reads, FIFO drains, teardown);
     * wmbus_worker_start picked it. */
    const SubGhzDevice* dev = w->ext;
    bool is_external = dev != NULL;
    radio_start(w, dev);

    uint32_t idle_ticks = 0;
    uint32_t checked = furi_get_tick();
    uint8_t checks_lost = 0;
    while(w->running) {
        furi_delay_tick(1);

        /* Here and not on the GUI thread, whose tick is 500 ms: see
         * wmbus_radio_usb_port_open for what is at stake. */
        bool give_back = is_external && wmbus_radio_usb_port_open();

        /* Unplugging USB leaves the module without power until the firmware
         * switches the 5 V on, up to 1 s later: it comes back unconfigured.
         * Not subghz_devices_is_connect: on a started device the official
         * firmware reads PARTNUM there, which is 0 on a real CC1101, and says
         * no. A module that never keeps the preset counts as lost too. */
        if(is_external && !give_back &&
           furi_get_tick() - checked >= furi_ms_to_ticks(EXTERNAL_CHECK_MS)) {
            checked = furi_get_tick();
            if(wmbus_hal_rx_is_set_up(true)) {
                checks_lost = 0;
            } else if(++checks_lost >= EXTERNAL_CHECKS_LOST) {
                give_back = true;
            } else if(wmbus_hal_rx_answers(true)) {
                wmbus_slicer_reset(&w->slicer);
                radio_start(w, dev);
            }
        }

        if(give_back) {
            switch_to_internal(w, dev);
            dev = NULL;
            is_external = false;
            idle_ticks = 0;
        }

        int8_t rssi =
            (int8_t)(is_external ? subghz_devices_get_rssi(dev) : furi_hal_subghz_get_rssi());

        uint8_t buf[64];
        bool restarted = false;
        size_t got = wmbus_hal_rx_drain(buf, sizeof(buf), is_external, &restarted);
        if(restarted) wmbus_slicer_reset(&w->slicer);

        if(got > 0) {
            idle_ticks = 0;
            WmbusSliceResult r = wmbus_slicer_push(&w->slicer, buf, got);
            /* Before the frame is handled: decoding and the SD log take
             * long enough to miss the next meter. */
            if(r != WmbusSliceMore) wmbus_hal_rx_rearm(is_external);
            if(r == WmbusSliceFrame)
                wmbus_app_on_telegram(w->app, w->slicer.payload, w->slicer.payload_len, rssi);
        } else {
            furi_delay_ms(2);
            if(wmbus_slicer_busy(&w->slicer) && ++idle_ticks > 20) {
                wmbus_slicer_reset(&w->slicer);
                wmbus_hal_rx_rearm(is_external);
                idle_ticks = 0;
            }
        }
    }

    radio_stop(dev);
    return 0;
}
