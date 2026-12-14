#pragma once
#include "saved_storage.h"
#include <gui/canvas.h>
#include <input/input.h>

typedef enum {
    SavedMenu,
    SavedJournal,
    SavedFavorites,
    SavedSettings
} SavedPage;
typedef enum {
    SavedNoNotice,
    SavedStored,
    SavedFull,
    SavedExported,
    SavedWriteFailed,
    SavedNeedModule
} SavedNotice;
typedef struct {
    SavedData data;
    SavedPage page;
    SavedNotice notice;
    SlotRead loaded;
    bool open, dirty, export_requested, confirm, clear_all, track_requested;
    uint8_t slot, cursor, filter;
} SavedPanel;

void saved_panel_input(SavedPanel* panel, const InputEvent* event);
void saved_panel_draw(Canvas* canvas, const SavedPanel* panel);
