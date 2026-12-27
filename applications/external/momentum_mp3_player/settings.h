#pragma once

#include "mp3_player.h"

void settings_set_defaults(PlayerSettings* settings);
bool settings_load(PlayerSettings* settings);
bool settings_save(const PlayerSettings* settings);
