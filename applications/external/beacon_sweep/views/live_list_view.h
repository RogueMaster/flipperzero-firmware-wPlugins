#pragma once

#include <gui/view.h>
#include "../beacon_sweep_types.h"
#include "../scanner_engine.h"

typedef struct LiveListView LiveListView;

typedef void (*LiveListSelectCallback)(size_t index, void* context);
typedef void (*LiveListActionCallback)(void* context);

LiveListView* live_list_view_alloc(void);
void live_list_view_free(LiveListView* instance);

View* live_list_view_get_view(LiveListView* instance);

void live_list_view_set_callbacks(
    LiveListView* instance,
    LiveListSelectCallback on_select,
    LiveListActionCallback on_open_menu,
    LiveListActionCallback on_toggle_pause,
    LiveListActionCallback on_navigate,
    void* context);

/**
 * Snapshot current scanner status and store items into the view model and trigger redraw.
 */
void live_list_view_refresh(
    LiveListView* instance,
    BeaconStore* store,
    const ScannerStatus* status);
