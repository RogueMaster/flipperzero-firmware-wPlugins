#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "pwn_ui.h"
#include "pwn_protocol.h"
#include "pwn_state.h"
#include "pwn_uart.h"
#include "pwn_pcap.h"
#include "pwn_blacklist.h"

#define PWN_UART_BAUD          115200
#define PWN_LINK_TIMEOUT_TICKS 5000
#define PWN_AP_AGE_TIMEOUT_MS  15000

static void pwn_uart_line_callback(const char* line, void* context) {
    GotchiFlipApp* app = context;
    pwn_protocol_handle_line(app->state, app->pcap, line);
    view_port_update(app->view_port);
}

static void pwn_send_startup(GotchiFlipApp* app);

static void pwn_timer_callback(void* context) {
    GotchiFlipApp* app = context;
    bool changed = false;
    bool link_ok = false;

    pwn_state_lock(app->state);

    // Link timeout
    if(app->state->link_ok &&
       furi_get_tick() - app->state->last_rx_tick > PWN_LINK_TIMEOUT_TICKS) {
        app->state->link_ok = false;
        app->state->scanning = false;
        changed = true;
    }

    // AP aging (15s)
    uint32_t now = furi_get_tick();
    uint8_t before = app->state->ap_count;
    pwn_state_age_aps(app->state, now, PWN_AP_AGE_TIMEOUT_MS);
    if(app->state->ap_count != before) {
        changed = true;
    }

    link_ok = app->state->link_ok;

    const bool target_valid =
        (app->state->attack_target[0] != '\0' && strcmp(app->state->attack_target, "-") != 0);
    if(target_valid) {
        app->attack_seen = true;
    }

    // Stop recording when an attack / Auto Active session ends.
    bool stop_pcap = false;
    if(app->pcap_for_attack && app->attack_seen && pwn_pcap_is_recording(app->pcap) &&
       app->state->mode != PwnModeAutoActive && !target_valid) {
        stop_pcap = true;
        app->pcap_for_attack = false;
        app->attack_seen = false;
        pwn_state_add_log(app->state, "pcap stop");
        changed = true;
    }

    // "Until first HS" attack mode: send STOP once the target is captured.
    if(app->state->attack_target[0] == '\0' || strcmp(app->state->attack_target, "-") == 0) {
        app->attack_stop_sent = false;
    } else if(app->settings.attack_until_hs && !app->attack_stop_sent) {
        for(uint8_t i = 0; i < app->state->ap_count; i++) {
            if(strcmp(app->state->aps[i].bssid, app->state->attack_target) == 0 &&
               app->state->aps[i].captured) {
                pwn_uart_send(app->uart, "STOP");
                app->attack_stop_sent = true;
                pwn_state_add_log(app->state, "attack stop (HS)");
                changed = true;
                break;
            }
        }
    }

    pwn_state_unlock(app->state);

    if(stop_pcap) {
        pwn_pcap_stop(app->pcap);
    }

    // Startup/retry: the ESP32 may boot after the FAP. Do not send the
    // full sequence until it has answered at least once.
    if(app->uart_started) {
        if(!link_ok) {
            if(app->startup_done) {
                app->startup_done = false;
                pwn_state_add_log(app->state, "link lost, retry");
            }
            pwn_uart_send(app->uart, "PING");
        } else if(!app->startup_done) {
            pwn_send_startup(app);
            app->startup_done = true;
        }
    }

    if(changed) {
        view_port_update(app->view_port);
    }
}

static void pwn_input_callback(InputEvent* event, void* context) {
    GotchiFlipApp* app = context;
    pwn_ui_handle_input(app, event);
}

