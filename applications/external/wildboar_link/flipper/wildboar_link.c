#include <dialogs/dialogs.h>
#include <furi.h>
#include <furi_hal_serial.h>
#include <furi_hal_rtc.h>
#include <furi_hal_power.h>
#include <power/power_service/power.h>
#include <furi_hal_serial_control.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>
#include <stdlib.h>
#include "../protocol/shared/wblp.h"
#include "../protocol/shared/wblp_wifi.h"
#include "../protocol/shared/wblp_ble.h"
#include "ble/gatt_view.h"
#include "../protocol/shared/wblp_hardware.h"
#include "signal/tracker.h"
#include "network/net_view.h"
#include "network/wifi_storage.h"
#include "profiles/profile_storage.h"
#include "saved/saved_view.h"
#include "hardware/hardware_view.h"
#include "link_tabs.h"
#include "../protocol/shared/link_build.h"

typedef enum {
    LinkConnecting,
    LinkReading,
    LinkOnline,
    LinkIncompatible
} LinkState;
typedef enum {
    RadioNone,
    RadioWifi,
    RadioBle
} RadioScreen;
_Static_assert((int)WBLP_BLE_RECORD_SIZE <= (int)WBLP_WIFI_RECORD_SIZE, "Scan buffer too small");

enum {
    ScanCacheLimit = 48
};

typedef struct {
    uint16_t count, detected, selected;
    bool live;
    bool present[ScanCacheLimit];
    uint8_t rows[ScanCacheLimit][WBLP_WIFI_RECORD_SIZE];
} ScanCache;

typedef struct {
    FuriStreamBuffer* rx;
    FuriMessageQueue* input;
    FuriMutex* mutex;
    NotificationApp* notification;
    Power* power;
    HardwareView hardware;
    volatile uint32_t rx_dropped, rx_errors;
    SavedPanel* saved;
    bool favorite_hint;
    SignalTracker tracker;
    NetView network;
    GattView gatt;
    WblpDecoder decoder;
    LinkState state;
    LinkTab tab;
    uint8_t connect_frame;
    uint16_t sequence;
    uint32_t flash, psram, heap, uptime;
    uint8_t capabilities, extra_capabilities;
    bool extra_caps_known, capabilities_known, have_record, details;
    RadioScreen radio;
    uint8_t scan_state;
    uint16_t record_count, record_index, detected_count;
    uint8_t record[WBLP_WIFI_RECORD_SIZE];
    ScanCache* scans[2];
    bool channels_visible, radio_menu, join_saved;
    uint8_t radio_action;
    uint16_t channel_index, channels[14];
} LinkApp;

static ScanCache* scan_cache(const LinkApp* app) {
    return app->radio == RadioNone ? NULL : app->scans[app->radio == RadioBle];
}

static bool scan_live(const LinkApp* app) {
    const ScanCache* cache = scan_cache(app);
    return cache ? cache->live : app->scan_state == WBLP_WIFI_READY;
}

static void select_scan_record(LinkApp* app) {
    const ScanCache* cache = scan_cache(app);
    const uint16_t index = app->record_index;
    app->have_record = cache && index < ScanCacheLimit && cache->present[index];
    if(app->have_record) memcpy(app->record, cache->rows[index], sizeof(app->record));
}

static void restore_scan(LinkApp* app) {
    ScanCache* cache = scan_cache(app);
    unsigned count = 0;
    if(cache) {
        if(cache->live)
            count = cache->count;
        else {
            const uint16_t selected = cache->selected;
            cache->selected = 0;
            for(unsigned i = 0; i < cache->count && i < ScanCacheLimit; ++i) {
                if(!cache->present[i]) continue;
                if(i == selected) cache->selected = count;
                if(i != count) memcpy(cache->rows[count], cache->rows[i], sizeof(cache->rows[i]));
                cache->present[count++] = true;
            }
            cache->count = count;
        }
    }
    app->scan_state = count ? WBLP_WIFI_READY : WBLP_WIFI_IDLE;
    app->record_count = count;
    app->detected_count = count ? cache->detected : 0;
    app->record_index = count && cache->selected < count ? cache->selected : 0;
    app->details = false;
    select_scan_record(app);
}

static const char* wifi_join_issue(const LinkApp* app) {
    if(app->state != LinkOnline) return "ESP32 link lost";
    if(!(app->capabilities & WBLP_CAP_NETWORK)) return "ESP32 needs join support";
    if(!app->record[WBLP_WIFI_SSID_LENGTH]) return "Hidden SSID";
    const uint8_t auth = app->record[WBLP_WIFI_AUTH];
    if(wblp_net_auth_supported(net_view_join_auth(auth))) return NULL;
    switch(auth) {
    case WBLP_WIFI_AUTH_WEP:
        return "WEP unsupported";
    case WBLP_WIFI_AUTH_WPA:
        return "WPA1 unsupported";
    case WBLP_WIFI_AUTH_ENTERPRISE:
    case WBLP_WIFI_AUTH_WPA3_ENTERPRISE:
        return "Enterprise unsupported";
    default:
        return "Security unsupported";
    }
}

static bool can_join(const LinkApp* app) {
    return !wifi_join_issue(app);
}

static bool can_open_services(const LinkApp* app) {
    return scan_live(app) && (app->extra_capabilities & WBLP_EXTRA_BLE_GATT);
}

static const char* radio_action_label(const LinkApp* app, unsigned action) {
    if(action == 2) return "Scan again";
    if(app->radio == RadioBle) {
        if(action == 0) return app->details ? "Device summary" : "Device details";
        if(can_open_services(app)) return "Read services";
        return scan_live(app) ? "Services unavailable" : "Rescan for services";
    }
    if(action == 0) return "Wi-Fi channels";
    const char* issue = wifi_join_issue(app);
    if(issue) return issue;
    if(app->record[WBLP_WIFI_AUTH] == WBLP_WIFI_AUTH_OPEN) return "Join open network";
    return "Password / saved login";
}

static void draw_radio_menu(Canvas* canvas, const LinkApp* app) {
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 11, app->radio == RadioBle ? "Device actions" : "Network actions");
    canvas_set_font(canvas, FontSecondary);
    for(unsigned i = 0; i < 3; ++i) {
        const unsigned y = 23 + 12 * i;
        if(app->radio_action == i) canvas_draw_str(canvas, 2, y, ">");
        canvas_draw_str(canvas, 12, y, radio_action_label(app, i));
    }
    const bool blocked_join = app->radio == RadioWifi && app->radio_action == 1 && !can_join(app);
    canvas_draw_str(canvas, 2, 62, blocked_join ? "Back: Results" : "OK: Select  Back: Results");
}

static void receive_byte(FuriHalSerialHandle* port, FuriHalSerialRxEvent event, void* ctx) {
    LinkApp* app = ctx;
    if(event & (FuriHalSerialRxEventFrameError | FuriHalSerialRxEventNoiseError |
                FuriHalSerialRxEventOverrunError | FuriHalSerialRxEventParityError)) {
        ++app->rx_errors;
    }
    if(event & FuriHalSerialRxEventData) {
        while(furi_hal_serial_async_rx_available(port)) {
            const uint8_t byte = furi_hal_serial_async_rx(port);
            if(furi_stream_buffer_send(app->rx, &byte, 1, 0) != 1) ++app->rx_dropped;
        }
    }
}

static void input_callback(InputEvent* event, void* ctx) {
    LinkApp* app = ctx;
    if((event->type == InputTypePress && event->key != InputKeyOk) ||
       ((event->type == InputTypeShort || event->type == InputTypeLong) &&
        event->key == InputKeyOk) ||
       (event->type == InputTypeRepeat &&
        (event->key == InputKeyUp || event->key == InputKeyDown))) {
        furi_message_queue_put(app->input, event, 0);
    }
}

static void draw_name(Canvas* canvas, const uint8_t* data, unsigned length, const char* empty) {
    char line[21];
    const unsigned shown = length > 19 ? 19 : length;
    for(unsigned i = 0; i < shown; ++i) {
        const uint8_t ch = data[i];
        line[i] = ch >= 32 && ch < 127 ? (char)ch : '?';
    }
    unsigned end = shown;
    if(length > shown) line[end++] = '~';
    line[end] = 0;
    canvas_draw_str(canvas, 2, 27, shown ? line : empty);
}

static void draw_address(Canvas* canvas, const uint8_t* address) {
    char line[18];
    snprintf(
        line,
        sizeof(line),
        "%02X:%02X:%02X:%02X:%02X:%02X",
        address[0],
        address[1],
        address[2],
        address[3],
        address[4],
        address[5]);
    canvas_draw_str(canvas, 2, 35, line);
}

static int signed_rssi(uint8_t byte) {
    return byte < 128 ? byte : (int)byte - 256;
}

static void draw_wifi_record(Canvas* canvas, const LinkApp* app) {
    char line[32];
    const uint8_t* net = app->record;
    snprintf(
        line,
        sizeof(line),
        "%u/%u  Ch %u  %d dBm",
        app->record_index + 1u,
        (unsigned)app->record_count,
        (unsigned)net[WBLP_WIFI_CHANNEL],
        signed_rssi(net[WBLP_WIFI_RSSI]));
    canvas_draw_str(canvas, 2, 19, line);
    draw_name(canvas, net + WBLP_WIFI_SSID, net[WBLP_WIFI_SSID_LENGTH], "<hidden SSID>");
    draw_address(canvas, net + WBLP_WIFI_BSSID);
    canvas_draw_str(canvas, 2, 43, wblp_wifi_security(net[WBLP_WIFI_AUTH]));
}

static const char* ble_address_type(uint8_t type) {
    switch(type) {
    case 0:
        return "Public address";
    case 1:
        return "Random address";
    case 2:
        return "Public identity";
    case 3:
        return "Random identity";
    default:
        return "Unknown address type";
    }
}

