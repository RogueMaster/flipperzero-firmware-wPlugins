#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_serial.h>
#include <furi_hal_serial_control.h>
#include <furi_hal_speaker.h>
#include <gui/gui.h>
#include <input/input.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/devices/devices.h>
#include <notification/notification_messages.h>
#include <power/power_service/power.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GHOSTWATCH_BAUD 115200
#define RX_BUF_SIZE     1024
#define CSI_SPARK_LEN   116
#define ED_CH_COUNT     16
#define SKY_MAX_SATS    10
#define SUBGHZ_BANDS    4
#define CTRL_ITEM_COUNT 9

typedef enum {
    PAGE_SENTINEL = 0,
    PAGE_SPECTRUM = 1,
    PAGE_SKYPLOT = 2,
    PAGE_TRIBAND = 3,
    PAGE_CSI = 4,
    PAGE_FOXHUNT = 5,
    PAGE_CONTROL = 6,
    PAGE_COUNT = 7,
} GhostWatchPage;

typedef struct {
    char constell;
    uint8_t prn;
    int8_t el;
    uint16_t az;
    int8_t snr;
} SkySat;

typedef struct {
    bool connected;
    uint32_t last_rx_tick;
    char last_raw[28];

    /* Core $SS telemetry */
    uint8_t level;
    uint8_t score;
    uint32_t flags;
    uint8_t sats;
    int16_t snr_x10;
    uint8_t wifi_cnt;
    uint8_t i154_cnt;
    uint8_t ble_cnt;
    uint8_t drone_cnt;
    uint8_t shadow_cnt;
    uint8_t csi_mot;
    uint8_t csi_alert;
    uint8_t jacc_pct;
    int32_t disp_m;
    int16_t ed_delta_x10;
    char sim_mode[16];
    uint8_t ap_on;
    char led_mode[12];
    char top_drone_id[24];
    int32_t top_drone_dist;
    char summary[64];

    /* Live 16-ch 2.4 GHz ED spectrum ($ED / $EB) */
    int8_t ed_dbm[ED_CH_COUNT];
    int8_t ed_base[ED_CH_COUNT];
    bool ed_valid;

    /* Live Mini Polar GNSS Skyplot ($SK) */
    SkySat sky_sats[SKY_MAX_SATS];
    uint8_t sky_cnt;

    /* v3.0 Extension ($EX / $FX): RF Zones, CSI Sentry, Cams & Foxhunt */
    char zone_name[16];
    uint8_t zone_pct;
    uint8_t zone_conflict;
    uint8_t zone_saved_cnt;
    uint8_t sentry_state; /* 0=disarmed, 1..5=arming, 10=armed, 11=BREACH */
    uint16_t breach_cnt;
    uint8_t cam_suspects;
    uint8_t top_cam_score;
    uint8_t fox_active;
    int8_t fox_rssi;
    int8_t fox_peak;
    uint16_t fox_pps;
    char fox_label[16];
    char fox_mac[20];

    /* Flipper internal CC1101 Sub-GHz Tri-Band monitor */
    bool subghz_enabled;
    bool subghz_ready;
    int8_t subghz_rssi[SUBGHZ_BANDS];
    int8_t subghz_base[SUBGHZ_BANDS];
    uint8_t subghz_sweeps;
    int8_t subghz_peak_dbm;
    uint8_t subghz_peak_idx;
    int8_t subghz_max_delta;

    /* CSI Sparkline */
    uint8_t csi_hist[CSI_SPARK_LEN];
    uint8_t csi_hist_len;
} GhostWatchState;

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* event_queue;
    FuriStreamBuffer* rx_stream;
    FuriHalSerialHandle* serial;
    FuriHalSerialId serial_id;
    FuriThread* rx_thread;
    NotificationApp* notifications;
    Power* power;
    bool otg_was_on;
    Gui* gui;
    ViewPort* view_port;
    const SubGhzDevice* subghz_dev;

    volatile bool running;
    volatile uint32_t rx_bytes_total;
    GhostWatchPage page;
    uint8_t ctrl_cursor;
    uint8_t prev_level;
    uint16_t prev_breach_cnt;
    bool geiger_audio;
    uint32_t last_geiger_tick;
    uint32_t last_subghz_tick;
    GhostWatchState st;
} GhostWatchApp;

static const uint32_t k_subghz_freqs[SUBGHZ_BANDS] =
    {315000000U, 433920000U, 868350000U, 915000000U};
static const char* k_subghz_labels[SUBGHZ_BANDS] = {"315", "433", "868", "915"};

/* 36-step integer sin table (deg/10, scaled by 100) for zero-float polar skyplot */
static const int8_t k_sin10[36] = {0,   17,  34,  50,   64,  77,  87,  94,  98,  100, 98,  94,
                                   87,  77,  64,  50,   34,  17,  0,   -17, -34, -50, -64, -77,
                                   -87, -94, -98, -100, -98, -94, -87, -77, -64, -50, -34, -17};

static const char* level_str(uint8_t lvl) {
    switch(lvl) {
    case 0:
        return "NOMINAL";
    case 1:
        return "ADVISORY";
    case 2:
        return "WARNING";
    case 3:
        return "CRITICAL";
    default:
        return "UNKNOWN";
    }
}

