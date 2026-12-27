/*
 * IR Code Catcher
 *
 * The universal remote, plus a way to keep what it finds. It looks and works
 * like the firmware's universal remote: pick a remote, press a button, and it
 * sends every code for that button. When the device reacts, pause, step
 * through the codes, send any of them again, and hold OK to save the one that
 * worked into a remote you name, which the Infrared app can then use.
 *
 * The remote layouts, popup layout and icons follow the Flipper Zero firmware's
 * Infrared app (GPL-3.0).
 */

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/view_stack.h>
#include <gui/elements.h>
#include <gui/modules/submenu.h>
#include <gui/modules/button_panel.h>
#include <gui/modules/text_input.h>
#include <gui/modules/popup.h>
#include <gui/modules/loading.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <infrared.h>
#include <infrared_transmit.h>

#include <stdio.h>
#include <string.h>

#include "ir_catcher_icons.h"

#define ASSETS_DIR    EXT_PATH("infrared/assets")
#define SAVE_DIR      EXT_PATH("infrared")
#define MAX_TIMINGS   2048
#define NAME_SIZE     32
#define DELAY_DEFAULT 500
#define DELAY_STEP    50
#define DELAY_MAX     10000
#define POPUP_MS      1500
#define MAX_REMOTES   64

/* ---------------------------------------------------------------- remotes */

typedef void (*RemoteSetup)(ButtonPanel* panel, void* context);

#define MAX_PANEL_BUTTONS 8

typedef struct {
    const char* menu_label;
    const char* title; // suggested remote name when saving
    const char* file;
    const char* const* buttons; // panel item index -> button name in the file
    size_t button_count;
    RemoteSetup setup;
} Category;

static void panel_callback(void* context, uint32_t index, InputType type);

/* Layouts below match the firmware's universal remote scenes. */

static const char* const tv_buttons[] = {"Power", "Mute", "Vol_up", "Ch_next", "Vol_dn", "Ch_prev"};

static void setup_tv(ButtonPanel* p, void* ctx) {
    button_panel_reserve(p, 2, 3);
    button_panel_add_item(
        p, 0, 0, 0, 6, 16, &I_power_19x20, &I_power_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 4, 38, &I_power_text_24x5);
    button_panel_add_item(
        p, 1, 1, 0, 39, 16, &I_mute_19x20, &I_mute_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 39, 38, &I_mute_text_19x5);
    button_panel_add_icon(p, 0, 66, &I_ch_text_31x34);
    button_panel_add_icon(p, 35, 66, &I_vol_tv_text_29x34);
    button_panel_add_item(
        p, 2, 1, 1, 38, 53, &I_volup_24x21, &I_volup_hover_24x21, panel_callback, ctx);
    button_panel_add_item(
        p, 3, 0, 1, 3, 53, &I_ch_up_24x21, &I_ch_up_hover_24x21, panel_callback, ctx);
    button_panel_add_item(
        p, 4, 1, 2, 38, 91, &I_voldown_24x21, &I_voldown_hover_24x21, panel_callback, ctx);
    button_panel_add_item(
        p, 5, 0, 2, 3, 91, &I_ch_down_24x21, &I_ch_down_hover_24x21, panel_callback, ctx);
    button_panel_add_label(p, 25, 10, FontPrimary, "TV");
}

static const char* const audio_buttons[] =
    {"Power", "Mute", "Play", "Pause", "Prev", "Next", "Vol_dn", "Vol_up"};

static void setup_audio(ButtonPanel* p, void* ctx) {
    button_panel_reserve(p, 2, 4);
    button_panel_add_item(
        p, 0, 0, 0, 6, 13, &I_power_19x20, &I_power_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 4, 35, &I_power_text_24x5);
    button_panel_add_item(
        p, 1, 1, 0, 39, 13, &I_mute_19x20, &I_mute_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 39, 35, &I_mute_text_19x5);
    button_panel_add_item(
        p, 2, 0, 1, 6, 42, &I_play_19x20, &I_play_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 6, 64, &I_play_text_19x5);
    button_panel_add_item(
        p, 3, 0, 2, 6, 71, &I_pause_19x20, &I_pause_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 4, 93, &I_pause_text_23x5);
    button_panel_add_item(
        p, 4, 0, 3, 6, 101, &I_prev_19x20, &I_prev_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 6, 123, &I_prev_text_19x5);
    button_panel_add_item(
        p, 5, 1, 3, 39, 101, &I_next_19x20, &I_next_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 39, 123, &I_next_text_19x6);
    button_panel_add_item(
        p, 6, 1, 2, 37, 77, &I_voldown_24x21, &I_voldown_hover_24x21, panel_callback, ctx);
    button_panel_add_item(
        p, 7, 1, 1, 37, 43, &I_volup_24x21, &I_volup_hover_24x21, panel_callback, ctx);
    button_panel_add_label(p, 1, 10, FontPrimary, "Audio player");
    button_panel_add_icon(p, 34, 56, &I_vol_ac_text_30x30);
}

