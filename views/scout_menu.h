#pragma once

// A list screen in the app's style: header (with an optional Right tab), rows with a glyph, a
// label and a right-aligned value, and an optional one-line footer.

#include "scout_draw.h"

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCOUT_MENU_ROWS_MAX (10U)

// Buffer sizes, terminator included: longer text is cut
#define SCOUT_MENU_LABEL_MAX  (20U)
#define SCOUT_MENU_VALUE_MAX  (12U)
#define SCOUT_MENU_FOOTER_MAX (28U)
#define SCOUT_MENU_EMPTY_MAX  (72U)

typedef struct ScoutMenu ScoutMenu;

// OK sends the row index; Right sends SCOUT_MENU_EVENT_TAB when the header has a tab, Left
// SCOUT_MENU_EVENT_LEFT_TAB when it has a left one
#define SCOUT_MENU_EVENT_TAB      (0x100U)
#define SCOUT_MENU_EVENT_LEFT_TAB (0x101U)

typedef void (*ScoutMenuCallback)(void* context, uint32_t event);

ScoutMenu* scout_menu_alloc(void);
void scout_menu_free(ScoutMenu* menu);
View* scout_menu_get_view(ScoutMenu* menu);

void scout_menu_set_callback(ScoutMenu* menu, ScoutMenuCallback callback, void* context);

/** Clear rows, footer and empty text, select the first row. Header tabs, NULL for none: Left
 *  fires left_tab, Right right_tab. */
void scout_menu_reset(
    ScoutMenu* menu,
    const char* title,
    const char* left_tab,
    const char* right_tab);

/** Rows past SCOUT_MENU_ROWS_MAX are ignored. */
void scout_menu_add(ScoutMenu* menu, ScoutGlyph glyph, const char* label, const char* value);

void scout_menu_set_footer(ScoutMenu* menu, const char* footer);

/** Shown instead of the rows while there are none. Lines split on \n. */
void scout_menu_set_empty(ScoutMenu* menu, const char* text);

void scout_menu_set_selected(ScoutMenu* menu, uint32_t index);
uint32_t scout_menu_get_selected(ScoutMenu* menu);

#ifdef __cplusplus
}
#endif
