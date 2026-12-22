#include <furi.h>
#include <furi_hal_speaker.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libghost/ghost_node.h"
#include "libghost/ghost_phantom.h"
#include "flipper_hal.h"
#include "airbridge_flipper.h"
#include "argus_splash.h"

#define GHOST_ROOM_DEFAULT "night-owl-42"
#define GHOST_NODE_ID      1u
#define GHOST_CALLSIGN     "FLIP-1"
#define LOG_MAX_LINES      6
#define LOG_LINE_LEN       36

typedef enum {
    ModeSplash = 0,
    ModeMenu,
    ModePager,
    ModeAirBridge,
    ModePocketFax,
    ModeGeigerFox,
    ModeAirSynth,
    ModePhantomRF,
    ModeSelfTest,
} SuiteMode;

static const char* k_menu_items[] = {
    "1. Pager (FHSS Chat)",
    "2. AirBridge (Turret)",
    "3. Pocket Fax + Badge",
    "4. RF Geiger & Fox",
    "5. AirSynth Jam Pad",
    "6. Phantom 2.4G Deck",
    "7. HW Self-Test (5V)",
};
#define MENU_ITEM_COUNT 7

static const char* k_quick_msgs[] = {
    "ACK / COPY THAT",
    "ON MY WAY",
    "CHECK CARDPUTER",
    "SEND COORDS",
    "HOLD POSITION",
    "[SYNC DEADDROP]",
};
#define QUICK_MSG_COUNT 6

typedef struct {
    FuriMutex* mutex;
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* input_queue;
    NotificationApp* notifications;

    flipper_nrf24_ctx_t hal_ctx;
    ghost_nrf24_hal_t hal;
    ghost_node_t node;
    airbridge_flipper_state_t ab_state;

    bool radio_ok;
    bool running;
    SuiteMode mode;
    uint8_t menu_idx;
    uint32_t splash_start_ms;

    /* 1. GhostPager */
    bool pager_send_sub;
    uint8_t quick_idx;
    char log_lines[LOG_MAX_LINES][LOG_LINE_LEN];
    uint8_t log_count;

    /* 2. AirBridge */
    char last_ab_summary[28];

    /* 3. Pocket Fax (mode-scoped 1024B canvas allocated ONLY while in ModePocketFax) */
    uint8_t* fax_fb;
    uint8_t fax_cur_x;
    uint8_t fax_cur_y;
    uint8_t fax_rx_chunks;
    uint8_t fax_id_counter;
    char last_badge[28];

    /* 4. RF Geiger & 4-Power Foxhunt */
    bool geiger_audio;
    bool fox_tx_mode;
    ghost_geiger_reading_t geiger;
    ghost_foxhunt_tracker_t fox;
    uint32_t last_geiger_ms;
    uint32_t last_fox_tx_ms;

    /* 5. AirSynth */
    char synth_last[28];
    uint8_t synth_octave;

    /* 6. Phantom Radio */
    ghost_radio_snapshot_t phantom_snap;
    bool phantom_active;
    uint8_t phantom_sub; /* 0=MiLight, 1=Bayang Drone, 2=Raw Sniffer */
    uint8_t milight_hue;
    uint8_t milight_seq;
    ghost_bayang_ctrl_t bayang;
    uint8_t bayang_hop;
    uint8_t sniffer_ch;
    uint8_t sniffer_last[12];
    uint32_t sniffer_hits;

    /* 7. Self-Test */
    ghost_hw_selftest_t selftest;
    uint8_t hop_rpd[GHOST_HOP_COUNT];
    bool selftest_done;
} GhostSuiteApp;

static const NotificationSequence seq_msg_rx = {
    &message_vibro_on,
    &message_blue_255,
    &message_delay_50,
    &message_vibro_off,
    NULL,
};

static void beep_short(uint16_t hz, uint32_t ms) {
    if(furi_hal_speaker_acquire(20)) {
        furi_hal_speaker_start((float)hz, 0.45f);
        furi_delay_ms(ms);
        furi_hal_speaker_stop();
        furi_hal_speaker_release();
    }
}

static void app_log(GhostSuiteApp* app, const char* line) {
    if(app->log_count < LOG_MAX_LINES) {
        snprintf(app->log_lines[app->log_count++], LOG_LINE_LEN, "%s", line);
    } else {
        for(int i = 1; i < LOG_MAX_LINES; i++) {
            memcpy(app->log_lines[i - 1], app->log_lines[i], LOG_LINE_LEN);
        }
        snprintf(app->log_lines[LOG_MAX_LINES - 1], LOG_LINE_LEN, "%s", line);
    }
}