static const char* const projector_buttons[] = {"Power", "Mute", "Vol_up", "Vol_dn"};

static void setup_projector(ButtonPanel* p, void* ctx) {
    button_panel_reserve(p, 2, 3);
    button_panel_add_item(
        p, 0, 0, 0, 6, 23, &I_power_19x20, &I_power_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 4, 45, &I_power_text_24x5);
    button_panel_add_item(
        p, 1, 1, 0, 39, 23, &I_mute_19x20, &I_mute_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 39, 45, &I_mute_text_19x5);
    button_panel_add_item(
        p, 2, 0, 1, 20, 59, &I_volup_24x21, &I_volup_hover_24x21, panel_callback, ctx);
    button_panel_add_item(
        p, 3, 0, 2, 20, 93, &I_voldown_24x21, &I_voldown_hover_24x21, panel_callback, ctx);
    button_panel_add_label(p, 10, 11, FontPrimary, "Projector");
    button_panel_add_icon(p, 17, 72, &I_vol_ac_text_30x30);
}

static const char* const ac_buttons[] = {"Off", "Dh", "Cool_hi", "Heat_hi", "Cool_lo", "Heat_lo"};

static void setup_ac(ButtonPanel* p, void* ctx) {
    bool metric = furi_hal_rtc_get_locale_units() == FuriHalRtcLocaleUnitsMetric;
    const Icon* lo = metric ? &I_celsius_24x23 : &I_fahren_24x23;
    const Icon* lo_hover = metric ? &I_celsius_hover_24x23 : &I_fahren_hover_24x23;

    button_panel_reserve(p, 2, 3);
    button_panel_add_item(
        p, 0, 0, 0, 6, 15, &I_off_19x20, &I_off_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 10, 37, &I_off_text_12x5);
    button_panel_add_item(
        p, 1, 1, 0, 39, 15, &I_dry_19x20, &I_dry_hover_19x20, panel_callback, ctx);
    button_panel_add_icon(p, 41, 37, &I_dry_text_15x5);
    button_panel_add_item(
        p, 2, 0, 1, 3, 49, &I_max_24x23, &I_max_hover_24x23, panel_callback, ctx);
    button_panel_add_item(
        p, 3, 1, 1, 37, 49, &I_max_24x23, &I_max_hover_24x23, panel_callback, ctx);
    button_panel_add_item(p, 4, 0, 2, 3, 100, lo, lo_hover, panel_callback, ctx);
    button_panel_add_item(p, 5, 1, 2, 37, 100, lo, lo_hover, panel_callback, ctx);
    button_panel_add_icon(p, 0, 60, &I_cool_30x51);
    button_panel_add_icon(p, 34, 60, &I_heat_30x51);
    button_panel_add_label(p, 24, 10, FontPrimary, "AC");
}

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static const Category categories[] = {
    {"TVs", "TV", "tv.ir", tv_buttons, COUNT(tv_buttons), setup_tv},
    {"Audio Players", "Audio", "audio.ir", audio_buttons, COUNT(audio_buttons), setup_audio},
    {"Projectors",
     "Projector",
     "projector.ir",
     projector_buttons,
     COUNT(projector_buttons),
     setup_projector},
    {"Air Conditioners", "AC", "ac.ir", ac_buttons, COUNT(ac_buttons), setup_ac},
};
#define CATEGORY_COUNT COUNT(categories)

/* ------------------------------------------------------------------ types */

typedef enum {
    ViewCategory,
    ViewRemote, // view stack: button panel, with the progress popup on top
    ViewSaveMenu,
    ViewNameInput,
    ViewPopup,
    ViewLoading,
} ViewId;

typedef enum {
    EventButton = 0x100, // + panel item index
    EventSave = 1,
    EventNameEntered,
    EventNewRemote,
    EventPopupDone,
    EventStop,
} CustomEvent;

typedef enum {
    WorkerFlagRun = (1 << 0),
    WorkerFlagWake = (1 << 1),
    WorkerFlagExit = (1 << 2),
} WorkerFlag;

typedef struct {
    size_t total;
    size_t next; // number of codes sent so far (index of the next one)
    size_t selected; // code shown while paused (0-based)
    bool running;
    bool finished;
    uint32_t delay_ms;
} ProgressModel;

