// Rabalux 550: remote for Rabalux lamps
#include "rabalux_proto.h"
#include "rabalux_radio.h"
#include "rabalux_remote_view.h"
#include "rabalux_state.h"

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <gui/view_dispatcher.h>
#include <flipper_format/flipper_format.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#define TAG "Rabalux550"

#define CONFIG_PATH    APP_DATA_PATH("remote.conf")
#define CONFIG_TYPE    "Rabalux 550 Config"
#define CONFIG_VERSION 1

// How long to send and wait, see "Behavior of the lamp" in docs/protocol.md
#define TX_MS       500 // One press, about ten complete frames
#define TX_ON_MS    2500 // On has to wake a lamp that was not used for a while
#define TX_MIN_MS   210 // When more presses are waiting, four complete frames
#define TX_PAUSE_MS 300 // Without it, the lamp misses the next signal

#define QUEUE_SIZE 8 // Presses that wait to be sent, more are ignored

typedef enum {
    ViewRemote,
    ViewMenu,
    ViewAbout,
} RabaluxViewId;

typedef enum {
    PhaseIdle,
    PhaseSending,
    PhasePause,
} SendPhase;

typedef struct {
    ViewDispatcher* view_dispatcher;
    NotificationApp* notifications;

    RabaluxRemoteView* remote;
    Submenu* menu;
    Widget* about;

    RabaluxState state;
    RabaluxRadio radio;
    FuriEventLoopTimer* send_timer; // Runs in the app thread
    SendPhase phase;
    uint32_t send_start;
    uint8_t queue[QUEUE_SIZE];
    uint8_t queue_count;
} RabaluxApp;

// ---- Saved: the last selected button and the estimated state of the lamp ----

#define STATE_VALUES 6

static uint8_t config_load(RabaluxState* state) {
    uint32_t version = 0;
    uint32_t selected = 0;
    uint32_t values[STATE_VALUES];
    rabalux_state_reset(state);
    FuriString* type = furi_string_alloc();
    FlipperFormat* file = flipper_format_file_alloc(furi_record_open(RECORD_STORAGE));
    if(!flipper_format_file_open_existing(file, CONFIG_PATH) ||
       !flipper_format_read_header(file, type, &version) ||
       !furi_string_equal_str(type, CONFIG_TYPE) || version != CONFIG_VERSION ||
       !flipper_format_read_uint32(file, "Selected", &selected, 1) ||
       selected >= RABALUX_BUTTON_COUNT) {
        selected = 0;
    } else if(flipper_format_read_uint32(file, "State", values, STATE_VALUES)) {
        // Missing in files of version 2.1 and older
        const RabaluxState saved = {
            .brightness = {values[0], values[1]},
            .speed = {values[2], values[3]},
            .mode = values[4],
            .off = values[5],
        };
        if(rabalux_state_is_valid(&saved)) *state = saved;
    }
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
    furi_string_free(type);
    return selected;
}

static void config_save(uint8_t index, const RabaluxState* state) {
    const uint32_t selected = index;
    const uint32_t values[STATE_VALUES] = {
        state->brightness.min,
        state->brightness.max,
        state->speed.min,
        state->speed.max,
        state->mode,
        state->off,
    };
    FlipperFormat* file = flipper_format_file_alloc(furi_record_open(RECORD_STORAGE));
    if(!flipper_format_file_open_always(file, CONFIG_PATH) ||
       !flipper_format_write_header_cstr(file, CONFIG_TYPE, CONFIG_VERSION) ||
       !flipper_format_write_uint32(file, "Selected", &selected, 1) ||
       !flipper_format_write_uint32(file, "State", values, STATE_VALUES)) {
        FURI_LOG_E(TAG, "Failed to save settings");
    }
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
}

// ---- Remote ----

static void radio_stop(RabaluxApp* app) {
    rabalux_radio_stop();
    notification_message(app->notifications, &sequence_blink_stop);
    rabalux_remote_view_set_sending(app->remote, false);
}

static void send_next(RabaluxApp* app) {
    app->phase = PhaseIdle;
    if(app->queue_count == 0) return;

    const uint8_t index = app->queue[0];
    app->queue_count--;
    memmove(app->queue, app->queue + 1, app->queue_count);

    if(!rabalux_radio_start(&app->radio, rabalux_button_code(index))) {
        FURI_LOG_E(TAG, "Transmission not allowed");
        notification_message(app->notifications, &sequence_error);
        app->queue_count = 0;
        return;
    }
    app->phase = PhaseSending;
    app->send_start = furi_get_tick();
    const uint32_t duration = app->queue_count             ? TX_MIN_MS :
                              (index == RABALUX_BUTTON_ON) ? TX_ON_MS :
                                                             TX_MS;
    furi_event_loop_timer_start(app->send_timer, furi_ms_to_ticks(duration));
    notification_message(app->notifications, &sequence_blink_start_magenta);
    rabalux_state_update(&app->state, index);
    rabalux_remote_view_set_state(app->remote, &app->state);
    rabalux_remote_view_set_sending(app->remote, true);
}