static void draw_ble_record(Canvas* canvas, const LinkApp* app) {
    const uint8_t* record = app->record;
    const WblpBleAdvertising adv =
        wblp_ble_parse(record + WBLP_BLE_ADV, record[WBLP_BLE_ADV_LENGTH]);
    char line[36];
    if(!app->details) {
        const int rssi = wblp_ble_rssi(record[WBLP_BLE_RSSI]);
        if(rssi == -129) {
            snprintf(
                line,
                sizeof(line),
                "%u/%u  RSSI n/a",
                app->record_index + 1u,
                (unsigned)app->record_count);
        } else {
            snprintf(
                line,
                sizeof(line),
                "%u/%u  %d dBm",
                app->record_index + 1u,
                (unsigned)app->record_count,
                rssi);
        }
        canvas_draw_str(canvas, 2, 19, line);
        draw_name(canvas, adv.name, adv.name_length, "<unnamed device>");
        draw_address(canvas, record + WBLP_BLE_ADDRESS);
        canvas_draw_str(canvas, 2, 43, ble_address_type(record[WBLP_BLE_ADDRESS_TYPE]));
        return;
    }

    if(adv.flags_present) {
        snprintf(line, sizeof(line), "Flags: 0x%02X", adv.flags);
        canvas_draw_str(canvas, 2, 19, line);
    } else {
        canvas_draw_str(canvas, 2, 19, "Flags: absent");
    }
    if(adv.company_present) {
        snprintf(line, sizeof(line), "Company ID: 0x%04X", adv.company);
        canvas_draw_str(canvas, 2, 27, line);
    } else {
        canvas_draw_str(canvas, 2, 27, "Company ID: absent");
    }

    if(adv.service_bytes == 16) {
        for(unsigned row = 0; row < 2; ++row) {
            for(unsigned i = 0; i < 8; ++i) {
                snprintf(line + 2 * i, 3, "%02X", adv.service[15 - (row * 8 + i)]);
            }
            canvas_draw_str(canvas, 2, 35 + row * 8, line);
        }
    } else if(adv.service_bytes) {
        uint32_t uuid = 0;
        for(unsigned i = 0; i < adv.service_bytes; ++i)
            uuid |= (uint32_t)adv.service[i] << (i * 8);
        snprintf(line, sizeof(line), "Service: %0*lX", adv.service_bytes * 2, (unsigned long)uuid);
        canvas_draw_str(canvas, 2, 43, line);
    } else {
        canvas_draw_str(canvas, 2, 43, "Service UUID: absent");
    }
}

static void draw_channels(Canvas* canvas, const LinkApp* app) {
    char label[32];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 11, "Wi-Fi Channels");
    canvas_set_font(canvas, FontSecondary);
    if(app->channel_index < app->record_count) {
        snprintf(
            label,
            sizeof(label),
            "Read %u/%u",
            (unsigned)app->channel_index,
            (unsigned)app->record_count);
    } else {
        snprintf(
            label,
            sizeof(label),
            "APs %u/%u seen",
            (unsigned)app->record_count,
            (unsigned)app->detected_count);
    }
    canvas_draw_str(canvas, 2, 22, label);
    unsigned peak = 1;
    for(unsigned i = 0; i < COUNT_OF(app->channels); ++i) {
        if(app->channels[i] > peak) peak = app->channels[i];
    }
    canvas_draw_line(canvas, 1, 45, 125, 45);
    for(unsigned i = 0; i < COUNT_OF(app->channels); ++i) {
        const unsigned x = 3 + 9 * i;
        const unsigned height = app->channels[i] * 20 / peak;
        if(height) canvas_draw_box(canvas, x, 45 - height, 5, height);
        if(i == 0 || i == 5 || i == 10 || i == 13) {
            snprintf(label, sizeof(label), "%u", i + 1);
            canvas_draw_str(canvas, i == 13 ? x - 3 : x, 54, label);
        }
    }
    canvas_draw_str(canvas, 2, 63, "Scan snapshot   Back");
}

static void draw_tabs(Canvas* canvas, LinkTab tab, bool focused) {
    static const char* const labels[LinkTabCount] = {"Home", "Wi-Fi", "BLE", "Saved", "Hardware"};
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_line(canvas, 0, 53, 127, 53);
    if(focused) {
        canvas_draw_str(canvas, 2, 62, "<");
        canvas_draw_str(canvas, 121, 62, ">");
        canvas_draw_str_aligned(
            canvas, 23, 62, AlignCenter, AlignBottom, labels[link_tab_step(tab, false)]);
        canvas_draw_str_aligned(
            canvas, 105, 62, AlignCenter, AlignBottom, labels[link_tab_step(tab, true)]);
        canvas_draw_rbox(canvas, 41, 54, 46, 10, 2);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, 41, 54, 46, 10, 2);
        canvas_draw_str(canvas, 99, 62, "Back");
    }
    canvas_draw_str_aligned(canvas, 64, 62, AlignCenter, AlignBottom, labels[tab]);
    canvas_set_color(canvas, ColorBlack);
}

static bool tab_available(const LinkApp* app, LinkTab tab) {
    if(tab == LinkTabWifi || tab == LinkTabBle) {
        const uint8_t cap = tab == LinkTabWifi ? WBLP_CAP_WIFI : WBLP_CAP_BLE;
        return app->state == LinkOnline && (app->capabilities & cap);
    }
    return tab != LinkTabSaved || app->saved;
}

static void draw_scan(Canvas* canvas, const LinkApp* app) {
    const bool ble = app->radio == RadioBle;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    const bool partial = app->detected_count > app->record_count;
    canvas_draw_str(
        canvas,
        2,
        11,
        ble     ? "Bluetooth LE" :
        partial ? "Wi-Fi (partial)" :
                  "Wi-Fi Networks");
    canvas_set_font(canvas, FontSecondary);
    if(app->scan_state == WBLP_WIFI_RUNNING) {
        canvas_draw_str(canvas, 2, 28, ble ? "Scanning BLE..." : "Scanning 2.4 GHz...");
        canvas_draw_str(canvas, 2, 51, "OK: Stop");
        draw_tabs(canvas, ble ? LinkTabBle : LinkTabWifi, false);
        return;
    }
    if(app->scan_state == WBLP_WIFI_FAILED) {
        canvas_draw_str(canvas, 2, 28, "Scan failed");
    } else if(app->scan_state == WBLP_WIFI_READY && !app->record_count) {
        if(partial) {
            char line[28];
            snprintf(line, sizeof(line), "%u seen; list empty", (unsigned)app->detected_count);
            canvas_draw_str(canvas, 2, 28, line);
        } else {
            canvas_draw_str(canvas, 2, 28, ble ? "No devices found" : "No networks found");
        }
    } else if(app->have_record) {
        if(ble)
            draw_ble_record(canvas, app);
        else
            draw_wifi_record(canvas, app);
    } else if(app->record_count) {
        canvas_draw_str(canvas, 2, 28, "Reading result...");
    } else {
        canvas_draw_str(
            canvas, 2, 28, ble ? "Scan public advertisements" : "Scan nearby access points");
    }
    const char* controls = app->record_count ? "" : "OK: Scan";
    if(app->have_record) {
        controls = ble           ? "OK: Actions   L: Track" :
                   can_join(app) ? "OK: Join   R: Actions" :
                                   "R: Actions   L: Track";
    }
    if(app->favorite_hint && app->saved) {
        if(app->saved->notice == SavedFull)
            controls = "Favorites full";
        else if(app->saved->notice == SavedWriteFailed)
            controls = "Added in RAM only";
        else if(app->saved->loaded == SlotDamaged)
            controls = "Saved data damaged";
        else
            controls = "Favorite saved";
    }
    canvas_draw_str(canvas, 2, 51, controls);
    draw_tabs(canvas, ble ? LinkTabBle : LinkTabWifi, false);
}

static void draw(Canvas* canvas, void* ctx) {
    LinkApp* app = ctx;
    char line[40];
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->hardware.visible) {
        hardware_view_draw(canvas, &app->hardware);
        furi_mutex_release(app->mutex);
        return;
    }
    if(app->saved && app->saved->open) {
        saved_panel_draw(canvas, app->saved);
        furi_mutex_release(app->mutex);
        return;
    }
    if(app->network.screen != NetClosed) {
        net_view_draw(canvas, &app->network, app->state == LinkOnline);
        furi_mutex_release(app->mutex);
        return;
    }
    if(app->tracker.selected) {
        signal_tracker_draw(canvas, &app->tracker, app->state == LinkOnline);
        furi_mutex_release(app->mutex);
        return;
    }
    if(app->radio != RadioNone) {
        if(app->gatt.visible)
            gatt_view_draw(
                canvas, &app->gatt, app->record + WBLP_BLE_ADDRESS, app->extra_capabilities);
        else if(app->channels_visible)
            draw_channels(canvas, app);
        else if(app->radio_menu)
            draw_radio_menu(canvas, app);
        else
            draw_scan(canvas, app);
        furi_mutex_release(app->mutex);
        return;
    }
    static const char* const titles[LinkTabCount] = {
        "WildBoar Link", "Wi-Fi Networks", "Bluetooth LE", "Saved Data", "Hardware"};
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 10, titles[app->tab]);
    hardware_view_mascot(canvas, 110, 0);
    canvas_draw_line(canvas, 0, 13, 127, 13);
    canvas_set_font(canvas, FontSecondary);
    if(app->tab == LinkTabHome) {
        switch(app->state) {
        case LinkConnecting:
            canvas_draw_str(canvas, 3, 29, "Waiting for ESP32-S3");
            for(uint8_t dot = 0; dot < 3; ++dot) {
                const int x = 4 + dot * 8;
                if(dot == app->connect_frame)
                    canvas_draw_box(canvas, x, 37, 3, 3);
                else
                    canvas_draw_dot(canvas, x + 1, 38);
            }
            break;
        case LinkReading:
            canvas_draw_str(canvas, 3, 29, "Reading module info...");
            break;
        case LinkIncompatible:
            canvas_draw_str(canvas, 3, 29, "WBLP version mismatch");
            break;
        case LinkOnline:
            canvas_draw_str(canvas, 3, 22, "ESP32-S3 connected");
            snprintf(
                line,
                sizeof(line),
                "Flash %luM   PSRAM %luM",
                (unsigned long)(app->flash >> 20),
                (unsigned long)(app->psram >> 20));
            canvas_draw_str(canvas, 3, 32, line);
            snprintf(
                line,
                sizeof(line),
                "Heap %lu KB   Up %lu s",
                (unsigned long)(app->heap >> 10),
                (unsigned long)app->uptime);
            canvas_draw_str(canvas, 3, 42, line);
            break;
        }
        canvas_draw_str(canvas, 3, 51, LINK_BUILD_VERSION);
        canvas_draw_str(canvas, 76, 51, "Down: 5V");
    } else {
        static const char* const summaries[LinkTabCount][2] = {
            {NULL, NULL},
            {"Nearby 2.4 GHz networks", "Security and saved Wi-Fi"},
            {"Nearby BLE devices", "Advertising and GATT"},
            {"Journal and favorites", "Settings and CSV export"},
            {"ESP32 and UART diagnostics", "Self-test, LED and GPIO 5V"},
        };
        const bool available = tab_available(app, app->tab);
        canvas_draw_str(canvas, 3, 24, summaries[app->tab][0]);
        canvas_draw_str(canvas, 3, 35, summaries[app->tab][1]);
        const char* hint = available                ? "OK: Open" :
                           app->tab == LinkTabSaved ? "Saved data unavailable" :
                           app->state == LinkOnline ? "Module does not support this" :
                                                      "ESP32-S3 required";
        canvas_draw_str(canvas, 3, 48, hint);
    }
    draw_tabs(canvas, app->tab, true);
    furi_mutex_release(app->mutex);
}

