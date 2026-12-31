#include "metroflip_i.h"

#define TAG "Metroflip"
#include "api/metroflip/metroflip_api.h"
#include "api/metroflip/metroflip_api_interface.h"
#include "metroflip_plugins.h"
#include <loader/loader.h>

static bool metroflip_custom_event_callback(void* context, uint32_t event) {
    furi_assert(context);
    Metroflip* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static void metroflip_tick_callback(void* context) {
    Metroflip* app = context;
    /* Broadcast a tick event - each active scene handles its own animation */
    view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventTick);
}

static bool metroflip_back_event_callback(void* context) {
    furi_assert(context);
    Metroflip* app = context;

    return scene_manager_handle_back_event(app->scene_manager);
}

Metroflip* metroflip_alloc() {
    Metroflip* app = malloc(sizeof(Metroflip));
    app->gui = furi_record_open(RECORD_GUI);
    //nfc device
    app->nfc = nfc_alloc();
    app->nfc_device = nfc_device_alloc();
    app->detected_protocols = nfc_detected_protocols_alloc();

    // calypso data
    app->calypso_file_data = furi_string_alloc();

    // notifs
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    // View Dispatcher and Scene Manager
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&metroflip_scene_handlers, app);

    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);

    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, metroflip_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, metroflip_back_event_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, metroflip_tick_callback, 250);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    // Custom Widget
    app->widget = widget_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, MetroflipViewWidget, widget_get_view(app->widget));

    // Gui Modules
    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, MetroflipViewSubmenu, submenu_get_view(app->submenu));

    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, MetroflipViewTextInput, text_input_get_view(app->text_input));

    app->popup = popup_alloc();
    view_dispatcher_add_view(app->view_dispatcher, MetroflipViewPopup, popup_get_view(app->popup));

    app->text_box_store = furi_string_alloc();

    // Dialog for loading
    app->dialogs = furi_record_open(RECORD_DIALOGS);

    // Custom main menu (canvas-based, callbacks set in start scene)
    app->main_menu = view_alloc();
    view_set_context(app->main_menu, app);
    view_dispatcher_add_view(app->view_dispatcher, MetroflipViewMenu, app->main_menu);

    // Scan animation view (callbacks set in auto scene)
    app->scan_anim = view_alloc();
    view_set_context(app->scan_anim, app);
    view_dispatcher_add_view(app->view_dispatcher, MetroflipViewLoading, app->scan_anim);

    app->data_loaded = false;

    // Not before the first card: the screen may be busy with many key presses that came while the
    // card was read, and a new view would have to wait for it
    app->card_view = NULL;
    metroflip_card_view_alloc(app);
    return app;
}

void metroflip_free(Metroflip* app) {
    furi_assert(app);

    //nfc device
    nfc_free(app->nfc);
    nfc_device_free(app->nfc_device);
    nfc_detected_protocols_free(app->detected_protocols);

    //calypso data
    furi_string_free(app->calypso_file_data);

    //notifs
    furi_record_close(RECORD_NOTIFICATION);
    app->notifications = NULL;

    // Gui modules
    view_dispatcher_remove_view(app->view_dispatcher, MetroflipViewSubmenu);
    submenu_free(app->submenu);
    view_dispatcher_remove_view(app->view_dispatcher, MetroflipViewTextInput);
    text_input_free(app->text_input);
    view_dispatcher_remove_view(app->view_dispatcher, MetroflipViewPopup);
    popup_free(app->popup);

    // Clear callbacks on persistent views BEFORE freeing -
    // prevents pending GUI/input events from calling unmapped code
    if(app->scan_anim) {
        view_set_draw_callback(app->scan_anim, NULL);
        view_set_input_callback(app->scan_anim, NULL);
        view_set_previous_callback(app->scan_anim, NULL);
    }
    if(app->main_menu) {
        view_set_draw_callback(app->main_menu, NULL);
        view_set_input_callback(app->main_menu, NULL);
        view_set_previous_callback(app->main_menu, NULL);
    }

    // Card view (persistent - only destroyed at app exit)
    metroflip_card_view_destroy(app);

    // Scan animation
    view_dispatcher_remove_view(app->view_dispatcher, MetroflipViewLoading);
    view_free_model(app->scan_anim);
    view_free(app->scan_anim);

    // Custom main menu
    view_dispatcher_remove_view(app->view_dispatcher, MetroflipViewMenu);
    view_free_model(app->main_menu);
    view_free(app->main_menu);

    // Custom Widget
    view_dispatcher_remove_view(app->view_dispatcher, MetroflipViewWidget);
    widget_free(app->widget);

    furi_string_free(app->text_box_store);

    // View Dispatcher and Scene Manager
    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);

    // Records
    furi_record_close(RECORD_GUI);

    // Dialogs
    furi_record_close(RECORD_DIALOGS);

    free(app);
}

static const NotificationSequence metroflip_app_sequence_blink_start_blue = {
    &message_blink_start_10,
    &message_blink_set_color_blue,
    &message_do_not_reset,
    NULL,
};

static const NotificationSequence metroflip_app_sequence_blink_stop = {
    &message_blink_stop,
    NULL,
};