typedef struct {
    bool is_raw;
    InfraredMessage message;
    uint32_t frequency;
    float duty_cycle;
    uint32_t* timings;
    size_t timings_size;
} Signal;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* category_menu;
    Submenu* save_menu;
    ViewStack* view_stack;
    ButtonPanel* panel;
    View* progress;
    TextInput* name_input;
    Popup* popup;
    Loading* loading;
    NotificationApp* notifications;
    Storage* storage;
    ViewId current_view;
    bool progress_shown;

    FuriThread* worker;
    FuriMutex* lib_mutex; // guards the library file, offsets and the IR hardware
    FlipperFormat* library;
    bool library_open;
    // Where each panel button's codes start in the library file, found once per remote.
    size_t* button_offsets[MAX_PANEL_BUTTONS];
    size_t button_totals[MAX_PANEL_BUTTONS];
    // The codes of the button being sent (points into button_offsets).
    const size_t* offsets;
    size_t total;

    const Category* category;
    const char* button; // name of the button being searched
    uint32_t pause_sequence; // input sequence of the OK press that paused

    char name_buf[NAME_SIZE];
    char remote_name[NAME_SIZE]; // the remote saved to last
    char remotes[MAX_REMOTES][NAME_SIZE]; // saved remotes, for the save menu
    size_t remote_count;
    size_t save_index;
} App;

/* ---------------------------------------------------------------- signals */

static void signal_free(Signal* signal) {
    free(signal->timings);
    signal->timings = NULL;
    signal->timings_size = 0;
}

/* Reads code number `index` of the chosen button. Call with lib_mutex held. */
static bool signal_load(App* app, size_t index, Signal* signal) {
    memset(signal, 0, sizeof(Signal));
    if(index >= app->total) return false;
    if(!flipper_format_seek(
           app->library, (int32_t)app->offsets[index], FlipperFormatOffsetFromStart))
        return false;

    FuriString* tmp = furi_string_alloc();
    bool ok = false;

    do {
        if(!flipper_format_read_string(app->library, "type", tmp)) break;

        if(furi_string_equal_str(tmp, "raw")) {
            signal->is_raw = true;
            if(!flipper_format_read_uint32(app->library, "frequency", &signal->frequency, 1))
                break;
            if(!flipper_format_read_float(app->library, "duty_cycle", &signal->duty_cycle, 1))
                break;
            uint32_t count = 0;
            if(!flipper_format_get_value_count(app->library, "data", &count)) break;
            if(count == 0 || count > MAX_TIMINGS) break;
            signal->timings = malloc(sizeof(uint32_t) * count);
            if(!flipper_format_read_uint32(app->library, "data", signal->timings, count)) break;
            signal->timings_size = count;
            ok = true;
        } else if(furi_string_equal_str(tmp, "parsed")) {
            if(!flipper_format_read_string(app->library, "protocol", tmp)) break;
            InfraredProtocol protocol = infrared_get_protocol_by_name(furi_string_get_cstr(tmp));
            if(!infrared_is_protocol_valid(protocol)) break;
            uint32_t address = 0;
            uint32_t command = 0;
            if(!flipper_format_read_hex(app->library, "address", (uint8_t*)&address, 4)) break;
            if(!flipper_format_read_hex(app->library, "command", (uint8_t*)&command, 4)) break;
            signal->message.protocol = protocol;
            signal->message.address = address;
            signal->message.command = command;
            signal->message.repeat = false;
            ok = true;
        }
    } while(false);

    furi_string_free(tmp);
    if(!ok) signal_free(signal);
    return ok;
}

/* Same transmit path as the firmware's universal remote. */
static void signal_send(App* app, const Signal* signal) {
    for(int i = 0; i < 500 && furi_hal_infrared_is_busy(); i++) {
        furi_delay_ms(1);
    }
    notification_message(app->notifications, &sequence_blink_start_magenta);
    if(signal->is_raw) {
        infrared_send_raw_ext(
            signal->timings, signal->timings_size, true, signal->frequency, signal->duty_cycle);
    } else {
        infrared_send(&signal->message, 1);
    }
    notification_message(app->notifications, &sequence_blink_stop);
}

static void send_code(App* app, size_t index) {
    furi_mutex_acquire(app->lib_mutex, FuriWaitForever);
    Signal signal;
    if(signal_load(app, index, &signal)) {
        signal_send(app, &signal);
        signal_free(&signal);
    }
    furi_mutex_release(app->lib_mutex);
}

