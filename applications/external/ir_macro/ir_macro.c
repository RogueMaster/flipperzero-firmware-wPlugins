// Record button presses from any remotes, with the pauses between them, and replay them all.
// Requested in https://github.com/flipperdevices/flipperzero-firmware/issues/1171 and 1800

#include <furi.h>
#include <flipper_format/flipper_format.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/view_dispatcher.h>
#include <infrared.h>
#include <infrared_transmit.h>
#include <infrared_worker.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#define EXTENSION    ".irmacro"
#define FILE_TYPE    "IR Macro"
#define FILE_VERSION 1
#define MAX_MACROS   32
#define MAX_STEPS    40
#define NAME_SIZE    22
#define TICK_MS      50
#define MAX_GAP_MS   60000
#define COPY_GAP_MS  150 // copies of a code closer than this belong to the same press
#define MAX_FRAMES   100 // about 10 s of holding a button
#define RAW_MIN      12 // shorter raw signals are noise
#define RAW_MAX      1024
#define RAW_TIMEOUT  150 // the IR worker reports raw signals this long after they end
#define HEAP_RESERVE (20 * 1024)

typedef struct {
    uint32_t gap; // ms of silence before this press
    InfraredMessage message;
    uint32_t frames; // how many times the remote repeated the code
    uint32_t* raw; // set when the protocol is unknown, message is then unused
    uint32_t raw_count;
} Step;

typedef struct {
    Step step;
    uint32_t start;
    uint32_t end;
} Received;

typedef enum {
    ViewMenu,
    ViewMacro,
    ViewName,
} ViewId;

typedef enum {
    StateReady,
    StateRecording,
    StatePlaying,
    StateDelete,
} State;

typedef struct {
    ViewDispatcher* dispatcher;
    Submenu* menu;
    View* macro_view;
    TextInput* name_input;
    NotificationApp* notification;
    Storage* storage;
    InfraredWorker* worker;
    FuriMessageQueue* queue;

    char names[MAX_MACROS][NAME_SIZE];
    char name[NAME_SIZE];
    Step steps[MAX_STEPS];
    int count;
    State state;
    int position; // next step to play
    uint32_t due; // tick when it plays
    uint32_t last_end; // tick when the last recorded press ended
    volatile bool full;
    const char* error;
} App;

static void clear_steps(App* app) {
    for(int i = 0; i < app->count; i++)
        free(app->steps[i].raw);
    memset(app->steps, 0, sizeof(app->steps));
    app->count = 0;
}

static void macro_path(FuriString* path, const char* name) {
    furi_string_printf(path, "%s%s", APP_DATA_PATH(""), name);
    furi_string_cat(path, EXTENSION);
}

// --- Files

static bool write_step(FlipperFormat* ff, const Step* s) {
    if(!flipper_format_write_uint32(ff, "Gap", &s->gap, 1)) return false;
    if(s->raw) {
        return flipper_format_write_string_cstr(ff, "Protocol", "RAW") &&
               flipper_format_write_uint32(ff, "Data", s->raw, s->raw_count);
    }
    uint32_t code[] = {s->message.address, s->message.command, s->frames};
    return flipper_format_write_string_cstr(
               ff, "Protocol", infrared_get_protocol_name(s->message.protocol)) &&
           flipper_format_write_uint32(ff, "Data", code, COUNT_OF(code));
}

static bool save_macro(App* app) {
    FuriString* path = furi_string_alloc();
    macro_path(path, app->name);
    FlipperFormat* ff = flipper_format_buffered_file_alloc(app->storage);
    uint32_t count = app->count;
    bool ok = flipper_format_buffered_file_open_always(ff, furi_string_get_cstr(path)) &&
              flipper_format_write_header_cstr(ff, FILE_TYPE, FILE_VERSION) &&
              flipper_format_write_uint32(ff, "Steps", &count, 1);
    for(int i = 0; ok && i < app->count; i++)
        ok = write_step(ff, &app->steps[i]);
    ok = flipper_format_buffered_file_close(ff) && ok;
    flipper_format_free(ff);
    if(!ok) storage_simply_remove(app->storage, furi_string_get_cstr(path));
    furi_string_free(path);
    return ok;
}

