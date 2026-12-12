#include "../filter_scout_i.h"

#include <storage/storage.h>

// Picks the reader for Scan reader or Test tag, whichever Start picked. Scene state: the row,
// which Test tag also reads as its reader, Again included

// Scan reader: emulate a dump that ships with the app, so the reader runs all its filters. The
// keys are made up: no reader has them enrolled
static const char* const filter_scout_builtin_dumps[ScoutReaderCount] = {
    [ScoutReaderVizit] = APP_ASSETS_PATH("Vizit.nfc"),
    [ScoutReaderIronLogic] = APP_ASSETS_PATH("Iron Logic.nfc"),
};

static bool filter_scout_scene_readers_test(FilterScoutApp* app) {
    return scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneStart) ==
           FilterScoutStartTest;
}

void filter_scout_scene_readers_on_enter(void* context) {
    FilterScoutApp* app = context;
    const bool test = filter_scout_scene_readers_test(app);
    scout_menu_reset(app->menu, test ? "Test tag" : "Scan reader", NULL, NULL);
    for(size_t i = 0; i < ScoutReaderCount; i++) {
        scout_menu_add(
            app->menu, test ? ScoutGlyphTag : ScoutGlyphScan, scout_kb_readers[i].name, "");
    }
    scout_menu_set_selected(
        app->menu, scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneReaders));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewMenu);
}

bool filter_scout_scene_readers_on_event(void* context, SceneManagerEvent event) {
    FilterScoutApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event >= ScoutReaderCount) return false;

    scene_manager_set_scene_state(app->scene_manager, FilterScoutSceneReaders, event.event);
    if(filter_scout_scene_readers_test(app)) {
        scene_manager_next_scene(app->scene_manager, FilterScoutSceneTagTest);
    } else if(filter_scout_scan_start(app, filter_scout_builtin_dumps[event.event])) {
        scene_manager_next_scene(app->scene_manager, FilterScoutSceneScan);
    }
    return true;
}

void filter_scout_scene_readers_on_exit(void* context) {
    UNUSED(context);
}