/* Adds the signal to /ext/infrared/<remote>.ir, creating the remote if needed. */
static bool signal_save(App* app, const Signal* signal, const char* remote, const char* button) {
    FuriString* path = furi_string_alloc_printf("%s/%s.ir", SAVE_DIR, remote);
    FlipperFormat* out = flipper_format_file_alloc(app->storage);
    bool ok = false;

    do {
        storage_simply_mkdir(app->storage, SAVE_DIR);
        bool exists = storage_common_stat(app->storage, furi_string_get_cstr(path), NULL) ==
                      FSE_OK;
        if(exists) {
            if(!flipper_format_file_open_append(out, furi_string_get_cstr(path))) break;
        } else {
            if(!flipper_format_file_open_new(out, furi_string_get_cstr(path))) break;
            if(!flipper_format_write_header_cstr(out, "IR signals file", 1)) break;
        }

        if(!flipper_format_write_comment_cstr(out, "")) break;
        if(!flipper_format_write_string_cstr(out, "name", button)) break;

        if(signal->is_raw) {
            uint32_t frequency = signal->frequency;
            float duty_cycle = signal->duty_cycle;
            if(!flipper_format_write_string_cstr(out, "type", "raw")) break;
            if(!flipper_format_write_uint32(out, "frequency", &frequency, 1)) break;
            if(!flipper_format_write_float(out, "duty_cycle", &duty_cycle, 1)) break;
            if(!flipper_format_write_uint32(out, "data", signal->timings, signal->timings_size))
                break;
        } else {
            uint32_t address = signal->message.address;
            uint32_t command = signal->message.command;
            if(!flipper_format_write_string_cstr(out, "type", "parsed")) break;
            if(!flipper_format_write_string_cstr(
                   out, "protocol", infrared_get_protocol_name(signal->message.protocol)))
                break;
            if(!flipper_format_write_hex(out, "address", (uint8_t*)&address, 4)) break;
            if(!flipper_format_write_hex(out, "command", (uint8_t*)&command, 4)) break;
        }
        ok = true;
    } while(false);

    flipper_format_free(out);
    furi_string_free(path);
    return ok;
}

/* ---------------------------------------------------------------- library */

/* Call with lib_mutex held. */
static void free_offsets(App* app) {
    for(size_t i = 0; i < MAX_PANEL_BUTTONS; i++) {
        free(app->button_offsets[i]);
        app->button_offsets[i] = NULL;
        app->button_totals[i] = 0;
    }
    app->offsets = NULL;
    app->total = 0;
}

#define SCAN_CHUNK 4096
#define SCAN_LINE  48

typedef struct {
    App* app;
    size_t capacity[MAX_PANEL_BUTTONS];
} Scan;

/* Called for the start of every line; `end` is the file offset just past it. */
static void scan_line(Scan* scan, char* line, size_t len, size_t end) {
    if(len < 6 || strncmp(line, "name: ", 6) != 0) return;
    while(len > 6 && (line[len - 1] == '\r' || line[len - 1] == ' '))
        len--;
    line[len] = '\0';
    const char* name = line + 6;

    App* app = scan->app;
    for(size_t i = 0; i < app->category->button_count; i++) {
        if(strcmp(name, app->category->buttons[i]) != 0) continue;
        if(app->button_totals[i] == scan->capacity[i]) {
            scan->capacity[i] = scan->capacity[i] ? scan->capacity[i] * 2 : 64;
            app->button_offsets[i] =
                realloc(app->button_offsets[i], sizeof(size_t) * scan->capacity[i]);
        }
        app->button_offsets[i][app->button_totals[i]++] = end;
        return;
    }
}

/* Finds where every code of every panel button starts, reading the file in
 * big chunks and only looking at the start of each line. Much faster than
 * parsing the whole file, since most of it is long lists of raw timings. */
static bool scan_library(App* app, const char* path) {
    File* file = storage_file_alloc(app->storage);
    bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
    if(ok) {
        Scan scan = {.app = app};
        uint8_t* chunk = malloc(SCAN_CHUNK);
        char line[SCAN_LINE];
        size_t line_len = 0;
        bool line_full = false;
        size_t pos = 0;
        size_t read;

        while((read = storage_file_read(file, chunk, SCAN_CHUNK)) > 0) {
            for(size_t i = 0; i < read; i++) {
                char c = (char)chunk[i];
                pos++;
                if(c == '\n') {
                    scan_line(&scan, line, line_len, pos);
                    line_len = 0;
                    line_full = false;
                } else if(!line_full) {
                    if(line_len < SCAN_LINE - 1) {
                        line[line_len++] = c;
                    } else {
                        line_full = true; // a long data line, not a name
                    }
                }
            }
        }
        free(chunk);
        storage_file_close(file);
    }
    storage_file_free(file);
    return ok;
}

/* Opens a remote's library file and finds all its buttons' codes, like the
 * firmware's universal remote does when you open it. After this, pressing a
 * button starts sending right away. */
static bool open_category(App* app) {
    FuriString* path = furi_string_alloc_printf("%s/%s", ASSETS_DIR, app->category->file);

    furi_mutex_acquire(app->lib_mutex, FuriWaitForever);
    free_offsets(app);
    app->library_open =
        scan_library(app, furi_string_get_cstr(path)) &&
        flipper_format_buffered_file_open_existing(app->library, furi_string_get_cstr(path));
    if(!app->library_open) free_offsets(app);
    bool opened = app->library_open;
    furi_mutex_release(app->lib_mutex);

    furi_string_free(path);
    return opened;
}

