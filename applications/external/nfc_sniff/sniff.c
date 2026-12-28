/* SPDX-License-Identifier: GPL-3.0-or-later
 * Passive receiver register settings adapted from soeinova/Fantasi,
 * platforms/flipper/rfid.c (284e9f2eae76618e520fc45452b5cfe35ecad2fb).
 */
#include <furi.h>
#include <furi/core/memmgr_heap.h>
#include <furi_hal.h>
#include <furi_hal_nfc.h>
#include <dolphin/dolphin.h>
#include <lib/drivers/st25r3916.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdatomic.h>
#include <string.h>
#include "sniff_decoder.h"
#include "sniff_file.h"
#include "sniff_memory.h"
#include "sniff_names.h"
#include "sniff_packed.h"
#include "sniff_ui.h"

/* Setup and export only: keep it small so the capture ring can be larger. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")
#endif

#define TAG "NfcSniff"

typedef enum {
    SniffPending,
    SniffActive,
    SniffPass,
    SniffFail,
} SniffCheck;

/* Hardware steps of one capture, saved as steps= in the file. */
enum {
    SniffStepChip,
    SniffStepReceiver,
    SniffStepCapture,
    SniffStepRestore,
    SniffStepRelease,
    SniffStepCount,
};

typedef enum {
    SniffCommandRecord,
    SniffCommandSave,
    SniffCommandList,
    SniffCommandOpen,
    SniffCommandQuit,
} SniffCommand;

typedef struct {
    SniffUi* ui;
    FuriMessageQueue* commands;
    FuriThread* worker;
    /* Below: worker only, except the launch-time reservation. */
    uint8_t checks[SniffStepCount];
    bool decoded;
    uint8_t* raw;
    uint32_t raw_count;
    uint32_t ring_samples;
    SniffLog* log;
    void* workspace; /* decoder, or file buffers between captures */
    const char* name; /* to save as, set before its command is sent */
    size_t file; /* saved trace to open, set before its command is sent */
    SniffMemoryStats allocation;
    SniffCaptureStats raw_stats;
    SniffPackedStats packed_stats;
    SniffNativeStats native_stats;
    SniffPackedStream* packed_stream;
    SniffPackedLiveStats packed_live;
    void* decoder; /* the plugin of 'protocol' */
    SniffProtocol protocol;
    SniffProtocol wanted; /* to record, set before its command is sent */
    atomic_bool stop_requested;
} SniffApp;

_Static_assert(ATOMIC_BOOL_LOCK_FREE == 2, "Capture stop flag must be lock-free");

/* Only these volatile registers are changed. Snapshot after HAL wake-up and restore
 * before HAL sleep. No SET_DEFAULT: that would erase OFW's analog calibration. */
static const uint8_t sniff_regs[] = {
    ST25R3916_REG_OP_CONTROL,
    ST25R3916_REG_MODE,
    ST25R3916_REG_RX_CONF1,
    ST25R3916_REG_RX_CONF2,
    ST25R3916_REG_RX_CONF3,
    ST25R3916_REG_RX_CONF4,
    ST25R3916_REG_AUX,
    ST25R3916_REG_IO_CONF2,
    ST25R3916_REG_IRQ_MASK_MAIN,
    ST25R3916_REG_IRQ_MASK_TIMER_NFC,
    ST25R3916_REG_IRQ_MASK_ERROR_WUP,
    ST25R3916_REG_IRQ_MASK_TARGET,
};

static bool sniff_write_checked(uint8_t reg, uint8_t value) {
    const FuriHalSpiBusHandle* spi = &furi_hal_spi_bus_handle_nfc;
    uint8_t actual = 0;
    st25r3916_write_reg(spi, reg, value);
    st25r3916_read_reg(spi, reg, &actual);
    if(actual == value) return true;
    FURI_LOG_E(TAG, "Register %02X: expected %02X got %02X", reg, value, actual);
    return false;
}

