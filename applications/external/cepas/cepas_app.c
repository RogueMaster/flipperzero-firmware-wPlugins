/*
 * CEPAS Reader for Flipper Zero
 * Shows the balance and recent transactions of Singapore EZ-Link and
 * NETS FlashPay cards. Read-only: it never writes to the card.
 */

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include <toolbox/bit_buffer.h>
#include <toolbox/path.h>
#include <toolbox/saved_struct.h>

#include <nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/nfc_scanner.h>
#include <nfc/nfc_device.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_poller.h>
#include <nfc/protocols/iso14443_4b/iso14443_4b_poller.h>

#include "cepas_file.h"
#include "cepas_read.h"
#include "cepas_text.h"
#include "cepas_ui.h"
#include "cepas_reader_icons.h"

#define TAG "CEPAS"

#define RX_MAX      512
#define RESCANS_MAX 3
#define HIST_ROWS   2
#define HIST_ROW_H  32
#define NAME_TRIES  100

#define SETTINGS_PATH    CEPAS_FILE_DIR "/.settings"
#define SETTINGS_MAGIC   0xCE
#define SETTINGS_VERSION 1

#define SD_HINT "The SD card may be\nfull or\nwrite-protected."

static const char about_text[] = "\e#About\n"
                                 "CEPAS Reader\n"
                                 "Version " FAP_VERSION "\n"
                                 "Author: smolbun\n"
                                 "Reads CEPAS cards\n"
                                 "(Singapore): EZ-Link\n"
                                 "and NETS FlashPay.\n"
                                 "Read-only: it never\n"
                                 "writes to a card.\n"
                                 "Unofficial. Not\n"
                                 "affiliated with\n"
                                 "EZ-Link, NETS or LTA.\n"
                                 "Privacy: card data\n"
                                 "stays on this\n"
                                 "Flipper. Saved cards\n"
                                 "are files on its SD\n"
                                 "card. Nothing is\n"
                                 "sent anywhere.\n"
                                 "GPL-3.0 licence\n"
                                 "Source:\n"
                                 "github.com/\n"
                                 "smolbun/\n"
                                 "flipper-cepas\n"
                                 "Station codes from\n"
                                 "Metrodroid, names\n"
                                 "from LTA lists.";

/* Drawn by the app; the other screens are in cepas_ui.c. */
typedef enum {
    ScreenBlank,
    ScreenScan,
    ScreenReading,
    ScreenCard,
    ScreenHistory,
    ScreenDetail,
    ScreenSaved,
} Screen;

typedef enum {
    AppEventKey,
    AppEventDetected,
    AppEventReadDone,
} AppEventType;

typedef struct {
    AppEventType type;
    InputKey key;
    NfcProtocol protocol;
    NfcProtocol seen; /* first protocol detected, for the error message */
    bool settling; /* only the ISO 14443-3 layer answered so far */
} AppEvent;

typedef enum {
    ScanRunning,
    ScanCancelled,
    ScanFailed,
    ScanDone,
} ScanResult;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    NotificationApp* notifications;
    Storage* storage;
    DialogsApp* dialogs;
    CepasUi* ui;

    Nfc* nfc;
    NfcScanner* scanner;
    NfcPoller* poller;
    NfcProtocol protocol;
    bool detect_reported;
    uint8_t rescans;

    /* Shown on screen (guarded by mutex) */
    Screen screen;
    bool purse_read;
    size_t records_read;
    CepasCard card;
    bool expired;
    bool opened; /* from a saved card file */
    bool full_can; /* setting: show the full card number */
    char name[64]; /* of the file, without folder and extension */
    size_t hist_sel;
    size_t hist_top;

    FuriString* file; /* path of the saved card, empty if not saved */
    CepasFileInfo file_info;
    uint32_t menu_sel;
    char edit[CEPAS_NAME_SIZE];
    char text[CEPAS_RAW_TEXT_SIZE]; /* for the screens in cepas_ui.c */

    /* Worker-side buffers (used only inside the NFC callback) */
    void* instance;
    volatile bool stopping;
    CepasReadStatus read_status;
    uint16_t read_sw;
    CepasCard work_card;
    BitBuffer* tx;
    BitBuffer* rx;
} App;

/* ---------- APDU exchange (NFC worker thread) ---------- */

static CepasLinkStatus link_status(int err) {
    switch(err) {
    case Iso14443_4bErrorNone:
        return CepasLinkOk;
    case Iso14443_4bErrorNotPresent:
        return CepasLinkCardLost;
    case Iso14443_4bErrorProtocol:
    case Iso14443_4bErrorTimeout:
        return CepasLinkRetry;
    default:
        return CepasLinkFailed;
    }
}