static void close_category(App* app) {
    furi_mutex_acquire(app->lib_mutex, FuriWaitForever);
    free_offsets(app);
    if(app->library_open) flipper_format_buffered_file_close(app->library);
    app->library_open = false;
    furi_mutex_release(app->lib_mutex);
}

/* Points the sender at the chosen button's codes. */
static bool select_button(App* app, size_t index) {
    furi_mutex_acquire(app->lib_mutex, FuriWaitForever);
    app->offsets = app->button_offsets[index];
    app->total = app->button_totals[index];
    bool ok = app->total > 0;
    furi_mutex_release(app->lib_mutex);
    return ok;
}

/* ----------------------------------------------------------------- worker */

/* Sends codes one after another while the popup is running. Pausing just
 * clears `running`, so it takes effect right after the current code. */
static int32_t worker_thread(void* ctx) {
    App* app = ctx;

    while(true) {
        uint32_t flags = furi_thread_flags_wait(
            WorkerFlagRun | WorkerFlagExit, FuriFlagWaitAny, FuriWaitForever);
        if(flags & FuriFlagError) continue;
        if(flags & WorkerFlagExit) break;

        while(true) {
            bool running = false;
            size_t index = 0;
            with_view_model(
                app->progress,
                ProgressModel * model,
                {
                    running = model->running;
                    index = model->next;
                },
                false);
            if(!running) break;

            furi_mutex_acquire(app->lib_mutex, FuriWaitForever);
            Signal signal;
            bool loaded = signal_load(app, index, &signal);

            bool finished = false;
            uint32_t delay = 0;
            with_view_model(
                app->progress,
                ProgressModel * model,
                {
                    model->next = index + 1;
                    model->selected = index;
                    if(model->next >= model->total) {
                        model->running = false;
                        model->finished = true;
                        finished = true;
                    }
                    delay = model->delay_ms;
                },
                true);

            if(loaded) {
                signal_send(app, &signal);
                signal_free(&signal);
            }
            furi_mutex_release(app->lib_mutex);

            if(finished) {
                notification_message(app->notifications, &sequence_double_vibro);
                break;
            }

            flags =
                furi_thread_flags_wait(WorkerFlagWake | WorkerFlagExit, FuriFlagWaitAny, delay);
            if(!(flags & FuriFlagError) && (flags & WorkerFlagExit)) return 0;
        }
    }
    return 0;
}

static void worker_stop(App* app) {
    with_view_model(app->progress, ProgressModel * model, { model->running = false; }, true);
    furi_thread_flags_set(furi_thread_get_id(app->worker), WorkerFlagWake);
}

static void worker_start(App* app) {
    with_view_model(app->progress, ProgressModel * model, { model->running = true; }, true);
    furi_thread_flags_set(furi_thread_get_id(app->worker), WorkerFlagRun);
}

/* ---------------------------------------------------------- progress view */

/* Matches the firmware's universal remote progress popup. Additions: the
 * speed line while sending and "hold save" while paused. */
static void progress_draw(Canvas* canvas, void* model_ptr) {
    ProgressModel* model = model_ptr;
    bool paused = !model->running;
    char buf[16];

    const int32_t x = 0, y = 25, width = 63;
    const int32_t height = paused ? 90 : 81;

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x, y, width, height);
    canvas_set_color(canvas, ColorBlack);
    elements_bold_rounded_frame(canvas, x, y, width, height);

    canvas_set_font(canvas, FontSecondary);
    const char* title = !paused ? "Sending..." : model->finished ? "Done" : "Paused";
    canvas_draw_str_aligned(canvas, x + 32, y + 9, AlignCenter, AlignCenter, title);

    size_t progress = paused ? model->selected + 1 : model->next;
    float fraction = model->total ? (float)progress / (float)model->total : 0.0f;
    elements_progress_bar(canvas, x + 4, y + 19, width - 7, fraction);

    if(paused) {
        snprintf(buf, sizeof(buf), "%u/%u", (unsigned)progress, (unsigned)model->total);
    } else {
        snprintf(buf, sizeof(buf), "%d%%", (int)(fraction * 100));
    }
    canvas_draw_str_aligned(canvas, x + 33, y + 37, AlignCenter, AlignCenter, buf);

    int32_t bx = x + (paused ? 5 : 14);
    int32_t by = y + (paused ? 46 : 50);

    canvas_draw_icon(canvas, bx, by, &I_Pin_back_arrow_10x8);
    canvas_draw_str(canvas, bx + 14, by + 8, paused && !model->finished ? "resume" : "stop");
    canvas_draw_icon(canvas, bx + 1, by + 10, &I_Ok_btn_9x9);
    canvas_draw_str(canvas, bx + 14, by + 17, paused ? "send 1" : "pause");
    canvas_draw_icon(canvas, bx + 2, by + 21, &I_ButtonLeftSmall_3x5);
    canvas_draw_icon(canvas, bx + 7, by + 21, &I_ButtonRightSmall_3x5);
    if(paused) {
        canvas_draw_str(canvas, bx + 14, by + 26, "select");
        canvas_draw_icon(canvas, bx + 1, by + 28, &I_Ok_btn_9x9);
        canvas_draw_str(canvas, bx + 14, by + 35, "hold save");
    } else {
        snprintf(buf, sizeof(buf), "%lums", (unsigned long)model->delay_ms);
        canvas_draw_str(canvas, bx + 14, by + 26, buf);
    }
}

