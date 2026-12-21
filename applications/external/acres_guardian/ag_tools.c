// ACRES Guardian - built-in radio tools. Every tool here only listens.
// SPDX-License-Identifier: MIT
#include "acres_guardian.h"

#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <nfc/nfc.h>
#include <nfc/nfc_scanner.h>
#include <nfc/nfc_device.h>
#include <infrared/worker/infrared_worker.h>

#define AG_SUB_NOTICE_DBM (-70)
#define AG_SUB_ALERT_DBM  (-55)

static const char* ag_freq_text(uint32_t f, char* buf, size_t len) {
    snprintf(buf, len, "%lu.%02lu", f / 1000000, (f % 1000000) / 10000);
    return buf;
}

// ---------------------------------------------------------------- Sub-GHz
void ag_run_subghz(AgApp* app, uint32_t duration_ms, char* summary, uint8_t* level) {
    subghz_devices_init();
    const SubGhzDevice* dev = subghz_devices_get_by_name("cc1101_ext");
    bool ext = false;
    if(dev && subghz_devices_is_connect(dev)) {
        ext = true;
    } else {
        dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    }
    if(!dev) {
        ag_status(app, "Radio not available");
        if(summary) snprintf(summary, AG_LINE_LEN, "Sub-GHz: radio busy");
        subghz_devices_deinit();
        return;
    }
    subghz_devices_begin(dev);
    subghz_devices_reset(dev);
    subghz_devices_load_preset(dev, FuriHalSubGhzPresetOok650Async, NULL);

    with_view_model(
        app->tool_view,
        AgModel * m,
        {
            m->ext_radio = ext;
            for(size_t i = 0; i < AG_SUB_FREQS; i++) {
                m->rssi[i] = -127;
                m->peak[i] = -127;
            }
        },
        true);
    ag_status(app, ext ? "Listening (external radio)" : "Listening...");

    uint32_t start = furi_get_tick();
    int8_t session_best = -127;
    uint8_t session_idx = 0;
    uint32_t jam_passes = 0;
    bool jam_reported = false;
    char fbuf[16];
    char text[64];

    while(!app->stop && (duration_ms == 0 || furi_get_tick() - start < duration_ms)) {
        int8_t now[AG_SUB_FREQS];
        int8_t best = -127;
        uint8_t best_idx = 0;
        uint8_t strong = 0;
        for(size_t i = 0; i < AG_SUB_FREQS; i++) {
            now[i] = -127;
            if(!subghz_devices_is_frequency_valid(dev, ag_sub_freqs[i])) continue;
            subghz_devices_idle(dev);
            subghz_devices_set_frequency(dev, ag_sub_freqs[i]);
            subghz_devices_set_rx(dev);
            furi_delay_ms(3);
            float r = subghz_devices_get_rssi(dev);
            if(r < -127.0f) r = -127.0f;
            if(r > 0.0f) r = 0.0f;
            now[i] = (int8_t)r;
            if(now[i] > best) {
                best = now[i];
                best_idx = i;
            }
            if(now[i] > AG_SUB_NOTICE_DBM) strong++;
        }
        subghz_devices_idle(dev);

        // Many channels loud at once, for a long time, looks like a jammer.
        if(strong >= 5 && best > AG_SUB_ALERT_DBM) {
            jam_passes++;
        } else if(jam_passes > 0) {
            jam_passes--;
        }
        bool jamming = jam_passes > 25;
        if(jamming && !jam_reported) {
            jam_reported = true;
            ag_alert(app, 2, "Sub-GHz", "Possible jamming: many bands loud at once");
        }
        if(!jamming && jam_passes == 0) jam_reported = false;

        if(best > session_best) {
            session_best = best;
            session_idx = best_idx;
        }
        if(best > AG_SUB_ALERT_DBM && duration_ms == 0) {
            snprintf(
                text,
                sizeof(text),
                "Strong signal %s MHz %d dBm",
                ag_freq_text(ag_sub_freqs[best_idx], fbuf, sizeof(fbuf)),
                best);
            ag_alert(app, 1, "Sub-GHz", text);
        }

        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                for(size_t i = 0; i < AG_SUB_FREQS; i++) {
                    m->rssi[i] = now[i];
                    if(app->ok_pressed) m->peak[i] = now[i];
                    if(now[i] > m->peak[i]) {
                        m->peak[i] = now[i];
                    } else if(m->peak[i] > now[i]) {
                        m->peak[i]--;
                    }
                }
                m->best_rssi = best;
                m->best_idx = best_idx;
                m->jamming = jamming;
                m->level = jamming ?
                               2 :
                               (best > AG_SUB_ALERT_DBM ? 2 : (best > AG_SUB_NOTICE_DBM ? 1 : 0));
            },
            true);
        app->ok_pressed = false;
        furi_delay_ms(15);
    }

    subghz_devices_idle(dev);
    subghz_devices_sleep(dev);
    subghz_devices_end(dev);
    subghz_devices_deinit();

    if(summary) {
        if(jam_reported) {
            snprintf(summary, AG_LINE_LEN, "Sub-GHz: possible jamming!");
            *level = 2;
        } else if(session_best > AG_SUB_ALERT_DBM) {
            snprintf(
                summary,
                AG_LINE_LEN,
                "Sub-GHz: strong %s %ddBm",
                ag_freq_text(ag_sub_freqs[session_idx], fbuf, sizeof(fbuf)),
                session_best);
            *level = 2;
        } else if(session_best > AG_SUB_NOTICE_DBM) {
            snprintf(
                summary,
                AG_LINE_LEN,
                "Sub-GHz: some %s %ddBm",
                ag_freq_text(ag_sub_freqs[session_idx], fbuf, sizeof(fbuf)),
                session_best);
            *level = 1;
        } else {
            snprintf(summary, AG_LINE_LEN, "Sub-GHz: quiet, %u bands", (unsigned)AG_SUB_FREQS);
            *level = 0;
        }
        if(*level) ag_log(app, "Sweep", summary);
    }
}