/* ==================== Mode Lifecycle (keeps Flipper RAM lean!) ==================== */

static void exit_current_mode(GhostSuiteApp* app) {
    if(app->mode == ModePocketFax && app->fax_fb) {
        free(app->fax_fb);
        app->fax_fb = NULL;
    }
    if(app->mode == ModePhantomRF && app->phantom_active) {
        ghost_phantom_restore(&app->node.radio, &app->phantom_snap);
        app->phantom_active = false;
    }
    app->geiger_audio = false;
    app->fox_tx_mode = false;
    app->pager_send_sub = false;
}

static void enter_mode(GhostSuiteApp* app, SuiteMode next) {
    exit_current_mode(app);
    app->mode = next;
    if(next == ModePocketFax) {
        app->fax_fb = malloc(GHOST_FAX_BYTES);
        if(app->fax_fb) {
            ghost_fax_draw_ghost_stamp(app->fax_fb);
        }
        app->fax_cur_x = 64;
        app->fax_cur_y = 32;
        app->fax_rx_chunks = 0;
    } else if(next == ModeGeigerFox) {
        ghost_foxhunt_init(&app->fox, GHOST_ADDR_BROADCAST);
        app->geiger_audio = true;
    } else if(next == ModePhantomRF && app->radio_ok) {
        ghost_phantom_save(&app->node.radio, &app->phantom_snap);
        app->phantom_active = true;
        app->phantom_sub = 0;
        app->sniffer_ch = 40;
        app->sniffer_hits = 0;
        memset(&app->bayang, 0, sizeof(app->bayang));
        app->bayang.tx_id[0] = 0x12;
        app->bayang.tx_id[1] = 0x34;
        app->bayang.tx_id[2] = 0x56;
        app->bayang.tx_id[3] = 0x78;
        app->bayang.yaw = 512;
        app->bayang.pitch = 512;
        app->bayang.roll = 512;
    } else if(next == ModeSelfTest) {
        app->selftest_done = true;
        if(ghost_nrf24_self_test(&app->node.radio, &app->selftest)) {
            ghost_nrf24_scan_channels(
                &app->node.radio, app->node.room.hop_table, GHOST_HOP_COUNT, 6u, app->hop_rpd);
        } else {
            memset(app->hop_rpd, 0, sizeof(app->hop_rpd));
        }
    }
}

/* ==================== libghost Callbacks ==================== */

static void on_chat_cb(
    void* user,
    uint8_t src_id,
    uint8_t dst_id,
    uint32_t seq,
    uint8_t flags,
    const char* text,
    size_t len) {
    (void)dst_id;
    (void)seq;
    (void)flags;
    (void)len;
    GhostSuiteApp* app = (GhostSuiteApp*)user;
    char buf[LOG_LINE_LEN];
    snprintf(buf, sizeof(buf), "[#%u] %s", src_id, text);
    app_log(app, buf);
    if(app->notifications) notification_message(app->notifications, &seq_msg_rx);
}

static void on_beacon_cb(void* user, uint8_t src_id, const ghost_beacon_t* b) {
    GhostSuiteApp* app = (GhostSuiteApp*)user;
    uint32_t now = app->hal.millis(app->hal.ctx);
    ghost_foxhunt_record(&app->fox, src_id, b->tx_power, now);
    char buf[LOG_LINE_LEN];
    snprintf(buf, sizeof(buf), "* %s (#%u) P%u", b->callsign, src_id, b->tx_power);
    app_log(app, buf);
}

static void on_airbridge_cmd_cb(
    void* user,
    uint8_t src_id,
    uint32_t seq,
    const ghost_airbridge_cmd_t* cmd) {
    GhostSuiteApp* app = (GhostSuiteApp*)user;
    ghost_airbridge_resp_t resp;
    airbridge_flipper_execute(
        &app->ab_state,
        app->notifications,
        cmd,
        seq,
        &resp,
        app->last_ab_summary,
        sizeof(app->last_ab_summary));
    ghost_node_send_airbridge_resp(&app->node, src_id, &resp);
    char buf[LOG_LINE_LEN];
    snprintf(buf, sizeof(buf), "AB<#%u %s", src_id, app->last_ab_summary);
    app_log(app, buf);
}

