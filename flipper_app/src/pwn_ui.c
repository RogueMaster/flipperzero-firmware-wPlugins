#include "pwn_ui.h"
#include "pwn_protocol.h"

#include <stdio.h>
#include <string.h>

// --- Helpers ---

static void draw_main_screen(Canvas* canvas, PwnagotchiApp* app) {
    PwnState* s = app->state;
    char buf[64];

    const char* mode_short;
    switch(s->mode) {
        case PwnModeAutoPassive: mode_short = "PASS"; break;
        case PwnModeAutoActive:  mode_short = "ACT"; break;
        case PwnModeManualAttack:mode_short = "ATK"; break;
        default:                 mode_short = "IDLE"; break;
    }

    // Top bar: LINK left, mode center, channel right.
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 9, s->link_ok ? "LINK" : "----");
    canvas_draw_str_aligned(canvas, 64, 9, AlignCenter, AlignBottom, mode_short);
    snprintf(buf, sizeof(buf), "CH%u", (unsigned)s->channel);
    canvas_draw_str_aligned(canvas, 127, 9, AlignRight, AlignBottom, buf);

    bool attacking = (s->attack_target[0] != '\0' &&
                      strcmp(s->attack_target, "-") != 0);

    // The ESP keeps "angry" for a while after deauth; once the attack has
    // stopped, show a neutral face/mood instead.
    PwnMood disp_mood = s->mood;
    if(!attacking && disp_mood == PwnMoodAngry) {
        disp_mood = PwnMoodBored;
    }

    // Face (center)
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 22, AlignCenter, AlignCenter,
                            pwn_mood_face(disp_mood));

    // While attacking, replace the mood with the target SSID.
    canvas_set_font(canvas, FontSecondary);
    if(attacking) {
        char ssid[PWN_SSID_MAX] = {0};
        for(uint8_t i = 0; i < s->ap_count; i++) {
            if(strcmp(s->aps[i].bssid, s->attack_target) == 0) {
                strncpy(ssid, s->aps[i].ssid, sizeof(ssid) - 1);
                break;
            }
        }
        if(ssid[0] == '\0') {
            strncpy(ssid, s->attack_target, sizeof(ssid) - 1);
        }
        snprintf(buf, sizeof(buf), "attacking %.11s", ssid);
    } else {
        snprintf(buf, sizeof(buf), "%s", pwn_mood_name(disp_mood));
    }
    canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignTop, buf);

    // Counters: APs/clients/handshakes/PMKIDs + deauths/EAPOL/RSSI.
    uint16_t total_clients = 0;
    for(uint8_t i = 0; i < s->ap_count; i++) {
        total_clients += s->aps[i].clients;
    }
    snprintf(buf, sizeof(buf), "AP%u C%u  HS%lu PK%lu",
             (unsigned)s->ap_count, (unsigned)total_clients,
             (unsigned long)s->handshakes, (unsigned long)s->pmkids);
    canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignTop, buf);

    snprintf(buf, sizeof(buf), "DX%lu EP%lu %ddB",
             (unsigned long)s->deauths, (unsigned long)s->eapol_frames,
             s->rssi);
    canvas_draw_str_aligned(canvas, 64, 55, AlignCenter, AlignTop, buf);
}

static void take_ap_snapshot(PwnagotchiApp* app) {
    PwnState* s = app->state;
    pwn_state_lock(s);
    uint8_t count = pwn_state_sort_aps_by_rssi(s);
    app->list_count = count;
    for(uint8_t i = 0; i < count && i < PWN_AP_MAX; i++) {
        strncpy(app->list_bssids[i], s->aps[i].bssid, 17);
        app->list_bssids[i][17] = '\0';
    }
    pwn_state_unlock(s);
    if(app->list_selected >= count && count > 0) {
        app->list_selected = count - 1;
    }
    if(app->list_scroll >= count) {
        app->list_scroll = (count > 0) ? count - 1 : 0;
    }
}

