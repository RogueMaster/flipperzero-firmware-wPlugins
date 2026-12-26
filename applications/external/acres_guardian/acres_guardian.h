// ACRES Guardian - a free, defensive Flipper Zero app.
// Made by H.E. Alex Judah (Alex Ben Judah). Welcome all. World peace.
// SPDX-License-Identifier: MIT
#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/elements.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_box.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/variable_item_list.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#define AG_VERSION "1.11"

#include "ag_config.h"
#include "ag_lang.h"
#define AG_TAG      "AcresGuardian"
#define AG_LOG_PATH APP_DATA_PATH("findings.log")
#define AG_ALERTS_PATH \
    APP_DATA_PATH("alerts.txt") // written by the phone: alert strength and signals marked as yours
#define AG_KNOWN_MAX     16
#define AG_BASE_MAX      24
#define AG_SPEC_COLS     128
#define AG_SPECTRUM_PATH APP_DATA_PATH("spectrum.txt")
#define AG_LINES         5
#define AG_LINE_LEN      42
#define AG_SUB_FREQS     12

typedef enum {
    AgViewSplash,
    AgViewMenu,
    AgViewWifiMenu,
    AgViewTool,
    AgViewText,
    AgViewConfirm,
    AgViewSettings,
} AgView;

typedef enum {
    AgToolNone,
    AgToolSweep,
    AgToolBug,
    AgToolSubGhz,
    AgToolNfcField,
    AgToolRfidField,
    AgToolNfcCard,
    AgToolIr,
    AgToolWifi,
    AgToolGpio,
    AgToolSentry,
    AgToolCar,
    AgToolSleeve,
    AgToolSpectrum,
} AgTool;

typedef enum {
    AgMenuSweep,
    AgMenuBug,
    AgMenuSubGhz,
    AgMenuNfcField,
    AgMenuRfidField,
    AgMenuNfcCard,
    AgMenuIr,
    AgMenuWifi,
    AgMenuGpio,
    AgMenuLog,
    AgMenuClearLog,
    AgMenuHelp,
    AgMenuAbout,
    AgMenuSentry,
    AgMenuCar,
    AgMenuSleeve,
    AgMenuSpectrum,
    AgMenuSettings,
} AgMenuItem;

typedef enum {
    AgEventSplashDone = 1000,
    AgEventClearLogYes,
    AgEventClearLogNo,
    AgEventSettingsRebuild,
} AgCustomEvent;

typedef struct {
    const char* label;
    const char* command;
    const char* finding_word; // what one result line means
    bool alert; // vibrate on findings
    bool needs_bt; // needs a classic ESP32 (not ESP32-S2)
} AgWifiCommand;

extern const AgWifiCommand ag_wifi_commands[];
extern const size_t ag_wifi_command_count;
extern uint32_t ag_sub_freqs[AG_SUB_FREQS]; // set by the Region setting (ag_lang.c)

typedef struct {
    AgTool tool;
    uint8_t wifi_cmd;
    uint32_t tick;
    uint8_t level; // 0 quiet, 1 notice, 2 alert
    char status[AG_LINE_LEN];
    // Sub-GHz
    int8_t rssi[AG_SUB_FREQS];
    int8_t peak[AG_SUB_FREQS];
    int8_t best_rssi;
    uint8_t best_idx;
    bool ext_radio;
    bool jamming;
    // field detectors
    bool field;
    uint32_t field_freq;
    // generic counters
    uint32_t count;
    int16_t closest;
    // text lines (NFC card, IR, Wi-Fi console)
    char lines[AG_LINES][AG_LINE_LEN];
    uint8_t line_count;
    bool board_ok;
    // GPIO
    uint8_t pins;
    bool otg;
    // Quick sweep
    uint8_t stage;
    bool done;
    char res[4][AG_LINE_LEN];
    uint8_t res_level[4];
    // Bug sweep (all bands)
    uint16_t bug_pass;
    uint16_t bug_steps;
    uint8_t bug_top_n;
    uint32_t bug_top_f[3];
    int8_t bug_top_r[3];
    uint8_t bug_top_pct[3];
    bool bug_lock;
    uint32_t bug_lock_f;
    int8_t bug_now;
    int8_t bug_peak;
    int8_t bug_alert_dbm;
    uint8_t bug_top_mine[3]; // 0 unknown, 1 marked as yours, 2 usual here (saved as normal)
    // Sentry mode
    bool sentry;
    uint16_t sentry_new;
    // Spectrum view: strongest dBm per screen column, and the highest seen
    int8_t spec[AG_SPEC_COLS];
    int8_t spec_peak[AG_SPEC_COLS];
} AgModel;

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    Submenu* menu;
    Submenu* wifi_menu;
    View* splash;
    View* tool_view;
    TextBox* text;
    DialogEx* confirm;
    VariableItemList* settings;
    NotificationApp* notif;
    Storage* storage;
    FuriString* text_buf;

    FuriThread* worker;
    volatile bool stop;
    volatile bool ok_pressed;
    AgTool tool;
    uint8_t wifi_cmd;

    bool splash_active;
    uint32_t splash_ticks;
    // set when the phone starts Guardian with a tool name, so it opens that tool after the splash
    AgTool launch_tool;
    int8_t launch_wifi;
    bool launch_log;
    uint32_t launch_bug_f; // phone asked Bug Sweep to go straight to finding this frequency
    bool tool_active;
    uint32_t last_alert;
    uint32_t log_lines;

    // shared with callbacks
    FuriStreamBuffer* rx_stream;
    volatile uint32_t ir_count;
    char ir_text[AG_LINE_LEN];
    volatile bool ir_new;
    uint8_t nfc_proto_num;
    uint16_t nfc_protos[4];
} AgApp;

// shared helpers (acres_guardian.c)
void ag_status(AgApp* app, const char* fmt, ...);
void ag_push_line(AgApp* app, const char* line);
void ag_alert(AgApp* app, uint8_t level, const char* tool, const char* text);
void ag_log(AgApp* app, const char* tool, const char* text);
bool ag_wait(AgApp* app, uint32_t ms);
// what usually sends on a frequency (for the chosen region); *normal is true for towers and other fixed infrastructure
const char* ag_band_kind(uint32_t f, bool* normal);

// tools (ag_tools.c / ag_wifi.c)
void ag_run_subghz(AgApp* app, uint32_t duration_ms, char* summary, uint8_t* level);
void ag_run_nfc_field(AgApp* app, uint32_t duration_ms, char* summary, uint8_t* level);
void ag_run_rfid_field(AgApp* app, uint32_t duration_ms, char* summary, uint8_t* level);
void ag_run_ir(AgApp* app, uint32_t duration_ms, char* summary, uint8_t* level);
void ag_run_nfc_card(AgApp* app);
void ag_run_gpio(AgApp* app);
void ag_run_bug(AgApp* app);
void ag_run_sentry(AgApp* app);
void ag_run_car(AgApp* app);
void ag_run_sleeve(AgApp* app);
void ag_run_spectrum(AgApp* app);
void ag_run_wifi(AgApp* app);