// Files can be edited by hand, so every value is checked
static bool read_step(FlipperFormat* ff, Step* s, FuriString* text) {
    uint32_t count;
    if(!flipper_format_read_uint32(ff, "Gap", &s->gap, 1) || s->gap > MAX_GAP_MS ||
       !flipper_format_read_string(ff, "Protocol", text) ||
       !flipper_format_get_value_count(ff, "Data", &count))
        return false;

    if(furi_string_equal(text, "RAW")) {
        if(count < RAW_MIN || count > RAW_MAX ||
           memmgr_get_free_heap() < count * sizeof(uint32_t) + HEAP_RESERVE)
            return false;
        s->raw = malloc(count * sizeof(uint32_t));
        s->raw_count = count;
        return flipper_format_read_uint32(ff, "Data", s->raw, count);
    }

    uint32_t code[3];
    s->message.protocol = infrared_get_protocol_by_name(furi_string_get_cstr(text));
    if(!infrared_is_protocol_valid(s->message.protocol) || count != COUNT_OF(code) ||
       !flipper_format_read_uint32(ff, "Data", code, COUNT_OF(code)))
        return false;
    s->message.address = code[0];
    s->message.command = code[1];
    s->frames = CLAMP(code[2], (uint32_t)MAX_FRAMES, 1u);
    return true;
}

static bool load_macro(App* app) {
    clear_steps(app);
    FuriString* path = furi_string_alloc();
    FuriString* text = furi_string_alloc();
    macro_path(path, app->name);
    FlipperFormat* ff = flipper_format_buffered_file_alloc(app->storage);
    uint32_t version = 0, count = 0;
    bool ok = flipper_format_buffered_file_open_existing(ff, furi_string_get_cstr(path)) &&
              flipper_format_read_header(ff, text, &version) &&
              furi_string_equal(text, FILE_TYPE) && version == FILE_VERSION &&
              flipper_format_read_uint32(ff, "Steps", &count, 1) && count >= 1 &&
              count <= MAX_STEPS;
    while(ok && app->count < (int)count) {
        // Counted before it is read, so that a half read step is freed too
        ok = read_step(ff, &app->steps[app->count++], text);
    }
    flipper_format_free(ff);
    furi_string_free(text);
    furi_string_free(path);
    if(!ok) clear_steps(app);
    return ok;
}

// --- Recording

static void ir_callback(void* ctx, InfraredWorkerSignal* signal) {
    App* app = ctx;
    uint32_t now = furi_get_tick();
    Received r = {.start = now, .end = now, .step.frames = 1};
    if(infrared_worker_signal_is_decoded(signal)) {
        r.step.message = *infrared_worker_get_decoded_signal(signal);
    } else {
        const uint32_t* timings;
        size_t count;
        infrared_worker_get_raw_signal(signal, &timings, &count);
        if(count < RAW_MIN) return;
        if(memmgr_get_free_heap() < count * sizeof(uint32_t) + HEAP_RESERVE) {
            app->full = true;
            return;
        }
        uint32_t length = 0;
        for(size_t i = 0; i < count; i++)
            length += timings[i];
        r.end = now - RAW_TIMEOUT;
        r.start = r.end - length / 1000;
        r.step.raw = malloc(count * sizeof(uint32_t));
        r.step.raw_count = count;
        memcpy(r.step.raw, timings, count * sizeof(uint32_t));
    }
    if(furi_message_queue_put(app->queue, &r, 0) != FuriStatusOk) free(r.step.raw);
}

static void add_received(App* app, Received* r) {
    Step* last = app->count ? &app->steps[app->count - 1] : NULL;
    int32_t gap = last ? (int32_t)(r->start - app->last_end) : 0;
    gap = CLAMP(gap, MAX_GAP_MS, 0);

    const InfraredMessage* m = &r->step.message;
    if(last && !last->raw && !r->step.raw && last->message.protocol == m->protocol &&
       last->message.address == m->address && last->message.command == m->command &&
       (m->repeat || gap < COPY_GAP_MS)) {
        if(last->frames < MAX_FRAMES) last->frames++;
        app->last_end = r->end;
        return;
    }
    if(app->count == MAX_STEPS) {
        app->full = true;
        free(r->step.raw);
        return;
    }
    r->step.gap = gap;
    app->steps[app->count++] = r->step;
    app->last_end = r->end;
}

static void receive_all(App* app) {
    Received r;
    while(furi_message_queue_get(app->queue, &r, 0) == FuriStatusOk)
        add_received(app, &r);
}

static void start_recording(App* app) {
    clear_steps(app);
    app->name[0] = '\0';
    app->full = false;
    app->error = NULL;
    app->state = StateRecording;
    infrared_worker_rx_start(app->worker);
    notification_message(app->notification, &sequence_display_backlight_enforce_on);
    view_dispatcher_switch_to_view(app->dispatcher, ViewMacro);
}

