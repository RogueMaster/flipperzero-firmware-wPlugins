// Spool Reader for Bambu: hold the Flipper against a Bambu Lab filament spool's RFID tag and
// it shows the filament type and color, with print and drying settings.
//
// How it works: the tag is a MIFARE Classic 1K whose sector keys are derived from its UID
// (HKDF-SHA256, see bambu_kdf.c). We read the UID, derive the keys on the Flipper, read the
// data blocks, and look the material + color code up in a catalog generated from Bambu
// Studio's filaments_color_codes.json (filament_db.h). Layout per RFID-Tag-Guide's
// BambuLabRfid.md.

#include <furi.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <input/input.h>
#include <notification/notification_messages.h>

#include <nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_classic/mf_classic_poller_sync.h>

#include <string.h>
#include <stdio.h>

#include "bambu_kdf.h"
#include "filament_db.h"

#define TAG "BambuSpool"

typedef enum {
    StateScanning,
    StateReading,
    StateResult,
    StateError,
} AppState;

typedef enum {
    WorkerFlagScan = (1 << 0),
    WorkerFlagTagFound = (1 << 1),
    WorkerFlagExit = (1 << 2),
} WorkerFlag;

#define WORKER_FLAGS_ALL (WorkerFlagScan | WorkerFlagTagFound | WorkerFlagExit)

typedef struct {
    char type[24]; // "PLA Basic"
    char color_name[40]; // "Pumpkin Orange" or "~Orange" when not in catalog
    bool in_catalog;
    uint32_t rgba;
    uint32_t rgba2; // second color of dual-color spools
    bool has_second_color;
    char material_id[9]; // GFA00
    char variant_id[9]; // A00-A0
    uint16_t weight_g;
    uint16_t diameter_x100; // 175 = 1.75 mm
    uint16_t hotend_min, hotend_max, bed_temp;
    uint16_t dry_temp, dry_hours;
    uint16_t length_m;
    char production[20]; // 2024_08_15_09_44
    uint8_t uid[4];
} SpoolInfo;

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* input_queue;
    NotificationApp* notifications;
    FuriMutex* mutex;
    FuriThread* worker;
    Nfc* nfc;
    NfcPoller* poller; // only touched by the worker thread and the poller callback

    // Shared with the draw callback, guarded by mutex
    AppState state;
    uint8_t page;
    SpoolInfo info;
    char error[64];

    // Written by poller callback before signalling WorkerFlagTagFound
    uint8_t found_uid[10];
    uint8_t found_uid_len;
} App;

// ---------------------------------------------------------------- parsing helpers

static void copy_tag_string(char* dst, size_t dst_size, const uint8_t* src, size_t len) {
    size_t n = 0;
    for(size_t i = 0; i < len && n + 1 < dst_size; i++) {
        uint8_t c = src[i];
        if(c == 0) break;
        dst[n++] = (c >= 0x20 && c < 0x7f) ? (char)c : '?';
    }
    dst[n] = '\0';
    while(n > 0 && dst[n - 1] == ' ')
        dst[--n] = '\0';
}

