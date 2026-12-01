#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <storage/storage.h>
#include <dialogs/dialogs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine.h"
#include "build_config.h"
#include "profile_store.h"
#include <ham_icons.h>

#define HAM_DIR         "/ext/apps_data/ham_text"
#define TEXT_BUFFER_MIN 128
#define TEXT_BUFFER_MAX 4096
#define TEXT_PATH_SIZE  256
#define TEXT_NAME_SIZE  18

static const char default_profile[] =
    "# HAM profile. Changes take effect when the app opens.\n"
    "activity=50\nradius=600\nduration_seconds=600\n"
    "wpm_min=100\nwpm_max=130\nclick_percent=25\nallow_clicks=0\nline_breaks=1\n"
    "unicode_input=0\nseed=0\n";

/* Reads the chosen text file in pieces. The piece size follows the free heap each time the
 * buffer runs dry, so long files stream from the SD card instead of being held in RAM. */
typedef struct {
    Storage* storage;
    File* file;
    uint8_t* buffer;
    size_t capacity, length, position;
} TextSource;

typedef struct {
    HamEngine engine;
    TextSource text;
    char text_path[TEXT_PATH_SIZE];
    char text_name[TEXT_NAME_SIZE];
    FuriMutex* mutex;
    FuriMessageQueue* input;
    FuriEventFlag* control;
    bool connected;
    bool usb_failed;
    bool duration_selected;
#if HAM_ENABLE_PREVIEW
    bool capture;
    bool captured;
    unsigned capture_pose;
    uint8_t frame[1024];
#endif
} HamApp;

static size_t text_wanted_capacity(void) {
    size_t free_heap = memmgr_get_free_heap(), capacity = TEXT_BUFFER_MAX;
    while(capacity > TEXT_BUFFER_MIN && capacity * 8 > free_heap)
        capacity >>= 1;
    return capacity;
}
static void text_fit_buffer(TextSource* t) {
    size_t wanted = text_wanted_capacity();
    if(wanted == t->capacity) return;
    uint8_t* resized = malloc(wanted);
    if(!resized) return; /* Keep the current buffer when memory is tight. */
    free(t->buffer);
    t->buffer = resized;
    t->capacity = wanted;
}
static int text_next(void* context) {
    TextSource* t = context;
    if(!t->file) return -1;
    if(t->position >= t->length) {
        t->position = t->length = 0;
        text_fit_buffer(t);
        t->length = storage_file_read(t->file, t->buffer, t->capacity);
        if(!t->length) return -1;
    }
    return t->buffer[t->position++];
}
static void text_rewind(void* context) {
    TextSource* t = context;
    t->position = t->length = 0;
    if(t->file) storage_file_seek(t->file, 0, true);
}
static void text_close(TextSource* t) {
    if(t->file) {
        storage_file_close(t->file);
        storage_file_free(t->file);
        t->file = NULL;
    }
    if(t->storage) {
        furi_record_close(RECORD_STORAGE);
        t->storage = NULL;
    }
    free(t->buffer);
    t->buffer = NULL;
    t->capacity = t->length = t->position = 0;
}
static bool text_open(TextSource* t, const char* path) {
    text_close(t);
    t->storage = furi_record_open(RECORD_STORAGE);
    t->file = storage_file_alloc(t->storage);
    bool ok = storage_file_open(t->file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_size(t->file) > 0;
    if(ok) {
        t->capacity = text_wanted_capacity();
        t->buffer = malloc(t->capacity);
        ok = t->buffer != NULL;
    }
    if(!ok) text_close(t);
    return ok;
}
static void set_text_name(HamApp* app) {
    const char* base = strrchr(app->text_path, '/');
    base = base ? base + 1 : app->text_path;
    if(strlen(base) < TEXT_NAME_SIZE) {
        strcpy(app->text_name, base);
    } else {
        memcpy(app->text_name, base, TEXT_NAME_SIZE - 3);
        strcpy(app->text_name + TEXT_NAME_SIZE - 3, "..");
    }
}
static bool use_text(HamApp* app, const char* path) {
    if(strlen(path) >= TEXT_PATH_SIZE) return false;
    TextSource fresh = {0};
    if(!text_open(&fresh, path)) return false;
    text_close(&app->text); /* The old text stays active unless the new file opened. */
    app->text = fresh;
    strcpy(app->text_path, path);
    set_text_name(app);
    return true;
}
/* Lets the user pick any .txt file in apps_data/ham_text. Returns true if one was loaded. */
static bool choose_text(HamApp* app) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    FuriString* path = furi_string_alloc_set(app->text_path[0] ? app->text_path : HAM_DIR);
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".txt", NULL);
    options.base_path = HAM_DIR;
    options.icon = &I_text_10px;
    options.hide_dot_files = true;
    bool loaded = false;
    while(dialog_file_browser_show(dialogs, path, path, &options)) {
        const char* chosen = furi_string_get_cstr(path);
        if(!strcmp(chosen, HAM_PROFILE)) {
            dialog_message_show_storage_error(
                dialogs, "profile.txt holds\nsettings. Pick\nanother file.");
            continue;
        }
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        loaded = use_text(app, chosen);
        if(loaded) ham_text_changed(&app->engine);
        furi_mutex_release(app->mutex);
        if(loaded) break;
        dialog_message_show_storage_error(dialogs, "Could not read\nthat file or it\nis empty.");
    }
    furi_string_free(path);
    furi_record_close(RECORD_DIALOGS);
    return loaded;
}

