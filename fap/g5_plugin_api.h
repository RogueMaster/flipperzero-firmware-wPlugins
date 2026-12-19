#pragma once

#include "guided_audit.h"
#include "ident_parse.h"
#include "rgb_config.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef G5_PLUGIN_HOST_TEST
typedef struct Canvas Canvas;
typedef struct Icon Icon;
typedef struct Storage Storage;
typedef struct ViewDispatcher ViewDispatcher;
typedef struct SceneManager SceneManager;
typedef struct Submenu Submenu;
typedef struct Widget Widget;
typedef struct Loading Loading;
typedef struct VariableItemList VariableItemList;
typedef struct ByteInput ByteInput;
typedef struct TextInput TextInput;
typedef struct {
    uint32_t type;
    uint32_t event;
} SceneManagerEvent;
#else
#include <gui/canvas.h>
#include <gui/icon.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/loading.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>
#include <storage/storage.h>
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define G5_PLUGIN_APP_ID      "5ghost_wifi_lab"
#define G5_PLUGIN_API_VER     4u
#define G5_PLUGIN_APP_VERSION "3.0.0"
#define G5_PLUGIN_LATEST_FW   "3.0.0"

#define G5_PLUGIN_BLE_PATH    APP_ASSETS_PATH("plugins/5ghost_plugin_ble.fal")
#define G5_PLUGIN_RGB_PATH    APP_ASSETS_PATH("plugins/5ghost_plugin_rgb.fal")
#define G5_PLUGIN_AUDIT_PATH  APP_ASSETS_PATH("plugins/5ghost_plugin_audit.fal")
#define G5_PLUGIN_PORTAL_PATH APP_ASSETS_PATH("plugins/5ghost_plugin_portal.fal")
#define G5_PLUGIN_WIFI_PATH   APP_ASSETS_PATH("plugins/5ghost_plugin_wifi.fal")

/* Plugin slot discriminator (single-slot mutual exclusion; <= 7 for 3-bit packing). */
typedef enum {
    G5_PLUGIN_NONE = 0,
    G5_PLUGIN_BLE = 1,
    G5_PLUGIN_RGB = 2,
    G5_PLUGIN_AUDIT = 3,
    G5_PLUGIN_PORTAL = 4,
    G5_PLUGIN_WIFI = 5,
} G5PluginKind;

/* Shared view slots owned by the host application. */
typedef enum {
    G5_SHARED_VIEW_SUBMENU = 0,
    G5_SHARED_VIEW_WIDGET = 1,
    G5_SHARED_VIEW_LOADING = 2,
    G5_SHARED_VIEW_VARLIST = 3,
    G5_SHARED_VIEW_BYTE_INPUT = 4,
    G5_SHARED_VIEW_TEXT_INPUT = 5,
    G5_SHARED_VIEW_SCAN_PROG = 6,
    G5_SHARED_VIEW_SCANNED_WIFIS = 7,
    G5_SHARED_VIEW_HANDSHAKE = 8,
    G5_SHARED_VIEW_HOME = 9,
    G5_SHARED_VIEW_COUNT = 10,
} G5SharedViewSlot;

/* Plugin-owned BLE Canvas view ID slots provided by the host ViewDispatcher enum. */
typedef enum {
    G5_BLE_VIEW_LIST = 0,
    G5_BLE_VIEW_INFO = 1,
    G5_BLE_VIEW_GATT = 2,
    G5_BLE_VIEW_RAW = 3,
    G5_BLE_VIEW_COUNT = 4,
} G5BleViewSlot;

/* Stable local scene IDs owned by 5ghost_plugin_ble.fal (decoupled from host Ghost5Scene order). */
typedef enum {
    G5_BLE_SCENE_MENU = 0,
    G5_BLE_SCENE_SCAN = 1,
    G5_BLE_SCENE_LIST = 2,
    G5_BLE_SCENE_INFO = 3,
    G5_BLE_SCENE_GATT_PROBE = 4,
    G5_BLE_SCENE_RAW = 5,
    G5_BLE_SCENE_ADV_LIB = 6,
    G5_BLE_SCENE_ADV_DEL = 7,
    G5_BLE_SCENE_ADV_DEL_ASK = 8,
    G5_BLE_SCENE_ADV_HEX = 9,
    G5_BLE_SCENE_ADV_DUR = 10,
    G5_BLE_SCENE_ADV_RUN = 11,
    G5_BLE_SCENE_IBEACON_DUR = 12,
    G5_BLE_SCENE_IBEACON_INPUT = 13,
    G5_BLE_SCENE_IBEACON_BCAST = 14,
    G5_BLE_SCENE_BADBLE_CONFIG = 15,
    G5_BLE_SCENE_BADBLE_FILE = 16,
    G5_BLE_SCENE_BADBLE_RUN = 17,
    G5_BLE_SCENE_COUNT = 18,
} G5BleSceneId;

