// SPDX-License-Identifier: AGPL-3.0-only
// Copyright © 2026 Jmaxxz

#pragma once

#include "radiora_protocol.h"
#include "radiora_capture.h"
#include "radiora_detail_input.h"

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_region.h>
#include <furi_hal_subghz.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/elements.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/text_input.h>
#include <gui/modules/widget.h>
#if __has_include(<assets_icons.h>)
#include <assets_icons.h>
#define RADIORA_HAS_ASSETS_ICONS 1
#endif
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <stdio.h>
#include <string.h>

#define TAG "RadioRA"

#define RX_RING_SIZE     256u
#define RX_RING_MASK     (RX_RING_SIZE - 1u)
#define RX_DEDUP_MS      1200u

typedef enum {
    ViewMenu = 0,
    ViewHousesMenu,
    ViewRemoteList,
    ViewRemoteDetail,
    ViewRemoteActions,
    ViewHouseActions,
    ViewHouseSpecial,
    ViewHouseDetail,
    ViewMasterBtn,
    ViewScan,
    ViewHouseScan,
    ViewRawTx,
    ViewRxList,
    ViewRxDetail,
    ViewRxActions,
    ViewTextInput,
    ViewDimPicker,
    ViewTimedPicker,
    ViewByteInput,
    ViewExportSub,
    ViewAbout,
} RadioRaViewId;

typedef enum {
    MenuRemote = 0,
    MenuHouseScan,
    MenuRxDecode,
    MenuRxRaw,
    MenuRawTx,
    MenuExportSub,
    MenuAbout,
} RadioRaMenuIdx;

typedef enum {
    HouseActionAllOn = 0,
    HouseActionAllOff,
    HouseActionMasterBtn,
    HouseActionScan,
    HouseActionDiscoverMasters,
    HouseActionDiscoverRepeaters,
    HouseActionSpecial,
    HouseActionDetails,
    HouseActionRename,
} RadioRaHouseActionIdx;

typedef enum {
    SpecialActionSecSolidOn = 0,
    SpecialActionSecSolidOff,
    SpecialActionSecFlashOn,
    SpecialActionSecFlashOff,
    SpecialActionFlashOn,
    SpecialActionFlashOff,
    SpecialActionPrgLock,
    SpecialActionPrgUnlock,
    SpecialActionSpoofAll,
} RadioRaSpecialActionIdx;

typedef enum {
    ActionSaveRemote = 0,
    ActionSendOn,
    ActionSendOff,
    ActionDim75,
    ActionDim50,
    ActionDim25,
    ActionDimCustom,
    ActionTimed,
    ActionSaveSub,
} RadioRaActionIdx;

typedef enum {
    RemoteActionSendOn = 0,
    RemoteActionSendOff,
    RemoteActionDim,
    RemoteActionTimed,
    RemoteActionSpoof,
    RemoteActionDetails,
    RemoteActionToggleType,
    RemoteActionRename,
    RemoteActionDelete,
} RadioRaRemoteActionIdx;

typedef enum {
    TextPurposeSaveSub = 0,
    TextPurposeSaveRemote,
    TextPurposeRenameRemote,
    TextPurposeRenameHouse,
} TextInputPurpose;

typedef enum {
    RxTargetNone = 0,
    RxTargetDecode,
    RxTargetRemote,
    RxTargetScan,
    RxTargetHouseScan,
} RxTarget;

typedef struct {
    uint32_t duration;
    bool level;
} RxPulse;

typedef struct {
    uint8_t header[3];
    uint8_t payload[5];
    bool observed_sequence;
    bool tx_active;
    uint8_t tx_frame;
    char tx_label[20];
    char status_msg[40];
} RawTxViewModel;

typedef struct {
    RadioRaCapture capture;
    const RadioRaDeviceList* devices;
    uint8_t selected; // 0 = newest, up to count - 1
    int16_t rssi;
} RxListViewModel;

