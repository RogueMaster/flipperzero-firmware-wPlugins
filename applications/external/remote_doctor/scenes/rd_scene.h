#pragma once

#include <gui/scene_manager.h>

/* One list generates the scene id enum and the three handler tables, so they
 * can never drift out of sync. */
#define ADD_SCENE(name) RdScene_##name,
typedef enum {
#include "rd_scene_config.h"
    RdSceneNum,
} RdSceneIndex;
#undef ADD_SCENE

extern const SceneManagerHandlers rd_scene_handlers;

#define ADD_SCENE(name) void rd_scene_##name##_on_enter(void* context);
#include "rd_scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(name) bool rd_scene_##name##_on_event(void* context, SceneManagerEvent event);
#include "rd_scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(name) void rd_scene_##name##_on_exit(void* context);
#include "rd_scene_config.h"
#undef ADD_SCENE
