#pragma once
/* Shared types for wM-Buster. Kept minimal to limit RAM. */

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_box.h>
#include <gui/modules/popup.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/dialog_ex.h>
#include <storage/storage.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>

#include "../protocol/wmbus_link.h"
#include "../protocol/wmbus_compact.h"
#include "meter.h"
#include "meter_table.h"
#include "favourites.h"
#include "settings.h"
#include "../ui/scan_canvas.h"

#define WMBUS_APP_DATA_DIR        EXT_PATH("apps_data/wmbuster")
#define WMBUS_APP_KEYS_FILE       WMBUS_APP_DATA_DIR "/keys.csv"
#define WMBUS_APP_SETTINGS_FILE   WMBUS_APP_DATA_DIR "/settings.txt"
#define WMBUS_APP_FAVOURITES_FILE WMBUS_APP_DATA_DIR "/favourites.csv"
#define WMBUS_APP_METERS_FILE     WMBUS_APP_DATA_DIR "/meters.csv"
#define WMBUS_APP_LOG_DIR         WMBUS_APP_DATA_DIR "/log"
#define WMBUS_APP_EXPORT_DIR      WMBUS_APP_DATA_DIR "/export"

#define WMBUS_MAX_FRAME 290 /* L can be up to 255 + overhead */

typedef enum {
    WmbusSceneStart,
    WmbusSceneMeters,
    WmbusSceneDetail,
    WmbusSceneSettings,
    WmbusSceneAbout,
    WmbusSceneKeys,
    WmbusSceneExport,
    WmbusSceneClear, /* Clear meters: confirmation, then result */
    WmbusSceneKeyEntry, /* ByteInput for the detail meter's AES key */
    WmbusScene_Count,
} WmbusScene;

typedef enum {
    WmbusViewNone,
    WmbusViewDetail,
    WmbusViewSettings,
    WmbusViewSubmenu,
    WmbusViewPopup,
    WmbusViewScan, /* canvas-based meter list (custom) */
    WmbusViewDetailCanvas, /* canvas-based detail view (custom) */
    WmbusViewAbout, /* canvas-based about page (custom)  */
    WmbusViewByteInput, /* hex keypad for key entry          */
    WmbusViewClearDialog, /* added only while it asks          */
    WmbusView_Count,
} WmbusView;

/* Decrypted text of a meter whose row shows its readings in clear. Few
 * meters have both and a key, so these are allocated when needed. */
#define WMBUS_ENC_TEXTS 8
typedef struct {
    uint32_t id;
    uint16_t manuf;
    uint32_t tick;
    char text[WMBUS_TEXT_MAX];
} WmbusEncText;

typedef struct WmbusApp WmbusApp;
typedef struct WmbusWorker WmbusWorker;

struct DetailCanvas; /* fwd-decl: defined in ui/detail_canvas.h      */
struct AboutCanvas; /* fwd-decl: defined in ui/about_canvas.h       */
struct KeyStore; /* fwd-decl: defined in key_store.h             */

struct WmbusApp {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    Submenu* submenu;
    Popup* popup;
    DialogEx* clear_dialog; /* NULL unless Clear meters is asking */
    /* NULL until their scene is entered, freed once it is left for good:
     * wmbus_scan_view_open and friends. */
    ScanCanvas* scan_canvas;
    struct DetailCanvas* detail_canvas;
    void* meter_model; /* lent to one of the two */
    bool detail_has_model;
    /* The one of these that exists: wmbus_rare_view_open. */
    WmbusView rare_view;
    union {
        VariableItemList* var_list; /* Config: WmbusViewSettings */
        TextBox* text_box; /* Keys: WmbusViewDetail     */
        ByteInput* byte_input; /* key entry                 */
        struct AboutCanvas* about_canvas;
    };
    struct KeyStore* key_store;
    Storage* storage;
    NotificationApp* notifications;

    WmbusSettings settings;
    WmbusFavourites favourites; /* pinned meters; guarded by `lock` */
    MeterTable meters; /* guarded by `lock` */
    WmbusEncText* enc_texts[WMBUS_ENC_TEXTS]; /* guarded by `lock` */
    int selected; /* index into meters.rows[] */

    /* Decoded text of the telegram being handled, copied into its meter
     * row and the SD log. Worker thread only (wmbus_app_on_telegram). */
    char last_text[512];
    /* Compact-frame formats learned from full frames. Worker thread
     * only; zeroed with the app. */
    WmbusCompactCache compact;

    WmbusWorker* worker; /* NULL unless receiving */
    FuriMutex* lock;
    bool alerts_active; /* scan screens: telegrams beep / buzz */
    bool led_active; /* set while cyan blink is running */
    bool no_memory; /* the scene shows the no-memory popup */
    ScanPosition scan_position; /* of the Scan list while it has no model */
    bool on_meters_view; /* tick callback rebuilds list while true */
    bool on_detail_view; /* tick callback refreshes the detail page */
    uint16_t detail_manuf; /* meter shown on the detail page: looked up */
    uint32_t detail_id; /* by (M, ID), since eviction reuses slots   */
    uint32_t detail_shown_count; /* its telegram_count on the Data page */
    /* Finder open on the detail screen: the worker mutes the per-telegram
     * alert and beeps, pitched by RSSI, only for detail_manuf / detail_id. */
    volatile bool finder_active;
    uint32_t telegram_seq; /* goes up with what Scan shows; worker only */
    uint32_t last_shown_seq; /* what UI last drew */

    /* Count of every accepted telegram since launch or Clear meters, whether
     * the meter row was retained or evicted from the bounded meter
     * table. Useful as a "the radio is alive" indicator when the storage
     * cap (WMBUS_MAX_METERS) has been hit and meters.count plateaus. */
    uint32_t total_telegrams;