static bool progress_input(InputEvent* event, void* ctx) {
    App* app = ctx;
    bool press = event->type == InputTypeShort;
    bool press_or_repeat = press || event->type == InputTypeRepeat;

    bool running = false, finished = false;
    size_t selected = 0, total = 0;
    with_view_model(
        app->progress,
        ProgressModel * model,
        {
            running = model->running;
            finished = model->finished;
            selected = model->selected;
            total = model->total;
        },
        false);

    // Pause on the press itself, not on release: every millisecond counts.
    if(running && event->type == InputTypePress && event->key == InputKeyOk) {
        app->pause_sequence = event->sequence;
        worker_stop(app);
        return true;
    }

    // Like the firmware's popup, let other press/release events through to the
    // remote below. It waits for the release of the OK that opened this popup,
    // and its arrow keys stay frozen until it gets it.
    if(event->type == InputTypePress || event->type == InputTypeRelease) return false;

    if(running) {
        if(press && event->key == InputKeyBack) {
            view_dispatcher_send_custom_event(app->view_dispatcher, EventStop);
        } else if(press_or_repeat && event->key == InputKeyLeft) {
            with_view_model(
                app->progress,
                ProgressModel * model,
                {
                    model->delay_ms = model->delay_ms > DELAY_STEP ? model->delay_ms - DELAY_STEP :
                                                                     0;
                },
                true);
        } else if(press_or_repeat && event->key == InputKeyRight) {
            with_view_model(
                app->progress,
                ProgressModel * model,
                {
                    if(model->delay_ms + DELAY_STEP <= DELAY_MAX) model->delay_ms += DELAY_STEP;
                },
                true);
        }
        return true;
    }

    // Paused or done. Ignore the rest of the OK press that paused.
    if(event->key == InputKeyOk && event->sequence == app->pause_sequence) return true;

    if(press_or_repeat && event->key == InputKeyLeft && selected > 0) {
        with_view_model(app->progress, ProgressModel * model, { model->selected--; }, true);
    } else if(press_or_repeat && event->key == InputKeyRight && selected + 1 < total) {
        with_view_model(app->progress, ProgressModel * model, { model->selected++; }, true);
    } else if(press && event->key == InputKeyOk) {
        send_code(app, selected);
    } else if(event->type == InputTypeLong && event->key == InputKeyOk) {
        app->save_index = selected;
        view_dispatcher_send_custom_event(app->view_dispatcher, EventSave);
    } else if(press && event->key == InputKeyBack) {
        if(finished) {
            view_dispatcher_send_custom_event(app->view_dispatcher, EventStop);
        } else {
            worker_start(app);
        }
    }
    return true;
}

/* ------------------------------------------------------------ navigation */

static void switch_to(App* app, ViewId view) {
    app->current_view = view;
    view_dispatcher_switch_to_view(app->view_dispatcher, view);
}

static void show_popup(App* app, const char* header, const char* text) {
    popup_reset(app->popup);
    popup_set_header(app->popup, header, 64, 22, AlignCenter, AlignCenter);
    popup_set_text(app->popup, text, 64, 38, AlignCenter, AlignCenter);
    popup_set_context(app->popup, app);
    popup_set_timeout(app->popup, POPUP_MS);
    popup_enable_timeout(app->popup);
    switch_to(app, ViewPopup);
}

static void popup_done_callback(void* ctx) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->view_dispatcher, EventPopupDone);
}

static void hide_progress(App* app) {
    if(!app->progress_shown) return;
    worker_stop(app);
    view_stack_remove_view(app->view_stack, app->progress);
    app->progress_shown = false;
}

static void panel_callback(void* context, uint32_t index, InputType type) {
    App* app = context;
    if(type != InputTypeShort) return;
    view_dispatcher_send_custom_event(app->view_dispatcher, EventButton + index);
}

/* A remote button was pressed: start sending its codes. */
static void start_button(App* app, size_t index) {
    if(app->progress_shown) return;
    app->button = app->category->buttons[index];
    if(!select_button(app, index)) {
        show_popup(app, "No codes", "Not in this library");
        return;
    }

    with_view_model(
        app->progress,
        ProgressModel * model,
        {
            model->running = false;
            model->finished = false;
            model->total = app->total;
            model->next = 0;
            model->selected = 0;
        },
        true);
    view_stack_add_view(app->view_stack, app->progress);
    app->progress_shown = true;
    worker_start(app);
}