static void stop_recording(App* app) {
    infrared_worker_rx_stop(app->worker);
    receive_all(app);
    notification_message(app->notification, &sequence_display_backlight_enforce_auto);
    app->state = StateReady;
}

// --- Playing

static void play_step(App* app) {
    const Step* s = &app->steps[app->position];
    notification_message(app->notification, &sequence_blink_magenta_100);
    if(s->raw) {
        // shortcut: raw signals are sent at 38 kHz, store the frequency if a remote needs another
        infrared_send_raw(s->raw, s->raw_count, true);
    } else {
        int minimum = infrared_get_protocol_min_repeat_count(s->message.protocol);
        infrared_send(&s->message, MAX((int)s->frames, minimum));
    }
    app->position++;
    if(app->position == app->count) {
        app->state = StateReady;
    } else {
        app->due = furi_get_tick() + furi_ms_to_ticks(app->steps[app->position].gap);
    }
}

static void tick_callback(void* ctx) {
    App* app = ctx;
    if(app->state == StateRecording) {
        receive_all(app);
    } else if(app->state == StatePlaying && (int32_t)(furi_get_tick() - app->due) >= 0) {
        play_step(app);
    } else if(app->state != StatePlaying) {
        return;
    }
    view_commit_model(app->macro_view, true);
}

// --- Screens

static void menu_callback(void* ctx, uint32_t index);