static const char* serial_id_name(FuriHalSerialId id) {
    return (id == FuriHalSerialIdUsart) ? "USART 13/14" : "LPUART 15/16";
}

static void uart_send_cmd(GhostWatchApp* app, const char* cmd) {
    if(!app->serial || !cmd) return;
    furi_hal_serial_tx(app->serial, (const uint8_t*)cmd, strlen(cmd));
}

static void serial_rx_cb(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* ctx) {
    GhostWatchApp* app = ctx;
    if(event & FuriHalSerialRxEventData) {
        uint8_t byte = furi_hal_serial_async_rx(handle);
        furi_stream_buffer_send(app->rx_stream, &byte, 1, 0);
    }
}

static void serial_close(GhostWatchApp* app) {
    if(app->serial) {
        furi_hal_serial_async_rx_stop(app->serial);
        furi_hal_serial_deinit(app->serial);
        furi_hal_serial_control_release(app->serial);
        app->serial = NULL;
    }
}

static bool serial_open(GhostWatchApp* app, FuriHalSerialId id) {
    serial_close(app);
    app->serial_id = id;
    app->serial = furi_hal_serial_control_acquire(id);
    if(!app->serial) return false;
    furi_hal_serial_init(app->serial, GHOSTWATCH_BAUD);
    furi_hal_serial_async_rx_start(app->serial, serial_rx_cb, app, false);
    return true;
}

static int split_csv(char* str, char* fields[], int max_f) {
    int nf = 0;
    char* p = str;
    while(nf < max_f) {
        fields[nf++] = p;
        char* c = strchr(p, ',');
        if(!c) break;
        *c = '\0';
        p = c + 1;
    }
    return nf;
}

