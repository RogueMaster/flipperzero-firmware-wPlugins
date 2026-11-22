#include <furi.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <input/input.h>
#include <stddef.h>
#include "app_clock.h"
#include "app_led.h"
#include "input_router.h"
#include "screen_gameplay_game_internal.h"
#include "screens.h"

#define GAME_QUEUE_SIZE 8

typedef struct {
    void (*enter)(void);
    void (*draw)(Canvas*, AppState*, uint32_t);
    void (*input)(AppState*, const InputEvent*, uint32_t);
    void (*tick)(AppState*, uint32_t);
} ScreenOps;

static void gameplay_enter(void) {
    screen_gameplay_reset();
    input_router_reset();
}

static const ScreenOps SCREEN_OPS[ScreenCount] = {
    [ScreenSplash] =
        {screen_splash_reset, screen_splash_draw, screen_splash_input, screen_splash_tick},
    [ScreenMenu] = {NULL, screen_main_menu_draw, screen_main_menu_input, NULL},
    [ScreenHighScores] =
        {screen_high_scores_reset, screen_high_scores_draw, screen_high_scores_input, NULL},
    [ScreenHelp] = {screen_help_reset, screen_help_draw, screen_help_input, NULL},
    [ScreenGameplay] = {gameplay_enter, screen_gameplay_draw, screen_gameplay_input, NULL},
    [ScreenGameOver] =
        {screen_game_over_reset, screen_game_over_draw, screen_game_over_input, NULL},
};

static const ScreenOps* current_ops(const AppState* app) {
    if ((unsigned)app->screen >= ScreenCount) return NULL;
    return &SCREEN_OPS[app->screen];
}

void app_set_screen(AppState* app, Screen screen) {
    app->screen = screen;

    const ScreenOps* ops = current_ops(app);
    if (ops && ops->enter) ops->enter();
}

static void draw_cb(Canvas* canvas, void* ctx) {
    AppState* app = ctx;
    canvas_set_font(canvas, FontSecondary);

    const ScreenOps* ops = current_ops(app);
    if (ops && ops->draw) ops->draw(canvas, app, app_clock_now());
}

static void input_cb(InputEvent* event, void* ctx) {
    AppState* app = ctx;
    furi_message_queue_put(app->input_queue, event, 0);
}

static bool is_gameplay_screen(Screen screen) {
    return screen == ScreenGameplay;
}

static bool exit_signal_cb(uint32_t signal, void* arg, void* ctx) {
    UNUSED(arg);
    if (signal == FuriSignalExit) {
        ((AppState*)ctx)->exit_requested = true;
        return true;
    }

    return false;
}

static void dispatch_input(AppState* app, const InputEvent* e, uint32_t now) {
    const ScreenOps* ops = current_ops(app);
    if (ops && ops->input) ops->input(app, e, now);
}

int32_t game_start(void* p) {
    UNUSED(p);
    AppState* app = malloc(sizeof(AppState));
    if (!app) return 0;
    *app = (AppState){0};
    app_clock_furi_init();
    app_led_init();
    game_deps_furi_init();

    app->storage = furi_record_open(RECORD_STORAGE);
    screen_high_scores_load(app);

    app->input_queue = furi_message_queue_alloc(GAME_QUEUE_SIZE, sizeof(InputEvent));
    app_set_screen(app, ScreenSplash);

    furi_thread_set_signal_callback(furi_thread_get_current(), exit_signal_cb, app);

    Gui* gui = furi_record_open(RECORD_GUI);
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_cb, app);
    view_port_input_callback_set(vp, input_cb, app);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    InputEvent event;
    while (!app->exit_requested) {
        uint32_t now = app_clock_now();
        if (furi_message_queue_get(
                app->input_queue, &event, app_clock_ms_to_ticks(100)) == FuriStatusOk) {
            if (!is_gameplay_screen(app->screen) || input_router_filter(&event, now)) {
                dispatch_input(app, &event, now);
            }
        }

        const ScreenOps* ops = current_ops(app);
        if (ops && ops->tick) ops->tick(app, app_clock_now());

        view_port_update(vp);
    }

    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app->input_queue);
    app_led_free();
    furi_record_close(RECORD_STORAGE);
    free(app);

    return 0;
}
