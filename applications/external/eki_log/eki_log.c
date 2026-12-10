/*
 * Eki Log - history of Japanese transit IC cards (Suica, ICOCA, Kitaca...)
 *
 * Reads the card (or a file saved by Metroflip / the NFC app), keeps every
 * history entry it has ever seen in a per-card file on the SD so the history
 * grows past the 20 entries the card itself keeps, and shows it with stats
 * and CSV export.
 *
 * The Suica parsing and drawing code comes from Metroflip
 * (https://github.com/luu176/Metroflip) and is GPL-3.0, so this app is too.
 */
#define TAG "EkiLog"

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/protocols/felica/felica.h>
#include <nfc/protocols/felica/felica_poller.h>
#include <notification/notification_messages.h>
#include <toolbox/path.h>

#include "eki_log_icons.h"
#include "suica/suica_parse.h"

#define EKI_VERSION "0.6"
#include "eki_ui.h"

#define EKI_CARDS_DIR     APP_DATA_PATH("cards")
#define EKI_CARD_EXT      ".ekl"
#define EKI_MAGIC         "EKL1"
#define EKI_NAME_LEN      24
#define EKI_MAX_CARDS     32
#define EKI_MAX_TAPS      200
#define EKI_CARD_HISTORY  20 // blocks of service 0x090F on the card
#define EKI_CARD_TAPS     3 // blocks of service 0x108F on the card
#define EKI_SYSTEM_JAPAN  0x0003
#define EKI_METROFLIP_DIR "/ext/apps_data/metroflip"
#define EKI_SETTINGS_PATH APP_DATA_PATH("settings.bin")

static const uint16_t EKI_LOW_LIMITS[4] = {0, 500, 1000, 2000};

/* Settings file */
typedef struct __attribute__((packed)) {
    char magic[4]; // "EKS1"
    uint8_t splash; // 1 = show the start screen
    uint8_t low_idx; // EKI_LOW_LIMITS index, 0 = off
    uint8_t feedback; // 1 = sound and vibration
    uint8_t lang; // 0 English, 1 Japanese menus
} EkiSettingsFile;

/* Japanese strings of the menus, in this order */
enum {
    EkiJaTitle,
    EkiJaMain, // 5 items
    EkiJaCard = EkiJaMain + 5, // 7 items
    EkiJaSetTitle = EkiJaCard + 7,
    EkiJaSetLabel, // 4 labels
    EkiJaSetValue = EkiJaSetLabel + 4, // 4 values
    EkiJaCount = EkiJaSetValue + 4,
};
static const char* const EKI_JA_STATIC[EkiJaSetValue] = {
    "駅ログ",
    "カードを読む",
    "マイカード",
    "ファイル読込",
    "設定",
    "情報",
    "履歴",
    "カレンダー",
    "統計",
    "コレクション",
    "CSV保存",
    "名前変更",
    "削除",
    "設定",
    "起動画面",
    "残高アラート",
    "音・振動",
    "言語"};

typedef enum {
    EkiViewMenu,
    EkiViewCards,
    EkiViewCardMenu,
    EkiViewScreen,
    EkiViewSettings,
    EkiViewText,
    EkiViewHistory,
} EkiView;

typedef enum {
    EkiEventTick = 100,
    EkiEventScanDone,
    EkiEventRenameDone,
    EkiEventOpenHistory,
} EkiEvent;

typedef enum {
    EkiMenuRead,
    EkiMenuCards,
    EkiMenuImport,
    EkiMenuSettings,
    EkiMenuAbout,
} EkiMenuItem;

typedef enum {
    EkiCardMenuHistory,
    EkiCardMenuCalendar,
    EkiCardMenuStats,
    EkiCardMenuCollection,
    EkiCardMenuExport,
    EkiCardMenuRename,
    EkiCardMenuDelete,
} EkiCardMenuItem;

/* Card file: header, then the gate taps, then the history oldest first. */
typedef struct __attribute__((packed)) {
    char magic[4];
    char name[EKI_NAME_LEN];
    uint16_t n_hist;
    uint16_t n_taps;
    uint8_t reserved[4];
} EkiHeader;

typedef struct {
    EkiHeader h;
    uint8_t* hist; // n_hist * 16, oldest first
    uint8_t* taps; // n_taps * 16
} EkiCard;

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    EkiMenu* menu;
    EkiCards* cards;
    EkiMenu* card_menu;
    View* screen;
    EkiSettings* settings;
    EkiSettingsFile cfg;
    EkiJaText* ja; // Japanese menu texts while the language is Japanese
    TextInput* text;
    View* history;
    FuriTimer* timer;
    Storage* storage;
    DialogsApp* dialogs;
    NotificationApp* notifications;

    Nfc* nfc;
    NfcPoller* poller;

    EkiView current;
    EkiView screen_back; // where Back goes from a result/message screen
    bool history_loaded;
    bool export_on_open;
    bool stats_on_open; // opened from "Stats": Back leaves the stats
    bool cal_on_open; // opened from "Calendar"
    bool coll_on_open; // opened from "Collection"
    bool last_store_ok; // last read/import was stored (offer "History")

    FuriString* card_path; // card currently open
    FuriString* card_paths[EKI_MAX_CARDS];
    uint8_t card_count;
    char text_buf[EKI_NAME_LEN];

    // Filled by the poller thread
    uint8_t scan_idm[8];
    uint8_t scan_hist[EKI_CARD_HISTORY * FELICA_DATA_BLOCK_SIZE];
    uint8_t scan_hist_n;
    uint8_t scan_taps[EKI_CARD_TAPS * FELICA_DATA_BLOCK_SIZE];
    uint8_t scan_taps_n;
} EkiApp;

static void eki_switch(EkiApp* app, EkiView view) {
    app->current = view;
    view_dispatcher_switch_to_view(app->vd, view);
}

/* Message screen with a title bar; Back goes to `back`. */
static void eki_message(EkiApp* app, const char* title, const char* text, EkiView back) {
    with_view_model(
        app->screen,
        EkiScreenModel * m,
        {
            m->mode = EkiScreenMessage;
            strlcpy(m->title, title, sizeof(m->title));
            strlcpy(m->text, text, sizeof(m->text));
        },
        true);
    app->screen_back = back;
    eki_switch(app, EkiViewScreen);
}

static void eki_screen_mode(EkiApp* app, EkiScreenMode mode) {
    with_view_model(
        app->screen,
        EkiScreenModel * m,
        {
            m->mode = mode;
            m->tick = 0;
        },
        true);
}

/* ---- Settings ----------------------------------------------------------- */