/* Stable local scene IDs owned by 5ghost_plugin_rgb.fal. */
typedef enum {
    G5_RGB_SCENE_SETTINGS = 0,
    G5_RGB_SCENE_COLORS = 1,
    G5_RGB_SCENE_HEX = 2,
    G5_RGB_SCENE_SHOWCASE = 3,
    G5_RGB_SCENE_HELP = 4,
    G5_RGB_SCENE_REGION = 5,
    G5_RGB_SCENE_SCAN_ROUNDS = 6,
    G5_RGB_SCENE_COUNT = 7,
} G5RgbSceneId;

/* Stable local scene IDs owned by 5ghost_plugin_audit.fal. */
typedef enum {
    G5_AUDIT_SCENE_SELECT = 0,
    G5_AUDIT_SCENE_RUN = 1,
    G5_AUDIT_SCENE_HS_SELECT = 2,
    G5_AUDIT_SCENE_HS_CAPTURE = 3,
    G5_AUDIT_SCENE_PMKID_SELECT = 4,
    G5_AUDIT_SCENE_PMKID_CAPTURE = 5,
    G5_AUDIT_SCENE_COUNT = 6,
} G5AuditSceneId;

/* Plugin-owned Wi-Fi Canvas view ID slots provided by the host ViewDispatcher enum. */
typedef enum {
    G5_WIFI_VIEW_LIST = 0,
    G5_WIFI_VIEW_INFO = 1,
    G5_WIFI_VIEW_CHANNEL = 2,
    G5_WIFI_VIEW_STA = 3,
    G5_WIFI_VIEW_COUNT = 4,
} G5WifiViewSlot;

/* Stable local scene IDs owned by 5ghost_plugin_portal.fal. */
typedef enum {
    G5_PORTAL_SCENE_CONFIG_AP = 0,
    G5_PORTAL_SCENE_PORTAL_FILE = 1,
    G5_PORTAL_SCENE_EVIL_CREDS = 2,
    G5_PORTAL_SCENE_CONFIG_ATTACK = 3,
    G5_PORTAL_SCENE_CUSTOM_MAC = 4,
    G5_PORTAL_SCENE_BEACON_NET = 5,
    G5_PORTAL_SCENE_BEACON_CUSTOM = 6,
    G5_PORTAL_SCENE_BEACON_INFO = 7,
    G5_PORTAL_SCENE_CHANNEL_MAP = 8,
    G5_PORTAL_SCENE_COUNT = 9,
} G5PortalSceneId;

/* Stable local scene IDs owned by 5ghost_plugin_wifi.fal. */
typedef enum {
    G5_WIFI_SCENE_LIST = 0,
    G5_WIFI_SCENE_INFO = 1,
    G5_WIFI_SCENE_DEAUTH_CONFIRM = 2,
    G5_WIFI_SCENE_STA_LIST = 3,
    G5_WIFI_SCENE_COUNT = 4,
} G5WifiSceneId;