static void on_fax_chunk_cb(void* user, uint8_t src_id, const ghost_fax_chunk_t* c) {
    (void)src_id;
    GhostSuiteApp* app = (GhostSuiteApp*)user;
    if(app->fax_fb && c->chunk_idx < GHOST_FAX_TOTAL_CHUNKS) {
        memcpy(
            app->fax_fb + (size_t)c->chunk_idx * GHOST_FAX_CHUNK_DATA,
            c->data,
            GHOST_FAX_CHUNK_DATA);
        app->fax_rx_chunks++;
        if((c->flags & 2u) && app->notifications) {
            notification_message(app->notifications, &seq_msg_rx);
        }
    }
}

static void on_synth_cb(void* user, uint8_t src_id, const ghost_synth_event_t* ev) {
    GhostSuiteApp* app = (GhostSuiteApp*)user;
    if(ev->op == GHOST_SYNTH_NOTE_ON) {
        uint16_t hz = ghost_midi_to_hz(ev->note);
        snprintf(
            app->synth_last, sizeof(app->synth_last), "#%u NOTE %u (%uHz)", src_id, ev->note, hz);
        if(app->mode == ModeAirSynth)
            beep_short(hz, ev->dur_ms ? (ev->dur_ms > 120 ? 120 : ev->dur_ms) : 60);
    } else if(ev->op == GHOST_SYNTH_DRUM_HIT) {
        static const uint16_t drum_hz[4] = {90, 240, 1800, 620};
        static const char* drum_nm[4] = {"KICK", "SNARE", "HAT", "CLAP"};
        uint8_t d = ev->note & 3u;
        snprintf(app->synth_last, sizeof(app->synth_last), "#%u DRUM %s", src_id, drum_nm[d]);
        if(app->mode == ModeAirSynth) beep_short(drum_hz[d], 35);
    }
}

static void on_streetpass_cb(void* user, uint8_t src_id, const ghost_streetpass_t* sp) {
    GhostSuiteApp* app = (GhostSuiteApp*)user;
    snprintf(
        app->last_badge, sizeof(app->last_badge), "SP:%s [%s] #%u", sp->callsign, sp->tag, src_id);
    app_log(app, app->last_badge);
}

/* ==================== UI Rendering (128x64) ==================== */