static bool sniff_chip_read(uint8_t* id) {
    st25r3916_read_reg(&furi_hal_spi_bus_handle_nfc, ST25R3916_REG_IC_IDENTITY, id);
    return (*id & ST25R3916_REG_IC_IDENTITY_ic_type_mask) ==
           ST25R3916_REG_IC_IDENTITY_ic_type_st25r3916;
}

static bool sniff_cancelled(void* context) {
    SniffApp* app = context;
    return atomic_load_explicit(&app->stop_requested, memory_order_relaxed);
}

static size_t sniff_heap_free(void* context) {
    UNUSED(context);
    return memmgr_get_free_heap();
}
static size_t sniff_heap_block(void* context) {
    UNUSED(context);
    return memmgr_heap_get_max_free_block();
}
static void* sniff_heap_allocate(size_t bytes, void* context) {
    UNUSED(context);
    return malloc(bytes);
}
static void sniff_heap_release(void* pointer, void* context) {
    UNUSED(context);
    free(pointer);
}

/* Reserve all capture memory at once, with the plugin, and keep both until another
 * protocol is chosen: the ring is known good before the user records and later
 * captures cannot fragment it. */
static bool sniff_reserve_memory(SniffApp* app) {
    void* blocks[SniffMemoryCount];
    const size_t fixed[SniffMemoryCount] = {
        [SniffMemoryLive] = sizeof(SniffLog),
        [SniffMemoryWorkspace] = SNIFF_PACKED_STREAM_WORK_BYTES};
    const SniffAllocator allocator = {
        .free_heap = sniff_heap_free,
        .max_block = sniff_heap_block,
        .allocate = sniff_heap_allocate,
        .release = sniff_heap_release};
    const bool planned = sniff_memory_plan(blocks, fixed, &allocator, &app->allocation);
    if(!planned || app->allocation.ring_samples < SNIFF_LIVE_RING_MIN) {
        for(size_t i = 0; i < SniffMemoryCount; i++)
            free(blocks[i]); /* all NULL when planning failed */
        return false;
    }
    app->raw = blocks[SniffMemoryRing];
    app->log = blocks[SniffMemoryLive];
    app->workspace = blocks[SniffMemoryWorkspace];
    app->ring_samples = app->allocation.ring_samples;
    return true;
}

static const struct {
    const char* plugin;
    const char* name; /* in saved traces, like the Flipper's NFC files */
    /* Receiver filter (RX_CONF1) and gain (RX_CONF4). All but 14443B use the AM envelope
     * settings from Fantasi's sniff_config. A 14443B reader holds a level for up to 11 bit
     * times: with those, the filter's swing back after a change counts as a change too. */
    uint8_t filter, gain;
} sniff_protocols[SniffProtocolCount] = {
    [SniffProtocol14443A] =
        {APP_ASSETS_PATH("plugins/nfc_sniff_14443a.fal"), "ISO14443-3A", 0x03, 0x00},
    [SniffProtocol14443B] =
        {APP_ASSETS_PATH("plugins/nfc_sniff_14443b.fal"), "ISO14443-3B", 0x01, 0x10},
    [SniffProtocol15693] =
        {APP_ASSETS_PATH("plugins/nfc_sniff_15693.fal"), "ISO15693-3", 0x03, 0x00},
    [SniffProtocolFelica] =
        {APP_ASSETS_PATH("plugins/nfc_sniff_felica.fal"), "FeliCa", 0x03, 0x00}};

static void sniff_release(SniffApp* app) {
    free(app->raw);
    free(app->workspace);
    free(app->log);
    app->raw = app->workspace = NULL;
    app->log = NULL;
    app->raw_count = 0;
    app->decoded = false;
    sniff_decoder_unload(app->decoder);
    app->decoder = NULL;
}

static bool sniff_load(SniffApp* app, SniffProtocol protocol) {
    sniff_release(app);
    app->protocol = protocol;
    app->decoder = sniff_decoder_load(sniff_protocols[protocol].plugin);
    const bool ok = app->decoder && sniff_reserve_memory(app);
    sniff_ui_buffer(
        app->ui, app->decoder ? app->allocation.ring_samples / 1024U : SNIFF_UI_NO_DECODER);
    return ok;
}