static void parse_line(GhostWatchApp* app, char* line) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    strncpy(app->st.last_raw, line, sizeof(app->st.last_raw) - 1);
    app->st.last_raw[sizeof(app->st.last_raw) - 1] = '\0';
    furi_mutex_release(app->mutex);

    char* tag = NULL;

    /* 1. Core $SS frame */
    if((tag = strstr(line, "$SS,")) != NULL) {
        char* fields[22] = {0};
        int nf = split_csv(tag + 4, fields, 22);
        if(nf < 18) return;

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        GhostWatchState* s = &app->st;
        s->connected = true;
        s->last_rx_tick = furi_get_tick();
        s->level = (uint8_t)atoi(fields[0]);
        s->score = (uint8_t)atoi(fields[1]);
        s->flags = (uint32_t)strtoul(fields[2], NULL, 16);
        s->sats = (uint8_t)atoi(fields[3]);
        s->snr_x10 = (int16_t)atoi(fields[4]);
        s->wifi_cnt = (uint8_t)atoi(fields[5]);
        s->i154_cnt = (uint8_t)atoi(fields[6]);
        s->ble_cnt = (uint8_t)atoi(fields[7]);
        s->drone_cnt = (uint8_t)atoi(fields[8]);
        s->shadow_cnt = (uint8_t)atoi(fields[9]);
        s->csi_mot = (uint8_t)atoi(fields[10]);
        s->csi_alert = (uint8_t)atoi(fields[11]);
        s->jacc_pct = (uint8_t)atoi(fields[12]);
        s->disp_m = (int32_t)strtol(fields[13], NULL, 10);
        s->ed_delta_x10 = (int16_t)atoi(fields[14]);
        strncpy(s->sim_mode, fields[15], sizeof(s->sim_mode) - 1);
        s->ap_on = (uint8_t)atoi(fields[16]);
        strncpy(s->led_mode, fields[17], sizeof(s->led_mode) - 1);
        if(nf >= 19) strncpy(s->top_drone_id, fields[18], sizeof(s->top_drone_id) - 1);
        if(nf >= 20) s->top_drone_dist = (int32_t)strtol(fields[19], NULL, 10);
        if(nf >= 21) strncpy(s->summary, fields[20], sizeof(s->summary) - 1);

        if(s->csi_hist_len < CSI_SPARK_LEN) {
            s->csi_hist[s->csi_hist_len++] = s->csi_mot;
        } else {
            memmove(&s->csi_hist[0], &s->csi_hist[1], CSI_SPARK_LEN - 1);
            s->csi_hist[CSI_SPARK_LEN - 1] = s->csi_mot;
        }

        bool trigger_crit = (s->level >= 3 && app->prev_level < 3);
        app->prev_level = s->level;
        furi_mutex_release(app->mutex);

        if(trigger_crit && app->notifications) {
            notification_message(app->notifications, &sequence_single_vibro);
            notification_message(app->notifications, &sequence_blink_red_100);
        }
        view_port_update(app->view_port);
        return;
    }

    /* 2. 16-ch 2.4 GHz ED live spectrum ($ED) */
    if((tag = strstr(line, "$ED,")) != NULL) {
        char* f[ED_CH_COUNT] = {0};
        int nf = split_csv(tag + 4, f, ED_CH_COUNT);
        if(nf == ED_CH_COUNT) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            for(int i = 0; i < ED_CH_COUNT; i++) {
                app->st.ed_dbm[i] = (int8_t)atoi(f[i]);
            }
            app->st.ed_valid = true;
            furi_mutex_release(app->mutex);
        }
        return;
    }

    /* 3. 16-ch 2.4 GHz ED baseline ($EB) */
    if((tag = strstr(line, "$EB,")) != NULL) {
        char* f[ED_CH_COUNT] = {0};
        int nf = split_csv(tag + 4, f, ED_CH_COUNT);
        if(nf == ED_CH_COUNT) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            for(int i = 0; i < ED_CH_COUNT; i++) {
                app->st.ed_base[i] = (int8_t)atoi(f[i]);
            }
            furi_mutex_release(app->mutex);
        }
        return;
    }

    /* 4. Visible satellites for mini polar skyplot ($SK) */
    if((tag = strstr(line, "$SK,")) != NULL) {
        char* f[SKY_MAX_SATS + 2] = {0};
        int nf = split_csv(tag + 4, f, SKY_MAX_SATS + 2);
        if(nf >= 1) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            uint8_t cnt = 0;
            for(int i = 1; i < nf && cnt < SKY_MAX_SATS; i++) {
                char ct = '?';
                int prn = 0, el = -1, az = 0, snr = 0;
                if(sscanf(f[i], "%c:%d:%d:%d:%d", &ct, &prn, &el, &az, &snr) == 5 && el >= 0) {
                    app->st.sky_sats[cnt].constell = ct;
                    app->st.sky_sats[cnt].prn = (uint8_t)prn;
                    app->st.sky_sats[cnt].el = (int8_t)el;
                    app->st.sky_sats[cnt].az = (uint16_t)(az % 360);
                    app->st.sky_sats[cnt].snr = (int8_t)snr;
                    cnt++;
                }
            }
            app->st.sky_cnt = cnt;
            furi_mutex_release(app->mutex);
        }
        return;
    }

    /* 5. v3.0 Extension ($EX): Zones, CSI Sentry, Cams, Foxhunt */
    if((tag = strstr(line, "$EX,")) != NULL) {
        char* f[16] = {0};
        int nf = split_csv(tag + 4, f, 16);
        if(nf >= 13) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            GhostWatchState* s = &app->st;
            strncpy(s->zone_name, f[0], sizeof(s->zone_name) - 1);
            s->zone_name[sizeof(s->zone_name) - 1] = '\0';
            s->zone_pct = (uint8_t)atoi(f[1]);
            s->zone_conflict = (uint8_t)atoi(f[2]);
            s->sentry_state = (uint8_t)atoi(f[3]);
            s->breach_cnt = (uint16_t)atoi(f[4]);
            s->cam_suspects = (uint8_t)atoi(f[5]);
            s->top_cam_score = (uint8_t)atoi(f[6]);
            s->fox_active = (uint8_t)atoi(f[7]);
            s->fox_rssi = (int8_t)atoi(f[8]);
            s->fox_peak = (int8_t)atoi(f[9]);
            s->fox_pps = (uint16_t)atoi(f[10]);
            strncpy(s->fox_label, f[11], sizeof(s->fox_label) - 1);
            s->fox_label[sizeof(s->fox_label) - 1] = '\0';
            strncpy(s->fox_mac, f[12], sizeof(s->fox_mac) - 1);
            s->fox_mac[sizeof(s->fox_mac) - 1] = '\0';
            if(nf >= 14) s->zone_saved_cnt = (uint8_t)atoi(f[13]);

            bool new_breach = (s->breach_cnt > app->prev_breach_cnt);
            app->prev_breach_cnt = s->breach_cnt;
            furi_mutex_release(app->mutex);

            if(new_breach && app->notifications) {
                notification_message(app->notifications, &sequence_double_vibro);
                notification_message(app->notifications, &sequence_blink_red_100);
            }
            view_port_update(app->view_port);
        }
        return;
    }

    /* 6. Fast 2 Hz Foxhunt Geiger update ($FX) */
    if((tag = strstr(line, "$FX,")) != NULL) {
        char* f[8] = {0};
        int nf = split_csv(tag + 4, f, 8);
        if(nf >= 7) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->st.fox_active = (uint8_t)atoi(f[0]);
            app->st.fox_rssi = (int8_t)atoi(f[1]);
            app->st.fox_peak = (int8_t)atoi(f[2]);
            app->st.fox_pps = (uint16_t)atoi(f[3]);
            strncpy(app->st.fox_label, f[5], sizeof(app->st.fox_label) - 1);
            app->st.fox_label[sizeof(app->st.fox_label) - 1] = '\0';
            strncpy(app->st.fox_mac, f[6], sizeof(app->st.fox_mac) - 1);
            app->st.fox_mac[sizeof(app->st.fox_mac) - 1] = '\0';
            furi_mutex_release(app->mutex);
            view_port_update(app->view_port);
        }
    }
}

static int32_t rx_worker(void* ctx) {
    GhostWatchApp* app = ctx;
    char line[280];
    size_t pos = 0;
    uint8_t b = 0;

    while(app->running) {
        size_t got = furi_stream_buffer_receive(app->rx_stream, &b, 1, 100);
        if(got == 0) continue;
        app->rx_bytes_total++;
        if(b == '\n' || b == '\r') {
            if(pos > 2) {
                line[pos] = '\0';
                parse_line(app, line);
            }
            pos = 0;
        } else if(pos < sizeof(line) - 1 && b >= 32 && b < 127) {
            line[pos++] = (char)b;
        }
    }
    return 0;
}