static uint16_t scan_item_index(const LinkApp* app) {
    if(app->tracker.selected) return app->tracker.lookup_index;
    if(app->channels_visible) return app->channel_index;
    if(!app->have_record) return app->record_index;
    const ScanCache* cache = scan_cache(app);
    if(cache) {
        for(uint16_t i = 0; i < app->record_count && i < ScanCacheLimit; ++i) {
            if(!cache->present[i]) return i;
        }
    }
    return app->record_count;
}

static void send_request(LinkApp* app, FuriHalSerialHandle* port, uint8_t type) {
    uint8_t wire[WBLP_WIRE];
    const bool full = type == WBLP_WIFI_FULL_ITEM;
    const bool item = full || type == WBLP_WIFI_ITEM || type == WBLP_BLE_ITEM;
    const uint16_t index = item ? scan_item_index(app) : app->record_index;
    const uint8_t payload[] = {(uint8_t)index, (uint8_t)(index >> 8)};
    if(type == WBLP_BLE_CHAR_STATUS || type == WBLP_BLE_CHAR_ITEM || type == WBLP_BLE_READ_START) {
        const uint8_t value[] = {app->gatt.index, app->gatt.char_index};
        const size_t count =
            wblp_encode(wire, type, ++app->sequence, value, type == WBLP_BLE_CHAR_STATUS ? 1 : 2);
        furi_hal_serial_tx(port, wire, count);
    } else if(type == WBLP_BLE_GATT_START || type == WBLP_BLE_GATT_ITEM) {
        const uint8_t value = type == WBLP_BLE_GATT_START ? app->record_index : app->gatt.index;
        const size_t count = wblp_encode(wire, type, ++app->sequence, &value, 1);
        furi_hal_serial_tx(port, wire, count);
    } else if(type == WBLP_MDNS_START || type == WBLP_MDNS_ITEM) {
        const uint8_t value = type == WBLP_MDNS_START ? app->network.mdns.service :
                                                        app->network.mdns.index;
        const size_t count = wblp_encode(wire, type, ++app->sequence, &value, 1);
        furi_hal_serial_tx(port, wire, count);
    } else if(type == WBLP_RANGE_START) {
        const uint8_t block = app->network.range_block;
        const size_t count = wblp_encode(wire, type, ++app->sequence, &block, 1);
        furi_hal_serial_tx(port, wire, count);
    } else if(type == WBLP_NET_CONNECT) {
        uint8_t credentials[WBLP_NET_CONNECT_MAX];
        const size_t length = net_view_request(&app->network, credentials);
        memcpy(app->network.wifi_match, credentials, length);
        app->network.wifi_match_len = length;
        const size_t count = wblp_encode(wire, type, ++app->sequence, credentials, length);
        wblp_clear_secret(credentials, sizeof(credentials));
        furi_hal_serial_tx(port, wire, count);
        wblp_clear_secret(wire, count);
    } else if(type == WBLP_NET_DNS_LOOKUP) {
        uint8_t host[WBLP_DIAG_NAME_MAX];
        const size_t length = net_view_dns_request(&app->network, host);
        const size_t count = wblp_encode(wire, type, ++app->sequence, host, length);
        furi_hal_serial_tx(port, wire, count);
    } else if(type == WBLP_NET_TCP_CHECK) {
        const size_t count = wblp_encode(
            wire, type, ++app->sequence, app->network.endpoint, sizeof(app->network.endpoint));
        furi_hal_serial_tx(port, wire, count);
    } else if(
        type == WBLP_NET_HTTP_HEAD || type == WBLP_NET_HTTPS_HEAD || type == WBLP_NET_HTTP_GET ||
        type == WBLP_NET_HTTPS_GET || type == WBLP_NET_HTTP_PREVIEW_START ||
        type == WBLP_NET_HTTPS_POST) {
        uint8_t request
            [1 + WBLP_DIAG_ENDPOINT_LEN + WBLP_DIAG_TLS_EPOCH_LEN + WBLP_DIAG_NAME_MAX + 1 +
             WBLP_HTTP_PATH_MAX];
        const bool preview = type == WBLP_NET_HTTP_PREVIEW_START;
        const bool secure = type == WBLP_NET_HTTPS_POST || type == WBLP_NET_HTTPS_HEAD ||
                            type == WBLP_NET_HTTPS_GET ||
                            (preview && app->network.result[0] == WBLP_DIAG_HTTPS);
        size_t size = 0;
        if(preview) request[size++] = secure;
        memcpy(request + size, app->network.endpoint, WBLP_DIAG_ENDPOINT_LEN);
        size += WBLP_DIAG_ENDPOINT_LEN;
        if(secure) {
            wblp_put32(request + size, furi_hal_rtc_get_timestamp());
            size += WBLP_DIAG_TLS_EPOCH_LEN;
        }
        if(app->network.hostname_len && !memcmp(app->network.resolved, app->network.endpoint, 4)) {
            memcpy(request + size, app->network.hostname, app->network.hostname_len);
            size += app->network.hostname_len;
        }
        if(app->network.path_length) {
            request[size++] = 0;
            memcpy(request + size, app->network.path, app->network.path_length);
            size += app->network.path_length;
            wblp_clear_secret(app->network.path, sizeof(app->network.path));
            app->network.path_length = 0;
        }
        const size_t count = wblp_encode(wire, type, ++app->sequence, request, size);
        wblp_clear_secret(request, sizeof(request));
        furi_hal_serial_tx(port, wire, count);
        wblp_clear_secret(wire, count);
    } else {
        const size_t count = wblp_encode(
            wire,
            type,
            ++app->sequence,
            item ? payload : NULL,
            full ? 2 :
            item ? 1 :
                   0);
        furi_hal_serial_tx(port, wire, count);
    }
}

/* The worker owns the model; the GUI reads it under the same mutex. */
static void add_log(LinkApp* app, uint8_t kind, uint8_t status, uint16_t value, uint16_t elapsed) {
    if(!app->saved || !app->saved->data.journal_enabled) return;
    const uint32_t timestamp = furi_hal_rtc_get_timestamp();
    SavedLog entry = {.kind = kind, .status = status, .value = value, .elapsed = elapsed};
    if(timestamp >= 1704067200u) entry.timestamp = timestamp;
    saved_log_add(&app->saved->data, entry);
    app->saved->dirty = true;
}

static bool hardware_reply(HardwareView* hw, uint8_t request, const WblpFrame* frame) {
    const uint8_t* p = frame->payload;
    if(request == WBLP_HW_IDENTIFY) {
        if(frame->type != WBLP_HW_IDENTIFY_ACK || frame->size != 0) return false;
        hw->led_waiting = false;
        hw->led_requested = true;
        return true;
    }
    if(request == WBLP_HW_TEST) {
        const uint8_t mask = WBLP_HW_TEST_CRC | WBLP_HW_TEST_CODEC | WBLP_HW_TEST_RAM;
        if(frame->type != WBLP_HW_TEST_RESULT || frame->size != WBLP_HW_TEST_LEN ||
           (p[0] & ~mask) || (p[1] & ~p[0]))
            return false;
        hw->tests = p[0];
        hw->passed = p[1];
        hw->test_waiting = false;
        return true;
    }
    if(frame->type != WBLP_HW_STATUS_RESULT || frame->size != WBLP_HW_STATUS_LEN) return false;
    hw->uptime = wblp_u32(p + WBLP_HW_UPTIME);
    hw->reset = p[WBLP_HW_RESET];
    hw->major = p[WBLP_HW_VERSION];
    hw->minor = p[WBLP_HW_VERSION + 1];
    hw->patch = p[WBLP_HW_VERSION + 2];
    hw->activity = p[WBLP_HW_ACTIVE];
    hw->heap = wblp_u32(p + WBLP_HW_FREE_HEAP);
    hw->min_heap = wblp_u32(p + WBLP_HW_MIN_HEAP);
    hw->free_psram = wblp_u32(p + WBLP_HW_FREE_PSRAM);
    hw->module_rx = wblp_u32(p + WBLP_HW_RX_BYTES);
    hw->module_tx = wblp_u32(p + WBLP_HW_TX_BYTES);
    hw->module_frames = wblp_u32(p + WBLP_HW_RX_FRAMES);
    hw->module_crc = wblp_u32(p + WBLP_HW_CRC_ERRORS);
    hw->expired = wblp_u32(p + WBLP_HW_EXPIRED_SESSIONS);
    hw->sessions = wblp_u32(p + WBLP_HW_HELLO_COUNT);
    hw->module_valid = true;
    return true;
}