static void show_progress(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->purse_read = true;
    app->records_read = app->work_card.raw_history_len / CEPAS_TXN_SIZE;
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
}

static CepasLinkStatus
    apdu(void* context, const uint8_t* cmd, size_t cmd_len, const uint8_t** resp, size_t* resp_len) {
    App* app = context;
    if(app->stopping) return CepasLinkFailed;
    if(app->work_card.raw_purse_len) show_progress(app);
    bit_buffer_reset(app->tx);
    bit_buffer_append_bytes(app->tx, cmd, cmd_len);
    bit_buffer_reset(app->rx);

    int err;
    if(app->protocol == NfcProtocolIso14443_4b) {
        err = iso14443_4b_poller_send_block(app->instance, app->tx, app->rx);
    } else {
        err = iso14443_4a_poller_send_block(app->instance, app->tx, app->rx);
    }
    if(err != 0) {
        FURI_LOG_D(TAG, "<< error %d", err);
        return link_status(err);
    }

    *resp = bit_buffer_get_data(app->rx);
    *resp_len = bit_buffer_get_size_bytes(app->rx);
    if(*resp_len >= 2) {
        const uint8_t* status = *resp + *resp_len - 2;
        FURI_LOG_D(
            TAG,
            "Command %02X: %u data bytes, SW %02X%02X",
            cmd[1],
            (unsigned)(*resp_len - 2),
            status[0],
            status[1]);
    }
    return CepasLinkOk;
}

static void read_card(App* app, void* instance) {
    CepasCard* card = &app->work_card;
    app->instance = instance;
    uint32_t start = furi_get_tick();
    app->read_status = cepas_read_card(apdu, app, card, &app->read_sw);
    card->read_ms = (furi_get_tick() - start) * 1000 / furi_kernel_get_tick_frequency();
    card->nfc_type = app->protocol == NfcProtocolIso14443_4b ? 'B' : 'A';
    FURI_LOG_I(
        TAG,
        "Read status %d, SW %04X, %u of %u records",
        app->read_status,
        app->read_sw,
        (unsigned)card->txn_count,
        card->purse.log_count);
}

static NfcCommand poller_callback(NfcGenericEvent event, void* context) {
    App* app = context;
    bool ready = false;

    if(event.protocol == NfcProtocolIso14443_4b) {
        const Iso14443_4bPollerEvent* e = event.event_data;
        ready = (e->type == Iso14443_4bPollerEventTypeReady);
    } else if(event.protocol == NfcProtocolIso14443_4a) {
        const Iso14443_4aPollerEvent* e = event.event_data;
        ready = (e->type == Iso14443_4aPollerEventTypeReady);
    }
    if(!ready) return NfcCommandContinue;

    read_card(app, event.instance);

    AppEvent out = {.type = AppEventReadDone};
    furi_message_queue_put(app->queue, &out, 0);
    return NfcCommandStop;
}

static void scanner_callback(NfcScannerEvent event, void* context) {
    App* app = context;
    if(event.type != NfcScannerEventTypeDetected || app->detect_reported) return;

    NfcProtocol chosen = NfcProtocolInvalid;
    bool settling = false;
    for(size_t i = 0; i < event.data.protocol_num; i++) {
        NfcProtocol p = event.data.protocols[i];
        if(p == NfcProtocolIso14443_4b || nfc_protocol_has_parent(p, NfcProtocolIso14443_4b)) {
            chosen = NfcProtocolIso14443_4b;
            break;
        }
        if(p == NfcProtocolIso14443_4a || nfc_protocol_has_parent(p, NfcProtocolIso14443_4a)) {
            chosen = NfcProtocolIso14443_4a;
        }
        if(p == NfcProtocolIso14443_3a || p == NfcProtocolIso14443_3b) settling = true;
    }
    if(chosen == NfcProtocolInvalid && event.data.protocol_num > 0) {
        /* Report what we saw so the error screen can name it. */
        AppEvent out = {
            .type = AppEventDetected,
            .protocol = NfcProtocolInvalid,
            .seen = event.data.protocols[0],
            .settling = settling};
        app->detect_reported = true;
        furi_message_queue_put(app->queue, &out, 0);
        return;
    }
    app->detect_reported = true;
    AppEvent out = {.type = AppEventDetected, .protocol = chosen};
    furi_message_queue_put(app->queue, &out, 0);
}

/* ---------- screens drawn by the app (main thread) ---------- */

static void set_screen(App* app, Screen screen) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->screen = screen;
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
}