static uint16_t le16(const uint8_t* p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static float le_float(const uint8_t* p) {
    float f;
    memcpy(&f, p, sizeof(f));
    return f;
}

static const BambuFilament*
    catalog_lookup(const char* material_id, const char* variant_id, uint32_t rgba) {
    const char* dash = strchr(variant_id, '-');
    const char* code = dash ? dash + 1 : "";
    // 1. Exact material + color code (the variant ID suffix), e.g. GFA00 + A0
    for(size_t i = 0; i < BAMBU_FILAMENT_COUNT; i++) {
        const BambuFilament* f = &bambu_filaments[i];
        if(strcmp(f->material_id, material_id) == 0 && strcmp(f->color_code, code) == 0) return f;
    }
    // 2. Same material with the same RGBA (older tags with a renamed color code)
    for(size_t i = 0; i < BAMBU_FILAMENT_COUNT; i++) {
        const BambuFilament* f = &bambu_filaments[i];
        if(strcmp(f->material_id, material_id) == 0 && f->rgba == rgba) return f;
    }
    return NULL;
}

typedef struct {
    const char* name;
    uint8_t r, g, b;
} BasicColor;

static const BasicColor basic_colors[] = {
    {"Black", 0, 0, 0},
    {"White", 255, 255, 255},
    {"Gray", 128, 128, 128},
    {"Light Gray", 200, 200, 200},
    {"Dark Gray", 64, 64, 64},
    {"Red", 220, 30, 30},
    {"Dark Red", 128, 0, 0},
    {"Orange", 255, 128, 0},
    {"Yellow", 250, 220, 0},
    {"Beige", 230, 210, 170},
    {"Brown", 120, 70, 30},
    {"Green", 30, 170, 60},
    {"Dark Green", 0, 90, 40},
    {"Lime", 160, 220, 40},
    {"Cyan", 0, 180, 220},
    {"Teal", 0, 128, 128},
    {"Blue", 20, 70, 200},
    {"Navy", 0, 30, 90},
    {"Light Blue", 140, 190, 240},
    {"Purple", 120, 50, 170},
    {"Pink", 240, 130, 180},
    {"Magenta", 220, 0, 140},
    {"Gold", 200, 160, 50},
    {"Silver", 170, 170, 175},
};

static const char* nearest_color_name(uint32_t rgba) {
    int r = (rgba >> 24) & 0xff, g = (rgba >> 16) & 0xff, b = (rgba >> 8) & 0xff;
    const char* best = "?";
    long best_d = -1;
    for(size_t i = 0; i < COUNT_OF(basic_colors); i++) {
        long dr = r - basic_colors[i].r, dg = g - basic_colors[i].g, db = b - basic_colors[i].b;
        // weighted ("redmean"-ish) distance is plenty for a name hint
        long d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
        if(best_d < 0 || d < best_d) {
            best_d = d;
            best = basic_colors[i].name;
        }
    }
    return best;
}

// ---------------------------------------------------------------- NFC worker

static NfcCommand detect_callback(NfcGenericEvent event, void* context) {
    App* app = context;
    const Iso14443_3aPollerEvent* ev = event.event_data;
    if(ev->type == Iso14443_3aPollerEventTypeReady) {
        const Iso14443_3aData* data = (const Iso14443_3aData*)nfc_poller_get_data(app->poller);
        size_t len = data->uid_len > sizeof(app->found_uid) ? sizeof(app->found_uid) :
                                                              data->uid_len;
        memcpy(app->found_uid, data->uid, len);
        app->found_uid_len = (uint8_t)len;
        furi_thread_flags_set(furi_thread_get_id(app->worker), WorkerFlagTagFound);
        return NfcCommandStop;
    }
    return NfcCommandContinue; // no card yet, keep polling
}

static bool read_block(App* app, uint8_t keys[][BAMBU_KEY_SIZE], uint8_t block, uint8_t* out) {
    MfClassicKey key;
    memcpy(key.data, keys[block / 4], BAMBU_KEY_SIZE);
    MfClassicBlock data;
    for(int attempt = 0; attempt < 3; attempt++) {
        MfClassicError err =
            mf_classic_poller_sync_read_block(app->nfc, block, &key, MfClassicKeyTypeA, &data);
        if(err == MfClassicErrorNone) {
            memcpy(out, data.data, MF_CLASSIC_BLOCK_SIZE);
            return true;
        }
        FURI_LOG_D(TAG, "block %u attempt %d error %d", block, attempt, err);
        if(err == MfClassicErrorAuth) return false; // wrong key: retrying won't help
        furi_delay_ms(30);
    }
    return false;
}

static void set_error(App* app, const char* msg) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    strlcpy(app->error, msg, sizeof(app->error));
    app->state = StateError;
    furi_mutex_release(app->mutex);
    notification_message(app->notifications, &sequence_error);
}

