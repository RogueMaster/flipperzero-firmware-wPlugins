#pragma once

#include <gui/scene_manager.h>

/* Scene ids */
#define ADD_SCENE(prefix, name, id) UUlmCardZeroScene##id,
typedef enum {
#include "uulm_card_zero_scene_config.h"
    UUlmCardZeroSceneNum,
} UUlmCardZeroScene;
#undef ADD_SCENE

extern const SceneManagerHandlers uulm_card_zero_scene_handlers;

/* on_enter handlers */
#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_enter(void* context);
#include "uulm_card_zero_scene_config.h"
#undef ADD_SCENE

/* on_event handlers */
#define ADD_SCENE(prefix, name, id) \
    bool prefix##_scene_##name##_on_event(void* context, SceneManagerEvent event);
#include "uulm_card_zero_scene_config.h"
#undef ADD_SCENE

/* on_exit handlers */
#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_exit(void* context);
#include "uulm_card_zero_scene_config.h"
#undef ADD_SCENE