static void draw_ap_list_screen(Canvas* canvas, PwnagotchiApp* app) {
    PwnState* s = app->state;
    char buf[64];

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 10, "AP List");

    const uint8_t count = app->list_count;

    if(count == 0) {
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter,
                                "No APs yet");
        canvas_draw_str(canvas, 0, 63, "B:Back");
        return;
    }

    // Clamp selection/scroll
    if(app->list_selected >= count) app->list_selected = count - 1;
    if(app->list_scroll >= count) app->list_scroll = count - 1;

    // Visible rows: 5 rows starting at y=16
    const uint8_t row_h = 8;
    const uint8_t visible = 5;
    const uint8_t start_y = 16;

    // Adjust scroll
    if(app->list_selected < app->list_scroll) {
        app->list_scroll = app->list_selected;
    }
    if(app->list_selected >= app->list_scroll + visible) {
        app->list_scroll = app->list_selected - visible + 1;
    }

    pwn_state_lock(s);
    for(uint8_t i = 0; i < visible && (app->list_scroll + i) < count; i++) {
        uint8_t idx = app->list_scroll + i;
        uint8_t y = start_y + i * row_h;

        // Find AP in state->aps by BSSID
        PwnApEntry* ap = NULL;
        for(uint8_t k = 0; k < s->ap_count; k++) {
            if(strcmp(s->aps[k].bssid, app->list_bssids[idx]) == 0) {
                ap = &s->aps[k];
                break;
            }
        }
        if(ap == NULL) continue;

        if(idx == app->list_selected) {
            canvas_draw_box(canvas, 0, y - 1, 128, row_h);
            canvas_set_color(canvas, ColorWhite);
        }

        // SSID (truncated) or <hidden>
        const char* ssid = (ap->ssid[0] != '\0') ? ap->ssid : "<hidden>";
        snprintf(buf, sizeof(buf), "%.12s", ssid);
        canvas_draw_str(canvas, 0, y + 6, buf);

        // RSSI
        snprintf(buf, sizeof(buf), "%d", ap->rssi);
        canvas_draw_str(canvas, 88, y + 6, buf);

        // Channel
        snprintf(buf, sizeof(buf), "C%u", ap->channel);
        canvas_draw_str(canvas, 108, y + 6, buf);

        if(idx == app->list_selected) {
            canvas_set_color(canvas, ColorBlack);
        }
    }
    pwn_state_unlock(s);

    // Scrollbar
    if(count > visible) {
        uint8_t sb_h = 45;
        uint8_t sb_pos = (app->list_scroll * sb_h) / count;
        canvas_draw_line(canvas, 126, start_y, 126, start_y + sb_h);
        canvas_draw_box(canvas, 125, start_y + sb_pos, 3, 4);
    }

    snprintf(buf, sizeof(buf), "%u/%u  OK:Sel B:Back", app->list_selected + 1, count);
    canvas_draw_str(canvas, 0, 63, buf);
}

static void draw_hs_list_screen(Canvas* canvas, PwnagotchiApp* app) {
    PwnState* s = app->state;
    char buf[64];

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 10, "Captured HS");

    // Gather captured APs.
    uint8_t idxs[PWN_AP_MAX];
    uint8_t n = 0;
    for(uint8_t i = 0; i < s->ap_count && n < PWN_AP_MAX; i++) {
        if(s->aps[i].captured) idxs[n++] = i;
    }

    if(n == 0) {
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter,
                                "No handshakes yet");
        canvas_draw_str(canvas, 0, 63, "B:Back");
        return;
    }

    const uint8_t row_h = 9;
    const uint8_t visible = 4;
    const uint8_t start_y = 20;

    if(app->hs_selected >= n) app->hs_selected = n - 1;
    if(app->hs_selected < app->hs_scroll) app->hs_scroll = app->hs_selected;
    if(app->hs_selected >= app->hs_scroll + visible) {
        app->hs_scroll = app->hs_selected - visible + 1;
    }

    for(uint8_t i = 0; i < visible && (app->hs_scroll + i) < n; i++) {
        uint8_t idx = app->hs_scroll + i;
        PwnApEntry* ap = &s->aps[idxs[idx]];
        uint8_t y = start_y + i * row_h;

        if(idx == app->hs_selected) {
            canvas_draw_box(canvas, 0, y - 1, 128, row_h);
            canvas_set_color(canvas, ColorWhite);
        }

        const char* ssid = ap->ssid[0] ? ap->ssid : "<hidden>";
        snprintf(buf, sizeof(buf), "%.12s", ssid);
        canvas_draw_str(canvas, 2, y + 7, buf);

        const char* tag = (ap->has_hs && ap->has_pmkid) ? "HS+PK"
                          : ap->has_hs                    ? "HS"
                          : ap->has_pmkid                 ? "PK"
                                                          : "CAP";
        canvas_draw_str_aligned(canvas, 126, y + 7, AlignRight, AlignBottom, tag);

        if(idx == app->hs_selected) {
            canvas_set_color(canvas, ColorBlack);
        }
    }

    snprintf(buf, sizeof(buf), "%u/%u  B:Back", app->hs_selected + 1, n);
    canvas_draw_str(canvas, 0, 63, buf);
}

