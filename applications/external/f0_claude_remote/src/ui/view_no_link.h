#pragma once

#include <gui/canvas.h>

#include "../core/keymap_key.h"
#include "../core/link.h"

void view_no_link_draw(Canvas* canvas, Link link, const Icon* switch_mark);

void view_no_link_draw_voice_cut(Canvas* canvas, Link link, KeymapKey key);