static void read_spool(App* app) {
    if(app->found_uid_len != 4) {
        set_error(app, "Not a Bambu spool tag\n(UID isn't 4 bytes)");
        return;
    }

    uint8_t keys[BAMBU_SECTOR_COUNT][BAMBU_KEY_SIZE];
    bambu_derive_keys(app->found_uid, 4, keys);

    static const uint8_t wanted[] = {1, 2, 4, 5, 6, 12, 14, 16};
    uint8_t blocks[17][MF_CLASSIC_BLOCK_SIZE];
    bool ok[17] = {0};
    memset(blocks, 0, sizeof(blocks));
    for(size_t i = 0; i < COUNT_OF(wanted); i++) {
        uint8_t b = wanted[i];
        ok[b] = read_block(app, keys, b, blocks[b]);
        if(b == 1 && !ok[b]) {
            set_error(
                app, "Couldn't unlock tag.\nNot a Bambu spool, or\nit moved away. Try again.");
            return;
        }
    }
    if(!ok[2] || !ok[4] || !ok[5]) {
        set_error(app, "Read interrupted.\nHold still and try again.");
        return;
    }

    SpoolInfo info;
    memset(&info, 0, sizeof(info));
    memcpy(info.uid, app->found_uid, 4);
    copy_tag_string(info.variant_id, sizeof(info.variant_id), &blocks[1][0], 8);
    copy_tag_string(info.material_id, sizeof(info.material_id), &blocks[1][8], 8);

    const uint8_t* b5 = blocks[5];
    info.rgba = (uint32_t)b5[0] << 24 | (uint32_t)b5[1] << 16 | (uint32_t)b5[2] << 8 | b5[3];
    info.weight_g = le16(&b5[4]);
    float dia = le_float(&b5[8]);
    info.diameter_x100 = (dia > 0.5f && dia < 5.0f) ? (uint16_t)(dia * 100.0f + 0.5f) : 0;

    if(ok[6]) {
        const uint8_t* b6 = blocks[6];
        info.dry_temp = le16(&b6[0]);
        info.dry_hours = le16(&b6[2]);
        info.bed_temp = le16(&b6[6]);
        info.hotend_max = le16(&b6[8]);
        info.hotend_min = le16(&b6[10]);
    }
    if(ok[12]) {
        copy_tag_string(info.production, sizeof(info.production), blocks[12], 16);
        // "2026_08_07_18_35" -> "2026-08-07 18:35"
        if(strlen(info.production) == 16) {
            char* d = info.production;
            d[4] = '-';
            d[7] = '-';
            d[10] = ' ';
            d[13] = ':';
        }
    }
    if(ok[14]) info.length_m = le16(&blocks[14][4]);
    if(ok[16] && blocks[16][0] == 0x02 && blocks[16][1] == 0x00 && le16(&blocks[16][2]) == 2) {
        const uint8_t* c = &blocks[16][4];
        info.rgba2 = (uint32_t)c[3] << 24 | (uint32_t)c[2] << 16 | (uint32_t)c[1] << 8 | c[0];
        info.has_second_color = true;
    }

    const BambuFilament* f = catalog_lookup(info.material_id, info.variant_id, info.rgba);
    if(f) {
        info.in_catalog = true;
        strlcpy(info.type, f->type, sizeof(info.type));
        strlcpy(info.color_name, f->color_name, sizeof(info.color_name));
    } else {
        // Not in the catalog (brand-new color?): fall back to what the tag itself says.
        copy_tag_string(info.type, sizeof(info.type), blocks[4], 16);
        if(info.type[0] == '\0') copy_tag_string(info.type, sizeof(info.type), blocks[2], 16);
        if(info.has_second_color) {
            snprintf(
                info.color_name,
                sizeof(info.color_name),
                "~%s / %s",
                nearest_color_name(info.rgba),
                nearest_color_name(info.rgba2));
        } else {
            snprintf(
                info.color_name, sizeof(info.color_name), "~%s", nearest_color_name(info.rgba));
        }
    }

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->info = info;
    app->page = 0;
    app->state = StateResult;
    furi_mutex_release(app->mutex);
    notification_message(app->notifications, &sequence_success);
}

