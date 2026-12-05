#include "uulm_card_zero_scene.h"

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_enter,
static void (*const uulm_card_zero_on_enter_handlers[])(void*) = {
#include "uulm_card_zero_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_event,
static bool (*const uulm_card_zero_on_event_handlers[])(void* context, SceneManagerEvent event) = {
#include "uulm_card_zero_scene_config.h"
};
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) prefix##_scene_##name##_on_exit,
static void (*const uulm_card_zero_on_exit_handlers[])(void* context) = {
#include "uulm_card_zero_scene_config.h"
};
#undef ADD_SCENE

const SceneManagerHandlers uulm_card_zero_scene_handlers = {
    .on_enter_handlers = uulm_card_zero_on_enter_handlers,
    .on_event_handlers = uulm_card_zero_on_event_handlers,
    .on_exit_handlers = uulm_card_zero_on_exit_handlers,
    .scene_num = UUlmCardZeroSceneNum,
};
