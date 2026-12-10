#pragma once

#include "scout_engine.h"
#include "scout_kb.h"
#include "scout_rules.h"
#include "scenes/filter_scout_scene.h"
#include "views/scout_menu.h"
#include "views/scout_scan.h"
#include "views/scout_text.h"

#include <furi.h>
#include <dialogs/dialogs.h>
#include <gui/gui.h>
#include <gui/scene_manager.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>

#define FILTER_SCOUT_TICK_MS (50U)

typedef enum {
    FilterScoutViewMenu,
    FilterScoutViewScan,
    FilterScoutViewText,
} FilterScoutView;

/** Pages of the Detail scene. The first ones are the filters, in ScoutFilter order. */
typedef enum {
    FilterScoutPageOther = ScoutFilterCount,
    FilterScoutPageTags,
    FilterScoutPageAbout,
} FilterScoutPage;

/** Detail scene state: the page, plus this flag to add what the last scan found. */
#define FILTER_SCOUT_PAGE_WITH_SCAN (0x100U)
_Static_assert(FilterScoutPageAbout < FILTER_SCOUT_PAGE_WITH_SCAN, "pages stay below the flag");

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    DialogsApp* dialogs;
    NotificationApp* notifications;
    ScoutEngine* engine;
    ScoutMenu* menu;
    ScoutScan* scan;
    ScoutText* text_view;
    FuriString* path; // last dump picked
    FuriString* text; // Detail page text, built here and copied into the view

    ScoutRules rules; // the running or last scan
    uint32_t last_frame_tick;
    uint8_t phase;
} FilterScoutApp;

/** Menu and scan view callback: forward the event to the current scene. */
void filter_scout_view_callback(void* context, uint32_t event);
