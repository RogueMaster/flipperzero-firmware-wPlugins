#include "../filter_scout_i.h"
#include "filter_scout_icons.h"

#include <storage/storage.h>

// Advanced scan: the user's own dump
static bool filter_scout_scene_start_pick_and_start(FilterScoutApp* app) {
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".nfc", &I_Nfc_10px);
    options.base_path = EXT_PATH("nfc");
    if(furi_string_empty(app->path)) furi_string_set(app->path, EXT_PATH("nfc"));
    if(!dialog_file_browser_show(app->dialogs, app->path, app->path, &options)) return false;
    return filter_scout_scan_start(app, furi_string_get_cstr(app->path));
}

void filter_scout_scene_start_on_enter(void* context) {
    FilterScoutApp* app = context;
    scout_menu_reset(app->menu, "Filter Scout", NULL, NULL);
    // Rows in FilterScoutStartRow order
    scout_menu_add(app->menu, ScoutGlyphScan, "Scan reader", "");
    scout_menu_add(app->menu, ScoutGlyphFolder, "Advanced scan", "");
    scout_menu_add(app->menu, ScoutGlyphTag, "Test tag", "");
    scout_menu_add(app->menu, ScoutGlyphGuide, "Filter guide", "");
    scout_menu_add(app->menu, ScoutGlyphInfo, "About", "");
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneStart));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_start_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event >= FilterScoutStartCount) {
        return false;
    }

    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneStart, event.event);
    switch(event.event) {
    case FilterScoutStartScan:
    case FilterScoutStartTest:
        scene_manager_next_scene(app->scene_manager, FilterScoutSceneReaders);
        return true;
    case FilterScoutStartAdvanced:
        if(filter_scout_scene_start_pick_and_start(app)) {
            scene_manager_next_scene(app->scene_manager, FilterScoutSceneScan);
        }
        return true;
    case FilterScoutStartGuide:
        scene_manager_next_scene(app->scene_manager, FilterScoutSceneGuide);
        return true;
    case FilterScoutStartAbout:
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
