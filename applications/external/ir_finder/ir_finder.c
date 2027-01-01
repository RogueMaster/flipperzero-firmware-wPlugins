#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include <dialogs/dialogs.h>
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <infrared.h>
#include <infrared_transmit.h>

#define LIB_PATH EXT_PATH("infrared/assets/tv.ir")
#define IR_DIR   EXT_PATH("infrared")
#define BATCH    16
#define GAP_MS   150

typedef struct {
    bool raw;
    InfraredMessage msg;
    uint32_t* timings;
    uint32_t count, freq;
    float duty;
} Signal;

typedef enum {
    Ready,
    Sending,
    Ask,
    Confirm,
    SaveMenu,
    Saved,
    NotFound,
    Error
} State;

typedef struct {
    FuriMessageQueue* queue;
    ViewPort* vp;
    Storage* storage;
    State state;
    size_t button, total, next, lo, hi, progress;
    bool narrowing;
    Gui* gui;
    FuriString* out; // remote file last chosen
    size_t choice; // save menu cursor
} App;

static const char* buttons[] = {"Vol_up", "Mute", "Ch_next", "Power", "Vol_dn", "Ch_prev"};

static bool read_signal(FlipperFormat* ff, Signal* s) {
    FuriString* v = furi_string_alloc();
    bool ok = false;
    memset(s, 0, sizeof(Signal));
    do {
        if(!flipper_format_read_string(ff, "type", v)) break;
        if(furi_string_equal_str(v, "parsed")) {
            if(!flipper_format_read_string(ff, "protocol", v)) break;
            s->msg.protocol = infrared_get_protocol_by_name(furi_string_get_cstr(v));
            if(!infrared_is_protocol_valid(s->msg.protocol)) break;
            if(!flipper_format_read_hex(ff, "address", (uint8_t*)&s->msg.address, 4)) break;
            if(!flipper_format_read_hex(ff, "command", (uint8_t*)&s->msg.command, 4)) break;
        } else {
            s->raw = true;
            if(!flipper_format_read_uint32(ff, "frequency", &s->freq, 1)) break;
            if(!flipper_format_read_float(ff, "duty_cycle", &s->duty, 1)) break;
            if(!flipper_format_get_value_count(ff, "data", &s->count)) break;
            if(!s->count || s->count > 1024) break;
            s->timings = malloc(s->count * sizeof(uint32_t));
            if(!flipper_format_read_uint32(ff, "data", s->timings, s->count)) break;
        }
        ok = true;
    } while(false);
    if(!ok) {
        free(s->timings);
        s->timings = NULL;
    }
    furi_string_free(v);
    return ok;
}

static void save_signal(App* app, const Signal* s) {
    const char* path = furi_string_get_cstr(app->out);
    storage_simply_mkdir(app->storage, IR_DIR);
    FlipperFormat* ff = flipper_format_file_alloc(app->storage);
    bool exists = storage_file_exists(app->storage, path);
    bool ok = exists ? flipper_format_file_open_append(ff, path) :
                       flipper_format_file_open_new(ff, path) &&
                           flipper_format_write_header_cstr(ff, "IR signals file", 1);
    const char* name = buttons[app->button];
    ok = ok && flipper_format_write_comment_cstr(ff, "") &&
         flipper_format_write_string_cstr(ff, "name", name) &&
         flipper_format_write_string_cstr(ff, "type", s->raw ? "raw" : "parsed");
    if(s->raw) {
        ok = ok && flipper_format_write_uint32(ff, "frequency", &s->freq, 1) &&
             flipper_format_write_float(ff, "duty_cycle", &s->duty, 1) &&
             flipper_format_write_uint32(ff, "data", s->timings, s->count);
    } else {
        ok = ok &&
             flipper_format_write_string_cstr(
                 ff, "protocol", infrared_get_protocol_name(s->msg.protocol)) &&
             flipper_format_write_hex(ff, "address", (const uint8_t*)&s->msg.address, 4) &&
             flipper_format_write_hex(ff, "command", (const uint8_t*)&s->msg.command, 4);
    }
    app->state = ok ? Saved : Error;
    flipper_format_free(ff);
}