/* Only one plugin and its buffer fit at a time. The screens must not use the log or the
 * file names meanwhile: call this while they wait. After a failure the protocol from
 * before is back, or in the worst case nothing: then app->raw is NULL. */
static bool sniff_use(SniffApp* app, SniffProtocol protocol) {
    const SniffProtocol before = app->protocol;
    if(protocol == before) return true;
    sniff_ui_trace(app->ui, NULL, "Not enough memory\nfor this protocol.");
    sniff_ui_files(app->ui, NULL, 0, 0);
    if(sniff_load(app, protocol)) return true;
    sniff_load(app, before);
    return false;
}

/* False after any failure, with the reason shown to the user. */
static bool sniff_round_trip(SniffApp* app) {
    const FuriHalSpiBusHandle* spi = &furi_hal_spi_bus_handle_nfc;
    uint8_t saved[COUNT_OF(sniff_regs)];
    uint8_t chip = 0;
    bool awake_attempted = false;
    bool snapshot = false;
    bool all_ok = true;
    app->raw_count = 0;
    app->decoded = false;
    sniff_ui_message(app->ui, NULL, "Capture failed"); /* replaced by the result or a reason */
    memset(app->checks, 0, sizeof(app->checks));
    memset(&app->raw_stats, 0, sizeof(app->raw_stats));
    memset(&app->packed_live, 0, sizeof(app->packed_live));
    memset(&app->packed_stats, 0, sizeof(app->packed_stats));
    memset(&app->native_stats, 0, sizeof(app->native_stats));
    if(!sniff_use(app, app->wanted)) {
        if(app->log) memset(app->log, 0, sizeof(*app->log)); /* the failure can be saved */
        sniff_ui_message(app->ui, "Can't sniff", "Restart the Flipper");
        return false;
    }
    memset(app->log, 0, sizeof(*app->log));
    app->packed_stream = sniff_packed_stream_init(
        app->workspace, SNIFF_PACKED_STREAM_WORK_BYTES, app->log, &app->native_stats);
    if(!app->packed_stream) {
        sniff_ui_message(app->ui, NULL, "Decoder setup failed");
        return false;
    }
    app->checks[SniffStepChip] = SniffActive;
    if(furi_hal_nfc_acquire() != FuriHalNfcErrorNone) {
        app->checks[SniffStepChip] = SniffFail;
        sniff_ui_message(app->ui, NULL, "NFC is in use");
        return false;
    }
    furi_hal_power_insomnia_enter();

    do {
        awake_attempted = true;
        if(furi_hal_nfc_low_power_mode_stop() != FuriHalNfcErrorNone || !sniff_chip_read(&chip)) {
            app->checks[SniffStepChip] = SniffFail;
            sniff_ui_message(app->ui, NULL, "NFC chip not responding");
            all_ok = false;
            break;
        }
        app->checks[SniffStepChip] = SniffPass;

        for(size_t i = 0; i < COUNT_OF(sniff_regs); i++) {
            st25r3916_read_reg(spi, sniff_regs[i], &saved[i]);
        }
        snapshot = true;
        app->checks[SniffStepReceiver] = SniffActive;

        /* Mask chip IRQs before exposing its demodulator. Keep the OFW GPIO ISR
         * installed: no app callback or unloaded-code pointer is registered. */
        st25r3916_mask_irq(spi, ST25R3916_IRQ_MASK_ALL);
        st25r3916_direct_cmd(spi, ST25R3916_CMD_STOP);
        bool config_ok = sniff_write_checked(
            ST25R3916_REG_OP_CONTROL,
            ST25R3916_REG_OP_CONTROL_en | ST25R3916_REG_OP_CONTROL_rx_en |
                ST25R3916_REG_OP_CONTROL_en_fd_auto_efd);
        config_ok &= sniff_write_checked(ST25R3916_REG_MODE, ST25R3916_REG_MODE_om_iso14443a);
        /* Passive: no RF TX. */
        config_ok &=
            sniff_write_checked(ST25R3916_REG_RX_CONF1, sniff_protocols[app->protocol].filter);
        config_ok &=
            sniff_write_checked(ST25R3916_REG_RX_CONF2, ST25R3916_REG_RX_CONF2_amd_sel_mixer);
        config_ok &= sniff_write_checked(ST25R3916_REG_RX_CONF3, 0x78);
        config_ok &=
            sniff_write_checked(ST25R3916_REG_RX_CONF4, sniff_protocols[app->protocol].gain);
        config_ok &= sniff_write_checked(ST25R3916_REG_AUX, ST25R3916_REG_AUX_dis_corr);
        config_ok &= sniff_write_checked(
            ST25R3916_REG_IO_CONF2,
            saved[7] & ~(ST25R3916_REG_IO_CONF2_miso_pd1 | ST25R3916_REG_IO_CONF2_miso_pd2));
        if(!config_ok) {
            app->checks[SniffStepReceiver] = SniffFail;
            sniff_ui_message(app->ui, NULL, "Receiver setup failed");
            all_ok = false;
            break;
        }
        st25r3916_direct_cmd(spi, ST25R3916_CMD_RESET_RXGAIN);
        st25r3916_direct_cmd(spi, ST25R3916_CMD_UNMASK_RECEIVE_DATA);
        app->checks[SniffStepReceiver] = SniffPass;

        app->checks[SniffStepCapture] = SniffActive;
        sniff_ui_state(app->ui, SniffRecording); /* last requested redraw before DMA */
        st25r3916_direct_cmd(spi, ST25R3916_CMD_TRANSPARENT_MODE);
        furi_hal_spi_bus_handle_deinit(spi);
        /* Existing OFW deinit gives SCLK/CS pull-ups and MOSI low; only MISO
         * differs for sampling. No SPI transactions are permitted in this window. */
        furi_hal_gpio_init(spi->miso, GpioModeInput, GpioPullNo, GpioSpeedVeryHigh);
        SniffCaptureStats capture;
        const bool capture_ok = sniff_capture_packed_live(
            app->raw,
            app->ring_samples,
            &capture,
            &app->packed_stats,
            app->packed_stream,
            &app->packed_live,
            sniff_cancelled,
            app);
        furi_hal_spi_bus_handle_init(spi);
        st25r3916_direct_cmd(spi, ST25R3916_CMD_STOP);
        app->raw_count = capture.count;
        app->raw_stats = capture;
        app->checks[SniffStepCapture] = capture_ok ? SniffPass : SniffFail;
        if(!capture_ok) {
            all_ok = false;
            const SniffPackedLiveStats* live = &app->packed_live;
            if(live->overruns && live->stop_reason != SniffStopError) {
                char note[32];
                snprintf(note, sizeof(note), "Data lost %lu times", (unsigned long)live->overruns);
                sniff_ui_message(app->ui, NULL, note);
            } else
                sniff_ui_message(app->ui, NULL, capture.error);
        }
    } while(false);

    app->checks[SniffStepRestore] = SniffActive;
    bool restored = true;
    if(snapshot) {
        restored = sniff_chip_read(&chip);
        /* OP_CONTROL first switches off the passive RX before restoring masks. */
        for(size_t i = 0; i < COUNT_OF(sniff_regs); i++) {
            if(!sniff_write_checked(sniff_regs[i], saved[i])) restored = false;
        }
        st25r3916_direct_cmd(spi, ST25R3916_CMD_RESET_RXGAIN);
        st25r3916_get_irq(spi);
        app->checks[SniffStepRestore] = restored ? SniffPass : SniffFail;
    } else {
        app->checks[SniffStepRestore] = SniffPending;
    }

    app->checks[SniffStepRelease] = SniffActive;
    bool sleep_ok = true;
    if(awake_attempted) {
        sleep_ok = furi_hal_nfc_low_power_mode_start() == FuriHalNfcErrorNone;
        uint8_t op = 0;
        st25r3916_read_reg(spi, ST25R3916_REG_OP_CONTROL, &op);
        sleep_ok &=
            !(op & (ST25R3916_REG_OP_CONTROL_en | ST25R3916_REG_OP_CONTROL_rx_en |
                    ST25R3916_REG_OP_CONTROL_tx_en | ST25R3916_REG_OP_CONTROL_wu));
    }
    sleep_ok &= furi_hal_nfc_release() == FuriHalNfcErrorNone;

    /* Independent acquire/read/release verifies the worker returned the bus. */
    bool relock_ok = furi_hal_nfc_acquire() == FuriHalNfcErrorNone;
    if(relock_ok) {
        relock_ok = sniff_chip_read(&chip);
        relock_ok &= furi_hal_nfc_release() == FuriHalNfcErrorNone;
    }
    app->checks[SniffStepRelease] = sleep_ok && relock_ok ? SniffPass : SniffFail;
    all_ok &= restored && sleep_ok && relock_ok;
    furi_hal_power_insomnia_exit();
    if(!restored || !sleep_ok || !relock_ok) sniff_ui_message(app->ui, NULL, "NFC cleanup failed");
    FURI_LOG_I(TAG, "Round trip %s, chip=%02X", all_ok ? "PASS" : "FAIL", chip);
    return all_ok;
}