/* Passive RX-only Sub-GHz CC1101 sweep across 315 / 433.92 / 868.35 / 915 MHz */
static void subghz_sweep_once(GhostWatchApp* app) {
    if(!app->subghz_dev || !app->st.subghz_enabled) return;

    int8_t vals[SUBGHZ_BANDS];
    for(int i = 0; i < SUBGHZ_BANDS; i++) {
        subghz_devices_idle(app->subghz_dev);
        subghz_devices_set_frequency(app->subghz_dev, k_subghz_freqs[i]);
        subghz_devices_set_rx(app->subghz_dev);
        furi_delay_ms(4);
        float r = subghz_devices_get_rssi(app->subghz_dev);
        int ri = (int)r;
        if(ri < -110) ri = -110;
        if(ri > -15) ri = -15;
        vals[i] = (int8_t)ri;
    }
    subghz_devices_idle(app->subghz_dev);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    GhostWatchState* s = &app->st;
    s->subghz_sweeps++;
    int8_t pk = -120;
    uint8_t pk_i = 0;
    int8_t max_d = -20;

    for(int i = 0; i < SUBGHZ_BANDS; i++) {
        s->subghz_rssi[i] = vals[i];
        if(s->subghz_sweeps <= 3) {
            s->subghz_base[i] =
                (s->subghz_sweeps == 1) ? vals[i] : (int8_t)((s->subghz_base[i] + vals[i]) / 2);
        } else {
            int8_t d = (int8_t)(vals[i] - s->subghz_base[i]);
            if(d > max_d) max_d = d;
            if(d < 10) {
                s->subghz_base[i] = (int8_t)((s->subghz_base[i] * 7 + vals[i]) / 8);
            }
        }
        if(vals[i] > pk) {
            pk = vals[i];
            pk_i = (uint8_t)i;
        }
    }
    s->subghz_peak_dbm = pk;
    s->subghz_peak_idx = pk_i;
    s->subghz_max_delta = (s->subghz_sweeps > 3) ? max_d : 0;
    furi_mutex_release(app->mutex);
}

/* Short Geiger-counter click whose interval accelerates as Foxhunt RSSI rises */
static void maybe_geiger_click(GhostWatchApp* app) {
    if(!app->geiger_audio || app->page != PAGE_FOXHUNT) return;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool active = (app->st.fox_active != 0);
    int8_t rssi = app->st.fox_rssi;
    furi_mutex_release(app->mutex);
    if(!active) return;

    /* Map -95..-35 dBm -> 900 ms..85 ms click period */
    int clamped = rssi;
    if(clamped < -95) clamped = -95;
    if(clamped > -35) clamped = -35;
    uint32_t period_ms = (uint32_t)(900 - ((clamped + 95) * 815) / 60);

    uint32_t now = furi_get_tick();
    if((now - app->last_geiger_tick) >= period_ms) {
        app->last_geiger_tick = now;
        if(furi_hal_speaker_acquire(10)) {
            float freq = 1800.0f + (float)(clamped + 95) * 32.0f;
            furi_hal_speaker_start(freq, 0.55f);
            furi_delay_ms(6);
            furi_hal_speaker_stop();
            furi_hal_speaker_release();
        }
    }
}

static void draw_header(Canvas* canvas, const char* title, uint8_t page_idx) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, title);
    char pg[8];
    snprintf(pg, sizeof(pg), "%u/%u", page_idx + 1, PAGE_COUNT);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, pg);
    canvas_draw_line(canvas, 0, 12, 127, 12);
}

static void draw_bar(Canvas* canvas, int x, int y, int w, int h, int pct) {
    if(pct < 0) pct = 0;
    if(pct > 100) pct = 100;
    canvas_draw_frame(canvas, x, y, w, h);
    int fill = ((w - 2) * pct) / 100;
    if(fill > 0) canvas_draw_box(canvas, x + 1, y + 1, fill, h - 2);
}

