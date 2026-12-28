/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* CommTech Reader 1999: reads a Hasbro CommTech chip (1999) with the Flipper's NFC front end,
 * decodes its speech and plays it. */
#include <furi.h>
#include <furi_hal_vibro.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/text_input.h>
#include <gui/modules/validators.h>
#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include <notification/notification_messages.h>
#include <input/input.h>

#include "cp_capture.h"
#include "cp_answer.h"
#include "cp_player.h"
#include "chip_file.h"
#include "d6.h"
#include "render.h"
#include "ui_art.h"
#include "ui_page.h"
#include "ui_start.h"
#include "wav_export.h"

#define TAG       "CommTechProbe"
#define DATA_DIR  APP_DATA_PATH("")
/* Exported phrases: <chip>_<phrase>.wav */
#define WAV_DIR   APP_DATA_PATH("wav")
#define WAV_TMP   WAV_DIR "/.export.tmp" /* the one being written; renamed when complete */
/* Saved chips. */
#define SAVED_DIR APP_DATA_PATH("saved")
#define SAVED_EXT ".ctc"
#define NAME_LEN  23 /* what the keyboard allows: fits the play screen on one line */
#define LIST_NAME 32 /* files renamed on a computer can be a little longer; the rest are skipped */
#define LIST_MAX  100

typedef enum {
    ViewSplash,
    ViewStart, /* the start screen: pick a mode, Play again, Settings */
    ViewSettings,
    ViewPlay, /* messages, and the chip's page with its buttons */
    ViewArt, /* animated: scanning, failed read, playing, emulating */
    ViewList, /* the saved chips */
    ViewName, /* keyboard: the name of a chip being saved */
    ViewMore, /* a scanned chip: Save, Replay, Export; a saved one: Export, Rename, Delete */
} ViewId;

typedef enum {
    EventScan, /* the play screen's Scan button */
    EventReplay,
    EventSave, /* Save: ask for a name */
    EventSaveExport, /* the same, then export it */
    EventSaveNamed,
    EventPlaySaved,
    EventDeleteSaved,
    EventRename, /* Rename: ask for the new name */
    EventRenamed,
    EventExport,
    EventMore, /* the More button */
    EventEmulate,
    EventSplashDone,
    EventStartToy,
    EventStartAll,
    EventStartReplay,
    EventStartSettings,
    EventStartSaved,
    EventOpenSaved = 1000, /* + position in the list of saved chips */
} CustomEvent;

/* Settings screen choices, as indexes into the tables in the "settings" section. Saved to the SD
 * card as this struct (PREFS_VERSION changes when the layout does). */
typedef struct {
    uint8_t version;
    uint8_t mode, loud, treble, output, synth, pause, warm;
    uint8_t led, vibe; /* added in version 2 */
    uint8_t led_speed; /* added in version 3 */
} Prefs;

typedef struct {
    ViewDispatcher* vd;
    Splash* splash;
    Start* start;
    ArtView* art;
    VariableItemList* settings_list;
    PageView* page;
    FuriString* text_buf;
    NotificationApp* notif;
    ViewId current;
    /* the chip in memory: the last one scanned, or a saved one */
    uint8_t chip_bits[(16216 + 1 + 7) / 8];
    uint32_t chip_nbits;
    D6Phrase phrases[D6_MAX_PHRASES];
    uint32_t phrase_count;
    /* Back pressed during read & play. The menu's thread is busy playing, so the press is seen
     * through the input event feed; the same press then returns to the menu once playback ends. */
    volatile bool stop;
    FuriPubSub* input_events;
    FuriPubSubSubscription* input_sub;
    Prefs prefs; /* the Settings screen */
    /* Classic (one phrase per scan): which phrase played last, and the chip it came from */
    uint32_t last_phrase;
    uint8_t classic_bits[(16216 + 1 + 7) / 8]; /* the chip that Classic played last */
    uint32_t classic_nbits;
    uint32_t classic_score; /* read quality of classic_bits (0.1%) */
    /* Saved chips. chip_bits holds either a scan or a loaded file; both play the same way. */
    TextInput* name_input;
    ValidatorIsFile* name_check; /* refuses a name that's already used */
    char name[LIST_NAME]; /* the chip being saved, or the saved chip on screen */
    char new_name[LIST_NAME]; /* the name being typed for it; empty unless renaming */
    Submenu* list;
    char (*list_names)[LIST_NAME]; /* sorted; only allocated while there's a list to go back to */
    uint32_t list_count;
    uint32_t chip_quality; /* read quality of chip_bits (0.1%) */
    bool chip_from_file, chip_saved;
    bool offer_save; /* off while the screen isn't about the chip in memory (e.g. a failed scan) */
    bool export_next; /* the name being typed is for "Save & export WAV" */
    bool page_saved; /* the play screen is showing a saved chip: More / Play / Emulate buttons */
    bool has_id; /* chip_id belongs to the chip in chip_bits */
    uint8_t chip_id[CHIP_ID_BYTES];
    uint32_t load; /* Emulate: the load variant that worked last */
    Submenu* more;
    bool saved_started; /* Classic: this saved chip has played a phrase, so go on to the next */
} App;

/* ---------------- settings ---------------- */

#define PREFS_VERSION 3
/* Rows are only ever added at the end, so an older file is a shorter prefix of Prefs. */
static const size_t prefs_size_of_version[] = {0, 8, 10, 11};
#define PREFS_PATH APP_DATA_PATH("settings.bin")

static const char* const mode_names[] = {
    "All phrases",
    "Classic"}; /* Classic: one phrase per scan */
static const char* const loud_names[] = {"Clean", "Normal", "Louder", "Loudest"};
static const float loud_pct[] =
    {1.0f, 0.98f, 0.95f, 0.90f}; /* fraction of samples that fit unclipped */
static const char* const treble_names[] = {"Off", "Low", "Medium", "High"};
static const float treble_emph[] = {0.0f, 0.5f, 0.75f, 0.9f};
static const char* const output_names[] = {"Standard", "Smooth"};
/* Labels only: 0 = the standard synthesis, 1 = TI-style timing. The list scrolls the long one. */
static const char* const synth_names[] = {"Advanced", "Classic CommTech"};
static const char* const pause_names[] = {"0.2 s", "0.4 s", "0.8 s", "1.5 s"};
static const uint32_t pause_ms[] = {200, 400, 800, 1500};
static const char* const warm_names[] = {"0.5 s", "1 s", "2 s", "3 s"};
static const uint32_t warm_ms[] = {500, 1000, 2000, 3000};
/* Scan light: the LED's driver blinks it by itself, so the read's timing isn't disturbed. */
static const char* const led_names[] =
    {"Off", "Red", "Green", "Blue", "Yellow", "Cyan", "Magenta", "White"};
static const Light led_colors[] = {
    0,
    LightRed,
    LightGreen,
    LightBlue,
    LightRed | LightGreen,
    LightGreen | LightBlue,
    LightRed | LightBlue,
    LightRed | LightGreen | LightBlue};
/* Vibration when the phrase starts. The motor is on/off only: weaker levels switch it on and off
 * every few ms (it doesn't reach full speed) and run shorter. */
static const char* const led_speed_names[] = {"Slow", "Medium", "Fast", "Rapid"};
static const struct {
    uint16_t on_ms, period_ms;
} led_speeds[] = {{600, 1600}, {300, 700}, {150, 350}, {60, 150}};
static const char* const vibe_names[] = {"Off", "Soft", "Soft-med", "Medium", "Strong"};
static const struct {
    uint8_t total_ms, on_ms, off_ms;
} vibe_levels[] = {{0, 0, 0}, {70, 1, 2}, {90, 2, 2}, {100, 1, 0}, {200, 1, 0}};

/* Defaults: the sound was chosen by ear on the Flipper's piezo (treble boost 0.9, level 98%, Advanced
 * synthesis). The 2 s warm-up is the one that made every chip tried so far read. */
static const Prefs prefs_default = {
    .version = PREFS_VERSION,
    .mode = 0,
    .loud = 1,
    .treble = 3,
    .output = 0,
    .synth = 0,
    .pause = 1,
    .warm = 2,
    .led = 5, /* cyan, as the Flipper's own NFC reading uses */
    .vibe = 2, /* soft-medium */
    .led_speed = 1,
};