/* Also takes over from the screens in cepas_ui.c and forgets old key presses. */
static void show_screen(App* app, Screen screen) {
    set_screen(app, screen);
    furi_message_queue_reset(app->queue);
    cepas_ui_hide(app->ui);
}

static InputKey wait_key(App* app) {
    AppEvent ev;
    do {
        furi_check(furi_message_queue_get(app->queue, &ev, FuriWaitForever) == FuriStatusOk);
    } while(ev.type != AppEventKey);
    return ev.key;
}

static bool is_saved(const App* app) {
    return !furi_string_empty(app->file);
}

static void set_file(App* app, FuriString* path) {
    FuriString* name = furi_string_alloc();
    furi_string_set(app->file, path);
    path_extract_filename(app->file, name, true);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    strlcpy(app->name, furi_string_get_cstr(name), sizeof(app->name));
    furi_mutex_release(app->mutex);
    furi_string_free(name);
}

static void set_card(App* app, bool opened) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->card = app->work_card;
    app->expired = cepas_is_expired(&app->card.purse, furi_hal_rtc_get_timestamp());
    app->opened = opened;
    app->hist_sel = 0;
    app->hist_top = 0;
    furi_mutex_release(app->mutex);
    app->menu_sel = 0;
}

/* ---------- scan control (main thread) ---------- */

static void start_scanner(App* app) {
    app->detect_reported = false;
    app->scanner = nfc_scanner_alloc(app->nfc);
    nfc_scanner_start(app->scanner, scanner_callback, app);
}

static void stop_scanner(App* app) {
    if(app->scanner) {
        nfc_scanner_stop(app->scanner);
        nfc_scanner_free(app->scanner);
        app->scanner = NULL;
    }
}

static void stop_poller(App* app) {
    if(app->poller) {
        app->stopping = true;
        nfc_poller_stop(app->poller);
        nfc_poller_free(app->poller);
        app->poller = NULL;
        app->stopping = false;
    }
}

static void format_read_error(App* app) {
    char* text = app->text;
    size_t size = sizeof(app->text);
    unsigned sw1 = app->read_sw >> 8, sw2 = app->read_sw & 0xFF;
    switch(app->read_status) {
    case CepasReadCardLost:
        snprintf(text, size, "\e#Card lost\nHold the card still\nuntil the read ends.");
        break;
    case CepasReadNotCepas:
        snprintf(
            text,
            size,
            "\e#Not a CEPAS card\nNo CEPAS purse on\nthis card.\nStatus: %02X %02X",
            sw1,
            sw2);
        break;
    case CepasReadRefused:
        snprintf(
            text,
            size,
            "\e#Read failed\nThe card refused\nthe command.\nRead Purse: %02X %02X",
            sw1,
            sw2);
        break;
    case CepasReadBadData:
        snprintf(text, size, "\e#Unreadable card\nThe card data is not\nvalid CEPAS.");
        break;
    default:
        snprintf(text, size, "\e#Read failed\nCard did not answer.\nHold it flat and\ntry again.");
        break;
    }
}

static ScanResult on_detected(App* app, const AppEvent* ev) {
    stop_scanner(app);
    if(ev->protocol == NfcProtocolInvalid) {
        if(ev->settling && app->rescans < RESCANS_MAX) {
            app->rescans++;
            start_scanner(app);
            return ScanRunning;
        }
        snprintf(
            app->text,
            sizeof(app->text),
            "\e#Unsupported card\nNot a CEPAS card.\nDetected:\n%s",
            nfc_device_get_protocol_name(ev->seen));
        return ScanFailed;
    }

    app->protocol = ev->protocol;
    set_screen(app, ScreenReading);
    notification_message(app->notifications, &sequence_blink_start_yellow);
    app->poller = nfc_poller_alloc(app->nfc, app->protocol);
    nfc_poller_start(app->poller, poller_callback, app);
    return ScanRunning;
}

static ScanResult on_read_done(App* app) {
    if(app->read_status != CepasReadOk) {
        format_read_error(app);
        return ScanFailed;
    }
    const NfcDeviceData* data = app->poller ? nfc_poller_get_data(app->poller) : NULL;
    if(data) {
        size_t uid_len = 0;
        const uint8_t* uid = NULL;
        if(app->protocol == NfcProtocolIso14443_4b) {
            uid = iso14443_4b_get_uid((const Iso14443_4bData*)data, &uid_len);
        } else {
            uid = iso14443_4a_get_uid((const Iso14443_4aData*)data, &uid_len);
        }
        if(uid && uid_len <= CEPAS_UID_MAX_LEN) {
            memcpy(app->work_card.uid, uid, uid_len);
            app->work_card.uid_len = uid_len;
        }
    }
    furi_string_reset(app->file);
    set_card(app, false);
    return ScanDone;
}