static void draw_target_screen(Canvas* canvas, PwnagotchiApp* app) {
    PwnState* s = app->state;
    char buf[64];

    PwnApEntry ap_copy;
    bool found = false;

    pwn_state_lock(s);
    if(app->selected_bssid[0] != '\0') {
        for(uint8_t i = 0; i < s->ap_count; i++) {
            if(strcmp(s->aps[i].bssid, app->selected_bssid) == 0) {
                ap_copy = s->aps[i];
                found = true;
                break;
            }
        }
    }
    if(!found && app->list_selected < s->ap_count) {
        ap_copy = s->aps[app->list_selected];
        found = true;
    }
    pwn_state_unlock(s);

    canvas_set_font(canvas, FontSecondary);
    if(!found) {
        canvas_draw_str(canvas, 0, 10, "Target");
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter, "No AP");
        canvas_draw_str(canvas, 0, 63, "B:Back");
        return;
    }

    const PwnApEntry* ap = &ap_copy;

    // Header includes client count, leaving three well-spaced body lines.
    snprintf(buf, sizeof(buf), "Target  c:%u%s", ap->clients,
             ap->captured ? " CAP" : "");
    canvas_draw_str(canvas, 0, 10, buf);

    uint8_t y = 20;
    snprintf(buf, sizeof(buf), "SSID %.14s%s",
             ap->ssid[0] ? ap->ssid : "<hidden>",
             ap->captured ? " *" : "");
    canvas_draw_str(canvas, 0, y, buf);
    y += 9;

    snprintf(buf, sizeof(buf), "B:%.17s", ap->bssid);
    canvas_draw_str(canvas, 0, y, buf);
    y += 9;

    snprintf(buf, sizeof(buf), "CH%u %ddB %.10s", ap->channel, ap->rssi,
             ap->security);
    canvas_draw_str(canvas, 0, y, buf);

    // Horizontal action row (keeps all three actions visible on 128x64).
    const char* actions[] = {"ATTACK", "BLACK", "BACK"};
    const uint8_t action_w = 42;
    const uint8_t action_y = 52;

    bool is_bl = pwn_blacklist_contains(app->blacklist, ap->bssid);
    if(is_bl) actions[1] = "UNBL";

    pwn_state_lock(s);
    bool is_attacking = (strcmp(s->attack_target, ap->bssid) == 0 &&
                         s->attack_target[0] != '\0' &&
                         strcmp(s->attack_target, "-") != 0);
    pwn_state_unlock(s);
    if(is_attacking) actions[0] = "STOP";

    for(uint8_t i = 0; i < 3; i++) {
        const uint8_t x = i * action_w;
        if(i == app->target_action) {
            canvas_draw_box(canvas, x, action_y, action_w, 11);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, x + action_w / 2, action_y + 9,
                                AlignCenter, AlignBottom, actions[i]);
        if(i == app->target_action) {
            canvas_set_color(canvas, ColorBlack);
        }
    }
}