static RenderOpts render_opts(const App* app) {
    const Prefs* p = &app->prefs;
    return (RenderOpts){
        .emph = treble_emph[p->treble],
        .level_pct = loud_pct[p->loud],
        .ti = p->synth == 1,
        .smooth = p->output == 1,
    };
}

static void prefs_save(const App* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, DATA_DIR);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, PREFS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS))
        storage_file_write(f, &app->prefs, sizeof(Prefs));
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

/* Loads saved settings; anything missing, from another version, or out of range gives defaults. */
static void prefs_load(App* app) {
    app->prefs = prefs_default;
    Prefs p = prefs_default;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    size_t got = 0;
    if(storage_file_open(f, PREFS_PATH, FSAM_READ, FSOM_OPEN_EXISTING))
        got = storage_file_read(f, &p, sizeof(p));
    /* An older version: keep its choices; the rows added since keep their defaults (p started as
     * the defaults and the read only filled the older, shorter prefix). */
    if(got >= 1 && p.version >= 1 && p.version < PREFS_VERSION &&
       got == prefs_size_of_version[p.version]) {
        p.version = PREFS_VERSION;
        got = sizeof(p);
    }
    if(got == sizeof(p) && p.version == PREFS_VERSION && p.led_speed < COUNT_OF(led_speed_names) &&
       p.mode < COUNT_OF(mode_names) && p.loud < COUNT_OF(loud_names) &&
       p.treble < COUNT_OF(treble_names) && p.output < COUNT_OF(output_names) &&
       p.synth < COUNT_OF(synth_names) && p.pause < COUNT_OF(pause_names) &&
       p.warm < COUNT_OF(warm_names) && p.led < COUNT_OF(led_names) &&
       p.vibe < COUNT_OF(vibe_names))
        app->prefs = p;
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

static void settings_build(App* app);

/* One handler for all rows: the row's position says which setting it is. */
typedef struct {
    const char* label;
    const char* const* names;
    uint8_t count;
    size_t offset; /* of the field in Prefs */
} PrefRow;

#define PREF_ROW(lbl, tbl, field) {lbl, tbl, COUNT_OF(tbl), offsetof(Prefs, field)}
static const PrefRow pref_rows[] = {
    PREF_ROW("Playback", mode_names, mode),
    PREF_ROW("Loudness", loud_names, loud),
    PREF_ROW("Treble boost", treble_names, treble),
    PREF_ROW("Output", output_names, output),
    PREF_ROW("Synthesis", synth_names, synth),
    PREF_ROW("Pause", pause_names, pause),
    PREF_ROW("Read warm-up", warm_names, warm),
    PREF_ROW("Scan light", led_names, led),
    PREF_ROW("Light speed", led_speed_names, led_speed),
    PREF_ROW("Vibration", vibe_names, vibe),
};
#define ROW_RESET COUNT_OF(pref_rows) /* the "Reset to defaults" row comes last */

static void vibrate(const App* app);

static void on_pref(VariableItem* it) {
    App* app = variable_item_get_context(it);
    const uint8_t v = variable_item_get_current_value_index(it);
    for(uint32_t r = 0; r < COUNT_OF(pref_rows); r++)
        if(variable_item_list_get(app->settings_list, r) == it) {
            ((uint8_t*)&app->prefs)[pref_rows[r].offset] = v;
            variable_item_set_current_value_text(it, pref_rows[r].names[v]);
            if(pref_rows[r].offset == offsetof(Prefs, vibe)) vibrate(app); /* feel the new level */
        }
    prefs_save(app);
}

static void on_settings_enter(void* ctx, uint32_t index) {
    App* app = ctx;
    if(index != ROW_RESET) return;
    app->prefs = prefs_default;
    prefs_save(app);
    variable_item_list_reset(app->settings_list);
    settings_build(app);
    variable_item_list_set_selected_item(app->settings_list, ROW_RESET);
    notification_message(app->notif, &sequence_single_vibro);
}

static void settings_build(App* app) {
    VariableItemList* l = app->settings_list;
    for(uint32_t r = 0; r < COUNT_OF(pref_rows); r++) {
        const uint8_t v = ((const uint8_t*)&app->prefs)[pref_rows[r].offset];
        VariableItem* it =
            variable_item_list_add(l, pref_rows[r].label, pref_rows[r].count, on_pref, app);
        variable_item_set_current_value_index(it, v);
        variable_item_set_current_value_text(it, pref_rows[r].names[v]);
    }
    VariableItem* it = variable_item_list_add(l, "Reset to defaults", 1, NULL, app);
    variable_item_set_current_value_text(it, "OK");
    variable_item_list_set_enter_callback(l, on_settings_enter, app);
}

static uint32_t read_pcm(void* render, uint8_t* pcm, uint32_t max) {
    return render_read(render, pcm, max);
}

/* Plays one phrase, synthesizing it on the way: about 5 KB in all, however long the phrase is.
 * (Rendering a whole phrase first took up to 74 KB, more than there was.) */
static bool play_phrase(App* app, const D6Phrase* ph) {
    const RenderOpts o = render_opts(app);
    Render* r = malloc(sizeof(Render));
    render_start(r, app->chip_bits, app->chip_nbits, ph, &o);
    const bool ok = cp_player_play(read_pcm, r, o.smooth, &app->stop);
    free(r);
    return ok;
}

static void on_input(const void* event, void* ctx) {
    const InputEvent* e = event;
    App* app = ctx;
    if(e->key == InputKeyBack && e->type == InputTypePress) app->stop = true;
}

/* Watch for Back while reading and playing (see App.stop). */
static void stop_watch_begin(App* app) {
    app->stop = false;
    app->input_events = furi_record_open(RECORD_INPUT_EVENTS);
    app->input_sub = furi_pubsub_subscribe(app->input_events, on_input, app);
}

static void stop_watch_end(App* app) {
    furi_pubsub_unsubscribe(app->input_events, app->input_sub);
    furi_record_close(RECORD_INPUT_EVENTS);
    app->input_sub = NULL;
}

static void on_play_button(InputKey key, void* ctx) {
    App* app = ctx;
    /* run the scan from the dispatcher's event callback, not inside the view's input handler */
    view_dispatcher_send_custom_event(
        app->vd,
        key == InputKeyLeft  ? EventMore :
        key == InputKeyRight ? EventEmulate :
        app->page_saved      ? EventPlaySaved :
                               EventScan);
}

static uint32_t back_to_menu(void* ctx) {
    UNUSED(ctx);
    return ViewStart;
}

static uint32_t back_to_list(void* ctx) {
    UNUSED(ctx);
    return ViewList;
}

/* The plain page. With buttons: Scan (OK) and, if a chip with speech was just scanned, More
 * (Left: save, replay, export) and Emulate (Right). A saved chip has Play (OK) instead of Scan, and
 * its More has export and delete. */
static void show(App* app, const char* text, bool buttons) {
    /* Back from a saved chip goes to the list it was picked from */
    view_set_previous_callback(
        page_view_get_view(app->page),
        app->page_saved && app->list_count ? back_to_list : back_to_menu);
    const char *left = NULL, *ok = NULL, *right = NULL;
    if(buttons && app->page_saved) {
        left = "More";
        if(app->phrase_count) ok = "Play", right = "Emulate";
    } else if(buttons) {
        ok = "Scan";
        if(app->phrase_count && app->offer_save) left = "More", right = "Emulate";
    }
    page_view_set(app->page, text, left, ok, right);
    view_dispatcher_switch_to_view(app->vd, ViewPlay);
    app->current = ViewPlay;
}

/* Characters known by their chip's ID (seven bytes, as saved). Two chips of one character have the
 * same ID. */
static const struct {
    uint8_t id[CHIP_ID_BYTES];
    const char* name;
} characters[] = {
    {{0x30, 0xFF, 0xDF, 0xC9, 0xF0, 0xC4, 0x15}, "Anakin"},
    {{0x30, 0xFF, 0xCF, 0xA9, 0xF4, 0x8A, 0x85}, "Jar Jar"},
    {{0x30, 0xFF, 0x89, 0xB9, 0xF5, 0x09, 0xA5}, "Star Wars"},
    {{0x30, 0xFF, 0xCF, 0x79, 0xF9, 0xB0, 0x05}, "C-3PO"},
    {{0x30, 0xFF, 0xCE, 0x59, 0xF1, 0x8A, 0x85}, "Captain Tarpals"},
};

/* What to call the chip in memory: its character, else the name it's saved under, else NULL. */
static const char* chip_name(const App* app, bool* character) {
    *character = true;
    for(uint32_t i = 0; app->has_id && i < COUNT_OF(characters); i++)
        if(!memcmp(app->chip_id, characters[i].id, CHIP_ID_BYTES)) return characters[i].name;
    *character = false;
    return app->chip_saved ? app->name : NULL;
}

/* An animated screen. show() goes back to the plain one. */
static void show_art(App* app, ArtKind kind) {
    art_view_show(app->art, kind);
    if(!art_view_shown(app->art)) view_dispatcher_switch_to_view(app->vd, ViewArt);
    app->current = ViewArt;
}

static void show_buf(App* app, bool buttons) {
    show(app, furi_string_get_cstr(app->text_buf), buttons);
}

/* Scan light on/off: the LED driver's hardware blink at the "Light speed" setting. The notification
 * service sets its brightness from the system LED brightness. The message lives on the stack, so
 * it's sent with the blocking call. */
static void scan_light(App* app, bool on) {
    if(!app->prefs.led) return;
    if(!on) {
        notification_message_block(app->notif, &sequence_blink_stop);
        return;
    }
    const NotificationMessage m = {
        .type = NotificationMessageTypeLedBlinkStart,
        .data.led_blink =
            {.on_time = led_speeds[app->prefs.led_speed].on_ms,
             .period = led_speeds[app->prefs.led_speed].period_ms,
             .color = led_colors[app->prefs.led]},
    };
    const NotificationSequence seq = {&m, &message_do_not_reset, NULL};
    notification_message_block(app->notif, &seq);
}

static void vibrate(const App* app) {
    const typeof(vibe_levels[0])* v = &vibe_levels[app->prefs.vibe];
    if(!v->total_ms) return;
    if(!v->off_ms) {
        furi_hal_vibro_on(true);
        furi_delay_ms(v->total_ms);
    } else
        for(uint32_t t = 0; t < v->total_ms; t += v->on_ms + v->off_ms) {
            furi_hal_vibro_on(true);
            furi_delay_ms(v->on_ms);
            furi_hal_vibro_on(false);
            furi_delay_ms(v->off_ms);
        }
    furi_hal_vibro_on(false);
}

/* Plays count phrases from first, with the Settings screen's sound and pause. */
static void play_phrases(App* app, uint32_t first, uint32_t count) {
    bool character;
    const char* name = chip_name(app, &character);
    art_view_playing(app->art, name, character, first + 1, app->phrase_count);
    show_art(app, ArtPlay); /* one picture for all phrases, loaded before the sound starts */
    for(uint32_t i = first; i < first + count && i < app->phrase_count; i++) {
        if(app->stop) break;
        FURI_LOG_I(TAG, "playing phrase %lu of %lu", i + 1, app->phrase_count);
        art_view_playing(app->art, name, character, i + 1, app->phrase_count);
        app->last_phrase =
            i; /* counts as played even if Back stops it, so the next scan moves on */
        if(!play_phrase(app, &app->phrases[i])) {
            show(app, "Speaker busy.", true);
            return;
        }
        if(i + 1 < first + count)
            for(uint32_t t = 0; t < pause_ms[app->prefs.pause] / 10 && !app->stop; t++)
                furi_delay_ms(10);
    }
    if(app->stop) {
        show(app, "Stopped.", true);
        return;
    }
    if(count == 1)
        furi_string_printf(
            app->text_buf,
            "Played phrase %lu of %lu.\n\n%s",
            first + 1,
            app->phrase_count,
            app->page_saved ? "Play: the next phrase." :
                              "Scan: the next phrase\n(keep the chip on).");
    else
        furi_string_printf(app->text_buf, "Played %lu phrases.", app->phrase_count);
    show_buf(app, true);
}

#define READ_TRIES 3
#define CUT_BLOCK  512
#define READ_CLEAN \
    995 /* 99.5% of slots at the two levels. Mace Windu reads at 97-99.4% still had
                         * 64-428 wrong bits, enough to move or split phrase 1 */
enum {
    ReadFailed = 0,
    ReadNoReply = 0xFFFFFFFF,
};

/* Only needed during a scan. */
typedef struct {
    uint8_t bits[(CP_SLOTS + 1 + 7) / 8];
    uint16_t hist[256],
        block[256]; /* how often each level occurs: in the whole read, in a block */
} ScanWork;

/* The scan's picture moves while the field warms up, but not during the read itself: see
 * art_view_run. The last drawing gets SETTLE_MS to finish. */
#define SETTLE_MS 300

static void art_until_read(App* app) {
    const uint32_t warm = warm_ms[app->prefs.warm];
    if(warm > SETTLE_MS)
        art_view_run(app->art, warm - SETTLE_MS);
    else
        art_view_hold(app->art);
}

/* One whole-chip read into w->bits. Returns how clean it was (0.1% units, see below), or ReadFailed /
 * ReadNoReply with a message in app->text_buf. */
static uint32_t read_once(
    App* app,
    uint32_t warmup_ms,
    ScanWork* w,
    uint32_t* nbits_out,
    uint32_t* v1_out,
    uint32_t* v2_out) {
    CpResult r;
    art_until_read(app);
    const bool ok = cp_capture_run(warmup_ms, &r);
    app->chip_nbits = 0;
    app->phrase_count = 0;
    if(!ok || r.count < 1000 || !r.amp) {
        furi_string_printf(app->text_buf, "Read failed:\n%s", r.error ? r.error : "no data");
        cp_result_free(&r);
        return ReadFailed;
    }

    /* The reading takes two levels, one count apart: the lower one is a 1. Cut between the two
     * most common values. */
    uint8_t* bits = w->bits;
    uint16_t* hist = w->hist;
    memset(hist, 0, sizeof(w->hist));
    for(uint32_t k = 0; k < r.count; k++)
        hist[r.amp[k]]++;
    uint32_t v1 = 0;
    for(uint32_t v = 0; v < 256; v++)
        if(hist[v] > hist[v1]) v1 = v;
    uint32_t v2 = (v1 == 0) ? 1 : 0;
    for(uint32_t v = 0; v < 256; v++)
        if(v != v1 && hist[v] > hist[v2]) v2 = v;
    if(hist[v2] < r.count / 20) {
        furi_string_printf(
            app->text_buf,
            "No chip reply.\nReading stayed at %lu.\nIs the chip on the\nFlipper's back?",
            v1);
        cp_result_free(&r);
        return ReadNoReply;
    }
    const uint32_t twice_cut = v1 + v2; /* compare 2*reading against v1+v2 */
    /* the reading in slot k is bit k+1, so bit 0 is unknown (left 0) */
    memset(bits, 0, sizeof(app->chip_bits));
    uint32_t nbits = r.count + 1;
    if(nbits > sizeof(app->chip_bits) * 8) nbits = sizeof(app->chip_bits) * 8;
    /* Cut block by block: when the levels drift (mostly early in a read, after the chip was moved),
     * a block's own two levels give a better cut than the whole read's. Used only when the block
     * clearly shows two levels with the same spacing, near the global ones. On reads
     * made to drift with a 5 ms warm-up, this cut one chip's errors from 496 to 117. */
    const uint32_t spacing = v1 > v2 ? v1 - v2 : v2 - v1;
    uint16_t* lh = w->block;
    for(uint32_t s0 = 0; s0 + 1 < nbits; s0 += CUT_BLOCK) {
        const uint32_t s1 = (s0 + CUT_BLOCK < nbits - 1) ? s0 + CUT_BLOCK : nbits - 1;
        memset(lh, 0, sizeof(w->block));
        for(uint32_t k = s0; k < s1; k++)
            lh[r.amp[k]]++;
        uint32_t l1 = 0;
        for(uint32_t v = 0; v < 256; v++)
            if(lh[v] > lh[l1]) l1 = v;
        uint32_t l2 = (l1 == 0) ? 1 : 0;
        for(uint32_t v = 0; v < 256; v++)
            if(v != l1 && lh[v] > lh[l2]) l2 = v;
        uint32_t cut = twice_cut;
        const uint32_t lsp = l1 > l2 ? l1 - l2 : l2 - l1;
        const int32_t shift = (int32_t)(l1 + l2) - (int32_t)twice_cut;
        if(lh[l2] * 100u > 15u * (s1 - s0) && lsp == spacing && shift >= -2 && shift <= 2)
            cut = l1 + l2;
        for(uint32_t k = s0; k < s1; k++)
            if(2u * r.amp[k] < cut) bits[(k + 1) >> 3] |= (uint8_t)(1u << ((k + 1) & 7));
    }
    *nbits_out = nbits;
    *v1_out = v1;
    *v2_out = v2;
    /* cleanliness in 0.1%: share of slots at the two levels. Drift spreads readings over a third
     * value, which lowers it. Two levels two counts apart with nothing between them is a clean
     * read with a stronger signal (seen with the chip held differently), not drift. */
    uint32_t q = (uint32_t)(hist[v1] + hist[v2]) * 1000 / r.count;
    if(q < 1) q = 1;
    cp_result_free(&r);
    return q;
}

/* Appends a line to a log on the SD card. Starts over past 16 KB. */
static void log_line(const char* path, FuriString* line) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    FileInfo info;
    const bool big = storage_common_stat(st, path, &info) == FSE_OK && info.size > 16384;
    if(storage_file_open(f, path, FSAM_WRITE, big ? FSOM_CREATE_ALWAYS : FSOM_OPEN_APPEND))
        storage_file_write(f, furi_string_get_cstr(line), furi_string_size(line));
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

/* One line per scan in reads.log (scores of each read, levels, phrases), so read quality in
 * everyday use can be checked later. */
static void read_log(App* app, FuriString* scores, uint32_t v1, uint32_t v2, uint32_t phrases) {
    FuriString* line = furi_string_alloc_printf(
        "t=%lu mode=%s reads:%s levels=%lu/%lu phrases=%lu\n",
        furi_get_tick() / 1000,
        app->prefs.mode ? "classic" : "all",
        furi_string_get_cstr(scores),
        v1,
        v2,
        phrases);
    log_line(APP_DATA_PATH("reads.log"), line);
    furi_string_free(line);
}

/* Reads the ID of the chip in chip_bits into chip_id. The reading must be right in all 132 slots
 * around the ID, whose levels are known. It counts if it also agrees with chip_bits in every main
 * slot after it; with a few slots off, only if the read before gave the same ID. (A read with 15 off
 * had 2 wrong ID bits and all 132 right: errors come in runs of 1s, which the 132 don't have.)
 * again: chip_id holds the ID of the read before. */
static bool read_id(App* app, bool* again) {
    uint8_t before[CHIP_ID_BYTES];
    memcpy(before, app->chip_id, sizeof(before));
    CpResult r;
    art_until_read(app);
    bool ok = cp_capture_id(warm_ms[app->prefs.warm], &r);
    if(ok) {
        uint8_t hi = 0; /* the 1s; the level drifts a step, always below them */
        for(uint32_t k = 0; k < r.count; k++)
            hi = MAX(hi, r.amp[k]);
        uint32_t wrong = 0, differ = 0;
        memset(app->chip_id, 0, sizeof(app->chip_id));
        for(uint32_t k = 0; k < CP_ID_BURST; k++) {
            const bool v = r.amp[k] == hi;
            const uint32_t i = k - CP_ID_SLOT;
            if(k < CP_ID_SLOT)
                wrong += v == (k & 1);
            else if(i < CP_ID_BITS)
                app->chip_id[i >> 3] |= v << (7 - (i & 7));
            else
                wrong += v != ((i - CP_ID_BITS) & 1);
        }
        for(uint32_t k = 0; k < CP_ID_MAIN; k++) /* bit k+1, see read_once */
            differ += (r.amp[CP_ID_BURST + k] == hi) ==
                      (app->chip_bits[(k + 1) >> 3] >> ((k + 1) & 7) & 1);
        const bool usable = wrong == 0 && differ <= 5;
        ok = usable && (differ == 0 || (*again && !memcmp(before, app->chip_id, sizeof(before))));
        *again = usable;
        FURI_LOG_I(TAG, "id: %lu wrong, %lu differ", wrong, differ);
    }
    cp_result_free(&r);
    return ok;
}

static void scan_failed(App* app) {
    show_art(app, ArtFailed);
    notification_message(app->notif, &sequence_error);
}

/* Scans a chip. Returns how many phrases to play, from *first; 0 if there's nothing to play, with
 * the reason on screen. */
static uint32_t scan(App* app, ScanWork* w, uint32_t* first) {
    app->page_saved = false;
    app->offer_save = false;
    show_art(app, ArtScan);
    scan_light(app, true);
    furi_delay_ms(SETTLE_MS); /* let the screen finish drawing before the read */

    /* Read up to READ_TRIES times: a clean read has two neighbouring levels covering nearly every
     * slot. When the levels drift during a read, a third value shows up and bits go wrong, so read
     * again and keep the cleanest. The re-read is invisible: same screen, the light keeps
     * blinking, the scan just takes ~3 s longer. */
    uint32_t best = 0, v1 = 0, v2 = 0, nbits = 0;
    FuriString* scores = furi_string_alloc();
    for(uint32_t attempt = 1; attempt <= READ_TRIES && !app->stop; attempt++) {
        uint32_t a1, a2, nb;
        const uint32_t q = read_once(app, warm_ms[app->prefs.warm], w, &nb, &a1, &a2);
        if(q == ReadFailed || q == ReadNoReply) {
            furi_string_cat_str(scores, q == ReadFailed ? " fail" : " noreply");
            if(best) break; /* keep the earlier, usable read */
            scan_light(app, false);
            read_log(app, scores, 0, 0, 0);
            furi_string_free(scores);
            if(app->stop) {
                show(app, "Stopped.", true);
                return 0;
            }
            FURI_LOG_I(TAG, "%s", furi_string_get_cstr(app->text_buf)); /* read_once says why */
            scan_failed(app);
            return 0;
        }
        furi_string_cat_printf(scores, " %lu.%lu", q / 10, q % 10);
        if(q > best) {
            best = q;
            v1 = a1;
            v2 = a2;
            nbits = nb;
            memcpy(app->chip_bits, w->bits, sizeof(app->chip_bits));
        }
        FURI_LOG_I(TAG, "read %lu: clean %lu.%lu%%", attempt, q / 10, q % 10);
        if(q >= READ_CLEAN) break;
    }
    /* Same chip as the last scan? Under 10% of the bits differ: two reads of one chip differ by a
     * few bits at most, while different characters' chips differ in about half. */
    uint32_t diff = 0;
    const uint32_t n = nbits < app->classic_nbits ? nbits : app->classic_nbits;
    for(uint32_t b = 0; b < (n + 7) / 8; b++)
        diff += (uint32_t)__builtin_popcount(app->chip_bits[b] ^ app->classic_bits[b]);
    const bool same = app->classic_nbits && diff < n / 10;
    if(!same) app->has_id = false;
    const bool had_id = app->has_id;
    /* the ID takes a read of its own, about 0.1 s and the warm-up; not needed for the next phrase,
     * nor when there's no speech (e.g. noise read as a chip) */
    app->phrase_count = d6_find_phrases(app->chip_bits, nbits, app->phrases, D6_MAX_PHRASES);
    uint32_t id_reads = 0;
    bool again = false;
    while(app->phrase_count && !app->has_id && !app->stop && id_reads < READ_TRIES) {
        id_reads++;
        app->has_id = read_id(app, &again);
    }
    furi_string_cat_printf(scores, " id=%s/%lu", app->has_id ? "ok" : "no", id_reads);
    scan_light(app, false);
    if(app->stop) {
        furi_string_free(scores);
        app->phrase_count = 0; /* chip_bits may be half a scan */
        show(app, "Stopped.", true);
        return 0;
    }
    app->chip_nbits = nbits;

    /* Same chip as last time but this read is worse: use the earlier, cleaner read, so the
     * phrases (and their count) stay the same from scan to scan. */
    if(same && best < app->classic_score) {
        memcpy(app->chip_bits, app->classic_bits, sizeof(app->chip_bits));
        nbits = app->classic_nbits;
        app->chip_nbits = nbits;
        app->phrase_count = d6_find_phrases(app->chip_bits, nbits, app->phrases, D6_MAX_PHRASES);
        furi_string_cat_printf(
            scores, " kept-earlier(%lu.%lu)", app->classic_score / 10, app->classic_score % 10);
    } else if(app->phrase_count) { /* not noise: see below */
        memcpy(app->classic_bits, app->chip_bits, sizeof(app->classic_bits));
        app->classic_nbits = nbits;
        app->classic_score = best;
    }
    app->chip_quality = app->classic_score;
    /* a repeat scan of a chip that was just saved doesn't need saving again, unless it was saved
     * without its ID and this scan got it */
    if(!same || app->chip_from_file || (app->has_id && !had_id)) app->chip_saved = false;
    app->chip_from_file = false;
    app->offer_save = true;
    /* diagnostics: where each phrase was found, the difference from the last scan */
    furi_string_cat_str(scores, " at");
    for(uint32_t i = 0; i < app->phrase_count; i++)
        furi_string_cat_printf(scores, " %lu-%lu", app->phrases[i].start, app->phrases[i].end);
    furi_string_cat_printf(scores, " diff=%lu", app->classic_nbits ? diff : 0);
    read_log(app, scores, v1, v2, app->phrase_count);
    furi_string_free(scores);
    FURI_LOG_I(TAG, "play: levels %lu/%lu, %lu phrases", v1, v2, app->phrase_count);
    if(app->phrase_count == 0) {
        /* Every chip has speech. Without a chip, the reading can flicker between two neighbouring
         * levels, which looks like a clean read (often 100.0%). */
        scan_failed(app);
        return 0;
    }
    if(app->stop) {
        show(app, "Stopped.", true);
        return 0;
    }
    *first = 0;
    if(app->prefs.mode == 0) return app->phrase_count;
    /* Classic: the next phrase if it's the same chip as last time, else the first. Comparing bits,
     * not phrase positions, because a read error can move where a phrase is found. */
    if(same) *first = (app->last_phrase + 1) % app->phrase_count;
    return 1;
}

static void list_clear(App* app);

static void do_play(App* app) {
    list_clear(app); /* a scan needs the memory */
    stop_watch_begin(app);
    ScanWork* w = malloc(sizeof(ScanWork));
    uint32_t first = 0;
    const uint32_t count = scan(app, w, &first);
    free(w);
    if(count) {
        vibrate(app); /* the scan is done and the phrase begins */
        play_phrases(app, first, count);
    }
    stop_watch_end(app);
    start_set(app->start, app->phrase_count > 0, app->prefs.mode); /* shows "Play again" */
}

static void do_replay(App* app) {
    app->page_saved = app->chip_from_file;
    app->offer_save = true;
    if(!app->phrase_count) {
        show(app, "Nothing to play yet.\nPut a chip on the\nFlipper's back and scan.", true);
        return;
    }
    stop_watch_begin(app);
    if(app->prefs.mode == 0)
        play_phrases(app, 0, app->phrase_count);
    else
        play_phrases(app, app->last_phrase, 1);
    stop_watch_end(app);
}

/* ---------------- saved chips ---------------- */

static void saved_path(const App* app, FuriString* path) {
    furi_string_printf(path, SAVED_DIR "/%s" SAVED_EXT, app->name);
}

static void on_name_done(void* ctx) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->vd, app->new_name[0] ? EventRenamed : EventSaveNamed);
}

