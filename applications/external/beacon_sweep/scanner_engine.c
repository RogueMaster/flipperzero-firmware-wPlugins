#include "scanner_engine.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_rtc.h>
#include <furi_hal_subghz.h>

#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/environment.h>
#include <lib/subghz/receiver.h>
#include <lib/subghz/subghz_protocol_registry.h>
#include <lib/subghz/subghz_worker.h>
#include <lib/subghz/protocols/base.h>

#include <stdio.h>
#include <string.h>

#define TAG                     "ScannerEngine"
#define FINDING_QUEUE_DEPTH     16
#define SCANNER_THREAD_STACK_SZ 4096

typedef struct {
    uint32_t frequency_hz;
    FuriHalSubGhzPreset preset;
    const char* mod_name;
} SubGhzTargetSpec;

static const SubGhzTargetSpec k_subghz_specs[ScanTargetCount] = {
    [ScanTargetSub315Am] = {315000000UL, FuriHalSubGhzPresetOok650Async, "AM650"},
    [ScanTargetSub433Am] = {433920000UL, FuriHalSubGhzPresetOok650Async, "AM650"},
    [ScanTargetSub433Fm] = {433920000UL, FuriHalSubGhzPreset2FSKDev476Async, "FM476"},
    [ScanTargetSub868Am] = {868350000UL, FuriHalSubGhzPresetOok650Async, "AM650"},
    [ScanTargetSub868Fm] = {868350000UL, FuriHalSubGhzPreset2FSKDev476Async, "FM476"},
    [ScanTargetSub915Fm] = {915000000UL, FuriHalSubGhzPreset2FSKDev476Async, "FM476"},
};

struct ScannerEngine {
    BeaconStore* store;
    BeaconLogger* logger;
    BeaconNotifier* notifier;
    FuriMutex* mutex;
    FuriMessageQueue* finding_queue;
    FuriThread* thread;

    BeaconSweepConfig config;
    volatile ScanState desired_state;
    volatile bool exit_requested;

    ScannerStatus status;

    const SubGhzDevice* subghz_device;
    SubGhzEnvironment* subghz_env;
    SubGhzReceiver* subghz_receiver;
    SubGhzWorker* subghz_worker;
    volatile ScanTargetId active_subghz_target;
    volatile int8_t cached_subghz_rssi;
    volatile uint32_t last_subghz_decode_tick;
    bool subghz_active;
};

static void scanner_process_finding(ScannerEngine* engine, BeaconFinding* finding) {
    uint32_t hit_count = 1;
    bool is_new = beacon_store_upsert(engine->store, finding, &hit_count);
    finding->hit_count = hit_count;

    BeaconSweepConfig cfg;
    scanner_engine_get_config(engine, &cfg);

    if(engine->notifier) {
        beacon_notifier_alert_finding(
            engine->notifier,
            finding,
            is_new,
            cfg.sound_enabled,
            cfg.repeat_sound_enabled,
            cfg.vibro_enabled);
    }

    if(engine->logger && (is_new || (hit_count % 5 == 0))) {
        beacon_logger_log_finding(engine->logger, finding);
    }
}

static void scanner_drain_queue(ScannerEngine* engine) {
    BeaconFinding queued;
    while(furi_message_queue_get(engine->finding_queue, &queued, 0) == FuriStatusOk) {
        scanner_process_finding(engine, &queued);
    }
}

/* ---------------- Sub-GHz Callbacks & Lifecycle ---------------- */

static void subghz_overrun_cb(void* context) {
    SubGhzReceiver* receiver = context;
    if(receiver) {
        subghz_receiver_reset(receiver);
    }
}