static void draw_settings_screen(Canvas* canvas, PwnagotchiApp* app) {
    char buf[64];
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 10, "Settings");

    const char* auto_labels[] = {"Off", "Passive", "Active"};
    const uint8_t n_rows = 4;
    const uint8_t row_h = 10;
    const uint8_t start_y = 22;

    if(app->settings_row >= n_rows) app->settings_row = n_rows - 1;

    for(uint8_t row = 0; row < n_rows; row++) {
        uint8_t y = start_y + row * row_h;
        if(row == app->settings_row) {
            canvas_draw_box(canvas, 0, y - 7, 128, 9);
            canvas_set_color(canvas, ColorWhite);
        }

        switch(row) {
            case 0:
                snprintf(buf, sizeof(buf), "Mode: %s",
                         auto_labels[app->settings.auto_mode]);
                break;
            case 1:
                snprintf(buf, sizeof(buf), "Hop: %s",
                         app->settings.hop ? "ON" : "OFF");
                break;
            case 2:
                if(app->settings.hop) {
                    snprintf(buf, sizeof(buf), "Channel: AUTO");
                } else {
                    snprintf(buf, sizeof(buf), "Channel: %u",
                             (unsigned)app->settings.channel);
                }
                break;
            case 3:
                snprintf(buf, sizeof(buf), "Clear BL");
                break;
            default:
                buf[0] = '\0';
                break;
        }
        canvas_draw_str(canvas, 4, y, buf);
        if(row == app->settings_row) {
            canvas_set_color(canvas, ColorBlack);
        }
    }

    canvas_draw_str(canvas, 0, 63, "L/R:Change B:Back");
}

static void draw_blacklist_screen(Canvas* canvas, PwnagotchiApp* app) {
    char buf[64];
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 10, "Blacklist");

    uint8_t count = pwn_blacklist_count(app->blacklist);
    if(count == 0) {
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignCenter,
                                "Empty");
        canvas_draw_str(canvas, 0, 63, "B:Back");
        return;
    }

    const uint8_t row_h = 10;
    const uint8_t visible = 4;
    const uint8_t start_y = 18;

    if(app->bl_scroll >= count) app->bl_scroll = count - 1;

    for(uint8_t i = 0; i < visible && (app->bl_scroll + i) < count; i++) {
        uint8_t idx = app->bl_scroll + i;
        uint8_t y = start_y + i * row_h;
        const char* bssid = pwn_blacklist_at(app->blacklist, idx);
        const char* ssid = pwn_blacklist_ssid_at(app->blacklist, idx);
        const char* label =
            (ssid && ssid[0] != '\0') ? ssid : (bssid ? bssid : "?");

        if(i == 0) {
            canvas_draw_box(canvas, 0, y - 1, 128, row_h);
            canvas_set_color(canvas, ColorWhite);
        }

        snprintf(buf, sizeof(buf), "%.20s", label);
        canvas_draw_str(canvas, 4, y + 7, buf);
        if(i == 0) {
            canvas_set_color(canvas, ColorBlack);
        }
    }

    snprintf(buf, sizeof(buf), "%u items OK:Del B:Back", count);
    canvas_draw_str(canvas, 0, 63, buf);
}

static void draw_log_screen(Canvas* canvas, PwnagotchiApp* app) {
    PwnState* s = app->state;
    char buf[PWN_LOG_LINE_LEN + 4];

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 0, 10, "Log");

    pwn_state_lock(s);
    uint8_t count = s->log_count;
    uint8_t total_lines = 4; // visible lines (leave room for the hint)

    // Show most recent at top, scrolling from bottom.
    for(uint8_t i = 0; i < total_lines; i++) {
        uint8_t log_idx_from_bottom = i + app->log_scroll;
        if(log_idx_from_bottom >= count) break;

        // Most recent = log_head-1, going backwards
        uint8_t real_idx = (s->log_head + PWN_LOG_DEPTH - 1 - log_idx_from_bottom) % PWN_LOG_DEPTH;
        uint8_t y = 18 + i * 8;

        snprintf(buf, sizeof(buf), "%.28s", s->log[real_idx]);
        canvas_draw_str(canvas, 0, y + 7, buf);
    }
    pwn_state_unlock(s);

    canvas_draw_str(canvas, 0, 63, "Up/Dn:Scroll B:Back");
}