static void draw_header(Canvas* canvas, GhostSuiteApp* app, const char* title) {
    canvas_draw_box(canvas, 0, 0, 128, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    char hdr[32];
    snprintf(
        hdr,
        sizeof(hdr),
        "%s CH:%02u %s",
        title,
        ghost_node_current_channel(&app->node),
        app->radio_ok ? "RF" : "NO-RF");
    canvas_draw_str(canvas, 2, 9, hdr);
    canvas_set_color(canvas, ColorBlack);
}

static void render_callback(Canvas* canvas, void* ctx) {
    GhostSuiteApp* app = (GhostSuiteApp*)ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);

    switch(app->mode) {
    case ModeSplash: {
        /* Nano Banana 128x46 1-bit Argus Eye splash (dark background + glowing orange eye!) */
        canvas_draw_box(canvas, 0, 0, 128, 64);
        canvas_set_color(canvas, ColorWhite);
        for(uint8_t y = 0; y < ARGUS_EYE_H; y++) {
            for(uint8_t x = 0; x < ARGUS_EYE_W; x++) {
                if(k_argus_eye_128x46[(size_t)y * 16u + (x >> 3)] & (uint8_t)(0x80u >> (x & 7u))) {
                    canvas_draw_dot(canvas, x, y);
                }
            }
        }
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 60, AlignCenter, AlignBottom, "ARGUS 2.4G");
        canvas_set_color(canvas, ColorBlack);
        break;
    }

    case ModeMenu: {
        draw_header(canvas, app, "ARGUS");
        uint8_t base = (app->menu_idx >= 4) ? (app->menu_idx - 3) : 0;
        for(uint8_t i = 0; i < 4; i++) {
            uint8_t idx = base + i;
            if(idx >= MENU_ITEM_COUNT) break;
            int y = 22 + i * 10;
            if(idx == app->menu_idx) {
                canvas_draw_box(canvas, 0, y - 8, 128, 10);
                canvas_set_color(canvas, ColorWhite);
                canvas_draw_str(canvas, 3, y, k_menu_items[idx]);
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_draw_str(canvas, 3, y, k_menu_items[idx]);
            }
        }
        canvas_draw_str(canvas, 2, 63, "Up/Dn:Pick OK:Open Back:Quit");
        break;
    }

    case ModePager: {
        draw_header(canvas, app, app->pager_send_sub ? "SEND" : "PAGER");
        if(app->pager_send_sub) {
            uint8_t base = (app->quick_idx >= 3) ? (app->quick_idx - 3) : 0;
            for(uint8_t i = 0; i < 4; i++) {
                uint8_t idx = base + i;
                if(idx >= QUICK_MSG_COUNT) break;
                int y = 22 + i * 10;
                if(idx == app->quick_idx) {
                    canvas_draw_box(canvas, 0, y - 8, 128, 10);
                    canvas_set_color(canvas, ColorWhite);
                    canvas_draw_str(canvas, 3, y, k_quick_msgs[idx]);
                    canvas_set_color(canvas, ColorBlack);
                } else {
                    canvas_draw_str(canvas, 3, y, k_quick_msgs[idx]);
                }
            }
            canvas_draw_str(canvas, 2, 63, "OK:Send  Left:Inbox");
        } else {
            if(app->log_count == 0) {
                canvas_draw_str(canvas, 2, 26, "Room: " GHOST_ROOM_DEFAULT);
                canvas_draw_str(
                    canvas,
                    2,
                    38,
                    app->radio_ok ? "FHSS RX listening..." : "Check 5V nRF24 (Tool 7)");
            } else {
                for(uint8_t i = 0; i < app->log_count && i < 4; i++) {
                    uint8_t idx = (app->log_count > 4) ? (app->log_count - 4 + i) : i;
                    canvas_draw_str(canvas, 2, 22 + i * 9, app->log_lines[idx]);
                }
            }
            canvas_draw_str(canvas, 2, 63, "OK:Ping >:QuickSend Back:Menu");
        }
        break;
    }

    case ModeAirBridge: {
        draw_header(canvas, app, "AIRBRIDGE");
        char line[36];
        snprintf(
            line,
            sizeof(line),
            "Turret: %s  USB-HID: %s",
            app->node.airbridge_rx_enabled ? "ARMED" : "LOCK",
            app->ab_state.usb_hid_active ? "ON" : "OFF");
        canvas_draw_str(canvas, 2, 24, line);
        snprintf(
            line,
            sizeof(line),
            "Last: %s",
            app->last_ab_summary[0] ? app->last_ab_summary : "(waiting)");
        canvas_draw_str(canvas, 2, 36, line);
        canvas_draw_str(canvas, 2, 48, "Ready: ALERT/IR/GPIO/HID/RF");
        canvas_draw_str(canvas, 2, 63, "OK:Arm  >:ToggleHID  Back");
        break;
    }

    case ModePocketFax: {
        if(app->fax_fb) {
            for(uint8_t y = 0; y < GHOST_FAX_HEIGHT; y++) {
                for(uint8_t x = 0; x < GHOST_FAX_WIDTH; x++) {
                    if(ghost_fax_get_pixel(app->fax_fb, x, y)) {
                        canvas_draw_dot(canvas, x, y);
                    }
                }
            }
            /* Crosshair cursor */
            canvas_draw_frame(
                canvas,
                app->fax_cur_x > 1 ? app->fax_cur_x - 1 : 0,
                app->fax_cur_y > 1 ? app->fax_cur_y - 1 : 0,
                3,
                3);
        }
        break;
    }

    case ModeGeigerFox: {
        draw_header(canvas, app, app->fox_tx_mode ? "FOX-TX" : "GEIGER");
        char line[36];
        uint8_t fox_pct = ghost_foxhunt_score(&app->fox, app->hal.millis(app->hal.ctx));
        snprintf(
            line,
            sizeof(line),
            "RF:%u%% Pk:%02uMHz Fox:%u%%",
            app->geiger.energy_pct,
            app->geiger.peak_channel,
            fox_pct);
        canvas_draw_str(canvas, 2, 21, line);
        /* 16-bin 2.4GHz Geiger spectrum bars */
        for(int i = 0; i < 16; i++) {
            int h = (int)app->geiger.band_bins[i] * 5 + 2;
            if(h > 28) h = 28;
            canvas_draw_box(canvas, 4 + i * 7, 52 - h, 5, h);
        }
        snprintf(
            line,
            sizeof(line),
            "OK:Snd(%s) >:%s",
            app->geiger_audio ? "ON" : "MUTE",
            app->fox_tx_mode ? "StopFox" : "FoxTX");
        canvas_draw_str(canvas, 2, 63, line);
        break;
    }

    case ModeAirSynth: {
        draw_header(canvas, app, "AIRSYNTH");
        canvas_draw_str(canvas, 2, 23, "Up:Kick Dn:Snare <:Hat >:Clap");
        canvas_draw_str(canvas, 2, 34, "OK:Lead Note  LongOK:Clock");
        char line[36];
        snprintf(line, sizeof(line), "RX: %s", app->synth_last[0] ? app->synth_last : "(jamming)");
        canvas_draw_str(canvas, 2, 48, line);
        canvas_draw_str(canvas, 2, 63, "Back:Menu (Sub-ms 2.4GHz)");
        break;
    }

    case ModePhantomRF: {
        static const char* sub_names[3] = {"MiLight", "Bayang", "Sniffer"};
        draw_header(canvas, app, sub_names[app->phantom_sub % 3]);
        char line[36];
        if(app->phantom_sub == 0) {
            snprintf(line, sizeof(line), "MiLight RGBW Hue:%u", app->milight_hue);
            canvas_draw_str(canvas, 2, 25, line);
            canvas_draw_str(canvas, 2, 38, "Up:ON  Dn:OFF  </>:Hue");
        } else if(app->phantom_sub == 1) {
            snprintf(
                line, sizeof(line), "Bayang Thr:%u Yaw:%u", app->bayang.throttle, app->bayang.yaw);
            canvas_draw_str(canvas, 2, 25, line);
            canvas_draw_str(canvas, 2, 38, "Up/Dn:Thr </>:Yaw HoldOK:Bind");
        } else {
            snprintf(
                line,
                sizeof(line),
                "Raw CH:%02u Hits:%lu",
                app->sniffer_ch,
                (unsigned long)app->sniffer_hits);
            canvas_draw_str(canvas, 2, 24, line);
            snprintf(
                line,
                sizeof(line),
                "%02X%02X %02X%02X %02X%02X %02X%02X",
                app->sniffer_last[0],
                app->sniffer_last[1],
                app->sniffer_last[2],
                app->sniffer_last[3],
                app->sniffer_last[4],
                app->sniffer_last[5],
                app->sniffer_last[6],
                app->sniffer_last[7]);
            canvas_draw_str(canvas, 2, 38, line);
            canvas_draw_str(canvas, 2, 49, "</>:Tune CH");
        }
        canvas_draw_str(canvas, 2, 63, "OK:NextGadget  Back:Restore");
        break;
    }

    case ModeSelfTest: {
        draw_header(canvas, app, "HW-TEST");
        char line[36];
        snprintf(
            line,
            sizeof(line),
            "SPI:%s ST:0x%02X REG:%s",
            app->selftest.spi_alive ? "OK" : "NO",
            app->selftest.status_byte,
            (app->selftest.reg_rw_ok && app->selftest.addr_rw_ok) ? "OK" : "ERR");
        canvas_draw_str(canvas, 2, 21, line);
        snprintf(
            line,
            sizeof(line),
            "PWR:%s ISM-Busy:%u/40",
            app->selftest.pwr_up_ok ? "OK" : "ERR",
            app->selftest.rpd_hits_ism);
        canvas_draw_str(canvas, 2, 31, line);
        canvas_draw_str(canvas, 2, 41, "16-Hop FHSS RPD:");
        for(uint8_t i = 0; i < GHOST_HOP_COUNT; i++) {
            int h = (int)app->hop_rpd[i] * 2 + 1;
            if(h > 13) h = 13;
            canvas_draw_box(canvas, 4 + i * 7, 55 - h, 5, h);
        }
        canvas_draw_str(canvas, 2, 63, "OK:Re-scan  Back:Menu");
        break;
    }
    }

    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* input_event, void* ctx) {
    GhostSuiteApp* app = (GhostSuiteApp*)ctx;
    furi_message_queue_put(app->input_queue, input_event, 0);
}

