#include "ss_scene.h"

#define ADD_SCENE(name) ss_scene_##name##_on_enter,
static void (*const ss_on_enter_handlers[])(void*) = {
#include "ss_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(name) ss_scene_##name##_on_event,
static bool (*const ss_on_event_handlers[])(void*, SceneManagerEvent) = {
#include "ss_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(name) ss_scene_##name##_on_exit,
static void (*const ss_on_exit_handlers[])(void*) = {
#include "ss_scene_config.h"
};
#undef ADD_SCENE

const SceneManagerHandlers ss_scene_handlers = {
    .on_enter_handlers = ss_on_enter_handlers,
    .on_event_handlers = ss_on_event_handlers,
    .on_exit_handlers = ss_on_exit_handlers,
    .scene_num = SsSceneNum,
};