static bool handle_reply(LinkApp* app, uint8_t request, const WblpFrame* frame) {
    const uint8_t* p = frame->payload;
    if(frame->version != WBLP_VERSION) {
        app->state = LinkIncompatible;
        app->capabilities_known = false;
        app->capabilities = 0;
        app->extra_caps_known = false;
        app->extra_capabilities = 0;
        if(app->network.screen != NetClosed) {
            net_view_close(&app->network);
            app->network.screen = NetStatus;
            app->network.status[0] = WBLP_NET_LINK_LOST;
        }
        app->channels_visible = app->radio_menu = false;
        app->gatt.visible = false;
        gatt_view_clear_read(&app->gatt);
        app->tracker.running = false;
        if(!app->tracker.selected) app->radio = RadioNone;
        return true;
    }
    if((request >= WBLP_BLE_GATT_START && request <= WBLP_BLE_GATT_STOP) ||
       request == WBLP_BLE_CHAR_STATUS || request == WBLP_BLE_CHAR_ITEM ||
       (request >= WBLP_BLE_READ_START && request <= WBLP_BLE_READ_STOP))
        return gatt_view_reply(&app->gatt, request, frame);
    if(request == WBLP_HW_STATUS || request == WBLP_HW_TEST || request == WBLP_HW_IDENTIFY)
        return hardware_reply(&app->hardware, request, frame);
    if(request >= WBLP_RANGE_START && request <= WBLP_RANGE_STOP)
        return net_view_range_reply(&app->network, request, frame);
    if(request == WBLP_NET_HTTP_PREVIEW) {
        if(frame->type != WBLP_NET_HTTP_PREVIEW || frame->size > WBLP_HTTP_PREVIEW_MAX)
            return false;
        for(size_t i = 0; i < frame->size; ++i)
            if(p[i] < 32 || p[i] > 126) return false;
        if(app->network.diagnostics == DiagResult && app->network.preview_requested &&
           app->network.result[1] == WBLP_DIAG_OK) {
            app->network.preview_checked = true;
            app->network.preview_size = frame->size;
            memcpy(app->network.preview, p, frame->size);
        }
        return true;
    }
    if(request == WBLP_NET_HTTP_LENGTH) {
        if(frame->type != WBLP_NET_HTTP_LENGTH_RESULT ||
           frame->size != WBLP_HTTP_LENGTH_RESULT_LEN || p[0] > 1 || (!p[0] && wblp_u32(p + 1)))
            return false;
        if(app->network.diagnostics == DiagResult && app->network.result[1] == WBLP_DIAG_OK &&
           (app->network.result[0] == WBLP_DIAG_HTTP ||
            app->network.result[0] == WBLP_DIAG_HTTPS)) {
            app->network.length_checked = true;
            app->network.length_present = p[0];
            app->network.response_length = wblp_u32(p + 1);
        }
        return true;
    }
    if((request >= WBLP_NET_PING_GATEWAY && request <= WBLP_NET_DIAG_CANCEL) ||
       request == WBLP_NET_TCP_CHECK || request == WBLP_NET_HTTP_HEAD ||
       request == WBLP_NET_HTTPS_HEAD || request == WBLP_NET_HTTP_GET ||
       request == WBLP_NET_HTTPS_GET || request == WBLP_NET_HTTP_PREVIEW_START ||
       request == WBLP_NET_HTTPS_POST) {
        if(frame->type != WBLP_NET_DIAG_RESULT || !wblp_diag_valid_result(p, frame->size))
            return false;
        if(app->network.diagnostics == DiagResult) {
            if(p[0] && p[0] != app->network.result[0]) {
                app->network.result[1] = WBLP_DIAG_UNAVAILABLE;
            } else if(!p[0]) {
                app->network.result[1] = WBLP_DIAG_IDLE;
            } else {
                if(app->network.result[1] == WBLP_DIAG_RUNNING && p[1] >= WBLP_DIAG_OK) {
                    uint16_t value = 0;
                    if(p[0] == WBLP_DIAG_PING) value = p[3];
                    if(p[0] == WBLP_DIAG_HTTP || p[0] == WBLP_DIAG_HTTPS) value = wblp_u16(p + 10);
                    add_log(
                        app, SavedLogPing + p[0] - WBLP_DIAG_PING, p[1], value, wblp_u16(p + 4));
                }
                memcpy(app->network.result, p, frame->size);
                if(p[0] == WBLP_DIAG_DNS && p[1] == WBLP_DIAG_OK)
                    memcpy(app->network.resolved, p + 6, sizeof(app->network.resolved));
            }
        }
        return true;
    }
    if(request >= WBLP_MDNS_START && request <= WBLP_MDNS_ITEM) {
        MdnsView* view = &app->network.mdns;
        if(frame->type == WBLP_MDNS_RECORD && request == WBLP_MDNS_ITEM) {
            if(!wblp_mdns_valid_record(p, frame->size)) return false;
            if(view->visible && p[0] == view->index && p[1] == view->service) {
                memcpy(view->record, p, frame->size);
                view->have_record = true;
            }
            return true;
        }
        if(frame->type != WBLP_MDNS_STATE || !wblp_mdns_valid_state(p, frame->size)) return false;
        if(view->visible && request != WBLP_MDNS_STOP && p[1] == view->service) {
            if(view->state == WBLP_WIFI_RUNNING &&
               (p[0] == WBLP_WIFI_READY || p[0] == WBLP_WIFI_FAILED))
                add_log(
                    app,
                    SavedLogMdns,
                    p[0] == WBLP_WIFI_READY ? WBLP_DIAG_OK : WBLP_DIAG_FAILED,
                    p[2],
                    0);
            view->state = p[0];
            view->count = p[2];
            if(view->index >= view->count) view->index = 0;
            view->have_record = false;
        }
        return true;
    }
    if(request >= WBLP_NET_CONNECT && request <= WBLP_NET_DISCONNECT) {
        if(frame->type != WBLP_NET_STATE || !wblp_net_valid_state(p, frame->size)) return false;
        if(app->network.screen == NetStatus) {
            if(app->network.status[0] == WBLP_NET_CONNECTING && p[0] >= WBLP_NET_CONNECTED)
                add_log(
                    app,
                    SavedLogJoin,
                    p[0] == WBLP_NET_CONNECTED ? WBLP_DIAG_OK : WBLP_DIAG_FAILED,
                    0,
                    0);
            if(app->network.wifi_match_len && p[0] >= WBLP_NET_CONNECTED) {
                if(p[0] == WBLP_NET_CONNECTED)
                    app->network.wifi_commit = true;
                else {
                    wblp_clear_secret(app->network.wifi_match, sizeof(app->network.wifi_match));
                    app->network.wifi_match_len = 0;
                }
            }
            memcpy(app->network.status, p, frame->size);
            if(p[0] != WBLP_NET_CONNECTED) {
                app->network.mdns.visible = false;
                app->network.range_visible = false;
                memset(app->network.range_result, 0, sizeof(app->network.range_result));
            }
        }
        return true;
    }
    switch(request) {
    case WBLP_HELLO:
        if(frame->type != WBLP_HELLO_ACK || frame->size) return false;
        app->state = LinkReading;
        return true;
    case WBLP_GET_INFO:
        if(frame->type != WBLP_INFO || frame->size != WBLP_INFO_SIZE) return false;
        app->flash = wblp_u32(p);
        app->psram = wblp_u32(p + 4);
        app->heap = wblp_u32(p + 8);
        app->uptime = wblp_u32(p + 12);
        if(app->state != LinkOnline) {
            if(app->hardware.connected_before) ++app->hardware.reconnects;
            app->hardware.connected_before = true;
        }
        app->hardware.flash = app->flash;
        app->hardware.psram = app->psram;
        app->hardware.heap = app->heap;
        app->hardware.uptime = app->uptime;
        app->state = LinkOnline;
        return true;
    case WBLP_GET_CAPS:
        if(frame->type != WBLP_CAPS || frame->size != 1) return false;
        app->capabilities = p[0];
        app->capabilities_known = true;
        return true;
    case WBLP_GET_EXTRA_CAPS:
        if(frame->type != WBLP_EXTRA_CAPS || frame->size != 1) return false;
        app->extra_capabilities = p[0];
        app->extra_caps_known = true;
        return true;
    case WBLP_PING:
        return frame->type == WBLP_PONG && !frame->size;
    default:
        break;
    }
    const bool ble = request >= WBLP_BLE_START && request <= WBLP_BLE_STOP;
    const bool full = request == WBLP_WIFI_FULL_STATUS || request == WBLP_WIFI_FULL_ITEM;
    const RadioScreen radio = ble ? RadioBle : RadioWifi;
    SignalTracker* tracker = &app->tracker;
    if((request == WBLP_WIFI_ITEM && frame->type == WBLP_WIFI_RECORD) ||
       (request == WBLP_BLE_ITEM && frame->type == WBLP_BLE_RECORD) ||
       (request == WBLP_WIFI_FULL_ITEM && frame->type == WBLP_WIFI_FULL_RECORD)) {
        const bool valid = full ? wblp_wifi_valid_full_record(p, frame->size) :
                           ble  ? wblp_ble_valid_record(p, frame->size) :
                                  wblp_wifi_valid_record(p, frame->size);
        if(!valid) return false;
        const uint16_t index = full ? wblp_wifi_full_index(p) : p[0];
        if(app->radio != radio) return true;
        if(tracker->selected) {
            if(!tracker->running || tracker->phase != SignalReading) return true;
            if(index != tracker->lookup_index) return false;
            const uint8_t* address = p + (ble ? (int)WBLP_BLE_ADDRESS : (int)WBLP_WIFI_BSSID);
            if(memcmp(address, tracker->address, sizeof(tracker->address)) == 0 &&
               (!ble || p[WBLP_BLE_ADDRESS_TYPE] == tracker->address_type)) {
                const int16_t rssi = ble ? wblp_ble_rssi(p[WBLP_BLE_RSSI]) :
                                           signed_rssi(p[WBLP_WIFI_RSSI]);
                signal_tracker_complete(tracker, rssi);
            } else if(++tracker->lookup_index >= tracker->lookup_count) {
                signal_tracker_complete(tracker, SignalMissing);
            }
        } else if(scan_live(app)) {
            ScanCache* cache = scan_cache(app);
            if(cache && index < ScanCacheLimit && index < cache->count) {
                memcpy(
                    cache->rows[index],
                    p,
                    ble ? (size_t)WBLP_BLE_RECORD_SIZE : (size_t)WBLP_WIFI_RECORD_SIZE);
                cache->present[index] = true;
            }
            if(app->channels_visible && index == app->channel_index && !ble) {
                ++app->channels[p[WBLP_WIFI_CHANNEL] - 1];
                ++app->channel_index;
            }
            if(index == app->record_index) {
                memcpy(
                    app->record,
                    p,
                    ble ? (size_t)WBLP_BLE_RECORD_SIZE : (size_t)WBLP_WIFI_RECORD_SIZE);
                app->have_record = true;
            }
        }
        return true;
    }
    if(full) {
        if(frame->type != WBLP_WIFI_FULL_STATE || !wblp_wifi_valid_full_state(p, frame->size))
            return false;
    } else if(
        frame->type != (ble ? WBLP_BLE_STATE : WBLP_WIFI_STATE) ||
        !wblp_wifi_valid_state(p, frame->size)) {
        return false;
    }
    const uint16_t retained = full ? wblp_u16(p + 1) : p[1];
    const uint16_t detected = full ? wblp_u16(p + 3) : retained;
    if(app->radio != radio) return true;
    if(tracker->selected) {
        const bool stopping = request == WBLP_WIFI_STOP || request == WBLP_BLE_STOP;
        if(!tracker->running || stopping || tracker->phase == SignalWaiting) return true;
        if(tracker->phase == SignalScanning && p[0] == WBLP_WIFI_RUNNING) return true;
        if(tracker->phase == SignalScanning && p[0] == WBLP_WIFI_READY && retained) {
            tracker->lookup_count = retained;
            tracker->lookup_index = 0;
            tracker->phase = SignalReading;
        } else {
            signal_tracker_complete(tracker, SignalMissing);
        }
    } else {
        // A status reply to an ITEM means the module no longer has this snapshot.
        if(request == WBLP_WIFI_ITEM || request == WBLP_WIFI_FULL_ITEM ||
           request == WBLP_BLE_ITEM) {
            if(!scan_live(app)) return true;
            ScanCache* cache = scan_cache(app);
            if(cache) cache->live = false;
            app->channels_visible = false;
            restore_scan(app);
            return true;
        }
        if(request == WBLP_WIFI_STOP || request == WBLP_BLE_STOP ||
           app->scan_state != WBLP_WIFI_RUNNING)
            return true;
        if(p[0] == WBLP_WIFI_READY || p[0] == WBLP_WIFI_FAILED)
            add_log(
                app,
                ble ? SavedLogBle : SavedLogWifi,
                p[0] == WBLP_WIFI_READY ? WBLP_DIAG_OK : WBLP_DIAG_FAILED,
                detected,
                0);
        app->scan_state = p[0];
        app->record_count = retained;
        app->detected_count = detected;
        if(app->record_index >= app->record_count) app->record_index = 0;
        ScanCache* cache = scan_cache(app);
        if(cache) {
            cache->count = retained;
            cache->detected = detected;
            cache->live = p[0] == WBLP_WIFI_READY;
        }
        select_scan_record(app);
    }
    return true;
}

