#pragma once

#include <gui/view.h>

/** Big-number screen: header, number, "was N", step line and < Menu > buttons. */

typedef enum {
    VbeValueKeyLeft,
    VbeValueKeyRight,
    VbeValueKeyUp,
    VbeValueKeyDown,
    VbeValueKeyOk,
} VbeValueKey;

typedef struct VbeValueView VbeValueView;

typedef void (*VbeValueViewCallback)(void* context, VbeValueKey key);

VbeValueView* vbe_value_view_alloc(void);
void vbe_value_view_free(VbeValueView* value_view);
View* vbe_value_view_get_view(VbeValueView* value_view);

void vbe_value_view_set_callback(
    VbeValueView* value_view,
    VbeValueViewCallback callback,
    void* context);

/**
 * @param header   left header text
 * @param tag      right header text (e.g. "edited"), may be empty
 * @param number   the value as text; NULL shows "Not a value block now"
 * @param was      "was N" line, NULL when unchanged
 * @param step     step shown in the step line and on the < > buttons
 */
void vbe_value_view_set(
    VbeValueView* value_view,
    const char* header,
    const char* tag,
    const char* number,
    const char* was,
    uint32_t step);

/** Short message in the middle of the screen (about 1.4 s, or until the next key). */
void vbe_value_view_show_toast(VbeValueView* value_view, const char* text);

/** Grid mode (advanced field): shows the 16 bytes of the block in 2 rows, with the field's
 *  bytes inverted, in place of the "was" and step lines. Pass NULL to leave grid mode. */
void vbe_value_view_set_grid(
    VbeValueView* value_view,
    const uint8_t* bytes16,
    uint8_t hl_offset,
    uint8_t hl_length);