static int32_t worker_thread(void* context) {
    App* app = context;
    while(true) {
        uint32_t flags = furi_thread_flags_wait(
            WorkerFlagScan | WorkerFlagExit, FuriFlagWaitAny, FuriWaitForever);
        if(flags & WorkerFlagExit) break;

        // Wait for a card with a stoppable async poller.
        furi_thread_flags_clear(WorkerFlagTagFound);
        app->poller = nfc_poller_alloc(app->nfc, NfcProtocolIso14443_3a);
        nfc_poller_start(app->poller, detect_callback, app);
        notification_message(app->notifications, &sequence_blink_start_cyan);
        flags = furi_thread_flags_wait(
            WorkerFlagTagFound | WorkerFlagExit, FuriFlagWaitAny, FuriWaitForever);
        notification_message(app->notifications, &sequence_blink_stop);
        nfc_poller_stop(app->poller);
        nfc_poller_free(app->poller);
        app->poller = NULL;
        if(flags & WorkerFlagExit) break;

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->state = StateReading;
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);

        read_spool(app);
        view_port_update(app->view_port);
    }
    return 0;
}

// ---------------------------------------------------------------- drawing

// Draw text, wrapping at spaces onto further lines if it's wider than max_w. Returns next y.
static int draw_wrapped(
    Canvas* canvas,
    int x,
    int y,
    int max_w,
    int line_h,
    const char* text,
    int max_lines) {
    char line[48];
    const char* p = text;
    int lines = 0;
    while(*p && lines < max_lines) {
        size_t best = 0, n = 0;
        // grow the line word by word while it fits
        while(p[n]) {
            size_t next = n;
            while(p[next] == ' ')
                next++;
            while(p[next] && p[next] != ' ')
                next++;
            if(next >= sizeof(line)) break;
            memcpy(line, p, next);
            line[next] = '\0';
            if(canvas_string_width(canvas, line) > max_w && best > 0) break;
            best = next;
            n = next;
            if(canvas_string_width(canvas, line) > max_w) break;
        }
        if(best == 0) best = strlen(p) < sizeof(line) - 1 ? strlen(p) : sizeof(line) - 1;
        memcpy(line, p, best);
        line[best] = '\0';
        canvas_draw_str(canvas, x, y, line);
        y += line_h;
        lines++;
        p += best;
        while(*p == ' ')
            p++;
    }
    return y;
}