typedef struct {
    RadioRaEvent event;
    const RadioRaDeviceList* devices;
    uint8_t variant;
    bool valid;
    uint8_t cur_level;
    bool tx_allowed;
    bool tx_active;
    uint8_t tx_frame;
    char tx_label[20];
    char toast[36];
} RxDetailViewModel;

typedef struct {
    RadioRaDeviceList devices;
    uint8_t house;
    uint8_t house_indices[RADIORA_MAX_DEVICES];
    uint8_t house_count;
    uint8_t selected; // 0 = House Actions, 1..house_count = devices
    int16_t rssi;
    bool tx_allowed;
    bool tx_active;
    uint8_t tx_frame;
    char tx_label[20];
    char toast[32];
} RemoteListViewModel;

typedef struct {
    uint8_t house;
    char name[RADIORA_DEVICE_NAME_MAX];
    uint8_t total_devices;
    uint8_t known_devices;
    uint8_t on_devices;
    uint8_t rptr_count;
    uint8_t rptr_slot_mask;
    uint8_t seen_switches;
    uint16_t master_mask;
    uint32_t pkt_count;
    int8_t last_rssi;
    uint8_t detail_mode; // 0=Details, 1=Discover Masters, 2=Discover Repeaters
    bool tx_allowed;
    char toast[28];
} HouseDetailViewModel;

typedef struct {
    uint8_t house;
    bool used;
    uint8_t rptr_slot_mask;
    int8_t last_rssi;
    uint16_t master_mask;
    uint32_t seen_switches_mask;
    uint32_t pkt_count;
} RadioRaHouseStats;

typedef struct {
    RadioRaDevice device;
    bool valid;
    bool tx_allowed;
    uint8_t rptr_row;
    bool tx_active;
    uint8_t tx_frame;
    char tx_label[20];
    char toast[32];
} RemoteDetailViewModel;

typedef struct {
    uint8_t pct;
    uint8_t mode; // 0=Dim, 1=Spoof Single, 2=Spoof All 32
    bool tx_active;
    uint8_t tx_frame;
    char tx_label[20];
    char toast[28];
} DimPickerViewModel;

typedef struct {
    uint8_t mode; // 0=Silent (Link Claim), 1=Addr OFF, 2=Addr ON, 3=All OFF, 4=All ON
    uint8_t dev_id; // 0..31 (displayed as 1..32)
    bool scanning;
    bool done;
    uint16_t cur_house; // 0..255
    uint8_t found_houses[RADIORA_MAX_DEVICES];
    uint8_t found_count;
    uint8_t selected;
    const RadioRaDeviceList* devices;
    char toast[32];
} HouseScanViewModel;

typedef struct {
    uint8_t house;
    uint8_t mode; // 0=Probe OFF, 1=Probe ON, 2=All OFF (Fast), 3=All ON (Fast)
    bool scanning;
    bool done;
    uint8_t cur_id;
    uint8_t found_addrs[RADIORA_MAX_DEVICES];
    uint8_t found_levels[RADIORA_MAX_DEVICES];
    uint8_t found_count;
    uint8_t selected;
    const RadioRaDeviceList* devices;
    bool tx_allowed;
    char toast[32];
} ScanViewModel;

typedef struct {
    uint8_t seconds;
    uint8_t mode; // 0=Fade OFF, 1=Fade ON, 2=Delay OFF, 3=Delay ON
    uint8_t focus; // 0=Mode row, 1=Time row
    bool tx_active;
    uint8_t tx_frame;
    char tx_label[20];
    char toast[28];
} TimedPickerViewModel;

