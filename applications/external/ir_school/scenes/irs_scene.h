#pragma once

#include <gui/scene_manager.h>

/* One list generates the scene id enum and the three handler tables, so they
 * can never drift out of sync. */
#define ADD_SCENE(name) IrsScene_##name,
typedef enum {
#include "irs_scene_config.h"
    IrsSceneNum,
} IrsSceneIndex;
#undef ADD_SCENE

extern const SceneManagerHandlers irs_scene_handlers;

#define ADD_SCENE(name) void irs_scene_##name##_on_enter(void* context);
#include "irs_scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(name) bool irs_scene_##name##_on_event(void* context, SceneManagerEvent event);
#include "irs_scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(name) void irs_scene_##name##_on_exit(void* context);
#include "irs_scene_config.h"
#undef ADD_SCENE
