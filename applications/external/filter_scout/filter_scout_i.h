#pragma once

#include "scout_engine.h"
#include "scout_kb.h"
#include "scout_rules.h"
#include "scout_tag.h"
#include "scout_tester.h"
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
    FilterScoutPageTags, /**< One page per ScoutReader, from here. */
    FilterScoutPageAbout = FilterScoutPageTags + ScoutReaderCount,
    FilterScoutPageUid, /**< Readers that stop at the UID. */
} FilterScoutPage;

/** Detail scene state: the page, plus this flag to add what the last scan found. */
#define FILTER_SCOUT_PAGE_WITH_SCAN (0x100U)
_Static_assert(FilterScoutPageUid < FILTER_SCOUT_PAGE_WITH_SCAN, "pages stay below the flag");
/** Detail scene state for a tag's page: this flag plus its index in scout_kb_blanks. */
#define FILTER_SCOUT_PAGE_BLANK (0x200U)
/** Detail scene state for Test tag's results: this flag plus a filter, or FilterScoutPageOther
 *  for the tags that behave like the one tested. */
#define FILTER_SCOUT_PAGE_TAG   (0x400U)

/** Start scene state: the row picked, in menu order. Readers reads it to tell Scan reader from
 *  Test tag. */
typedef enum {
    FilterScoutStartScan,
    FilterScoutStartAdvanced,
    FilterScoutStartTest,
    FilterScoutStartGuide,
    FilterScoutStartAbout,
    FilterScoutStartCount,
} FilterScoutStartRow;

#define FILTER_SCOUT_NFC_BUSY "NFC is busy. Close\nother NFC apps or CLI."

/** Test tag couldn't put Vizit's page 3 back: the tag needs it. */
#define FILTER_SCOUT_UNRESTORED "Page 3 NOT restored"

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    DialogsApp* dialogs;
    NotificationApp* notifications;
    ScoutEngine* engine;
    ScoutTester* tester; // only while Test tag is on screen: its 4 KB stack stays free
    ScoutMenu* menu;
    ScoutScan* scan;
    ScoutText* text_view;
    FuriString* path; // last dump picked
    FuriString* scan_path; // the dump scanned: Again starts it over
    FuriString* text; // Detail page text, built here and copied into the view

    ScoutRules rules; // the running or last scan
    // Test tag's last tag: see scout_tester_start() for who may read it. Results and Detail take
    // its reader; Again takes the Readers scene state
    ScoutTagTest tag;
    uint32_t scan_start_tick;
    uint32_t last_command_tick;
    uint32_t first_poll_tick; // the first select, or now until it comes
    bool scan_done; // the reader is done: emulation stopped, the screen waits for OK
    uint8_t phase;
} FilterScoutApp;

/** Menu and scan view callback: forward the event to the current scene. */
void filter_scout_view_callback(void* context, uint32_t event);

/** Start emulating the dump at path, or the last one scanned for NULL, and reset the rules for
 *  it, or say why not in a dialog. @return whether the scan scene can follow. */
bool filter_scout_scan_start(FilterScoutApp* app, const char* path);

/** Whether the last scan ran a dump the user picked, not Scan reader's built-in one. */
bool filter_scout_scan_own_dump(const FilterScoutApp* app);

/** A menu of filters (SCOUT_FILTER_BIT flags), then one row for extra_page: the Detail page of
 *  a row. @return false past the last row. */
bool filter_scout_row_page(uint32_t filters, uint32_t row, uint32_t extra_page, uint32_t* page);

/** Whether row is the one after extra_page's: Scan again or Test again, on the results. */
bool filter_scout_row_is_again(uint32_t filters, uint32_t row);

/** An OK-only dialog: why something can't start. */
void filter_scout_error_dialog(FilterScoutApp* app, const char* header, const char* text);