/* Refuses a name that's already used, except the chip's own when renaming (the card ignores upper and
 * lower case, so that's how to change only those). */
static bool on_name_check(const char* text, FuriString* error, void* ctx) {
    App* app = ctx;
    if(app->new_name[0] && strcasecmp(text, app->name) == 0) return true;
    return validator_is_file_callback(text, error, app->name_check);
}

/* Save: ask for a name, suggesting the first free "Chip_N". */
static void ask_name(App* app, bool export_next) {
    if(!app->phrase_count) return;
    app->export_next = export_next;
    app->new_name[0] = 0;
    Storage* st = furi_record_open(RECORD_STORAGE);
    FuriString* path = furi_string_alloc();
    for(uint32_t n = 1; n < 1000; n++) {
        snprintf(app->name, sizeof(app->name), "Chip_%lu", n);
        saved_path(app, path);
        if(!storage_common_exists(st, furi_string_get_cstr(path))) break;
    }
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);
    text_input_set_header_text(app->name_input, "Name this chip");
    /* set each time: this is what puts the cursor after the suggestion and lets typing replace it */
    text_input_set_result_callback(app->name_input, on_name_done, app, app->name, NAME_LEN, true);
    view_dispatcher_switch_to_view(app->vd, ViewName);
    app->current = ViewName;
}

