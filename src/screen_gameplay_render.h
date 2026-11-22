#pragma once
#include <gui/canvas.h>
#include <stdint.h>
#include "screen_gameplay_game.h"

void render_game(Canvas* canvas, const Game* game, uint32_t now, bool bomb_charging);