static void handle_input(GhostSuiteApp* app, const InputEvent* ev) {
    if(ev->type != InputTypeShort && ev->type != InputTypeRepeat && ev->type != InputTypeLong)
        return;

    if(app->mode == ModeSplash) {
        enter_mode(app, app->radio_ok ? ModeMenu : ModeSelfTest);
        return;
    }

    if(ev->key == InputKeyBack && ev->type == InputTypeShort) {
        if(app->mode == ModeMenu) {
            app->running = false;
        } else {
            enter_mode(app, ModeMenu);
        }
        return;
    }

    switch(app->mode) {
    case ModeSplash:
        break;

    case ModeMenu:
        if(ev->key == InputKeyUp) {
            app->menu_idx = (app->menu_idx == 0) ? (MENU_ITEM_COUNT - 1) : (app->menu_idx - 1);
        } else if(ev->key == InputKeyDown) {
            app->menu_idx = (uint8_t)((app->menu_idx + 1) % MENU_ITEM_COUNT);
        } else if(ev->key == InputKeyOk && ev->type == InputTypeShort) {
            enter_mode(app, (SuiteMode)(ModePager + app->menu_idx));
        }
        break;

    case ModePager:
        if(ev->key == InputKeyRight && ev->type == InputTypeShort) {
            app->pager_send_sub = true;
        } else if(ev->key == InputKeyLeft && ev->type == InputTypeShort) {
            app->pager_send_sub = false;
        } else if(app->pager_send_sub && ev->key == InputKeyUp) {
            app->quick_idx = (app->quick_idx == 0) ? (QUICK_MSG_COUNT - 1) : (app->quick_idx - 1);
        } else if(app->pager_send_sub && ev->key == InputKeyDown) {
            app->quick_idx = (uint8_t)((app->quick_idx + 1) % QUICK_MSG_COUNT);
        } else if(ev->key == InputKeyOk && ev->type == InputTypeShort && app->radio_ok) {
            if(!app->pager_send_sub) {
                ghost_node_send_beacon(&app->node, GHOST_PWR_HIGH);
                app_log(app, "> Beacon TX");
            } else if(app->quick_idx == QUICK_MSG_COUNT - 1) {
                ghost_deaddrop_pkt_t dd = {GHOST_DD_SYNC_REQ, 0, 0};
                ghost_node_send_deaddrop(&app->node, GHOST_ADDR_BROADCAST, &dd);
                app_log(app, "> DeadDrop SyncReq");
                app->pager_send_sub = false;
            } else {
                ghost_node_send_chat(
                    &app->node,
                    GHOST_ADDR_BROADCAST,
                    k_quick_msgs[app->quick_idx],
                    GHOST_FLAG_NONE);
                char sent[LOG_LINE_LEN];
                snprintf(sent, sizeof(sent), "> %s", k_quick_msgs[app->quick_idx]);
                app_log(app, sent);
                app->pager_send_sub = false;
            }
        }
        break;

    case ModeAirBridge:
        if(ev->key == InputKeyOk && ev->type == InputTypeShort) {
            app->node.airbridge_rx_enabled = !app->node.airbridge_rx_enabled;
        } else if(ev->key == InputKeyRight && ev->type == InputTypeShort) {
            airbridge_flipper_set_hid(&app->ab_state, !app->ab_state.usb_hid_active);
        }
        break;

    case ModePocketFax:
        if(ev->key == InputKeyUp && app->fax_cur_y > 0)
            app->fax_cur_y -= 2;
        else if(ev->key == InputKeyDown && (unsigned)(app->fax_cur_y + 2) < GHOST_FAX_HEIGHT)
            app->fax_cur_y += 2;
        else if(ev->key == InputKeyLeft && app->fax_cur_x > 0)
            app->fax_cur_x -= 2;
        else if(ev->key == InputKeyRight && ev->type == InputTypeLong && app->fax_fb) {
            ghost_fax_draw_ghost_stamp(app->fax_fb);
        } else if(ev->key == InputKeyRight && (unsigned)(app->fax_cur_x + 2) < GHOST_FAX_WIDTH) {
            app->fax_cur_x += 2;
        } else if(ev->key == InputKeyOk && ev->type == InputTypeShort && app->fax_fb) {
            bool cur = ghost_fax_get_pixel(app->fax_fb, app->fax_cur_x, app->fax_cur_y);
            ghost_fax_set_pixel(app->fax_fb, app->fax_cur_x, app->fax_cur_y, !cur);
            ghost_fax_set_pixel(app->fax_fb, (uint8_t)(app->fax_cur_x + 1), app->fax_cur_y, !cur);
            ghost_fax_set_pixel(app->fax_fb, app->fax_cur_x, (uint8_t)(app->fax_cur_y + 1), !cur);
            ghost_fax_set_pixel(
                app->fax_fb, (uint8_t)(app->fax_cur_x + 1), (uint8_t)(app->fax_cur_y + 1), !cur);
        } else if(ev->key == InputKeyOk && ev->type == InputTypeLong && app->fax_fb && app->radio_ok) {
            ghost_node_send_fax_image(
                &app->node, GHOST_ADDR_BROADCAST, ++app->fax_id_counter, app->fax_fb);
            ghost_streetpass_t sp = {0x1337, 1, "FLIP-1", "GHST"};
            ghost_node_send_streetpass(&app->node, &sp);
            beep_short(1200, 50);
        }
        break;

    case ModeGeigerFox:
        if(ev->key == InputKeyOk && ev->type == InputTypeShort) {
            app->geiger_audio = !app->geiger_audio;
        } else if(ev->key == InputKeyRight && ev->type == InputTypeShort) {
            app->fox_tx_mode = !app->fox_tx_mode;
        }
        break;

    case ModeAirSynth: {
        if(!app->radio_ok) break;
        ghost_synth_event_t sev = {0};
        if(ev->key == InputKeyUp) {
            sev.op = GHOST_SYNTH_DRUM_HIT;
            sev.note = 0;
            beep_short(90, 35);
        } else if(ev->key == InputKeyDown) {
            sev.op = GHOST_SYNTH_DRUM_HIT;
            sev.note = 1;
            beep_short(240, 35);
        } else if(ev->key == InputKeyLeft) {
            sev.op = GHOST_SYNTH_DRUM_HIT;
            sev.note = 2;
            beep_short(1800, 25);
        } else if(ev->key == InputKeyRight) {
            sev.op = GHOST_SYNTH_DRUM_HIT;
            sev.note = 3;
            beep_short(620, 30);
        } else if(ev->key == InputKeyOk && ev->type == InputTypeLong) {
            sev.op = GHOST_SYNTH_CLOCK;
            sev.velocity = 60; /* 120 BPM */
        } else if(ev->key == InputKeyOk) {
            sev.op = GHOST_SYNTH_NOTE_ON;
            sev.note = (uint8_t)(60 + (app->synth_octave++ % 12));
            sev.velocity = 110;
            sev.dur_ms = 90;
            beep_short(ghost_midi_to_hz(sev.note), 50);
        } else
            break;
        ghost_node_send_synth(&app->node, &sev);
        break;
    }

    case ModePhantomRF:
        if(!app->radio_ok) break;
        if(ev->key == InputKeyOk && ev->type == InputTypeShort) {
            app->phantom_sub = (uint8_t)((app->phantom_sub + 1) % 3);
            if(app->phantom_sub == 2) {
                ghost_phantom_sniffer_enter(
                    &app->node.radio, app->sniffer_ch, GHOST_RATE_1MBPS, false);
            }
        } else if(app->phantom_sub == 0) {
            if(ev->key == InputKeyUp)
                ghost_phantom_send_milight(
                    &app->node.radio,
                    0x1234,
                    app->milight_hue,
                    20,
                    GHOST_MILIGHT_ALL_ON,
                    ++app->milight_seq);
            else if(ev->key == InputKeyDown)
                ghost_phantom_send_milight(
                    &app->node.radio,
                    0x1234,
                    app->milight_hue,
                    20,
                    GHOST_MILIGHT_ALL_OFF,
                    ++app->milight_seq);
            else if(ev->key == InputKeyRight) {
                app->milight_hue += 16;
                ghost_phantom_send_milight(
                    &app->node.radio,
                    0x1234,
                    app->milight_hue,
                    20,
                    GHOST_MILIGHT_COLOR,
                    ++app->milight_seq);
            } else if(ev->key == InputKeyLeft) {
                app->milight_hue -= 16;
                ghost_phantom_send_milight(
                    &app->node.radio,
                    0x1234,
                    app->milight_hue,
                    20,
                    GHOST_MILIGHT_COLOR,
                    ++app->milight_seq);
            }
        } else if(app->phantom_sub == 1) {
            app->bayang.bind = (ev->key == InputKeyOk && ev->type == InputTypeLong);
            if(ev->key == InputKeyUp && app->bayang.throttle <= 960)
                app->bayang.throttle += 64;
            else if(ev->key == InputKeyDown && app->bayang.throttle >= 64)
                app->bayang.throttle -= 64;
            else if(ev->key == InputKeyLeft)
                app->bayang.yaw = 320;
            else if(ev->key == InputKeyRight)
                app->bayang.yaw = 700;
            ghost_phantom_send_bayang(&app->node.radio, &app->bayang, app->bayang_hop++);
        } else if(app->phantom_sub == 2) {
            if(ev->key == InputKeyRight && app->sniffer_ch < GHOST_ISM_MAX_CH)
                app->sniffer_ch++;
            else if(ev->key == InputKeyLeft && app->sniffer_ch > GHOST_ISM_MIN_CH)
                app->sniffer_ch--;
            ghost_phantom_sniffer_enter(
                &app->node.radio, app->sniffer_ch, GHOST_RATE_1MBPS, false);
        }
        break;

    case ModeSelfTest:
        if(ev->key == InputKeyOk && ev->type == InputTypeShort) {
            enter_mode(app, ModeSelfTest);
            if(app->selftest.spi_alive && app->selftest.reg_rw_ok && !app->radio_ok) {
                app->radio_ok = ghost_nrf24_init(
                    &app->node.radio,
                    app->node.room.rf_addr,
                    app->node.room.hop_table[0],
                    GHOST_RATE_1MBPS,
                    GHOST_PWR_HIGH);
            }
        }
        break;
    }
}

