// SPDX-License-Identifier: GPL-3.0-only
// A list under the app's header (the logo and a title): a menu, whose rows OK picks, and a
// settings list, whose rows Left and Right step through their values. It stands in for the
// firmware's Submenu and VariableItemList, which have no room for the logo, and is used the
// same way.
#pragma once

#include <furi.h>
#include <gui/view.h>

#define MT_LIST_MAX   16 // rows
#define MT_LIST_LABEL 24
#define MT_LIST_VALUE 16
#define MT_LIST_TITLE 32

typedef struct MtList MtList;
typedef struct MtListItem MtListItem;

// A menu row was picked (OK): its index, as it was added.
typedef void (*MtListPickCallback)(void* context, uint32_t index);
// A settings row's value was stepped: the item's new index is set; the callback sets its
// text (and whatever the value is for).
typedef void (*MtListChangeCallback)(MtListItem* item);

MtList* mt_list_alloc(void);
void mt_list_free(MtList* list);
View* mt_list_get_view(MtList* list);

// Empties it (rows, title, cursor), to be filled again.
void mt_list_reset(MtList* list);
void mt_list_set_header(MtList* list, const char* title);

// A menu row.
void mt_list_add_item(
    MtList* list,
    const char* label,
    uint32_t index,
    MtListPickCallback callback,
    void* context);
// Puts the cursor on the menu row added with this index.
void mt_list_set_selected_item(MtList* list, uint32_t index);

// A settings row with values_count values (0 to values_count - 1), at 0 until set.
MtListItem* mt_list_add(
    MtList* list,
    const char* label,
    uint8_t values_count,
    MtListChangeCallback callback,
    void* context);
// The row the cursor is on, counted from the top.
uint8_t mt_list_get_selected_item_index(MtList* list);

void mt_list_item_set_value_index(MtListItem* item, uint8_t index);
void mt_list_item_set_value_text(MtListItem* item, const char* text);
uint8_t mt_list_item_get_value_index(MtListItem* item);
void* mt_list_item_get_context(MtListItem* item);