static void draw_confirm_screen(Canvas* canvas, PwnagotchiApp* app) {
    if(app->confirm_action == PwnConfirmAttack) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop,
                                "Arm deauth? L/R");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 18, AlignCenter, AlignTop,
                                "Target:");
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignTop,
                                app->confirm_target);
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignTop,
                                app->settings.attack_until_hs
                                    ? "Stop: 1st valid HS"
                                    : "Stop: after 5 min");
    } else if(app->confirm_action == PwnConfirmAutoActive) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop,
                                "Auto Active?");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 18, AlignCenter, AlignTop,
                                "Deauth APs with clients");
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignTop,
                                "Only non-blacklisted");
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignTop,
                                "TTL 5 min");
    }

    canvas_draw_str_aligned(canvas, 32, 63, AlignCenter, AlignBottom, "OK:Yes");
    canvas_draw_str_aligned(canvas, 96, 63, AlignCenter, AlignBottom, "B:No");
}

void pwn_ui_draw(Canvas* canvas, void* context) {
    PwnagotchiApp* app = context;
    furi_check(app != NULL);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    pwn_state_lock(app->state);
    switch(app->screen) {
        case PwnScreenMain:     draw_main_screen(canvas, app); break;
        case PwnScreenApList:   draw_ap_list_screen(canvas, app); break;
        case PwnScreenTarget:   draw_target_screen(canvas, app); break;
        case PwnScreenSettings: draw_settings_screen(canvas, app); break;
        case PwnScreenBlacklist:draw_blacklist_screen(canvas, app); break;
        case PwnScreenLog:      draw_log_screen(canvas, app); break;
        case PwnScreenConfirm:  draw_confirm_screen(canvas, app); break;
        case PwnScreenHsList:   draw_hs_list_screen(canvas, app); break;
    }
    pwn_state_unlock(app->state);
}

// --- Input ---

static void input_main(PwnagotchiApp* app, InputEvent* event) {
    if(event->key == InputKeyOk) {
        app->screen = PwnScreenApList;
        app->list_selected = 0;
        app->list_scroll = 0;
        take_ap_snapshot(app);
    } else if(event->key == InputKeyRight) {
        app->screen = PwnScreenSettings;
        app->settings_row = 0;
        app->settings_scroll = 0;
    } else if(event->key == InputKeyLeft) {
        app->screen = PwnScreenLog;
        app->log_scroll = 0;
    } else if(event->key == InputKeyUp) {
        app->screen = PwnScreenHsList;
        app->hs_selected = 0;
        app->hs_scroll = 0;
    } else if(event->key == InputKeyDown) {
        app->screen = PwnScreenBlacklist;
        app->bl_scroll = 0;
    } else if(event->key == InputKeyBack) {
        furi_semaphore_release(app->exit_sem);
    }
}

static void input_ap_list(PwnagotchiApp* app, InputEvent* event) {
    const uint8_t count = app->list_count;

    if(event->key == InputKeyUp) {
        if(app->list_selected > 0) app->list_selected--;
    } else if(event->key == InputKeyDown) {
        if(count > 0 && app->list_selected < count - 1) app->list_selected++;
    } else if(event->key == InputKeyOk) {
        if(count > 0) {
            strncpy(app->selected_bssid,
                    app->list_bssids[app->list_selected],
                    sizeof(app->selected_bssid) - 1);
            app->selected_bssid[sizeof(app->selected_bssid) - 1] = '\0';
            app->screen = PwnScreenTarget;
            app->target_action = 0;
        }
    } else if(event->key == InputKeyBack) {
        app->screen = PwnScreenMain;
    }
}