// ---------------------------------------------------------------- NFC reader field
void ag_run_nfc_field(AgApp* app, uint32_t duration_ms, char* summary, uint8_t* level) {
    if(furi_hal_nfc_acquire() != FuriHalNfcErrorNone) {
        ag_status(app, "NFC is busy");
        if(summary) snprintf(summary, AG_LINE_LEN, "NFC reader: NFC busy");
        return;
    }
    furi_hal_nfc_low_power_mode_stop();
    furi_hal_nfc_field_detect_start();
    ag_status(app, "Listening for NFC readers");

    uint32_t start = furi_get_tick();
    uint32_t hits = 0;
    bool was = false;
    while(!app->stop && (duration_ms == 0 || furi_get_tick() - start < duration_ms)) {
        bool now = furi_hal_nfc_field_is_present();
        if(now && !was) {
            hits++;
            ag_alert(app, 1, "NFC", "13.56 MHz reader field detected");
        }
        was = now;
        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                m->field = now;
                m->count = hits;
                m->level = now ? 2 : 0;
            },
            true);
        furi_delay_ms(60);
    }

    furi_hal_nfc_field_detect_stop();
    furi_hal_nfc_low_power_mode_start();
    furi_hal_nfc_release();

    if(summary) {
        if(hits) {
            snprintf(summary, AG_LINE_LEN, "NFC reader: FIELD seen x%lu", hits);
            *level = 1;
        } else {
            snprintf(summary, AG_LINE_LEN, "NFC readers: none heard");
            *level = 0;
        }
    }
}

// ---------------------------------------------------------------- 125 kHz reader field
void ag_run_rfid_field(AgApp* app, uint32_t duration_ms, char* summary, uint8_t* level) {
    furi_hal_rfid_field_detect_start();
    ag_status(app, "Listening for 125 kHz readers");

    uint32_t start = furi_get_tick();
    uint32_t hits = 0;
    uint32_t last_freq = 0;
    bool was = false;
    while(!app->stop && (duration_ms == 0 || furi_get_tick() - start < duration_ms)) {
        uint32_t freq = 0;
        bool now = furi_hal_rfid_field_is_present(&freq);
        if(now) last_freq = freq;
        if(now && !was) {
            hits++;
            char text[48];
            snprintf(text, sizeof(text), "125 kHz reader field %lu Hz", freq);
            ag_alert(app, 1, "RFID", text);
        }
        was = now;
        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                m->field = now;
                m->field_freq = now ? freq : 0;
                m->count = hits;
                m->level = now ? 2 : 0;
            },
            true);
        furi_delay_ms(100);
    }
    furi_hal_rfid_field_detect_stop();

    if(summary) {
        if(hits) {
            snprintf(
                summary,
                AG_LINE_LEN,
                "125kHz: FIELD %lu.%luk",
                last_freq / 1000,
                (last_freq % 1000) / 100);
            *level = 1;
        } else {
            snprintf(summary, AG_LINE_LEN, "125kHz readers: none");
            *level = 0;
        }
    }
}

// ---------------------------------------------------------------- Infrared
static void ag_ir_callback(void* context, InfraredWorkerSignal* signal) {
    AgApp* app = context;
    if(infrared_worker_signal_is_decoded(signal)) {
        const InfraredMessage* msg = infrared_worker_get_decoded_signal(signal);
        snprintf(
            app->ir_text,
            sizeof(app->ir_text),
            "%s A:%lX C:%lX%s",
            infrared_get_protocol_name(msg->protocol),
            msg->address,
            msg->command,
            msg->repeat ? " R" : "");
    } else {
        snprintf(app->ir_text, sizeof(app->ir_text), "Unknown IR signal (raw)");
    }
    app->ir_count++;
    app->ir_new = true;
}

void ag_run_ir(AgApp* app, uint32_t duration_ms, char* summary, uint8_t* level) {
    app->ir_count = 0;
    app->ir_new = false;
    InfraredWorker* worker = infrared_worker_alloc();
    infrared_worker_rx_enable_signal_decoding(worker, true);
    infrared_worker_rx_enable_blink_on_receiving(worker, true);
    infrared_worker_rx_set_received_signal_callback(worker, ag_ir_callback, app);
    infrared_worker_rx_start(worker);
    ag_status(app, "Watching for IR signals");

    uint32_t start = furi_get_tick();
    while(!app->stop && (duration_ms == 0 || furi_get_tick() - start < duration_ms)) {
        if(app->ir_new) {
            app->ir_new = false;
            char line[AG_LINE_LEN];
            strlcpy(line, app->ir_text, sizeof(line));
            ag_push_line(app, line);
            ag_alert(app, 1, "IR", line);
            with_view_model(
                app->tool_view,
                AgModel * m,
                {
                    m->count = app->ir_count;
                    m->level = 1;
                },
                true);
        }
        furi_delay_ms(50);
    }
    infrared_worker_rx_stop(worker);
    infrared_worker_free(worker);

    if(summary) {
        if(app->ir_count) {
            snprintf(summary, AG_LINE_LEN, "IR: %lu signal(s) seen", app->ir_count);
            *level = 1;
        } else {
            snprintf(summary, AG_LINE_LEN, "Infrared: no remotes");
            *level = 0;
        }
    }
}

// ---------------------------------------------------------------- Check my NFC card (read-only)
#define AG_FLAG_NFC_FOUND (1 << 0)

static void ag_nfc_scanner_callback(NfcScannerEvent event, void* context) {
    AgApp* app = context;
    if(event.type == NfcScannerEventTypeDetected) {
        size_t n = event.data.protocol_num;
        if(n > 4) n = 4;
        for(size_t i = 0; i < n; i++) {
            app->nfc_protos[i] = event.data.protocols[i];
        }
        app->nfc_proto_num = n;
        furi_thread_flags_set(furi_thread_get_id(app->worker), AG_FLAG_NFC_FOUND);
    }
}