static size_t read_file(Storage* storage, const char* path, char* dst, size_t capacity) {
    File* file = storage_file_alloc(storage);
    size_t size = 0;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING))
        size = storage_file_read(file, dst, capacity - 1);
    dst[size] = 0;
    storage_file_close(file);
    storage_file_free(file);
    return size;
}
static void create_file(Storage* storage, const char* path, const char* content) {
    FileInfo info;
    if(storage_common_stat(storage, path, &info) == FSE_OK) return;
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW))
        storage_file_write(file, content, strlen(content));
    storage_file_close(file);
    storage_file_free(file);
}
static unsigned limit(unsigned n, unsigned low, unsigned high) {
    return n < low ? low : n > high ? high : n;
}
static HamProfile load_profile(HamApp* app) {
    HamProfile profile = ham_defaults();
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, HAM_DIR);
    ham_profile_recover(storage);
    const char* profile_path = ham_profile_source(storage);
    if(!strcmp(profile_path, HAM_PROFILE)) create_file(storage, HAM_PROFILE, default_profile);
    char config[1024];
    read_file(storage, profile_path, config, sizeof(config));
    char* line = config;
    while(*line) {
        char* end = strchr(line, '\n');
        if(end) *end = 0;
        char key[32];
        unsigned value;
        if(!strncmp(line, "text_file=", 10)) {
            size_t length = strlen(line + 10);
            if(length && line[9 + length] == '\r') line[9 + length] = 0;
            if(strlen(line + 10) < sizeof(app->text_path)) strcpy(app->text_path, line + 10);
        } else if(sscanf(line, "%31[^=]=%u", key, &value) != 2) {
            /* Comments and blank lines are ignored. */
        } else if(!strcmp(key, "activity"))
            profile.activity = limit(value, 0, 100);
        else if(!strcmp(key, "radius"))
            profile.radius = limit(value, 5, 1200);
        else if(!strcmp(key, "duration_seconds"))
            profile.duration_seconds = value ? limit(value, 10, 7200) : 0;
        else if(!strcmp(key, "wpm_min"))
            profile.wpm_min = limit(value, 15, 180);
        else if(!strcmp(key, "wpm_max"))
            profile.wpm_max = limit(value, 15, 180);
        else if(!strcmp(key, "click_percent"))
            profile.click_percent = limit(value, 0, 100);
        else if(!strcmp(key, "line_breaks"))
            profile.line_breaks = limit(value, 0, 2);
        else if(!strcmp(key, "allow_clicks"))
            profile.allow_clicks = limit(value, 0, 1);
        else if(!strcmp(key, "unicode_input"))
            profile.unicode_input = limit(value, 0, 3);
        else if(!strcmp(key, "seed"))
            profile.seed = value;
        if(!end) break;
        line = end + 1;
    }
    if(profile.wpm_max < profile.wpm_min) profile.wpm_max = profile.wpm_min;
    furi_record_close(RECORD_STORAGE);
    return profile;
}
static bool save_profile(const HamProfile* p, const char* text_path) {
    char config[640];
    int used = snprintf(
        config,
        sizeof(config),
        "# HAM profile. Radius is in relative HID counts.\n"
        "activity=%u\nradius=%u\nduration_seconds=%u\n"
        "wpm_min=%u\nwpm_max=%u\nclick_percent=%u\nallow_clicks=%u\nline_breaks=%u\n"
        "unicode_input=%u\nseed=%lu\n",
        p->activity,
        p->radius,
        p->duration_seconds,
        p->wpm_min,
        p->wpm_max,
        p->click_percent,
        p->allow_clicks,
        p->line_breaks,
        p->unicode_input,
        (unsigned long)p->seed);
    if(text_path[0] && used > 0 && (size_t)used < sizeof(config))
        snprintf(config + used, sizeof(config) - used, "text_file=%s\n", text_path);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool saved = ham_profile_store(storage, config);
    furi_record_close(RECORD_STORAGE);
    return saved;
}
static void release_inputs(void) {
    furi_hal_hid_kb_release_all();
    furi_hal_hid_mouse_release(HID_MOUSE_BTN_LEFT | HID_MOUSE_BTN_RIGHT | HID_MOUSE_BTN_WHEEL);
}
#define UNICODE_STEP_MS 12
static bool tap(uint16_t key) {
    bool ok = furi_hal_hid_kb_press(key);
    furi_delay_ms(UNICODE_STEP_MS);
    ok &= furi_hal_hid_kb_release(key);
    furi_delay_ms(UNICODE_STEP_MS);
    return ok;
}
static bool tap_hex(uint32_t value, unsigned digits) {
    static const char hex[] = "0123456789abcdef";
    bool ok = true;
    for(int shift = (int)(digits - 1) * 4; shift >= 0; shift -= 4)
        ok &= tap(HID_ASCII_TO_KEY(hex[(value >> shift) & 0xF]));
    return ok;
}
/* Types one code point through the host's Unicode hex input; the whole chord is sent from the
 * key-down event, so the following key-up is a no-op. Linux takes any code point. Windows and
 * macOS take UTF-16 units, so a character above U+FFFF is sent as a surrogate pair: macOS in one
 * Option hold, Windows as two Alt codes (best effort, some apps only accept the BMP). */
