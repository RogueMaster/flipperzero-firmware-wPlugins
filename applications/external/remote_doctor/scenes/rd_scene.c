#include "rd_scene.h"

#define ADD_SCENE(name) rd_scene_##name##_on_enter,
static void (*const rd_on_enter_handlers[])(void*) = {
#include "rd_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(name) rd_scene_##name##_on_event,
static bool (*const rd_on_event_handlers[])(void*, SceneManagerEvent) = {
#include "rd_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(name) rd_scene_##name##_on_exit,
static void (*const rd_on_exit_handlers[])(void*) = {
#include "rd_scene_config.h"
};
#undef ADD_SCENE

const SceneManagerHandlers rd_scene_handlers = {
    .on_enter_handlers = rd_on_enter_handlers,
    .on_event_handlers = rd_on_event_handlers,
    .on_exit_handlers = rd_on_exit_handlers,
    .scene_num = RdSceneNum,
};