// A plain verdict for each card type, short enough for one line on the Flipper.
static const char* ag_nfc_verdict(const char* proto) {
    if(strstr(proto, "Classic")) return "Old type: easy to copy";
    if(strstr(proto, "Ultralight") || strstr(proto, "NTAG")) return "Simple tag: easy to copy";
    if(strstr(proto, "DESFire")) return "Strong security";
    if(strstr(proto, "Plus")) return "Better security";
    if(strstr(proto, "14443-4") || strstr(proto, "14443-3B")) return "Smart card: use a sleeve";
    if(strstr(proto, "FeliCa")) return "Transit/pay: use a sleeve";
    if(strstr(proto, "15693") || strstr(proto, "SLIX")) return "Library/ski tag";
    return "Readable: use a sleeve";
}

void ag_run_nfc_card(AgApp* app) {
    Nfc* nfc = nfc_alloc();
    char last[AG_LINE_LEN] = "";
    while(!app->stop) {
        NfcScanner* scanner = nfc_scanner_alloc(nfc);
        app->nfc_proto_num = 0;
        nfc_scanner_start(scanner, ag_nfc_scanner_callback, app);
        if(!last[0]) ag_status(app, "Hold your card to the back");
        bool found = false;
        // a card still on the back is read again within about 1.5 s; longer than that means it was taken away
        uint32_t start = furi_get_tick();
        while(!app->stop) {
            uint32_t flags = furi_thread_flags_wait(AG_FLAG_NFC_FOUND, FuriFlagWaitAny, 100);
            if(!(flags & FuriFlagError) && (flags & AG_FLAG_NFC_FOUND)) {
                found = true;
                break;
            }
            if(last[0] && furi_get_tick() - start > furi_ms_to_ticks(1500)) {
                last[0] = '\0'; // card removed: the next card counts as new
                ag_status(app, "Hold your next card");
            }
        }
        nfc_scanner_stop(scanner);
        nfc_scanner_free(scanner);
        if(!found) break;

        char line[AG_LINE_LEN];
        size_t pos = 0;
        line[0] = '\0';
        for(size_t i = 0; i < app->nfc_proto_num && pos < sizeof(line) - 1; i++) {
            pos += snprintf(
                line + pos,
                sizeof(line) - pos,
                "%s%s",
                i ? ", " : "",
                nfc_device_get_protocol_name((NfcProtocol)app->nfc_protos[i]));
        }
        if(last[0]) {
            // same card still on the back: nothing new
            ag_status(app, "Card done. Remove it");
            if(!ag_wait(app, 300)) break;
            continue;
        }
        strlcpy(last, line, sizeof(last));
        const char* verdict = ag_nfc_verdict(line);
        char shown[AG_LINE_LEN];
        snprintf(shown, sizeof(shown), "%s", line);
        ag_push_line(app, shown);
        ag_push_line(app, verdict);
        char text[80];
        snprintf(text, sizeof(text), "Card read: %s. %s", line, verdict);
        ag_alert(app, 1, "NFC card", text);
        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                m->count++;
                m->level = 1;
            },
            true);
        ag_status(app, "Card done. Remove it");
        if(!ag_wait(app, 300)) break;
    }
    nfc_free(nfc);
}

// ---------------------------------------------------------------- GPIO pin reader and 5V
static const GpioPin* const ag_pins[8] = {
    &gpio_ext_pa7,
    &gpio_ext_pa6,
    &gpio_ext_pa4,
    &gpio_ext_pb3,
    &gpio_ext_pb2,
    &gpio_ext_pc3,
    &gpio_ext_pc1,
    &gpio_ext_pc0,
};

void ag_run_gpio(AgApp* app) {
    bool otg_was_on = furi_hal_power_is_otg_enabled();
    for(size_t i = 0; i < 8; i++) {
        furi_hal_gpio_init(ag_pins[i], GpioModeInput, GpioPullDown, GpioSpeedLow);
    }
    ag_status(app, "OK: 5V on/off  Back: exit");
    while(!app->stop) {
        if(app->ok_pressed) {
            app->ok_pressed = false;
            if(furi_hal_power_is_otg_enabled()) {
                furi_hal_power_disable_otg();
            } else {
                furi_hal_power_enable_otg();
            }
        }
        uint8_t state = 0;
        for(size_t i = 0; i < 8; i++) {
            if(furi_hal_gpio_read(ag_pins[i])) state |= (1 << i);
        }
        bool otg = furi_hal_power_is_otg_enabled();
        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                m->pins = state;
                m->otg = otg;
            },
            true);
        furi_delay_ms(100);
    }
    for(size_t i = 0; i < 8; i++) {
        furi_hal_gpio_init_simple(ag_pins[i], GpioModeAnalog);
    }
    // Leave the 5V pin the way we found it
    bool otg_now = furi_hal_power_is_otg_enabled();
    if(otg_now && !otg_was_on) furi_hal_power_disable_otg();
    if(!otg_now && otg_was_on) furi_hal_power_enable_otg();
}

// ---------------------------------------------------------------- Bug Sweep: every band the radio can hear
// Steps through 300-348, 387-464 and 779-928 MHz in 0.5 MHz steps, over and over, and remembers
// which frequencies are on nearly all the time. A hidden audio bug or tracker that sends without stop
// looks like that. OK locks onto the strongest one for a hotter-colder search. Receive only.

static const uint16_t ag_bug_bands[3][2] = {{300, 348}, {387, 464}, {779, 928}};
#define AG_BUG_HEARD_DBM (-85)

static uint16_t ag_bug_count(void) {
    uint16_t n = 0;
    for(size_t b = 0; b < 3; b++)
        n += (ag_bug_bands[b][1] - ag_bug_bands[b][0]) * 2 + 1;
    return n;
}

static uint32_t ag_bug_freq(uint16_t bin) {
    for(size_t b = 0; b < 3; b++) {
        uint16_t span = (ag_bug_bands[b][1] - ag_bug_bands[b][0]) * 2 + 1;
        if(bin < span) return ag_bug_bands[b][0] * 1000000UL + bin * 500000UL;
        bin -= span;
    }
    return 0;
}

static const NotificationSequence ag_click = {
    &message_note_a6,
    &message_delay_10,
    &message_sound_off,
    NULL,
};