static void show_menu(App* app) {
    submenu_reset(app->menu);
    submenu_set_header(app->menu, "IR Macro");
    submenu_add_item(app->menu, "+ Record new", MAX_MACROS, menu_callback, app);

    File* dir = storage_file_alloc(app->storage);
    FileInfo info;
    char file[NAME_SIZE + sizeof(EXTENSION)];
    int count = 0;
    if(storage_dir_open(dir, STORAGE_APP_DATA_PATH_PREFIX)) {
        while(count < MAX_MACROS && storage_dir_read(dir, &info, file, sizeof(file))) {
            size_t length = strlen(file);
            size_t extension = strlen(EXTENSION);
            if(file_info_is_dir(&info) || length <= extension || length - extension >= NAME_SIZE ||
               strcmp(file + length - extension, EXTENSION))
                continue;
            file[length - extension] = '\0';
            strlcpy(app->names[count], file, NAME_SIZE);
            submenu_add_item(app->menu, app->names[count], count, menu_callback, app);
            count++;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    view_dispatcher_switch_to_view(app->dispatcher, ViewMenu);
}

static void menu_callback(void* ctx, uint32_t index) {
    App* app = ctx;
    if(index == MAX_MACROS) {
        start_recording(app);
        return;
    }
    strlcpy(app->name, app->names[index], NAME_SIZE);
    app->error = load_macro(app) ? NULL : "Cannot read this file";
    app->state = StateReady;
    view_dispatcher_switch_to_view(app->dispatcher, ViewMacro);
}

static void name_callback(void* ctx) {
    App* app = ctx;
    app->error = save_macro(app) ? NULL : "Save failed";
    view_dispatcher_switch_to_view(app->dispatcher, ViewMacro);
}

static void ask_name(App* app) {
    text_input_reset(app->name_input);
    text_input_set_header_text(app->name_input, "Name it (Back = discard)");
    text_input_set_result_callback(
        app->name_input, name_callback, app, app->name, NAME_SIZE, true);
    view_dispatcher_switch_to_view(app->dispatcher, ViewName);
}

static void draw_center(Canvas* canvas, int y, const char* text) {
    canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignBottom, text);
}

static void draw_callback(Canvas* canvas, void* model) {
    const App* app = *(App**)model;
    char text[40];
    canvas_set_font(canvas, FontPrimary);
    if(app->state == StateRecording) {
        draw_center(canvas, 12, "Recording...");
        canvas_set_font(canvas, FontSecondary);
        draw_center(canvas, 25, "Use your remotes as usual");
        snprintf(text, sizeof(text), app->full ? "%d presses, full" : "%d presses", app->count);
        draw_center(canvas, 41, text);
        draw_center(canvas, 62, "OK = done   Back = cancel");
        return;
    }

    draw_center(canvas, 12, app->name);
    canvas_set_font(canvas, FontSecondary);
    if(app->state == StatePlaying) {
        snprintf(text, sizeof(text), "Playing %d / %d", app->position + 1, app->count);
        draw_center(canvas, 30, text);
        int32_t left = app->due - furi_get_tick();
        if(left > 1000) {
            snprintf(text, sizeof(text), "next in %ld s", (long)(left / 1000));
            draw_center(canvas, 43, text);
        }
        draw_center(canvas, 62, "Back = stop");
    } else if(app->state == StateDelete) {
        draw_center(canvas, 35, "Delete this macro?");
        draw_center(canvas, 62, "OK = delete   Back = keep");
    } else if(app->error) {
        draw_center(canvas, 35, app->error);
        draw_center(canvas, 62, app->count ? "OK = try again" : "Hold Left = delete");
    } else {
        uint32_t seconds = 0;
        for(int i = 0; i < app->count; i++)
            seconds += app->steps[i].gap;
        snprintf(
            text, sizeof(text), "%d presses, %lu s", app->count, (unsigned long)(seconds / 1000));
        draw_center(canvas, 30, text);
        draw_center(canvas, 50, "OK = play");
        draw_center(canvas, 62, "Hold Left = delete");
    }
}

static bool input_callback(InputEvent* event, void* ctx) {
    App* app = ctx;
    bool is_short = event->type == InputTypeShort;
    bool ok = is_short && event->key == InputKeyOk;
    bool back = is_short && event->key == InputKeyBack;

    if(app->state == StateRecording) {
        if(!ok && !back) return true;
        stop_recording(app);
        if(ok && app->count) {
            ask_name(app);
        } else {
            show_menu(app);
        }
    } else if(app->state == StatePlaying) {
        if(back) app->state = StateReady;
    } else if(app->state == StateDelete) {
        if(ok) {
            FuriString* path = furi_string_alloc();
            macro_path(path, app->name);
            bool removed = storage_simply_remove(app->storage, furi_string_get_cstr(path));
            furi_string_free(path);
            app->state = StateReady;
            if(removed) {
                show_menu(app);
            } else {
                app->error = "Delete failed";
            }
        } else if(back) {
            app->state = StateReady;
        }
    } else if(back) {
        show_menu(app);
    } else if(event->key == InputKeyLeft && event->type == InputTypeLong) {
        app->state = StateDelete;
    } else if(ok && app->count) {
        if(app->error) { // not on the SD card yet
            ask_name(app);
        } else {
            app->position = 0;
            app->due = furi_get_tick();
            app->state = StatePlaying;
        }
    }
    view_commit_model(app->macro_view, true);
    return true;
}

static uint32_t exit_callback(void* ctx) {
    UNUSED(ctx);
    return VIEW_NONE;
}

static uint32_t to_menu_callback(void* ctx) {
    UNUSED(ctx);
    return ViewMenu;
}

int32_t ir_macro_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    Gui* gui = furi_record_open(RECORD_GUI);
    app->queue = furi_message_queue_alloc(16, sizeof(Received));
    app->worker = infrared_worker_alloc();
    infrared_worker_rx_enable_blink_on_receiving(app->worker, true);
    infrared_worker_rx_set_received_signal_callback(app->worker, ir_callback, app);

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_tick_event_callback(
        app->dispatcher, tick_callback, furi_ms_to_ticks(TICK_MS));
    view_dispatcher_attach_to_gui(app->dispatcher, gui, ViewDispatcherTypeFullscreen);

    app->menu = submenu_alloc();
    view_set_previous_callback(submenu_get_view(app->menu), exit_callback);
    view_dispatcher_add_view(app->dispatcher, ViewMenu, submenu_get_view(app->menu));

    app->macro_view = view_alloc();
    view_allocate_model(app->macro_view, ViewModelTypeLockFree, sizeof(App*));
    *(App**)view_get_model(app->macro_view) = app;
    view_set_context(app->macro_view, app);
    view_set_draw_callback(app->macro_view, draw_callback);
    view_set_input_callback(app->macro_view, input_callback);
    view_dispatcher_add_view(app->dispatcher, ViewMacro, app->macro_view);

    app->name_input = text_input_alloc();
    view_set_previous_callback(text_input_get_view(app->name_input), to_menu_callback);
    view_dispatcher_add_view(app->dispatcher, ViewName, text_input_get_view(app->name_input));

    show_menu(app);
    view_dispatcher_run(app->dispatcher);

    view_dispatcher_remove_view(app->dispatcher, ViewMenu);
    view_dispatcher_remove_view(app->dispatcher, ViewMacro);
    view_dispatcher_remove_view(app->dispatcher, ViewName);
    submenu_free(app->menu);
    view_free(app->macro_view);
    text_input_free(app->name_input);
    view_dispatcher_free(app->dispatcher);
    infrared_worker_free(app->worker);
    furi_message_queue_free(app->queue);
    clear_steps(app);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    free(app);
    return 0;
}
