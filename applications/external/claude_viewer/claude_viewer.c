/* Claude Viewer: a dashboard for Claude plan limits. helper.py on the computer
 * writes the numbers to a file on the SD card; this app shows them and counts
 * down to the resets. */
#include "usage.h"

#include <furi.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#define USAGE_FILE     APP_DATA_PATH("usage.txt")
#define REQUEST_FILE   APP_DATA_PATH("refresh") /* asks the helper for an update */
#define NEVER_DIM_FILE APP_DATA_PATH("never_dim") /* exists while never dim is on */
#define HOLD_MS        3000
#define ANSWER_MS      20000
#define MESSAGE_MS     2500
#define READ_EVERY     3 /* seconds */
#define WARN_PERCENT   80
#define SITE           "github.com/tommfr38/"
#define PROJECT        "claude-viewer"

typedef enum {
    PopupNone,
    PopupHold,
    PopupAsking,
    PopupUpdated, /* this one and all below go away by themselves */
    PopupNoAnswer,
    PopupNeverDimOn,
    PopupNeverDimOff,
} Popup;

typedef enum {
    PageMain, /* the numbers, or the help page while there are none */
    PageHelp,
    PageAbout,
} Page;

typedef struct {
    FuriMessageQueue* queue;
    FuriMutex* lock; /* guards the fields below */
    Usage usage;
    Page page;
    Popup popup;
    uint32_t held; /* how long Up has been held, in ms */
} App;

static void draw_centered(Canvas* canvas, int y, const char* text) {
    canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignBottom, text);
}

static void draw_limit(Canvas* canvas, const UsageLimit* limit, int y, int bar, uint32_t now) {
    const uint32_t percent = usage_percent(limit, now);
    char text[16];
    canvas_draw_str(canvas, 0, y + 7, limit->name);
    snprintf(text, sizeof(text), "%lu%%", percent);
    canvas_draw_str_aligned(canvas, 64, y + 7, AlignRight, AlignBottom, text);
    if(limit->resets > now)
        /* Rounded up, so it matches the reset time minus the time on a clock. */
        usage_format_time(text, sizeof(text), limit->resets - now + 59);
    else
        snprintf(text, sizeof(text), limit->resets ? "reset" : "not started");
    canvas_draw_str_aligned(canvas, 128, y + 7, AlignRight, AlignBottom, text);

    canvas_draw_frame(canvas, 0, y + 9, 128, bar);
    canvas_draw_box(canvas, 1, y + 10, (126 * percent + 99) / 100, bar - 2);
}

static void draw_help(Canvas* canvas) {
    canvas_set_font(canvas, FontPrimary);
    draw_centered(canvas, 9, "Get your numbers");
    canvas_set_font(canvas, FontSecondary);
    draw_centered(canvas, 20, "On your computer, go to");
    draw_centered(canvas, 30, SITE);
    draw_centered(canvas, 40, PROJECT);
    draw_centered(canvas, 51, "Start the helper there and");
    draw_centered(canvas, 61, "plug in the Flipper.");
}

static void draw_about(Canvas* canvas) {
    canvas_set_font(canvas, FontPrimary);
    draw_centered(canvas, 9, "Claude Viewer " FAP_VERSION);
    canvas_set_font(canvas, FontSecondary);
    draw_centered(canvas, 20, "Made by tommfr38");
    draw_centered(canvas, 30, SITE);
    draw_centered(canvas, 40, PROJECT);
    draw_centered(canvas, 51, "Unofficial. Not made or");
    draw_centered(canvas, 61, "endorsed by Anthropic.");
}