static void eki_cfg_load(EkiApp* app) {
    EkiSettingsFile c = {{'E', 'K', 'S', '1'}, 1, 1, 1, 0};
    File* f = storage_file_alloc(app->storage);
    EkiSettingsFile r;
    if(storage_file_open(f, EKI_SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(f, &r, sizeof(r)) == sizeof(r) && memcmp(r.magic, "EKS1", 4) == 0) {
        c = r;
        if(c.low_idx > 3) c.low_idx = 1;
        c.lang = c.lang ? 1 : 0;
    }
    storage_file_close(f);
    storage_file_free(f);
    app->cfg = c;
}

static void eki_cfg_save(EkiApp* app) {
    storage_simply_mkdir(app->storage, APP_DATA_PATH(""));
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, EKI_SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(f, &app->cfg, sizeof(app->cfg));
    storage_file_close(f);
    storage_file_free(f);
}

/* Fill the settings rows (and their Japanese texts). */
static void eki_settings_refresh(EkiApp* app) {
    bool ja = app->cfg.lang && app->ja;
    const char* jv[4];
    char limit_ja[16];
    if(ja) {
        jv[0] = app->cfg.splash ? "オン" : "オフ";
        if(app->cfg.low_idx) {
            char num[12];
            eki_fmt_num(num, sizeof(num), EKI_LOW_LIMITS[app->cfg.low_idx]);
            snprintf(limit_ja, sizeof(limit_ja), "%s円", num);
            jv[1] = limit_ja;
        } else {
            jv[1] = "オフ";
        }
        jv[2] = app->cfg.feedback ? "オン" : "オフ";
        jv[3] = "日本語";
        eki_ja_render(app->storage, jv, &app->ja[EkiJaSetValue], 4);
    }
    with_view_model(
        app->settings->view,
        EkiSettingsModel * m,
        {
            m->label[0] = "Start screen";
            m->label[1] = "Low balance";
            m->label[2] = "Sound & vibration";
            m->label[3] = "Language";
            strlcpy(m->value[0], app->cfg.splash ? "On" : "Off", 16);
            if(app->cfg.low_idx) {
                char num[12];
                eki_fmt_num(num, sizeof(num), EKI_LOW_LIMITS[app->cfg.low_idx]);
                snprintf(m->value[1], 16, "%s yen", num);
            } else {
                strlcpy(m->value[1], "Off", 16);
            }
            strlcpy(m->value[2], app->cfg.feedback ? "On" : "Off", 16);
            strlcpy(m->value[3], "English", 16);
            for(uint8_t i = 0; i < 4; i++) {
                m->ja_label[i] = ja ? &app->ja[EkiJaSetLabel + i] : NULL;
                m->ja_value[i] = ja ? &app->ja[EkiJaSetValue + i] : NULL;
            }
            m->ja_title = ja ? &app->ja[EkiJaSetTitle] : NULL;
        },
        true);
}

/* Switch the menus between English and Japanese. */
static void eki_apply_lang(EkiApp* app) {
    if(app->cfg.lang) {
        if(!app->ja) app->ja = malloc(sizeof(EkiJaText) * EkiJaCount);
        eki_ja_render(app->storage, EKI_JA_STATIC, app->ja, EkiJaSetValue);
    } else if(app->ja) {
        free(app->ja);
        app->ja = NULL;
    }
    EkiJaText* ja = app->ja;
    with_view_model(
        app->menu->view,
        EkiMenuModel * m,
        {
            m->ja_title = ja ? &ja[EkiJaTitle] : NULL;
            for(uint8_t i = 0; i < 5; i++)
                m->ja[i] = ja ? &ja[EkiJaMain + i] : NULL;
        },
        true);
    with_view_model(
        app->card_menu->view,
        EkiMenuModel * m,
        {
            for(uint8_t i = 0; i < 7; i++)
                m->ja[i] = ja ? &ja[EkiJaCard + i] : NULL;
        },
        true);
    eki_settings_refresh(app);
}

static void eki_settings_cb(void* ctx, uint8_t row, int8_t dir) {
    EkiApp* app = ctx;
    switch(row) {
    case 0:
        app->cfg.splash = !app->cfg.splash;
        break;
    case 1:
        app->cfg.low_idx = (app->cfg.low_idx + 4 + dir) % 4;
        break;
    case 2:
        app->cfg.feedback = !app->cfg.feedback;
        break;
    case 3:
        app->cfg.lang = !app->cfg.lang;
        break;
    }
    eki_cfg_save(app);
    if(row == 3)
        eki_apply_lang(app);
    else
        eki_settings_refresh(app);
}

/* ---- Card store --------------------------------------------------------- */

static bool eki_block_used(const uint8_t* b) {
    for(size_t i = 0; i < FELICA_DATA_BLOCK_SIZE; i++)
        if(b[i]) return true;
    return false;
}

/* Sort key: date (bytes 4-5) then the card's sequence number (13-14). */
static uint32_t eki_block_key(const uint8_t* b) {
    return ((uint32_t)((b[4] << 8) | b[5]) << 16) | (uint32_t)((b[13] << 8) | b[14]);
}

static void eki_card_free(EkiCard* c) {
    free(c->hist);
    free(c->taps);
    c->hist = NULL;
    c->taps = NULL;
}

static bool eki_card_load(EkiApp* app, const char* path, EkiCard* c) {
    memset(c, 0, sizeof(EkiCard));
    File* f = storage_file_alloc(app->storage);
    bool ok = false;
    do {
        if(!storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) break;
        if(storage_file_read(f, &c->h, sizeof(EkiHeader)) != sizeof(EkiHeader)) break;
        if(memcmp(c->h.magic, EKI_MAGIC, 4) != 0) break;
        c->h.name[EKI_NAME_LEN - 1] = '\0';
        size_t taps_sz = (size_t)c->h.n_taps * FELICA_DATA_BLOCK_SIZE;
        size_t hist_sz = (size_t)c->h.n_hist * FELICA_DATA_BLOCK_SIZE;
        c->taps = malloc(taps_sz ? taps_sz : 1);
        c->hist = malloc(hist_sz ? hist_sz : 1);
        if(storage_file_read(f, c->taps, taps_sz) != taps_sz) break;
        if(storage_file_read(f, c->hist, hist_sz) != hist_sz) break;
        ok = true;
    } while(false);
    storage_file_close(f);
    storage_file_free(f);
    if(!ok) eki_card_free(c);
    return ok;
}

static bool eki_card_save(EkiApp* app, const char* path, const EkiCard* c) {
    storage_simply_mkdir(app->storage, APP_DATA_PATH(""));
    storage_simply_mkdir(app->storage, EKI_CARDS_DIR);
    File* f = storage_file_alloc(app->storage);
    bool ok = false;
    if(storage_file_open(f, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        size_t taps_sz = (size_t)c->h.n_taps * FELICA_DATA_BLOCK_SIZE;
        size_t hist_sz = (size_t)c->h.n_hist * FELICA_DATA_BLOCK_SIZE;
        ok = storage_file_write(f, &c->h, sizeof(EkiHeader)) == sizeof(EkiHeader) &&
             storage_file_write(f, c->taps, taps_sz) == taps_sz &&
             storage_file_write(f, c->hist, hist_sz) == hist_sz;
    }
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

static bool eki_contains(const uint8_t* arr, uint16_t n, const uint8_t* b) {
    for(uint16_t i = 0; i < n; i++)
        if(memcmp(arr + i * FELICA_DATA_BLOCK_SIZE, b, FELICA_DATA_BLOCK_SIZE) == 0) return true;
    return false;
}

/* Append blocks (given newest first, as on the card) that the card file does
   not have yet, then keep the history sorted by date/sequence. */
static uint16_t eki_merge_hist(EkiCard* c, const uint8_t* blocks, uint8_t n) {
    uint16_t added = 0;
    c->hist = realloc(c->hist, ((size_t)c->h.n_hist + n) * FELICA_DATA_BLOCK_SIZE + 1);
    for(int i = n - 1; i >= 0; i--) {
        const uint8_t* b = blocks + i * FELICA_DATA_BLOCK_SIZE;
        if(!eki_block_used(b) || eki_contains(c->hist, c->h.n_hist, b)) continue;
        memcpy(c->hist + c->h.n_hist * FELICA_DATA_BLOCK_SIZE, b, FELICA_DATA_BLOCK_SIZE);
        c->h.n_hist++;
        added++;
    }
    // insertion sort (already almost sorted)
    uint8_t tmp[FELICA_DATA_BLOCK_SIZE];
    for(uint16_t i = 1; i < c->h.n_hist; i++) {
        memcpy(tmp, c->hist + i * FELICA_DATA_BLOCK_SIZE, FELICA_DATA_BLOCK_SIZE);
        uint32_t k = eki_block_key(tmp);
        int j = i - 1;
        while(j >= 0 && eki_block_key(c->hist + j * FELICA_DATA_BLOCK_SIZE) > k) {
            memcpy(
                c->hist + (j + 1) * FELICA_DATA_BLOCK_SIZE,
                c->hist + j * FELICA_DATA_BLOCK_SIZE,
                FELICA_DATA_BLOCK_SIZE);
            j--;
        }
        memcpy(c->hist + (j + 1) * FELICA_DATA_BLOCK_SIZE, tmp, FELICA_DATA_BLOCK_SIZE);
    }
    return added;
}

static void eki_merge_taps(EkiCard* c, const uint8_t* blocks, uint8_t n) {
    c->taps = realloc(c->taps, ((size_t)c->h.n_taps + n) * FELICA_DATA_BLOCK_SIZE + 1);
    for(int i = n - 1; i >= 0; i--) {
        const uint8_t* b = blocks + i * FELICA_DATA_BLOCK_SIZE;
        if(!eki_block_used(b) || eki_contains(c->taps, c->h.n_taps, b)) continue;
        if(c->h.n_taps >= EKI_MAX_TAPS) {
            memmove(
                c->taps,
                c->taps + FELICA_DATA_BLOCK_SIZE,
                (EKI_MAX_TAPS - 1) * FELICA_DATA_BLOCK_SIZE);
            c->h.n_taps--;
        }
        memcpy(c->taps + c->h.n_taps * FELICA_DATA_BLOCK_SIZE, b, FELICA_DATA_BLOCK_SIZE);
        c->h.n_taps++;
    }
}

/* List card files into app->card_paths (sorted by directory order). */
static void eki_list_cards(EkiApp* app) {
    for(uint8_t i = 0; i < app->card_count; i++)
        furi_string_free(app->card_paths[i]);
    app->card_count = 0;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, EKI_CARDS_DIR)) {
        FileInfo info;
        char name[64];
        while(app->card_count < EKI_MAX_CARDS &&
              storage_dir_read(dir, &info, name, sizeof(name))) {
            if(file_info_is_dir(&info)) continue;
            size_t len = strlen(name);
            if(len < 5 || strcmp(name + len - 4, EKI_CARD_EXT) != 0) continue;
            app->card_paths[app->card_count++] =
                furi_string_alloc_printf("%s/%s", EKI_CARDS_DIR, name);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
}

/* Which card file do these blocks belong to? The id file if it exists,
   otherwise any card that already holds one of the blocks (so a saved file
   and a live read of the same card end up together), otherwise a new file. */
static void eki_pick_card(
    EkiApp* app,
    const char* id,
    const uint8_t* blocks,
    uint8_t n,
    FuriString* out_path,
    bool* is_new) {
    furi_string_printf(out_path, "%s/%s%s", EKI_CARDS_DIR, id, EKI_CARD_EXT);
    *is_new = false;
    if(storage_file_exists(app->storage, furi_string_get_cstr(out_path))) return;
    eki_list_cards(app);
    for(uint8_t i = 0; i < app->card_count; i++) {
        EkiCard c;
        if(!eki_card_load(app, furi_string_get_cstr(app->card_paths[i]), &c)) continue;
        bool match = false;
        for(uint8_t k = 0; k < n && !match; k++) {
            const uint8_t* b = blocks + k * FELICA_DATA_BLOCK_SIZE;
            match = eki_block_used(b) && eki_contains(c.hist, c.h.n_hist, b);
        }
        eki_card_free(&c);
        if(match) {
            furi_string_set(out_path, app->card_paths[i]);
            return;
        }
    }
    *is_new = true;
}

/* Store a read (live or from a file) and show the result screen. */
static void eki_store_read(
    EkiApp* app,
    const char* id,
    const char* default_name,
    const uint8_t* hist,
    uint8_t hist_n,
    const uint8_t* taps,
    uint8_t taps_n) {
    app->last_store_ok = true;
    bool is_new = false;
    eki_pick_card(app, id, hist, hist_n, app->card_path, &is_new);

    EkiCard c;
    if(is_new || !eki_card_load(app, furi_string_get_cstr(app->card_path), &c)) {
        memset(&c, 0, sizeof(c));
        memcpy(c.h.magic, EKI_MAGIC, 4);
        strlcpy(c.h.name, default_name, EKI_NAME_LEN);
        is_new = true;
    }
    uint16_t added = eki_merge_hist(&c, hist, hist_n);
    eki_merge_taps(&c, taps, taps_n);
    bool saved = eki_card_save(app, furi_string_get_cstr(app->card_path), &c);
    app->last_store_ok = saved;

    uint16_t balance = 0;
    if(c.h.n_hist) {
        const uint8_t* last = c.hist + (c.h.n_hist - 1) * FELICA_DATA_BLOCK_SIZE;
        balance = last[10] | (last[11] << 8);
    }
    with_view_model(
        app->screen,
        EkiScreenModel * m,
        {
            m->mode = EkiScreenResult;
            strlcpy(m->name, c.h.name, sizeof(m->name));
            m->is_new = is_new;
            m->saved = saved;
            m->added = added;
            m->total = c.h.n_hist;
            m->balance = balance;
            m->low = c.h.n_hist && app->cfg.low_idx && balance < EKI_LOW_LIMITS[app->cfg.low_idx];
        },
        true);
    if(c.h.n_hist && app->cfg.low_idx && balance < EKI_LOW_LIMITS[app->cfg.low_idx] &&
       app->cfg.feedback)
        notification_message(app->notifications, &sequence_double_vibro);
    eki_card_free(&c);
    app->screen_back = EkiViewMenu;
    eki_switch(app, EkiViewScreen);
}

/* ---- History view ------------------------------------------------------- */

static void eki_history_unload(EkiApp* app) {
    if(!app->history_loaded) return;
    SuicaHistoryViewModel* m = view_get_model(app->history);
    free(m->travel_history);
    m->travel_history = NULL;
    free(m->taps);
    m->taps = NULL;
    m->taps_n = 0;
    free(m->ja_index);
    m->ja_index = NULL;
    m->ja_count = 0;
    furi_string_free(m->history.entry_station.name);
    furi_string_free(m->history.entry_station.jr_header);
    furi_string_free(m->history.exit_station.name);
    furi_string_free(m->history.exit_station.jr_header);
    m->history.entry_station.name = NULL;
    m->history.entry_station.jr_header = NULL;
    m->history.exit_station.name = NULL;
    m->history.exit_station.jr_header = NULL;
    m->size = 0;
    view_commit_model(app->history, false);
    app->history_loaded = false;
}

static void eki_csv_prefix(const char* name, char* out, size_t len) {
    size_t n = 0;
    for(size_t i = 0; name[i] && n + 1 < len; i++) {
        char ch = name[i];
        bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                  (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
        out[n++] = ok ? ch : '_';
    }
    if(n == 0)
        strlcpy(out, "card", len);
    else
        out[n] = '\0';
}

static bool eki_history_open(EkiApp* app) {
    eki_history_unload(app);
    EkiCard c;
    if(!eki_card_load(app, furi_string_get_cstr(app->card_path), &c)) return false;
    if(c.h.n_hist == 0) {
        eki_card_free(&c);
        return false;
    }
    SuicaHistoryViewModel* m = view_get_model(app->history);
    memset(m, 0, sizeof(SuicaHistoryViewModel));
    // the drawing code wants newest first
    m->travel_history = malloc((size_t)c.h.n_hist * FELICA_DATA_BLOCK_SIZE);
    for(uint16_t i = 0; i < c.h.n_hist; i++) {
        memcpy(
            m->travel_history + i * FELICA_DATA_BLOCK_SIZE,
            c.hist + (c.h.n_hist - 1 - i) * FELICA_DATA_BLOCK_SIZE,
            FELICA_DATA_BLOCK_SIZE);
    }
    m->size = c.h.n_hist;
    m->capacity = c.h.n_hist;
    // Japanese glyph index (code points), read once per history view
    File* jf = storage_file_alloc(app->storage);
    if(storage_file_open(jf, SUICA_JA_FONT_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint8_t hdr[6];
        if(storage_file_read(jf, hdr, 6) == 6 && memcmp(hdr, "JP12", 4) == 0) {
            uint16_t n = hdr[4] | (hdr[5] << 8);
            m->ja_index = malloc(n * sizeof(uint16_t));
            if(storage_file_read(jf, m->ja_index, n * 2) == n * 2u) {
                m->ja_count = n;
            } else {
                free(m->ja_index);
                m->ja_index = NULL;
            }
        }
    }
    storage_file_close(jf);
    storage_file_free(jf);
    // gate taps: the model takes them over for the train times
    m->taps = c.taps;
    m->taps_n = c.h.n_taps;
    c.taps = NULL;
    m->entry = 1;
    m->history.entry_station.name = furi_string_alloc_set("Unknown");
    m->history.entry_station.jr_header = furi_string_alloc_set("0");
    m->history.exit_station.name = furi_string_alloc_set("Unknown");
    m->history.exit_station.jr_header = furi_string_alloc_set("0");
    m->history.entry_line = RailwaysList[SUICA_RAILWAY_NUM];
    m->history.exit_line = RailwaysList[SUICA_RAILWAY_NUM];
    suica_parse(m);
    suica_show_toast(m, "OK: stats  Hold OK: CSV", 9);
    if(app->stats_on_open) {
        suica_compute_stats(m);
        m->stats_page = 0;
        m->stats_mode = true;
        m->toast_ticks = 0;
    } else if(app->cal_on_open) {
        // start on the day of the newest entry
        const uint8_t* b = m->travel_history;
        m->cal_y = (b[4] & 0xFE) >> 1;
        m->cal_m = ((b[4] & 0x01) << 3) | ((b[5] & 0xE0) >> 5);
        m->cal_d = b[5] & 0x1F;
        if(m->cal_m < 1 || m->cal_m > 12) m->cal_m = 1;
        if(m->cal_d < 1) m->cal_d = 1;
        m->calendar_mode = true;
        m->toast_ticks = 0;
    } else if(app->coll_on_open) {
        suica_compute_stats(m);
        m->coll_page = 0;
        m->collection_mode = true;
        m->toast_ticks = 0;
    }
    app->history_loaded = true;

    if(app->export_on_open) {
        app->export_on_open = false;
        char prefix[EKI_NAME_LEN];
        eki_csv_prefix(c.h.name, prefix, sizeof(prefix));
        FuriString* fname = furi_string_alloc();
        if(suica_export_csv(m, fname, prefix))
            suica_show_toast(m, "CSV saved to SD", 10);
        else
            suica_show_toast(m, "CSV export failed", 10);
        furi_string_free(fname);
    }
    view_commit_model(app->history, true);
    eki_card_free(&c);
    eki_switch(app, EkiViewHistory);
    return true;
}

/* History filter: does 1-based entry e pass it? */
static bool eki_filter_ok(const SuicaHistoryViewModel* m, size_t e) {
    return m->filter == 0 || suica_entry_group(m, e) == m->filter;
}

/* Next entry from `from` in direction dir (+1 older, -1 newer) that passes
   the filter; 0 if there is none. */
static size_t eki_filter_next(const SuicaHistoryViewModel* m, size_t from, int dir) {
    for(int64_t e = (int64_t)from + dir; e >= 1 && e <= (int64_t)m->size; e += dir)
        if(eki_filter_ok(m, (size_t)e)) return (size_t)e;
    return 0;
}

/* Hold Down in the history: all -> trains -> shops -> top-ups -> all,
   skipping groups the card has no entries for. */
static void eki_filter_cycle(SuicaHistoryViewModel* m) {
    static const char* const names[4] = {
        "Showing: all", "Showing: trains", "Showing: shops/bus", "Showing: top-ups"};
    for(uint8_t step = 0; step < 4; step++) {
        m->filter = (m->filter + 1) % 4;
        if(m->filter == 0) break;
        if(eki_filter_ok(m, m->entry) || eki_filter_next(m, m->entry, 1) ||
           eki_filter_next(m, m->entry, -1))
            break;
    }
    if(!eki_filter_ok(m, m->entry)) {
        size_t e = eki_filter_next(m, m->entry, 1);
        if(!e) e = eki_filter_next(m, m->entry, -1);
        if(e) m->entry = e;
    }
    m->page = 0;
    suica_parse(m);
    suica_show_toast(m, names[m->filter], 6);
}

/* Move the calendar selection by `delta` days, across months. */
static void eki_cal_shift(SuicaHistoryViewModel* m, int delta) {
    int d = m->cal_d + delta;
    while(d < 1) {
        if(m->cal_m == 1) {
            if(m->cal_y == 0) return;
            m->cal_m = 12;
            m->cal_y--;
        } else {
            m->cal_m--;
        }
        d += suica_days_in_month(m->cal_y, m->cal_m);
    }
    while(d > suica_days_in_month(m->cal_y, m->cal_m)) {
        d -= suica_days_in_month(m->cal_y, m->cal_m);
        if(m->cal_m == 12) {
            m->cal_m = 1;
            m->cal_y++;
        } else {
            m->cal_m++;
        }
    }
    m->cal_d = d;
}

static bool eki_calendar_input(InputEvent* event, SuicaHistoryViewModel* m) {
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    switch(event->key) {
    case InputKeyLeft:
        eki_cal_shift(m, -1);
        return true;
    case InputKeyRight:
        eki_cal_shift(m, 1);
        return true;
    case InputKeyUp:
        eki_cal_shift(m, -7);
        return true;
    case InputKeyDown:
        eki_cal_shift(m, 7);
        return true;
    case InputKeyOk:
        if(event->type != InputTypeShort) return true;
        // open the newest entry of that day
        for(size_t e = 1; e <= m->size; e++) {
            uint8_t y, mo, d;
            suica_raw_date(&m->travel_history[(e - 1) * FELICA_DATA_BLOCK_SIZE], &y, &mo, &d);
            if(y == m->cal_y && mo == m->cal_m && d == m->cal_d) {
                m->entry = e;
                m->page = 0;
                m->calendar_mode = false;
                m->cal_return = true;
                suica_parse(m);
                suica_show_toast(m, "Back: calendar", 6);
                break;
            }
        }
        return true;
    default:
        return false;
    }
}

static bool eki_history_input(InputEvent* event, void* context) {
    EkiApp* app = context;
    bool consumed = false;
    SuicaHistoryViewModel* m = view_get_model(app->history);

    if(m->calendar_mode) {
        consumed = eki_calendar_input(event, m);
    } else if(m->collection_mode) {
        if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
            if(event->key == InputKeyUp && m->coll_page > 0) m->coll_page--;
            if(event->key == InputKeyDown && m->coll_page < 3) m->coll_page++;
        }
        consumed = event->key == InputKeyUp || event->key == InputKeyDown ||
                   event->key == InputKeyOk;
    } else if(
        event->key == InputKeyBack && event->type == InputTypeShort && m->cal_return &&
        !m->stats_mode) {
        m->calendar_mode = true;
        m->toast_ticks = 0;
        consumed = true;
    } else if(event->key == InputKeyOk && event->type == InputTypeLong) {
        EkiCard c;
        char prefix[EKI_NAME_LEN] = "card";
        if(eki_card_load(app, furi_string_get_cstr(app->card_path), &c)) {
            eki_csv_prefix(c.h.name, prefix, sizeof(prefix));
            eki_card_free(&c);
        }
        FuriString* fname = furi_string_alloc();
        if(suica_export_csv(m, fname, prefix))
            suica_show_toast(m, "CSV saved to SD", 8);
        else
            suica_show_toast(m, "CSV export failed", 8);
        furi_string_free(fname);
        consumed = true;
    } else if(m->stats_mode && app->stats_on_open && event->key == InputKeyBack) {
        consumed = false; // opened from "Stats": Back returns to the card menu
    } else if(m->stats_mode) {
        if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
            if(event->key == InputKeyUp && m->stats_page > 0) m->stats_page--;
            if(event->key == InputKeyDown && m->stats_page < SUICA_STATS_PAGE_NUM - 1)
                m->stats_page++;
            if((event->key == InputKeyOk || event->key == InputKeyBack) &&
               event->type == InputTypeShort)
                m->stats_mode = false;
        }
        consumed = event->key == InputKeyBack || event->key == InputKeyOk ||
                   event->key == InputKeyUp || event->key == InputKeyDown;
    } else if(event->key == InputKeyDown && event->type == InputTypeLong) {
        eki_filter_cycle(m);
        consumed = true;
    } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
        suica_compute_stats(m);
        m->stats_page = 0;
        m->stats_mode = true;
        m->toast_ticks = 0;
        consumed = true;
    } else if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        switch(event->key) {
        case InputKeyLeft: {
            size_t e = eki_filter_next(m, m->entry, -1);
            if(e) m->entry = e;
            suica_parse(m);
            consumed = true;
            break;
        }
        case InputKeyRight: {
            size_t e = eki_filter_next(m, m->entry, 1);
            if(e) m->entry = e;
            suica_parse(m);
            consumed = true;
            break;
        }
        case InputKeyUp:
            if(m->page > 0) m->page--;
            // the Japanese page (1) only exists for rides
            if(m->page == 1 && m->history.history_type != SuicaHistoryTrain) m->page = 0;
            consumed = true;
            break;
        case InputKeyDown:
            consumed = true;
            if(event->type != InputTypeShort) break; // holding Down changes the filter
            if(m->page < HISTORY_VIEW_PAGE_NUM - 1) m->page++;
            if(m->page == 1 && m->history.history_type != SuicaHistoryTrain) m->page = 2;
            consumed = true;
            break;
        default:
            break;
        }
    }
    view_commit_model(app->history, consumed);
    return consumed;
}

static void eki_timer_cb(void* context) {
    EkiApp* app = context;
    view_dispatcher_send_custom_event(app->vd, EkiEventTick);
}

static void eki_history_enter(void* context) {
    EkiApp* app = context;
    furi_timer_start(app->timer, furi_ms_to_ticks(ARROW_ANIMATION_FRAME_MS));
}

static void eki_history_exit(void* context) {
    EkiApp* app = context;
    furi_timer_stop(app->timer);
}

/* ---- Reading a card ----------------------------------------------------- */

static NfcCommand eki_poller_cb(NfcGenericEvent event, void* context) {
    EkiApp* app = context;
    const FelicaPollerEvent* fe = event.event_data;
    if(fe->type != FelicaPollerEventTypeRequestAuthContext) return NfcCommandContinue;

    fe->data->auth_context->skip_auth = true;
    FelicaPoller* poller = (FelicaPoller*)event.instance;
    const FelicaData* data = nfc_poller_get_data(app->poller);
    memcpy(app->scan_idm, data->idm.data, sizeof(app->scan_idm));

    // History: 20 blocks of service 0x090F, newest first. Read 4 at a time.
    app->scan_hist_n = 0;
    for(uint8_t start = 0; start < EKI_CARD_HISTORY; start += 4) {
        uint8_t nums[4];
        for(uint8_t i = 0; i < 4; i++)
            nums[i] = start + i;
        FelicaPollerReadCommandResponse* resp = NULL;
        FelicaError err =
            felica_poller_read_blocks(poller, 4, nums, SERVICE_CODE_HISTORY_IN_LE, &resp);
        if(err != FelicaErrorNone || !resp || resp->SF1 != 0) break;
        for(uint8_t i = 0; i < resp->block_count && app->scan_hist_n < EKI_CARD_HISTORY; i++) {
            memcpy(
                app->scan_hist + app->scan_hist_n * FELICA_DATA_BLOCK_SIZE,
                resp->data + i * FELICA_DATA_BLOCK_SIZE,
                FELICA_DATA_BLOCK_SIZE);
            app->scan_hist_n++;
        }
    }
    // Gate taps: 3 blocks of service 0x108F (kept for the train times)
    app->scan_taps_n = 0;
    uint8_t tap_nums[EKI_CARD_TAPS] = {0, 1, 2};
    FelicaPollerReadCommandResponse* resp = NULL;
    FelicaError err = felica_poller_read_blocks(
        poller, EKI_CARD_TAPS, tap_nums, SERVICE_CODE_TAPS_LOG_IN_LE, &resp);
    if(err == FelicaErrorNone && resp && resp->SF1 == 0) {
        for(uint8_t i = 0; i < resp->block_count && i < EKI_CARD_TAPS; i++) {
            memcpy(
                app->scan_taps + i * FELICA_DATA_BLOCK_SIZE,
                resp->data + i * FELICA_DATA_BLOCK_SIZE,
                FELICA_DATA_BLOCK_SIZE);
            app->scan_taps_n++;
        }
    }
    view_dispatcher_send_custom_event(app->vd, EkiEventScanDone);
    return NfcCommandStop;
}

static void eki_scan_stop(EkiApp* app) {
    if(app->poller) {
        nfc_poller_stop(app->poller);
        nfc_poller_free(app->poller);
        app->poller = NULL;
    }
    notification_message(app->notifications, &sequence_blink_stop);
}

static void eki_scan_start(EkiApp* app) {
    eki_screen_mode(app, EkiScreenReading);
    eki_switch(app, EkiViewScreen);
    app->poller = nfc_poller_alloc(app->nfc, NfcProtocolFelica);
    nfc_poller_start(app->poller, eki_poller_cb, app);
    notification_message(app->notifications, &sequence_blink_start_cyan);
}

static void eki_scan_done(EkiApp* app) {
    eki_scan_stop(app);
    if(app->cfg.feedback) notification_message(app->notifications, &sequence_success);
    if(app->scan_hist_n == 0) {
        eki_message(
            app,
            "No history",
            "This FeliCa card has no\nJapanese transit history\n(service 090F).",
            EkiViewMenu);
        return;
    }
    char id[20];
    char name[EKI_NAME_LEN];
    for(uint8_t i = 0; i < 8; i++)
        snprintf(id + i * 2, 3, "%02X", app->scan_idm[i]);
    snprintf(name, sizeof(name), "IC %02X%02X", app->scan_idm[6], app->scan_idm[7]);
    eki_store_read(
        app, id, name, app->scan_hist, app->scan_hist_n, app->scan_taps, app->scan_taps_n);
}

/* ---- Importing a saved file -------------------------------------------- */

static void eki_import(EkiApp* app) {
    app->last_store_ok = false;
    DialogsFileBrowserOptions opts;
    dialog_file_browser_set_basic_options(&opts, ".nfc", &I_eki_log_10px);
    opts.base_path = EKI_METROFLIP_DIR;
    opts.hide_dot_files = true;
    FuriString* path = furi_string_alloc_set(
        storage_dir_exists(app->storage, EKI_METROFLIP_DIR) ? EKI_METROFLIP_DIR : "/ext/nfc");
    if(!dialog_file_browser_show(app->dialogs, path, path, &opts)) {
        furi_string_free(path);
        eki_switch(app, EkiViewMenu);
        return;
    }

    uint8_t* hist = malloc(EKI_CARD_HISTORY * FELICA_DATA_BLOCK_SIZE + 16);
    uint8_t taps[EKI_CARD_TAPS * FELICA_DATA_BLOCK_SIZE];
    uint8_t hist_n = 0, taps_n = 0;
    char id[24] = {0};
    bool has_idm = false;

    FlipperFormat* ff = flipper_format_file_alloc(app->storage);
    FuriString* ftype = furi_string_alloc();
    uint32_t version = 0;
    if(flipper_format_file_open_existing(ff, furi_string_get_cstr(path)) &&
       flipper_format_read_header(ff, ftype, &version)) {
        if(furi_string_search_str(ftype, "Metroflip") != FURI_STRING_FAILURE) {
            // Metroflip's own format: "Log NN: <16 bytes>", newest first
            char key[8];
            for(uint8_t i = 0; i < EKI_CARD_HISTORY; i++) {
                snprintf(key, sizeof(key), "Log %02X", i);
                if(!flipper_format_read_hex(
                       ff, key, hist + hist_n * FELICA_DATA_BLOCK_SIZE, FELICA_DATA_BLOCK_SIZE))
                    break;
                hist_n++;
            }
        } else {
            // NFC app format (FeliCa dump): take the Japan IC system blocks
            flipper_format_rewind(ff);
            FelicaData* fd = felica_alloc();
            if(felica_load(fd, ff, version)) {
                for(uint8_t i = 0; i < 8; i++)
                    snprintf(id + i * 2, 3, "%02X", fd->idm.data[i]);
                has_idm = true;
                for(uint32_t s = 0; s < simple_array_get_count(fd->systems); s++) {
                    FelicaSystem* sys = simple_array_get(fd->systems, s);
                    if(sys->system_code != EKI_SYSTEM_JAPAN) continue;
                    for(uint32_t b = 0; b < simple_array_get_count(sys->public_blocks); b++) {
                        FelicaPublicBlock* pb = simple_array_get(sys->public_blocks, b);
                        if(pb->service_code == SERVICE_CODE_HISTORY_IN_LE &&
                           hist_n < EKI_CARD_HISTORY) {
                            memcpy(
                                hist + hist_n++ * FELICA_DATA_BLOCK_SIZE,
                                pb->block.data,
                                FELICA_DATA_BLOCK_SIZE);
                        } else if(
                            pb->service_code == SERVICE_CODE_TAPS_LOG_IN_LE &&
                            taps_n < EKI_CARD_TAPS) {
                            memcpy(
                                taps + taps_n++ * FELICA_DATA_BLOCK_SIZE,
                                pb->block.data,
                                FELICA_DATA_BLOCK_SIZE);
                        }
                    }
                }
            }
            felica_free(fd);
        }
    }
    flipper_format_free(ff);
    furi_string_free(ftype);

    // Name / id from the file name for files without an IDm
    FuriString* base = furi_string_alloc();
    path_extract_filename(path, base, true);
    char name[EKI_NAME_LEN];
    strlcpy(name, furi_string_get_cstr(base), sizeof(name));
    if(!has_idm) {
        char clean[EKI_NAME_LEN];
        eki_csv_prefix(name, clean, sizeof(clean));
        snprintf(id, sizeof(id), "f_%.18s", clean);
    }
    furi_string_free(base);
    furi_string_free(path);

    if(hist_n == 0) {
        eki_message(
            app, "Nothing to import", "No Japanese transit\nhistory in this file.", EkiViewMenu);
    } else {
        eki_store_read(app, id, name, hist, hist_n, taps, taps_n);
    }
    free(hist);
}

/* ---- Menus -------------------------------------------------------------- */

static void eki_open_card_menu(EkiApp* app) {
    EkiCard c;
    char name[EKI_NAME_LEN] = "Card";
    if(eki_card_load(app, furi_string_get_cstr(app->card_path), &c)) {
        strlcpy(name, c.h.name, sizeof(name));
        eki_card_free(&c);
    }
    with_view_model(
        app->card_menu->view,
        EkiMenuModel * m,
        { strlcpy(m->title, name, sizeof(m->title)); },
        true);
    eki_switch(app, EkiViewCardMenu);
}

static void eki_cards_cb(void* context, uint32_t index) {
    EkiApp* app = context;
    if(index >= app->card_count) return;
    furi_string_set(app->card_path, app->card_paths[index]);
    with_view_model(app->card_menu->view, EkiMenuModel * m, { m->sel = 0; }, false);
    eki_open_card_menu(app);
}

static void eki_open_cards(EkiApp* app) {
    eki_list_cards(app);
    uint8_t n = 0;
    EkiCardInfo* info = malloc(sizeof(EkiCardInfo) * EKI_UI_MAX_CARDS);
    for(uint8_t i = 0; i < app->card_count && n < EKI_UI_MAX_CARDS; i++) {
        EkiCard c;
        if(!eki_card_load(app, furi_string_get_cstr(app->card_paths[i]), &c)) continue;
        EkiCardInfo* k = &info[n++];
        memset(k, 0, sizeof(*k));
        strlcpy(k->name, c.h.name, sizeof(k->name));
        k->entries = c.h.n_hist;
        k->index = i;
        if(c.h.n_hist) {
            const uint8_t* last = c.hist + (c.h.n_hist - 1) * FELICA_DATA_BLOCK_SIZE;
            k->balance = last[10] | (last[11] << 8);
            k->year = (last[4] & 0xFE) >> 1;
            k->month = ((last[4] & 0x01) << 3) | ((last[5] & 0xE0) >> 5);
            k->day = last[5] & 0x1F;
        }
        eki_card_free(&c);
    }
    if(n == 0) {
        free(info);
        eki_message(
            app,
            "No cards yet",
            "Read a card or import\na file saved with\nMetroflip first.",
            EkiViewMenu);
        return;
    }
    with_view_model(
        app->cards->view,
        EkiCardsModel * m,
        {
            memcpy(m->card, info, sizeof(EkiCardInfo) * n);
            m->count = n;
            if(m->sel >= n) m->sel = n - 1;
        },
        true);
    free(info);
    eki_switch(app, EkiViewCards);
}

static void eki_text_done(void* context) {
    EkiApp* app = context;
    view_dispatcher_send_custom_event(app->vd, EkiEventRenameDone);
}

static void eki_card_menu_cb(void* context, uint32_t index) {
    EkiApp* app = context;
    switch(index) {
    case EkiCardMenuHistory:
    case EkiCardMenuCalendar:
    case EkiCardMenuStats:
    case EkiCardMenuCollection:
    case EkiCardMenuExport:
        app->export_on_open = index == EkiCardMenuExport;
        app->stats_on_open = index == EkiCardMenuStats;
        app->cal_on_open = index == EkiCardMenuCalendar;
        app->coll_on_open = index == EkiCardMenuCollection;
        if(!eki_history_open(app)) {
            app->export_on_open = false;
            app->stats_on_open = false;
            app->cal_on_open = false;
            app->coll_on_open = false;
            eki_message(app, "Empty", "This card has no history.", EkiViewCardMenu);
        }
        break;
    case EkiCardMenuRename: {
        EkiCard c;
        app->text_buf[0] = '\0';
        if(eki_card_load(app, furi_string_get_cstr(app->card_path), &c)) {
            strlcpy(app->text_buf, c.h.name, sizeof(app->text_buf));
            eki_card_free(&c);
        }
        text_input_reset(app->text);
        text_input_set_header_text(app->text, "Card name");
        text_input_set_result_callback(
            app->text, eki_text_done, app, app->text_buf, sizeof(app->text_buf), false);
        eki_switch(app, EkiViewText);
        break;
    }
    case EkiCardMenuDelete: {
        EkiCard c;
        char name[EKI_NAME_LEN] = "this card";
        if(eki_card_load(app, furi_string_get_cstr(app->card_path), &c)) {
            strlcpy(name, c.h.name, sizeof(name));
            eki_card_free(&c);
        }
        FuriString* text =
            furi_string_alloc_printf("%.20s\nand its saved history?\nCSV files are kept.", name);
        DialogMessage* msg = dialog_message_alloc();
        dialog_message_set_header(msg, "Delete card?", 64, 2, AlignCenter, AlignTop);
        dialog_message_set_text(msg, furi_string_get_cstr(text), 64, 34, AlignCenter, AlignCenter);
        dialog_message_set_buttons(msg, "Cancel", NULL, "Delete");
        DialogMessageButton res = dialog_message_show(app->dialogs, msg);
        dialog_message_free(msg);
        furi_string_free(text);
        if(res == DialogMessageButtonRight) {
            storage_simply_remove(app->storage, furi_string_get_cstr(app->card_path));
            eki_list_cards(app);
            if(app->card_count == 0) {
                eki_switch(app, EkiViewMenu);
            } else {
                eki_open_cards(app);
            }
        }
        break;
    }
    default:
        break;
    }
}

static void eki_menu_cb(void* context, uint32_t index) {
    EkiApp* app = context;
    switch(index) {
    case EkiMenuRead:
        eki_scan_start(app);
        break;
    case EkiMenuCards:
        eki_open_cards(app);
        break;
    case EkiMenuImport:
        eki_import(app);
        break;
    case EkiMenuSettings:
        with_view_model(app->settings->view, EkiSettingsModel * m, { m->sel = 0; }, false);
        eki_settings_refresh(app);
        eki_switch(app, EkiViewSettings);
        break;
    case EkiMenuAbout:
        eki_screen_mode(app, EkiScreenAbout);
        app->screen_back = EkiViewMenu;
        eki_switch(app, EkiViewScreen);
        break;
    default:
        break;
    }
}

/* Info screens: OK on a read result opens the history, any key skips the splash. */
static bool eki_screen_input(InputEvent* event, void* context) {
    EkiApp* app = context;
    if(event->type != InputTypeShort || event->key == InputKeyBack) return false;
    EkiScreenMode mode = EkiScreenMessage;
    with_view_model(app->screen, EkiScreenModel * m, { mode = m->mode; }, false);
    if(mode == EkiScreenSplash) {
        eki_switch(app, EkiViewMenu);
        return true;
    }
    if(mode == EkiScreenResult && event->key == InputKeyOk && app->last_store_ok) {
        view_dispatcher_send_custom_event(app->vd, EkiEventOpenHistory);
        return true;
    }
    return false;
}

static void eki_screen_enter(void* context) {
    EkiApp* app = context;
    furi_timer_start(app->timer, furi_ms_to_ticks(ARROW_ANIMATION_FRAME_MS));
}

static void eki_screen_exit(void* context) {
    EkiApp* app = context;
    furi_timer_stop(app->timer);
}

/* ---- Dispatcher --------------------------------------------------------- */

static bool eki_custom_event(void* context, uint32_t event) {
    EkiApp* app = context;
    switch(event) {
    case EkiEventTick:
        if(app->current == EkiViewScreen) {
            bool done = false;
            with_view_model(
                app->screen,
                EkiScreenModel * m,
                {
                    m->tick++;
                    done = m->mode == EkiScreenSplash && m->tick >= 5;
                },
                true);
            if(done) eki_switch(app, EkiViewMenu);
        } else if(app->history_loaded) {
            SuicaHistoryViewModel* m = view_get_model(app->history);
            m->animator_tick++;
            if(m->toast_ticks > 0) m->toast_ticks--;
            view_commit_model(app->history, true);
        }
        return true;
    case EkiEventScanDone:
        eki_scan_done(app);
        return true;
    case EkiEventOpenHistory:
        app->stats_on_open = false;
        app->cal_on_open = false;
        app->coll_on_open = false;
        app->export_on_open = false;
        if(!eki_history_open(app)) eki_switch(app, EkiViewMenu);
        return true;
    case EkiEventRenameDone: {
        EkiCard c;
        if(app->text_buf[0] && eki_card_load(app, furi_string_get_cstr(app->card_path), &c)) {
            memset(c.h.name, 0, EKI_NAME_LEN);
            strlcpy(c.h.name, app->text_buf, EKI_NAME_LEN);
            eki_card_save(app, furi_string_get_cstr(app->card_path), &c);
            eki_card_free(&c);
        }
        eki_open_card_menu(app);
        return true;
    }
    default:
        return false;
    }
}

static bool eki_back(void* context) {
    EkiApp* app = context;
    switch(app->current) {
    case EkiViewMenu:
        return false; // exit the app
    case EkiViewScreen: {
        EkiScreenMode mode = EkiScreenMessage;
        with_view_model(app->screen, EkiScreenModel * m, { mode = m->mode; }, false);
        if(mode == EkiScreenReading) eki_scan_stop(app);
        if(mode == EkiScreenSplash || mode == EkiScreenReading || mode == EkiScreenAbout)
            eki_switch(app, EkiViewMenu);
        else if(app->screen_back == EkiViewCardMenu)
            eki_open_card_menu(app);
        else
            eki_switch(app, app->screen_back);
        return true;
    }
    case EkiViewCards:
    case EkiViewSettings:
        eki_switch(app, EkiViewMenu);
        return true;
    case EkiViewCardMenu:
        eki_open_cards(app);
        return true;
    case EkiViewHistory:
        eki_open_card_menu(app); // switch away first: the view may redraw
        eki_history_unload(app);
        return true;
    case EkiViewText:
        eki_open_card_menu(app);
        return true;
    default:
        return false;
    }
}

int32_t eki_log_app(void* p) {
    UNUSED(p);
    EkiApp* app = malloc(sizeof(EkiApp));
    memset(app, 0, sizeof(EkiApp));
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->dialogs = furi_record_open(RECORD_DIALOGS);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->nfc = nfc_alloc();
    app->card_path = furi_string_alloc();
    app->timer = furi_timer_alloc(eki_timer_cb, FuriTimerTypePeriodic, app);

    app->vd = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_custom_event_callback(app->vd, eki_custom_event);
    view_dispatcher_set_navigation_event_callback(app->vd, eki_back);
    view_dispatcher_attach_to_gui(app->vd, app->gui, ViewDispatcherTypeFullscreen);

    app->menu = eki_menu_alloc(eki_menu_cb, app);
    eki_menu_reset(app->menu, "Eki Log");
    eki_menu_add(app->menu, "Read card", &I_MenuRead_10x10, EkiMenuRead);
    eki_menu_add(app->menu, "My cards", &I_MenuCards_10x10, EkiMenuCards);
    eki_menu_add(app->menu, "Import file", &I_MenuImport_10x10, EkiMenuImport);
    eki_menu_add(app->menu, "Settings", &I_MenuSettings_10x10, EkiMenuSettings);
    eki_menu_add(app->menu, "About", &I_MenuAbout_10x10, EkiMenuAbout);
    view_dispatcher_add_view(app->vd, EkiViewMenu, app->menu->view);

    app->cards = eki_cards_alloc(eki_cards_cb, app);
    view_dispatcher_add_view(app->vd, EkiViewCards, app->cards->view);

    app->card_menu = eki_menu_alloc(eki_card_menu_cb, app);
    eki_menu_reset(app->card_menu, "Card");
    eki_menu_add(app->card_menu, "History", &I_MenuHistory_10x10, EkiCardMenuHistory);
    eki_menu_add(app->card_menu, "Calendar", &I_MenuCalendar_10x10, EkiCardMenuCalendar);
    eki_menu_add(app->card_menu, "Stats", &I_MenuStats_10x10, EkiCardMenuStats);
    eki_menu_add(app->card_menu, "Collection", &I_MenuTrophy_10x10, EkiCardMenuCollection);
    eki_menu_add(app->card_menu, "Save CSV", &I_MenuCsv_10x10, EkiCardMenuExport);
    eki_menu_add(app->card_menu, "Rename", &I_MenuRename_10x10, EkiCardMenuRename);
    eki_menu_add(app->card_menu, "Delete", &I_MenuDelete_10x10, EkiCardMenuDelete);
    view_dispatcher_add_view(app->vd, EkiViewCardMenu, app->card_menu->view);

    app->screen = view_alloc();
    view_set_context(app->screen, app);
    view_allocate_model(app->screen, ViewModelTypeLocking, sizeof(EkiScreenModel));
    with_view_model(app->screen, EkiScreenModel * m, { memset(m, 0, sizeof(*m)); }, false);
    view_set_draw_callback(app->screen, eki_screen_draw);
    view_set_input_callback(app->screen, eki_screen_input);
    view_set_enter_callback(app->screen, eki_screen_enter);
    view_set_exit_callback(app->screen, eki_screen_exit);
    view_dispatcher_add_view(app->vd, EkiViewScreen, app->screen);

    app->settings = eki_settings_alloc(eki_settings_cb, app);
    view_dispatcher_add_view(app->vd, EkiViewSettings, app->settings->view);
    eki_cfg_load(app);
    eki_apply_lang(app);
    app->text = text_input_alloc();
    view_dispatcher_add_view(app->vd, EkiViewText, text_input_get_view(app->text));

    app->history = view_alloc();
    view_set_context(app->history, app);
    view_allocate_model(app->history, ViewModelTypeLockFree, sizeof(SuicaHistoryViewModel));
    memset(view_get_model(app->history), 0, sizeof(SuicaHistoryViewModel));
    view_set_draw_callback(app->history, suica_history_draw_callback);
    view_set_input_callback(app->history, eki_history_input);
    view_set_enter_callback(app->history, eki_history_enter);
    view_set_exit_callback(app->history, eki_history_exit);
    view_dispatcher_add_view(app->vd, EkiViewHistory, app->history);

    if(app->cfg.splash) {
        eki_screen_mode(app, EkiScreenSplash);
        eki_switch(app, EkiViewScreen);
    } else {
        eki_switch(app, EkiViewMenu);
    }
    view_dispatcher_run(app->vd);

    eki_scan_stop(app);
    view_dispatcher_remove_view(app->vd, EkiViewMenu);
    view_dispatcher_remove_view(app->vd, EkiViewCards);
    view_dispatcher_remove_view(app->vd, EkiViewCardMenu);
    view_dispatcher_remove_view(app->vd, EkiViewScreen);
    view_dispatcher_remove_view(app->vd, EkiViewSettings);
    view_dispatcher_remove_view(app->vd, EkiViewText);
    view_dispatcher_remove_view(app->vd, EkiViewHistory);
    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);
    eki_history_unload(app);
    eki_menu_free(app->menu);
    eki_cards_free(app->cards);
    eki_menu_free(app->card_menu);
    view_free(app->screen);
    eki_settings_free(app->settings);
    free(app->ja);
    text_input_free(app->text);
    view_free(app->history);
    view_dispatcher_free(app->vd);
    for(uint8_t i = 0; i < app->card_count; i++)
        furi_string_free(app->card_paths[i]);
    furi_string_free(app->card_path);
    nfc_free(app->nfc);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
