// ACRES Guardian - Wi-Fi and Bluetooth board (ESP32 running Marauder) over the GPIO UART.
// Only passive scan and sniff commands are ever sent. No attack commands exist in this file.
// SPDX-License-Identifier: MIT
#include "acres_guardian.h"

#include <expansion/expansion.h>

const AgWifiCommand ag_wifi_commands[] = {
    {"Check board", "info", "line", false, false},
    {"Wi-Fi networks", "scanall", "network", false, false},
    {"Deauth attack alarm", "sniffdeauth", "deauth frame", true, false},
    {"Pwnagotchi detector", "sniffpwn", "pwnagotchi", true, false},
    {"Drone Remote ID", "remoteid scan", "drone", true, false},
    {"Phones looking for Wi-Fi", "sniffprobe", "probe", false, false},
    {"Wi-Fi beacons (new APs)", "sniffbeacon", "beacon", false, false},
    {"AirTag trackers", "sniffbt -t airtag", "AirTag", true, true},
    {"Smart glasses (Meta)", "sniffbt -t meta", "glasses", true, true},
    {"Card skimmers (BT)", "sniffskim", "skimmer", true, true},
    {"Flock cameras", "sniffbt -t flock", "camera", true, true},
    {"Other Flippers", "sniffbt -t flipper", "Flipper", false, true},
    {"All Bluetooth", "sniffbt", "device", false, true},
    {"Camera board motion", "motion", "motion", true, false},
};
const size_t ag_wifi_command_count = COUNT_OF(ag_wifi_commands);

#define AG_UART_BAUD 115200

static void
    ag_uart_rx_callback(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    AgApp* app = context;
    if(event & FuriHalSerialRxEventData) {
        uint8_t byte = furi_hal_serial_async_rx(handle);
        furi_stream_buffer_send(app->rx_stream, &byte, 1, 0);
    }
}

static void ag_uart_send(FuriHalSerialHandle* serial, const char* text) {
    furi_hal_serial_tx(serial, (const uint8_t*)text, strlen(text));
    furi_hal_serial_tx(serial, (const uint8_t*)"\n", 1);
    furi_hal_serial_tx_wait_complete(serial);
}

// A Marauder result line usually starts with the signal strength, like "-61 aa:bb:..."
static bool ag_line_is_finding(const char* line, int16_t* rssi) {
    const char* p = line;
    while(*p == ' ')
        p++;
    // The Guardian camera board sketch reports "MOTION <percent>% <snapshot name>"
    if(strncmp(p, "MOTION", 6) == 0) {
        *rssi = 0;
        return true;
    }
    if(p[0] == '-' && p[1] >= '0' && p[1] <= '9') {
        *rssi = -(int16_t)atoi(p + 1);
        return true;
    }
    const char* r = strstr(line, "RSSI");
    if(r) {
        r += 4;
        while(*r == ':' || *r == ' ')
            r++;
        if(*r == '-') {
            *rssi = -(int16_t)atoi(r + 1);
            return true;
        }
    }
    return false;
}

static bool ag_line_is_noise(const char* line, const char* command) {
    if(line[0] == '\0') return true;
    if(line[0] == '>' || line[0] == '#') return true;
    if(strcmp(line, command) == 0) return true;
    if(strcmp(line, "stopscan") == 0) return true;
    return false;
}

static bool ag_board_probe(AgApp* app, FuriHalSerialHandle* serial) {
    furi_stream_buffer_reset(app->rx_stream);
    ag_uart_send(serial, "stopscan");
    uint32_t start = furi_get_tick();
    uint8_t buf[32];
    while(!app->stop && furi_get_tick() - start < 1500) {
        if(furi_stream_buffer_receive(app->rx_stream, buf, sizeof(buf), 50) > 0) return true;
    }
    return false;
}