/* A remote was picked: show the hourglass while its codes are found, like the
 * firmware's universal remote, then show the remote. */
static void category_menu_callback(void* ctx, uint32_t index) {
    App* app = ctx;
    app->category = &categories[index];
    switch_to(app, ViewLoading);

    if(!open_category(app)) {
        show_popup(app, "Not found", "Library file missing");
        return;
    }
    button_panel_reset(app->panel);
    app->category->setup(app->panel, app);
    switch_to(app, ViewRemote);
}

static void name_input_callback(void* ctx) {
    App* app = ctx;
    view_dispatcher_send_custom_event(app->view_dispatcher, EventNameEntered);
}

/* Makes a remote name safe to use as a file name. */
static void sanitize_name(char* name) {
    for(char* c = name; *c; c++) {
        if(strchr("/\\:*?\"<>|", *c)) *c = '_';
    }
}

static void save_selected(App* app) {
    sanitize_name(app->name_buf);
    strlcpy(app->remote_name, app->name_buf, sizeof(app->remote_name));

    bool saved = false;
    furi_mutex_acquire(app->lib_mutex, FuriWaitForever);
    Signal signal;
    if(signal_load(app, app->save_index, &signal)) {
        saved = signal_save(app, &signal, app->remote_name, app->button);
        signal_free(&signal);
    }
    furi_mutex_release(app->lib_mutex);

    if(saved) {
        static char text[NAME_SIZE * 2 + 8];
        snprintf(text, sizeof(text), "%s -> %s", app->button, app->remote_name);
        notification_message(app->notifications, &sequence_success);
        show_popup(app, "Saved!", text);
    } else {
        notification_message(app->notifications, &sequence_error);
        show_popup(app, "Save failed", "Check the SD card");
    }
}