static void subghz_rx_decoded_cb(
    SubGhzReceiver* receiver,
    SubGhzProtocolDecoderBase* decoder_base,
    void* context) {
    UNUSED(receiver);
    ScannerEngine* engine = context;
    if(!engine || !decoder_base || !decoder_base->protocol) return;

    ScanTargetId tid = engine->active_subghz_target;
    if(tid >= ScanTargetCount) return;
    const SubGhzTargetSpec* spec = &k_subghz_specs[tid];

    const char* proto_name = decoder_base->protocol->name ? decoder_base->protocol->name :
                                                            "Unknown";
    uint8_t hash = subghz_protocol_decoder_base_get_hash_data(decoder_base);

    FuriString* decoded_str = furi_string_alloc();
    if(!decoded_str) return;
    subghz_protocol_decoder_base_get_string(decoder_base, decoded_str);
    const char* raw_text = furi_string_get_cstr(decoded_str);

    BeaconFinding finding;
    memset(&finding, 0, sizeof(finding));
    finding.frequency_hz = spec->frequency_hz;

    size_t j = 0;
    for(size_t i = 0; raw_text[i] != '\0' && (j + 1) < sizeof(finding.payload_summary); i++) {
        char c = raw_text[i];
        if(c == '\r') continue;
        if(c == '\n') {
            if(j > 0 && finding.payload_summary[j - 1] != ' ') {
                finding.payload_summary[j++] = ' ';
            }
        } else {
            finding.payload_summary[j++] = c;
        }
    }
    finding.payload_summary[j] = '\0';
    furi_string_free(decoded_str);

    uint32_t mhz = spec->frequency_hz / 1000000UL;
    uint32_t khz = (spec->frequency_hz % 1000000UL) / 10000UL;
    snprintf(
        finding.key,
        sizeof(finding.key),
        "SUB:%lu.%02lu:%s:%s:%02X",
        (unsigned long)mhz,
        (unsigned long)khz,
        spec->mod_name,
        proto_name,
        hash);

    strlcpy(finding.modulation, spec->mod_name, sizeof(finding.modulation));
    strlcpy(finding.protocol, proto_name, sizeof(finding.protocol));
    strlcpy(finding.label, proto_name, sizeof(finding.label));

    finding.raw_payload[0] = hash;
    finding.raw_payload_len = 1;

    int8_t rssi = engine->cached_subghz_rssi;
    finding.rssi_last = rssi;
    finding.rssi_best = rssi;
    furi_hal_rtc_get_datetime(&finding.last_seen);

    engine->last_subghz_decode_tick = furi_get_tick();
    furi_message_queue_put(engine->finding_queue, &finding, 0);
}

static void scanner_stop_subghz(ScannerEngine* engine) {
    if(!engine->subghz_active) return;

    if(engine->subghz_device) {
        subghz_devices_stop_async_rx(engine->subghz_device);
    }
    if(engine->subghz_worker) {
        if(subghz_worker_is_running(engine->subghz_worker)) {
            subghz_worker_stop(engine->subghz_worker);
        }
        subghz_worker_free(engine->subghz_worker);
        engine->subghz_worker = NULL;
    }
    if(engine->subghz_device) {
        subghz_devices_idle(engine->subghz_device);
        subghz_devices_sleep(engine->subghz_device);
    }
    if(engine->subghz_receiver) {
        subghz_receiver_free(engine->subghz_receiver);
        engine->subghz_receiver = NULL;
    }
    if(engine->subghz_env) {
        subghz_environment_free(engine->subghz_env);
        engine->subghz_env = NULL;
    }
    engine->subghz_active = false;
    FURI_LOG_I(TAG, "SubGHz band stopped");
}