static void draw_dashboard(Canvas* canvas, Usage usage) {
    const uint32_t now = furi_hal_rtc_get_timestamp();
    char text[24];

    /* The top right corner takes turns: credits spent, age of old numbers. */
    char corner[2][24] = {0};
    size_t turns = 0;
    if(usage.spent[0]) snprintf(corner[turns++], sizeof(corner[0]), "Spent %s", usage.spent);
    if(now >= usage.updated + 11 * 60) { /* the helper missed two updates */
        usage_format_time(corner[turns], sizeof(corner[0]), now - usage.updated);
        strlcat(corner[turns++], " old", sizeof(corner[0]));
    }
    const char* right = turns ? corner[now / 3 % turns] : "";
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 128, 9, AlignRight, AlignBottom, right);
    const int room = 128 - canvas_string_width(canvas, right) - 3;

    canvas_set_font(canvas, FontPrimary);
    snprintf(text, sizeof(text), "Claude %s", usage.plan);
    if(text[7] >= 'a' && text[7] <= 'z') text[7] -= 'a' - 'A';
    canvas_draw_str(canvas, 0, 9, canvas_string_width(canvas, text) <= room ? text : text + 7);
    canvas_set_font(canvas, FontSecondary);

    const bool roomy = usage.count < 3;
    for(size_t i = 0; i < usage.count; i++)
        draw_limit(
            canvas, &usage.limit[i], roomy ? 15 + 26 * i : 13 + 17 * i, roomy ? 10 : 6, now);
}

static void draw_popup(Canvas* canvas, Popup popup, uint32_t held) {
    static const char* const lines[][2] = {
        [PopupHold] = {"Keep holding for update.", NULL},
        [PopupAsking] = {"Updating...", NULL},
        [PopupUpdated] = {"Updated.", NULL},
        [PopupNoAnswer] = {"No answer.", "Is the helper running?"},
        [PopupNeverDimOn] = {"Never dim: on", NULL},
        [PopupNeverDimOff] = {"Never dim: off", NULL},
    };
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 2, 17, 124, 30);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, 3, 18, 122, 28, 3);
    canvas_set_font(canvas, FontSecondary);
    const bool one_line = popup != PopupHold && !lines[popup][1];
    draw_centered(canvas, one_line ? 35 : 30, lines[popup][0]);
    if(lines[popup][1]) draw_centered(canvas, 41, lines[popup][1]);
    if(popup == PopupHold) {
        canvas_draw_frame(canvas, 12, 35, 104, 6);
        canvas_draw_box(canvas, 13, 36, 102 * held / HOLD_MS, 4);
    }
}

static void draw_callback(Canvas* canvas, void* context) {
    App* app = context;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    const Usage usage = app->usage;
    const Page page = app->page;
    const Popup popup = app->popup;
    const uint32_t held = app->held;
    furi_mutex_release(app->lock);

    if(page == PageAbout)
        draw_about(canvas);
    else if(page == PageHelp || !usage.count)
        draw_help(canvas);
    else
        draw_dashboard(canvas, usage);
    if(popup != PopupNone) draw_popup(canvas, popup, held);
}

static void input_callback(InputEvent* input, void* context) {
    App* app = context;
    furi_message_queue_put(app->queue, input, 0);
}

static bool read_file(Storage* storage, Usage* usage) {
    char text[256];
    File* file = storage_file_alloc(storage);
    size_t size = 0;
    if(storage_file_open(file, USAGE_FILE, FSAM_READ, FSOM_OPEN_EXISTING))
        size = storage_file_read(file, text, sizeof(text) - 1);
    storage_file_close(file);
    storage_file_free(file);
    text[size] = 0;
    return usage_parse(usage, text);
}

static bool create_file(Storage* storage, const char* path) {
    File* file = storage_file_alloc(storage);
    const bool ok = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    storage_file_close(file);
    storage_file_free(file);
    return ok;
}

/* Buzzes when a limit gets nearly full, and when one starts over. */
static void
    check_alerts(NotificationApp* notifications, const Usage* old, const Usage* new, uint32_t now) {
    for(size_t i = 0; i < new->count&& i < old->count; i++) {
        const uint32_t before = usage_percent(&old->limit[i], now - 1);
        const uint32_t after = usage_percent(&new->limit[i], now);
        if(before < WARN_PERCENT && after >= WARN_PERCENT)
            notification_message(notifications, &sequence_double_vibro);
        else if(before && !after)
            notification_message(notifications, &sequence_single_vibro);
    }
}