// What usually sends on a frequency where the user lives. Short words so they fit the Flipper's screen.
// Normal means fixed infrastructure that is on all day, like cell towers, so it never flashes ALERT.
static const char* ag_band_kind_eu(uint32_t k, bool* n) {
    if(k >= 7910 && k <= 8210) {
        *n = true;
        return "cell tower";
    }
    if(k >= 8320 && k <= 8620) return "phone sends";
    if(k >= 8630 && k <= 8700) return "868 device";
    if(k >= 8760 && k <= 9150) return "phone sends";
    if(k >= 4330 && k <= 4348) return "433 device";
    if(k >= 4460 && k <= 4462) return "PMR radio";
    if(k >= 3800 && k <= 4000) {
        *n = true;
        return "TETRA radio";
    }
    if(k >= 4300 && k < 4400) return "ham radio";
    return "";
}

const char* ag_band_kind(uint32_t f, bool* normal) {
    uint32_t k = f / 100000; // in 0.1 MHz
    bool n = false;
    const char* s = "";
    if(ag_region == AgRegionEurope) {
        s = ag_band_kind_eu(k, &n);
    } else if(k >= 8690 && k <= 8940) {
        s = "cell tower";
        n = true;
    } else if(k >= 8510 && k < 8690) {
        s = "radio tower";
        n = true;
    } else if(k >= 4060 && k < 4200) {
        s = "govt radio";
        n = true;
    } else if(k >= 7790 && k < 8490) {
        s = "phone sends";
    } else if(k >= 9020 && k <= 9280) {
        s = "meter/LoRa";
    } else if(k >= 4330 && k <= 4348) {
        s = "433 device";
    } else if(k >= 4500 && k <= 4700) {
        s = "2-way radio";
    } else if(k >= 4200 && k < 4500) {
        s = "ham radio";
    } else if(k >= 3000 && k <= 3480) {
        s = "remote band";
    }
    if(normal) *normal = n;
    return s;
}

typedef struct {
    int8_t alert_dbm;
    uint8_t known_n;
    uint32_t known_f[AG_KNOWN_MAX];
    uint8_t base_n;
    uint32_t base_f[AG_BASE_MAX];
} AgAlertCfg;