/* Lists the remotes saved in the Infrared app, sorted by name. */
static void list_remotes(App* app) {
    app->remote_count = 0;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, SAVE_DIR)) {
        FileInfo info;
        char name[NAME_SIZE + 4];
        while(app->remote_count < MAX_REMOTES &&
              storage_dir_read(dir, &info, name, sizeof(name))) {
            size_t len = strlen(name);
            if(file_info_is_dir(&info) || len <= 3 || strcmp(name + len - 3, ".ir") != 0) continue;
            name[len - 3] = '\0';
            if(len - 3 >= NAME_SIZE) continue;

            size_t i = app->remote_count++;
            while(i > 0 && strcasecmp(app->remotes[i - 1], name) > 0) {
                memcpy(app->remotes[i], app->remotes[i - 1], NAME_SIZE);
                i--;
            }
            strlcpy(app->remotes[i], name, NAME_SIZE);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
}

#define SAVE_MENU_NEW 0xFFFF

static void save_menu_callback(void* ctx, uint32_t index) {
    App* app = ctx;
    if(index == SAVE_MENU_NEW) {
        view_dispatcher_send_custom_event(app->view_dispatcher, EventNewRemote);
    } else {
        strlcpy(app->name_buf, app->remotes[index], sizeof(app->name_buf));
        view_dispatcher_send_custom_event(app->view_dispatcher, EventNameEntered);
    }
}

/* Save to: a new remote, or any remote already saved in the Infrared app. */
static void show_save_menu(App* app) {
    list_remotes(app);
    submenu_reset(app->save_menu);
    submenu_set_header(app->save_menu, "Save to");
    submenu_add_item(app->save_menu, "+ New remote", SAVE_MENU_NEW, save_menu_callback, app);
    uint32_t selected = SAVE_MENU_NEW;
    for(size_t i = 0; i < app->remote_count; i++) {
        submenu_add_item(app->save_menu, app->remotes[i], i, save_menu_callback, app);
        if(strcmp(app->remotes[i], app->remote_name) == 0) selected = i;
    }
    submenu_set_selected_item(app->save_menu, selected);
    switch_to(app, ViewSaveMenu);
}

static bool custom_event_callback(void* ctx, uint32_t event) {
    App* app = ctx;
    if(event >= EventButton) {
        start_button(app, event - EventButton);
        return true;
    }
    switch(event) {
    case EventSave:
        show_save_menu(app);
        return true;
    case EventNewRemote:
        strlcpy(app->name_buf, app->category->title, sizeof(app->name_buf));
        text_input_reset(app->name_input);
        text_input_set_header_text(app->name_input, "Name the remote");
        text_input_set_minimum_length(app->name_input, 1);
        text_input_set_result_callback(
            app->name_input, name_input_callback, app, app->name_buf, sizeof(app->name_buf), true);
        switch_to(app, ViewNameInput);
        return true;
    case EventNameEntered:
        save_selected(app);
        return true;
    case EventPopupDone:
        switch_to(app, app->library_open ? ViewRemote : ViewCategory);
        return true;
    case EventStop:
        hide_progress(app);
        return true;
    default:
        return false;
    }
}

static bool navigation_callback(void* ctx) {
    App* app = ctx;
    switch(app->current_view) {
    case ViewCategory:
        return false; // exit the app
    case ViewRemote:
        hide_progress(app);
        close_category(app);
        switch_to(app, ViewCategory);
        return true;
    case ViewNameInput:
        switch_to(app, ViewSaveMenu);
        return true;
    case ViewSaveMenu:
    case ViewPopup:
        switch_to(app, app->library_open ? ViewRemote : ViewCategory);
        return true;
    default:
        return true;
    }
}

/* ------------------------------------------------------------------- main */

int32_t ir_catcher_app(void* p) {
    UNUSED(p);

    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->gui = furi_record_open(RECORD_GUI);
    app->lib_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->library = flipper_format_buffered_file_alloc(app->storage);
    app->category = &categories[0];

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, custom_event_callback);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, navigation_callback);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    // Remote menu: only remotes whose library file exists.
    app->category_menu = submenu_alloc();
    submenu_set_header(app->category_menu, "IR Code Catcher");
    for(size_t i = 0; i < CATEGORY_COUNT; i++) {
        FuriString* path = furi_string_alloc_printf("%s/%s", ASSETS_DIR, categories[i].file);
        if(storage_common_stat(app->storage, furi_string_get_cstr(path), NULL) == FSE_OK) {
            submenu_add_item(
                app->category_menu, categories[i].menu_label, i, category_menu_callback, app);
        }
        furi_string_free(path);
    }
    View* view = submenu_get_view(app->category_menu);
    view_dispatcher_add_view(app->view_dispatcher, ViewCategory, view);

    // Remote screen: button panel, with the progress popup stacked on top.
    app->panel = button_panel_alloc();
    app->progress = view_alloc();
    view_allocate_model(app->progress, ViewModelTypeLocking, sizeof(ProgressModel));
    with_view_model(
        app->progress, ProgressModel * model, { model->delay_ms = DELAY_DEFAULT; }, false);
    view_set_context(app->progress, app);
    view_set_draw_callback(app->progress, progress_draw);
    view_set_input_callback(app->progress, progress_input);

    app->view_stack = view_stack_alloc();
    view_stack_add_view(app->view_stack, button_panel_get_view(app->panel));
    view = view_stack_get_view(app->view_stack);
    view_set_orientation(view, ViewOrientationVertical);
    view_dispatcher_add_view(app->view_dispatcher, ViewRemote, view);

    app->save_menu = submenu_alloc();
    view_dispatcher_add_view(app->view_dispatcher, ViewSaveMenu, submenu_get_view(app->save_menu));

    app->name_input = text_input_alloc();
    view = text_input_get_view(app->name_input);
    view_dispatcher_add_view(app->view_dispatcher, ViewNameInput, view);

    app->popup = popup_alloc();
    popup_set_callback(app->popup, popup_done_callback);
    view = popup_get_view(app->popup);
    view_dispatcher_add_view(app->view_dispatcher, ViewPopup, view);

    app->loading = loading_alloc();
    view_dispatcher_add_view(app->view_dispatcher, ViewLoading, loading_get_view(app->loading));

    app->worker = furi_thread_alloc_ex("IrCatcherWorker", 2048, worker_thread, app);
    furi_thread_start(app->worker);

    switch_to(app, ViewCategory);
    view_dispatcher_run(app->view_dispatcher);

    // Shut down the worker before freeing anything it uses.
    hide_progress(app);
    worker_stop(app);
    furi_thread_flags_set(furi_thread_get_id(app->worker), WorkerFlagExit);
    furi_thread_join(app->worker);
    furi_thread_free(app->worker);

    view_dispatcher_remove_view(app->view_dispatcher, ViewCategory);
    view_dispatcher_remove_view(app->view_dispatcher, ViewRemote);
    view_dispatcher_remove_view(app->view_dispatcher, ViewSaveMenu);
    view_dispatcher_remove_view(app->view_dispatcher, ViewNameInput);
    view_dispatcher_remove_view(app->view_dispatcher, ViewPopup);
    view_dispatcher_remove_view(app->view_dispatcher, ViewLoading);
    view_dispatcher_free(app->view_dispatcher);
    view_stack_remove_view(app->view_stack, button_panel_get_view(app->panel));
    view_stack_free(app->view_stack);
    submenu_free(app->category_menu);
    submenu_free(app->save_menu);
    button_panel_free(app->panel);
    view_free(app->progress);
    text_input_free(app->name_input);
    popup_free(app->popup);
    loading_free(app->loading);

    close_category(app);
    flipper_format_free(app->library);
    furi_mutex_free(app->lib_mutex);

    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    free(app);
    return 0;
}
