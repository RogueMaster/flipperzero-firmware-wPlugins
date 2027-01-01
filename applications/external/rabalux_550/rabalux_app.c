// Rabalux 550: remote for Rabalux lamps
#include "rabalux_proto.h"
#include "rabalux_radio.h"
#include "rabalux_remote_view.h"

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

#define TX_MS       500 // One press, about ten complete frames
#define TX_ON_MS    2500 // On has to wake a lamp that was not used for a while
#define TX_PAUSE_MS 60 // Separates two quick taps

typedef enum {
    ViewRemote,
    ViewMenu,
    ViewAbout,
} RabaluxViewId;

typedef struct {
    ViewDispatcher* view_dispatcher;
    NotificationApp* notifications;

    RabaluxRemoteView* remote;
    Submenu* menu;
    Widget* about;

    RabaluxRadio radio;
    FuriEventLoopTimer* send_timer; // Ends the sending, runs in the app thread
    bool sending;
} RabaluxApp;

// ---- Settings: only the last selected button ----

static uint8_t config_load(void) {
    uint32_t version = 0;
    uint32_t selected = 0;
    FuriString* type = furi_string_alloc();
    FlipperFormat* file = flipper_format_file_alloc(furi_record_open(RECORD_STORAGE));
    if(!flipper_format_file_open_existing(file, CONFIG_PATH) ||
       !flipper_format_read_header(file, type, &version) ||
       !furi_string_equal_str(type, CONFIG_TYPE) || version != CONFIG_VERSION ||
       !flipper_format_read_uint32(file, "Selected", &selected, 1) ||
       selected >= RABALUX_BUTTON_COUNT) {
        selected = 0;
    }
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
    furi_string_free(type);
    return selected;
}

static void config_save(uint8_t index) {
    const uint32_t selected = index;
    FlipperFormat* file = flipper_format_file_alloc(furi_record_open(RECORD_STORAGE));
    if(!flipper_format_file_open_always(file, CONFIG_PATH) ||
       !flipper_format_write_header_cstr(file, CONFIG_TYPE, CONFIG_VERSION) ||
       !flipper_format_write_uint32(file, "Selected", &selected, 1)) {
        FURI_LOG_E(TAG, "Failed to save settings");
    }
    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
}

// ---- Remote ----

static void send_stop(void* context) {
    RabaluxApp* app = context;
    if(!app->sending) return;
    app->sending = false;
    furi_event_loop_timer_stop(app->send_timer);
    rabalux_radio_stop();
    notification_message(app->notifications, &sequence_blink_stop);
    rabalux_remote_view_set_sending(app->remote, false);
}

// The lamp does one step per press, however long it is, so every press sends for a fixed time.
// Another press ends it early.
static void remote_callback(void* context, uint8_t index) {
    RabaluxApp* app = context;
    if(app->sending) {
        send_stop(app);
        furi_delay_ms(TX_PAUSE_MS);
    }
    app->sending = rabalux_radio_start(&app->radio, rabalux_button_code(index));
    if(app->sending) {
        const uint32_t duration = (index == RABALUX_BUTTON_ON) ? TX_ON_MS : TX_MS;
        furi_event_loop_timer_start(app->send_timer, furi_ms_to_ticks(duration));
        notification_message(app->notifications, &sequence_blink_start_magenta);
        rabalux_remote_view_set_sending(app->remote, true);
    } else {
        FURI_LOG_E(TAG, "Transmission not allowed");
        notification_message(app->notifications, &sequence_error);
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
        send_stop,
        FuriEventLoopTimerTypeOnce,
        app);

    app->remote = rabalux_remote_view_alloc();
    rabalux_remote_view_set_callback(app->remote, remote_callback, app);
    rabalux_remote_view_set_selected(app->remote, config_load());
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
        "Jocker 76023 obeys any\n"
        "550 remote, no pairing.\n");
    view_set_previous_callback(widget_get_view(app->about), back_to_menu);
    view_dispatcher_add_view(app->view_dispatcher, ViewAbout, widget_get_view(app->about));
    return app;
}

static void app_free(RabaluxApp* app) {
    send_stop(app);
    config_save(rabalux_remote_view_get_selected(app->remote));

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
