#include "../filter_scout_i.h"
#include "filter_scout_icons.h"

#include <storage/storage.h>

enum {
    StartRowScan,
    StartRowGuide,
    StartRowAbout,
};

static void filter_scout_scene_start_error(FilterScoutApp* app, ScoutStartResult result) {
    const char* text = "Can't read the file";
    if(result == ScoutStartNoMemory) {
        text = "Not enough memory.\nReboot and try again.";
    } else if(result == ScoutStartUnsupported) {
        text = "Pick an Ultralight dump,\nlike a Vizit RF 3.1 key.";
    } else if(result == ScoutStartBusy) {
        text = "NFC is busy.\nClose other NFC apps.";
    }

    DialogMessage* message = dialog_message_alloc();
    dialog_message_set_header(message, "Can't scan", 64, 3, AlignCenter, AlignTop);
    dialog_message_set_text(message, text, 64, 32, AlignCenter, AlignCenter);
    dialog_message_set_buttons(message, NULL, "OK", NULL);
    dialog_message_show(app->dialogs, message);
    dialog_message_free(message);
}

static bool filter_scout_scene_start_pick_and_start(FilterScoutApp* app) {
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".nfc", &I_Nfc_10px);
    options.base_path = EXT_PATH("nfc");
    if(furi_string_empty(app->path)) furi_string_set(app->path, EXT_PATH("nfc"));
    if(!dialog_file_browser_show(app->dialogs, app->path, app->path, &options)) return false;

    const ScoutStartResult result =
        scout_engine_start(app->engine, furi_string_get_cstr(app->path));
    if(result != ScoutStartOk) {
        filter_scout_scene_start_error(app, result);
        return false;
    }

    scout_rules_reset(&app->rules, scout_dump_version_ok(scout_engine_get_dump(app->engine)));
    app->dropped = 0;
    return true;
}

void filter_scout_scene_start_on_enter(void* context) {
    FilterScoutApp* app = context;
    scout_menu_reset(app->menu, "Filter Scout", NULL);
    scout_menu_add(app->menu, ScoutGlyphScan, "Scan reader", "");
    scout_menu_add(app->menu, ScoutGlyphGuide, "Filter guide", "");
    scout_menu_add(app->menu, ScoutGlyphInfo, "About", "");
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneStart));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_start_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event > StartRowAbout) return false;

    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneStart, event.event);
    switch(event.event) {
    case StartRowScan:
        if(filter_scout_scene_start_pick_and_start(app)) {
            scene_manager_next_scene(app->scene_manager, FilterScoutSceneScan);
        }
        return true;
    case StartRowGuide:
        scene_manager_next_scene(app->scene_manager, FilterScoutSceneGuide);
        return true;
    case StartRowAbout:
        scene_manager_set_scene_state(
            app->scene_manager, FilterScoutSceneDetail, FilterScoutPageAbout);
        scene_manager_next_scene(app->scene_manager, FilterScoutSceneDetail);
        return true;
    default:
        return false;
    }
}

void filter_scout_scene_start_on_exit(void* context) {
    UNUSED(context);
}