static void input_hs_list(PwnagotchiApp* app, InputEvent* event) {
    PwnState* s = app->state;
    pwn_state_lock(s);

    uint8_t idxs[PWN_AP_MAX];
    uint8_t n = 0;
    for(uint8_t i = 0; i < s->ap_count && n < PWN_AP_MAX; i++) {
        if(s->aps[i].captured) idxs[n++] = i;
    }

    if(event->key == InputKeyUp) {
        if(app->hs_selected > 0) app->hs_selected--;
    } else if(event->key == InputKeyDown) {
        if(n > 0 && app->hs_selected < n - 1) app->hs_selected++;
    } else if(event->key == InputKeyOk) {
        if(n > 0 && app->hs_selected < n) {
            strncpy(app->selected_bssid, s->aps[idxs[app->hs_selected]].bssid,
                    sizeof(app->selected_bssid) - 1);
            app->selected_bssid[sizeof(app->selected_bssid) - 1] = '\0';
            app->screen = PwnScreenTarget;
            app->target_action = 0;
        }
    } else if(event->key == InputKeyBack || event->key == InputKeyLeft) {
        app->screen = PwnScreenMain;
    }

    pwn_state_unlock(s);
}

static void input_settings(PwnagotchiApp* app, InputEvent* event) {
    if(event->key == InputKeyUp) {
        if(app->settings_row > 0) app->settings_row--;
    } else if(event->key == InputKeyDown) {
        if(app->settings_row < 3) app->settings_row++;
    } else if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        bool inc = (event->key == InputKeyRight);
        switch(app->settings_row) {
            case 0: { // Mode: Off/Passive/Active, circular both ways
                PwnAutoMode next =
                    (PwnAutoMode)((app->settings.auto_mode + (inc ? 1 : 2)) % 3);
                if(next == PwnAutoActive) {
                    app->confirm_action = PwnConfirmAutoActive;
                    app->screen = PwnScreenConfirm;
                    return;
                }
                app->settings.auto_mode = next;
                pwn_uart_send(app->uart,
                              next == PwnAutoOff ? "AUTO OFF" : "AUTO PASSIVE");
                if(app->pcap_for_attack) {
                    pwn_pcap_stop(app->pcap);
                    app->pcap_for_attack = false;
                    app->attack_seen = false;
                }
                break;
            }
            case 1: // Hop
                app->settings.hop = !app->settings.hop;
                pwn_uart_send(app->uart, app->settings.hop ? "HOP ON" : "HOP OFF");
                break;
            case 2: { // Channel 1..13, circular
                if(!app->settings.hop) {
                    if(inc) {
                        app->settings.channel =
                            (app->settings.channel >= 13) ? 1
                                                          : app->settings.channel + 1;
                    } else {
                        app->settings.channel =
                            (app->settings.channel <= 1) ? 13
                                                         : app->settings.channel - 1;
                    }
                    char cmd[20];
                    snprintf(cmd, sizeof(cmd), "CHANNEL %u", (unsigned)app->settings.channel);
                    pwn_uart_send(app->uart, cmd);
                }
                break;
            }
            default:
                break;
        }
    } else if(event->key == InputKeyOk) {
        if(app->settings_row == 3) {
            pwn_blacklist_clear(app->blacklist);
            pwn_blacklist_save(app->blacklist);
            pwn_uart_send(app->uart, "BL CLEAR");
            pwn_state_add_log(app->state, "BL cleared");
        }
    } else if(event->key == InputKeyBack) {
        app->screen = PwnScreenMain;
    }
}