static bool scanner_start_subghz(ScannerEngine* engine, ScanTargetId target) {
    if(target >= ScanTargetCount || !engine->subghz_device) return false;
    const SubGhzTargetSpec* spec = &k_subghz_specs[target];

    scanner_stop_subghz(engine);

    if(!subghz_devices_is_frequency_valid(engine->subghz_device, spec->frequency_hz)) {
        FURI_LOG_E(TAG, "Invalid SubGHz frequency: %lu", (unsigned long)spec->frequency_hz);
        return false;
    }

    subghz_devices_reset(engine->subghz_device);
    subghz_devices_load_preset(engine->subghz_device, spec->preset, NULL);
    subghz_devices_set_frequency(engine->subghz_device, spec->frequency_hz);
    subghz_devices_flush_rx(engine->subghz_device);

    engine->subghz_env = subghz_environment_alloc();
    subghz_environment_set_protocol_registry(engine->subghz_env, &subghz_protocol_registry);

    engine->subghz_receiver = subghz_receiver_alloc_init(engine->subghz_env);
    subghz_receiver_set_filter(engine->subghz_receiver, SubGhzProtocolFlag_Decodable);
    subghz_receiver_set_rx_callback(engine->subghz_receiver, subghz_rx_decoded_cb, engine);

    engine->subghz_worker = subghz_worker_alloc();
    subghz_worker_set_overrun_callback(engine->subghz_worker, subghz_overrun_cb);
    subghz_worker_set_pair_callback(
        engine->subghz_worker, (SubGhzWorkerPairCallback)subghz_receiver_decode);
    subghz_worker_set_context(engine->subghz_worker, engine->subghz_receiver);

    engine->active_subghz_target = target;
    engine->cached_subghz_rssi = -100;
    engine->last_subghz_decode_tick = 0;

    subghz_worker_start(engine->subghz_worker);
    subghz_devices_start_async_rx(
        engine->subghz_device, subghz_worker_rx_callback, engine->subghz_worker);

    engine->subghz_active = true;
    FURI_LOG_I(
        TAG, "SubGHz started: %lu Hz %s", (unsigned long)spec->frequency_hz, spec->mod_name);
    return true;
}

/* ---------------- Sweep Thread ---------------- */

static bool scanner_find_next_target(
    const BeaconSweepConfig* cfg,
    ScanTargetId current,
    ScanTargetId* out_next) {
    for(size_t step = 0; step < ScanTargetCount; step++) {
        ScanTargetId cand = (ScanTargetId)((current + step) % ScanTargetCount);
        if(cfg->target_enabled[cand]) {
            *out_next = cand;
            return true;
        }
    }
    return false;
}