void ag_run_wifi(AgApp* app) {
    const AgWifiCommand* cmd = &ag_wifi_commands[app->wifi_cmd];

    bool otg_was_on = furi_hal_power_is_otg_enabled();
    if(!otg_was_on) furi_hal_power_enable_otg();

    Expansion* expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(expansion);

    FuriHalSerialHandle* serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!serial) {
        ag_status(app, "Serial port busy");
        ag_push_line(app, "Close other GPIO/UART apps");
        expansion_enable(expansion);
        furi_record_close(RECORD_EXPANSION);
        if(!otg_was_on) furi_hal_power_disable_otg();
        return;
    }
    furi_hal_serial_init(serial, AG_UART_BAUD);
    furi_hal_serial_async_rx_start(serial, ag_uart_rx_callback, app, false);

    ag_status(app, "Looking for the board...");
    if(!otg_was_on) ag_wait(app, 2000); // give a freshly powered board time to boot

    bool board = false;
    while(!app->stop && !board) {
        board = ag_board_probe(app, serial);
        if(!board) {
            ag_status(app, "No board answered");
            with_view_model(
                app->tool_view,
                AgModel * m,
                {
                    m->board_ok = false;
                    m->line_count = 0;
                },
                true);
            ag_push_line(app, "Plug in an ESP32 board");
            ag_push_line(
                app,
                strcmp(cmd->command, "motion") == 0 ? "with the Guardian camera" :
                                                      "running Marauder, on the");
            ag_push_line(
                app,
                strcmp(cmd->command, "motion") == 0 ? "sketch. OK = try again" :
                                                      "GPIO pins. OK = try again");
            while(!app->stop && !app->ok_pressed)
                furi_delay_ms(50);
            app->ok_pressed = false;
            with_view_model(app->tool_view, AgModel * m, { m->line_count = 0; }, true);
            ag_status(app, "Looking for the board...");
        }
    }

    if(board) {
        with_view_model(app->tool_view, AgModel * m, { m->board_ok = true; }, true);
        furi_delay_ms(200);
        furi_stream_buffer_reset(app->rx_stream);
        ag_uart_send(serial, cmd->command);
        ag_status(app, "%s: running", cmd->label);
        char log_head[64];
        snprintf(log_head, sizeof(log_head), "Started: %s", cmd->label);
        ag_log(app, "Board", log_head);

        bool tried_fallback = false;
        char line[96];
        size_t len = 0;
        uint32_t findings = 0;
        int16_t closest = -127;
        uint8_t buf[64];
        while(!app->stop) {
            if(app->ok_pressed) {
                // OK restarts the scan
                app->ok_pressed = false;
                ag_uart_send(serial, "stopscan");
                furi_delay_ms(300);
                ag_uart_send(serial, cmd->command);
                ag_status(app, "%s: restarted", cmd->label);
            }
            size_t got = furi_stream_buffer_receive(app->rx_stream, buf, sizeof(buf), 50);
            for(size_t i = 0; i < got; i++) {
                char c = (char)buf[i];
                if(c == '\n' || c == '\r') {
                    line[len] = '\0';
                    len = 0;
                    if(ag_line_is_noise(line, cmd->command)) continue;
                    // Older Marauder builds call the Wi-Fi scan "scanap"
                    if(!tried_fallback && strcmp(cmd->command, "scanall") == 0 &&
                       (strstr(line, "not") || strstr(line, "nknown"))) {
                        tried_fallback = true;
                        ag_uart_send(serial, "scanap");
                    }
                    if(strstr(line, "not supported")) {
                        ag_status(app, "This board has no Bluetooth");
                    }
                    ag_push_line(app, line);
                    int16_t rssi = 0;
                    if(ag_line_is_finding(line, &rssi)) {
                        findings++;
                        if(rssi > closest) closest = rssi;
                        if(app->log_lines < 400) {
                            ag_log(app, cmd->label, line);
                        }
                        if(cmd->alert) {
                            char text[64];
                            if(strcmp(cmd->command, "motion") == 0)
                                snprintf(text, sizeof(text), "Camera board saw motion");
                            else
                                snprintf(
                                    text,
                                    sizeof(text),
                                    "%s nearby (%d dBm)",
                                    cmd->finding_word,
                                    rssi);
                            ag_alert(app, 2, cmd->label, text);
                        }
                        with_view_model(
                            app->tool_view,
                            AgModel * m,
                            {
                                m->count = findings;
                                m->closest = closest;
                                m->level = cmd->alert ? 2 : 1;
                            },
                            true);
                    }
                } else if(c >= 32 && c < 127 && len < sizeof(line) - 1) {
                    line[len++] = c;
                }
            }
        }
        ag_uart_send(serial, "stopscan");
        furi_delay_ms(100);
    }

    furi_hal_serial_async_rx_stop(serial);
    furi_hal_serial_deinit(serial);
    furi_hal_serial_control_release(serial);
    expansion_enable(expansion);
    furi_record_close(RECORD_EXPANSION);
    if(!otg_was_on) furi_hal_power_disable_otg();
}