static void draw_cb(Canvas* canvas, void* ctx) {
    GhostWatchApp* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);

    const GhostWatchState* s = &app->st;
    GhostWatchPage page = app->page;
    uint8_t cursor = app->ctrl_cursor;
    FuriHalSerialId sid = app->serial_id;
    bool has_serial = (app->serial != NULL);
    uint32_t rx_b = app->rx_bytes_total;
    bool geiger_on = app->geiger_audio;

    canvas_clear(canvas);
    bool online = s->connected && ((furi_get_tick() - s->last_rx_tick) < 4500);
    char buf[48];

    if(!online && page != PAGE_CONTROL && page != PAGE_TRIBAND) {
        draw_header(canvas, "GhostWatch", page);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 23, "Waiting for Ghost Board...");
        snprintf(buf, sizeof(buf), "%s (%s)", serial_id_name(sid), has_serial ? "OK" : "BUSY");
        canvas_draw_str(canvas, 2, 34, buf);
        snprintf(buf, sizeof(buf), "RX: %lu B (OK:Flip UART)", (unsigned long)rx_b);
        canvas_draw_str(canvas, 2, 45, buf);
        if(s->last_raw[0]) {
            snprintf(buf, sizeof(buf), "Raw: %.20s", s->last_raw);
            canvas_draw_str(canvas, 2, 57, buf);
        } else {
            canvas_draw_str(canvas, 2, 57, "5V GPIO: AUTO ON (v3.0)");
        }
        furi_mutex_release(app->mutex);
        return;
    }

    if(page == PAGE_SENTINEL) {
        draw_header(canvas, "SENTINEL", page);
        canvas_set_font(canvas, FontPrimary);
        snprintf(buf, sizeof(buf), "%s %u%%", level_str(s->level), s->score);
        canvas_draw_str(canvas, 2, 24, buf);

        draw_bar(canvas, 2, 27, 124, 6, s->score);

        canvas_set_font(canvas, FontSecondary);
        snprintf(
            buf,
            sizeof(buf),
            "SV:%u SNR:%d.%d  Jacc:%u%%",
            s->sats,
            s->snr_x10 / 10,
            abs(s->snr_x10 % 10),
            s->jacc_pct);
        canvas_draw_str(canvas, 2, 43, buf);

        if(s->zone_name[0] && s->zone_name[0] != '-') {
            snprintf(
                buf,
                sizeof(buf),
                "RF:%uW/%uB ZN:%s %u%%",
                s->wifi_cnt,
                s->ble_cnt,
                s->zone_name,
                s->zone_pct);
        } else {
            snprintf(
                buf,
                sizeof(buf),
                "RF:%uW/%uZ/%uB SIM:%s",
                s->wifi_cnt,
                s->i154_cnt,
                s->ble_cnt,
                s->sim_mode);
        }
        canvas_draw_str(canvas, 2, 53, buf);

        snprintf(buf, sizeof(buf), "%.24s", s->summary);
        canvas_draw_str(canvas, 2, 63, buf);

    } else if(page == PAGE_SPECTRUM) {
        snprintf(
            buf, sizeof(buf), "2.4G %+d.%ddB", s->ed_delta_x10 / 10, abs(s->ed_delta_x10 % 10));
        draw_header(canvas, buf, page);

        /* 16-channel live 2.4 GHz spectrum analyzer (Ch 11..26) */
        int8_t pk = -105;
        for(int i = 0; i < ED_CH_COUNT; i++) {
            int8_t v = s->ed_valid ? s->ed_dbm[i] : -95;
            int8_t b = s->ed_valid ? s->ed_base[i] : -95;
            if(v > pk) pk = v;
            int h = ((v + 100) * 34) / 65;
            if(h < 1) h = 1;
            if(h > 34) h = 34;
            int x = 1 + i * 8;
            canvas_draw_box(canvas, x, 50 - h, 6, h);

            int bh = ((b + 100) * 34) / 65;
            if(bh < 1) bh = 1;
            if(bh > 34) bh = 34;
            /* Small baseline tick mark */
            canvas_draw_line(canvas, x, 50 - bh, x + 5, 50 - bh);
        }
        canvas_draw_line(canvas, 0, 51, 127, 51);
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "Ch11-26 Pk:%ddB W:%u Z:%u", pk, s->wifi_cnt, s->i154_cnt);
        canvas_draw_str(canvas, 2, 62, buf);

    } else if(page == PAGE_SKYPLOT) {
        draw_header(canvas, "GNSS SKYPLOT", page);

        /* Mini Polar Radar (left side: cx=28, cy=38, R=22) */
        const int cx = 28, cy = 38, R = 22;
        canvas_draw_circle(canvas, cx, cy, R);
        canvas_draw_circle(canvas, cx, cy, R / 2);
        canvas_draw_line(canvas, cx - R, cy, cx + R, cy);
        canvas_draw_line(canvas, cx, cy - R, cx, cy + R);

        for(uint8_t i = 0; i < s->sky_cnt; i++) {
            const SkySat* sat = &s->sky_sats[i];
            int r = (R * (90 - sat->el)) / 90;
            if(r < 0) r = 0;
            if(r > R) r = R;
            int idx = ((sat->az + 5) / 10) % 36;
            int sin_a = k_sin10[idx];
            int cos_a = k_sin10[(idx + 9) % 36];
            int x = cx + (r * sin_a) / 100;
            int y = cy - (r * cos_a) / 100;
            if(sat->snr >= 30) {
                canvas_draw_box(canvas, x - 1, y - 1, 3, 3);
            } else {
                canvas_draw_box(canvas, x, y, 2, 2);
            }
        }

        /* Right-hand GNSS & RF Zone readout */
        canvas_set_font(canvas, FontSecondary);
        snprintf(buf, sizeof(buf), "SV:%u (Plot:%u)", s->sats, s->sky_cnt);
        canvas_draw_str(canvas, 56, 24, buf);
        snprintf(buf, sizeof(buf), "SNR:%d.%d dB", s->snr_x10 / 10, abs(s->snr_x10 % 10));
        canvas_draw_str(canvas, 56, 34, buf);
        snprintf(buf, sizeof(buf), "Disp:%ldm", (long)s->disp_m);
        canvas_draw_str(canvas, 56, 44, buf);
        if(s->zone_name[0] && s->zone_name[0] != '-') {
            snprintf(buf, sizeof(buf), "ZN:%.7s %u%%", s->zone_name, s->zone_pct);
        } else {
            snprintf(buf, sizeof(buf), "Zones:%u", s->zone_saved_cnt);
        }
        canvas_draw_str(canvas, 56, 54, buf);
        canvas_draw_str(canvas, 56, 63, "OK:Save Zone");

    } else if(page == PAGE_TRIBAND) {
        const char* hdr = (s->subghz_max_delta >= 14) ? "SUB-G SURGE!" : "TRI-BAND RF";
        draw_header(canvas, hdr, page);
        canvas_set_font(canvas, FontSecondary);

        /* Band 1: Flipper CC1101 Sub-GHz */
        int sub_pct = s->subghz_enabled ? (((s->subghz_peak_dbm + 105) * 100) / 70) : 0;
        snprintf(
            buf,
            sizeof(buf),
            "SUB %s:%ddB",
            k_subghz_labels[s->subghz_peak_idx],
            s->subghz_enabled ? s->subghz_peak_dbm : -105);
        canvas_draw_str(canvas, 2, 23, buf);
        draw_bar(canvas, 68, 16, 58, 7, sub_pct);

        /* Band 2: L1 GNSS (1575 MHz) */
        int gnss_pct = (s->snr_x10 > 0) ? (s->snr_x10 / 5) : 0;
        snprintf(
            buf, sizeof(buf), "L1  SV:%u %d.%d", s->sats, s->snr_x10 / 10, abs(s->snr_x10 % 10));
        canvas_draw_str(canvas, 2, 35, buf);
        draw_bar(canvas, 68, 28, 58, 7, gnss_pct);

        /* Band 3: ESP32-C6 2.4 GHz ED */
        int ed_pct = 20 + (s->ed_delta_x10 / 3);
        snprintf(
            buf, sizeof(buf), "2.4 %+d.%ddB", s->ed_delta_x10 / 10, abs(s->ed_delta_x10 % 10));
        canvas_draw_str(canvas, 2, 47, buf);
        draw_bar(canvas, 68, 40, 58, 7, ed_pct);

        /* Compact 4-band Sub-GHz readout */
        if(s->subghz_enabled) {
            snprintf(
                buf,
                sizeof(buf),
                "3:%d 4:%d 8:%d 9:%d",
                s->subghz_rssi[0],
                s->subghz_rssi[1],
                s->subghz_rssi[2],
                s->subghz_rssi[3]);
            canvas_draw_str(canvas, 2, 61, buf);
        } else {
            canvas_draw_str(canvas, 2, 61, "SubGHz OFF (OK:Start)");
        }

    } else if(page == PAGE_CSI) {
        if(s->sentry_state == 11) {
            draw_header(canvas, "BREACH!", page);
        } else if(s->sentry_state == 10) {
            snprintf(buf, sizeof(buf), "ARMED (%u)", (unsigned)s->breach_cnt);
            draw_header(canvas, buf, page);
        } else if(s->sentry_state >= 1 && s->sentry_state <= 5) {
            snprintf(buf, sizeof(buf), "ARMING %us", (unsigned)s->sentry_state);
            draw_header(canvas, buf, page);
        } else {
            draw_header(canvas, s->csi_alert ? "CSI MOTION!" : "CSI SENTRY", page);
        }

        canvas_draw_frame(canvas, 4, 15, 120, 34);
        for(uint8_t i = 1; i < s->csi_hist_len; i++) {
            int y0 = 47 - (s->csi_hist[i - 1] * 30) / 100;
            int y1 = 47 - (s->csi_hist[i] * 30) / 100;
            canvas_draw_line(canvas, 5 + i - 1, y0, 5 + i, y1);
        }
        canvas_set_font(canvas, FontSecondary);
        snprintf(
            buf,
            sizeof(buf),
            "M:%u Br:%u OK:%s",
            s->csi_mot,
            (unsigned)s->breach_cnt,
            s->sentry_state ? "Disarm" : "Arm");
        canvas_draw_str(canvas, 2, 61, buf);

    } else if(page == PAGE_FOXHUNT) {
        snprintf(buf, sizeof(buf), "FOXHUNT %s", geiger_on ? "SND" : "MUT");
        draw_header(canvas, buf, page);
        canvas_set_font(canvas, FontSecondary);

        snprintf(
            buf, sizeof(buf), "Cam:%u Sh:%u Drn:%u", s->cam_suspects, s->shadow_cnt, s->drone_cnt);
        canvas_draw_str(canvas, 2, 23, buf);

        if(s->fox_active) {
            snprintf(buf, sizeof(buf), "%.7s %s", s->fox_label, s->fox_mac);
            canvas_draw_str(canvas, 2, 34, buf);
            int pct = ((s->fox_rssi + 100) * 100) / 65;
            draw_bar(canvas, 2, 37, 124, 9, pct);
            snprintf(
                buf,
                sizeof(buf),
                "%ddBm Pk:%d %up/s",
                s->fox_rssi,
                s->fox_peak,
                (unsigned)s->fox_pps);
            canvas_draw_str(canvas, 2, 56, buf);
            canvas_draw_str(canvas, 2, 64, "OK:Next UP:Snd DN:Off");
        } else {
            if(s->drone_cnt > 0) {
                snprintf(
                    buf, sizeof(buf), "UAS:%.14s %ldm", s->top_drone_id, (long)s->top_drone_dist);
                canvas_draw_str(canvas, 2, 37, buf);
            } else {
                canvas_draw_str(canvas, 2, 37, "Geiger Foxhunt: IDLE");
            }
            canvas_draw_str(canvas, 2, 50, "OK: Lock Cam/Emitter");
            canvas_draw_str(canvas, 2, 62, "UP: Toggle Geiger Audio");
        }

    } else {
        draw_header(canvas, "CONTROL (OK)", page);
        canvas_set_font(canvas, FontSecondary);
        uint8_t top = (cursor >= 5) ? (cursor - 4) : 0;
        for(uint8_t row = 0; row < 5 && (top + row) < CTRL_ITEM_COUNT; row++) {
            uint8_t idx = top + row;
            int y = 23 + row * 10;
            switch(idx) {
            case 0:
                snprintf(buf, sizeof(buf), "SoftAP: %s", s->ap_on ? "ON -> OFF" : "OFF -> ON");
                break;
            case 1:
                snprintf(
                    buf, sizeof(buf), "LEDs: %s (cycle)", s->led_mode[0] ? s->led_mode : "normal");
                break;
            case 2:
                snprintf(
                    buf, sizeof(buf), "Sim: %s (cycle)", s->sim_mode[0] ? s->sim_mode : "off");
                break;
            case 3:
                snprintf(buf, sizeof(buf), "Save RF Zone (%u)", s->zone_saved_cnt);
                break;
            case 4:
                snprintf(
                    buf, sizeof(buf), "CSI Sentry: %s", s->sentry_state ? "Disarm" : "Arm 5s");
                break;
            case 5:
                snprintf(buf, sizeof(buf), "Foxhunt: %s", s->fox_active ? "Next Target" : "Start");
                break;
            case 6:
                snprintf(buf, sizeof(buf), "UART: %s", serial_id_name(sid));
                break;
            case 7:
                snprintf(buf, sizeof(buf), "Reset Anchor Baseline");
                break;
            default:
                snprintf(buf, sizeof(buf), "Recalibrate CSI Room");
                break;
            }
            if(idx == cursor) {
                canvas_draw_box(canvas, 0, y - 8, 128, 10);
                canvas_set_color(canvas, ColorWhite);
                canvas_draw_str(canvas, 4, y, buf);
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_draw_str(canvas, 4, y, buf);
            }
        }
    }

    furi_mutex_release(app->mutex);
}