static int32_t scanner_worker_thread(void* context) {
    ScannerEngine* engine = context;
    ScanTargetId next_search_start = ScanTargetSub433Am;

    /* Initialize internal CC1101 device once for the lifetime of the scanner thread.
     * Note: for cc1101_int, interconnect->begin is NULL so subghz_devices_begin()
     * returns false even though the internal radio is ready; do not abort on it. */
    subghz_devices_init();
    engine->subghz_device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(engine->subghz_device) {
        subghz_devices_begin(engine->subghz_device);
    } else {
        FURI_LOG_E(TAG, "Internal CC1101 device not found");
    }

    while(!engine->exit_requested) {
        scanner_drain_queue(engine);

        if(engine->desired_state != ScanStateRunning) {
            scanner_stop_subghz(engine);

            furi_mutex_acquire(engine->mutex, FuriWaitForever);
            engine->status.state = engine->desired_state;
            engine->status.dwell_remaining_sec = 0;
            furi_mutex_release(engine->mutex);

            if(engine->notifier) {
                beacon_notifier_set_scan_led(
                    engine->notifier, engine->desired_state, ScanTargetCount);
            }

            furi_delay_ms(50);
            continue;
        }

        BeaconSweepConfig cfg;
        scanner_engine_get_config(engine, &cfg);

        ScanTargetId target = ScanTargetSub433Am;
        if(!scanner_find_next_target(&cfg, next_search_start, &target)) {
            furi_mutex_acquire(engine->mutex, FuriWaitForever);
            engine->status.state = ScanStateRunning;
            engine->status.dwell_remaining_sec = 0;
            furi_mutex_release(engine->mutex);
            if(engine->notifier) {
                beacon_notifier_set_scan_led(engine->notifier, ScanStatePaused, ScanTargetCount);
            }
            furi_delay_ms(200);
            continue;
        }
        next_search_start = (ScanTargetId)((target + 1) % ScanTargetCount);

        uint32_t dwell_ms = (uint32_t)cfg.dwell_time_sec * 1000UL;
        if(dwell_ms < 1000UL) dwell_ms = 5000UL;

        furi_mutex_acquire(engine->mutex, FuriWaitForever);
        engine->status.state = ScanStateRunning;
        engine->status.current_target = target;
        engine->status.dwell_remaining_sec = cfg.dwell_time_sec;
        furi_mutex_release(engine->mutex);

        if(engine->notifier) {
            beacon_notifier_set_scan_led(engine->notifier, ScanStateRunning, target);
        }

        uint32_t start_tick = furi_get_tick();
        uint32_t last_raw_report_tick = 0;

        if(scanner_start_subghz(engine, target)) {
            const SubGhzTargetSpec* spec = &k_subghz_specs[target];

            while(!engine->exit_requested && engine->desired_state == ScanStateRunning) {
                scanner_drain_queue(engine);

                uint32_t elapsed_ms = furi_get_tick() - start_tick;
                if(elapsed_ms >= dwell_ms) break;

                float rssi_f = subghz_devices_get_rssi(engine->subghz_device);
                int8_t rssi = (int8_t)rssi_f;
                engine->cached_subghz_rssi = rssi;

                uint16_t rem_sec = (uint16_t)((dwell_ms - elapsed_ms + 999UL) / 1000UL);
                furi_mutex_acquire(engine->mutex, FuriWaitForever);
                engine->status.dwell_remaining_sec = rem_sec;
                engine->status.live_rssi = rssi;
                furi_mutex_release(engine->mutex);

                BeaconSweepConfig live_cfg;
                scanner_engine_get_config(engine, &live_cfg);
                if(!live_cfg.target_enabled[target]) break;
                dwell_ms = (uint32_t)live_cfg.dwell_time_sec * 1000UL;

                /* Record RAW/Unknown carrier burst if RSSI exceeds threshold without protocol decode */
                uint32_t now_tick = furi_get_tick();
                if(rssi >= live_cfg.subghz_raw_rssi_threshold &&
                   (now_tick - engine->last_subghz_decode_tick) > 800UL &&
                   (now_tick - last_raw_report_tick) > 1200UL) {
                    last_raw_report_tick = now_tick;

                    DateTime dt;
                    furi_hal_rtc_get_datetime(&dt);

                    BeaconFinding raw_f;
                    memset(&raw_f, 0, sizeof(raw_f));
                    raw_f.frequency_hz = spec->frequency_hz;
                    uint32_t mhz = spec->frequency_hz / 1000000UL;
                    uint32_t khz = (spec->frequency_hz % 1000000UL) / 10000UL;
                    snprintf(
                        raw_f.key,
                        sizeof(raw_f.key),
                        "SUB:%lu.%02lu:%s:RAW",
                        (unsigned long)mhz,
                        (unsigned long)khz,
                        spec->mod_name);
                    strlcpy(raw_f.modulation, spec->mod_name, sizeof(raw_f.modulation));
                    strlcpy(raw_f.protocol, "RAW/Unknown", sizeof(raw_f.protocol));
                    snprintf(raw_f.label, sizeof(raw_f.label), "RAW %s", spec->mod_name);
                    snprintf(
                        raw_f.payload_summary,
                        sizeof(raw_f.payload_summary),
                        "Carrier/pulses > %d dBm (unrecognized protocol)",
                        (int)live_cfg.subghz_raw_rssi_threshold);
                    raw_f.rssi_last = rssi;
                    raw_f.rssi_best = rssi;
                    raw_f.last_seen = dt;

                    scanner_process_finding(engine, &raw_f);
                }

                furi_delay_ms(15);
            }

            scanner_stop_subghz(engine);
            scanner_drain_queue(engine);
        } else {
            furi_delay_ms(200);
        }
    }

    scanner_stop_subghz(engine);
    scanner_drain_queue(engine);

    if(engine->subghz_device) {
        subghz_devices_end(engine->subghz_device);
        engine->subghz_device = NULL;
    }
    subghz_devices_deinit();
    return 0;
}

