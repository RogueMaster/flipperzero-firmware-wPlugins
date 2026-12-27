// The top of every screen: the Meshtastic logo, a title, something short on the right, a rule.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <furi.h>
#include <gui/canvas.h>

// Left or Right on a top-level screen: on to the previous (-1) or next (+1) one.
// Called on the GUI thread.
typedef void (*MtViewPageCallback)(void* context, int8_t direction);

// A screen asks for the canned messages, to send one to `to` (MT_BROADCAST = everyone on
// the channel). Called on the GUI thread.
typedef void (*MtViewComposeCallback)(void* context, uint32_t to, uint8_t channel);

// Where a screen's own content may start.
#define MT_HEADER_HEIGHT 13

// Draws the header and leaves the canvas black on FontSecondary, ready for the content.
// The title is shortened to what fits beside the logo and `right` (NULL or "" for none).
void mt_view_header_draw(Canvas* canvas, const char* title, const char* right);

// The same, but `right` is left out when the whole title does not fit beside it:
// for a right side that only repeats the title in short (a node's short name).
void mt_view_header_draw_title_first(Canvas* canvas, const char* title, const char* right);