/* Shared custom event IDs (must stay lockstep with ghost5.c GHOST_EVT_*). */
#define G5_EVT_HS_UPDATE             0x201u
#define G5_EVT_HS_DONE               0x202u
#define G5_EVT_HS_ERROR              0x203u
#define G5_EVT_EV_CRED               0x204u
#define G5_EVT_LOAD_PORTAL           0x205u
#define G5_EVT_PMKID_UPDATE          0x207u
#define G5_EVT_PMKID_DONE            0x208u
#define G5_EVT_AP_RESCAN             0x209u
#define G5_EVT_CONFIG_AP_REBUILD     0x20Au
#define G5_EVT_CONFIG_ATTACK_REBUILD 0x20Bu
#define G5_EVT_CONFIG_AP_START       0x20Cu
#define G5_EVT_GATT_PROBE            0x20Du
#define G5_EVT_BLE_RAW               0x20Eu
#define G5_EVT_BADBLE_LOAD_FILE      0x20Fu
#define G5_EVT_BADBLE_LOAD_PRESET    0x210u
#define G5_EVT_BADBLE_START          0x211u
#define G5_EVT_BADBLE_UPDATE         0x212u
#define G5_EVT_BADBLE_DONE           0x213u
#define G5_EVT_BADBLE_STOP           0x214u
#define G5_EVT_MULTI_DEAUTH_START    0x215u
#define G5_EVT_AUDIT_TICK            0x216u
#define G5_EVT_BLEADV_SAVE           0x217u
#define G5_EVT_BLEADV_OPEN           0x218u
#define G5_EVT_BLEADV_HEX            0x219u
#define G5_EVT_BLEADV_DONE           0x21Au
#define G5_EVT_BLEADV_FAIL           0x21Bu
#define G5_EVT_BLEADV_DEL            0x21Cu
#define G5_EVT_SSID_TICK             0x21Du
#define G5_EVT_DEAUTH_CONFIRM        0x21Eu
#define G5_EVT_DEAUTH_CANCEL         0x21Fu
#define G5_EVT_RGB_OPEN_COLORS       0x222u
#define G5_EVT_RGB_OPEN_SHOWCASE     0x223u
#define G5_EVT_RGB_OPEN_HEX          0x224u
#define G5_EVT_RGB_HEX_SAVE          0x225u
#define G5_EVT_RGB_RESET_COLORS      0x226u
#define G5_EVT_IBEACON_DONE          0x227u
#define G5_EVT_SCAN_TICK             0x228u
#define G5_EVT_SCAN_PROG             0x229u
#define G5_EVT_SCAN_DONE             0x22Au
#define G5_EVT_RADAR_OPEN            0x22Bu
#define G5_EVT_EV_STAT               0x230u
#define G5_EVT_EV_VIBRO_OFF          0x231u
#define G5_EVT_REVEAL_TOGGLE         0x232u
#define G5_EVT_REVEAL_UPDATE         0x233u
#define G5_EVT_DEAUTH_STAT           0x234u
#define G5_EVT_OPEN_STA_LIST         0x235u
#define G5_EVT_IBEACON_SAVE          0x236u
#define G5_EVT_BEACON_SSID_SAVE      0x243u
#define G5_EVT_PORTAL_HANDOFF        0x244u
/* Note: 0x237..0x242 and 0x245..0x246 are reserved by host GHOST_EVT_OPEN_* in ghost5.c. */
#define G5_EVT_DEFERRED_PREV_SCENE   0x247u
#define G5_EVT_WIFI_BACK_TO_HUB      0x248u

#define G5_MENU_IDX_LIST_WIFIS    1
#define G5_MENU_IDX_CUSTOM_BEACON 2
#define G5_MENU_IDX_CREATE_AP     3

#define G5_PLUGIN_SCAN_MODE_STA        3u
#define G5_PLUGIN_SCAN_MODE_HS_PICK    4u
#define G5_PLUGIN_SCAN_MODE_PMKID_PICK 5u

/* Shared UI/storage constants used across host & plugins. */
#define G5_PLUGIN_DATA_DIR         "/ext/apps_data/5ghost_wifi_lab"
#define G5_PLUGIN_BASENAME_MAX     32u
#define G5_PLUGIN_LIST_ROWS        4
#define G5_PLUGIN_LIST_TOP         13
#define G5_PLUGIN_LIST_RH          12
#define G5_PLUGIN_AP_RESCAN_ID     0x7FFFFFFFu

/* Shared AP scan table row owned by host and accessed directly by wifi.fal / host. */
typedef struct {
    int idAP;
    char* APssid;
    char APbssid[18];
    int channel;
    int rssi;
    int security;
    int pmf;
    bool deauth;
    bool selected;
    uint8_t ht;
    int8_t off;
    char cc[4];
    uint8_t wifi_gen;
    uint16_t bw;
    bool eap;
    bool wps;
} APDetails;

/* 8-byte cross-plugin handoff & persistent attack config (wifiInfoScene <-> portal.fal). */
#define G5_HANDOFF_NONE            0u
#define G5_HANDOFF_WIFI_TO_EDIT    1u
#define G5_HANDOFF_WIFI_TO_EVIL    2u