static ScanResult scan_card(App* app) {
    app->rescans = 0;
    app->purse_read = false;
    show_screen(app, ScreenScan);
    notification_message(app->notifications, &sequence_blink_start_cyan);
    start_scanner(app);

    ScanResult result = ScanRunning;
    while(result == ScanRunning) {
        AppEvent ev;
        furi_check(furi_message_queue_get(app->queue, &ev, FuriWaitForever) == FuriStatusOk);
        switch(ev.type) {
        case AppEventKey:
            if(ev.key == InputKeyBack) result = ScanCancelled;
            break;
        case AppEventDetected:
            result = on_detected(app, &ev);
            break;
        case AppEventReadDone:
            result = on_read_done(app);
            break;
        }
    }

    stop_scanner(app);
    stop_poller(app);
    notification_message(app->notifications, &sequence_blink_stop);
    if(result != ScanCancelled) {
        notification_message(
            app->notifications, result == ScanDone ? &sequence_success : &sequence_error);
    }
    return result;
}

/* ---------- card menu ---------- */

static void show_file_error(App* app, const char* title, const char* name, const char* hint) {
    bool sd_ok = storage_sd_status(app->storage) == FSE_OK;
    notification_message(app->notifications, &sequence_error);
    snprintf(
        app->text,
        sizeof(app->text),
        "\e#%s\n%s\n%s",
        title,
        name,
        sd_ok ? hint : "Check the SD card.");
    cepas_ui_text(app->ui, app->text, NULL);
}

typedef struct {
    Storage* storage;
    const char* dir;
    const char* current; /* name the file already has */
} NameCheck;

static bool name_validator(const char* text, FuriString* error, void* context) {
    const NameCheck* check = context;
    const char* problem = cepas_name_error(text);
    if(!problem && strcmp(text, check->current) != 0 &&
       cepas_file_exists(check->storage, check->dir, text)) {
        problem = "Name\ntaken!\nChoose\nanother";
    }
    if(problem) furi_string_set_str(error, problem);
    return !problem;
}

static void save_card(App* app) {
    for(unsigned n = 0; n < NAME_TRIES; n++) {
        cepas_default_name(&app->card, n, app->edit, sizeof(app->edit));
        if(!cepas_file_exists(app->storage, CEPAS_FILE_DIR, app->edit)) break;
    }
    NameCheck check = {.storage = app->storage, .dir = CEPAS_FILE_DIR, .current = ""};
    if(!cepas_ui_name(
           app->ui, "Name the card", app->edit, sizeof(app->edit), name_validator, &check))
        return;

    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    CepasFileInfo info = {.app_version = FAP_VERSION};
    snprintf(
        info.saved,
        sizeof(info.saved),
        "%04u-%02u-%02u %02u:%02u:%02u",
        now.year,
        now.month,
        now.day,
        now.hour,
        now.minute,
        now.second);

    FuriString* path = cepas_file_path(CEPAS_FILE_DIR, app->edit);
    if(cepas_file_prepare(app->storage) &&
       cepas_file_save(app->storage, furi_string_get_cstr(path), &app->card, &info)) {
        set_file(app, path);
        app->file_info = info;
        app->menu_sel = 0;
        notification_message(app->notifications, &sequence_success);
        cepas_ui_popup(app->ui, "Saved!", app->edit);
    } else {
        show_file_error(app, "Can't save", app->edit, SD_HINT);
    }
    furi_string_free(path);
}

static void rename_card(App* app) {
    strlcpy(app->edit, app->name, sizeof(app->edit));
    FuriString* dir = furi_string_alloc();
    path_extract_dirname(furi_string_get_cstr(app->file), dir);
    NameCheck check = {
        .storage = app->storage, .dir = furi_string_get_cstr(dir), .current = app->name};

    if(cepas_ui_name(
           app->ui, "Rename card", app->edit, sizeof(app->edit), name_validator, &check) &&
       strcmp(app->edit, app->name) != 0) {
        FuriString* path = cepas_file_path(check.dir, app->edit);
        if(storage_common_rename(
               app->storage, furi_string_get_cstr(app->file), furi_string_get_cstr(path)) ==
           FSE_OK) {
            set_file(app, path);
            notification_message(app->notifications, &sequence_success);
            cepas_ui_popup(app->ui, "Saved!", app->edit);
        } else {
            show_file_error(app, "Can't rename", app->name, "It may have been\nmoved or deleted.");
        }
        furi_string_free(path);
    }
    furi_string_free(dir);
}