// Ends the sending, and then the pause after it
static void send_timer_callback(void* context) {
    RabaluxApp* app = context;
    if(app->phase == PhaseSending) {
        radio_stop(app);
        app->phase = PhasePause;
        furi_event_loop_timer_start(app->send_timer, furi_ms_to_ticks(TX_PAUSE_MS));
    } else {
        send_next(app);
    }
}

// The lamp does one step per press, however long it is, so every press sends for a fixed time.
// The next press shortens it, but never below what the lamp needs.
static void remote_callback(void* context, uint8_t index) {
    RabaluxApp* app = context;
    if(app->queue_count == QUEUE_SIZE) return;
    app->queue[app->queue_count++] = index;

    if(app->phase == PhaseIdle) {
        send_next(app);
    } else if(app->phase == PhaseSending) {
        const uint32_t sent = furi_get_tick() - app->send_start;
        const uint32_t needed = furi_ms_to_ticks(TX_MIN_MS);
        furi_event_loop_timer_start(app->send_timer, sent < needed ? needed - sent : 1);
    }
}

// ---- Menu ----

static void menu_callback(void* context, uint32_t index) {
    RabaluxApp* app = context;
    view_dispatcher_switch_to_view(app->view_dispatcher, index);
}

static uint32_t back_to_menu(void* context) {
    UNUSED(context);
    return ViewMenu;
}

static uint32_t back_to_exit(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

// ---- App ----

static RabaluxApp* app_alloc(void) {
    RabaluxApp* app = malloc(sizeof(RabaluxApp));
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->view_dispatcher = view_dispatcher_alloc();
    app->send_timer = furi_event_loop_timer_alloc(
        view_dispatcher_get_event_loop(app->view_dispatcher),
        send_timer_callback,
        FuriEventLoopTimerTypeOnce,
        app);

    app->remote = rabalux_remote_view_alloc();
    rabalux_remote_view_set_callback(app->remote, remote_callback, app);
    rabalux_remote_view_set_selected(app->remote, config_load(&app->state));
    rabalux_remote_view_set_state(app->remote, &app->state);
    view_set_previous_callback(rabalux_remote_view_get_view(app->remote), back_to_menu);
    view_dispatcher_add_view(
        app->view_dispatcher, ViewRemote, rabalux_remote_view_get_view(app->remote));

    app->menu = submenu_alloc();
    submenu_set_header(app->menu, "Rabalux 550");
    submenu_add_item(app->menu, "Remote", ViewRemote, menu_callback, app);
    submenu_add_item(app->menu, "About", ViewAbout, menu_callback, app);
    view_set_previous_callback(submenu_get_view(app->menu), back_to_exit);
    view_dispatcher_add_view(app->view_dispatcher, ViewMenu, submenu_get_view(app->menu));

    app->about = widget_alloc();
    widget_add_text_scroll_element(
        app->about,
        0,
        0,
        128,
        64,
        "\e#Rabalux 550\n"
        "For lamps that use the\n"
        "Rabalux 550 remote, such\n"
        "as Jocker 76023.\n"
        "433.92 MHz, fixed code.\n"
        "\n"
        "Arrows select a button.\n"
        "OK sends it once.\n"
        "Back opens the menu.\n"
        "\n"
        "Numbers with ? are an\n"
        "estimate: the lamp never\n"
        "answers.\n"
        "\n"
        "Jocker 76023 obeys any\n"
        "550 remote, no pairing.\n");
    view_set_previous_callback(widget_get_view(app->about), back_to_menu);
    view_dispatcher_add_view(app->view_dispatcher, ViewAbout, widget_get_view(app->about));
    return app;
}

static void app_free(RabaluxApp* app) {
    furi_event_loop_timer_stop(app->send_timer);
    if(app->phase == PhaseSending) radio_stop(app);
    config_save(rabalux_remote_view_get_selected(app->remote), &app->state);

    view_dispatcher_remove_view(app->view_dispatcher, ViewRemote);
    view_dispatcher_remove_view(app->view_dispatcher, ViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, ViewAbout);
    rabalux_remote_view_free(app->remote);
    submenu_free(app->menu);
    widget_free(app->about);
    furi_event_loop_timer_free(app->send_timer);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_NOTIFICATION);
    free(app);
}

int32_t rabalux_app(void* p) {
    UNUSED(p);
    RabaluxApp* app = app_alloc();
    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(app->view_dispatcher, ViewRemote);
    view_dispatcher_run(app->view_dispatcher);
    app_free(app);
    furi_record_close(RECORD_GUI);
    return 0;
}