static void input_cb(InputEvent* ev, void* ctx) {
    GhostWatchApp* app = ctx;
    furi_message_queue_put(app->event_queue, ev, 0);
}

static void toggle_uart_port(GhostWatchApp* app) {
    FuriHalSerialId next = (app->serial_id == FuriHalSerialIdUsart) ? FuriHalSerialIdLpuart :
                                                                      FuriHalSerialIdUsart;
    serial_open(app, next);
}

static void handle_ok_action(GhostWatchApp* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    GhostWatchPage page = app->page;
    uint8_t cur = app->ctrl_cursor;
    uint8_t ap = app->st.ap_on;
    bool online = app->st.connected && ((furi_get_tick() - app->st.last_rx_tick) < 4500);
    char led[12], sim[16];
    strncpy(led, app->st.led_mode, sizeof(led));
    strncpy(sim, app->st.sim_mode, sizeof(sim));
    furi_mutex_release(app->mutex);

    if(!online && page != PAGE_CONTROL && page != PAGE_TRIBAND) {
        toggle_uart_port(app);
        return;
    }

    if(page == PAGE_SKYPLOT) {
        uart_send_cmd(app, "CMD:ZONE:SAVE\n");
    } else if(page == PAGE_TRIBAND) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->st.subghz_enabled = !app->st.subghz_enabled;
        app->st.subghz_sweeps = 0;
        furi_mutex_release(app->mutex);
    } else if(page == PAGE_CSI) {
        uart_send_cmd(app, "CMD:SENTRY:TOGGLE\n");
    } else if(page == PAGE_FOXHUNT) {
        uart_send_cmd(app, "CMD:FOX:NEXT\n");
    } else if(page == PAGE_CONTROL) {
        if(cur == 0) {
            uart_send_cmd(app, ap ? "CMD:AP:off\n" : "CMD:AP:on\n");
        } else if(cur == 1) {
            if(strcmp(led, "normal") == 0)
                uart_send_cmd(app, "CMD:LED:bright\n");
            else if(strcmp(led, "bright") == 0)
                uart_send_cmd(app, "CMD:LED:stealth\n");
            else
                uart_send_cmd(app, "CMD:LED:normal\n");
        } else if(cur == 2) {
            static const char* modes[] = {"off", "walk", "teleport", "snr", "jam", "drone"};
            int next = 0;
            for(int i = 0; i < 6; i++) {
                if(strcmp(sim, modes[i]) == 0) {
                    next = (i + 1) % 6;
                    break;
                }
            }
            char cmd[32];
            snprintf(cmd, sizeof(cmd), "CMD:SIM:%s\n", modes[next]);
            uart_send_cmd(app, cmd);
        } else if(cur == 3) {
            uart_send_cmd(app, "CMD:ZONE:SAVE\n");
        } else if(cur == 4) {
            uart_send_cmd(app, "CMD:SENTRY:TOGGLE\n");
        } else if(cur == 5) {
            uart_send_cmd(app, "CMD:FOX:NEXT\n");
        } else if(cur == 6) {
            toggle_uart_port(app);
        } else if(cur == 7) {
            uart_send_cmd(app, "CMD:REBASE\n");
        } else if(cur == 8) {
            uart_send_cmd(app, "CMD:CSI_RECAL\n");
        }
    }
}