static void start_tracker_address(LinkApp* app, const uint8_t* address, uint8_t address_type) {
    SignalTracker* tracker = &app->tracker;
    memset(tracker, 0, sizeof(*tracker));
    tracker->ble = app->radio == RadioBle;
    memcpy(tracker->address, address, sizeof(tracker->address));
    tracker->address_type = address_type;
    tracker->selected = true;
    tracker->running = true;
    tracker->immediate = true;
    tracker->started = furi_get_tick();
    if(app->saved) {
        tracker->interval = app->saved->data.gap;
        tracker->feedback = app->saved->data.feedback;
    }
}

static void start_tracker(LinkApp* app) {
    const bool ble = app->radio == RadioBle;
    const size_t offset = ble ? (int)WBLP_BLE_ADDRESS : (int)WBLP_WIFI_BSSID;
    start_tracker_address(app, app->record + offset, ble ? app->record[WBLP_BLE_ADDRESS_TYPE] : 0);
}

static void tracker_input(LinkApp* app, InputKey key, uint8_t* queued) {
    SignalTracker* tracker = &app->tracker;
    if(key == InputKeyBack) {
        *queued = 0;
        if(app->state == LinkOnline) *queued = tracker->ble ? WBLP_BLE_STOP : WBLP_WIFI_STOP;
        tracker->selected = false;
        tracker->running = false;
        ScanCache* cache = scan_cache(app);
        if(cache) cache->live = false;
        restore_scan(app);
        if(app->state != LinkOnline) app->radio = RadioNone;
    } else if(key == InputKeyOk) {
        const uint8_t required = tracker->ble ? WBLP_CAP_BLE : WBLP_CAP_WIFI;
        if(tracker->running) {
            tracker->running = false;
            *queued = tracker->ble ? WBLP_BLE_STOP : WBLP_WIFI_STOP;
        } else if(app->state == LinkOnline && (app->capabilities & required)) {
            tracker->running = true;
            tracker->phase = SignalWaiting;
            tracker->immediate = true;
        }
    } else if(key == InputKeyUp && tracker->interval < 3) {
        ++tracker->interval;
    } else if(key == InputKeyDown && tracker->interval) {
        --tracker->interval;
    } else if(key == InputKeyRight) {
        tracker->feedback = (tracker->feedback + 1) % 4;
    } else if(key == InputKeyLeft && !tracker->running && tracker->history.count) {
        tracker->save_pending = true;
    }
}

static void remember_favorite(LinkApp* app) {
    SavedFavorite entry = {0};
    const bool ble = app->radio == RadioBle;
    entry.radio = ble ? SavedBle : SavedWifi;
    memcpy(
        entry.address,
        app->record + (ble ? (int)WBLP_BLE_ADDRESS : (int)WBLP_WIFI_BSSID),
        sizeof(entry.address));
    const uint8_t* label_bytes = app->record + WBLP_WIFI_SSID;
    size_t label_size = app->record[WBLP_WIFI_SSID_LENGTH];
    if(ble) {
        entry.address_type = app->record[WBLP_BLE_ADDRESS_TYPE];
        const WblpBleAdvertising adv =
            wblp_ble_parse(app->record + WBLP_BLE_ADV, app->record[WBLP_BLE_ADV_LENGTH]);
        label_bytes = adv.name;
        label_size = adv.name_length;
    }
    entry.length = label_size < SavedLabelMax ? label_size : SavedLabelMax;
    if(entry.length) memcpy(entry.label, label_bytes, entry.length);
    app->favorite_hint = true;
    if(saved_favorite_add(&app->saved->data, &entry)) {
        app->saved->notice = SavedNoNotice;
        app->saved->dirty = true;
    } else {
        app->saved->notice = SavedFull;
    }
}

static void hardware_input(LinkApp* app, InputKey key, uint8_t* queued) {
    HardwareView* hw = &app->hardware;
    if(hw->power_confirmation != HardwarePowerNoAction) {
        if(key == InputKeyOk) hw->power_action = hw->power_confirmation;
        if(key == InputKeyOk || key == InputKeyBack)
            hw->power_confirmation = HardwarePowerNoAction;
        return;
    }
    if(key == InputKeyBack) {
        hw->visible = false;
    } else if(key == InputKeyLeft || key == InputKeyRight) {
        hw->page =
            (hw->page + (key == InputKeyRight ? 1 : HardwarePageCount - 1)) % HardwarePageCount;
    } else if(key == InputKeyOk) {
        if(hw->page == HardwarePower && !hw->power_usb) {
            hw->power_confirmation =
                (hw->power_enabled || hw->power_requested) ? HardwarePowerOff : HardwarePowerOn;
        } else if(hw->page == HardwareLed && hw->linked && hw->led_capable && !hw->led_waiting) {
            hw->led_waiting = true;
            hw->led_requested = false;
            *queued = WBLP_HW_IDENTIFY;
        } else if(hw->page == HardwareUart && hw->linked) {
            *queued = WBLP_PING;
        } else if(hw->page == HardwareTest && hw->linked && hw->capable && !hw->test_waiting) {
            hw->test_waiting = true;
            *queued = WBLP_HW_TEST;
        }
    }
}

static void open_wifi(LinkApp* app, bool immediate, uint8_t* queued) {
    net_view_open(&app->network, app->record);
    app->network.diagnostics_supported = (app->capabilities & WBLP_CAP_DIAGNOSTICS) != 0;
    app->network.tcp_supported = (app->capabilities & WBLP_CAP_TCP) != 0;
    app->network.http_supported = (app->capabilities & WBLP_CAP_HTTP) != 0;
    app->network.https_supported = (app->capabilities & WBLP_CAP_HTTPS) != 0;
    app->network.path_supported = (app->extra_capabilities & WBLP_EXTRA_HTTP_PATH) != 0;
    app->network.get_supported = (app->extra_capabilities & WBLP_EXTRA_HTTP_GET) != 0;
    app->network.mdns_supported = (app->extra_capabilities & WBLP_EXTRA_MDNS) != 0;
    app->join_saved = immediate;
    if(app->network.auth == WBLP_WIFI_AUTH_OPEN) {
        app->network.wifi_load = false;
        *queued = net_view_input(&app->network, InputKeyOk);
    }
}

static void change_scan(LinkApp* app, bool start, uint8_t* queued) {
    const bool ble = app->radio == RadioBle;
    *queued = start ? (ble ? WBLP_BLE_START : WBLP_WIFI_START) :
                      (ble ? WBLP_BLE_STOP : WBLP_WIFI_STOP);
    ScanCache* cache = scan_cache(app);
    if(cache && start) memset(cache, 0, sizeof(*cache));
    app->scan_state = start ? WBLP_WIFI_RUNNING : WBLP_WIFI_IDLE;
    app->record_count = app->detected_count = app->record_index = 0;
    app->have_record = app->details = false;
}