static void delete_card(App* app) {
    snprintf(
        app->text,
        sizeof(app->text),
        "%.18s%s\nIt can't be undone.",
        app->name,
        strlen(app->name) > 18 ? "..." : "");
    if(cepas_ui_ask(app->ui, "Delete card?", app->text, "Cancel", "Delete") != DialogExResultRight)
        return;
    if(storage_common_remove(app->storage, furi_string_get_cstr(app->file)) != FSE_OK) {
        show_file_error(app, "Can't delete", app->name, "It may have been\nmoved or deleted.");
        return;
    }
    furi_string_reset(app->file);
    app->menu_sel = 0;
    *strchr(app->text, '\n') = '\0';
    cepas_ui_popup(app->ui, "Deleted", app->text);
}

static void show_info(App* app) {
    cepas_format_info(
        &app->card,
        app->expired,
        app->opened ? app->file_info.saved : "",
        app->text,
        sizeof(app->text));
    cepas_ui_text(app->ui, app->text, NULL);
}

static void show_raw(App* app) {
    cepas_format_raw(&app->card, app->text, sizeof(app->text));
    cepas_ui_hex(app->ui, app->text);
}

static void show_file_info(App* app) {
    const char* path = furi_string_get_cstr(app->file);
    size_t folder = strrchr(path, '/') - path;
    size_t parent = folder;
    while(parent > 0 && path[parent - 1] != '/')
        parent--;

    const CepasFileInfo* info = &app->file_info;
    int len = snprintf(
        app->text,
        sizeof(app->text),
        "\e#File info\nName:\n%s\nFolder:\n%.*s\n%.*s\nSaved: %.10s\n",
        app->name,
        (int)parent,
        path,
        (int)(folder - parent),
        &path[parent],
        info->saved);
    if(strlen(info->saved) > 11)
        len += snprintf(&app->text[len], sizeof(app->text) - len, "at %s\n", &info->saved[11]);
    if(info->app_version[0])
        len += snprintf(
            &app->text[len], sizeof(app->text) - len, "App version %s\n", info->app_version);
    snprintf(&app->text[len], sizeof(app->text) - len, "Format version %u", CEPAS_FILE_VERSION);
    cepas_ui_text(app->ui, app->text, NULL);
}

typedef struct {
    const char* label;
    void (*run)(App* app);
} MenuItem;

static const MenuItem unsaved_menu[] = {
    {"Save", save_card},
    {"Card Info", show_info},
    {"Raw Data", show_raw},
};

static const MenuItem saved_menu[] = {
    {"Card Info", show_info},
    {"Raw Data", show_raw},
    {"Rename", rename_card},
    {"Delete", delete_card},
    {"File Info", show_file_info},
};

/* Returns false if the opened card was deleted. */
static bool card_menu(App* app) {
    while(is_saved(app) || !app->opened) {
        const MenuItem* items = is_saved(app) ? saved_menu : unsaved_menu;
        size_t count = is_saved(app) ? COUNT_OF(saved_menu) : COUNT_OF(unsaved_menu);
        const char* labels[COUNT_OF(saved_menu)];
        for(size_t i = 0; i < count; i++)
            labels[i] = items[i].label;

        int32_t choice = cepas_ui_menu(app->ui, labels, count, app->menu_sel);
        if(choice < 0) return true;
        app->menu_sel = choice;
        items[choice].run(app);
    }
    return false;
}

/* ---------- card page and history ---------- */

/* Wraps around, and scrolls only when the selection would leave the screen. */
static void move_selection(App* app, bool down) {
    size_t count = app->card.txn_count;
    if(count < 2) return;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->hist_sel = (app->hist_sel + (down ? 1 : count - 1)) % count;
    if(app->hist_sel < app->hist_top) app->hist_top = app->hist_sel;
    if(app->hist_sel >= app->hist_top + HIST_ROWS) app->hist_top = app->hist_sel + 1 - HIST_ROWS;
    furi_mutex_release(app->mutex);
    view_port_update(app->view_port);
}

static void show_history(App* app) {
    set_screen(app, ScreenHistory);
    while(true) {
        InputKey key = wait_key(app);
        bool detail = app->screen == ScreenDetail;
        switch(key) {
        case InputKeyUp:
        case InputKeyDown:
            move_selection(app, key == InputKeyDown);
            break;
        case InputKeyLeft:
        case InputKeyBack:
            if(!detail) return;
            set_screen(app, ScreenHistory);
            break;
        default:
            if(!detail && app->card.txn_count) set_screen(app, ScreenDetail);
            break;
        }
    }
}