void metroflip_app_blink_start(Metroflip* metroflip) {
    notification_message(metroflip->notifications, &metroflip_app_sequence_blink_start_blue);
}

void metroflip_app_blink_stop(Metroflip* metroflip) {
    notification_message(metroflip->notifications, &metroflip_app_sequence_blink_stop);
}

void metroflip_exit_widget_callback(GuiButtonType result, InputType type, void* context) {
    Metroflip* app = context;
    UNUSED(result);

    if(type == InputTypeShort) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
    }
}

void metroflip_save_widget_callback(GuiButtonType result, InputType type, void* context) {
    Metroflip* app = context;
    UNUSED(result);

    if(type == InputTypeShort) {
        scene_manager_next_scene(app->scene_manager, MetroflipSceneSave);
    }
}

// Calypso

void locale_format_datetime_cat(FuriString* out, const DateTime* dt, bool time) {
    // helper to print datetimes
    FuriString* s = furi_string_alloc();

    LocaleDateFormat date_format = locale_get_date_format();
    const char* separator = (date_format == LocaleDateFormatDMY) ? "." : "/";
    locale_format_date(s, dt, date_format, separator);
    furi_string_cat(out, s);
    if(time) {
        locale_format_time(s, dt, locale_get_time_format(), false);
        furi_string_cat_printf(out, "  ");
        furi_string_cat(out, s);
    }

    furi_string_free(s);
}

// This app starts much faster than that. If it took longer, others were started before it
#define METROFLIP_MAX_START_TIME_MS 15000

// Puts this app at the end of the loader's queue. The time is its argument
static void metroflip_start_later(Loader* loader, uint32_t queue_time) {
    FuriString* path = furi_string_alloc();
    if(loader_get_application_launch_path(loader, path)) {
        char args[20];
        snprintf(args, sizeof(args), "scan %lu", queue_time);
        loader_enqueue_launch(
            loader, furi_string_get_cstr(path), args, LoaderDeferredLaunchFlagGui);
    }
    furi_string_free(path);
}

void metroflip_open_nfc_app(Metroflip* app) {
    Loader* loader = furi_record_open(RECORD_LOADER);
    loader_enqueue_launch(loader, "NFC", NULL, LoaderDeferredLaunchFlagGui);
    metroflip_start_later(loader, 0);
    furi_record_close(RECORD_LOADER);

    view_dispatcher_stop(app->view_dispatcher);
}

extern int32_t metroflip(void* p) {
    /* The NFC app was opened from here and is closed now. If the user has started MFKey there,
     * that and the NFC app are next in the queue, and it is their turn. So go to its end, until
     * nothing else was started in between */
    uint32_t queue_time = 0;
    bool is_back = p && sscanf(p, "scan %lu", &queue_time) == 1;
    uint32_t now = furi_get_tick();
    if(is_back &&
       (!queue_time || now - queue_time > furi_ms_to_ticks(METROFLIP_MAX_START_TIME_MS))) {
        Loader* loader = furi_record_open(RECORD_LOADER);
        metroflip_start_later(loader, now);
        furi_record_close(RECORD_LOADER);
        return 0;
    }

    /*
    plugin_manager_load_single(PluginManager * manager, const char* path)
        uint32_t plugin_count = plugin_manager_get_count(manager);
    FURI_LOG_I(TAG, "Loaded %lu plugin(s)", plugin_count);

    for(uint32_t i = 0; i < plugin_count; i++) {
        const MetroflipPlugin* plugin = plugin_manager_get_ep(manager, i);
        FURI_LOG_I(TAG, "plugin name: %s", plugin->name);
    }
    */

    Metroflip* app = metroflip_alloc();
    scene_manager_set_scene_state(app->scene_manager, MetroflipSceneStart, MetroflipSceneAuto);
    scene_manager_next_scene(app->scene_manager, MetroflipSceneStart);
    if(is_back) scene_manager_next_scene(app->scene_manager, MetroflipSceneAuto);
    view_dispatcher_run(app->view_dispatcher);
    // No scene is left after Back. But the app can also be closed from a computer during a scan
    scene_manager_stop(app->scene_manager);
    metroflip_free(app);
    return 0;
}

void uid_to_string(const uint8_t* uid, size_t uid_len, char* uid_str, size_t max_len) {
    size_t pos = 0;

    for(size_t i = 0; i < uid_len && pos + 2 < max_len; ++i) {
        pos += snprintf(&uid_str[pos], max_len - pos, "%02X", uid[i]);
    }

    uid_str[pos] = '\0'; // Null-terminate the string
}

void metroflip_plugin_manager_alloc(Metroflip* app) {
    app->resolver = composite_api_resolver_alloc();
    composite_api_resolver_add(app->resolver, firmware_api_interface);
    composite_api_resolver_add(app->resolver, metroflip_api_interface);
    app->plugin_manager = plugin_manager_alloc(
        METROFLIP_SUPPORTED_CARD_PLUGIN_APP_ID,
        METROFLIP_SUPPORTED_CARD_PLUGIN_API_VERSION,
        composite_api_resolver_get(app->resolver));
}