static void radio_menu_input(LinkApp* app, InputKey key, uint8_t* queued) {
    if(key == InputKeyBack) app->radio_menu = false;
    if(key == InputKeyUp && app->radio_action) --app->radio_action;
    if(key == InputKeyDown && app->radio_action < 2) ++app->radio_action;
    if(key != InputKeyOk) return;
    if(app->radio_action == 2) {
        change_scan(app, true, queued);
    } else if(app->radio == RadioBle) {
        if(app->radio_action == 0)
            app->details = !app->details;
        else if(can_open_services(app))
            app->gatt = (GattView){.visible = true, .confirm = true};
        else
            return;
    } else if(app->radio_action == 0) {
        memset(app->channels, 0, sizeof(app->channels));
        app->channel_index = 0;
        app->channels_visible = true;
        if(!scan_live(app)) {
            const ScanCache* cache = scan_cache(app);
            for(; cache && app->channel_index < app->record_count; ++app->channel_index) {
                const uint8_t channel = cache->rows[app->channel_index][WBLP_WIFI_CHANNEL];
                ++app->channels[channel - 1];
            }
        }
    } else if(can_join(app)) {
        open_wifi(app, false, queued);
    } else {
        return;
    }
    app->radio_menu = false;
}

static bool handle_input(LinkApp* app, const InputEvent* input, uint8_t* queued) {
    app->favorite_hint = false;
    if(app->hardware.visible) {
        if(input->type != InputTypeLong) hardware_input(app, input->key, queued);
        return true;
    }
    if(app->saved && app->saved->open) {
        saved_panel_input(app->saved, input);
        if(app->saved->track_requested) {
            app->saved->track_requested = false;
            const SavedFavorite* favorite = &app->saved->data.favorites[app->saved->cursor];
            const bool ble = favorite->radio == SavedBle;
            if(app->state == LinkOnline &&
               (app->capabilities & (ble ? WBLP_CAP_BLE : WBLP_CAP_WIFI))) {
                app->saved->open = false;
                app->radio = ble ? RadioBle : RadioWifi;
                start_tracker_address(app, favorite->address, favorite->address_type);
            } else {
                app->saved->notice = SavedNeedModule;
            }
        }
        return true;
    }
    if(app->gatt.visible) {
        GattView* view = &app->gatt;
        if(view->read_visible) {
            if(input->key == InputKeyBack) {
                if(!view->read_confirm) *queued = WBLP_BLE_READ_STOP;
                gatt_view_clear_read(view);
            } else if(view->read_confirm && input->key == InputKeyOk && input->type == InputTypeShort) {
                view->read_confirm = false;
                view->read_state = WBLP_WIFI_RUNNING;
                *queued = WBLP_BLE_READ_START;
            }
        } else if(view->characteristic) {
            if(input->key == InputKeyBack)
                view->characteristic = false;
            else if(input->key == InputKeyUp && view->char_index) {
                --view->char_index;
                view->char_loaded = false;
            } else if(input->key == InputKeyDown && view->char_index + 1 < view->char_count) {
                ++view->char_index;
                view->char_loaded = false;
            } else if(
                input->key == InputKeyOk && input->type == InputTypeShort &&
                (app->extra_capabilities & WBLP_EXTRA_BLE_READ) && view->char_loaded &&
                (view->char_record[WBLP_BLE_CHAR_PROPERTIES] & WBLP_BLE_CHAR_READ)) {
                view->read_visible = true;
                view->read_confirm = true;
            }
        } else if(input->key == InputKeyBack) {
            if(view->state == WBLP_WIFI_RUNNING) *queued = WBLP_BLE_GATT_STOP;
            view->visible = false;
        } else if(view->confirm && input->key == InputKeyOk && input->type == InputTypeShort) {
            view->confirm = false;
            view->state = WBLP_WIFI_RUNNING;
            *queued = WBLP_BLE_GATT_START;
        } else if(
            input->key == InputKeyOk && input->type == InputTypeShort && view->have_record &&
            (app->extra_capabilities & WBLP_EXTRA_BLE_CHAR)) {
            view->characteristic = true;
            view->char_state = WBLP_WIFI_RUNNING;
            view->char_index = view->char_count = 0;
            view->char_loaded = false;
        } else if(input->key == InputKeyUp && view->index) {
            --view->index;
            view->have_record = false;
        } else if(input->key == InputKeyDown && view->index + 1 < view->count) {
            ++view->index;
            view->have_record = false;
        }
        return true;
    }
    if(input->type == InputTypeLong) {
        if(input->key == InputKeyOk && app->network.screen == NetStatus &&
           app->network.status[0] == WBLP_NET_CONNECTED &&
           app->network.diagnostics == DiagClosed && !app->network.mdns.visible &&
           !app->network.profiles.visible && !app->network.range_visible &&
           !app->network.tools_visible) {
            net_view_open_range(&app->network);
            return true;
        }
        if(input->key == InputKeyOk && app->saved && !app->saved->open && app->have_record &&
           app->radio != RadioNone && !app->tracker.selected && !app->channels_visible &&
           !app->radio_menu && app->network.screen == NetClosed)
            remember_favorite(app);
        return true;
    }
    if(app->radio == RadioNone && !app->tracker.selected && app->network.screen == NetClosed) {
        if(app->tab == LinkTabHome && input->key == InputKeyDown) {
            app->hardware.page = HardwarePower;
            app->hardware.visible = true;
            return true;
        }
        const LinkTabAction action = link_tab_action(input->key);
        if(action == LinkTabExit) return false;
        if(action == LinkTabPrevious || action == LinkTabNext) {
            app->tab = link_tab_step(app->tab, action == LinkTabNext);
        } else if(action == LinkTabOpen && tab_available(app, app->tab)) {
            switch(app->tab) {
            case LinkTabWifi:
            case LinkTabBle:
                app->radio = app->tab == LinkTabWifi ? RadioWifi : RadioBle;
                restore_scan(app);
                break;
            case LinkTabSaved:
                app->saved->open = true;
                break;
            case LinkTabHardware:
                app->hardware.page = HardwareInfo;
                app->hardware.visible = true;
                break;
            default:
                break;
            }
        }
        return true;
    }
    if(app->network.screen != NetClosed) {
        const bool online = app->state == LinkOnline;
        if(online || input->key == InputKeyBack) {
            const uint8_t action = net_view_input(&app->network, input->key);
            if(action && online) *queued = action;
            if(app->network.screen == NetClosed) {
                restore_scan(app);
                if(*queued == WBLP_NET_CONNECT) *queued = 0;
            }
        }
    } else if(app->tracker.selected) {
        tracker_input(app, input->key, queued);
    } else if(app->channels_visible) {
        if(input->key == InputKeyBack) app->channels_visible = false;
    } else if(app->radio_menu) {
        radio_menu_input(app, input->key, queued);
    } else if(input->key == InputKeyBack) {
        if(app->radio == RadioNone) return false;
        if(app->scan_state == WBLP_WIFI_RUNNING) change_scan(app, false, queued);
        app->radio = RadioNone;
    } else if(input->key == InputKeyOk && app->have_record) {
        if(app->radio == RadioWifi && can_join(app)) {
            open_wifi(app, true, queued);
        } else {
            app->radio_action = app->radio == RadioWifi ? 1 : 0;
            app->radio_menu = true;
        }
    } else if(app->record_count) {
        const uint16_t previous = app->record_index;
        if(input->key == InputKeyUp && app->record_index) --app->record_index;
        if(input->key == InputKeyDown && app->record_index + 1 < app->record_count)
            ++app->record_index;
        if(previous != app->record_index) {
            ScanCache* cache = scan_cache(app);
            if(cache) cache->selected = app->record_index;
            select_scan_record(app);
        }
        if(app->have_record && input->key == InputKeyRight) {
            app->radio_action = 0;
            app->radio_menu = true;
        } else if(app->have_record && input->key == InputKeyLeft) {
            start_tracker(app);
        }
    } else if(input->key == InputKeyOk) {
        change_scan(app, app->scan_state != WBLP_WIFI_RUNNING, queued);
    }
    return true;
}