static void sniff_put_u32(uint8_t* output, uint32_t value) {
    for(size_t i = 0; i < 4; i++)
        output[i] = (uint8_t)(value >> (8 * i));
}

/* The live decoder already filled the log. Only the CRC/BCC pass is left. */
static void sniff_finish_trace(SniffApp* app) {
    if(!app->raw_count || !app->raw_stats.stopped || !app->raw_stats.stable ||
       !app->raw_stats.guards)
        return;
    const uint32_t began = DWT->CYCCNT;
    app->decoded = sniff_packed_stream_validate(app->packed_stream);
    SniffPackedLiveStats* live = &app->packed_live;
    live->validate_cycles = DWT->CYCCNT - began;
    app->native_stats.decode_cycles = live->decode_cycles > UINT32_MAX ? UINT32_MAX :
                                                                         live->decode_cycles;
}

/* Sorts by age when used as a name. */
static void sniff_date(char* text, size_t size) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    snprintf(
        text,
        size,
        "%04u-%02u-%02u_%02u-%02u-%02u",
        now.year,
        now.month,
        now.day,
        now.hour,
        now.minute,
        now.second);
}

/* Works for the last capture and for a saved trace (saved is its name). */
static void sniff_show_trace(SniffApp* app, unsigned count, uint32_t ms, const char* saved) {
    const SniffLog* log = app->log;
    char title[24], summary[SNIFF_SUMMARY_BYTES];
    snprintf(title, sizeof(title), saved ? "%u frames" : "%u frames captured", count);
    unsigned good = 0, bad = 0, partial = 0, gaps = 0;
    for(size_t i = 0; i < count; i++) {
        SniffLogView f;
        if(!sniff_log_get(log, i, &f)) break;
        good += f.crc == SniffIntegrityMatch;
        /* Encrypted messages have no readable CRC. Do not report them as damaged. */
        bad += f.crc == SniffIntegrityDiff && !sniff_log_login_step(log, i, &f);
        partial += f.truncated;
        gaps += f.direction == '!';
    }
    snprintf(
        summary,
        sizeof(summary),
        saved ? "Reader %u, tag %u, %lu s\nCRC: %u OK, %u wrong\nPartial: %u   Data lost: %u" :
                "Reader %u, tag %u, %lu s\nCRC: %u OK, %u wrong\nPartial: %u   Buffer: %u KB",
        log->readers,
        log->cards,
        (unsigned long)ms / 1000U,
        good,
        bad,
        partial,
        saved ? gaps : (unsigned)(app->ring_samples / 1024U));
    sniff_ui_trace(app->ui, count ? log : NULL, summary);
    sniff_ui_message(app->ui, title, saved);
}