    /* The last save failed: tried again on exit. */
    bool settings_unsaved;
    bool favourites_unsaved;
};

/* What an open file takes: mostly the 512-byte sector buffer of FatFs. With
 * the block headers of the buffers beside it. Measured: up to 784 bytes held,
 * 1072 at the peak of a save, which the margin of wmbus_heap_has covers. */
#define WMBUS_OPEN_FILE_HEAP 800

/* settings.txt on the SD card (settings_file.c). A missing file or a bad
 * value keeps what *s already holds. save returns false, with the file as it
 * was, when the heap is too short; also when the SD card refused. */
void wmbus_settings_load(Storage* storage, WmbusSettings* s);
bool wmbus_settings_save(Storage* storage, const WmbusSettings* s);

/* favourites.csv on the SD card (favourites_file.c). A missing file
 * leaves *f as it is. save is false as for the settings. */
void wmbus_favourites_load(Storage* storage, WmbusFavourites* f);
bool wmbus_favourites_save(Storage* storage, const WmbusFavourites* f);

/* meters.csv on the SD card (meters_file.c): the meter table kept across
 * launches. load adds the rows read (marked `restored`) to the empty table,
 * fewer when the heap is short (meter_table_load); a missing file adds
 * none. save keeps the rows of the file that the table does not have
 * (meters_merge.h); false, with the old file whole, when the heap is too
 * short or the SD card refused. saved_only counts those rows for `table`;
 * false, with nothing counted, when the heap is too short to read the file.
 * clear removes the file. All but clear use the table without the lock: call them while
 * the worker is stopped, or saved_only with a table of your own. */
void wmbus_meters_load(WmbusApp* app);
bool wmbus_meters_save(WmbusApp* app);
bool wmbus_meters_saved_only(WmbusApp* app, const MeterTable* table, size_t* count);
bool wmbus_meters_clear(Storage* storage);

/* Write the meter table to WMBUS_APP_EXPORT_DIR/meters_<date>_<time>.csv
 * (file name into `name`). Takes app->lock per row. Returns the rows
 * written, or -1 if the SD card refused. Check the heap first, for the
 * wmbus_meters_export_heap bytes it takes meanwhile. */
int wmbus_meters_export(WmbusApp* app, char* name, size_t name_cap);
size_t wmbus_meters_export_heap(void);

/* Lifecycle */
WmbusApp* wmbus_app_alloc(void);
void wmbus_app_free(WmbusApp* app);

/* Called from worker context with a fully decoded link-layer frame. */
void wmbus_app_on_telegram(WmbusApp* app, const uint8_t* frame, size_t len, int8_t rssi);

/* Called from worker context when it changed to the other radio, so that Scan
 * shows it. */
void wmbus_app_on_radio_change(WmbusApp* app);

/* Whether `need` bytes can be allocated with some left for the rest of the
 * firmware. Ask before any large allocation: a malloc that fails reboots the
 * Flipper. make_room stops reception, which goes on after Scan is left, if
 * that is what it takes (about 4 KB); Scan starts it again. */
bool wmbus_heap_has(size_t need);
bool wmbus_heap_make_room(WmbusApp* app, size_t need);

/* The Scan and Detail screens exist from the opening of Scan until the main
 * menu is back. They share one block for what they show, and open hands it to
 * the screen: going from one to the other takes no heap, so it can't fail or
 * split the heap while qFlipper is connected. scan_view_open returns false,
 * creating nothing, when the heap is too short; detail_view_open needs Scan
 * open. Both keep what is there when the screen has the block already. Close
 * once another view is shown: removing the current one stops the dispatcher,
 * which closes the app. */
bool wmbus_scan_view_open(WmbusApp* app);
void wmbus_detail_view_open(WmbusApp* app);
void wmbus_meter_views_close(WmbusApp* app);

/* Config, Keys, About and the key entry: at most one of them is open, and
 * only that one exists. Check the heap for WMBUS_RARE_VIEW_HEAP (the largest,
 * Config, takes 384 bytes) and what the scene fills it with before open.
 * Close it once another view is shown, as above; without one, close does
 * nothing. */
#define WMBUS_RARE_VIEW_HEAP 384
void wmbus_rare_view_open(WmbusApp* app, WmbusView id);
void wmbus_rare_view_close(WmbusApp* app);

/* Heap that the worker and the Scan and Detail screens would still take. */
size_t wmbus_app_pending_heap(const WmbusApp* app);

/* What a scene shows instead of its screen when the heap is too short: a
 * popup that goes back to the previous scene. Such a scene calls event and
 * hide from its handlers; both do nothing while the popup is not up. */
void wmbus_no_memory_show(WmbusApp* app);
bool wmbus_no_memory_event(WmbusApp* app, SceneManagerEvent e);
void wmbus_no_memory_hide(WmbusApp* app);

/* Idempotent helpers: start/stop the SubGHz worker + the scan cues (cyan
 * LED and per-telegram alert, each as far as the settings allow).
 * Used by the Meters and Detail views so navigation between them does not
 * tear the radio down. start creates the worker and stop frees it; start
 * returns false, with nothing running, when the heap is too short. */
bool wmbus_scanning_start(WmbusApp* app);
void wmbus_scanning_stop(WmbusApp* app);

/* Cues-only control: pause/resume the scan LED and the per-telegram alert
 * without touching the radio worker. Used by views that are not
 * scan-related (Root) so the user gets a clear cue of "are we listening?"
 * without churning CC1101 state. */
void wmbus_scanning_indicator_off(WmbusApp* app);
void wmbus_scanning_indicator_on(WmbusApp* app);