static bool type_unicode(unsigned mode, uint32_t cp) {
    bool ok = true;
    if(mode == HamUnicodeLinux) {
        unsigned digits = cp > 0xFFFFF ? 6 : cp > 0xFFFF ? 5 : 4;
        ok &= furi_hal_hid_kb_press(KEY_MOD_LEFT_CTRL | KEY_MOD_LEFT_SHIFT | HID_KEYBOARD_U);
        furi_delay_ms(UNICODE_STEP_MS);
        ok &= furi_hal_hid_kb_release(KEY_MOD_LEFT_CTRL | KEY_MOD_LEFT_SHIFT | HID_KEYBOARD_U);
        furi_delay_ms(UNICODE_STEP_MS);
        ok &= tap_hex(cp, digits);
        ok &= tap(HID_KEYBOARD_SPACEBAR);
        return ok;
    }
    uint16_t units[2];
    unsigned count = 1;
    units[0] = (uint16_t)cp;
    if(cp > 0xFFFF) {
        units[0] = (uint16_t)(0xD800 + ((cp - 0x10000) >> 10));
        units[1] = (uint16_t)(0xDC00 + ((cp - 0x10000) & 0x3FF));
        count = 2;
    }
    unsigned per_hold = mode == HamUnicodeMac ? count : 1;
    for(unsigned i = 0; i < count; i += per_hold) {
        ok &= furi_hal_hid_kb_press(KEY_MOD_LEFT_ALT);
        furi_delay_ms(UNICODE_STEP_MS);
        if(mode == HamUnicodeWindows) ok &= tap(HID_KEYPAD_PLUS);
        for(unsigned j = 0; j < per_hold; ++j)
            ok &= tap_hex(units[i + j], 4);
        ok &= furi_hal_hid_kb_release(KEY_MOD_LEFT_ALT);
        furi_delay_ms(UNICODE_STEP_MS);
    }
    return ok;
}
static bool dispatch(const HamEngine* engine, HamEvent event) {
    if(event.character >= 0x80) {
        if(event.kind == HamKeyDown)
            return type_unicode(engine->profile.unicode_input, event.character);
        if(event.kind == HamKeyUp) return true;
    }
    uint16_t key = event.character == '\b' ? HID_KEYBOARD_DELETE :
                                             HID_ASCII_TO_KEY(event.character);
    switch(event.kind) {
    case HamKeyDown:
        return furi_hal_hid_kb_press(key);
    case HamKeyUp:
        return furi_hal_hid_kb_release(key);
    case HamMouseMove:
        return furi_hal_hid_mouse_move(event.dx, event.dy);
    case HamClickDown:
        return furi_hal_hid_mouse_press(HID_MOUSE_BTN_LEFT);
    case HamClickUp:
        return furi_hal_hid_mouse_release(HID_MOUSE_BTN_LEFT);
    default:
        return true;
    }
}
static void input_callback(InputEvent* event, void* context) {
    HamApp* app = context;
    /* Back bypasses the queue so a repeat flood cannot delay or drop it. A short press (on
       release, so it cannot leak into the file browser) opens the file picker; a long press exits.
       Never block the GUI callback waiting for the app to consume input. */
    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort)
            furi_event_flag_set(app->control, 2);
        else if(event->type == InputTypeLong)
            furi_event_flag_set(app->control, 1);
    } else if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        furi_message_queue_put(app->input, event, 0);
    }
}
static void draw_callback(Canvas* canvas, void* context) {
    HamApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const HamEngine* e = &app->engine;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    unsigned pose = e->running ? (furi_get_tick() / 220) % 2 : 0;
#if HAM_ENABLE_PREVIEW
    if(app->capture && e->running) pose = app->capture_pose;
#endif
    canvas_draw_icon(canvas, 3 + pose, 1 + (pose ? 0 : 1), &I_ham);
    canvas_draw_str(canvas, 18, 11, "HAM");
    canvas_set_font(canvas, FontSecondary);
    const char* status = app->usb_failed    ? "USB busy" :
                         !app->connected    ? "No USB" :
                         !app->text_name[0] ? "No text" :
                                              ham_episode_name(e);
    canvas_draw_str_aligned(canvas, 125, 11, AlignRight, AlignBottom, status);
    canvas_draw_str(canvas, 3, 19, app->text_name[0] ? app->text_name : "No text file");
    char number[12];
    snprintf(number, sizeof(number), "%u", e->profile.activity);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 60, 35, AlignRight, AlignBottom, number);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 64, 33, "% activity");
    if(!app->duration_selected) canvas_draw_str(canvas, 3, 29, ">");
    canvas_draw_frame(canvas, 4, 38, 120, 4);
    if(e->profile.activity) canvas_draw_box(canvas, 5, 39, e->profile.activity * 118 / 100, 2);
    if(app->duration_selected) canvas_draw_str(canvas, 3, 53, ">");
    canvas_draw_str(canvas, 12, 53, "Time");
    char duration[12];
    unsigned seconds = e->profile.duration_seconds;
    if(seconds) {
        if(seconds % 3600 == 0)
            snprintf(duration, sizeof(duration), "%uh", seconds / 3600);
        else if(seconds % 60 == 0)
            snprintf(duration, sizeof(duration), "%um", seconds / 60);
        else
            snprintf(duration, sizeof(duration), "%us", seconds);
        canvas_draw_str(canvas, 40, 53, duration);
    } else {
        /* Draw infinity explicitly; the device font does not contain Unicode infinity. */
        static const int8_t points[][2] = {
            {0, 3},
            {1, 1},
            {3, 1},
            {5, 3},
            {7, 5},
            {9, 5},
            {10, 3},
            {9, 1},
            {7, 1},
            {5, 3},
            {3, 5},
            {1, 5},
            {0, 3}};
        for(unsigned i = 1; i < COUNT_OF(points); ++i)
            canvas_draw_line(
                canvas,
                41 + points[i - 1][0],
                45 + points[i - 1][1],
                41 + points[i][0],
                45 + points[i][1]);
    }
    uint64_t elapsed = e->elapsed / 1000;
    uint64_t clock_seconds = seconds ? (elapsed < seconds ? seconds - elapsed : 0) : elapsed;
    char clock[28];
    if(clock_seconds >= 3600)
        snprintf(
            clock,
            sizeof(clock),
            "%lu:%02u:%02u",
            (unsigned long)(clock_seconds / 3600),
            (unsigned)(clock_seconds / 60 % 60),
            (unsigned)(clock_seconds % 60));
    else
        snprintf(
            clock,
            sizeof(clock),
            "%u:%02u %s",
            (unsigned)(clock_seconds / 60),
            (unsigned)(clock_seconds % 60),
            seconds ? "left" : "run");
    canvas_draw_str_aligned(canvas, 124, 53, AlignRight, AlignBottom, clock);
    canvas_draw_str(
        canvas,
        4,
        64,
        e->complete ? "OK  New session" :
        e->running  ? "OK  Pause" :
                      "OK  Start");
    canvas_draw_str_aligned(canvas, 124, 64, AlignRight, AlignBottom, "Back  Files");
