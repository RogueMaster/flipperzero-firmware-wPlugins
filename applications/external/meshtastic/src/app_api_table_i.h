// SPDX-License-Identifier: GPL-3.0-only
// The app's functions its plugins may call (app_api_table.cpp). A plugin built without one
// it needs fails to load, and `ufbt` lists it in its "Symbols not resolved" warning: add
// the function here, with its prototype as in its header.
// The firmware's headers first, outside the extern "C" (they have their own); then the
// app's, which have none.
#include <furi.h>
#include <gui/canvas.h>

extern "C" {
#include "mt_emoji.h"
#include "mt_geo.h"
#include "mt_link.h"
#include "mt_model.h"
#include "mt_text.h"
#include "mt_view_chirpy.h"
#include "mt_view_header.h"
}

// Only functions the app uses itself belong here: one only plugins use would stay in the
// app the whole time (the linker keeps all of the table), costing more than it saves.
static constexpr auto app_api_table = sort(create_array_t<sym_entry>(
    // mt_model
    API_METHOD(mt_model_lock, void, (MtModel*)),
    API_METHOD(mt_model_unlock, void, (MtModel*)),
    API_METHOD(mt_model_my_node, MtNode*, (MtModel*)),
    API_METHOD(mt_model_node_find, MtNode*, (MtModel*, uint32_t)),
    API_METHOD(mt_model_channel_name, void, (MtModel*, uint8_t, char*, size_t)),
    API_METHOD(mt_model_message_at, MtMessage*, (MtModel*, uint16_t)),
    API_METHOD(mt_model_now, uint32_t, (MtModel*)),
    API_METHOD(mt_model_unread, uint16_t, (MtModel*)),
    API_METHOD(mt_model_emoji, const MtEmojiNames*, (const MtModel*, uint32_t)),
    // mt_text
    API_METHOD(mt_text_ascii, size_t, (char*, size_t, const char*)),
    API_METHOD(mt_text_list_count, uint16_t, (const char*, char)),
    API_METHOD(mt_text_list_item, bool, (const char*, char, uint16_t, char*, size_t)),
    API_METHOD(mt_text_age, void, (char*, size_t, uint32_t, uint32_t)),
    API_METHOD(mt_text_fixed, void, (char*, size_t, float, uint8_t, bool)),
    API_METHOD(mt_text_emoji_at, bool, (const char*, uint16_t*)),
    // mt_emoji
    API_METHOD(mt_emoji_picture, bool, (uint16_t, uint8_t*)),
    // mt_geo, mt_link: the parts the app uses
    API_METHOD(mt_geo_distance_m, uint32_t, (int32_t, int32_t, int32_t, int32_t, const char**)),
    API_METHOD(mt_geo_format, void, (char*, size_t, uint32_t, const char*)),
    API_METHOD(mt_pb_put_key, size_t, (uint8_t*, uint32_t, uint8_t, uint32_t)),
    // screens
    API_METHOD(mt_view_chirpy_draw, void, (Canvas*, int32_t, bool)),
    API_METHOD(mt_view_header_draw, void, (Canvas*, const char*, const char*)),
    API_VARIABLE(mt_chirpy_mood_from, const MtChirpyMood*)));