int32_t ghostpager_app(void* p) {
    (void)p;
    GhostSuiteApp* app = malloc(sizeof(GhostSuiteApp));
    memset(app, 0, sizeof(GhostSuiteApp));
    app->running = true;
    app->mode = ModeSplash;
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    flipper_hal_init(&app->hal_ctx, &app->hal);
    airbridge_flipper_init(&app->ab_state);

    ghost_node_callbacks_t cbs = {
        .on_chat = on_chat_cb,
        .on_beacon = on_beacon_cb,
        .on_ack = NULL,
        .on_airbridge_cmd = on_airbridge_cmd_cb,
        .on_airbridge_resp = NULL,
        .on_voice = NULL,
        .on_fax_chunk = on_fax_chunk_cb,
        .on_synth = on_synth_cb,
        .on_streetpass = on_streetpass_cb,
        .on_deaddrop = NULL,
        .user = app,
    };
    app->radio_ok = ghost_node_init(
        &app->node,
        &app->hal,
        GHOST_ROOM_DEFAULT,
        GHOST_NODE_ID,
        GHOST_DEV_FLIPPER,
        GHOST_CAP_TEXT_CHAT | GHOST_CAP_AIRBRIDGE | GHOST_CAP_IR_TX | GHOST_CAP_SUBGHZ_TX |
            GHOST_CAP_HID_BRIDGE | GHOST_CAP_AIRSYNTH | GHOST_CAP_PHANTOM_RF,
        GHOST_CALLSIGN,
        &cbs);

    app->splash_start_ms = app->hal.millis(app->hal.ctx);
    if(app->radio_ok) {
        app_log(app, "Argus 5V nRF24 ready");
    }
    beep_short(659, 40);
    beep_short(1047, 60);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, render_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent ev;
    while(app->running) {
        if(furi_message_queue_get(app->input_queue, &ev, 20) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            handle_input(app, &ev);
            furi_mutex_release(app->mutex);
        }

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        uint32_t now = app->hal.millis(app->hal.ctx);
        if(app->mode == ModeSplash) {
            if((now - app->splash_start_ms) >= 1500u) {
                enter_mode(app, app->radio_ok ? ModeMenu : ModeSelfTest);
            }
        } else if(app->radio_ok) {
            if(app->mode == ModePhantomRF && app->phantom_sub == 2) {
                uint8_t raw[32];
                if(ghost_phantom_sniffer_poll(&app->node.radio, raw)) {
                    memcpy(app->sniffer_last, raw, sizeof(app->sniffer_last));
                    app->sniffer_hits++;
                }
            } else if(app->mode == ModeGeigerFox) {
                ghost_node_poll(&app->node);
                if(app->fox_tx_mode && (now - app->last_fox_tx_ms) >= 1200u) {
                    app->last_fox_tx_ms = now;
                    ghost_node_send_foxhunt_burst(&app->node);
                }
                if((now - app->last_geiger_ms) >= 180u) {
                    app->last_geiger_ms = now;
                    ghost_geiger_sweep(&app->node.radio, &app->geiger);
                    if(app->geiger_audio && app->geiger.energy_pct > 15u) {
                        beep_short(app->geiger.tone_hz, 12);
                    }
                }
            } else if(app->mode != ModeSelfTest && app->mode != ModePhantomRF) {
                ghost_node_poll(&app->node);
            }
        }
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);
    }

    exit_current_mode(app);
    airbridge_flipper_deinit(&app->ab_state);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    flipper_hal_deinit(&app->hal_ctx);
    furi_message_queue_free(app->input_queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