#if HAM_ENABLE_PREVIEW
    if(app->capture && canvas_get_buffer_size(canvas) == sizeof(app->frame)) {
        memcpy(app->frame, canvas_get_buffer(canvas), sizeof(app->frame));
        app->captured = true;
    }
#endif
    furi_mutex_release(app->mutex);
}

int32_t ham_app(void* context) {
    HamApp* app = calloc(1, sizeof(HamApp));
    bool is_preview = false;
#if HAM_ENABLE_PREVIEW
    /* Diagnostic rendering mode: captures the actual device canvas without HID output. */
    app->capture = context && !strncmp((const char*)context, "preview", 7);
    is_preview = app->capture;
#else
    UNUSED(context);
#endif
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input = furi_message_queue_alloc(16, sizeof(InputEvent));
    app->control = furi_event_flag_alloc();
    HamProfile profile = load_profile(app);
    HamTextSource source = {text_next, text_rewind, &app->text};
    ham_init_source(
        &app->engine, profile, source, profile.seed ? profile.seed : furi_hal_random_get());
    if(app->text_path[0]) {
        char saved[TEXT_PATH_SIZE];
        strcpy(saved, app->text_path);
        app->text_path[0] = 0;
        use_text(app, saved); /* A moved or emptied file just means asking again below. */
    }
#if HAM_ENABLE_PREVIEW
    if(app->capture) strcpy(app->text_name, "notes.txt");
#endif
    /* Backing out of the picker with nothing chosen leaves the app. */
    if(!is_preview && !app->text.file && !choose_text(app)) furi_event_flag_set(app->control, 1);
#if HAM_ENABLE_PREVIEW
    if(app->capture && strstr((const char*)context, "running")) {
        app->engine.running =
            true; /* Render-only diagnostics: engine is never ticked or dispatched. */
        app->capture_pose = strstr((const char*)context, "-b") ? 1 : 0;
    }
    if(app->capture && strstr((const char*)context, "infinite")) {
        app->engine.profile.duration_seconds = 0;
        app->duration_selected = true;
    }
#endif
    FuriHalUsbInterface* previous_usb = furi_hal_usb_get_config();
    app->usb_failed = !is_preview && !furi_hal_usb_set_config(&usb_hid, NULL);
    Gui* gui = furi_record_open(RECORD_GUI);
    ViewPort* view = view_port_alloc();
    view_port_draw_callback_set(view, draw_callback, app);
    view_port_input_callback_set(view, input_callback, app);
    gui_add_view_port(gui, view, GuiLayerFullscreen);
    bool exit = false;
    uint32_t redraw = 0;
#if HAM_ENABLE_PREVIEW
    uint32_t opened = furi_get_tick();
#endif
    while(!exit) {
        InputEvent input;
        bool pick_text = false;
        FuriStatus received = furi_message_queue_get(app->input, &input, 10);
        uint32_t flags = furi_event_flag_get(app->control);
        exit = (flags & 1) != 0;
        if(!exit && (flags & 2)) {
            furi_event_flag_clear(app->control, 2);
            pick_text = true;
        }
        uint32_t now = furi_get_tick();
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        bool connected = is_preview || (!app->usb_failed && furi_hal_hid_is_connected());
        if(!connected && app->engine.running) {
            release_inputs();
            ham_pause(&app->engine);
        }
        app->connected = connected;
#if HAM_ENABLE_PREVIEW
        if(is_preview) {
            exit = exit || now - opened > 800;
        } else
#endif
            if(!exit && received == FuriStatusOk) {
            if(input.key == InputKeyBack)
                exit = true;
            else if(input.key == InputKeyUp)
                app->duration_selected = false;
            else if(input.key == InputKeyDown)
                app->duration_selected = true;
            else if(input.key == InputKeyLeft || input.key == InputKeyRight) {
                if(app->duration_selected) {
                    app->engine.profile.duration_seconds = ham_duration_step(
                        app->engine.profile.duration_seconds, input.key == InputKeyRight ? 1 : -1);
                } else {
                    int a =
                        (int)app->engine.profile.activity + (input.key == InputKeyRight ? 5 : -5);
                    ham_activity(&app->engine, a < 0 ? 0 : a > 100 ? 100 : a, now);
                    if(!app->engine.running && !app->usb_failed) release_inputs();
                }
            } else if(input.key == InputKeyOk && input.type == InputTypeShort) {
                if(app->engine.running) {
                    release_inputs();
                    ham_pause(&app->engine);
                } else if(connected && app->text.file) {
                    if(app->engine.complete) {
                        HamProfile current = app->engine.profile;
                        HamTextSource again = {text_next, text_rewind, &app->text};
                        ham_init_source(
                            &app->engine,
                            current,
                            again,
                            current.seed ? current.seed : furi_hal_random_get());
                    }
                    ham_start(&app->engine, now);
                }
            }
        }
        if(pick_text && app->engine.running) {
            release_inputs();
            ham_pause(&app->engine);
        }
        bool was_running = app->engine.running;
        if(!exit && !is_preview) {
            HamEvent event = ham_tick(&app->engine, now);
            if(!dispatch(&app->engine, event)) {
                release_inputs();
                ham_pause(&app->engine);
            }
            if(was_running && !app->engine.running) release_inputs();
        }
        furi_mutex_release(app->mutex);
        if(pick_text) {
            /* The file browser takes over the screen, so the engine stays paused meanwhile. */
            if(!choose_text(app)) exit = true; /* Back from the picker returns to app selection. */
            view_port_update(view);
        }
        if(now - redraw >= 100 || received == FuriStatusOk) {
            view_port_update(view);
            redraw = now;
        }
    }
    if(!app->usb_failed && !is_preview) release_inputs();
    view_port_enabled_set(view, false);
    gui_remove_view_port(gui, view);
    view_port_free(view);
    furi_record_close(RECORD_GUI);
    if(!app->usb_failed && !is_preview) furi_hal_usb_set_config(previous_usb, NULL);
    if(!is_preview && !save_profile(&app->engine.profile, app->text_path)) {
        DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
        dialog_message_show_storage_error(dialogs, "Could not save\nHAM settings.");
        furi_record_close(RECORD_DIALOGS);
    }
#if HAM_ENABLE_PREVIEW
    if(app->capture && app->captured) {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        File* file = storage_file_alloc(storage);
        if(storage_file_open(file, HAM_DIR "/preview.bin", FSAM_WRITE, FSOM_CREATE_ALWAYS))
            storage_file_write(file, app->frame, sizeof(app->frame));
        storage_file_close(file);
        storage_file_free(file);
        furi_record_close(RECORD_STORAGE);
    }
#endif
    text_close(&app->text);
    furi_message_queue_free(app->input);
    furi_event_flag_free(app->control);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