static void input_target(PwnagotchiApp* app, InputEvent* event) {
    PwnState* s = app->state;

    if(event->key == InputKeyLeft) {
        app->target_action = (app->target_action == 0) ? 2 : app->target_action - 1;
    } else if(event->key == InputKeyRight) {
        app->target_action = (app->target_action == 2) ? 0 : app->target_action + 1;
    } else if(event->key == InputKeyOk) {
        char target[18];
        strncpy(target, app->selected_bssid, sizeof(target) - 1);
        target[sizeof(target) - 1] = '\0';
        if(target[0] == '\0') return;

        switch(app->target_action) {
            case 0: // Attack/Stop
            {
                pwn_state_lock(s);
                bool attacking = (strcmp(s->attack_target, target) == 0);
                pwn_state_unlock(s);

                if(attacking) {
                    pwn_uart_send(app->uart, "STOP");
                } else {
                    // Need confirm (ARM)
                    strncpy(app->confirm_target, target, sizeof(app->confirm_target) - 1);
                    app->confirm_target[sizeof(app->confirm_target) - 1] = '\0';
                    app->confirm_action = PwnConfirmAttack;
                    app->screen = PwnScreenConfirm;
                }
                break;
            }
            case 1: // Blacklist toggle
                if(pwn_blacklist_contains(app->blacklist, target)) {
                    char cmd[32];
                    snprintf(cmd, sizeof(cmd), "BL DEL bssid=%.17s", target);
                    pwn_uart_send(app->uart, cmd);
                    pwn_blacklist_remove(app->blacklist, target);
                    pwn_blacklist_save(app->blacklist);
                    pwn_state_add_log(app->state, "BL del %s", target);
                } else {
                    char target_ssid[PWN_SSID_MAX] = {0};
                    pwn_state_lock(s);
                    for(uint8_t i = 0; i < s->ap_count; i++) {
                        if(strcmp(s->aps[i].bssid, target) == 0) {
                            strncpy(target_ssid, s->aps[i].ssid,
                                    sizeof(target_ssid) - 1);
                            break;
                        }
                    }
                    pwn_state_unlock(s);

                    pwn_blacklist_add(app->blacklist, target, target_ssid);
                    pwn_blacklist_save(app->blacklist);
                    char cmd[32];
                    snprintf(cmd, sizeof(cmd), "BL ADD bssid=%.17s", target);
                    pwn_uart_send(app->uart, cmd);
                    // Remove from local AP list
                    pwn_state_lock(s);
                    pwn_state_remove_ap(s, target);
                    pwn_state_unlock(s);
                    pwn_state_add_log(app->state, "BL add %s",
                                      target_ssid[0] ? target_ssid : target);
                }
                // Rebuild the AP snapshot so the blacklisted entry disappears
                // instead of leaving an empty, selectable row.
                take_ap_snapshot(app);
                app->list_selected = 0;
                app->list_scroll = 0;
                app->screen = PwnScreenApList;
                break;
            case 2: // Back
                app->screen = PwnScreenApList;
                break;
        }
    } else if(event->key == InputKeyBack) {
        app->screen = PwnScreenApList;
    }
}

static void input_blacklist(PwnagotchiApp* app, InputEvent* event) {
    uint8_t count = pwn_blacklist_count(app->blacklist);

    if(event->key == InputKeyUp) {
        if(app->bl_scroll > 0) app->bl_scroll--;
    } else if(event->key == InputKeyDown) {
        if(count > 0 && app->bl_scroll < count - 1) app->bl_scroll++;
    } else if(event->key == InputKeyOk) {
        // Delete selected
        const char* bssid = pwn_blacklist_at(app->blacklist, app->bl_scroll);
        if(bssid) {
            char cmd[32];
            snprintf(cmd, sizeof(cmd), "BL DEL bssid=%.17s", bssid);
            pwn_uart_send(app->uart, cmd);
            pwn_blacklist_remove(app->blacklist, bssid);
            pwn_blacklist_save(app->blacklist);
            if(app->bl_scroll >= pwn_blacklist_count(app->blacklist) &&
               app->bl_scroll > 0) {
                app->bl_scroll--;
            }
        }
    } else if(event->key == InputKeyLeft) {
        // Clear all
        pwn_blacklist_clear(app->blacklist);
        pwn_blacklist_save(app->blacklist);
        pwn_uart_send(app->uart, "BL CLEAR");
        app->bl_scroll = 0;
    } else if(event->key == InputKeyBack) {
        app->screen = PwnScreenMain;
    }
}