static void sniff_show_result(SniffApp* app, bool ok) {
    sniff_show_trace(app, app->decoded ? app->log->count : 0U, app->packed_live.elapsed_ms, NULL);
    /* After a failure keep the note set where it happened. */
    sniff_ui_message(
        app->ui,
        NULL,
        !ok            ? NULL :
        !app->decoded  ? "Trace check failed" :
        app->log->full ? "Trace full, stopped" :
                         "No data lost");
}

/* The trace comes first, for people. What a bug report needs follows it. */
static bool sniff_save_trace(SniffApp* app, Storage* storage, const char* name) {
    static const char* const stops[] = {"none", "requested", "full", "error"};
    const SniffCaptureStats* c = &app->raw_stats;
    const SniffPackedLiveStats* l = &app->packed_live;
    const SniffNativeStats* d = &app->native_stats;
    SniffFile file, *f = &file;
    char date[32];
    sniff_date(date, sizeof(date));
    sniff_file_open(f, storage, name, SNIFF_FILE_EXTENSION, app->workspace, true);
    sniff_print(
        f,
        "Filetype: Flipper NFC sniff\nVersion: 1\n"
        "# Made by NFC Sniff V" FAP_VERSION "\n"
        "Protocol: %s\nSaved: %s\nDuration ms: %lu\nData lost: %lu\nTraces: %u\n\n"
        "# R is the reader, T the tag, ! lost data. Start and end count half microseconds.\n"
        "# 00! has a wrong parity bit, 00 (7) only 7 bits, and ... means the rest is missing.\n"
        "# Trace   from |      Start |        End | Data\n",
        sniff_protocols[app->protocol].name,
        date,
        (unsigned long)l->elapsed_ms,
        (unsigned long)l->overruns,
        app->decoded ? app->log->count : 0U);
    if(app->decoded) sniff_print_trace(f, app->log);
    sniff_print(
        f,
        "\n# For bug reports\n"
        "Capture: complete=%u stop=%s error=%s steps=%u%u%u%u%u trace_full=%u\n"
        "Buffer: ring_bytes=%lu max_backlog_bytes=%lu backlog_limit_bytes=%lu overruns=%lu "
        "discarded_bytes=%llu last_cause=%u\n",
        c->complete,
        stops[l->stop_reason],
        c->error[0] ? c->error : "none",
        app->checks[0],
        app->checks[1],
        app->checks[2],
        app->checks[3],
        app->checks[4],
        app->log->full,
        (unsigned long)app->ring_samples,
        (unsigned long)l->max_backlog_bytes,
        (unsigned long)l->backlog_limit_bytes,
        (unsigned long)l->overruns,
        (unsigned long long)l->discarded_bytes,
        l->last_loss.cause); /* SniffPackedLossCause */
    sniff_print(
        f,
        "Decoder: decode_active_cycles=%llu ambiguous_bits=%lu reader_fallbacks=%lu "
        "card_fallbacks=%lu resync_waits=%lu\n"
        "Memory: heap_before=%lu block_before=%lu\n",
        (unsigned long long)l->active_decode_cycles,
        (unsigned long)d->ambiguous_bits,
        (unsigned long)d->reader_fallbacks,
        (unsigned long)d->card_fallbacks,
        (unsigned long)d->recovery_waits,
        (unsigned long)app->allocation.initial_heap,
        (unsigned long)app->allocation.initial_block);
    return sniff_file_close(f);
}

