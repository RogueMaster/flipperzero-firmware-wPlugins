#pragma once

#include <gui/view.h>
#include <stdint.h>

// Looks and behaves like the firmware's Submenu, but a row can also show a
// value on its right side.

typedef struct MainMenu MainMenu;

typedef void (*MainMenuCallback)(void* context, uint32_t index);

MainMenu* main_menu_alloc(const char* header, MainMenuCallback callback, void* context);
void main_menu_free(MainMenu* menu);
View* main_menu_get_view(MainMenu* menu);

// Strings are not copied, so they must outlive the menu
void main_menu_add_item(MainMenu* menu, const char* label, uint32_t index);
void main_menu_set_value(MainMenu* menu, uint32_t index, const char* value);
