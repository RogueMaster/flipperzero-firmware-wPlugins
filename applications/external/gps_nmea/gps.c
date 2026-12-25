#include "gps_draw.h"
#include "gps_uart.h"

#include <furi.h>
#include <furi_hal_power.h>
#include <gui/gui.h>
#include <gui/modules/variable_item_list.h>
#include <gui/view_dispatcher.h>
#include <expansion/expansion.h>

#define GPS_TICK_MS   100
#define GPS_NOTICE_MS 1500

typedef enum {
    GpsViewLive,
    GpsViewSettings,
} GpsViewId;

typedef struct {
    GpsUart* uart;
    ViewDispatcher* view_dispatcher;
    View* live;
    VariableItemList* settings;
    VariableItem* speed_unit_item;
    VariableItem* baudrate_item;
    VariableItem* backlight_item;
    VariableItem* deep_sleep_item;
    GpsSpeedUnit speed_unit;
    bool backlight_on;
    uint32_t phase;
    char notice[20];
    uint32_t notice_start;
} GpsApp;

static const char* const gps_backlight_names[] = {"Auto", "On"};
static const char* const gps_deep_sleep_names[] = {"Off", "On"};

static void gps_live_draw(Canvas* canvas, void* model) {
    gps_draw(canvas, model);
}

static void gps_live_update(GpsApp* app) {
    if(app->notice[0] && furi_get_tick() - app->notice_start >= furi_ms_to_ticks(GPS_NOTICE_MS)) {
        app->notice[0] = '\0';
    }

    GpsStatus status;
    const GpsLink link = gps_uart_get(app->uart, &status);
    with_view_model(
        app->live,
        GpsScreen * screen,
        {
            screen->status = status;
            screen->link = link;
            screen->speed_unit = app->speed_unit;
            screen->baudrate = gps_baudrates[app->uart->baudrate_index];
            screen->phase = app->phase;
            strlcpy(screen->notice, app->notice, sizeof(screen->notice));
        },
        true);
}

static void gps_tick(void* context) {
    GpsApp* app = context;
    app->phase++;
    gps_live_update(app);
}

static void gps_notice(GpsApp* app, const char* label, const char* value) {
    snprintf(app->notice, sizeof(app->notice), "%s%s", label, value);
    app->notice_start = furi_get_tick();
}

static void gps_set_backlight(GpsApp* app, bool on) {
    NotificationApp* notifications = app->uart->notifications;
    if(on == app->backlight_on) return;
    if(on) {
        notification_message_block(notifications, &sequence_display_backlight_enforce_on);
    } else {
        notification_message_block(notifications, &sequence_display_backlight_enforce_auto);
        notification_message(notifications, &sequence_display_backlight_off);
    }
    app->backlight_on = on;
}

static void gps_item_set(VariableItem* item, uint8_t index, const char* text) {
    variable_item_set_current_value_index(item, index);
    variable_item_set_current_value_text(item, text);
}

static void gps_speed_unit_changed(VariableItem* item) {
    GpsApp* app = variable_item_get_context(item);
    app->speed_unit = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, gps_speed_unit_names[app->speed_unit]);
}

static void gps_baudrate_text(VariableItem* item, uint8_t index) {
    char text[8];
    snprintf(text, sizeof(text), "%lu", gps_baudrates[index]);
    variable_item_set_current_value_text(item, text);
}

static void gps_baudrate_changed(VariableItem* item) {
    GpsApp* app = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    gps_uart_set_baudrate(app->uart, index);
    gps_baudrate_text(item, index);
    // It ended deep sleep
    gps_item_set(app->deep_sleep_item, 0, gps_deep_sleep_names[0]);
}

static void gps_backlight_changed(VariableItem* item) {
    GpsApp* app = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    gps_set_backlight(app, index);
    variable_item_set_current_value_text(item, gps_backlight_names[index]);
}

static void gps_deep_sleep_changed(VariableItem* item) {
    GpsApp* app = variable_item_get_context(item);
    const uint8_t index = variable_item_get_current_value_index(item);
    gps_uart_set_deep_sleep(app->uart, index);
    variable_item_set_current_value_text(item, gps_deep_sleep_names[index]);
}

// Held keys change these too, so it runs each time the list opens
static void gps_settings_refresh(GpsApp* app) {
    const GpsUart* uart = app->uart;
    gps_item_set(app->speed_unit_item, app->speed_unit, gps_speed_unit_names[app->speed_unit]);
    variable_item_set_current_value_index(app->baudrate_item, uart->baudrate_index);
    gps_baudrate_text(app->baudrate_item, uart->baudrate_index);
    gps_item_set(app->backlight_item, app->backlight_on, gps_backlight_names[app->backlight_on]);
    gps_item_set(
        app->deep_sleep_item,
        uart->deep_sleep_enabled,
        gps_deep_sleep_names[uart->deep_sleep_enabled]);
}

static void gps_next_baudrate(GpsApp* app) {
    // The header shows the new rate while it waits for data
    gps_uart_set_baudrate(app->uart, (app->uart->baudrate_index + 1) % GPS_BAUDRATE_COUNT);
}

