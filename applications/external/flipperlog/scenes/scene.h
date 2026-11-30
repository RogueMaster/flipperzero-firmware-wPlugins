#pragma once

#include <gui/scene_manager.h>

// ? scene_config.h is included once per ADD_SCENE definition, each pass generates different code
#define ADD_SCENE(prefix, name, id) FlipperLogScene##id,
typedef enum {
#include "scene_config.h"
    FlipperLogSceneCount,
} FlipperLogScene;
#undef ADD_SCENE

extern const SceneManagerHandlers flipperlog_scene_handlers;

#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_enter(void*);
#include "scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) \
    bool prefix##_scene_##name##_on_event(void* context, SceneManagerEvent event);
#include "scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_exit(void* context);
#include "scene_config.h"
#undef ADD_SCENE