// alerts.txt, written by the phone: "alert_dbm=-65", one "known=885500000" line per signal marked as
// yours, and one "base=433920000" line per signal saved as normal for this place (the baseline)
static void ag_load_alert_cfg(AgApp* app, AgAlertCfg* cfg) {
    cfg->alert_dbm = -65;
    cfg->known_n = 0;
    cfg->base_n = 0;
    File* file = storage_file_alloc(app->storage);
    char* buf = malloc(1024);
    if(buf && storage_file_open(file, AG_ALERTS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint16_t len = storage_file_read(file, buf, 1023);
        buf[len] = 0;
        char* line = buf;
        while(line && *line) {
            char* next = strchr(line, '\n');
            if(next) *next++ = 0;
            if(strncmp(line, "alert_dbm=", 10) == 0) {
                int v = atoi(line + 10);
                if(v <= -30 && v >= -100) cfg->alert_dbm = (int8_t)v;
            } else if(strncmp(line, "known=", 6) == 0 && cfg->known_n < AG_KNOWN_MAX) {
                uint32_t f = (uint32_t)strtoul(line + 6, NULL, 10);
                if(f) cfg->known_f[cfg->known_n++] = f;
            } else if(strncmp(line, "base=", 5) == 0 && cfg->base_n < AG_BASE_MAX) {
                uint32_t f = (uint32_t)strtoul(line + 5, NULL, 10);
                if(f) cfg->base_f[cfg->base_n++] = f;
            }
            line = next;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    free(buf);
}

static bool ag_near_any(const uint32_t* list, uint8_t n, uint32_t f) {
    for(uint8_t i = 0; i < n; i++)
        if(list[i] + 1000000 > f && f + 1000000 > list[i]) return true;
    return false;
}

// 1 = marked as yours, 2 = usual here (in the saved baseline), 0 = neither
static uint8_t ag_cfg_mark(const AgAlertCfg* cfg, uint32_t f) {
    if(ag_near_any(cfg->known_f, cfg->known_n, f)) return 1;
    if(ag_near_any(cfg->base_f, cfg->base_n, f)) return 2;
    return 0;
}

static bool ag_is_known(const AgAlertCfg* cfg, uint32_t f) {
    return ag_cfg_mark(cfg, f) != 0;
}

static const char* ag_bug_near(int8_t r) {
    return r > -50 ? "right here" : r > -65 ? "close" : r > -78 ? "nearby" : "far";
}

// Like ag_alert, but never skipped: Sentry and Car Check can find two things within a few seconds.
static void ag_alert_always(AgApp* app, uint8_t level, const char* tool, const char* text) {
    app->last_alert = furi_get_tick();
    if(ag_alerts_mode == AgAlertsSilent) {
    } else if(level >= 2) {
        if(ag_alerts_mode == AgAlertsFull)
            notification_message(app->notif, &sequence_single_vibro);
        notification_message(app->notif, &sequence_blink_red_100);
    } else {
        notification_message(app->notif, &sequence_blink_blue_10);
    }
    ag_log(app, tool, text);
}

// Sentry mode learns the room first, then only speaks up about always-on signals that were not
// there while it learned. It uses the same receive-only sweep as Bug Sweep.
#define AG_SENTRY_LEARN  30
#define AG_SENTRY_STREAK 6

static void ag_bug_core(AgApp* app, bool sentry) {
    subghz_devices_init();
    const SubGhzDevice* dev = subghz_devices_get_by_name("cc1101_ext");
    bool ext = dev && subghz_devices_is_connect(dev);
    if(!ext) dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!dev) {
        ag_status(app, "Radio not available");
        subghz_devices_deinit();
        return;
    }
    const uint16_t bins = ag_bug_count();
    int8_t* peak = malloc(bins);
    uint8_t* hits = malloc(bins);
    if(!peak || !hits) {
        free(peak);
        free(hits);
        ag_status(app, "Not enough memory");
        subghz_devices_deinit();
        return;
    }
    memset(peak, -127, bins);
    memset(hits, 0, bins);
    uint8_t* learned = NULL;
    uint8_t* streak = NULL;
    if(sentry) {
        learned = malloc(bins);
        streak = malloc(bins);
        if(!learned || !streak) {
            free(learned);
            free(streak);
            free(peak);
            free(hits);
            ag_status(app, "Not enough memory");
            subghz_devices_deinit();
            return;
        }
        memset(learned, 0, bins);
        memset(streak, 0, bins);
    }
    uint16_t sentry_new = 0;
    uint32_t sentry_start = 0;
    subghz_devices_begin(dev);
    subghz_devices_reset(dev);
    subghz_devices_load_preset(dev, FuriHalSubGhzPresetOok650Async, NULL);
    with_view_model(
        app->tool_view,
        AgModel * m,
        {
            m->ext_radio = ext;
            m->bug_steps = bins;
            m->bug_now = -127;
            m->bug_peak = -127;
            m->sentry = sentry;
            m->sentry_new = 0;
        },
        true);
    AgAlertCfg cfg;
    ag_load_alert_cfg(app, &cfg);
    with_view_model(app->tool_view, AgModel * m, { m->bug_alert_dbm = cfg.alert_dbm; }, false);
    ag_status(app, sentry ? "Learning the room..." : "Sweeping 300-928 MHz...");
    if(sentry) ag_log(app, "Sentry", "Started. Learning the room for about a minute");

    uint16_t pass = 0;
    uint32_t logged[3] = {0, 0, 0};
    bool lock = false;
    uint32_t lock_f = 0;
    int16_t smooth = -127 * 4;
    uint32_t last_click = 0;
    char fbuf[16];
    char text[64];

    if(app->launch_bug_f) {
        // the phone's alert list asked to find this one: go straight to hotter-colder
        lock = true;
        lock_f = app->launch_bug_f;
        app->launch_bug_f = 0;
        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                m->bug_lock = true;
                m->bug_lock_f = lock_f;
                m->bug_peak = -127;
            },
            true);
        ag_status(app, "Walk around. OK=sweep");
    }

    while(!app->stop) {
        if(app->ok_pressed) {
            app->ok_pressed = false;
            if(lock) {
                lock = false;
                ag_status(app, "Sweeping 300-928 MHz...");
            } else {
                uint32_t f = 0;
                with_view_model(
                    app->tool_view,
                    AgModel * m,
                    { f = m->bug_top_n ? m->bug_top_f[0] : 0; },
                    false);
                if(f) {
                    lock = true;
                    lock_f = f;
                    smooth = -127 * 4;
                    with_view_model(app->tool_view, AgModel * m, { m->bug_peak = -127; }, false);
                    ag_status(app, "Walk around. OK=back");
                } else {
                    ag_status(app, "Nothing to locate yet");
                }
            }
            with_view_model(
                app->tool_view,
                AgModel * m,
                {
                    m->bug_lock = lock;
                    m->bug_lock_f = lock_f;
                },
                true);
        }

        if(lock) {
            subghz_devices_idle(dev);
            subghz_devices_set_frequency(dev, lock_f);
            subghz_devices_set_rx(dev);
            furi_delay_ms(20);
            float r = subghz_devices_get_rssi(dev);
            if(r < -127.0f) r = -127.0f;
            if(r > 0.0f) r = 0.0f;
            smooth = (smooth * 3) / 4 + (int16_t)r;
            int8_t now = (int8_t)(smooth / 4);
            with_view_model(
                app->tool_view,
                AgModel * m,
                {
                    m->bug_now = now;
                    if(now > m->bug_peak) m->bug_peak = now;
                    m->level = now > -55 ? 2 : (now > -75 ? 1 : 0);
                },
                true);
            // faster clicks as the signal gets stronger: about 1 s far away, 0.1 s right on top of it
            uint32_t gap = now > -40 ? 100 : (uint32_t)(100 + (-40 - now) * 15);
            if(gap > 1200) gap = 1200;
            if(furi_get_tick() - last_click > gap && now > -95) {
                last_click = furi_get_tick();
                if(ag_alerts_mode == AgAlertsFull) notification_message(app->notif, &ag_click);
            }
            continue;
        }

        // one full pass across every band
        int8_t best_now = -127;
        for(uint16_t i = 0; i < bins && !app->stop && !app->ok_pressed; i++) {
            uint32_t f = ag_bug_freq(i);
            if(!subghz_devices_is_frequency_valid(dev, f)) continue;
            subghz_devices_idle(dev);
            subghz_devices_set_frequency(dev, f);
            subghz_devices_set_rx(dev);
            furi_delay_ms(2);
            float r = subghz_devices_get_rssi(dev);
            if(r < -127.0f) r = -127.0f;
            if(r > 0.0f) r = 0.0f;
            int8_t v = (int8_t)r;
            if(v > peak[i]) peak[i] = v;
            if(v > AG_BUG_HEARD_DBM && hits[i] < 255) hits[i]++;
            if(streak)
                streak[i] = v > AG_BUG_HEARD_DBM ? (streak[i] < 255 ? streak[i] + 1 : 255) : 0;
            if(v > best_now) best_now = v;
        }
        subghz_devices_idle(dev);
        if(app->stop || app->ok_pressed) continue;
        if(pass < 255) pass++;

        if(sentry) {
            if(pass == AG_SENTRY_LEARN) {
                // everything that came and went while learning counts as this room's normal
                for(uint16_t i = 0; i < bins; i++)
                    if(hits[i] * 100 / pass >= 20)
                        for(int16_t d = -2; d <= 2; d++)
                            if((int16_t)i + d >= 0 && (int16_t)i + d < (int16_t)bins)
                                learned[i + d] = 1;
                sentry_start = furi_get_tick();
                ag_log(app, "Sentry", "Learned the room. Watching for anything new");
            } else if(pass > AG_SENTRY_LEARN) {
                for(uint16_t i = 0; i < bins; i++) {
                    if(learned[i] || streak[i] < AG_SENTRY_STREAK) continue;
                    uint32_t fi = ag_bug_freq(i);
                    bool normal = false;
                    const char* kind = ag_band_kind(fi, &normal);
                    for(int16_t d = -2; d <= 2; d++)
                        if((int16_t)i + d >= 0 && (int16_t)i + d < (int16_t)bins)
                            learned[i + d] = 1;
                    if(normal || ag_is_known(&cfg, fi)) continue;
                    if(sentry_new < 999) sentry_new++;
                    uint32_t mins = (furi_get_tick() - sentry_start) / furi_ms_to_ticks(60000);
                    snprintf(
                        text,
                        sizeof(text),
                        "New always-on signal %s MHz %d dBm (%s)%s%s after %lu min",
                        ag_freq_text(fi, fbuf, sizeof(fbuf)),
                        peak[i],
                        ag_bug_near(peak[i]),
                        kind[0] ? " " : "",
                        kind,
                        mins);
                    ag_alert_always(app, 2, "Sentry", text);
                }
            }
        }

        // the three frequencies that are on most of the time. Unknown ones rank above towers and
        // signals marked as yours, so a real find is never pushed off the screen by a cell tower.
        uint32_t top_f[3] = {0, 0, 0};
        int8_t top_r[3] = {-127, -127, -127};
        int16_t top_key[3] = {-999, -999, -999};
        uint8_t top_pct[3] = {0, 0, 0};
        uint8_t n = 0;
        if(pass >= 4) {
            for(uint16_t i = 0; i < bins; i++) {
                uint8_t pct = (uint8_t)((uint16_t)hits[i] * 100 / pass);
                if(pct < 70) continue;
                uint32_t fi = ag_bug_freq(i);
                bool normal = false;
                ag_band_kind(fi, &normal);
                int16_t key = peak[i] - ((normal || ag_is_known(&cfg, fi)) ? 60 : 0);
                // skip the neighbour of a frequency already counted (one signal spreads over two steps)
                bool near = false;
                for(uint8_t k = 0; k < n; k++)
                    if(top_f[k] + 1000000 > fi && fi + 1000000 > top_f[k]) {
                        near = true;
                        if(peak[i] > top_r[k]) {
                            top_r[k] = peak[i];
                            top_f[k] = fi;
                            top_key[k] = key;
                        }
                    }
                if(near) continue;
                uint8_t slot = n < 3 ? n : 3;
                for(uint8_t k = 0; k < n && k < 3; k++)
                    if(key > top_key[k]) {
                        slot = k;
                        break;
                    }
                if(slot >= 3) continue;
                for(int8_t k = 2; k > (int8_t)slot; k--) {
                    top_f[k] = top_f[k - 1];
                    top_r[k] = top_r[k - 1];
                    top_key[k] = top_key[k - 1];
                    top_pct[k] = top_pct[k - 1];
                }
                top_f[slot] = fi;
                top_r[slot] = peak[i];
                top_key[slot] = key;
                top_pct[slot] = pct;
                if(n < 3) n++;
            }
        }
        // ALERT only for signals that are not towers or yours and are stronger than the alert level
        uint8_t level = n ? 1 : 0;
        uint8_t mine[3] = {0, 0, 0};
        for(uint8_t k = 0; k < n; k++) {
            bool normal = false;
            const char* kind = ag_band_kind(top_f[k], &normal);
            mine[k] = ag_cfg_mark(&cfg, top_f[k]);
            bool watch = !normal && !mine[k];
            if(watch && top_r[k] > cfg.alert_dbm) level = 2;
            if(sentry) continue; // Sentry logs only what is new since it learned the room
            bool seen = false;
            for(uint8_t j = 0; j < 3; j++)
                if(logged[j] && logged[j] + 1000000 > top_f[k] && top_f[k] + 1000000 > logged[j])
                    seen = true;
            if(!seen && pass >= 8) {
                for(uint8_t j = 0; j < 3; j++)
                    if(!logged[j]) {
                        logged[j] = top_f[k];
                        break;
                    }
                snprintf(
                    text,
                    sizeof(text),
                    "Always-on signal %s MHz %d dBm (%s)%s%s",
                    ag_freq_text(top_f[k], fbuf, sizeof(fbuf)),
                    top_r[k],
                    ag_bug_near(top_r[k]),
                    mine[k] == 1 ? " yours" : (mine[k] == 2 ? " usual" : (kind[0] ? " " : "")),
                    mine[k] ? "" : kind);
                ag_alert(app, (watch && top_r[k] > cfg.alert_dbm) ? 2 : 1, "Bug Sweep", text);
            }
        }
        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                m->bug_pass = pass;
                m->bug_top_n = n;
                for(uint8_t k = 0; k < 3; k++) {
                    m->bug_top_f[k] = top_f[k];
                    m->bug_top_r[k] = top_r[k];
                    m->bug_top_pct[k] = top_pct[k];
                    m->bug_top_mine[k] = mine[k];
                }
                m->bug_now = best_now;
                m->level = sentry ? (sentry_new ? 2 : (pass > AG_SENTRY_LEARN ? 0 : 1)) : level;
                m->sentry_new = sentry_new;
            },
            true);
        if(sentry) {
            if(pass < AG_SENTRY_LEARN)
                ag_status(app, "Learning the room %u/%u", pass, AG_SENTRY_LEARN);
            else
                ag_status(
                    app,
                    "Watching %lu min. New: %u",
                    (furi_get_tick() - sentry_start) / furi_ms_to_ticks(60000),
                    sentry_new);
        } else if(pass >= 4)
            ag_status(app, n ? "OK=find the strongest" : "Quiet so far. Keep going");
    }
    subghz_devices_idle(dev);
    subghz_devices_sleep(dev);
    subghz_devices_end(dev);
    subghz_devices_deinit();
    free(peak);
    free(hits);
    free(learned);
    free(streak);
    if(sentry) {
        snprintf(text, sizeof(text), "Stopped. %u new signal(s) found", sentry_new);
        ag_log(app, "Sentry", text);
    }
}

