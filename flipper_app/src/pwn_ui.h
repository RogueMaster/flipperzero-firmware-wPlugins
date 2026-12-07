#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>

#include "pwn_state.h"
#include "pwn_uart.h"
#include "pwn_pcap.h"
#include "pwn_blacklist.h"

typedef enum {
    PwnScreenMain = 0,
    PwnScreenApList,
    PwnScreenTarget,
    PwnScreenSettings,
    PwnScreenBlacklist,
    PwnScreenLog,
    PwnScreenConfirm,
    PwnScreenHsList,
} PwnScreen;

typedef enum {
    PwnConfirmNone = 0,
    PwnConfirmAttack,
    PwnConfirmAutoActive,
} PwnConfirmAction;

typedef enum {
    PwnAutoOff = 0,
    PwnAutoPassive,
    PwnAutoActive,
} PwnAutoMode;

typedef struct {
    PwnAutoMode auto_mode;
    bool hop;
    uint8_t channel; // 0 = auto-hop, 1..13 = fixed
    uint8_t aa_timeout_s; // Auto Active per-AP timeout: 15/30/60
    bool attack_until_hs; // true = stop after first valid HS, false = 5 min
} PwnSettings;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    PwnState* state;
    PwnUart* uart;
    PwnPcap* pcap;
    PwnBlacklist* blacklist;
    FuriTimer* timer;
    FuriSemaphore* exit_sem;

    PwnScreen screen;
    uint8_t list_scroll; // AP list scroll offset
    uint8_t list_selected; // AP list cursor
    uint8_t list_count; // AP list snapshot size (set on entry)
    char list_bssids[PWN_AP_MAX][18]; // snapshot of BSSIDs at entry
    uint8_t target_action; // 0=Attack/Stop, 1=Blacklist, 2=Back
    uint8_t settings_row; // Settings cursor row
    uint8_t settings_scroll; // Settings scroll offset
    uint8_t bl_scroll; // Blacklist scroll
    uint8_t log_scroll; // Log scroll from bottom
    uint8_t hs_selected; // Captured HS list cursor
    uint8_t hs_scroll; // Captured HS list scroll
    char selected_bssid[18]; // stable target across AP list re-sorting
    PwnConfirmAction confirm_action;
    char confirm_target[18]; // BSSID for confirm

    PwnSettings settings;
    bool uart_started;
    bool startup_done;
    bool attack_stop_sent; // "until first HS" STOP already sent
    bool pcap_for_attack; // PCAP was started for an attack/Auto Active
    bool attack_seen; // an attack target was observed since PCAP start
} GotchiFlipApp;

// UI entry: called from gotchiflip_app.c
void pwn_ui_draw(Canvas* canvas, void* context);
void pwn_ui_handle_input(GotchiFlipApp* app, InputEvent* event);