/* Writes the chip in memory. Never overwrites: the file must not exist yet. A partly written file
 * (card full or pulled out) is removed. */
static bool save_chip(App* app) {
    if(app->name[0] == '.') app->name[0] = '_'; /* the list hides dot files */
    Storage* st = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(st, SAVED_DIR);
    FuriString* path = furi_string_alloc();
    saved_path(app, path);
    File* f = storage_file_alloc(st);
    bool ok = false;
    if(storage_file_open(f, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_NEW)) {
        uint8_t h[CHIP_FILE_HEADER];
        const uint32_t n = chip_file_bytes(app->chip_nbits);
        const uint32_t hn = chip_file_header(
            h,
            app->chip_bits,
            app->chip_nbits,
            app->chip_quality,
            app->has_id ? app->chip_id : NULL);
        ok = storage_file_write(f, h, hn) == hn && storage_file_write(f, app->chip_bits, n) == n &&
             storage_file_sync(f);
        ok = storage_file_close(f) && ok;
        if(!ok) storage_common_remove(st, furi_string_get_cstr(path));
    } else
        storage_file_close(f);
    storage_file_free(f);
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);
    FURI_LOG_I(TAG, "save %s: %s", app->name, ok ? "ok" : "failed");
    return ok;
}

static void do_export(App* app);

