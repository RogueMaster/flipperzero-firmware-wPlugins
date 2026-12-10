#include "filter_scout_scene.h"

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_enter,
static void (*const filter_scout_on_enter_handlers[])(void*) = {
#include "filter_scout_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_event,
static bool (*const filter_scout_on_event_handlers[])(void* context, SceneManagerEvent event) = {
#include "filter_scout_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_exit,
static void (*const filter_scout_on_exit_handlers[])(void* context) = {
#include "filter_scout_scene_config.h"
};
#undef ADD_SCENE

const SceneManagerHandlers filter_scout_scene_handlers = {
    .on_enter_handlers = filter_scout_on_enter_handlers,
    .on_event_handlers = filter_scout_on_event_handlers,
    .on_exit_handlers = filter_scout_on_exit_handlers,
    .scene_num = FilterScoutSceneNum,
};