static void draw_callback(Canvas* canvas, void* context) {
    App* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    canvas_clear(canvas);
    char buf[48];

    switch(app->state) {
    case StateScanning:
        canvas_set_font(canvas, FontPrimary);
        // Title is just too wide for the bold font on some firmwares; drop to regular if so.
        if(canvas_string_width(canvas, "Spool Reader for Bambu") > 126)
            canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 4, AlignCenter, AlignTop, "Spool Reader for Bambu");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 24, AlignCenter, AlignTop, "Hold the Flipper's back");
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignTop, "against the spool's tag");
        canvas_draw_str_aligned(
            canvas, 64, 44, AlignCenter, AlignTop, "(center of the spool side)");
        break;

    case StateReading:
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 22, AlignCenter, AlignTop, "Reading tag...");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignTop, "Don't move");
        break;

    case StateError:
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 2, 11, "Read failed");
        canvas_set_font(canvas, FontSecondary);
        elements_multiline_text(canvas, 2, 24, app->error);
        elements_button_center(canvas, "Retry");
        break;

    case StateResult: {
        const SpoolInfo* s = &app->info;
        if(app->page == 0) {
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str(canvas, 1, 10, s->type);
            int y = draw_wrapped(canvas, 1, 22, 126, 11, s->color_name, 2);
            canvas_set_font(canvas, FontSecondary);
            if(s->has_second_color) {
                snprintf(
                    buf,
                    sizeof(buf),
                    "#%06lX + #%06lX",
                    (unsigned long)(s->rgba >> 8),
                    (unsigned long)(s->rgba2 >> 8));
            } else {
                snprintf(
                    buf, sizeof(buf), "#%06lX   %u g", (unsigned long)(s->rgba >> 8), s->weight_g);
            }
            canvas_draw_str(canvas, 1, y, buf);
            y += 10;
            if(s->hotend_max && y <= 54) {
                // Most tags leave bed temp at 0; show drying info there instead.
                // Try progressively shorter wording until it fits the 128px screen.
                for(int variant = 0; variant < 3; variant++) {
                    if(variant == 2) {
                        snprintf(buf, sizeof(buf), "Nozzle %u-%uC", s->hotend_min, s->hotend_max);
                    } else if(s->bed_temp) {
                        snprintf(
                            buf,
                            sizeof(buf),
                            variant == 0 ? "Nozzle %u-%uC  Bed %uC" : "Nozzle %u-%uC Bed %uC",
                            s->hotend_min,
                            s->hotend_max,
                            s->bed_temp);
                    } else {
                        snprintf(
                            buf,
                            sizeof(buf),
                            variant == 0 ? "Nozzle %u-%uC  Dry %uC/%uh" :
                                           "Nozzle %u-%uC Dry %uC %uh",
                            s->hotend_min,
                            s->hotend_max,
                            s->dry_temp,
                            s->dry_hours);
                    }
                    if(canvas_string_width(canvas, buf) <= 127) break;
                }
                canvas_draw_str(canvas, 1, y, buf);
            }
            elements_button_right(canvas, "More");
        } else {
            canvas_set_font(canvas, FontSecondary);
            int y = 8;
            snprintf(buf, sizeof(buf), "ID %s  %s", s->material_id, s->variant_id);
            canvas_draw_str(canvas, 1, y, buf);
            y += 9;
            snprintf(
                buf,
                sizeof(buf),
                "%u g  %u.%02u mm  %u m",
                s->weight_g,
                s->diameter_x100 / 100,
                s->diameter_x100 % 100,
                s->length_m);
            canvas_draw_str(canvas, 1, y, buf);
            y += 9;
            snprintf(buf, sizeof(buf), "Dry %uC for %u h", s->dry_temp, s->dry_hours);
            canvas_draw_str(canvas, 1, y, buf);
            y += 9;
            snprintf(buf, sizeof(buf), "Made %s", s->production);
            canvas_draw_str(canvas, 1, y, buf);
            y += 9;
            snprintf(
                buf,
                sizeof(buf),
                "UID %02X%02X%02X%02X%s",
                s->uid[0],
                s->uid[1],
                s->uid[2],
                s->uid[3],
                s->in_catalog ? "" : " (not in catalog)");
            canvas_draw_str(canvas, 1, y, buf);
            elements_button_left(canvas, "Back");
        }
        elements_button_center(canvas, "Scan");
        break;
    }
    }
    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* event, void* context) {
    FuriMessageQueue* queue = context;
    furi_message_queue_put(queue, event, FuriWaitForever);
}

// ---------------------------------------------------------------- app lifecycle

int32_t bambu_spool_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->nfc = nfc_alloc();
    app->state = StateScanning;

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app->input_queue);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    app->worker = furi_thread_alloc_ex("BambuSpoolWorker", 4096, worker_thread, app);
    furi_thread_start(app->worker);
    furi_thread_flags_set(furi_thread_get_id(app->worker), WorkerFlagScan);

    InputEvent event;
    bool running = true;
    while(running) {
        if(furi_message_queue_get(app->input_queue, &event, FuriWaitForever) != FuriStatusOk)
            continue;
        if(event.type != InputTypeShort && event.type != InputTypeRepeat) continue;

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        AppState state = app->state;
        bool rescan = false;
        if(event.key == InputKeyBack) {
            if(state == StateResult && app->page == 1) {
                app->page = 0;
            } else {
                running = false;
            }
        } else if(event.key == InputKeyOk && (state == StateResult || state == StateError)) {
            app->state = StateScanning;
            rescan = true;
        } else if(state == StateResult && event.key == InputKeyRight) {
            app->page = 1;
        } else if(state == StateResult && event.key == InputKeyLeft) {
            app->page = 0;
        }
        furi_mutex_release(app->mutex);

        if(rescan) furi_thread_flags_set(furi_thread_get_id(app->worker), WorkerFlagScan);
        view_port_update(app->view_port);
    }

    furi_thread_flags_set(furi_thread_get_id(app->worker), WorkerFlagExit);
    furi_thread_join(app->worker);
    furi_thread_free(app->worker);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);

    nfc_free(app->nfc);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->input_queue);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