static void do_save(App* app) {
    const bool ok = save_chip(app);
    if(ok) app->chip_saved = true;
    if(ok)
        furi_string_printf(
            app->text_buf,
            "Saved as\n%s%s",
            app->name,
            app->has_id ? "" : "\n(its ID wasn't read, so\nit can't be emulated)");
    else
        furi_string_set(app->text_buf, "Couldn't save the chip.\nCheck the SD card.");
    show_buf(app, true);
    if(!ok || !app->export_next)
        notification_message(app->notif, ok ? &sequence_success : &sequence_error);
    if(ok && app->export_next) do_export(app);
}

/* Loads a chip file. The whole file is checked first, so a damaged one leaves the chip in memory
 * as it was. */
static bool load_chip(App* app, const char* path) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    uint8_t buf[64];
    ChipFileInfo info;
    memset(&info, 0, sizeof(info));
    bool ok = storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(f, buf, CHIP_FILE_HEADER) == CHIP_FILE_HEADER &&
              chip_file_parse(buf, storage_file_size(f), &info);
    if(ok) {
        uint32_t crc = chip_file_crc(0, buf, 8);
        size_t n;
        storage_file_seek(f, CHIP_FILE_CRC_FROM, true);
        while((n = storage_file_read(f, buf, sizeof(buf))))
            crc = chip_file_crc(crc, buf, n);
        const uint32_t bytes = chip_file_bytes(info.nbits);
        ok = crc == info.crc && storage_file_seek(f, info.header, true);
        if(ok) {
            memset(app->chip_bits, 0, sizeof(app->chip_bits));
            app->phrase_count = 0; /* until the new bits are decoded */
            ok = storage_file_read(f, app->chip_bits, bytes) == bytes;
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    if(!ok) return false;
    app->chip_nbits = info.nbits;
    app->chip_quality = info.quality;
    app->has_id = info.has_id;
    memcpy(app->chip_id, info.id, sizeof(app->chip_id));
    app->phrase_count = d6_find_phrases(app->chip_bits, info.nbits, app->phrases, D6_MAX_PHRASES);
    app->last_phrase = 0;
    app->chip_from_file = app->chip_saved = true;
    app->saved_started = false;
    app->classic_nbits = 0; /* the next scan starts afresh, with its first phrase */
    return true;
}

/* Forget the list (its names and rows take a few KB), e.g. before a scan. */
static void list_clear(App* app) {
    submenu_reset(app->list);
    free(app->list_names);
    app->list_names = NULL;
    app->list_count = 0;
}

/* A saved chip's page: its name, with Play, Emulate and More. */
static void open_saved(App* app, const char* name) {
    strlcpy(app->name, name, sizeof(app->name));
    FuriString* path = furi_string_alloc();
    saved_path(app, path);
    const bool ok = load_chip(app, furi_string_get_cstr(path));
    furi_string_free(path);
    FURI_LOG_I(TAG, "load %s: %s, %lu phrases", name, ok ? "ok" : "failed", app->phrase_count);
    app->page_saved = true;
    if(ok)
        furi_string_printf(
            app->text_buf,
            "%s\n\n%lu phrase%s",
            name,
            app->phrase_count,
            app->phrase_count == 1 ? "" : "s");
    else {
        app->phrase_count = 0; /* so Play does nothing */
        app->chip_saved = false; /* name isn't the chip in memory's any more */
        furi_string_printf(
            app->text_buf, "%s\n\nThis file is damaged or\nisn't a saved chip.", name);
    }
    start_set(app->start, app->phrase_count > 0, app->prefs.mode);
    show_buf(app, true);
}

static void on_more_select(void* ctx, uint32_t event) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->vd, event);
}