static void pwn_send_startup(GotchiFlipApp* app) {
    // Startup sequence per protocol:
    // PING, VERSION, BL CLEAR, BL ADD..., SCAN START, AUTO PASSIVE, STATUS
    pwn_uart_send(app->uart, "PING");
    pwn_uart_send(app->uart, "VERSION");
    pwn_uart_send(app->uart, "BL CLEAR");

    // Sync blacklist
    uint8_t count = pwn_blacklist_count(app->blacklist);
    for(uint8_t i = 0; i < count; i++) {
        const char* bssid = pwn_blacklist_at(app->blacklist, i);
        if(bssid) {
            char cmd[36];
            snprintf(cmd, sizeof(cmd), "BL ADD bssid=%s", bssid);
            pwn_uart_send(app->uart, cmd);
        }
    }

    pwn_uart_send(app->uart, "SCAN START");
    pwn_uart_send(app->uart, "AUTO PASSIVE");
    {
        char cmd[24];
        snprintf(cmd, sizeof(cmd), "AUTO TIMEOUT %u", (unsigned)app->settings.aa_timeout_s);
        pwn_uart_send(app->uart, cmd);
    }

    // Sync settings
    if(app->settings.hop) {
        pwn_uart_send(app->uart, "HOP ON");
    } else {
        pwn_uart_send(app->uart, "HOP OFF");
        char cmd[20];
        snprintf(cmd, sizeof(cmd), "CHANNEL %u", (unsigned)app->settings.channel);
        pwn_uart_send(app->uart, cmd);
    }

    pwn_uart_send(app->uart, "STATUS");
}

int32_t gotchiflip_app(void* p) {
    UNUSED(p);

    GotchiFlipApp* app = malloc(sizeof(GotchiFlipApp));
    furi_check(app != NULL);
    memset(app, 0, sizeof(GotchiFlipApp));

    // Init components
    app->state = pwn_state_alloc();
    app->exit_sem = furi_semaphore_alloc(1, 0);
    app->blacklist = pwn_blacklist_alloc();
    app->pcap = pwn_pcap_alloc();

    // Load blacklist from SD
    pwn_blacklist_load(app->blacklist);

    // Default settings
    app->settings.auto_mode = PwnAutoPassive;
    app->settings.hop = true;
    app->settings.channel = 1;
    app->settings.aa_timeout_s = 30;

    // Viewport + GUI
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, pwn_ui_draw, app);
    view_port_input_callback_set(app->view_port, pwn_input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    // UART
    app->uart = pwn_uart_alloc(pwn_uart_line_callback, app);
    if(pwn_uart_start(app->uart, PWN_UART_BAUD)) {
        app->uart_started = true;
        pwn_state_add_log(app->state, "uart ready 115200");

        // PCAP is opened only when an attack / Auto Active starts.

        // Do not send the full startup yet: wait for a PONG/RDY so the
        // ESP32 is definitely booted. The timer retries PING and runs the
        // full sequence once the link is up.
        pwn_uart_send(app->uart, "PING");
        app->startup_done = false;
    } else {
        app->uart_started = false;
        pwn_state_add_log(app->state, "uart busy!");
    }

    // Periodic timer (link timeout, AP aging, startup retry)
    app->timer = furi_timer_alloc(pwn_timer_callback, FuriTimerTypePeriodic, app);
    furi_timer_start(app->timer, 1000);
    view_port_update(app->view_port);

    // Wait for exit
    furi_semaphore_acquire(app->exit_sem, FuriWaitForever);

    // Cleanup sequence
    // Stop scanning, disarm, close PCAP, release UART
    if(app->uart_started) {
        pwn_uart_send(app->uart, "STOP");
        pwn_uart_send(app->uart, "DISARM");
        pwn_uart_send(app->uart, "SCAN STOP");
    }

    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);

    // Close PCAP (flush + close)
    pwn_pcap_stop(app->pcap);

    if(app->uart_started) {
        pwn_uart_stop(app->uart);
    }
    pwn_uart_free(app->uart);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);

    pwn_pcap_free(app->pcap);
    pwn_blacklist_free(app->blacklist);
    furi_semaphore_free(app->exit_sem);
    pwn_state_free(app->state);
    free(app);
    return 0;
}