typedef struct {
    Gui* gui;
    NotificationApp* notifications;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    Submenu* houses_menu;
    Submenu* actions_menu;
    Submenu* remote_actions_menu;
    Submenu* house_actions_menu;
    Submenu* house_special_menu;
    View* remote_list_view;
    View* remote_detail_view;
    View* house_detail_view;
    View* master_btn_view;
    View* scan_view;
    View* house_scan_view;
    View* raw_tx_view;
    View* rx_list_view;
    View* rx_detail_view;
    View* dim_picker_view;
    View* timed_picker_view;
    ByteInput* byte_input;
    TextInput* text_input;
    View* export_sub_view;
    FuriThread* export_thread;
    FuriTimer* export_timer;
    uint8_t export_dim_slots[7];
    RadioRaExportMastersMode export_masters_mode;
    Widget* about_widget;
    char save_name[36];
    char house_header[32];
    char house_labels[RADIORA_MAX_DEVICES][32];
    TextInputPurpose text_purpose;
    bool dim_from_remote;
    bool master_from_remote;
    bool remote_from_houses;
    uint8_t active_house;
    uint8_t remote_selected; // actual index into app->devices.items

    // Shared settings
    uint8_t header[3];
    uint8_t payload[5];
    bool observed_sequence;
    bool settings_dirty;
    bool force_rx_only;
    RadioRaDeviceList devices;
    RadioRaHouseStats house_stats[RADIORA_MAX_HOUSES];

    // ByteInput scratch buffers
    uint8_t edit_header[3];
    uint8_t edit_payload[5];
    bool editing_header;

    // TX state
    RadioRaTimingBuf tx_buf;
    size_t tx_index;

    // RX state (ISR ring buffer + worker thread)
    volatile RxPulse rx_ring[RX_RING_SIZE];
    volatile uint32_t rx_wr;
    volatile uint32_t rx_rd;
    volatile bool rx_running;
    volatile RxTarget rx_target;
    volatile bool scan_running;
    volatile bool scan_replied;
    volatile bool scan_all_mode;
    volatile uint8_t scan_probe_house;
    volatile uint8_t scan_probe_addr;
    volatile uint8_t scan_reply_level;
    FuriThread* rx_thread;
    FuriThread* scan_thread;
    RadioRaDecoder decoder;
} RadioRaApp;

#define RADIORA_FIXED_FREQ_HZ 418000000u


static inline uint32_t app_get_freq(const RadioRaApp* app) {
    UNUSED(app);
    return RADIORA_FIXED_FREQ_HZ;
}

static inline bool app_tx_allowed(const RadioRaApp* app) {
    return !app->force_rx_only && furi_hal_region_is_frequency_allowed(app_get_freq(app));
}

static inline const char* app_tx_err_msg(const RadioRaApp* app) {
    return app_tx_allowed(app) ? "TX failed!" : "TX blocked: region";
}



typedef enum {
    TxAnimNone = 0,
    TxAnimRawTx,
    TxAnimDetail,
    TxAnimDimPicker,
    TxAnimTimedPicker,
    TxAnimRemote,
    TxAnimRemoteDetail,
    TxAnimMasterBtn,
} TxAnimTarget;

// Shared RF & UI helpers (implemented in radiora_app.c)
extern uint32_t g_text_input_back_view;
void radiora_rx_start(RadioRaApp* app, RxTarget target);
void radiora_rx_stop(RadioRaApp* app);
bool radiora_transmit_buffer(RadioRaApp* app);
bool radiora_transmit_buffer_anim(RadioRaApp* app, TxAnimTarget target, const char* label);
void draw_tx_animation(Canvas* canvas, uint8_t frame, const char* label);
bool rx_detail_get_packet(RadioRaApp* app, RadioRaPacket* out_pkt);
void rx_detail_set_level(RadioRaApp* app, uint8_t level);
void rx_detail_toast(RadioRaApp* app, const char* msg);
void send_captured_action(RadioRaApp* app, bool turn_on);
void send_dim_action(RadioRaApp* app, uint8_t level, const char* label);
uint8_t step_dim_level(uint8_t cur, bool up);
void sync_remote_list_model(RadioRaApp* app, const char* toast);
void open_dim_picker_for_remote(RadioRaApp* app, uint8_t dev_idx, uint8_t mode);
void text_input_done_cb(void* context);
uint32_t nav_to_menu_cb(void* context);
uint32_t nav_to_remote_list_cb(void* context);