#define G5_HANDOFF_MAC_TYPE_MASK   0x03u
#define G5_HANDOFF_PORTAL_CUSTOM   0x04u
#define G5_HANDOFF_PORTAL_READY    0x08u
#define G5_HANDOFF_PORTAL_FAILED   0x10u
#define G5_HANDOFF_MODE_SHIFT      5u
#define G5_HANDOFF_MODE_MASK       0xE0u

#define G5_HANDOFF_REASON_MASK     0x1Fu
#define G5_HANDOFF_INFO_SKIP_SYNC  0x20u
#define G5_HANDOFF_MULTI_DEAUTH    0x40u
#define G5_HANDOFF_RADAR_PICK      0x80u

typedef struct {
    uint8_t custom_mac[6];
    uint8_t flags;
    uint8_t param;
} G5PortalHandoff;

_Static_assert(sizeof(G5PortalHandoff) == 8u, "G5PortalHandoff must be 8 bytes");

/* Compact read-only AP snapshot exposed by host to 5ghost_plugin_audit.fal. */
typedef struct {
    const char* ssid;
    const char* bssid;
    int channel;
    int pmf;
    bool eap;
    uint8_t wifi_gen;
    uint16_t bw;
} G5PluginApInfo;

/* Read-only host callback table passed into plugin->create(host).
 * Zero CompoundApiInterface: plugins resolve only firmware_api_interface and
 * call back into the host exclusively through this struct. */