int32_t ghostwatch_app(void* p) {
    UNUSED(p);
    GhostWatchApp* app = malloc(sizeof(GhostWatchApp));
    memset(app, 0, sizeof(GhostWatchApp));

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->rx_stream = furi_stream_buffer_alloc(RX_BUF_SIZE, 1);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->power = furi_record_open(RECORD_POWER);
    app->otg_was_on = power_is_otg_enabled(app->power);
    if(!app->otg_was_on) {
        power_enable_otg(app->power, true);
    }
    app->gui = furi_record_open(RECORD_GUI);
    app->view_port = view_port_alloc();
    app->running = true;
    app->geiger_audio = true;
    app->st.subghz_enabled = true;
    for(int i = 0; i < SUBGHZ_BANDS; i++) {
        app->st.subghz_rssi[i] = -100;
        app->st.subghz_base[i] = -100;
    }

    /* Init Flipper internal CC1101 Sub-GHz for passive Tri-Band RSSI monitoring */
    subghz_devices_init();
    app->subghz_dev = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(app->subghz_dev && subghz_devices_begin(app->subghz_dev)) {
        subghz_devices_reset(app->subghz_dev);
        subghz_devices_load_preset(app->subghz_dev, FuriHalSubGhzPresetOok650Async, NULL);
        subghz_devices_idle(app->subghz_dev);
        app->st.subghz_ready = true;
    }

    view_port_draw_callback_set(app->view_port, draw_cb, app);
    view_port_input_callback_set(app->view_port, input_cb, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    serial_open(app, FuriHalSerialIdUsart);

    app->rx_thread = furi_thread_alloc_ex("GhostWatchRx", 2048, rx_worker, app);
    furi_thread_start(app->rx_thread);

    InputEvent ev;
    while(app->running) {
        if(furi_message_queue_get(app->event_queue, &ev, 60) == FuriStatusOk) {
            if(ev.type == InputTypeShort || ev.type == InputTypeRepeat) {
                if(ev.key == InputKeyBack) {
                    app->running = false;
                } else if(ev.key == InputKeyRight) {
                    app->page = (app->page + 1) % PAGE_COUNT;
                } else if(ev.key == InputKeyLeft) {
                    app->page = (app->page + PAGE_COUNT - 1) % PAGE_COUNT;
                } else if(ev.key == InputKeyDown) {
                    if(app->page == PAGE_CONTROL) {
                        app->ctrl_cursor = (app->ctrl_cursor + 1) % CTRL_ITEM_COUNT;
                    } else if(app->page == PAGE_CSI) {
                        uart_send_cmd(app, "CMD:SENTRY:CLEAR\n");
                    } else if(app->page == PAGE_FOXHUNT) {
                        uart_send_cmd(app, "CMD:FOX:OFF\n");
                    }
                } else if(ev.key == InputKeyUp) {
                    if(app->page == PAGE_CONTROL) {
                        app->ctrl_cursor =
                            (app->ctrl_cursor + CTRL_ITEM_COUNT - 1) % CTRL_ITEM_COUNT;
                    } else if(app->page == PAGE_CSI) {
                        uart_send_cmd(app, "CMD:CSI_RECAL\n");
                    } else if(app->page == PAGE_FOXHUNT) {
                        app->geiger_audio = !app->geiger_audio;
                    }
                } else if(ev.key == InputKeyOk) {
                    handle_ok_action(app);
                }
            }
        }

        /* Periodic CC1101 Sub-GHz sweep: fast (450 ms) on TRI-BAND page, slow (3 s) in background */
        uint32_t now = furi_get_tick();
        uint32_t sub_iv = (app->page == PAGE_TRIBAND) ? 450U : 3000U;
        if(app->st.subghz_ready && app->st.subghz_enabled &&
           (now - app->last_subghz_tick) >= sub_iv) {
            app->last_subghz_tick = now;
            subghz_sweep_once(app);
        }

        maybe_geiger_click(app);
        view_port_update(app->view_port);
    }

    serial_close(app);
    furi_thread_join(app->rx_thread);
    furi_thread_free(app->rx_thread);

    if(app->subghz_dev && app->st.subghz_ready) {
        subghz_devices_idle(app->subghz_dev);
        subghz_devices_sleep(app->subghz_dev);
        subghz_devices_end(app->subghz_dev);
    }
    subghz_devices_deinit();

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    if(!app->otg_was_on) {
        power_enable_otg(app->power, false);
    }
    furi_record_close(RECORD_POWER);
    furi_record_close(RECORD_NOTIFICATION);
    furi_stream_buffer_free(app->rx_stream);
    furi_message_queue_free(app->event_queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