static bool gps_live_short(GpsApp* app, InputKey key) {
    if(key == InputKeyOk) {
        gps_settings_refresh(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, GpsViewSettings);
        return true;
    }
    if(key == InputKeyRight) {
        bool offered = false;
        with_view_model(
            app->live,
            GpsScreen * screen,
            { offered = gps_screen_offers_baudrate(screen); },
            false);
        if(offered) gps_next_baudrate(app);
        return offered;
    }
    return false;
}

static bool gps_live_long(GpsApp* app, InputKey key) {
    GpsUart* uart = app->uart;
    switch(key) {
    case InputKeyUp:
        gps_next_baudrate(app);
        return true;
    case InputKeyRight:
        app->speed_unit = (app->speed_unit + 1) % GpsSpeedUnitCount;
        gps_notice(app, "Speed in ", gps_speed_unit_names[app->speed_unit]);
        return true;
    case InputKeyDown:
        gps_uart_set_deep_sleep(uart, !uart->deep_sleep_enabled);
        gps_notice(app, "Deep sleep: ", gps_deep_sleep_names[uart->deep_sleep_enabled]);
        return true;
    case InputKeyOk:
        gps_set_backlight(app, !app->backlight_on);
        gps_notice(app, "Backlight: ", gps_backlight_names[app->backlight_on]);
        return true;
    default:
        return false;
    }
}

static bool gps_live_input(InputEvent* event, void* context) {
    GpsApp* app = context;
    bool consumed = false;
    if(event->type == InputTypeShort) consumed = gps_live_short(app, event->key);
    if(event->type == InputTypeLong) consumed = gps_live_long(app, event->key);
    if(consumed) gps_live_update(app);
    return consumed;
}

static bool gps_navigation_exit(void* context) {
    UNUSED(context);
    return false; // stops the dispatcher
}

static uint32_t gps_settings_previous(void* context) {
    UNUSED(context);
    return GpsViewLive;
}

static GpsApp* gps_app_alloc(void) {
    GpsApp* app = malloc(sizeof(GpsApp));
    app->uart = gps_uart_enable();

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, gps_navigation_exit);
    view_dispatcher_set_tick_event_callback(app->view_dispatcher, gps_tick, GPS_TICK_MS);

    app->live = view_alloc();
    view_allocate_model(app->live, ViewModelTypeLocking, sizeof(GpsScreen));
    view_set_context(app->live, app);
    view_set_draw_callback(app->live, gps_live_draw);
    view_set_input_callback(app->live, gps_live_input);
    view_dispatcher_add_view(app->view_dispatcher, GpsViewLive, app->live);

    app->settings = variable_item_list_alloc();
    app->speed_unit_item = variable_item_list_add(
        app->settings, "Speed unit", GpsSpeedUnitCount, gps_speed_unit_changed, app);
    app->baudrate_item = variable_item_list_add(
        app->settings, "Baud rate", GPS_BAUDRATE_COUNT, gps_baudrate_changed, app);
    app->backlight_item =
        variable_item_list_add(app->settings, "Backlight", 2, gps_backlight_changed, app);
    app->deep_sleep_item =
        variable_item_list_add(app->settings, "Deep sleep", 2, gps_deep_sleep_changed, app);
    View* settings_view = variable_item_list_get_view(app->settings);
    view_set_previous_callback(settings_view, gps_settings_previous);
    view_dispatcher_add_view(app->view_dispatcher, GpsViewSettings, settings_view);

    gps_live_update(app);
    return app;
}

static void gps_app_free(GpsApp* app) {
    // Not gps_set_backlight(): it would also put the light out at once
    if(app->backlight_on) {
        notification_message_block(
            app->uart->notifications, &sequence_display_backlight_enforce_auto);
    }

    view_dispatcher_remove_view(app->view_dispatcher, GpsViewSettings);
    variable_item_list_free(app->settings);
    view_dispatcher_remove_view(app->view_dispatcher, GpsViewLive);
    view_free(app->live);
    view_dispatcher_free(app->view_dispatcher);

    gps_uart_disable(app->uart);
    free(app);
}

int32_t gps_app(void* p) {
    UNUSED(p);

    // Disable expansion protocol to avoid interference with UART Handle
    Expansion* expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(expansion);

    uint8_t attempts = 0;
    bool otg_was_enabled = furi_hal_power_is_otg_enabled();
    while(!furi_hal_power_is_otg_enabled() && attempts++ < 5) {
        furi_hal_power_enable_otg();
        furi_delay_ms(10);
    }
    furi_delay_ms(200);

    GpsApp* app = gps_app_alloc();
    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(app->view_dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(app->view_dispatcher, GpsViewLive);
    view_dispatcher_run(app->view_dispatcher);

    gps_app_free(app);
    furi_record_close(RECORD_GUI);

    if(furi_hal_power_is_otg_enabled() && !otg_was_enabled) {
        furi_hal_power_disable_otg();
    }

    // Return previous state of expansion
    expansion_enable(expansion);
    furi_record_close(RECORD_EXPANSION);

    return 0;
}