void ag_run_bug(AgApp* app) {
    ag_bug_core(app, false);
}

void ag_run_sentry(AgApp* app) {
    ag_bug_core(app, true);
}

// ---------------------------------------------------------------- Car Check
// A GPS tracker hidden in a car reports its position over the cell network, so it sends short
// bursts in the bands phones send on (779-849 MHz here). With every phone in the car switched off
// or in airplane mode, nothing in the car should be sending, so a strong burst is worth a look.
// It only listens. It can't hear trackers that only log, or that send on bands the radio can't hear.

#define AG_CAR_LO        779
#define AG_CAR_HI        849
#define AG_CAR_BURST_DBM (-62)

void ag_run_car(AgApp* app) {
    subghz_devices_init();
    const SubGhzDevice* dev = subghz_devices_get_by_name("cc1101_ext");
    bool ext = dev && subghz_devices_is_connect(dev);
    if(!ext) dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!dev) {
        ag_status(app, "Radio not available");
        subghz_devices_deinit();
        return;
    }
    subghz_devices_begin(dev);
    subghz_devices_reset(dev);
    subghz_devices_load_preset(dev, FuriHalSubGhzPresetOok650Async, NULL);
    with_view_model(app->tool_view, AgModel * m, { m->ext_radio = ext; }, true);
    ag_push_line(app, "Turn off every phone in");
    ag_push_line(app, "the car, or airplane mode.");
    ag_push_line(app, "Listen 10 min, then drive.");
    ag_status(app, "Listening 779-849 MHz");
    ag_log(app, "Car check", "Started. Listening for cell bursts with phones off");

    const uint16_t bins = (AG_CAR_HI - AG_CAR_LO) * 2 + 1;
    uint32_t start = furi_get_tick();
    uint32_t last_burst = 0;
    uint32_t bursts = 0;
    char fbuf[16];
    char line[AG_LINE_LEN];
    char text[80];
    while(!app->stop) {
        if(app->ok_pressed) {
            app->ok_pressed = false;
            bursts = 0;
            start = furi_get_tick();
            with_view_model(
                app->tool_view,
                AgModel * m,
                {
                    m->count = 0;
                    m->line_count = 0;
                    m->level = 0;
                },
                true);
            ag_status(app, "Started over");
        }
        int8_t best = -127;
        uint32_t best_f = 0;
        for(uint16_t i = 0; i < bins && !app->stop && !app->ok_pressed; i++) {
            uint32_t f = AG_CAR_LO * 1000000UL + i * 500000UL;
            if(!subghz_devices_is_frequency_valid(dev, f)) continue;
            subghz_devices_idle(dev);
            subghz_devices_set_frequency(dev, f);
            subghz_devices_set_rx(dev);
            furi_delay_ms(2);
            float r = subghz_devices_get_rssi(dev);
            if(r < -127.0f) r = -127.0f;
            if(r > 0.0f) r = 0.0f;
            if((int8_t)r > best) {
                best = (int8_t)r;
                best_f = f;
            }
        }
        subghz_devices_idle(dev);
        uint32_t secs = (furi_get_tick() - start) / furi_ms_to_ticks(1000);
        if(best > AG_CAR_BURST_DBM && furi_get_tick() - last_burst > furi_ms_to_ticks(2000)) {
            last_burst = furi_get_tick();
            bursts++;
            snprintf(
                line,
                sizeof(line),
                "%lu:%02lu %s MHz %d",
                secs / 60,
                secs % 60,
                ag_freq_text(best_f, fbuf, sizeof(fbuf)),
                best);
            ag_push_line(app, line);
            snprintf(
                text,
                sizeof(text),
                "Burst %s MHz %d dBm (%s) at %lu:%02lu with phones off",
                ag_freq_text(best_f, fbuf, sizeof(fbuf)),
                best,
                ag_bug_near(best),
                secs / 60,
                secs % 60);
            ag_alert_always(app, bursts >= 3 ? 2 : 1, "Car check", text);
            with_view_model(
                app->tool_view,
                AgModel * m,
                {
                    m->count = bursts;
                    m->level = bursts >= 3 ? 2 : 1;
                },
                true);
        }
        if(bursts >= 3)
            ag_status(app, "Something sends. Check the car");
        else if(bursts)
            ag_status(app, "%lu burst(s). A phone still on?", bursts);
        else
            ag_status(app, "Quiet %lu:%02lu so far", secs / 60, secs % 60);
    }
    subghz_devices_idle(dev);
    subghz_devices_sleep(dev);
    subghz_devices_end(dev);
    subghz_devices_deinit();
    snprintf(text, sizeof(text), "Stopped. %lu burst(s) heard", bursts);
    ag_log(app, "Car check", text);
}