// Walks the library. Counts matches, and sends (or saves) those in [from, to).
// Returns false if the user pressed Back.
static bool walk(App* app, size_t from, size_t to, bool save) {
    FlipperFormat* ff = flipper_format_buffered_file_alloc(app->storage);
    FuriString* name = furi_string_alloc();
    size_t i = 0;
    bool keep_going = true;
    if(flipper_format_buffered_file_open_existing(ff, LIB_PATH)) {
        while(keep_going && i < to && flipper_format_read_string(ff, "name", name)) {
            if(!furi_string_equal_str(name, buttons[app->button])) continue;
            if(i >= from) {
                Signal s;
                if(read_signal(ff, &s)) {
                    if(save) {
                        save_signal(app, &s);
                    } else {
                        if(s.raw)
                            infrared_send_raw_ext(s.timings, s.count, true, s.freq, s.duty);
                        else
                            infrared_send(&s.msg, 1);
                        app->progress = i + 1;
                        view_port_update(app->vp);
                        InputEvent e;
                        while(furi_message_queue_get(app->queue, &e, GAP_MS) == FuriStatusOk)
                            if(e.key == InputKeyBack) keep_going = false;
                    }
                    free(s.timings);
                }
            }
            i++;
        }
    }
    if(to == SIZE_MAX) app->total = i;
    furi_string_free(name);
    flipper_format_free(ff);
    return keep_going;
}

// Range currently being tested
static void range(App* app, size_t* from, size_t* to) {
    if(app->narrowing) {
        *from = app->lo;
        *to = app->lo + (app->hi - app->lo) / 2;
        if(app->hi - app->lo == 1) *to = app->hi;
    } else {
        *from = app->next;
        *to = MIN(app->next + BATCH, app->total);
    }
}

static void send_current(App* app) {
    size_t from, to;
    range(app, &from, &to);
    if(from >= to) {
        app->state = NotFound;
        return;
    }
    app->state = Sending;
    view_port_update(app->vp);
    if(!walk(app, from, to, false))
        app->state = Ready;
    else
        app->state = (app->narrowing && app->hi - app->lo == 1) ? Confirm : Ask;
}

static void answer(App* app, bool yes) {
    size_t from, to;
    range(app, &from, &to);
    if(!app->narrowing) {
        if(yes) {
            app->narrowing = true;
            app->lo = from;
            app->hi = to;
        } else {
            app->next = to;
        }
    } else if(yes) {
        app->hi = to;
    } else {
        app->lo = to;
    }
    send_current(app);
}

static const char* save_items[] = {"New remote", "Existing", "Last used"};

static void draw_list(Canvas* c, const char** items, size_t n, size_t sel, int top) {
    canvas_set_font(c, FontSecondary);
    for(size_t i = 0; i < n; i++) {
        int y = top + i * 14;
        if(i == sel) {
            canvas_draw_box(c, 0, y - 6, 64, 13);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str_aligned(c, 32, y, AlignCenter, AlignCenter, items[i]);
        canvas_set_color(c, ColorBlack);
    }
}

// Portrait screen: 64 wide, 128 tall
static void draw(Canvas* c, void* ctx) {
    App* app = ctx;
    char count[24] = "";
    const char* title = "";
    const char* l[3] = {"", "", ""};
    switch(app->state) {
    case Ready:
        title = "IR Finder";
        draw_list(c, buttons, COUNT_OF(buttons), app->button, 28);
        break;
    case SaveMenu:
        title = "Save to";
        // "Last used" only appears once something has been saved
        draw_list(c, save_items, furi_string_empty(app->out) ? 2 : 3, app->choice, 40);
        break;
    case Sending:
        title = "Sending";
        snprintf(count, sizeof(count), "%zu/%zu", app->progress, app->total);
        l[0] = "Back: stop";
        break;
    case Ask:
        title = "React?";
        l[0] = "OK: yes";
        l[1] = "Down: no";
        l[2] = "Up: resend";
        break;
    case Confirm:
        title = "This one?";
        l[0] = "OK: save";
        l[1] = "Down: no";
        l[2] = "Up: resend";
        break;
    case Saved:
        title = "Saved!";
        l[0] = "Back: menu";
        break;
    case NotFound:
        title = "No match";
        l[0] = "Back: menu";
        break;
    case Error:
        title = "File error";
        l[0] = "Check SD";
        l[1] = "Back: menu";
        break;
    }
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 32, 10, AlignCenter, AlignCenter, title);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(c, 32, 48, AlignCenter, AlignCenter, count);
    for(int i = 0; i < 3; i++)
        canvas_draw_str_aligned(c, 32, 80 + i * 14, AlignCenter, AlignCenter, l[i]);
}

typedef struct {
    ViewDispatcher* vd;
    bool ok;
} NameCtx;

static void name_done(void* ctx) {
    NameCtx* n = ctx;
    n->ok = true;
    view_dispatcher_stop(n->vd);
}

