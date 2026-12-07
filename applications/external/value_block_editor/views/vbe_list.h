#pragma once

#include <gui/view.h>

/** Menu with a header, text on the left and an optional value on the right.
 *  Up/Down move (wrapping), OK activates, Back is left to the scene manager. */

#define VBE_LIST_MAX_ITEMS 64

typedef struct VbeList VbeList;

typedef void (*VbeListCallback)(void* context, uint32_t id);

VbeList* vbe_list_alloc(void);
void vbe_list_free(VbeList* list);
View* vbe_list_get_view(VbeList* list);

void vbe_list_set_callback(VbeList* list, VbeListCallback callback, void* context);

void vbe_list_reset(VbeList* list, const char* title);
/** @param id passed to the callback when the item is activated. */
void vbe_list_add(VbeList* list, const char* left, const char* right, uint32_t id);

/** Selection is an index into the items, in the order they were added. */
void vbe_list_set_selected(VbeList* list, uint32_t index);
uint32_t vbe_list_get_selected(VbeList* list);

/** Short message over the list, gone after about 1.4 s or at the next key press. */
void vbe_list_show_toast(VbeList* list, const char* text);

/** Ids passed to the callback for the footer buttons (Left key / Right key). */
#define VBE_LIST_ID_FOOTER_LEFT  250
#define VBE_LIST_ID_FOOTER_RIGHT 251

/** Shows a button bar (e.g. "Back", "Save"). Rows shrink to 4. Pass NULL to leave one out.
 *  Right key and OK-less shortcut: Right sends FOOTER_RIGHT, Left sends FOOTER_LEFT. */
void vbe_list_set_footer(VbeList* list, const char* left, const char* right);
