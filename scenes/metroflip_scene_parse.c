#include "../metroflip_i.h"
#include <furi.h>
#include "../metroflip_plugins.h"
#include "../api/metroflip/metroflip_api.h"
#define TAG "Metroflip:Scene:Parse"
#include <stdio.h>

void metroflip_scene_parse_on_enter(void* context) {
    Metroflip* app = context;

    FURI_LOG_I(
        TAG,
        "Parse scene entered - card_type: %s, data_loaded: %s",
        app->card_type ? app->card_type : "NULL",
        app->data_loaded ? "true" : "false");

    // Give its memory back, the plugin may need it
    furi_string_free(app->calypso_file_data);
    app->calypso_file_data = furi_string_alloc();

    /* Mark plugin as not loaded yet */
    app->plugin_manager = NULL;
    app->resolver = NULL;

    // The names of the plugins have no space, but those of the cards without a plugin have one
    if(!app->card_type || (app->card_type[0] == '\0') || strchr(app->card_type, ' ') ||
       app->keys_needed || (app->is_desfire && is_desfire_locked(app->card_type))) {
        FURI_LOG_I(TAG, "Bad card condition met - sending wrong card event");
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventWrongCard);
        return;
    }

    FURI_LOG_I(TAG, "Card is valid, loading plugin for: %s", app->card_type);

    // Show loading status on popup
    Popup* popup = app->popup;
    furi_string_printf(app->text_box_store, "Loading\n%s\nplugin...", app->card_type);
    popup_set_header(
        popup, furi_string_get_cstr(app->text_box_store), 68, 30, AlignLeft, AlignTop);

    metroflip_plugin_manager_alloc(app);
    char path[128];
    snprintf(
        path, sizeof(path), "/ext/apps_assets/metroflip/plugins/%s_plugin.fal", app->card_type);

    FURI_LOG_I(TAG, "Plugin path: %s", path);

    // Try loading the plugin
    if(plugin_manager_load_single(app->plugin_manager, path) != PluginManagerErrorNone) {
        FURI_LOG_E(TAG, "Failed to load parse plugin");
        /* Clean up the allocated but unused plugin manager */
        plugin_manager_free(app->plugin_manager);
        composite_api_resolver_free(app->resolver);
        app->plugin_manager = NULL;
        app->resolver = NULL;
        /* Show error with Exit button */
        Widget* widget = app->widget;
        widget_reset(widget);
        FuriString* s = furi_string_alloc();
        furi_string_printf(
            s,
            "\e#Loading Failed\n\n"
            "Card: %s\n"
            "Memory may be low. Please\n"
            "reboot and try again.",
            app->card_type);
        widget_add_text_scroll_element(widget, 0, 0, 128, 64, furi_string_get_cstr(s));
        widget_add_button_element(
            widget, GuiButtonTypeRight, "Exit", metroflip_exit_widget_callback, app);
        furi_string_free(s);
        view_dispatcher_switch_to_view(app->view_dispatcher, MetroflipViewWidget);
        return;
    }

    // Get and run the plugin's on_enter function
    const MetroflipPlugin* plugin = plugin_manager_get_ep(app->plugin_manager, 0);
    plugin->plugin_on_enter(app);
}

bool metroflip_scene_parse_on_event(void* context, SceneManagerEvent event) {
    Metroflip* app = context;
    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MetroflipCustomEventWrongCard) {
            if(strcmp(app->card_type, "calypso") == 0 && !app->data_loaded &&
               furi_string_empty(app->calypso_file_data)) {
                // Cards of type B are tried there first. This one may be known to the other plugin
                // for cards with a processor
                metroflip_scene_parse_on_exit(app);
                app->card_type = "atr";
                metroflip_scene_parse_on_enter(app);
                return true;
            }
            FURI_LOG_I(TAG, "Wrong card event received - switching to unknown scene");
            // The plugin has found out that it is not its card after all. A DESFire card is still
            // the one that its applications say, only the data can not be read
            if(!app->is_desfire &&
               (app->plugin_manager || app->protocol == NfcProtocolMfClassic)) {
                app->card_type = "Unknown Card";
            } else if(app->plugin_manager) {
                // Its memory is given back when the plugin is closed
                static char card_name[METROFLIP_CARD_VIEW_TITLE_LEN];
                const MetroflipPlugin* plugin = plugin_manager_get_ep(app->plugin_manager, 0);
                strlcpy(card_name, plugin->card_name, sizeof(card_name));
                app->card_type = card_name;
            }
            scene_manager_next_scene(app->scene_manager, MetroflipSceneUnknown);
            return true;
        } else if(event.event == MetroflipCustomEventTick) {
            metroflip_card_view_tick(app);
            return true;
        } else if(event.event == MetroflipCustomEventSaveRequest) {
            scene_manager_next_scene(app->scene_manager, MetroflipSceneSave);
            return true;
        } else if(event.event == MetroflipCustomEventDeleteRequest) {
            scene_manager_next_scene(app->scene_manager, MetroflipSceneDelete);
            return true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        FURI_LOG_I(TAG, "Back event received - returning to start");
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
        return true;
    }

    // Delegate to plugin only if one is loaded
    if(app->plugin_manager) {
        const MetroflipPlugin* plugin = plugin_manager_get_ep(app->plugin_manager, 0);
        if(plugin) return plugin->plugin_on_event(app, event);
    }
    return false;
}

void metroflip_scene_parse_on_exit(void* context) {
    Metroflip* app = context;

    // Clean up plugin if one was loaded
    if(app->plugin_manager) {
        const MetroflipPlugin* plugin = plugin_manager_get_ep(app->plugin_manager, 0);
        if(plugin) plugin->plugin_on_exit(app);

        plugin_manager_free(app->plugin_manager);
        composite_api_resolver_free(app->resolver);
        app->plugin_manager = NULL;
        app->resolver = NULL;
    }

    // The error message
    widget_reset(app->widget);

    // Reset the card view model (the view itself stays alive and registered
    // so the view dispatcher can safely deliver pending input release events).
    metroflip_card_view_free(app);

    // The scene for unknown cards still needs is_desfire
    app->data_loaded = false;
}