typedef struct {
    uint32_t abi_version;
    void* app_ctx;

    /* Shared GUI handles owned by host. */
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    Submenu* submenu;
    Widget* widget;
    Loading* loading;
    VariableItemList* variable_list;
    ByteInput* byte_input;
    TextInput* text_input;

    uint32_t shared_view_ids[G5_SHARED_VIEW_COUNT];
    uint32_t ble_view_ids[G5_BLE_VIEW_COUNT];
    uint32_t wifi_view_ids[G5_WIFI_VIEW_COUNT];
    uint32_t about_view_id;
    uint32_t evil_creds_view_id;
    const Icon* icon_about;
    /* Host-resident empty string & noop enter callback so unloaded .fal never leaves dangling pointers. */
    const char* empty_str;
    void (*varlist_noop_enter_cb)(void* context, uint32_t index);

    /* UART & firmware capability queries. */
    void (*uart_send)(void* app_ctx, const char* data, size_t len);
    bool (*uart_port_busy)(void* app_ctx);
    bool (*is_tearing_down)(void* app_ctx);
    bool (*fw_is_official)(void* app_ctx);
    bool (*fw_has_cap)(void* app_ctx, char cap);
    void (*fw_get_ident)(
        void* app_ctx,
        char* ver_out,
        size_t ver_sz,
        char* caps_out,
        size_t caps_sz);
    void (*fw_get_ident_full)(void* app_ctx, G5IdentInfo* out_ident);
    bool (*fw_update_available)(G5FwStatus status, const char* fw_version);
    const char* (*ident_about_badge)(G5FwStatus status, char auth);
    bool (*ident_format_uid_label)(
        G5FwStatus status,
        char auth,
        const char* uid,
        bool uid_seen,
        char* out,
        size_t cap);

    /* Scene navigation & popups. */
    void (*ble_next_scene)(void* app_ctx, uint8_t ble_scene_id);
    bool (*ble_search_prev_scene)(void* app_ctx, uint8_t ble_scene_id);
    void (*rgb_next_scene)(void* app_ctx, uint8_t rgb_scene_id);
    uint32_t (*rgb_get_scene_state)(void* app_ctx, uint8_t rgb_scene_id);
    void (*rgb_set_scene_state)(void* app_ctx, uint8_t rgb_scene_id, uint32_t state);
    void (*audit_next_scene)(void* app_ctx, uint8_t audit_scene_id);
    void (*prev_scene)(void* app_ctx);
    void (*show_error_popup)(void* app_ctx, const char* header, const char* body);
    bool (*open_ble_radar)(void* app_ctx, const char* addr, const char* label);
    void (*set_menu_index_badble)(void* app_ctx);

    /* UI drawing, notifications, and Flipper LED helpers. */
    void (*ui_header)(Canvas* canvas, const char* title, const char* stat);
    void (*ui_ssid)(const char* ssid, char* out, size_t out_sz);
    void (*notify_saved)(void* app_ctx, bool ok);
    void (*notify_hs_saved)(void* app_ctx);
    void (*notify_single_vibro)(void* app_ctx);
    void (*led_set_state)(void* app_ctx, uint8_t led_state, uint8_t phase);
    void (*led_pulse_state)(void* app_ctx, uint8_t led_state);
    void (*led_scan_pulse)(void* app_ctx);
    void (*led_event)(void* app_ctx, uint8_t led_event);
    void (*led_slot_preview)(void* app_ctx, uint8_t slot);
    void (*led_reset)(void* app_ctx);
    void (*led_note_queue_delay)(uint32_t dur_ms);

    /* Storage / string helpers reused from host. */
    void (*ensure_data_dir)(Storage* storage);
    void (*csv_escape)(const char* in, char* out, size_t out_sz);
    void (*copy_basename)(char* out, size_t out_size, const char* path);

    /* Host-guarded BLE scan gate & async progress timer helpers. */
    void (*ble_rx_set_open)(void* app_ctx, bool open);
    uint8_t (*ble_rx_skip_count)(void* app_ctx);
    bool (*ble_rx_on_ok)(void* app_ctx, uint32_t* out_custom_event);
    bool (*ble_rx_accepts_data)(void* app_ctx);
    void (*ble_set_live_count)(void* app_ctx, int count);
    void (*scan_timer_start)(void* app_ctx, int total_ticks, uint8_t led_state);
    void (*scan_timer_stop)(void* app_ctx);
    bool (*scan_done_matches_gen)(void* app_ctx);
    bool (*scan_is_ble_mode)(void* app_ctx);
    bool (*scan_tick_advance)(void* app_ctx, int* elapsed_out, int* wait_left_out);

    /* RGB / Settings / About plugin host callbacks. */
    void (*rgb_get_cfg)(void* app_ctx, G5RgbUserConfig* out_cfg);
    void (*rgb_set_cfg)(void* app_ctx, const G5RgbUserConfig* cfg);
    void (*rgb_default_cfg)(G5RgbUserConfig* out_cfg);
    bool (*rgb_cfg_is_valid)(const G5RgbUserConfig* cfg);
    bool (*rgb_flipper_led_allowed)(const G5RgbUserConfig* cfg);
    void (*rgb_send_preview)(void* app_ctx);
    bool (*rgb_get_show_active)(void* app_ctx);
    void (*rgb_set_show_active)(void* app_ctx, bool active);
    void (*rgb_stop_show_if_active)(void* app_ctx);
    int (*region_get)(void* app_ctx);
    bool (*region_save_and_send)(void* app_ctx, int region);
    int (*scan_rounds_get)(void* app_ctx);
    void (*scan_rounds_set)(void* app_ctx, int rounds);

    /* Audit / Handshake / PMKID plugin host callbacks (Wi-Fi list, scan & path helpers). */
    bool (*audit_wifi_sweep_done)(void* app_ctx);
    int (*audit_wifi_count)(void* app_ctx);
    bool (*audit_wifi_get_ap)(void* app_ctx, int index, G5PluginApInfo* out_ap);
    int (*audit_wifi_get_selected)(void* app_ctx);
    void (*audit_wifi_set_selected)(void* app_ctx, int index);
    void (*audit_wifi_sort)(void* app_ctx);
    void (*audit_note_dfs_row)(char* buf, size_t cap, int ch);
    bool (*audit_ch_is_tx_allowed)(void* app_ctx, int ch);
    bool (*ch_is_tx_allowed_for)(int ch, int region);
    G5ChCap (*audit_ch_cap)(int ch);
    const char* (*audit_ch_block_short)(G5ChCap cap);
    const char* (*ch_block_button)(G5ChCap cap);
    void (*audit_show_ch_block)(void* app_ctx, int ch);
    size_t (*audit_format_phy_tag)(
        uint8_t wifi_gen,
        uint16_t bw,
        bool compact,
        char* out,
        size_t cap);
    size_t (*format_ap_phy_tag)(
        uint8_t wifi_gen,
        uint16_t bw,
        uint8_t ht,
        int8_t off,
        bool compact,
        char* out,
        size_t cap);
    int (*audit_listap_start)(void* app_ctx);
    bool (*audit_listap_is_finished)(void* app_ctx);
    void (*audit_listap_finish)(void* app_ctx, bool timed_out);
    void (*audit_listap_abort)(void* app_ctx);
    void (*audit_picker_scan_start)(void* app_ctx, uint8_t scan_mode);
    void (*audit_picker_scan_stop)(void* app_ctx);
    void (*audit_picker_scan_finish)(void* app_ctx, bool sort_by_rssi);
    bool (*audit_scan_is_mode)(void* app_ctx, uint8_t scan_mode);
    void (*audit_scan_progress_refresh)(void* app_ctx);
    int (*audit_sta_start)(void* app_ctx, const char* bssid, int ch);
    bool (*audit_sta_is_finished)(void* app_ctx, int* sta_count_out);
    void (*audit_sta_stop)(void* app_ctx, bool mark_timed_out);
    bool (*audit_get_scan_session_id)(void* app_ctx, char* out, size_t cap);
    size_t (*audit_session_format_id)(
        char* out,
        size_t cap,
        unsigned year,
        unsigned month,
        unsigned day,
        unsigned hour,
        unsigned minute,
        unsigned second,
        uint32_t tick);
    size_t (*audit_capture_path)(
        const char* data_dir,
        const char* scan_session_id,
        G5AuditFileKind kind,
        const char* file_session_id,
        char* out,
        size_t cap);
    size_t (*audit_join_path)(const char* dir, const char* basename, char* out, size_t cap);
    G5AuditJsonOps audit_json_ops;

    /* V3-08D2: Portal & Wi-Fi plugin host callbacks and 8B G5PortalHandoff trampoline. */
    int (*get_menu_index)(void* app_ctx);
    void (*set_menu_index)(void* app_ctx, int idx);
    G5PortalHandoff* (*portal_handoff)(void* app_ctx);
    void (*portal_next_scene)(void* app_ctx, uint8_t portal_scene_id);
    void (*wifi_next_scene)(void* app_ctx, uint8_t wifi_scene_id);
    bool (*wifi_back_to_hub)(void* app_ctx);
    void (*wifi_trigger_rescan)(void* app_ctx);
    void (*wifi_handoff_to_portal)(void* app_ctx, uint8_t handoff_mode);
    bool (*open_wifi_radar)(
        void* app_ctx,
        char kind,
        const char* mac,
        uint8_t ch,
        const char* label);
    APDetails* (*wifi_get_list)(void* app_ctx, int* out_count);
    void (*wifi_lock)(void* app_ctx);
    void (*wifi_unlock)(void* app_ctx);
    void (*wifi_get_scan_flags)(
        void* app_ctx,
        bool* out_timed_out,
        bool* out_exported,
        bool* out_save_failed);
    void (*wifi_set_scan_saved)(
        void* app_ctx,
        bool exported,
        bool save_failed,
        const char* session_id);
    const char* (*wifi_get_chf_lines)(void* app_ctx);
    void (*wifi_sta_scan_begin)(void* app_ctx, int ch);
    void (*wifi_sta_scan_end)(void* app_ctx, bool stop_radio);
    bool (*wifi_sta_rx_accepts)(void* app_ctx);
    bool (*evidence_atomic_write)(
        Storage* storage,
        const char* final_path,
        const void* content,
        size_t length);
} G5PluginHost;

/* Unified plugin vtable returned via FlipperAppPluginDescriptor.entry_point. */
typedef struct {
    uint32_t abi_version;
    G5PluginKind kind;
    void* (*create)(const G5PluginHost* host);
    void (*destroy)(void* ctx);
    void (*on_scene_enter)(void* ctx, uint8_t local_scene);
    bool (*on_scene_event)(void* ctx, uint8_t local_scene, SceneManagerEvent event);
    void (*on_scene_exit)(void* ctx, uint8_t local_scene);
    /* Called on UART worker thread under host plugin_rx_mutex.
     * MUST NOT call view_dispatcher_send_custom_event while holding plugin_rx_mutex;
     * write any deferred custom event ID to *out_custom_event instead.
     * Return true if the line was consumed by the plugin; false to let host continue. */
    bool (*on_uart_line)(void* ctx, const char* line, uint32_t* out_custom_event);
} G5PluginVtable;

#ifdef __cplusplus
}
#endif