// ---------------------------------------------------------------- Sleeve Test
// Reads your own card with nothing around it, then again inside the sleeve or wallet. If the card
// can still be read through the sleeve, the sleeve doesn't block. Read only, like Check My NFC Card.

// true when a card answers within timeout_ms
static bool ag_nfc_seen(AgApp* app, Nfc* nfc, uint32_t timeout_ms) {
    NfcScanner* scanner = nfc_scanner_alloc(nfc);
    app->nfc_proto_num = 0;
    furi_thread_flags_clear(AG_FLAG_NFC_FOUND);
    nfc_scanner_start(scanner, ag_nfc_scanner_callback, app);
    bool found = false;
    uint32_t start = furi_get_tick();
    while(!app->stop && furi_get_tick() - start < furi_ms_to_ticks(timeout_ms)) {
        uint32_t flags = furi_thread_flags_wait(AG_FLAG_NFC_FOUND, FuriFlagWaitAny, 100);
        if(!(flags & FuriFlagError) && (flags & AG_FLAG_NFC_FOUND)) {
            found = true;
            break;
        }
    }
    nfc_scanner_stop(scanner);
    nfc_scanner_free(scanner);
    return found;
}

static bool ag_wait_ok(AgApp* app) {
    app->ok_pressed = false;
    while(!app->stop && !app->ok_pressed)
        furi_delay_ms(50);
    app->ok_pressed = false;
    return !app->stop;
}