/* ---------------- Public API ---------------- */

ScannerEngine* scanner_engine_alloc(
    BeaconStore* store,
    BeaconLogger* logger,
    BeaconNotifier* notifier,
    const BeaconSweepConfig* initial_config) {
    ScannerEngine* engine = malloc(sizeof(ScannerEngine));
    furi_check(engine != NULL);
    memset(engine, 0, sizeof(ScannerEngine));

    engine->store = store;
    engine->logger = logger;
    engine->notifier = notifier;
    engine->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    furi_check(engine->mutex != NULL);

    engine->finding_queue = furi_message_queue_alloc(FINDING_QUEUE_DEPTH, sizeof(BeaconFinding));
    furi_check(engine->finding_queue != NULL);

    if(initial_config) {
        engine->config = *initial_config;
    } else {
        beacon_config_set_defaults(&engine->config);
    }

    engine->desired_state = ScanStateStopped;
    engine->status.state = ScanStateStopped;
    engine->status.current_target = ScanTargetSub433Am;
    engine->status.live_rssi = -110;
    engine->cached_subghz_rssi = -110;

    engine->thread = furi_thread_alloc_ex(
        "BeaconSweepEng", SCANNER_THREAD_STACK_SZ, scanner_worker_thread, engine);
    furi_thread_start(engine->thread);
    return engine;
}

void scanner_engine_free(ScannerEngine* engine) {
    if(!engine) return;
    engine->desired_state = ScanStateStopped;
    engine->exit_requested = true;

    if(engine->thread) {
        furi_thread_join(engine->thread);
        furi_thread_free(engine->thread);
        engine->thread = NULL;
    }
    if(engine->finding_queue) {
        furi_message_queue_free(engine->finding_queue);
        engine->finding_queue = NULL;
    }
    if(engine->mutex) {
        furi_mutex_free(engine->mutex);
    }
    free(engine);
}

void scanner_engine_start(ScannerEngine* engine) {
    if(!engine) return;
    engine->desired_state = ScanStateRunning;
}

void scanner_engine_pause(ScannerEngine* engine) {
    if(!engine) return;
    if(engine->desired_state == ScanStateRunning) {
        engine->desired_state = ScanStatePaused;
    }
}

void scanner_engine_resume(ScannerEngine* engine) {
    if(!engine) return;
    if(engine->desired_state == ScanStatePaused) {
        engine->desired_state = ScanStateRunning;
    }
}

void scanner_engine_stop(ScannerEngine* engine) {
    if(!engine) return;
    engine->desired_state = ScanStateStopped;
}

void scanner_engine_set_config(ScannerEngine* engine, const BeaconSweepConfig* config) {
    if(!engine || !config) return;
    furi_mutex_acquire(engine->mutex, FuriWaitForever);
    engine->config = *config;
    furi_mutex_release(engine->mutex);
}

void scanner_engine_get_config(ScannerEngine* engine, BeaconSweepConfig* out_config) {
    if(!engine || !out_config) return;
    furi_mutex_acquire(engine->mutex, FuriWaitForever);
    *out_config = engine->config;
    furi_mutex_release(engine->mutex);
}

void scanner_engine_get_status(ScannerEngine* engine, ScannerStatus* out_status) {
    if(!engine || !out_status) return;
    furi_mutex_acquire(engine->mutex, FuriWaitForever);
    *out_status = engine->status;
    furi_mutex_release(engine->mutex);
}