static bool may_leave(App* app, const char* header, const char* button) {
    return is_saved(app) ||
           cepas_ui_ask(app->ui, header, "All unsaved data\nwill be lost", button, "Stay") ==
               DialogExResultLeft;
}

/* Returns true to read again, false to leave. */
static bool show_card(App* app) {
    while(true) {
        show_screen(app, ScreenCard);
        if(!app->opened) {
            notification_message_block(app->notifications, &sequence_set_green_255);
        }
        InputKey key;
        do {
            key = wait_key(app);
        } while(key == InputKeyUp || (key == InputKeyOk && app->opened));
        if(!app->opened) {
            notification_message_block(app->notifications, &sequence_reset_green);
        }

        switch(key) {
        case InputKeyBack:
            if(may_leave(app, "Exit to menu?", "Exit")) return false;
            break;
        case InputKeyOk:
            if(may_leave(app, "Retry reading?", "Retry")) return true;
            break;
        case InputKeyLeft:
            if(!card_menu(app)) return false;
            break;
        default:
            show_history(app);
            break;
        }
    }
}

/* ---------- main menu ---------- */

static void read_cards(App* app) {
    bool again = true;
    while(again) {
        switch(scan_card(app)) {
        case ScanDone:
            again = show_card(app);
            break;
        case ScanFailed:
            again = cepas_ui_text(app->ui, app->text, "Retry");
            break;
        default:
            again = false;
            break;
        }
    }
}

static void open_cards(App* app) {
    FuriString* path = furi_string_alloc();
    FuriString* start = furi_string_alloc_set(CEPAS_FILE_DIR "/");
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, CEPAS_FILE_EXT, &I_cepas_10px);
    options.base_path = CEPAS_FILE_DIR;
    options.hide_dot_files = true;

    while(true) {
        show_screen(app, ScreenSaved);
        if(!cepas_file_prepare(app->storage)) {
            show_file_error(app, "Can't open", "Saved cards", SD_HINT);
            break;
        }
        if(!dialog_file_browser_show(app->dialogs, path, start, &options)) break;

        if(cepas_file_load(
               app->storage, furi_string_get_cstr(path), &app->work_card, &app->file_info)) {
            set_file(app, path);
            set_card(app, true);
            show_card(app);
            if(is_saved(app)) {
                furi_string_set(start, app->file);
            } else {
                furi_string_set_str(start, CEPAS_FILE_DIR "/");
            }
        } else {
            FuriString* name = furi_string_alloc();
            path_extract_filename(path, name, true);
            show_file_error(
                app,
                "Can't load file",
                furi_string_get_cstr(name),
                "The file is damaged\nor not a saved card.");
            furi_string_free(name);
        }
    }
    furi_string_free(start);
    furi_string_free(path);
}

static void show_settings(App* app) {
    static const char* const values[] = {"Last 4", "Full"};
    bool full =
        cepas_ui_setting(app->ui, "Card number", values, COUNT_OF(values), app->full_can) == 1;
    if(full == app->full_can) return;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->full_can = full;
    furi_mutex_release(app->mutex);
    if(!cepas_file_prepare(app->storage) ||
       !saved_struct_save(SETTINGS_PATH, &full, sizeof(full), SETTINGS_MAGIC, SETTINGS_VERSION))
        show_file_error(app, "Can't save", "Settings", SD_HINT);
}

static void show_about(App* app) {
    cepas_ui_text(app->ui, about_text, NULL);
}

static const MenuItem main_menu[] = {
    {"Read", read_cards},
    {"Saved", open_cards},
    {"Settings", show_settings},
    {"About", show_about},
};

/* ---------- drawing ---------- */

/* Draws text cut down with "..." so it fits in max_w pixels. */
static void draw_fit(Canvas* canvas, int32_t x, int32_t y, const char* text, uint16_t max_w) {
    char buf[64];
    size_t len = strlen(text);
    if(len > 60) len = 60;
    memcpy(buf, text, len);
    buf[len] = '\0';
    if(canvas_string_width(canvas, buf) > max_w) {
        while(len > 0) {
            len--;
            buf[len] = '.';
            buf[len + 1] = '.';
            buf[len + 2] = '.';
            buf[len + 3] = '\0';
            if(canvas_string_width(canvas, buf) <= max_w) break;
        }
    }
    canvas_draw_str(canvas, x, y, buf);
}