void ag_run_sleeve(AgApp* app) {
    Nfc* nfc = nfc_alloc();
    char text[80];
    while(!app->stop) {
        ag_status(app, "1. Hold card, no sleeve");
        bool bare = false;
        while(!app->stop && !bare)
            bare = ag_nfc_seen(app, nfc, 1000);
        if(!bare) break;
        const char* proto = app->nfc_proto_num ?
                                nfc_device_get_protocol_name((NfcProtocol)app->nfc_protos[0]) :
                                "card";
        char line[AG_LINE_LEN];
        snprintf(line, sizeof(line), "Card: %s", proto);
        ag_push_line(app, line);
        notification_message(app->notif, &sequence_blink_blue_10);
        ag_status(app, "2. Take the card away");
        // wait until the card stops answering for 1.5 s
        while(!app->stop && ag_nfc_seen(app, nfc, 1500)) {
        }
        if(app->stop) break;
        ag_status(app, "3. Card in sleeve? Press OK");
        if(!ag_wait_ok(app)) break;
        bool through = false;
        for(uint8_t s = 10; s > 0 && !app->stop && !through; s--) {
            ag_status(app, "Hold it there... %u s", s);
            through = ag_nfc_seen(app, nfc, 1000);
        }
        if(app->stop) break;
        if(through) {
            ag_push_line(app, "READ through sleeve: no block");
            snprintf(
                text,
                sizeof(text),
                "Sleeve test: %s was read through the sleeve. It does not block",
                proto);
            ag_alert_always(app, 2, "Sleeve test", text);
        } else {
            ag_push_line(app, "No read in 10 s: it blocks");
            snprintf(
                text,
                sizeof(text),
                "Sleeve test: %s could not be read in the sleeve. It blocks",
                proto);
            ag_alert_always(app, 1, "Sleeve test", text);
        }
        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                m->count++;
                m->level = through ? 2 : 1;
            },
            true);
        // take the card out of range before the next try
        while(!app->stop && ag_nfc_seen(app, nfc, 1500)) {
        }
        ag_status(app, through ? "Sleeve leaks. OK=test again" : "Sleeve OK. OK=test again");
        if(!ag_wait_ok(app)) break;
    }
    nfc_free(nfc);
}

// ---------------------------------------------------------------- Spectrum
// One picture of every band the radio can hear, refreshed about once a second. Each screen column
// is the strongest reading in its slice. The phone reads spectrum.txt to draw a bigger, scrolling
// view. Receive only.

static void ag_spectrum_save(AgApp* app, const int8_t* now, uint16_t pass) {
    char* buf = malloc(AG_SPEC_COLS * 5 + 96);
    if(!buf) return;
    size_t pos = snprintf(
        buf, 96, "pass=%u\nbands=300-348,387-464,779-928\ncols=%u\ndata=", pass, AG_SPEC_COLS);
    for(uint16_t c = 0; c < AG_SPEC_COLS; c++)
        pos += snprintf(buf + pos, 6, "%s%d", c ? "," : "", now[c]);
    buf[pos++] = '\n';
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, AG_SPECTRUM_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(file, buf, pos);
    storage_file_close(file);
    storage_file_free(file);
    free(buf);
}

void ag_run_spectrum(AgApp* app) {
    subghz_devices_init();
    const SubGhzDevice* dev = subghz_devices_get_by_name("cc1101_ext");
    bool ext = dev && subghz_devices_is_connect(dev);
    if(!ext) dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!dev) {
        ag_status(app, "Radio not available");
        subghz_devices_deinit();
        return;
    }
    subghz_devices_begin(dev);
    subghz_devices_reset(dev);
    subghz_devices_load_preset(dev, FuriHalSubGhzPresetOok650Async, NULL);
    const uint16_t bins = ag_bug_count();
    int8_t now[AG_SPEC_COLS];
    with_view_model(
        app->tool_view,
        AgModel * m,
        {
            m->ext_radio = ext;
            memset(m->spec, -127, AG_SPEC_COLS);
            memset(m->spec_peak, -127, AG_SPEC_COLS);
        },
        true);
    ag_status(app, "Reading every band...");
    uint16_t pass = 0;
    char fbuf[16];
    while(!app->stop) {
        if(app->ok_pressed) {
            app->ok_pressed = false;
            with_view_model(
                app->tool_view, AgModel * m, { memset(m->spec_peak, -127, AG_SPEC_COLS); }, true);
        }
        memset(now, -127, sizeof(now));
        int8_t best = -127;
        uint32_t best_f = 0;
        for(uint16_t i = 0; i < bins && !app->stop; i++) {
            uint32_t f = ag_bug_freq(i);
            if(!subghz_devices_is_frequency_valid(dev, f)) continue;
            subghz_devices_idle(dev);
            subghz_devices_set_frequency(dev, f);
            subghz_devices_set_rx(dev);
            furi_delay_ms(2);
            float r = subghz_devices_get_rssi(dev);
            if(r < -127.0f) r = -127.0f;
            if(r > 0.0f) r = 0.0f;
            uint16_t c = (uint32_t)i * AG_SPEC_COLS / bins;
            if((int8_t)r > now[c]) now[c] = (int8_t)r;
            if((int8_t)r > best) {
                best = (int8_t)r;
                best_f = f;
            }
        }
        subghz_devices_idle(dev);
        if(app->stop) break;
        if(pass < 65535) pass++;
        with_view_model(
            app->tool_view,
            AgModel * m,
            {
                for(uint16_t c = 0; c < AG_SPEC_COLS; c++) {
                    m->spec[c] = now[c];
                    if(now[c] > m->spec_peak[c]) m->spec_peak[c] = now[c];
                }
                m->level = 0;
            },
            true);
        ag_spectrum_save(app, now, pass);
        ag_status(app, "Top %s MHz %d dBm", ag_freq_text(best_f, fbuf, sizeof(fbuf)), best);
    }
    subghz_devices_idle(dev);
    subghz_devices_sleep(dev);
    subghz_devices_end(dev);
    subghz_devices_deinit();
}