static void open_more(App* app) {
    submenu_reset(app->more);
    submenu_set_header(app->more, app->chip_saved || app->page_saved ? app->name : "Scanned chip");
    if(!app->page_saved) {
        if(!app->chip_saved) submenu_add_item(app->more, "Save", EventSave, on_more_select, app);
        submenu_add_item(app->more, "Replay", EventReplay, on_more_select, app);
    }
    if(app->phrase_count) { /* the WAVs are named after the chip, so it needs a name first */
        if(app->chip_saved)
            submenu_add_item(app->more, "Export as WAV", EventExport, on_more_select, app);
        else
            submenu_add_item(app->more, "Save & export WAV", EventSaveExport, on_more_select, app);
    }
    if(app->page_saved) {
        submenu_add_item(app->more, "Rename", EventRename, on_more_select, app);
        submenu_add_item(app->more, "Delete", EventDeleteSaved, on_more_select, app);
    }
    view_dispatcher_switch_to_view(app->vd, ViewMore);
    app->current = ViewMore;
}

static void on_list_select(void* ctx, uint32_t index) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->vd, EventOpenSaved + index);
}

/* Insertion sort: qsort isn't available to apps. */
static void sort_names(char (*names)[LIST_NAME], uint32_t count) {
    char key[LIST_NAME];
    for(uint32_t i = 1; i < count; i++) {
        memcpy(key, names[i], LIST_NAME);
        uint32_t k = i;
        for(; k > 0 && strcasecmp(names[k - 1], key) > 0; k--)
            memcpy(names[k], names[k - 1], LIST_NAME);
        memcpy(names[k], key, LIST_NAME);
    }
}

/* Fills the list of saved chips, by name, with the one called app->name selected. */
static void list_load(App* app) {
    list_clear(app);
    app->list_names = malloc(LIST_MAX * LIST_NAME);
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* d = storage_file_alloc(st);
    if(storage_dir_open(d, SAVED_DIR)) {
        FileInfo info;
        char file[LIST_NAME + 8];
        while(app->list_count < LIST_MAX && storage_dir_read(d, &info, file, sizeof(file))) {
            const size_t n = strlen(file), e = strlen(SAVED_EXT);
            if(file_info_is_dir(&info) || file[0] == '.' || n <= e || n - e >= LIST_NAME ||
               strcasecmp(file + n - e, SAVED_EXT) != 0)
                continue;
            file[n - e] = 0;
            strlcpy(app->list_names[app->list_count++], file, LIST_NAME);
        }
    }
    storage_dir_close(d);
    storage_file_free(d);
    furi_record_close(RECORD_STORAGE);
    if(!app->list_count) {
        list_clear(app);
        return;
    }
    app->list_names = realloc(app->list_names, app->list_count * LIST_NAME);
    sort_names(app->list_names, app->list_count);
    submenu_set_header(app->list, "Saved chips");
    for(uint32_t i = 0; i < app->list_count; i++)
        submenu_add_item(app->list, app->list_names[i], i, on_list_select, app);
    for(uint32_t i = 0; i < app->list_count; i++)
        if(!strcmp(app->list_names[i], app->name)) submenu_set_selected_item(app->list, i);
}

static void open_list(App* app) {
    list_load(app);
    if(!app->list_count) {
        app->page_saved = app->offer_save = false;
        show(app, "No saved chips yet.\nScan a chip, then pick\nMore and Save.", true);
        return;
    }
    view_dispatcher_switch_to_view(app->vd, ViewList);
    app->current = ViewList;
}

static void ask_rename(App* app) {
    strlcpy(app->new_name, app->name, sizeof(app->new_name));
    text_input_set_header_text(app->name_input, "Rename this chip");
    text_input_set_result_callback(
        app->name_input,
        on_name_done,
        app,
        app->new_name,
        strlen(app->name) < NAME_LEN ? NAME_LEN : LIST_NAME,
        false);
    view_dispatcher_switch_to_view(app->vd, ViewName);
    app->current = ViewName;
}

/* Renames the saved chip's file. Its WAV files keep their names. If only upper and lower case change,
 * it goes by way of a temporary name, since the card sees both names as the same file. */
static void do_rename(App* app) {
    if(app->new_name[0] == '.') app->new_name[0] = '_'; /* the list hides dot files */
    bool ok = true;
    if(strcmp(app->new_name, app->name) != 0) {
        const char* tmp = SAVED_DIR "/.rename.tmp";
        Storage* st = furi_record_open(RECORD_STORAGE);
        FuriString* from = furi_string_alloc();
        FuriString* to = furi_string_alloc_printf(SAVED_DIR "/%s" SAVED_EXT, app->new_name);
        saved_path(app, from);
        const char *old = furi_string_get_cstr(from), *new = furi_string_get_cstr(to);
        if(strcasecmp(app->new_name, app->name) != 0)
            ok = !storage_common_exists(st, new) && storage_common_rename(st, old, new) == FSE_OK;
        else {
            ok = !storage_common_exists(st, tmp) && storage_common_rename(st, old, tmp) == FSE_OK;
            if(ok && storage_common_rename(st, tmp, new) != FSE_OK) {
                storage_common_rename(st, tmp, old);
                ok = false;
            }
        }
        furi_string_free(from);
        furi_string_free(to);
        furi_record_close(RECORD_STORAGE);
        FURI_LOG_I(TAG, "rename %s to %s: %s", app->name, app->new_name, ok ? "ok" : "failed");
        if(ok) {
            strlcpy(app->name, app->new_name, sizeof(app->name));
            if(app->list_count) list_load(app); /* Back goes there */
        }
    }
    app->new_name[0] = 0;
    if(ok)
        furi_string_printf(
            app->text_buf,
            "%s\n\n%lu phrase%s",
            app->name,
            app->phrase_count,
            app->phrase_count == 1 ? "" : "s");
    else
        furi_string_set(app->text_buf, "Couldn't rename it.\nCheck the SD card.");
    show_buf(app, true);
    notification_message(app->notif, ok ? &sequence_success : &sequence_error);
}

