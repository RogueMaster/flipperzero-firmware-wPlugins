#pragma once

#include <gui/scene_manager.h>

#define ADD_SCENE(prefix, name, id) FilterScoutScene##id,
typedef enum {
#include "filter_scout_scene_config.h"
    FilterScoutSceneNum,
} FilterScoutScene;
#undef ADD_SCENE

extern const SceneManagerHandlers filter_scout_scene_handlers;

#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_enter(void* context);
#include "filter_scout_scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) \
    bool prefix##_scene_##name##_on_event(void* context, SceneManagerEvent event);
#include "filter_scout_scene_config.h"
#undef ADD_SCENE

#define ADD_SCENE(prefix, name, id) void prefix##_scene_##name##_on_exit(void* context);
#include "filter_scout_scene_config.h"
#undef ADD_SCENE