static void draw_centered(Canvas* canvas, int32_t y, const char* text) {
    canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignBottom, text);
}

static void draw_pair(
    Canvas* canvas,
    int32_t left_x,
    int32_t right_x,
    int32_t y,
    const char* left,
    const char* right) {
    draw_fit(canvas, left_x, y, left, right_x - left_x - canvas_string_width(canvas, right) - 4);
    canvas_draw_str_aligned(canvas, right_x, y, AlignRight, AlignBottom, right);
}

static void draw_scan(Canvas* canvas, const App* app) {
    char progress[32] = "Reading card...";
    if(app->purse_read && app->records_read) {
        snprintf(progress, sizeof(progress), "History: %u records", (unsigned)app->records_read);
    } else if(app->purse_read) {
        strlcpy(progress, "Reading history...", sizeof(progress));
    }
    bool reading = app->screen == ScreenReading;

    canvas_set_font(canvas, FontPrimary);
    draw_centered(canvas, 11, "CEPAS Reader");
    canvas_draw_icon(canvas, 6, 23, &I_read_24x19);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 38, 29, reading ? progress : "Hold the card");
    canvas_draw_str(canvas, 38, 39, reading ? "Keep it still" : "to the back of");
    if(reading) {
        bool type_b = app->protocol == NfcProtocolIso14443_4b;
        canvas_draw_str(canvas, 38, 49, type_b ? "ISO 14443-4B" : "ISO 14443-4A");
    } else {
        canvas_draw_str(canvas, 38, 49, "the Flipper");
    }
}

static void draw_card(Canvas* canvas, const App* app) {
    const CepasPurse* p = &app->card.purse;
    char buf[32];

    canvas_set_font(canvas, FontPrimary);
    draw_fit(canvas, 0, 10, app->opened ? app->name : cepas_issuer_name(app->card.issuer), 128);

    /* Balance, centred: small currency sign + big digits */
    char sign[4];
    cepas_format_amount(p->balance, false, buf, sizeof(buf));
    const char* digits = strchr(buf, '$') + 1;
    strlcpy(sign, buf, digits - buf + 1);
    int32_t sign_w = canvas_string_width(canvas, sign) + 2;
    canvas_set_font(canvas, FontBigNumbers);
    int32_t x = 64 - (sign_w + canvas_string_width(canvas, digits)) / 2;
    canvas_draw_str(canvas, x + sign_w, 33, digits);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, x, 33, sign);

    canvas_set_font(canvas, FontSecondary);
    if(app->full_can) {
        cepas_format_can(p->can, buf, sizeof(buf));
    } else {
        snprintf(buf, sizeof(buf), "**** **** **** %02X%02X", p->can[6], p->can[7]);
    }
    draw_centered(canvas, 44, buf);

    char date[16];
    cepas_format_date(cepas_days_to_wallclock(p->expiry_days), date, sizeof(date));
    const char* month_year = strchr(date, ' ') + 1;
    snprintf(buf, sizeof(buf), "%s %s", app->expired ? "Expired" : "Exp", month_year);
    draw_centered(canvas, 53, buf);

    if(app->card.history == CepasHistoryComplete) {
        strlcpy(buf, "History >", sizeof(buf));
    } else {
        snprintf(
            buf,
            sizeof(buf),
            "%u of %u >",
            (unsigned)app->card.txn_count,
            (unsigned)cepas_log_size(p));
    }
    draw_pair(canvas, 0, 128, 62, "< More", buf);
}

typedef struct {
    CepasTxnText text;
    char amount[16];
    char date[16];
    char time[8];
} TxnLines;

static void describe_txn(const CepasTxn* t, TxnLines* out) {
    uint32_t when = cepas_time_to_wallclock(t->time);
    cepas_txn_describe(t, &out->text);
    cepas_format_amount(t->amount, true, out->amount, sizeof(out->amount));
    cepas_format_date(when, out->date, sizeof(out->date));
    cepas_format_time(when, out->time, sizeof(out->time));
}

