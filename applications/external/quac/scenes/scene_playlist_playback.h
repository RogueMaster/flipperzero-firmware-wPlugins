#pragma once

#include "../quac.h"

void scene_playlist_playback_open(App* app, const Item* item, bool play_once);
void scene_playlist_playback_on_enter(void* context);
bool scene_playlist_playback_on_event(void* context, SceneManagerEvent event);
void scene_playlist_playback_on_exit(void* context);