// Switch & House Scanner + House Actions (implemented in view_scan.c)
void radiora_scan_stop(RadioRaApp* app);
void scan_view_draw(Canvas* canvas, void* model);
bool scan_view_input(InputEvent* event, void* context);
void house_scan_view_draw(Canvas* canvas, void* model);
bool house_scan_view_input(InputEvent* event, void* context);
typedef struct {
    uint8_t house;
    uint8_t master_idx; // 0..15 -> master_id = (master_idx << 4) | 0x06
    uint8_t btn_idx;    // 0..15 -> displayed as 1..16, wire nibble-swapped
    uint8_t action;     // 0=ON, 1=OFF, 2=Raise, 3=Lower, 4=LED ON, 5=LED OFF, 6=Save Master/Btn, 7=Save Btn
    uint8_t row;        // locked: 0=Button, 1=Action; unlocked: 0=Master, 1=Button, 2=Action
    bool locked_master; // True when opened from a saved Master Control in Remote
    char title[RADIORA_DEVICE_NAME_MAX];
    bool tx_active;
    uint8_t tx_frame;
    char tx_label[20];
    char toast[28];
} MasterBtnViewModel;

void house_detail_view_draw(Canvas* canvas, void* model);
bool house_detail_view_input(InputEvent* event, void* context);
void sync_house_detail_model(RadioRaApp* app, uint8_t house);
void master_btn_view_draw(Canvas* canvas, void* model);
bool master_btn_view_input(InputEvent* event, void* context);
void open_master_btn_view(
    RadioRaApp* app,
    uint8_t house,
    uint8_t master_id,
    const char* title,
    bool from_remote);
uint32_t nav_master_btn_back_cb(void* context);
void house_special_menu_cb(void* context, uint32_t index);
void house_actions_menu_cb(void* context, uint32_t index);
void houses_menu_cb(void* context, uint32_t index);
uint32_t nav_to_house_actions_cb(void* context);

// Export Remotes view (implemented in view_export.c)
#define EXPORT_DIM_ROW_COUNT 7u
extern const uint8_t export_default_dims[EXPORT_DIM_ROW_COUNT];
typedef enum {
    ExportPhaseConfig = 0,
    ExportPhaseConfirm,
    ExportPhaseRunning,
    ExportPhaseDone,
} ExportPhase;
typedef struct {
    ExportPhase phase;
    uint8_t dim_slots[EXPORT_DIM_ROW_COUNT];
    RadioRaExportMastersMode masters_mode;
    uint8_t cursor;
    uint8_t scroll;
    uint8_t house_count;
    uint32_t total_files;
    uint32_t done_files;
    uint8_t anim_tick;
    bool export_ok;
} ExportSubViewModel;
void export_sub_view_open(RadioRaApp* app);
void export_sub_join_worker(RadioRaApp* app);
uint32_t nav_export_back_cb(void* context);
void export_sub_view_draw(Canvas* canvas, void* model);
bool export_sub_view_input(InputEvent* event, void* context);

// Remote, Dim/Timed Pickers & RX Detail views (implemented in view_remote.c)
void dim_picker_view_draw(Canvas* canvas, void* model);
bool dim_picker_view_input(InputEvent* event, void* context);
void timed_picker_view_draw(Canvas* canvas, void* model);
bool timed_picker_view_input(InputEvent* event, void* context);
void open_remote_for_house(RadioRaApp* app, uint8_t house);
void remote_list_view_draw(Canvas* canvas, void* model);
bool remote_list_view_input(InputEvent* event, void* context);
void remote_detail_view_draw(Canvas* canvas, void* model);
bool remote_detail_view_input(InputEvent* event, void* context);
void actions_menu_cb(void* context, uint32_t index);
void rx_detail_view_draw(Canvas* canvas, void* model);
bool rx_detail_view_input(InputEvent* event, void* context);
uint32_t nav_text_input_back_cb(void* context);
uint32_t nav_dim_picker_back_cb(void* context);
