#pragma once

#include <gui/view.h>
#include <stdint.h>

// Key format picker: favorite formats first, then every brand from A to Z.
// Up/Down moves one row, Left/Right jumps between letters, OK selects and
// holding OK adds or removes a favorite.

typedef struct FormatMenu FormatMenu;

// Called with an index into all_formats when the user picks a format
typedef void (*FormatMenuCallback)(void* context, uint32_t format_index);

FormatMenu* format_menu_alloc(void);
void format_menu_free(FormatMenu* menu);
View* format_menu_get_view(FormatMenu* menu);
void format_menu_set_callback(FormatMenu* menu, FormatMenuCallback callback, void* context);