static bool sniff_save_raw(SniffApp* app, Storage* storage, const char* name) {
    const SniffCaptureStats* stats = &app->raw_stats;
    const SniffPackedStats* p = &app->packed_stats;
    const SniffPackedLiveStats* l = &app->packed_live;
    /* Fixed little-endian header, independent of struct padding or compiler ABI. */
    uint8_t header[128] = {'S', 'P', 'I', 'S'};
    const uint32_t words[] = {
        2U,
        sizeof(header),
        SNIFF_TIMER_HZ,
        SNIFF_PACKED_DIV,
        app->raw_count,
        app->raw_count * 8U,
        1U, /* first chronological sample in bit 7 */
        (uint32_t)stats->complete | ((uint32_t)stats->stopped << 1) |
            ((uint32_t)stats->stable << 2) | ((uint32_t)stats->guards << 3),
        stats->dma_flags,
        stats->high,
        stats->edges,
        stats->max_run,
        stats->remaining,
        p->elapsed_cycles,
        p->spi_status,
        p->capacity_bytes,
        0U, /* unused: was the length of a one-shot capture */
        p->transferred_bytes,
        p->drained_bytes,
        (uint32_t)p->spi_restored | ((uint32_t)p->dma_restored << 1) |
            ((uint32_t)p->pins_held << 2) | ((uint32_t)p->tim2_untouched << 3),
        0U,
        (uint32_t)l->produced_bytes,
        (uint32_t)(l->produced_bytes >> 32),
        (uint32_t)l->raw_start_sample,
        (uint32_t)(l->raw_start_sample >> 32),
        (uint32_t)l->discarded_bytes,
        (uint32_t)(l->discarded_bytes >> 32),
        l->overruns,
        1U | ((uint32_t)l->timeline_valid << 1) | ((uint32_t)(l->overruns != 0) << 2)};
    for(size_t i = 0; i < COUNT_OF(words); i++)
        sniff_put_u32(header + 4U + 4U * i, words[i]);
    SniffFile f;
    sniff_file_open(&f, storage, name, ".spis", app->workspace, true);
    f.ok = f.ok && storage_file_write(f.file, header, sizeof(header)) == sizeof(header) &&
           storage_file_write(f.file, app->raw + SNIFF_GUARD_SIZE, app->raw_count) ==
               app->raw_count;
    return sniff_file_close(&f);
}

