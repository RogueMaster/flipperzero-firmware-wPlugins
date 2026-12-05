#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <storage/storage.h>
#include <notification/notification_messages.h>
#include <nfc/nfc.h>
#include <nfc/nfc_device.h>
#include <nfc/nfc_listener.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight.h>
#include <nfc/protocols/mf_ultralight/mf_ultralight_listener.h>
#include <stdlib.h>
#include <string.h>

#define ROOT_PATH    EXT_PATH("nfc/Amiibo/By_Game")
#define MAX_ENTRIES  400
#define MAX_NAME_LEN 64
#define MAX_DEPTH    16
#define ABOUT_INDEX  (UINT32_MAX - 1)

#define TAG_PAGES       135
#define DATA_FIRST_PAGE 4
#define DATA_LAST_PAGE  129
#define MAX_FILE_SIZE   16384
#define BASELINE_DIR    EXT_PATH("apps_data/nfc_figure_browser/baseline")

typedef enum {
    ViewMenu,
    ViewEmulate,
    ViewAbout,
} AppView;

typedef enum {
    EventReset = 1,
} AppEvent;

typedef enum {
    ResetNone,
    ResetOk,
    ResetFailed,
} ResetState;

typedef struct {
    char name[MAX_NAME_LEN];
    bool is_dir;
} Entry;

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    Submenu* submenu;
    Widget* widget;
    View* about_view;
    int32_t about_scroll;
    Storage* storage;
    NotificationApp* notifications;

    FuriString* path;
    Entry* entries;
    size_t entry_count;
    uint32_t selected;
    uint32_t selected_stack[MAX_DEPTH];
    size_t depth;

    Nfc* nfc;
    NfcDevice* device;
    NfcListener* listener;
    AppView current;

    FuriString* emu_path;
    char emu_label[MAX_NAME_LEN];
    bool emu_active;
    uint8_t snapshot[TAG_PAGES][4];
    ResetState reset_state;
    volatile uint8_t auth_ok;
    volatile uint8_t auth_bad;
    uint32_t shown_sig;
} App;

static void build_menu(App* app);

static int entry_cmp(const void* a, const void* b) {
    const Entry* ea = a;
    const Entry* eb = b;
    if(ea->is_dir != eb->is_dir) return ea->is_dir ? -1 : 1;
    return strcasecmp(ea->name, eb->name);
}

static void display_name(const char* src, char* dst, size_t len, bool strip_ext) {
    strlcpy(dst, src, len);
    if(strip_ext) {
        char* dot = strrchr(dst, '.');
        if(dot) *dot = '\0';
    }
    for(char* p = dst; *p; p++) {
        if(*p == '_') *p = ' ';
    }
}