static bool name_back(void* ctx) {
    view_dispatcher_stop(((NameCtx*)ctx)->vd);
    return true;
}

// Shows the Flipper keyboard (landscape) and returns false if cancelled
static bool ask_name(App* app, char* buf, size_t size) {
    NameCtx n = {.vd = view_dispatcher_alloc(), .ok = false};
    TextInput* ti = text_input_alloc();
    text_input_set_header_text(ti, "Remote name");
    text_input_set_result_callback(ti, name_done, &n, buf, size, true);
    view_dispatcher_set_event_callback_context(n.vd, &n);
    view_dispatcher_set_navigation_event_callback(n.vd, name_back);
    view_dispatcher_add_view(n.vd, 0, text_input_get_view(ti));
    view_port_enabled_set(app->vp, false);
    view_dispatcher_attach_to_gui(n.vd, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(n.vd, 0);
    view_dispatcher_run(n.vd);
    view_dispatcher_remove_view(n.vd, 0);
    view_dispatcher_free(n.vd);
    text_input_free(ti);
    view_port_enabled_set(app->vp, true);
    return n.ok;
}

static bool pick_remote(App* app) {
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    DialogsFileBrowserOptions opts;
    dialog_file_browser_set_basic_options(&opts, ".ir", NULL);
    opts.base_path = IR_DIR;
    FuriString* start = furi_string_alloc_set(IR_DIR);
    FuriString* result = furi_string_alloc();
    bool ok = dialog_file_browser_show(dialogs, result, start, &opts);
    if(ok) furi_string_set(app->out, result);
    furi_string_free(start);
    furi_string_free(result);
    furi_record_close(RECORD_DIALOGS);
    return ok;
}

static void save_to(App* app) {
    if(app->choice == 0) {
        char name[32] = "";
        if(!ask_name(app, name, sizeof(name))) return;
        furi_string_printf(app->out, "%s/%s.ir", IR_DIR, name);
    } else if(app->choice == 1) {
        if(!pick_remote(app)) return;
    }
    app->state = Error; // stays if the signal can't be re-read
    walk(app, app->lo, app->hi, true);
}

static void input(InputEvent* e, void* ctx) {
    furi_message_queue_put(((App*)ctx)->queue, e, 0);
}

int32_t ir_finder_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->out = furi_string_alloc();
    app->vp = view_port_alloc();
    view_port_set_orientation(app->vp, ViewPortOrientationVertical);
    view_port_draw_callback_set(app->vp, draw, app);
    view_port_input_callback_set(app->vp, input, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->vp, GuiLayerFullscreen);

    const size_t n = COUNT_OF(buttons);
    InputEvent e;
    while(furi_message_queue_get(app->queue, &e, FuriWaitForever) == FuriStatusOk) {
        if(e.type != InputTypeShort) continue;
        if(e.key == InputKeyBack) {
            if(app->state == Ready) break;
            app->state = app->state == SaveMenu ? Confirm : Ready;
        } else if(app->state == Ready) {
            if(e.key == InputKeyUp) app->button = (app->button + n - 1) % n;
            if(e.key == InputKeyDown) app->button = (app->button + 1) % n;
            if(e.key == InputKeyOk) {
                app->next = 0;
                app->narrowing = false;
                walk(app, SIZE_MAX, SIZE_MAX, false); // count
                if(app->total)
                    send_current(app);
                else
                    app->state = Error;
            }
        } else if(app->state == Ask || app->state == Confirm) {
            if(e.key == InputKeyUp) send_current(app);
            if(app->state == Ask) {
                if(e.key == InputKeyOk)
                    answer(app, true);
                else if(e.key == InputKeyDown)
                    answer(app, false);
            } else if(e.key == InputKeyOk) {
                app->choice = 0;
                app->state = SaveMenu;
            } else if(e.key == InputKeyDown) {
                // False lead: carry on sweeping after it
                app->next = app->hi;
                app->narrowing = false;
                send_current(app);
            }
        } else if(app->state == SaveMenu) {
            size_t items = furi_string_empty(app->out) ? 2 : 3;
            if(e.key == InputKeyUp) app->choice = (app->choice + items - 1) % items;
            if(e.key == InputKeyDown) app->choice = (app->choice + 1) % items;
            if(e.key == InputKeyOk) save_to(app);
        }
        view_port_update(app->vp);
    }

    view_port_enabled_set(app->vp, false);
    gui_remove_view_port(app->gui, app->vp);
    view_port_free(app->vp);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    furi_message_queue_free(app->queue);
    furi_string_free(app->out);
    free(app);
    return 0;
}