static uint8_t next_request(const LinkApp* app, uint8_t queued, uint32_t elapsed) {
    if(queued) return queued;
    if(app->state == LinkReading) return WBLP_GET_INFO;
    if(app->state != LinkOnline) return elapsed >= 1000 ? WBLP_HELLO : 0;
    if(!app->capabilities_known) return WBLP_GET_CAPS;
    if(!app->extra_caps_known && (app->capabilities & WBLP_CAP_NETWORK))
        return WBLP_GET_EXTRA_CAPS;
    if(app->hardware.visible && (app->extra_capabilities & WBLP_EXTRA_HARDWARE) &&
       (app->hardware.page == HardwareInfo || app->hardware.page == HardwareModule)) {
        return elapsed >= 900 ? WBLP_HW_STATUS : 0;
    }
    if(app->network.mdns.visible) {
        const MdnsView* view = &app->network.mdns;
        if(view->state == WBLP_WIFI_RUNNING) return elapsed >= 250 ? WBLP_MDNS_STATUS : 0;
        if(view->count && !view->have_record) return elapsed >= 80 ? WBLP_MDNS_ITEM : 0;
        return elapsed >= 800 ? WBLP_NET_STATUS : 0;
    }
    if(app->network.screen != NetClosed) {
        if(app->network.range_visible) {
            if(!app->network.range_stopping &&
               app->network.range_result[WBLP_RANGE_STATE] == WBLP_RANGE_RUNNING)
                return elapsed >= 250 ? WBLP_RANGE_STATUS : 0;
            return elapsed >= 900 ? WBLP_NET_STATUS : 0;
        }
        if(app->network.diagnostics == DiagResult && app->network.result[1] == WBLP_DIAG_RUNNING)
            return elapsed >= 250 ? WBLP_NET_DIAG_STATUS : 0;
        if(app->network.diagnostics == DiagResult && app->network.result[1] == WBLP_DIAG_OK &&
           (app->network.result[0] == WBLP_DIAG_HTTP ||
            app->network.result[0] == WBLP_DIAG_HTTPS) &&
           app->network.preview_requested && !app->network.preview_checked)
            return WBLP_NET_HTTP_PREVIEW;
        if(app->network.diagnostics == DiagResult && app->network.result[1] == WBLP_DIAG_OK &&
           (app->network.result[0] == WBLP_DIAG_HTTP ||
            app->network.result[0] == WBLP_DIAG_HTTPS) &&
           !app->network.preview_requested && !app->network.length_checked)
            return WBLP_NET_HTTP_LENGTH;
        if(app->network.screen == NetStatus && (app->network.status[0] == WBLP_NET_CONNECTING ||
                                                app->network.status[0] == WBLP_NET_CONNECTED)) {
            return elapsed >= 500 ? WBLP_NET_STATUS : 0;
        }
        return elapsed >= 1000 ? WBLP_PING : 0;
    }
    if(app->gatt.visible) {
        if(app->gatt.read_visible) {
            if(app->gatt.read_state == WBLP_WIFI_RUNNING)
                return elapsed >= 250 ? WBLP_BLE_READ_STATUS : 0;
            return elapsed >= 1000 ? WBLP_PING : 0;
        }
        if(app->gatt.characteristic) {
            if(app->gatt.char_state == WBLP_WIFI_RUNNING)
                return elapsed >= 80 ? WBLP_BLE_CHAR_STATUS : 0;
            if(app->gatt.char_count && !app->gatt.char_loaded)
                return elapsed >= 80 ? WBLP_BLE_CHAR_ITEM : 0;
            return elapsed >= 1000 ? WBLP_PING : 0;
        }
        if(app->gatt.state == WBLP_WIFI_RUNNING) return elapsed >= 250 ? WBLP_BLE_GATT_STATUS : 0;
        if(app->gatt.count && !app->gatt.have_record)
            return elapsed >= 80 ? WBLP_BLE_GATT_ITEM : 0;
        return elapsed >= 1000 ? WBLP_PING : 0;
    }
    const bool full_wifi = app->capabilities & WBLP_CAP_WIFI_FULL;
    const uint8_t wifi_status = full_wifi ? WBLP_WIFI_FULL_STATUS : WBLP_WIFI_STATUS;
    const uint8_t wifi_item = full_wifi ? WBLP_WIFI_FULL_ITEM : WBLP_WIFI_ITEM;
    if(app->tracker.selected) {
        const SignalTracker* tracker = &app->tracker;
        if(tracker->running) {
            if(tracker->phase == SignalWaiting && signal_tracker_due(tracker))
                return tracker->ble ? WBLP_BLE_START : WBLP_WIFI_START;
            if(tracker->phase == SignalScanning && elapsed >= 250)
                return tracker->ble ? WBLP_BLE_STATUS : wifi_status;
            if(tracker->phase == SignalReading && elapsed >= 40)
                return tracker->ble ? WBLP_BLE_ITEM : wifi_item;
        }
        return elapsed >= 1000 ? WBLP_PING : 0;
    }
    if(app->radio != RadioNone) {
        const bool ble = app->radio == RadioBle;
        if(app->channels_visible) {
            if(app->channel_index < app->record_count && elapsed >= 40) return wifi_item;
            return elapsed >= 1000 ? WBLP_PING : 0;
        }
        if(app->scan_state == WBLP_WIFI_RUNNING && elapsed >= 250)
            return ble ? WBLP_BLE_STATUS : wifi_status;
        if(scan_live(app) && scan_item_index(app) < app->record_count && elapsed >= 40)
            return ble ? WBLP_BLE_ITEM : wifi_item;
        return elapsed >= 1000 ? WBLP_PING : 0;
    }
    return elapsed >= 1000 ? WBLP_GET_INFO : 0;
}

static bool process_profile_io(LinkApp* app) {
    ProfileView* view = &app->network.profiles;
    const ProfileOp action = view->pending;
    if(action == ProfileNoOp) return false;

    ServerProfile entry;
    if(action == ProfileSave && !net_view_profile_save(&app->network, &entry)) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        view->pending = ProfileNoOp;
        furi_mutex_release(app->mutex);
        return true;
    }
    if(action == ProfileDelete || action == ProfileUpdate) entry = view->selected;
    ProfileStore store;
    uint8_t slot, index = view->index;
    const ProfileRead loaded = profile_storage_load(&store, &slot);
    ProfileMessage message = ProfileNoMessage;
    if(loaded == ProfilesBroken) {
        message = ProfileDamaged;
    } else if(loaded == ProfilesUnavailable) {
        message = ProfileIoError;
    } else if(action != ProfileLoad) {
        bool changed = false;
        if(action == ProfileSave) {
            changed = profile_put(&store, &entry, &index);
            if(!changed) message = ProfileFull;
        } else {
            for(uint8_t i = 0; i < store.count; ++i) {
                if(!profile_same(&entry, &store.entries[i])) continue;
                index = i;
                if(action == ProfileDelete)
                    changed = profile_remove(&store, i);
                else
                    changed = profile_put(&store, &entry, &index);
                break;
            }
        }
        if(changed) {
            if(profile_storage_save(&store, &slot)) {
                if(action == ProfileDelete)
                    message = ProfileRemoved;
                else if(action == ProfileSave)
                    message = ProfileSaved;
            } else {
                message = ProfileIoError;
                profile_storage_load(&store, &slot);
            }
        }
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    view->store = store;
    view->index = store.count ? (index < store.count ? index : store.count - 1) : 0;
    view->message = message;
    view->pending = ProfileNoOp;
    furi_mutex_release(app->mutex);
    return true;
}

static bool process_wifi_io(LinkApp* app, uint8_t* queued) {
    NetView* net = &app->network;
    if(net->wifi_load) {
        uint8_t password[WBLP_NET_PASSWORD_MAX], length = 0;
        const bool found = wifi_storage_load(
            net->address, net->auth, net->ssid, net->ssid_len, password, &length);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        net->wifi_load = false;
        if(found && length) {
            memcpy(net->password, password, length);
            net->password_len = length;
            net->screen = NetSaved;
            if(app->join_saved) *queued = net_view_input(net, InputKeyOk);
        }
        furi_mutex_release(app->mutex);
        wblp_clear_secret(password, sizeof(password));
        return found && length;
    }
    if(net->screen == NetForgetPending) {
        const bool removed =
            wifi_storage_forget(net->address, net->auth, net->ssid, net->ssid_len);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        net->screen = removed ? NetForgetComplete : NetForgetError;
        furi_mutex_release(app->mutex);
        return true;
    }
    if(!net->wifi_commit) return false;
    const bool saved = wifi_storage_save(net->wifi_match, net->wifi_match_len);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    net->wifi_commit = false;
    net->wifi_notice = saved ? 1 : 2;
    wblp_clear_secret(net->wifi_match, sizeof(net->wifi_match));
    net->wifi_match_len = 0;
    furi_mutex_release(app->mutex);
    return true;
}

static bool process_saved_io(LinkApp* app) {
    SavedPanel* panel = app->saved;
    if(!panel || (!panel->dirty && !panel->export_requested)) return false;
    bool saved = true, exported = true;
    const bool write = panel->dirty, export = panel->export_requested;
    if(write) {
        saved = (panel->loaded == SlotReadOk || panel->loaded == SlotMissing) &&
                saved_storage_write(&panel->data, &panel->slot);
    }
    if(export) exported = saved_storage_export(&panel->data, furi_hal_rtc_get_timestamp());

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    panel->dirty = panel->export_requested = false;
    if(write) panel->notice = saved ? SavedStored : SavedWriteFailed;
    if(export) panel->notice = exported ? SavedExported : SavedWriteFailed;
    furi_mutex_release(app->mutex);
    return true;
}

static bool hardware_refresh(LinkApp* app, bool observe_power) {
    HardwareView* hw = &app->hardware;
    bool owned = hw->power_owned;
    const bool check_power = observe_power || hw->power_action != HardwarePowerNoAction;
    const bool otg_active = check_power ? furi_hal_power_is_otg_enabled() : hw->power_enabled;
    // OTG also drives VBUS. Read it as external power only when the boost is off.
    const bool usb_power = check_power ? !otg_active && furi_hal_power_get_usb_voltage() >= 4.0f :
                                         hw->power_usb;
    if(!usb_power && hw->power_action == HardwarePowerOn) {
        if(!power_is_otg_enabled(app->power) && !otg_active) {
            power_enable_otg(app->power, true);
            owned = true;
        }
    } else if(!usb_power && hw->power_action == HardwarePowerOff) {
        power_enable_otg(app->power, false);
        owned = false;
    }
    const bool requested = check_power ? power_is_otg_enabled(app->power) : hw->power_requested;
    const bool enabled = check_power ? furi_hal_power_is_otg_enabled() : hw->power_enabled;
    const bool linked = app->state == LinkOnline;
    const bool capable = (app->extra_capabilities & WBLP_EXTRA_HARDWARE) != 0;
    const bool led_capable = (app->extra_capabilities & WBLP_EXTRA_LED) != 0;
    const uint32_t dropped = app->rx_dropped, errors = app->rx_errors;
    const bool changed = hw->linked != linked || hw->capable != capable ||
                         hw->led_capable != led_capable || hw->power_owned != owned ||
                         hw->power_requested != requested || hw->power_enabled != enabled ||
                         hw->power_usb != usb_power || hw->dropped != dropped ||
                         hw->uart_errors != errors || hw->crc != app->decoder.crc_errors;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    hw->power_action = HardwarePowerNoAction;
    hw->power_owned = owned;
    hw->power_requested = requested;
    hw->power_enabled = enabled;
    hw->power_usb = usb_power;
    if(usb_power) hw->power_confirmation = HardwarePowerNoAction;
    hw->linked = linked;
    hw->capable = capable;
    hw->led_capable = led_capable;
    hw->dropped = dropped;
    hw->uart_errors = errors;
    hw->crc = app->decoder.crc_errors;
    if(!linked) {
        hw->test_waiting = false;
        hw->have_ping = false;
        hw->led_waiting = hw->led_requested = false;
        hw->tests = hw->passed = 0;
        hw->module_valid = false;
    }
    furi_mutex_release(app->mutex);
    return changed;
}