static void input_log(PwnagotchiApp* app, InputEvent* event) {
    PwnState* s = app->state;
    pwn_state_lock(s);
    uint8_t count = s->log_count;
    pwn_state_unlock(s);

    if(event->key == InputKeyUp) {
        if(app->log_scroll + 1 < count) app->log_scroll++;
    } else if(event->key == InputKeyDown) {
        if(app->log_scroll > 0) app->log_scroll--;
    } else if(event->key == InputKeyBack || event->key == InputKeyLeft) {
        app->screen = PwnScreenMain;
    }
}

static void input_confirm(PwnagotchiApp* app, InputEvent* event) {
    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        // Toggle attack duration on the attack confirm screen.
        if(app->confirm_action == PwnConfirmAttack) {
            app->settings.attack_until_hs = !app->settings.attack_until_hs;
        }
        return;
    }

    if(event->key == InputKeyOk) {
        // Confirmed: send commands
        if(app->confirm_action == PwnConfirmAttack) {
            // Restart recording under the target SSID so the filename is
            // <ssid>_<date>.pcap.
            char target_name[PWN_SSID_MAX] = {0};
            pwn_state_lock(app->state);
            for(uint8_t i = 0; i < app->state->ap_count; i++) {
                if(strcmp(app->state->aps[i].bssid, app->confirm_target) == 0) {
                    strncpy(target_name, app->state->aps[i].ssid,
                            sizeof(target_name) - 1);
                    break;
                }
            }
            pwn_state_unlock(app->state);

            pwn_pcap_stop(app->pcap);
            pwn_pcap_set_target(app->pcap,
                                target_name[0] ? target_name : app->confirm_target);
            if(!pwn_pcap_start(app->pcap)) {
                pwn_state_add_log(app->state, "PCAP open failed");
            } else {
                app->pcap_for_attack = true;
                app->attack_seen = false;
            }
            app->attack_stop_sent = false;
            pwn_uart_send(app->uart, "STRICT OFF");
            pwn_uart_send(app->uart, "ARM 300");
            char cmd[48];
            snprintf(cmd, sizeof(cmd), "ATTACK bssid=%.17s ttl=300", app->confirm_target);
            pwn_uart_send(app->uart, cmd);
            app->screen = PwnScreenTarget;
        } else if(app->confirm_action == PwnConfirmAutoActive) {
            app->settings.auto_mode = PwnAutoActive;
            // Auto Active spans multiple APs, so use an "auto" prefix.
            pwn_pcap_stop(app->pcap);
            pwn_pcap_set_target(app->pcap, "auto");
            if(pwn_pcap_start(app->pcap)) {
                app->pcap_for_attack = true;
                app->attack_seen = false;
            } else {
                pwn_state_add_log(app->state, "PCAP open failed");
            }
            pwn_uart_send(app->uart, "STRICT OFF");
            pwn_uart_send(app->uart, "ARM 300");
            pwn_uart_send(app->uart, "AUTO ACTIVE ttl=300");
            app->screen = PwnScreenSettings;
        }
        app->confirm_action = PwnConfirmNone;
    } else if(event->key == InputKeyBack) {
        // Cancelled
        if(app->confirm_action == PwnConfirmAttack) {
            app->screen = PwnScreenTarget;
        } else {
            app->screen = PwnScreenSettings;
        }
        app->confirm_action = PwnConfirmNone;
    }
}

void pwn_ui_handle_input(PwnagotchiApp* app, InputEvent* event) {
    if(event->type != InputTypePress && event->type != InputTypeRepeat) {
        return;
    }

    switch(app->screen) {
        case PwnScreenMain:      input_main(app, event); break;
        case PwnScreenApList:    input_ap_list(app, event); break;
        case PwnScreenTarget:    input_target(app, event); break;
        case PwnScreenSettings:  input_settings(app, event); break;
        case PwnScreenBlacklist: input_blacklist(app, event); break;
        case PwnScreenLog:       input_log(app, event); break;
        case PwnScreenConfirm:   input_confirm(app, event); break;
        case PwnScreenHsList:    input_hs_list(app, event); break;
    }

    view_port_update(app->view_port);
}