static void draw_history(Canvas* canvas, const App* app) {
    const CepasCard* card = &app->card;
    if(!card->txn_count) {
        canvas_set_font(canvas, FontPrimary);
        draw_centered(canvas, 30, "No transactions");
        canvas_set_font(canvas, FontSecondary);
        if(card->history != CepasHistoryComplete) draw_centered(canvas, 44, "(history not read)");
        return;
    }
    for(size_t row = 0; row < HIST_ROWS && app->hist_top + row < card->txn_count; row++) {
        size_t index = app->hist_top + row;
        int32_t y = row * HIST_ROW_H;
        TxnLines txn;
        describe_txn(&card->txns[index], &txn);

        if(index == app->hist_sel) {
            canvas_draw_rbox(canvas, 0, y, 124, HIST_ROW_H, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_set_font(canvas, FontPrimary);
        draw_pair(canvas, 3, 121, y + 10, txn.text.kind, txn.amount);
        canvas_set_font(canvas, FontSecondary);
        draw_fit(canvas, 3, y + 20, txn.text.detail, 118);
        draw_pair(canvas, 3, 121, y + 29, txn.date, txn.time);
        canvas_set_color(canvas, ColorBlack);
    }
    elements_scrollbar_pos(canvas, 128, 0, 64, app->hist_sel, card->txn_count);
}

static void draw_detail(Canvas* canvas, const App* app) {
    const CepasCard* card = &app->card;
    const CepasTxn* t = &card->txns[app->hist_sel];
    TxnLines txn;
    char buf[48], type[16];
    describe_txn(t, &txn);

    canvas_set_font(canvas, FontPrimary);
    draw_pair(canvas, 0, 128, 10, txn.text.kind, txn.amount);
    canvas_draw_line(canvas, 0, 12, 127, 12);

    canvas_set_font(canvas, FontSecondary);
    if(txn.text.from[0]) {
        snprintf(buf, sizeof(buf), "From: %s", txn.text.from);
        draw_fit(canvas, 0, 23, buf, 128);
        snprintf(buf, sizeof(buf), "To: %s", txn.text.to);
        draw_fit(canvas, 0, 33, buf, 128);
    } else if(t->user_data[0]) {
        bool decoded = strcmp(txn.text.detail, t->user_data) != 0;
        if(decoded) draw_fit(canvas, 0, 23, txn.text.detail, 128);
        snprintf(buf, sizeof(buf), "Info: %s", t->user_data);
        draw_fit(canvas, 0, decoded ? 33 : 23, buf, 128);
    }
    draw_pair(canvas, 0, 128, 45, txn.date, txn.time);

    snprintf(
        buf,
        sizeof(buf),
        "%u of %u%s",
        (unsigned)(app->hist_sel + 1),
        (unsigned)card->txn_count,
        card->history == CepasHistoryComplete ? "" : "+");
    snprintf(type, sizeof(type), "Type 0x%02X", t->type);
    draw_pair(canvas, 0, 128, 61, buf, type);
}

static void draw_callback(Canvas* canvas, void* context) {
    App* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);

    switch(app->screen) {
    case ScreenBlank:
        break;
    case ScreenScan:
    case ScreenReading:
        draw_scan(canvas, app);
        break;
    case ScreenCard:
        draw_card(canvas, app);
        break;
    case ScreenHistory:
        draw_history(canvas, app);
        break;
    case ScreenDetail:
        draw_detail(canvas, app);
        break;
    case ScreenSaved:
        canvas_set_font(canvas, FontPrimary);
        draw_centered(canvas, 14, "Saved cards");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignTop, "Loading...");
        break;
    }
    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* input, void* context) {
    App* app = context;
    bool held = (input->type == InputTypeRepeat &&
                 (input->key == InputKeyUp || input->key == InputKeyDown)) ||
                (input->type == InputTypeLong && input->key == InputKeyBack);
    if(input->type != InputTypeShort && !held) return;
    AppEvent ev = {.type = AppEventKey, .key = input->key};
    furi_message_queue_put(app->queue, &ev, 0);
}

int32_t cepas_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));

    app->queue = furi_message_queue_alloc(8, sizeof(AppEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->tx = bit_buffer_alloc(64);
    app->rx = bit_buffer_alloc(RX_MAX);
    app->file = furi_string_alloc();
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->nfc = nfc_alloc();
    saved_struct_load(
        SETTINGS_PATH, &app->full_can, sizeof(app->full_can), SETTINGS_MAGIC, SETTINGS_VERSION);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    app->ui = cepas_ui_alloc(app->gui);

    const char* labels[COUNT_OF(main_menu)];
    for(size_t i = 0; i < COUNT_OF(main_menu); i++)
        labels[i] = main_menu[i].label;
    int32_t choice = 0;
    while((choice = cepas_ui_menu(app->ui, labels, COUNT_OF(main_menu), choice)) >= 0)
        main_menu[choice].run(app);

    set_screen(app, ScreenBlank);
    cepas_ui_free(app->ui);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    nfc_free(app->nfc);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_DIALOGS);
    furi_string_free(app->file);
    bit_buffer_free(app->rx);
    bit_buffer_free(app->tx);
    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