/* Worker is serial: capture always releases NFC/SPI before a Save command.
 * Never touch the SD bus during the transparent or DMA window. */
static bool sniff_save(SniffApp* app) {
    const char* const name = app->name;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, APP_DATA_PATH(""));
    /* The raw samples are only the last quarter second, mostly silence after a
     * manual stop. Save them for debugging only: Settings > System > Debug. A
     * failed attempt has none, but its report is still evidence. */
    const bool save_raw = app->raw_count && furi_hal_rtc_is_flag_set(FuriHalRtcFlagDebug);
    const bool raw_ok = !save_raw || sniff_save_raw(app, storage, name);
    const bool report_ok = sniff_save_trace(app, storage, name);
    furi_record_close(RECORD_STORAGE);
    sniff_ui_message(
        app->ui,
        NULL,
        raw_ok && report_ok ? "Saved" :
        raw_ok              ? "Trace save failed" :
                              "Save failed");
    return raw_ok && report_ok;
}

/* The names borrow the ring, which holds nothing worth keeping once the user is back
 * in the menu. A stock file browser could run out of the little memory left. */
static void sniff_list(SniffApp* app, size_t selected) {
    char(*names)[SNIFF_NAME_BYTES] = (void*)app->raw;
    app->raw_count = 0;
    app->decoded = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const size_t count = sniff_file_list(storage, names, app->ring_samples / SNIFF_NAME_BYTES);
    furi_record_close(RECORD_STORAGE);
    sniff_ui_files(app->ui, names, count, selected);
}

static void sniff_open(SniffApp* app) {
    char name[SNIFF_NAME_BYTES];
    strlcpy(name, (const char*)app->raw + app->file * SNIFF_NAME_BYTES, sizeof(name));
    uint32_t count, ms;
    SniffFile f;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    sniff_file_open(&f, storage, name, SNIFF_FILE_EXTENSION, app->workspace, false);
    const SniffProtocol protocol = sniff_file_protocol(&f);
    sniff_file_close(&f);
    if(protocol != app->protocol) {
        const bool ready = sniff_use(app, protocol);
        if(app->raw) sniff_list(app, app->file); /* the names were in the old ring */
        if(!ready) {
            furi_record_close(RECORD_STORAGE);
            sniff_ui_message(app->ui, "Can't open", name);
            return;
        }
    }
    sniff_file_open(&f, storage, name, SNIFF_FILE_EXTENSION, app->workspace, false);
    const bool ok = sniff_file_read(&f, app->log, &count, &ms);
    sniff_file_close(&f);
    furi_record_close(RECORD_STORAGE);
    if(ok) {
        sniff_show_trace(app, app->log->count, ms, name);
        if(app->log->count != count) sniff_ui_message(app->ui, NULL, "Some frames are missing");
    } else {
        sniff_ui_trace(app->ui, NULL, "The file is damaged,\nor not a trace.");
        sniff_ui_message(app->ui, "Can't open", name);
    }
}

