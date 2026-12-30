/* The channels to read: Public plus the # channels kept in channels.txt on the SD card. */
#pragma once

#include "app.h"

#include <storage/storage.h>

/* Fill app->channels with Public and the saved # channels. */
void channels_load(App* app, Storage* storage);
/* Write the # channels to the SD card. */
bool channels_save(const App* app, Storage* storage);
/* Add a # channel; false when it is empty, already there or the list is full. */
bool channels_add(App* app, const char* name);
/* Remove a channel. Public (index 0) stays. */
void channels_remove(App* app, size_t index);
bool channels_has(const App* app, const char* name);
/* Turn keyboard input into a MeshCore name: lower case, '-' for '_' and space. */
void channels_clean_typed(char* name);