static void load_entries(App* app) {
    app->entry_count = 0;
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, furi_string_get_cstr(app->path))) {
        FileInfo info;
        char name[MAX_NAME_LEN];
        while(app->entry_count < MAX_ENTRIES && storage_dir_read(dir, &info, name, sizeof(name))) {
            if(name[0] == '.') continue;
            bool is_dir = file_info_is_dir(&info);
            if(!is_dir) {
                size_t n = strlen(name);
                if(n < 5 || strcasecmp(name + n - 4, ".nfc") != 0) continue;
            }
            strlcpy(app->entries[app->entry_count].name, name, MAX_NAME_LEN);
            app->entries[app->entry_count].is_dir = is_dir;
            app->entry_count++;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    for(size_t i = 1; i < app->entry_count; i++) {
        Entry tmp = app->entries[i];
        size_t j = i;
        while(j > 0 && entry_cmp(&app->entries[j - 1], &tmp) > 0) {
            app->entries[j] = app->entries[j - 1];
            j--;
        }
        app->entries[j] = tmp;
    }
}

static MfUltralightData* live_data(App* app) {
    return (MfUltralightData*)nfc_device_get_data(app->device, NfcProtocolMfUltralight);
}

// Counts the console's password logins so a failing write can be told apart from a failing login.
static NfcCommand listener_callback(NfcGenericEvent event, void* context) {
    App* app = context;
    if(event.protocol == NfcProtocolMfUltralight) {
        const MfUltralightListenerEvent* mfu = event.event_data;
        if(mfu->type == MfUltralightListenerEventTypeAuth) {
            const MfUltralightData* d = live_data(app);
            bool match = memcmp(mfu->data->password.data, d->page[133].data, 4) == 0;
            if(match) {
                if(app->auth_ok < 99) app->auth_ok++;
            } else if(app->auth_bad < 99) {
                app->auth_bad++;
            }
        }
    }
    return NfcCommandContinue;
}

static void listener_begin(App* app) {
    app->listener = nfc_listener_alloc(app->nfc, NfcProtocolMfUltralight, live_data(app));
    nfc_listener_start(app->listener, listener_callback, app);
}

static void listener_end(App* app) {
    if(app->listener) {
        nfc_listener_stop(app->listener);
        // The listener emulates its own copy of the tag, so bring any console writes back.
        nfc_device_set_data(
            app->device,
            NfcProtocolMfUltralight,
            nfc_listener_get_data(app->listener, NfcProtocolMfUltralight));
        nfc_listener_free(app->listener);
        app->listener = NULL;
    }
}

// The tag as the console currently sees it.
static const MfUltralightData* current_data(App* app) {
    if(app->listener) {
        return nfc_listener_get_data(app->listener, NfcProtocolMfUltralight);
    }
    return live_data(app);
}

static char* read_all(App* app, const char* path, size_t* size_out) {
    File* f = storage_file_alloc(app->storage);
    char* buf = NULL;
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(f);
        if(size > 0 && size <= MAX_FILE_SIZE) {
            buf = malloc(size + 1);
            if(storage_file_read(f, buf, size) == size) {
                buf[size] = '\0';
                *size_out = size;
            } else {
                free(buf);
                buf = NULL;
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    return buf;
}

static bool is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}

static uint8_t hex_val(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    return (c | 0x20) - 'a' + 10;
}

// Locates the 11-character value of every "Page N: XX XX XX XX" line. NUL-terminated buffer.
static bool index_pages(char* buf, size_t size, char* values[TAG_PAGES]) {
    size_t i = 0;
    while(i < size) {
        char* line = buf + i;
        size_t j = i;
        while(j < size && buf[j] != '\n')
            j++;
        if(strncmp(line, "Page ", 5) == 0) {
            char* p = line + 5;
            uint32_t n = 0;
            while(*p >= '0' && *p <= '9' && n < 1000)
                n = n * 10 + (*p++ - '0');
            char* v = p + 2;
            if(*p == ':' && p[1] == ' ' && n < TAG_PAGES && v + 11 <= buf + size) {
                bool good = true;
                for(int k = 0; k < 11; k++) {
                    good &= (k % 3 == 2) ? (v[k] == ' ') : is_hex(v[k]);
                }
                if(good) values[n] = v;
            }
        }
        i = j + 1;
    }
    for(size_t pg = DATA_FIRST_PAGE; pg <= DATA_LAST_PAGE; pg++) {
        if(!values[pg]) return false;
    }
    return true;
}

static bool read_pages(App* app, const char* path, uint8_t pages[TAG_PAGES][4]) {
    size_t size = 0;
    char* buf = read_all(app, path, &size);
    if(!buf) return false;
    char* values[TAG_PAGES] = {0};
    bool ok = index_pages(buf, size, values);
    if(ok) {
        for(size_t pg = DATA_FIRST_PAGE; pg <= DATA_LAST_PAGE; pg++) {
            for(int b = 0; b < 4; b++) {
                pages[pg][b] = (hex_val(values[pg][b * 3]) << 4) | hex_val(values[pg][b * 3 + 1]);
            }
        }
    }
    free(buf);
    return ok;
}

// Rewrites only the data page lines (4-129) in place; every other byte of the file is untouched.
static bool patch_file(App* app, const char* path, uint8_t pages[TAG_PAGES][4]) {
    size_t size = 0;
    char* buf = read_all(app, path, &size);
    if(!buf) return false;
    char* values[TAG_PAGES] = {0};
    bool ok = index_pages(buf, size, values);
    if(ok) {
        static const char digits[] = "0123456789ABCDEF";
        for(size_t pg = DATA_FIRST_PAGE; pg <= DATA_LAST_PAGE; pg++) {
            for(int b = 0; b < 4; b++) {
                values[pg][b * 3] = digits[pages[pg][b] >> 4];
                values[pg][b * 3 + 1] = digits[pages[pg][b] & 0x0F];
            }
        }
        File* f = storage_file_alloc(app->storage);
        ok = storage_file_open(f, path, FSAM_READ_WRITE, FSOM_OPEN_EXISTING) &&
             storage_file_write(f, buf, size) == size;
        storage_file_close(f);
        storage_file_free(f);
    }
    free(buf);
    return ok;
}

static void baseline_path(const char* file_path, FuriString* out) {
    const char* rel = file_path + strlen(ROOT_PATH);
    if(*rel == '/') rel++;
    furi_string_set(out, BASELINE_DIR "/");
    for(; *rel; rel++)
        furi_string_push_back(out, *rel == '/' ? '~' : *rel);
}

// Keeps one untouched copy of the file, taken before the first time its data is changed.
static bool ensure_baseline(App* app, const char* path) {
    FuriString* b = furi_string_alloc();
    baseline_path(path, b);
    bool ok = storage_file_exists(app->storage, furi_string_get_cstr(b));
    if(!ok) {
        storage_simply_mkdir(app->storage, EXT_PATH("apps_data"));
        storage_simply_mkdir(app->storage, EXT_PATH("apps_data/nfc_figure_browser"));
        storage_simply_mkdir(app->storage, BASELINE_DIR);
        ok = storage_common_copy(app->storage, path, furi_string_get_cstr(b)) == FSE_OK;
    }
    furi_string_free(b);
    return ok;
}

static void take_snapshot(App* app) {
    const MfUltralightData* d = live_data(app);
    for(size_t pg = 0; pg < TAG_PAGES; pg++) {
        memcpy(app->snapshot[pg], d->page[pg].data, 4);
    }
}

static size_t changed_pages(App* app) {
    const MfUltralightData* d = current_data(app);
    size_t count = 0;
    for(size_t pg = DATA_FIRST_PAGE; pg <= DATA_LAST_PAGE; pg++) {
        if(memcmp(app->snapshot[pg], d->page[pg].data, 4) != 0) count++;
    }
    return count;
}

static bool data_changed(App* app) {
    return changed_pages(app) > 0;
}

// Call with the listener stopped.
static void persist_changes(App* app) {
    if(!data_changed(app)) return;
    const MfUltralightData* d = live_data(app);
    uint8_t pages[TAG_PAGES][4];
    for(size_t pg = DATA_FIRST_PAGE; pg <= DATA_LAST_PAGE; pg++) {
        memcpy(pages[pg], d->page[pg].data, 4);
    }
    const char* path = furi_string_get_cstr(app->emu_path);
    if(ensure_baseline(app, path) && patch_file(app, path, pages)) {
        take_snapshot(app);
        notification_message(app->notifications, &sequence_success);
    } else {
        notification_message(app->notifications, &sequence_error);
    }
}

// Call with the listener stopped. Restores the untouched copy, or the file itself if never changed.
static bool reset_owner(App* app) {
    const char* path = furi_string_get_cstr(app->emu_path);
    FuriString* b = furi_string_alloc();
    baseline_path(path, b);
    bool from_baseline = storage_file_exists(app->storage, furi_string_get_cstr(b));
    uint8_t pages[TAG_PAGES][4];
    bool ok = read_pages(app, from_baseline ? furi_string_get_cstr(b) : path, pages);
    furi_string_free(b);
    if(ok && from_baseline) ok = patch_file(app, path, pages);
    if(ok) {
        MfUltralightData* d = live_data(app);
        for(size_t pg = DATA_FIRST_PAGE; pg <= DATA_LAST_PAGE; pg++) {
            memcpy(d->page[pg].data, pages[pg], 4);
        }
        take_snapshot(app);
    }
    return ok;
}

static void stop_emulation(App* app) {
    listener_end(app);
    if(app->emu_active) {
        persist_changes(app);
        app->emu_active = false;
    }
    notification_message(app->notifications, &sequence_blink_stop);
}

static uint32_t screen_signature(App* app) {
    return (changed_pages(app) << 16) | (app->auth_ok << 8) | app->auth_bad |
           ((uint32_t)app->reset_state << 28);
}

static void reset_button_callback(GuiButtonType result, InputType type, void* context) {
    UNUSED(result);
    App* app = context;
    if(type == InputTypeShort) view_dispatcher_send_custom_event(app->dispatcher, EventReset);
}

static void draw_emulate_widget(App* app) {
    app->shown_sig = screen_signature(app);
    size_t changed = changed_pages(app);
    char status[32];
    char diag[32];
    if(changed > 0) {
        snprintf(status, sizeof(status), "Changed %u - Back saves", (unsigned)changed);
    } else if(app->reset_state == ResetOk) {
        snprintf(status, sizeof(status), "Owner data reset");
    } else if(app->reset_state == ResetFailed) {
        snprintf(status, sizeof(status), "Reset failed");
    } else {
        snprintf(status, sizeof(status), "Hold to reader");
    }
    snprintf(diag, sizeof(diag), "Login ok:%u bad:%u", app->auth_ok, app->auth_bad);

    widget_reset(app->widget);
    widget_add_string_element(
        app->widget, 64, 0, AlignCenter, AlignTop, FontPrimary, "Emulating figure");
    widget_add_string_multiline_element(
        app->widget, 64, 13, AlignCenter, AlignTop, FontSecondary, app->emu_label);
    widget_add_string_element(app->widget, 64, 32, AlignCenter, AlignTop, FontSecondary, status);
    widget_add_string_element(app->widget, 64, 42, AlignCenter, AlignTop, FontSecondary, diag);
    widget_add_button_element(app->widget, GuiButtonTypeLeft, "Reset", reset_button_callback, app);
}

static void start_emulation(App* app, const Entry* entry) {
    FuriString* file =
        furi_string_alloc_printf("%s/%s", furi_string_get_cstr(app->path), entry->name);
    display_name(entry->name, app->emu_label, sizeof(app->emu_label), true);

    widget_reset(app->widget);
    bool ok = nfc_device_load(app->device, furi_string_get_cstr(file)) &&
              nfc_device_get_protocol(app->device) == NfcProtocolMfUltralight &&
              live_data(app)->pages_total == TAG_PAGES;

    if(ok) {
        furi_string_set(app->emu_path, file);
        take_snapshot(app);
        app->emu_active = true;
        app->reset_state = ResetNone;
        app->auth_ok = 0;
        app->auth_bad = 0;
        listener_begin(app);
        notification_message(app->notifications, &sequence_blink_start_magenta);
        draw_emulate_widget(app);
    } else {
        widget_add_string_element(
            app->widget, 64, 14, AlignCenter, AlignTop, FontPrimary, "Load failed");
        widget_add_string_multiline_element(
            app->widget, 64, 32, AlignCenter, AlignTop, FontSecondary, app->emu_label);
    }

    furi_string_free(file);
    app->current = ViewEmulate;
    view_dispatcher_switch_to_view(app->dispatcher, ViewEmulate);
}

#define ABOUT_HEIGHT 80
#define ABOUT_STEP   8

static void draw_triforce(Canvas* c, int cx, int top) {
    // Three solid triangles (side 10px) forming the Triforce, apex at (cx, top).
    for(int r = 0; r < 6; r++) {
        canvas_draw_line(c, cx - r, top + r, cx + r, top + r);
        canvas_draw_line(c, cx - 6 - r, top + 6 + r, cx - 6 + r, top + 6 + r);
        canvas_draw_line(c, cx + 6 - r, top + 6 + r, cx + 6 + r, top + 6 + r);
    }
}

static void about_draw(Canvas* c, void* model) {
    int32_t* scroll = model;
    int y = -*scroll;
    canvas_clear(c);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, y + 3, AlignCenter, AlignTop, "NFC Figure Browser");
    canvas_set_font(c, FontSecondary);
    static const char* const lines[] = {
        "Not affiliated with or",
        "endorsed by Nintendo.",
        "Characters are (c) their",
        "respective owners.",
    };
    for(size_t i = 0; i < sizeof(lines) / sizeof(lines[0]); i++) {
        canvas_draw_str_aligned(c, 64, y + 18 + i * 10, AlignCenter, AlignTop, lines[i]);
    }
    draw_triforce(c, 64, y + 62);
    // scrollbar
    int track = 64 - 4;
    int thumb = track * 64 / ABOUT_HEIGHT;
    int pos = (track - thumb) * *scroll / (ABOUT_HEIGHT - 64);
    canvas_draw_line(c, 126, 2, 126, 61);
    canvas_draw_box(c, 125, 2 + pos, 3, thumb);
}

static bool about_input(InputEvent* e, void* context) {
    App* app = context;
    if(e->type != InputTypePress && e->type != InputTypeRepeat) return false;
    if(e->key == InputKeyDown) {
        if(app->about_scroll < ABOUT_HEIGHT - 64) app->about_scroll += ABOUT_STEP;
    } else if(e->key == InputKeyUp) {
        if(app->about_scroll > 0) app->about_scroll -= ABOUT_STEP;
    } else {
        return false;
    }
    with_view_model(app->about_view, int32_t * m, { *m = app->about_scroll; }, true);
    return true;
}

static void show_about(App* app) {
    app->about_scroll = 0;
    with_view_model(app->about_view, int32_t * m, { *m = 0; }, true);
    app->current = ViewAbout;
    view_dispatcher_switch_to_view(app->dispatcher, ViewAbout);
}

static void submenu_callback(void* context, uint32_t index) {
    App* app = context;
    if(index == ABOUT_INDEX) {
        app->selected = app->entry_count;
        show_about(app);
        return;
    }
    if(index >= app->entry_count) return;
    app->selected = index;
    Entry* entry = &app->entries[index];
    if(entry->is_dir) {
        if(app->depth >= MAX_DEPTH) return;
        app->selected_stack[app->depth++] = index;
        furi_string_cat_printf(app->path, "/%s", entry->name);
        app->selected = 0;
        build_menu(app);
    } else {
        start_emulation(app, entry);
    }
}

static void build_menu(App* app) {
    load_entries(app);
    submenu_reset(app->submenu);

    const char* p = furi_string_get_cstr(app->path);
    const char* slash = strrchr(p, '/');
    char header[MAX_NAME_LEN];
    bool at_root = furi_string_cmp_str(app->path, ROOT_PATH) == 0;
    if(at_root) {
        strlcpy(header, "Games", sizeof(header));
    } else {
        display_name(slash ? slash + 1 : p, header, sizeof(header), false);
    }
    submenu_set_header(app->submenu, header);

    if(app->entry_count == 0) {
        submenu_add_item(app->submenu, "(empty / missing folder)", UINT32_MAX, NULL, NULL);
    }
    for(size_t i = 0; i < app->entry_count; i++) {
        char label[MAX_NAME_LEN + 4];
        char name[MAX_NAME_LEN];
        display_name(app->entries[i].name, name, sizeof(name), !app->entries[i].is_dir);
        snprintf(label, sizeof(label), app->entries[i].is_dir ? "[%s]" : "%s", name);
        submenu_add_item(app->submenu, label, i, submenu_callback, app);
    }
    if(at_root) {
        submenu_add_item(app->submenu, "About", ABOUT_INDEX, submenu_callback, app);
    }
    submenu_set_selected_item(app->submenu, app->selected);

    app->current = ViewMenu;
    view_dispatcher_switch_to_view(app->dispatcher, ViewMenu);
}

static bool custom_event_callback(void* context, uint32_t event) {
    App* app = context;
    if(event != EventReset || app->current != ViewEmulate || !app->emu_active) return false;
    listener_end(app);
    bool ok = reset_owner(app);
    app->reset_state = ok ? ResetOk : ResetFailed;
    app->auth_ok = 0;
    app->auth_bad = 0;
    notification_message(app->notifications, ok ? &sequence_success : &sequence_error);
    listener_begin(app);
    draw_emulate_widget(app);
    return true;
}

static void tick_callback(void* context) {
    App* app = context;
    if(app->current != ViewEmulate || !app->emu_active) return;
    if(screen_signature(app) != app->shown_sig) draw_emulate_widget(app);
}

static bool navigation_callback(void* context) {
    App* app = context;
    if(app->current == ViewEmulate) {
        stop_emulation(app);
        build_menu(app);
        return true;
    }
    if(app->current == ViewAbout) {
        build_menu(app);
        return true;
    }
    if(furi_string_cmp_str(app->path, ROOT_PATH) == 0) {
        view_dispatcher_stop(app->dispatcher);
        return true;
    }
    size_t pos = furi_string_search_rchar(app->path, '/');
    if(pos != FURI_STRING_FAILURE) furi_string_left(app->path, pos);
    app->selected = app->depth > 0 ? app->selected_stack[--app->depth] : 0;
    build_menu(app);
    return true;
}

int32_t nfc_figure_browser_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));

    app->entries = malloc(sizeof(Entry) * MAX_ENTRIES);
    app->path = furi_string_alloc_set(ROOT_PATH);
    app->emu_path = furi_string_alloc();
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->nfc = nfc_alloc();
    app->device = nfc_device_alloc();

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, navigation_callback);
    view_dispatcher_set_custom_event_callback(app->dispatcher, custom_event_callback);
    view_dispatcher_set_tick_event_callback(app->dispatcher, tick_callback, 500);

    app->submenu = submenu_alloc();
    app->widget = widget_alloc();
    app->about_view = view_alloc();
    view_allocate_model(app->about_view, ViewModelTypeLocking, sizeof(int32_t));
    view_set_context(app->about_view, app);
    view_set_draw_callback(app->about_view, about_draw);
    view_set_input_callback(app->about_view, about_input);
    view_dispatcher_add_view(app->dispatcher, ViewMenu, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->dispatcher, ViewEmulate, widget_get_view(app->widget));
    view_dispatcher_add_view(app->dispatcher, ViewAbout, app->about_view);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    build_menu(app);
    view_dispatcher_run(app->dispatcher);

    stop_emulation(app);
    view_dispatcher_remove_view(app->dispatcher, ViewMenu);
    view_dispatcher_remove_view(app->dispatcher, ViewEmulate);
    view_dispatcher_remove_view(app->dispatcher, ViewAbout);
    submenu_free(app->submenu);
    widget_free(app->widget);
    view_free(app->about_view);
    view_dispatcher_free(app->dispatcher);
    nfc_device_free(app->device);
    nfc_free(app->nfc);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    furi_string_free(app->path);
    furi_string_free(app->emu_path);
    free(app->entries);
    free(app);
    return 0;
}