int32_t claude_viewer_app(void* arg) {
    UNUSED(arg);
    App* app = malloc(sizeof(App));
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    NotificationApp* notifications = furi_record_open(RECORD_NOTIFICATION);
    read_file(storage, &app->usage);
    bool never_dim = storage_file_exists(storage, NEVER_DIM_FILE);
    if(never_dim) notification_message(notifications, &sequence_display_backlight_enforce_on);

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, app);
    view_port_input_callback_set(view_port, input_callback, app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    uint32_t last = furi_hal_rtc_get_timestamp();
    uint32_t since = 0; /* tick when the popup changed */
    uint32_t before = 0; /* age mark of the numbers when an update was requested */
    while(true) {
        InputEvent input;
        const bool pressed =
            furi_message_queue_get(app->queue, &input, app->popup == PopupHold ? 50 : 250) ==
            FuriStatusOk;
        if(pressed && input.type == InputTypeShort) {
            Page page = app->page;
            if(input.key == InputKeyBack) {
                /* Without numbers, the main page looks the same as the help page. */
                if(page == PageMain || (page == PageHelp && !app->usage.count)) break;
                page = PageMain;
            } else if(input.key == InputKeyOk) {
                page = page == PageHelp ? PageMain : PageHelp;
            } else if(input.key == InputKeyLeft) {
                page = page == PageAbout ? PageMain : PageAbout;
            }
            if(page != app->page) {
                furi_mutex_acquire(app->lock, FuriWaitForever);
                app->page = page;
                furi_mutex_release(app->lock);
                view_port_update(view_port);
            }
        }

        /* Only this thread changes popup and usage. */
        Popup popup = app->popup;
        const uint32_t waited = furi_get_tick() - since;
        if(pressed && input.key == InputKeyUp) {
            if(input.type == InputTypePress && popup != PopupAsking)
                popup = PopupHold;
            else if(input.type == InputTypeRelease && popup == PopupHold)
                popup = PopupNone;
        } else if(
            pressed && input.key == InputKeyDown && input.type == InputTypeShort &&
            popup != PopupHold && popup != PopupAsking) {
            never_dim = !never_dim;
            if(never_dim)
                create_file(storage, NEVER_DIM_FILE);
            else
                storage_simply_remove(storage, NEVER_DIM_FILE);
            notification_message(
                notifications,
                never_dim ? &sequence_display_backlight_enforce_on :
                            &sequence_display_backlight_enforce_auto);
            popup = never_dim ? PopupNeverDimOn : PopupNeverDimOff;
        } else if(popup == PopupHold && waited >= HOLD_MS) {
            before = app->usage.updated;
            popup = create_file(storage, REQUEST_FILE) ? PopupAsking : PopupNoAnswer;
        } else if(popup == PopupAsking && app->usage.updated != before) {
            popup = PopupUpdated;
        } else if(popup == PopupAsking && waited >= ANSWER_MS) {
            storage_simply_remove(storage, REQUEST_FILE);
            popup = PopupNoAnswer;
        } else if(popup >= PopupUpdated && waited >= MESSAGE_MS) {
            popup = PopupNone;
        }
        if(popup != app->popup || popup == PopupHold) {
            if(popup != app->popup) since = furi_get_tick();
            furi_mutex_acquire(app->lock, FuriWaitForever);
            app->popup = popup;
            app->held = MIN(furi_get_tick() - since, (uint32_t)HOLD_MS);
            furi_mutex_release(app->lock);
            view_port_update(view_port);
        }

        const uint32_t now = furi_hal_rtc_get_timestamp();
        if(now == last) continue;
        last = now;

        Usage usage = app->usage;
        if(now % READ_EVERY == 0 || popup == PopupAsking) read_file(storage, &usage);
        check_alerts(notifications, &app->usage, &usage, now);
        furi_mutex_acquire(app->lock, FuriWaitForever);
        app->usage = usage;
        furi_mutex_release(app->lock);
        view_port_update(view_port);
    }
    if(app->popup == PopupAsking) storage_simply_remove(storage, REQUEST_FILE);

    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_record_close(RECORD_GUI);
    if(never_dim) notification_message(notifications, &sequence_display_backlight_enforce_auto);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_mutex_free(app->lock);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