static int32_t sniff_worker(void* context) {
    SniffApp* app = context;
    SniffCommand command;
    while(furi_message_queue_get(app->commands, &command, FuriWaitForever) == FuriStatusOk) {
        if(command == SniffCommandQuit) break;
        if(command == SniffCommandList) {
            sniff_list(app, 0);
            sniff_ui_state(app->ui, SniffFiles);
            continue;
        }
        if(command == SniffCommandOpen) {
            sniff_open(app);
        } else if(command == SniffCommandSave) {
            if(sniff_save(app)) {
                sniff_ui_state(app->ui, SniffSaved);
                furi_delay_ms(1000);
            }
        } else {
            const bool ok = sniff_round_trip(app);
            sniff_finish_trace(app);
            /* If the plugin did not load, the reason is on the screen already. */
            if(app->protocol == app->wanted) sniff_show_result(app, ok);
            if(app->decoded) dolphin_deed(DolphinDeedNfcRead);
        }
        sniff_ui_state(app->ui, app->raw ? SniffDone : SniffLowMemory);
    }
    return 0;
}

/* UI thread. The UI allows one command at a time, so the queue never blocks. */
static void sniff_command(SniffApp* app, SniffCommand command) {
    furi_message_queue_put(app->commands, &command, FuriWaitForever);
}

static void sniff_action_record(void* context, SniffProtocol protocol) {
    SniffApp* app = context;
    app->wanted = protocol;
    atomic_store_explicit(&app->stop_requested, false, memory_order_relaxed);
    sniff_command(app, SniffCommandRecord);
}

static void sniff_action_stop(void* context) {
    SniffApp* app = context;
    atomic_store_explicit(&app->stop_requested, true, memory_order_relaxed);
}

static void sniff_action_suggest(void* context, char* name, size_t size) {
    UNUSED(context);
    sniff_date(name, size);
}

static void sniff_action_save(void* context, const char* name) {
    SniffApp* app = context;
    app->name = name;
    sniff_command(app, SniffCommandSave);
}

static void sniff_action_list(void* context) {
    sniff_command(context, SniffCommandList);
}

static void sniff_action_open(void* context, size_t file) {
    SniffApp* app = context;
    app->file = file;
    sniff_command(app, SniffCommandOpen);
}

int32_t sniff_app(void* context) {
    UNUSED(context);
    static const SniffUiActions actions = {
        .record = sniff_action_record,
        .stop = sniff_action_stop,
        .suggest = sniff_action_suggest,
        .save = sniff_action_save,
        .list = sniff_action_list,
        .open = sniff_action_open};
    SniffApp* app = malloc(sizeof(SniffApp));
    memset(app, 0, sizeof(SniffApp));
    atomic_init(&app->stop_requested, false);
    app->commands = furi_message_queue_alloc(2, sizeof(SniffCommand));
    app->ui = sniff_ui_alloc(&actions, app);
    app->worker = furi_thread_alloc_ex("NfcSniffWorker", 4096, sniff_worker, app);
    /* After the UI has its memory, before any input is handled. */
    sniff_load(app, SniffProtocol14443A);
    furi_thread_start(app->worker);

    sniff_ui_run(app->ui);

    /* Queue quit instead of killing the worker. Hardware cleanup must finish
     * before GUI/context/FAP code is freed. Pending commands run first. */
    sniff_action_stop(app);
    sniff_command(app, SniffCommandQuit);
    furi_thread_join(app->worker);
    furi_thread_free(app->worker);
    sniff_release(app); /* worker has stopped DMA and joined */
    sniff_ui_free(app->ui);
    furi_message_queue_free(app->commands);
    free(app);
    return 0;
}