static void do_play_saved(App* app) {
    if(!app->phrase_count) return;
    const uint32_t next = app->saved_started ? (app->last_phrase + 1) % app->phrase_count : 0;
    app->saved_started = true;
    stop_watch_begin(app);
    if(app->prefs.mode == 0)
        play_phrases(app, 0, app->phrase_count);
    else
        play_phrases(app, next, 1);
    stop_watch_end(app);
}

/* Asks the question in text_buf. */
static bool confirm(App* app, const char* yes) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogMessage* m = dialog_message_alloc();
    dialog_message_set_text(
        m, furi_string_get_cstr(app->text_buf), 64, 26, AlignCenter, AlignCenter);
    dialog_message_set_buttons(m, "Cancel", NULL, yes);
    const bool ok = dialog_message_show(dialogs, m) == DialogMessageButtonRight;
    dialog_message_free(m);
    furi_record_close(RECORD_DIALOGS);
    return ok;
}

static void delete_saved(App* app) {
    furi_string_printf(app->text_buf, "Delete this saved chip?\n%s", app->name);
    if(!confirm(app, "Delete")) return;
    FuriString* path = furi_string_alloc();
    saved_path(app, path);
    Storage* st = furi_record_open(RECORD_STORAGE);
    const bool ok = storage_common_remove(st, furi_string_get_cstr(path)) == FSE_OK;
    furi_record_close(RECORD_STORAGE);
    furi_string_free(path);
    FURI_LOG_I(TAG, "delete %s: %s", app->name, ok ? "ok" : "failed");
    if(!ok) {
        show(app, "Couldn't delete it.\nCheck the SD card.", true);
        return;
    }
    app->phrase_count = 0;
    app->chip_from_file = app->chip_saved = false;
    start_set(app->start, false, app->prefs.mode);
    open_list(app);
}

/* ---------------- WAV export ---------------- */

typedef struct {
    File* f;
    const volatile bool* stop;
} WavOut;

static bool wav_write(void* ctx, const void* data, uint32_t bytes) {
    WavOut* o = ctx;
    return !*o->stop && storage_file_write(o->f, data, bytes) == bytes;
}

static void wav_path(const App* app, FuriString* path, uint32_t phrase) {
    furi_string_printf(path, WAV_DIR "/%s_%lu.wav", app->name, phrase + 1);
}

/* Writes one phrase, in the Synthesis chosen in Settings. It goes to a temporary file first, so a
 * cancelled or failed export never leaves half a WAV or loses an earlier one. */
static bool export_phrase(App* app, Storage* st, uint32_t phrase, const char* path) {
    File* f = storage_file_alloc(st);
    WavOut out = {.f = f, .stop = &app->stop};
    bool ok = storage_file_open(f, WAV_TMP, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              wav_export(
                  app->chip_bits,
                  app->chip_nbits,
                  &app->phrases[phrase],
                  app->prefs.synth == 1,
                  wav_write,
                  &out) &&
              storage_file_sync(f);
    ok = storage_file_close(f) && ok;
    storage_file_free(f);
    if(ok && storage_common_exists(st, path)) ok = storage_common_remove(st, path) == FSE_OK;
    ok = ok && storage_common_rename(st, WAV_TMP, path) == FSE_OK;
    if(!ok) storage_common_remove(st, WAV_TMP);
    return ok;
}

/* Every phrase of the chip on screen, one file each. */
static void do_export(App* app) {
    if(!app->phrase_count) return;
    Storage* st = furi_record_open(RECORD_STORAGE);
    FuriString* path = furi_string_alloc();
    bool exists = false;
    for(uint32_t i = 0; i < app->phrase_count && !exists; i++) {
        wav_path(app, path, i);
        exists = storage_common_exists(st, furi_string_get_cstr(path));
    }
    furi_string_printf(app->text_buf, "Replace the WAV files of\n%s?", app->name);
    if(!exists || confirm(app, "Replace")) {
        storage_simply_mkdir(st, WAV_DIR);
        stop_watch_begin(app);
        uint32_t done = 0;
        for(; done < app->phrase_count; done++) {
            furi_string_printf(
                app->text_buf, "Exporting phrase %lu of %lu...", done + 1, app->phrase_count);
            show_buf(app, false);
            wav_path(app, path, done);
            if(!export_phrase(app, st, done, furi_string_get_cstr(path))) break;
        }
        stop_watch_end(app);
        const bool ok = done == app->phrase_count;
        FURI_LOG_I(TAG, "export %s: %lu of %lu", app->name, done, app->phrase_count);
        if(ok)
            furi_string_printf(
                app->text_buf,
                "Exported %lu WAV file%s:\n%s_1.wav...\nin apps_data/\ncommtech_probe/wav",
                done,
                done == 1 ? "" : "s",
                app->name);
        else
            furi_string_printf(
                app->text_buf,
                "%s\n%lu of %lu phrases exported.",
                app->stop ? "Stopped." : "Couldn't write the file.\nCheck the SD card.",
                done,
                app->phrase_count);
        show_buf(app, true);
        if(ok || !app->stop)
            notification_message(app->notif, ok ? &sequence_success : &sequence_error);
    }
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);
}

/* ---------------- emulate ---------------- */

/* Pretends to be the chip in memory (just scanned, or a saved one) on the original CommTech reader
 * until the reader has read it once, then goes silent, which is like taking the chip away: the reader plays one phrase, and the next
 * one when the chip comes back, i.e. at the next press. While the reader refuses, each poll gets
 * another load strength, since which one works depends on the position. One line per press goes to
 * emulate.log. */
#define EMULATE_MS 30000

static void do_emulate(App* app) {
    if(!app->phrase_count) return;
    if(!app->has_id) {
        show(
            app,
            app->page_saved ?
                "Saved without its ID, which\nthe reader asks for first.\nScan the chip again and\nsave it to emulate it." :
                "This chip's ID wasn't read,\nand the reader asks for it\nfirst. Scan it again to\nemulate it.",
            true);
        return;
    }
    const char* name = app->chip_saved ? app->name : "Scanned chip";
    bool character;
    art_view_emulating(app->art, chip_name(app, &character));
    show_art(app, ArtEmulate);
    stop_watch_begin(app);
    scan_light(app, true);
    furi_delay_ms(100); /* let the screen finish drawing */
    const char* error = cp_answer_open();
    uint32_t heard = 0, partial = 0;
    bool sent = false;
    const uint32_t start = furi_get_tick();
    if(!error) {
        const CpAnswerChip chip = {app->chip_id, app->chip_bits, app->chip_nbits};
#ifdef CP_ANSWER_TEST
        const uint32_t good = cp_answer_self_test(&chip, app->load);
        furi_delay_ms(2000); /* time to start following the log over USB */
        FURI_LOG_I(TAG, "self-test: %lu of %d", good, CP_ANSWER_SLOTS);
#endif
        while(!sent && !app->stop && furi_get_tick() - start < EMULATE_MS) {
            CpAnswer a;
            cp_answer_poll(&chip, app->load, 300, &a);
            if(a.dips < CP_ID_BURST) continue;
            heard++;
            art_view_hold(
                app->art); /* from now on only between polls, where it can't get in the way */
            sent = a.dips >= CP_ANSWER_SLOTS;
            if(sent) break;
            if(a.dips > CP_ID_BURST + 100)
                partial++; /* the right load, but the Flipper was moved: keep it */
            else
                app->load = (app->load + 1) % CP_ANSWER_VARIANTS;
            art_view_step(app->art);
            furi_delay_ms(60); /* the next poll is 125 ms away */
        }
        cp_answer_close(); /* silent from here on */
    }
    const uint32_t ms = furi_get_tick() - start;
    scan_light(app, false);
    if(sent) vibrate(app);

    FuriString* line = furi_string_alloc_printf(
        "t=%lu %s: %s after %lu ms, polls=%lu partial=%lu load=%lu\n",
        furi_get_tick() / 1000,
        name,
        error     ? error :
        sent      ? "sent" :
        app->stop ? "stopped" :
                    "not sent",
        ms,
        heard,
        partial,
        app->load);
    log_line(APP_DATA_PATH("emulate.log"), line);
    furi_string_free(line);

    if(error)
        show(app, error, true);
    else if(sent) {
        furi_string_printf(
            app->text_buf, "%s\n\nSent to the reader.\nEmulate: the next phrase.", name);
        show_buf(app, true);
    } else if(app->stop)
        show(app, "Stopped.", true);
    else
        show(
            app,
            heard ?
                "The reader didn't take it.\nMove the Flipper a little\nand try again." :
                "No CommTech reader found.\nTake the chip away and hold\nthe Flipper on the reader.\nIs it switched on?",
            true);
    if(!sent && !app->stop) notification_message(app->notif, &sequence_error);
    stop_watch_end(app);
}