static void run_link(LinkApp* app, FuriHalSerialHandle* port, ViewPort* viewport) {
    uint32_t last_send = furi_get_tick() - furi_ms_to_ticks(1000);
    uint8_t pending = 0, queued = 0;
    uint32_t power_poll = last_send;
    uint32_t animation_tick = last_send;
    for(;;) {
        InputEvent input;
        bool redraw = false;
        if(furi_message_queue_get(app->input, &input, furi_ms_to_ticks(20)) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            const bool active = handle_input(app, &input, &queued);
            furi_mutex_release(app->mutex);
            if(!active) break;
            redraw = true;
        }
        if(app->tracker.save_pending) {
            const bool saved = signal_tracker_export(&app->tracker);
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->tracker.save_pending = false;
            app->tracker.exported = saved ? SignalSaved : SignalSaveFailed;
            add_log(
                app,
                SavedLogSignal,
                saved ? WBLP_DIAG_OK : WBLP_DIAG_FAILED,
                app->tracker.history.count,
                0);
            furi_mutex_release(app->mutex);
            redraw = true;
        }
        uint8_t bytes[96];
        const size_t count = furi_stream_buffer_receive(app->rx, bytes, sizeof(bytes), 0);
        for(size_t i = 0; i < count; ++i) {
            WblpFrame frame;
            if(!wblp_feed(&app->decoder, bytes[i], &frame)) continue;
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            ++app->hardware.received;
            if(pending && frame.sequence == app->sequence && handle_reply(app, pending, &frame)) {
                if(pending == WBLP_PING && frame.type == WBLP_PONG) {
                    app->hardware.have_ping = true;
                    app->hardware.ping_ms = (uint64_t)(furi_get_tick() - last_send) * 1000 /
                                            furi_kernel_get_tick_frequency();
                }
                if(frame.type == WBLP_NET_DIAG_RESULT) {
                    const uint8_t followup = net_view_profile_result(&app->network);
                    if(followup) queued = followup;
                }
                if(app->state == LinkIncompatible) queued = 0;
                pending = 0;
                redraw = true;
            }
            if(frame.type == WBLP_BLE_READ_RESULT)
                wblp_clear_secret(app->decoder.bytes, sizeof(app->decoder.bytes));
            furi_mutex_release(app->mutex);
        }
        wblp_clear_secret(bytes, count);

        if(process_profile_io(app)) redraw = true;
        if(process_saved_io(app)) redraw = true;
        if(process_wifi_io(app, &queued)) redraw = true;
        if(app->tracker.feedback_pending) {
            app->tracker.feedback_pending = false;
            signal_tracker_feedback(app->notification, app->tracker.feedback);
        }
        const uint32_t now = furi_get_tick();
        const uint32_t elapsed =
            (now - last_send) * (uint64_t)1000 / furi_kernel_get_tick_frequency();
        const uint32_t timeout =
            pending == WBLP_NET_HTTP_LENGTH || pending == WBLP_NET_HTTP_PREVIEW ||
                    pending == WBLP_NET_HTTP_PREVIEW_START || pending == WBLP_NET_HTTPS_POST ?
                350 :
            pending == WBLP_WIFI_START || pending == WBLP_BLE_START ||
                    pending == WBLP_NET_CONNECT || pending == WBLP_NET_DISCONNECT ||
                    pending == WBLP_BLE_GATT_START || pending == WBLP_BLE_GATT_STOP ||
                    pending == WBLP_BLE_READ_START || pending == WBLP_BLE_READ_STOP ?
                2800 :
                1000;
        if(pending && elapsed >= timeout) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            if(pending == WBLP_GET_CAPS) {
                app->capabilities_known = true; /* Original firmware has no capability command. */
            } else if(pending == WBLP_GET_EXTRA_CAPS) {
                app->extra_caps_known = true;
            } else if(pending >= WBLP_RANGE_START && pending <= WBLP_RANGE_STOP) {
                const uint8_t action = net_view_range_timeout(&app->network, pending);
                if(action && !queued) queued = action;
            } else if(pending == WBLP_NET_HTTPS_POST) {
                if(app->network.diagnostics == DiagResult && app->network.post_result)
                    app->network.result[1] = WBLP_DIAG_TIMEOUT;
            } else if(pending == WBLP_NET_HTTP_PREVIEW_START) {
                if(app->network.diagnostics == DiagResult && app->network.preview_requested)
                    app->network.result[1] = WBLP_DIAG_UNAVAILABLE;
            } else if(pending == WBLP_NET_HTTP_PREVIEW) {
                if(app->network.diagnostics == DiagResult && app->network.preview_requested)
                    app->network.preview_checked = true;
            } else if(pending == WBLP_NET_HTTP_LENGTH) {
                if(app->network.diagnostics == DiagResult &&
                   app->network.result[1] == WBLP_DIAG_OK)
                    app->network.length_checked = true;
            } else {
                ++app->hardware.timeouts;
                if(app->state != LinkIncompatible) app->state = LinkConnecting;
                if(app->network.screen != NetClosed) {
                    net_view_close(&app->network);
                    app->network.screen = NetStatus;
                    app->network.status[0] = WBLP_NET_LINK_LOST;
                }
                if(app->tracker.selected) {
                    if(app->tracker.running) signal_tracker_complete(&app->tracker, SignalMissing);
                    app->tracker.running = false;
                } else {
                    app->radio = RadioNone;
                }
                app->channels_visible = app->radio_menu = false;
                app->gatt.visible = false;
                gatt_view_clear_read(&app->gatt);
                app->capabilities_known = false;
                app->capabilities = 0;
                app->extra_caps_known = false;
                app->extra_capabilities = 0;
                queued = 0;
            }
            furi_mutex_release(app->mutex);
            pending = 0;
            redraw = true;
        }
        if(app->state == LinkConnecting && app->tab == LinkTabHome && !app->hardware.visible &&
           app->network.screen == NetClosed && !app->tracker.selected &&
           (!app->saved || !app->saved->open) && now - animation_tick >= furi_ms_to_ticks(350)) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            app->connect_frame = (app->connect_frame + 1) % 3;
            furi_mutex_release(app->mutex);
            animation_tick = now;
            redraw = true;
        }
        const bool observe_power = app->hardware.visible &&
                                   now - power_poll >= furi_ms_to_ticks(250);
        if(observe_power) power_poll = now;
        if(hardware_refresh(app, observe_power) && app->hardware.visible) redraw = true;
        if(!pending) {
            pending = next_request(app, queued, elapsed);
            if(pending) {
                queued = 0;
                if(app->tracker.selected && app->tracker.running &&
                   (pending == WBLP_WIFI_START || pending == WBLP_BLE_START)) {
                    app->tracker.phase = SignalScanning;
                }
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                if(pending == WBLP_HELLO || pending == WBLP_NET_CONNECT ||
                   pending == WBLP_WIFI_START || pending == WBLP_BLE_START ||
                   pending == WBLP_WIFI_STOP || pending == WBLP_BLE_STOP) {
                    if(app->scans[0] && pending != WBLP_BLE_STOP) app->scans[0]->live = false;
                    if(app->scans[1] && pending != WBLP_WIFI_STOP) app->scans[1]->live = false;
                }
                ++app->hardware.sent;
                furi_mutex_release(app->mutex);
                send_request(app, port, pending);
                last_send = now;
            }
        }
        if(redraw) view_port_update(viewport);
    }
    net_view_close(&app->network);
    send_request(app, port, WBLP_SHUTDOWN);
    furi_hal_serial_tx_wait_complete(port);
}

int32_t wildboar_link_app(void* arg) {
    UNUSED(arg);
    FuriHalSerialHandle* port = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    if(!port) {
        DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
        DialogMessage* message = dialog_message_alloc();
        dialog_message_set_header(message, "WildBoar Link", 64, 8, AlignCenter, AlignTop);
        dialog_message_set_text(message, "UART is busy", 64, 30, AlignCenter, AlignTop);
        dialog_message_set_buttons(message, NULL, "OK", NULL);
        dialog_message_show(dialogs, message);
        dialog_message_free(message);
        furi_record_close(RECORD_DIALOGS);
        return 0;
    }
    LinkApp app = {
        .rx = furi_stream_buffer_alloc(WBLP_WIRE, 1),
        .input = furi_message_queue_alloc(8, sizeof(InputEvent)),
        .mutex = furi_mutex_alloc(FuriMutexTypeNormal),
        .notification = furi_record_open(RECORD_NOTIFICATION),
        .power = furi_record_open(RECORD_POWER),
        .state = LinkConnecting,
    };
    app.scans[0] = calloc(1, sizeof(ScanCache));
    app.scans[1] = calloc(1, sizeof(ScanCache));
    app.saved = calloc(1, sizeof(*app.saved));
    if(app.saved) app.saved->loaded = saved_storage_load(&app.saved->data, &app.saved->slot);
    ViewPort* viewport = view_port_alloc();
    view_port_draw_callback_set(viewport, draw, &app);
    view_port_input_callback_set(viewport, input_callback, &app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, viewport, GuiLayerFullscreen);

    furi_hal_serial_init(port, WBLP_BAUD);
    furi_hal_serial_async_rx_start(port, receive_byte, &app, true);
    run_link(&app, port, viewport);
    furi_hal_serial_async_rx_stop(port);
    furi_hal_serial_deinit(port);
    furi_hal_serial_control_release(port);
    if(app.hardware.power_owned) power_enable_otg(app.power, false);

    gui_remove_view_port(gui, viewport);
    view_port_free(viewport);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_POWER);
    furi_mutex_free(app.mutex);
    furi_message_queue_free(app.input);
    furi_stream_buffer_free(app.rx);
    free(app.saved);
    free(app.scans[0]);
    free(app.scans[1]);
    return 0;
}
