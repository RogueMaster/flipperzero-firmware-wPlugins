#include "scene.h"

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_enter,
static void (*const flipperlog_scene_on_enter_handlers[])(void*) = {
#include "scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_event,
static bool (*const flipperlog_scene_on_event_handlers[])(void* context, SceneManagerEvent event) =
    {
#include "scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_exit,
static void (*const flipperlog_scene_on_exit_handlers[])(void* context) = {
#include "scene_config.h"
};
#undef ADD_SCENE

const SceneManagerHandlers flipperlog_scene_handlers = {
    .on_enter_handlers = flipperlog_scene_on_enter_handlers,
    .on_event_handlers = flipperlog_scene_on_event_handlers,
    .on_exit_handlers = flipperlog_scene_on_exit_handlers,
    .scene_num = FlipperLogSceneCount,
};