/* ---------------- navigation ---------------- */

static void go_start(App* app) {
    Splash* splash = app->splash;
    start_set(app->start, app->phrase_count > 0, app->prefs.mode);
    view_dispatcher_switch_to_view(app->vd, ViewStart);
    app->current = ViewStart;
    if(splash) { /* shown once: give back its 16 KB */
        app->splash = NULL;
        view_dispatcher_remove_view(app->vd, ViewSplash);
        splash_free(splash);
    }
}

static void open_settings(App* app) {
    variable_item_list_reset(
        app->settings_list); /* the mode may have changed on the start screen */
    settings_build(app);
    view_dispatcher_switch_to_view(app->vd, ViewSettings);
    app->current = ViewSettings;
}

/* Picking a mode on the start screen remembers it (same as Settings -> Playback) and scans. */
static void start_mode(App* app, uint8_t mode) {
    if(app->prefs.mode != mode) {
        app->prefs.mode = mode;
        app->last_phrase = 0;
        app->classic_nbits = 0; /* forget the chip too, so Classic starts with its first phrase */
        prefs_save(app);
    }
    do_play(app);
}

static bool on_custom_event(void* ctx, uint32_t event) {
    App* app = ctx;
    if(app->current == ViewMore &&
       event != EventMore) { /* picked there: back to the chip's page */
        view_dispatcher_switch_to_view(app->vd, ViewPlay);
        app->current = ViewPlay;
    }
    if(event == EventScan)
        do_play(app);
    else if(event == EventReplay)
        do_replay(app);
    else if(event == EventSplashDone)
        go_start(app);
    else if(event == EventStartToy)
        start_mode(app, 1);
    else if(event == EventStartAll)
        start_mode(app, 0);
    else if(event == EventStartReplay)
        do_replay(app);
    else if(event == EventStartSettings)
        open_settings(app);
    else if(event == EventSave)
        ask_name(app, false);
    else if(event == EventSaveExport)
        ask_name(app, true);
    else if(event == EventSaveNamed)
        do_save(app);
    else if(event == EventStartSaved)
        open_list(app);
    else if(event == EventPlaySaved)
        do_play_saved(app);
    else if(event == EventDeleteSaved)
        delete_saved(app);
    else if(event == EventRename)
        ask_rename(app);
    else if(event == EventRenamed)
        do_rename(app);
    else if(event == EventExport)
        do_export(app);
    else if(event == EventMore)
        open_more(app);
    else if(event == EventEmulate)
        do_emulate(app);
    else if(event >= EventOpenSaved && event < EventOpenSaved + app->list_count)
        open_saved(app, app->list_names[event - EventOpenSaved]);
    return true;
}

/* The splash's timer and the start screen's input run outside the dispatcher's own flow, and a
 * scan blocks for seconds: hand both to the dispatcher as custom events. */
static void on_splash_done(void* ctx) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->vd, EventSplashDone);
}

static void on_start_select(void* ctx, StartItem item) {
    App* app = ctx;
    static const uint32_t ev[] = {
        [StartToy] = EventStartToy,
        [StartAll] = EventStartAll,
        [StartReplay] = EventStartReplay,
        [StartSaved] = EventStartSaved,
        [StartSettings] = EventStartSettings,
    };
    view_dispatcher_send_custom_event(app->vd, ev[item]);
}

static void on_art_scan(void* ctx) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->vd, EventScan);
}

static uint32_t back_to_play(void* ctx) {
    UNUSED(ctx);
    return ViewPlay;
}

static uint32_t exit_app(void* ctx) {
    UNUSED(ctx);
    return VIEW_NONE;
}

int32_t commtech_probe_app(void* p) {
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    prefs_load(app);
    app->text_buf = furi_string_alloc();
    app->notif = furi_record_open(RECORD_NOTIFICATION);

    Gui* gui = furi_record_open(RECORD_GUI);
    app->vd = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->vd, gui, ViewDispatcherTypeFullscreen);

    app->start = start_alloc(on_start_select, app);
    view_set_previous_callback(start_get_view(app->start), exit_app);
    view_dispatcher_add_view(app->vd, ViewStart, start_get_view(app->start));

    app->settings_list = variable_item_list_alloc();
    settings_build(app);
    view_set_previous_callback(variable_item_list_get_view(app->settings_list), back_to_menu);
    view_dispatcher_add_view(
        app->vd, ViewSettings, variable_item_list_get_view(app->settings_list));

    app->page = page_view_alloc(on_play_button, app);
    view_set_previous_callback(page_view_get_view(app->page), back_to_menu);
    view_dispatcher_add_view(app->vd, ViewPlay, page_view_get_view(app->page));

    app->art = art_view_alloc(on_art_scan, app);
    view_set_previous_callback(art_view_get_view(app->art), back_to_menu);
    view_dispatcher_add_view(app->vd, ViewArt, art_view_get_view(app->art));

    app->list = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->list), back_to_menu);
    view_dispatcher_add_view(app->vd, ViewList, submenu_get_view(app->list));

    app->more = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->more), back_to_play);
    view_dispatcher_add_view(app->vd, ViewMore, submenu_get_view(app->more));

    app->name_input = text_input_alloc();
    app->name_check = validator_is_file_alloc_init(SAVED_DIR, SAVED_EXT, "");
    text_input_set_validator(app->name_input, on_name_check, app);
    view_set_previous_callback(text_input_get_view(app->name_input), back_to_play);
    view_dispatcher_add_view(app->vd, ViewName, text_input_get_view(app->name_input));
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_custom_event_callback(app->vd, on_custom_event);

    /* USB launch arguments, for testing without touching the Flipper: "play" scans at once, "saved
     * NAME" opens a saved chip, "asscan NAME" loads one as if just scanned. They skip the splash. */
    if(p && *(const char*)p)
        go_start(app);
    else { /* last, so its memory leaves no hole when it's freed */
        app->splash = splash_alloc(on_splash_done, app);
        view_set_previous_callback(splash_get_view(app->splash), exit_app);
        view_dispatcher_add_view(app->vd, ViewSplash, splash_get_view(app->splash));
        view_dispatcher_switch_to_view(app->vd, ViewSplash);
    }
    if(p && strcmp((const char*)p, "play") == 0) do_play(app);
    if(p && strncmp((const char*)p, "saved ", 6) == 0) open_saved(app, (const char*)p + 6);
    if(p && strncmp((const char*)p, "asscan ", 7) == 0) {
        open_saved(app, (const char*)p + 7);
        app->page_saved = app->chip_from_file = app->chip_saved = false;
        app->offer_save = true;
        show(app, "Test chip loaded.", true);
    }
    view_dispatcher_run(app->vd);

    if(app->splash) { /* Back during the splash */
        view_dispatcher_remove_view(app->vd, ViewSplash);
        splash_free(app->splash);
    }
    view_dispatcher_remove_view(app->vd, ViewStart);
    view_dispatcher_remove_view(app->vd, ViewSettings);
    view_dispatcher_remove_view(app->vd, ViewPlay);
    view_dispatcher_remove_view(app->vd, ViewArt);
    art_view_free(app->art);
    view_dispatcher_remove_view(app->vd, ViewList);
    list_clear(app);
    submenu_free(app->list);
    view_dispatcher_remove_view(app->vd, ViewMore);
    submenu_free(app->more);
    view_dispatcher_remove_view(app->vd, ViewName);
    text_input_free(app->name_input);
    validator_is_file_free(app->name_check);
    page_view_free(app->page);
    start_free(app->start);
    variable_item_list_free(app->settings_list);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_string_free(app->text_buf);
    free(app);
    return 0;
}
