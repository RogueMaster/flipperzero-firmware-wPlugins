#include "irs_scene.h"

#define ADD_SCENE(name) irs_scene_##name##_on_enter,
static void (*const irs_on_enter_handlers[])(void*) = {
#include "irs_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(name) irs_scene_##name##_on_event,
static bool (*const irs_on_event_handlers[])(void*, SceneManagerEvent) = {
#include "irs_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(name) irs_scene_##name##_on_exit,
static void (*const irs_on_exit_handlers[])(void*) = {
#include "irs_scene_config.h"
};
#undef ADD_SCENE

const SceneManagerHandlers irs_scene_handlers = {
    .on_enter_handlers = irs_on_enter_handlers,
    .on_event_handlers = irs_on_event_handlers,
    .on_exit_handlers = irs_on_exit_handlers,
    .scene_num = IrsSceneNum,
};
