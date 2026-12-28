/* UI flow tests: drives the app through the fake view dispatcher and checks
 * every screen renders inside the 128x64 frame. Also implements the
 * screenshot capture mode (--screens <dir>). */
#include "test_common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* ---- rendering helpers -------------------------------------------------- */

static const char* g_shot_dir = NULL;

static void save_pbm(const char* dir, const char* name) {
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.pbm", dir, name);
    FILE* f = fopen(path, "wb");
    if(!f) {
        printf("    cannot write %s\n", path);
        return;
    }
    fputs("P4\n128 64\n", f);
    for(int y = 0; y < 64; y++) {
        uint8_t row[16];
        memset(row, 0, sizeof(row));
        for(int x = 0; x < 128; x++) {
            if(fake_pixel(x, y)) row[x / 8] |= (uint8_t)(0x80U >> (x % 8));
        }
        fwrite(row, 1, sizeof(row), f);
    }
    fclose(f);
}

/* Renders the current screen, checks it is non-blank and never draws outside
 * the 128x64 frame, and optionally saves it as a PBM screenshot. */
static int capture(FmpApp* app, const char* name) {
    fake_render(app);
    int on = fake_count_on();
    int oob = fake_oob_count();
    g_checks++;
    if(on < 40) {
        g_fails++;
        printf("    FAIL [%s] screen looks blank (%d pixels on)\n", g_current_test, on);
    }
    g_checks++;
    if(oob != 0) {
        g_fails++;
        printf(
            "    FAIL [%s] %d pixel(s) drawn outside 128x64 on %s\n",
            g_current_test,
            oob,
            name ? name : "?");
    }
    /* Layout margins on every captured frame. No screen has a footer bar:
     * lists and menus use six rows (the last one on y = 55..61, its highlight
     * bar ending on row 62), row 63 stays empty everywhere, and the old
     * "row 54 blank above the footer" rule is gone. */
    bool bottom_clear = true;
    for(int x = 0; x < 128; x++) {
        if(fake_pixel(x, 63)) bottom_clear = false;
    }
    /* Unified inset rule, enforced on every captured frame: outside a
     * full-width bar (title bar, highlighted row, conflict option, confirm
     * button), columns 0..1 and 126..127 must be blank. The only other thing
     * allowed at the right edge is the 2-pixel scrollbar (columns 126..127,
     * rows 10..62). A full-width bar is recognised structurally: its columns
     * 0 and 1 are solid for 9 or more consecutive rows (a 9-px highlight bar,
     * the 9-row title bar, a confirm button box, a conflict option bar). No
     * glyph, and no pair of stacked text lines, can put ink in both columns 0
     * and 1 for 9 rows in a row, so misplaced text is caught. */
    bool edge_on[64], bar_row[64], left_edge_clear = true, right_edge_clear = true;
    int bad_left = -1, bad_right = -1;
    for(int y = 0; y < 64; y++) {
        edge_on[y] = fake_pixel(0, y) && fake_pixel(1, y);
        bar_row[y] = false;
    }
    for(int y = 0; y < 64;) {
        if(!edge_on[y]) {
            y++;
            continue;
        }
        int e = y;
        while(e < 64 && edge_on[e])
            e++;
        if(e - y >= 9)
            for(int k = y; k < e; k++)
                bar_row[k] = true;
        y = e;
    }
    /* The scrollbar is a 2-px column at 126..127, rows 10..62 (six rows of
     * 9 px minus one). Its track caps are always drawn at both ends of the
     * track whenever it is shown, so its presence is detected from that pair
     * first; only then are pixels in columns 126..127 inside the track
     * accepted. Without a scrollbar, a glyph that reaches column 126 on any
     * row is still reported. */
    bool right_pair[64], scroll_row[64];
    for(int y = 0; y < 64; y++) {
        right_pair[y] = fake_pixel(126, y) && fake_pixel(127, y);
        scroll_row[y] = false;
    }
    const int scroll_end = 62;
    bool scroll_active = right_pair[10] && right_pair[scroll_end];
    if(scroll_active)
        for(int y = 10; y <= scroll_end; y++)
            scroll_row[y] = right_pair[y];
    for(int y = 0; y < 64; y++) {
        if((fake_pixel(0, y) || fake_pixel(1, y)) && !bar_row[y]) {
            if(bad_left < 0) bad_left = y;
            left_edge_clear = false;
        }
        if((fake_pixel(126, y) || fake_pixel(127, y)) && !bar_row[y] && !scroll_row[y]) {
            if(bad_right < 0) bad_right = y;
            right_edge_clear = false;
        }
    }
    g_checks++;
    if(!left_edge_clear) {
        g_fails++;
        printf(
            "    FAIL [%s] pixels touch the left edge (row %d) on %s (screen %d)\n",
            g_current_test,
            bad_left,
            name ? name : "?",
            (int)app->screen);
    }
    g_checks++;
    if(!right_edge_clear) {
        g_fails++;
        printf(
            "    FAIL [%s] pixels touch the right edge (row %d) on %s (screen %d)\n",
            g_current_test,
            bad_right,
            name ? name : "?",
            (int)app->screen);
    }
    g_checks++;
    if(!bottom_clear) {
        g_fails++;
        printf(
            "    FAIL [%s] content touches the bottom edge on %s (screen %d)\n",
            g_current_test,
            name ? name : "?",
            (int)app->screen);
    }
    if(g_shot_dir && name) save_pbm(g_shot_dir, name);
    return on;
}

/* ---- fixture ------------------------------------------------------------ */

static void put_pattern(const char* path, size_t size, unsigned seed) {
    t_putn(path, size, seed);
}

static void ui_fixture(void) {
    t_wipe_all();
    t_dir("/ext/apps");
    t_dir("/ext/nfc");
    t_dir("/ext/infrared");
    t_dir("/ext/subghz");
    t_dir("/ext/pics");
    t_dir("/ext/docs");
    t_dir("/ext/empty");
    t_putn("/ext/apps/tool.fap", 300, 1);
    t_put("/ext/apps/readme.txt", "App folder readme\n");
    t_put("/ext/nfc/Home.nfc", "Filetype: Flipper NFC device\nVersion: 4\n");
    t_put("/ext/nfc/Office.nfc", "Filetype: Flipper NFC device\nVersion: 4\nOffice\n");
    t_put("/ext/infrared/TV.ir", "Filetype: IR signals file\nVersion: 1\n");
    t_put("/ext/subghz/Gate.sub", "Filetype: Sub-GHz\n");
    t_put("/ext/pics/logo.bmp", "BM-placeholder-image-data");
    put_pattern("/ext/data.bin", 64, 7);
    t_put(
        "/ext/docs/notes.txt",
        "Project notes\n"
        "\n"
        "Remember to test\n"
        "the new application.\n"
        "Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor.\n"
        "needle in the haystack\n"
        "alpha\n"
        "beta\n"
        "gamma\n"
        "delta\n"
        "epsilon\n"
        "zeta\n"
        "eta\n"
        "theta\n"
        "iota\n"
        "kappa\n"
        "last line here\n");
    t_put("/ext/docs/config.cfg", "Brightness=70\nDebug=1\n");
    t_dir("/ext/docs/archive");
    t_put("/ext/top.txt", "Top level text\n");
}

static bool content_is(const char* path, const char* expected) {
    char* s = t_read_all(path, NULL);
    bool ok = s && strcmp(s, expected) == 0;
    free(s);
    return ok;
}

static bool screen_shows(FmpApp* app, FmpScreen s) {
    return app->screen == s;
}

/* Opens the browser page menu from wherever the cursor is: long OK on an item
 * shows the item menu first (Page Menu is the last entry), while an empty
 * folder skips straight to the page menu. */
static bool open_page_menu(FmpApp* app) {
    fake_long_ok(app);
    if(app->screen != FmpScreenActionMenu) return false;
    if(app->action_kind == FmpMenuBrowsePage) return true;
    if(!t_pick(app, FmpActPageMenu)) return false;
    return app->screen == FmpScreenActionMenu && app->action_kind == FmpMenuBrowsePage;
}

/* ---- tests: menu and navigation ----------------------------------------- */

static void test_menu_nav(void) {
    T_BEGIN("ui.menu_nav");
    ui_fixture();
    FmpApp* app = t_app_new();
    EXPECT_SCREEN(app, FmpScreenMenu);
    CHECK_INT(app->menu_index, 0);
    RENDER_OK(app);
    capture(app, "01_main_menu");

    /* Down moves through all 12 entries and wraps back to the first. */
    for(int i = 1; i <= 12; i++) {
        t_down(app);
        CHECK_INT(app->menu_index, i % 12);
    }
    /* Up from the first wraps to the last. */
    t_up(app);
    CHECK_INT(app->menu_index, 11);
    CHECK_INT(app->menu_top, 6); /* 12 - FMP_ROWS */
    RENDER_OK(app);
    t_down(app);
    CHECK_INT(app->menu_index, 0);
    CHECK_INT(app->menu_top, 0);

    /* Back on the main menu is not consumed so the dispatcher can close the app. */
    InputEvent back = {.key = InputKeyBack, .type = InputTypeShort};
    CHECK(!fmp_ui_input(app, &back));
    EXPECT_SCREEN(app, FmpScreenMenu);
    /* Press/release events are ignored. */
    InputEvent press = {.key = InputKeyDown, .type = InputTypePress};
    CHECK(!fmp_ui_input(app, &press));
    CHECK_INT(app->menu_index, 0);
    /* Repeat events scroll without wrapping. */
    InputEvent rep = {.key = InputKeyDown, .type = InputTypeRepeat};
    fmp_ui_input(app, &rep);
    CHECK_INT(app->menu_index, 1);
    t_up(app);
    t_app_free(app);
}

static void test_menu_targets(void) {
    T_BEGIN("ui.menu_targets");
    ui_fixture();
    FmpApp* app = t_app_new();

    t_menu(app, 0);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_STR(app->browse.path, "/ext");
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 1);
    EXPECT_SCREEN(app, FmpScreenQuick);
    CHECK(app->quick_count >= 4);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 2);
    EXPECT_SCREEN(app, FmpScreenSearch);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 3);
    EXPECT_SCREEN(app, FmpScreenStorage);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 4);
    EXPECT_SCREEN(app, FmpScreenDupStats);
    CHECK_INT(app->dup.phase, 0);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 6);
    EXPECT_SCREEN(app, FmpScreenFavorites);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 7);
    EXPECT_SCREEN(app, FmpScreenRecent);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 8);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuClipboard);
    CHECK_INT(app->action_count, 0); /* empty clipboard shows an empty menu */
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 9);
    EXPECT_SCREEN(app, FmpScreenHistory);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 10);
    EXPECT_SCREEN(app, FmpScreenSettings);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    t_menu(app, 11);
    EXPECT_SCREEN(app, FmpScreenAbout);
    RENDER_OK(app);
    t_right(app);
    CHECK_INT(app->about_page, 1);
    RENDER_OK(app);
    t_right(app);
    t_right(app);
    CHECK_INT(app->about_page, 3);
    t_right(app); /* stays on the last page */
    CHECK_INT(app->about_page, 3);
    t_left(app);
    CHECK_INT(app->about_page, 2);
    t_left(app);
    t_left(app);
    CHECK_INT(app->about_page, 0);
    t_left(app); /* stays on the first page */
    CHECK_INT(app->about_page, 0);
    t_down(app);
    CHECK_INT(app->about_page, 1);
    t_up(app);
    CHECK_INT(app->about_page, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_app_free(app);
}

/* ---- tests: browse ------------------------------------------------------ */

static void test_browse_nav(void) {
    T_BEGIN("ui.browse_nav");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 0);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->browse.depth, 0);
    RENDER_OK(app);
    int root_items = app->browse.cache.count;
    CHECK_INT(root_items, 9); /* apps docs empty infrared nfc pics subghz data.bin top.txt */

    /* Open the first folder with Right; cursor and top are preserved on return. */
    CHECK(t_select_name(app, "docs"));
    uint16_t before_cursor = app->browse.cursor;
    uint16_t before_top = app->browse.top;
    t_right(app);
    CHECK_STR(app->browse.path, "/ext/docs");
    CHECK_INT(app->browse.depth, 1);
    CHECK_INT(app->browse.cursor, 0);
    RENDER_OK(app);
    CHECK_INT(app->browse.cache.count, 3); /* archive config.cfg notes.txt */

    /* Enter an empty folder: shows the empty-state page. */
    CHECK(t_select_name(app, "archive"));
    fake_ok(app);
    CHECK_STR(app->browse.path, "/ext/docs/archive");
    CHECK_INT(app->browse.cache.count, 0);
    RENDER_OK(app);
    /* OK in an empty folder opens the page menu. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowsePage);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Back returns to the parent folder and restores the cursor. */
    CHECK_INT(app->browse.saved_cursor[1], 0); /* archive at index 0 */
    fake_back(app);
    CHECK_STR(app->browse.path, "/ext/docs");
    CHECK_INT(app->browse.cursor, 0);
    fake_back(app);
    CHECK_STR(app->browse.path, "/ext");
    CHECK_INT(app->browse.cursor, before_cursor);
    CHECK_INT(app->browse.top, before_top);
    CHECK_INT(app->browse.depth, 0);

    /* Left from the SD card root leaves to the menu. */
    t_left(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* Scrolling inside a folder with many entries. */
    t_dir("/ext/many");
    for(int i = 0; i < 11; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/many/item%02d.txt", i);
        t_put(p, "x");
    }
    t_open_dir(app, "/ext/many");
    CHECK_INT(app->browse.cache.count, 11);
    CHECK_INT(app->browse.cursor, 0);
    for(int i = 0; i < 7; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 7);
    CHECK_INT(app->browse.top, 2); /* 7 - 6 + 1 */
    RENDER_OK(app);
    for(int i = 0; i < 7; i++)
        t_up(app);
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    /* Wrap around at both ends. */
    t_up(app);
    CHECK_INT(app->browse.cursor, 10);
    CHECK_INT(app->browse.top, 5); /* 11 entries: last window 5..10 */
    t_down(app);
    CHECK_INT(app->browse.cursor, 0);
    RENDER_OK(app);
    t_app_free(app);
}

static void test_browse_selection(void) {
    T_BEGIN("ui.browse_selection");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 0);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Enter selection mode from the selected item's menu. */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowseItem);
    RENDER_OK(app);
    capture(app, "05_item_actions");
    CHECK(t_pick(app, FmpActSelectMode));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->select_active, 1);
    CHECK_INT(app->select_source, FmpScreenBrowse);

    /* OK toggles checkboxes; files and folders both. */
    CHECK(t_select_name(app, "apps"));
    fake_ok(app);
    CHECK(t_select_name(app, "docs"));
    fake_ok(app);
    CHECK(t_select_name(app, "top.txt"));
    fake_ok(app);
    CHECK_INT(app->selected.count, 3);
    CHECK(fmp_op_is_selected(app, "/ext/top.txt"));
    RENDER_OK(app);
    capture(app, "03_browse_select");
    /* Toggling again removes the check. */
    fake_ok(app);
    CHECK_INT(app->selected.count, 2);
    /* Right on a folder toggles instead of opening it. */
    CHECK(t_select_name(app, "nfc"));
    t_right(app);
    CHECK_INT(app->selected.count, 3);
    CHECK_STR(app->browse.path, "/ext");

    /* Long OK opens the batch action menu. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBatch);
    CHECK_STR(app->action_title, "3 Selected");
    RENDER_OK(app);
    capture(app, "04_batch_actions");
    CHECK(t_pick(app, FmpActSelectAll));
    CHECK_INT(app->selected.count, 8); /* 9 entries, but /ext/apps is protected */
    CHECK(!fmp_op_is_selected(app, "/ext/apps"));
    CHECK_STR(app->action_title, "8 Selected");
    CHECK(t_pick(app, FmpActDeselectAll));
    CHECK_INT(app->selected.count, 0);
    CHECK(t_pick(app, FmpActInvert));
    CHECK_INT(app->selected.count, 8);
    CHECK(t_pick(app, FmpActDeselectAll));

    /* Select by type submenu. */
    CHECK(t_pick(app, FmpActSelectExt));
    CHECK_INT(app->action_kind, FmpMenuSelectExt);
    CHECK_INT(app->action_count, 8);
    RENDER_OK(app);
    CHECK(t_pick(app, FmpActSelectExtText));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->selected.count, 1); /* top.txt at this level */
    CHECK(fmp_op_is_selected(app, "/ext/top.txt"));
    CHECK_INT(app->selected.count, 1);

    /* Custom extension input inside /ext/docs. */
    fmp_op_selection_clear(app);
    app->select_active = 0;
    t_open_dir(app, "/ext/docs");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectMode));
    CHECK(t_select_name(app, "notes.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectExt));
    CHECK(t_pick(app, FmpActSelectExtCustom));
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputSelectExt);
    CHECK(fake_text_submit(app, "cfg,txt"));
    CHECK(!fake_text_visible(app));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(fmp_op_is_selected(app, "/ext/docs/config.cfg"));
    CHECK(fmp_op_is_selected(app, "/ext/docs/notes.txt"));
    CHECK_INT(app->selected.count, 2);
    fmp_op_selection_clear(app);
    app->select_active = 0;
    t_open_dir(app, "/ext");

    /* Leaving selection mode clears marks (batch menu via Long OK). */
    CHECK(t_select_name(app, "docs"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectMode));
    CHECK_INT(app->select_active, 1);
    CHECK(t_select_name(app, "docs"));
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBatch);
    CHECK(t_pick(app, FmpActSelectExit));
    CHECK_INT(app->select_active, 0);
    CHECK_INT(app->selected.count, 0);

    /* Back also leaves selection mode without leaving the folder. */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectMode));
    fake_back(app);
    CHECK_INT(app->select_active, 0);
    CHECK_STR(app->browse.path, "/ext");

    /* Protected entries can be marked (to copy or favourite them), but bulk cut
     * and delete never touch them. */
    fmp_op_selection_clear(app);
    app->select_active = 1;
    CHECK_INT(fmp_op_toggle_selection(app, "/ext/apps"), 1);
    {
        FmpPathList prot;
        fmp_list_copy(&prot, &app->selected, 4);
        CHECK(!fmp_clip_set(app, &prot, FmpClipCut));
        CHECK(fmp_clip_set(app, &prot, FmpClipCopy));
        fmp_clip_clear(app);
        fmp_list_free(&prot);
    }
    fmp_op_selection_clear(app);
    app->select_active = 0;
    /* Left in selection mode clears the marks instead of navigating. */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectMode));
    fake_ok(app);
    CHECK_INT(app->selected.count, 1);
    t_left(app);
    CHECK_INT(app->selected.count, 0);
    CHECK_STR(app->browse.path, "/ext");
    t_app_free(app);

    (void)screen_shows;
}

static void test_browse_menus(void) {
    T_BEGIN("ui.browse_menus");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 0);

    /* Item menu lists the expected actions for a writable file (no Send to
     * Phone any more: 9 entries). */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowseItem);
    CHECK_STR(app->action_title, "top.txt");
    CHECK_INT(app->action_path_is_dir, 0);
    CHECK_INT(t_action_count(app), 9);
    CHECK_INT(t_action_at(app, 0), FmpActOpen);
    CHECK_INT(t_action_at(app, 1), FmpActCopy);
    CHECK_INT(t_action_at(app, 2), FmpActCut);
    CHECK_INT(t_action_at(app, 3), FmpActRename);
    CHECK_INT(t_action_at(app, 4), FmpActDelete);
    CHECK_INT(t_action_at(app, 5), FmpActAddFav);
    CHECK_INT(t_action_at(app, 6), FmpActSelectMode);
    CHECK_INT(t_action_at(app, 7), FmpActInfo);
    CHECK_INT(t_action_at(app, 8), FmpActPageMenu);

    /* "More..." switches to the page menu, which now offers Receive from
     * Phone right after New File (11 entries without a clipboard). */
    CHECK(t_pick(app, FmpActPageMenu));
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowsePage);
    CHECK_STR(app->action_title, "SD Card");
    CHECK_INT(t_action_count(app), 11);
    CHECK_INT(t_action_at(app, 0), FmpActNewFolder);
    CHECK_INT(t_action_at(app, 1), FmpActNewFile);
    CHECK_INT(t_action_at(app, 2), FmpActReceivePhone);
    CHECK_INT(t_action_at(app, 3), FmpActSelectMode);
    CHECK_INT(t_action_at(app, 4), FmpActSortByName);
    CHECK_INT(t_action_at(app, 5), FmpActSortBySize);
    CHECK_INT(t_action_at(app, 6), FmpActSortByType);
    CHECK_INT(t_action_at(app, 7), FmpActSortByModified);
    CHECK_INT(t_action_at(app, 8), FmpActSortToggleOrder);
    CHECK_INT(t_action_at(app, 9), FmpActFilterMenu);
    CHECK_INT(t_action_at(app, 10), FmpActRefresh);
    capture(app, "07_page_menu");

    /* Filter submenu. */
    CHECK(t_pick(app, FmpActFilterMenu));
    CHECK_INT(app->action_kind, FmpMenuBrowseFilter);
    CHECK_INT(t_action_count(app), 5);
    RENDER_OK(app);
    CHECK(t_pick(app, FmpActFilterText));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_STR(app->browse.filter_ext, "txt,md,csv,log");
    CHECK_STR(app->browse.filter_label, "Text");
    CHECK_INT(app->browse.cache.count, 8); /* 7 folders + top.txt; data.bin is filtered out */
    CHECK(t_select_name(app, "top.txt"));
    RENDER_OK(app);
    /* Clear the filter from the page menu. */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActFilterMenu));
    CHECK_INT(t_action_count(app), 6);
    CHECK_INT(t_action_at(app, 0), FmpActFilterClear);
    CHECK(t_pick(app, FmpActFilterClear));
    CHECK_STR(app->browse.filter_ext, "");
    CHECK_INT(app->browse.cache.count, 9);

    /* Sorting. */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActSortBySize));
    CHECK_INT(app->settings.sort_key, FmpSortSize);
    CHECK_INT(app->settings.sort_desc, 0);
    CHECK_INT(app->browse.cache.items[0].flags & FSF_DIRECTORY, 1); /* folders stay on top */
    CHECK_STR(
        fmp_dir_item_name(&app->browse.cache, 7), "top.txt"); /* then files, smallest first */
    CHECK_STR(fmp_dir_item_name(&app->browse.cache, 8), "data.bin");
    CHECK(t_select_name(app, "data.bin"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActSortToggleOrder));
    CHECK_INT(app->settings.sort_desc, 1);
    CHECK_STR(fmp_dir_item_name(&app->browse.cache, 7), "data.bin");
    /* Restore the default order for later tests. */
    CHECK(t_select_name(app, "data.bin"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActSortByName));
    CHECK(t_select_name(app, "data.bin"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActSortToggleOrder));
    CHECK_INT(app->settings.sort_key, FmpSortName);
    CHECK_INT(app->settings.sort_desc, 0);

    /* Folder item menu has Add Shortcut and the item menu opens by OK on a folder. */
    CHECK(t_select_name(app, "docs"));
    fake_ok(app);
    CHECK_STR(app->browse.path, "/ext/docs");
    fake_back(app);
    CHECK_STR(app->browse.path, "/ext");
    fake_long_ok(app);
    CHECK_INT(app->action_path_is_dir, 1);
    CHECK(t_pick(app, FmpActPageMenu));
    /* Refresh keeps us in the folder. */
    CHECK(t_pick(app, FmpActRefresh));
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Hidden entries are filtered according to the setting. */
    t_put("/ext/.secret.txt", "hidden");
    t_dir("/ext/.hiddendir");
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActRefresh));
    CHECK_INT(app->browse.cache.count, 9);
    app->settings.hidden = 1;
    fmp_browse_reload(app);
    CHECK_INT(app->browse.cache.count, 12); /* 9 + 2 hidden + .file_manager_pro */
    CHECK(t_select_name(app, ".hiddendir"));
    RENDER_OK(app);
    app->settings.hidden = 0;
    fmp_browse_reload(app);

    /* A menu Back returns to the folder. */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_STR(app->browse.path, "/ext");
    t_app_free(app);
}

/* ---- tests: clipboard and copy/paste through the UI --------------------- */

static void test_copy_paste_flow(void) {
    T_BEGIN("ui.copy_paste_flow");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 0);

    /* Copy a file from the item menu. */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCopy));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Copied");
    CHECK_STR(app->message.lines[0], "1 item(s)");
    RENDER_OK(app);
    capture(app, "58_message");
    CHECK_INT(app->clip.count, 1);
    CHECK_INT(app->clip_mode, FmpClipCopy);
    CHECK_STR(app->clip.items[0], "/ext/top.txt");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Main menu entry 8 now lists the clipboard contents. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_menu(app, 8);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuClipboard);
    CHECK_STR(app->action_title, "1 copied");
    CHECK_INT(app->action_count, 3);
    CHECK_INT(t_action_at(app, 0), FmpActPaste);
    CHECK_INT(t_action_at(app, 1), FmpActPasteRoot);
    CHECK_INT(t_action_at(app, 2), FmpActClipClear);
    RENDER_OK(app);
    capture(app, "59_clipboard_menu");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* Open the destination folder and paste via the page menu. */
    t_open_dir(app, "/ext/empty");
    CHECK_INT(app->browse.cache.count, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowsePage);
    /* Paste is offered because the clipboard has content. */
    CHECK(t_action_at(app, 2) == FmpActPaste);
    CHECK(t_action_at(app, 3) == FmpActReceivePhone);
    CHECK_INT(t_action_count(app), 13); /* 11 + Paste + Clipboard Clear */
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    RENDER_OK(app);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK_STR(app->message.lines[0], "1 of 1 files done");
    CHECK(content_is("/ext/empty/top.txt", "Top level text\n"));
    CHECK(content_is("/ext/top.txt", "Top level text\n")); /* source is kept on copy */
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->clip.count, 1); /* copy clipboard survives */
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->browse.cache.count, 1);

    /* Pasting again creates a non-destructive copy with a new name after the
     * conflict prompt shows up. */
    fake_ok(app); /* item selected -> opens text viewer, so use long OK page menu instead */
    if(app->screen == FmpScreenText) fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    RENDER_OK(app);
    capture(app, "56_conflict");
    /* Default is Keep Both. */
    CHECK_INT(app->conflict_index, 0);
    CHECK_STR(app->job.pending_dst, "/ext/empty/top.txt");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK(content_is("/ext/empty/top.txt", "Top level text\n"));
    CHECK(content_is("/ext/empty/top (1).txt", "Top level text\n"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->browse.cache.count, 2);

    /* Cut + paste moves a file and clears the clipboard. */
    t_open_dir(app, "/ext/docs");
    CHECK(t_select_name(app, "config.cfg"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCut));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cut to Clipboard");
    CHECK_INT(app->clip_mode, FmpClipCut);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    t_open_dir(app, "/ext/empty");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK(content_is("/ext/empty/config.cfg", "Brightness=70\nDebug=1\n"));
    CHECK(!t_exists("/ext/docs/config.cfg"));
    CHECK_INT(app->clip.count, 0);
    CHECK_INT(app->clip_mode, FmpClipNone);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->browse.cache.count, 3);

    /* Empty clipboard: Paste shows a message instead of starting a job. */
    fmp_start_paste(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Clipboard Empty");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Cut followed by cancel keeps the source and clears the cut clipboard. */
    CHECK(t_select_name(app, "top.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCut));
    fake_ok(app);
    t_open_dir(app, "/ext/docs");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    fake_back(app); /* cancel before the first tick */
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cancelled");
    CHECK(t_exists("/ext/empty/top.txt"));
    CHECK(!t_exists("/ext/docs/top.txt"));
    CHECK_INT(app->clip.count, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    /* Cut of protected items is refused. */
    {
        FmpPathList prot;
        fmp_list_init(&prot, 2);
        fmp_list_push(&prot, "/ext/apps");
        fmp_list_push(&prot, "/ext/nfc");
        CHECK(!fmp_clip_set(app, &prot, FmpClipCut));
        CHECK_INT(app->clip.count, 0);
        CHECK(fmp_clip_set(app, &prot, FmpClipCopy)); /* copying protected items is harmless */
        CHECK_INT(app->clip.count, 2);
        fmp_clip_clear(app);
        fmp_list_free(&prot);
    }
    t_app_free(app);
}

/* ---- tests: conflict screen --------------------------------------------- */

static void test_conflict_ui(void) {
    T_BEGIN("ui.conflict_ui");
    ui_fixture();
    /* Three files that will all conflict in /ext/dst. */
    t_dir("/ext/src");
    t_dir("/ext/dst/src"); /* the folder itself exists at the destination */
    t_put("/ext/dst/f1.txt", "OLD-RESIDENT"); /* a loose file already in the destination folder */
    for(int i = 0; i < 3; i++) {
        char s[64], d[64];
        snprintf(s, sizeof(s), "/ext/src/f%d.txt", i);
        snprintf(d, sizeof(d), "/ext/dst/src/f%d.txt", i);
        t_put(s, "NEW");
        t_put(d, "OLD");
    }
    FmpApp* app = t_app_new();
    fmp_ui_screen_enter(app, FmpScreenMenu);

    /* Start a copy of the whole folder through the item menu. */
    t_open_dir(app, "/ext");
    CHECK(t_select_name(app, "src"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCopy));
    CHECK_STR(app->message.title, "Copied");
    fake_ok(app);
    t_open_dir(app, "/ext/dst");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/src");

    /* Up/Down wrap through 5 rows (4 choices + apply-all toggle). */
    for(int i = 1; i <= 5; i++) {
        t_down(app);
        CHECK_INT(app->conflict_index, i % 5);
    }
    t_up(app);
    CHECK_INT(app->conflict_index, 4);
    t_up(app);
    CHECK_INT(app->conflict_index, 3);

    /* Left/Right toggle "apply to all"; choosing row 4 also toggles it. */
    CHECK_INT(app->conflict_apply_all, 0);
    t_right(app);
    CHECK_INT(app->conflict_apply_all, 1);
    RENDER_OK(app);
    t_left(app);
    CHECK_INT(app->conflict_apply_all, 0);
    app->conflict_index = 4;
    fake_ok(app);
    CHECK_INT(app->conflict_apply_all, 1);
    fake_ok(app);
    CHECK_INT(app->conflict_apply_all, 0);
    CHECK(app->screen == FmpScreenConflict);
    RENDER_OK(app);

    /* Replace asks for confirmation first; Back returns to the prompt. */
    app->conflict_index = 2;
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmConflictReplace);
    CHECK_STR(app->confirm.title, "Replace Existing?");
    CHECK_STR(app->confirm.lines[0], "src");
    RENDER_OK(app);
    capture(app, "57_confirm_replace");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK_INT(app->conflict_index, 2);

    /* The confirmation defaults to Cancel; toggle to Replace and confirm. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.selected, 1);
    t_right(app);
    CHECK_INT(app->confirm.selected, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict); /* inner file f0.txt conflicts next */
    CHECK_STR(app->job.pending_dst, "/ext/dst/src/f0.txt");
    CHECK_INT(app->job.pending, 1);
    /* Choose Skip for the inner files. */
    app->conflict_index = 1;
    fake_ok(app);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/src/f1.txt");
    app->conflict_index = 1;
    fake_ok(app);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/src/f2.txt");
    app->conflict_index = 1;
    fake_ok(app);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK_STR(app->message.lines[1], "3 skipped, completed");
    /* Destination files were not overwritten; sources stay. */
    CHECK(content_is("/ext/dst/src/f0.txt", "OLD"));
    CHECK(content_is("/ext/dst/src/f1.txt", "OLD"));
    CHECK(content_is("/ext/dst/src/f2.txt", "OLD"));
    CHECK(content_is("/ext/src/f0.txt", "NEW"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Apply-to-all with Replace: only the first folder conflict is asked, the
     * rest is replaced (including same-named inner files) without prompting. */
    t_open_dir(app, "/ext/dst");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    t_right(app);
    CHECK_INT(app->conflict_apply_all, 1);
    app->conflict_index = 2;
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK(strncmp(app->confirm.lines[1], "Folders are merged.", 18) == 0);
    t_right(app); /* move from Cancel to Replace */
    CHECK_INT(app->confirm.selected, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK_STR(app->message.lines[0], "3 of 3 files done");
    CHECK(content_is("/ext/dst/src/f0.txt", "NEW"));
    CHECK(content_is("/ext/dst/src/f1.txt", "NEW"));
    CHECK(content_is("/ext/dst/src/f2.txt", "NEW"));
    CHECK(!t_exists("/ext/dst/f0.txt"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    CHECK(!t_has_leftovers("/ext/dst/src", ".fmp-"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Copying a file into its own folder is a conflict with itself: Replace is
     * not allowed. Choosing it only explains; the original file is untouched. */
    t_open_dir(app, "/ext/src");
    CHECK(t_select_name(app, "f0.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCopy));
    fake_ok(app);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK_STR(app->job.pending_dst, "/ext/src/f0.txt");
    CHECK_INT(app->job.pending_replace_ok, 0);
    RENDER_OK(app); /* row reads "Replace Not Allowed" */
    app->conflict_index = 2;
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cannot Replace");
    CHECK(app->job.state == FmpJobConflict);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK(content_is("/ext/src/f0.txt", "NEW"));
    /* Replace is refused even with "Apply to All" toggled; Skip finishes cleanly. */
    t_right(app);
    CHECK_INT(app->conflict_apply_all, 1);
    app->conflict_index = 2;
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cannot Replace");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    app->conflict_index = 1; /* Skip */
    fake_ok(app);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK_STR(app->message.lines[1], "1 skipped, completed");
    CHECK(content_is("/ext/src/f0.txt", "NEW"));
    CHECK(!t_exists("/ext/src/f0 (1).txt"));
    CHECK(!t_has_leftovers("/ext/src", ".fmp-"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Replace confirmation left with its default Cancel button keeps the old file. */
    t_open_dir(app, "/ext/src");
    CHECK(t_select_name(app, "f1.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCopy));
    fake_ok(app);
    t_open_dir(app, "/ext/dst");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/f1.txt");
    CHECK_INT(app->job.pending_replace_ok, 1);
    app->conflict_index = 2;
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.selected, 1); /* destructive action: Cancel preselected */
    RENDER_OK(app);
    fake_ok(app); /* Cancel */
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK(content_is("/ext/dst/f1.txt", "OLD-RESIDENT"));
    CHECK(app->job.state == FmpJobConflict);
    /* Back cancels the whole operation straight away. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cancelled");
    CHECK(app->job.state == FmpJobCancelled);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);

    /* Now test Cancel choice (row 3) and Keep Both (row 0) on single files. */
    fake_ok(app);
    t_open_dir(app, "/ext/src");
    CHECK(t_select_name(app, "f0.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCopy));
    fake_ok(app);
    t_open_dir(app, "/ext/dst/src");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/src/f0.txt");
    app->conflict_index = 3; /* Cancel Operation: stops immediately */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cancelled");
    CHECK(app->job.state == FmpJobCancelled);
    CHECK(content_is("/ext/dst/src/f0.txt", "NEW"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Keep Both must be chosen explicitly even though it is the default row. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    t_up(app);
    CHECK_INT(app->conflict_index, 4);
    t_up(app);
    CHECK_INT(app->conflict_index, 3);
    t_up(app);
    CHECK_INT(app->conflict_index, 2);
    t_up(app);
    CHECK_INT(app->conflict_index, 1);
    t_up(app);
    CHECK_INT(app->conflict_index, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK(content_is("/ext/dst/src/f0.txt", "NEW"));
    CHECK(content_is("/ext/dst/src/f0 (1).txt", "NEW"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* A conflict where the item is a file in the folder: title is "File Exists". */
    t_open_dir(app, "/ext/src");
    CHECK(t_select_name(app, "f1.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCopy));
    fake_ok(app);
    t_open_dir(app, "/ext/dst");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActPaste));
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenConflict);
    fake_render(app);
    CHECK_INT(app->job.pending, 1);
    CHECK_STR(app->job.pending_dst, "/ext/dst/f1.txt");
    app->conflict_index = 1; /* Skip */
    fake_ok(app);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.lines[1], "1 skipped, completed");
    CHECK(content_is("/ext/dst/f1.txt", "OLD-RESIDENT")); /* Skip never overwrites */
    fake_ok(app);
    t_app_free(app);
}

/* ---- tests: text input, create, rename ---------------------------------- */

static void test_text_input_flow(void) {
    T_BEGIN("ui.text_input_flow");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 0);

    /* New folder via the page menu (empty sub-folder to reach it with OK). */
    t_open_dir(app, "/ext/empty");
    fake_ok(app);
    CHECK(t_pick(app, FmpActNewFolder));
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputNewFolder);
    /* Empty names are refused by the keyboard (minimum length 1). */
    CHECK(!fake_text_submit(app, ""));
    CHECK(fake_text_visible(app));
    fake_back(app); /* cancel the keyboard */
    CHECK(!fake_text_visible(app));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->input_active, 0);
    CHECK_INT(app->browse.cache.count, 0);
    /* And do it for real. */
    fake_ok(app);
    CHECK(t_pick(app, FmpActNewFolder));
    CHECK(fake_text_submit(app, "fresh"));
    CHECK(!fake_text_visible(app));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Folder Created");
    CHECK_STR(app->message.lines[0], "fresh");
    CHECK(t_is_dir("/ext/empty/fresh"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->browse.cache.count, 1);

    /* New file, then duplicate name -> error message. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActNewFile));
    CHECK(fake_text_submit(app, "note.txt"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "File Created");
    CHECK(t_exists("/ext/empty/note.txt"));
    fake_ok(app);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActNewFolder));
    CHECK(fake_text_submit(app, "note.txt"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cannot Create");
    CHECK(strcmp(app->message.lines[0], "Name already in use") == 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->browse.cache.count, 2);

    /* Invalid names are refused with a message. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActNewFile));
    CHECK(fake_text_submit(app, "bad/name"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cannot Create");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Rename from the item menu. */
    CHECK(t_select_name(app, "note.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActRename));
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputRename);
    CHECK_STR(app->input_buf, "note.txt");
    CHECK(fake_text_submit(app, "renamed.txt"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Renamed");
    CHECK(content_is("/ext/empty/renamed.txt", ""));
    CHECK(!t_exists("/ext/empty/note.txt"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(t_select_name(app, "renamed.txt"));

    /* Rename onto an existing name asks before overwriting. */
    t_put("/ext/empty/existing.txt", "KEEP-ME");
    t_put("/ext/empty/renamed.txt", "RENAMED-DATA");
    fmp_browse_reload(app);
    CHECK(t_select_name(app, "renamed.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActRename));
    CHECK(fake_text_submit(app, "existing.txt"));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmRenameOverwrite);
    CHECK_STR(app->confirm.title, "Overwrite Existing?");
    RENDER_OK(app);
    /* The dialog defaults to Cancel, which keeps both files. */
    CHECK_INT(app->confirm.selected, 1);
    t_left(app);
    CHECK_INT(app->confirm.selected, 0);
    t_left(app);
    CHECK_INT(app->confirm.selected, 1);
    fake_ok(app); /* Cancel */
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(content_is("/ext/empty/existing.txt", "KEEP-ME"));
    CHECK(content_is("/ext/empty/renamed.txt", "RENAMED-DATA"));
    /* Again, this time confirm. */
    CHECK(t_select_name(app, "renamed.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActRename));
    CHECK(fake_text_submit(app, "existing.txt"));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.selected, 1);
    t_right(app); /* move from Cancel to Overwrite */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Renamed");
    CHECK(content_is("/ext/empty/existing.txt", "RENAMED-DATA"));
    CHECK(!t_exists("/ext/empty/renamed.txt"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    /* Renaming to the same name is refused without a dialog. */
    CHECK(t_select_name(app, "existing.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActRename));
    CHECK(fake_text_submit(app, "existing.txt"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Rename Failed");
    fake_ok(app);

    /* Quick shortcut from folder item menu: label input. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_open_dir(app, "/ext/docs");
    CHECK(t_select_name(app, "archive"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActAddQuick));
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputQuickLabel);
    CHECK(fake_text_submit(app, "My Archive"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Shortcut Added");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    {
        bool found = false;
        for(uint8_t i = 0; i < app->quick_count; i++) {
            if(strcmp(app->quick[i].label, "My Archive") == 0 &&
               strcmp(app->quick[i].path, "/ext/docs/archive") == 0)
                found = true;
        }
        CHECK(found);
        CHECK(app->quick_count >= 6 && app->quick_count <= FMP_QUICK_MAX);
    }
    t_app_free(app);
}

/* ---- tests: quick access ------------------------------------------------ */

static void test_quick_flow(void) {
    T_BEGIN("ui.quick_flow");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 1);
    EXPECT_SCREEN(app, FmpScreenQuick);
    int base = app->quick_count;
    CHECK(base >= 4);
    RENDER_OK(app);
    capture(app, "10_quick_access");

    /* Short OK opens the highlighted shortcut. */
    char first_path[FMP_PATH_MAX];
    fmp_strlcpy(first_path, app->quick[0].path, sizeof(first_path));
    uint8_t first_mode = app->quick[0].mode;
    fake_ok(app);
    EXPECT_SCREEN(app, first_mode == 0 ? FmpScreenBrowse : FmpScreenSearch);
    if(first_mode == 0) CHECK_STR(app->browse.path, first_path);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenQuick);

    /* A built-in shortcut offers Open and Add shortcut, but no Remove. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuQuickItem);
    CHECK_INT(t_action_count(app), 2);
    CHECK(t_action_at(app, 0) == FmpActOpen && t_action_at(app, 1) == FmpActQuickAdd);

    /* Add a custom shortcut: folder path first, then the label. */
    CHECK(t_pick(app, FmpActQuickAdd));
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputQuickPath);
    CHECK(fake_text_submit(app, "/ext/docs"));
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputQuickLabel);
    CHECK(fake_text_submit(app, "Docs Shortcut"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Shortcut Added");
    CHECK_INT(app->quick_count, base + 1);
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenQuick);

    /* The custom entry is last; its menu has Remove, which deletes it. */
    app->quick_index = (uint8_t)base;
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(t_action_count(app), 3);
    CHECK_INT(t_action_at(app, 2), FmpActQuickRemove);
    RENDER_OK(app);
    capture(app, "11_quick_item_menu");
    CHECK(t_pick(app, FmpActQuickRemove));
    EXPECT_SCREEN(app, FmpScreenQuick);
    CHECK_INT(app->quick_count, base);
    RENDER_OK(app);

    /* A path that does not exist is refused; cancelling the keyboard is safe. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActQuickAdd));
    CHECK(fake_text_submit(app, "/ext/does-not-exist"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Folder Not Found");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenQuick);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActQuickAdd));
    CHECK(fake_text_visible(app));
    fake_back(app);
    CHECK(!fake_text_visible(app));
    EXPECT_SCREEN(app, FmpScreenQuick);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_app_free(app);
}

/* ---- tests: search ------------------------------------------------------ */

static void test_search_flow(void) {
    T_BEGIN("ui.search_flow");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 2);
    EXPECT_SCREEN(app, FmpScreenSearch);
    CHECK_INT(app->search.form_index, 0);
    RENDER_OK(app);
    capture(app, "12_search_form");

    /* Filter rows cycle with Left/Right. */
    t_down(app);
    CHECK_INT(app->search.form_index, 1);
    uint8_t type0 = app->search.type;
    t_right(app);
    CHECK_INT(app->search.type, (type0 + 1) % 10);
    t_left(app);
    CHECK_INT(app->search.type, type0);
    t_down(app); /* scope */
    t_right(app);
    CHECK_INT(app->search.scope, 1);
    t_right(app);
    CHECK_INT(app->search.scope, 0);
    t_down(app); /* size */
    t_right(app);
    CHECK_INT(app->search.size, 1);
    t_left(app);
    CHECK_INT(app->search.size, 0);
    t_down(app); /* date */
    t_right(app);
    CHECK_INT(app->search.date, 1);
    t_left(app);
    CHECK_INT(app->search.date, 0);
    t_down(app); /* recursive */
    CHECK_INT(app->search.form_index, 5);
    CHECK_INT(app->search.recursive, 1);
    t_right(app);
    CHECK_INT(app->search.recursive, 0);
    t_right(app);
    CHECK_INT(app->search.recursive, 1);

    /* Query entry uses the text input and returns to the form. */
    for(int i = 0; i < 5; i++)
        t_up(app);
    CHECK_INT(app->search.form_index, 0);
    fake_ok(app);
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputSearchQuery);
    CHECK(fake_text_submit(app, "NOTES"));
    CHECK(!fake_text_visible(app));
    EXPECT_SCREEN(app, FmpScreenSearch);
    CHECK_STR(app->search.query, "NOTES"); /* name search is case-insensitive */

    /* Run the search from row 6; the scan is driven by ticks. */
    for(int i = 0; i < 6; i++)
        t_down(app);
    CHECK_INT(app->search.form_index, 6);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenSearch);
    CHECK_INT(app->search.active, 1);
    fmp_ui_tick(app);
    if(app->search.active) {
        RENDER_OK(app);
        capture(app, "13_search_progress");
    }
    CHECK(t_ticks(app) > 0);
    EXPECT_SCREEN(app, FmpScreenResults);
    CHECK_INT(app->search.active, 0);
    CHECK_INT(app->search.done, 1);
    CHECK_INT(app->search.results.count, 1);
    CHECK(fmp_list_contains(&app->search.results, "/ext/docs/notes.txt"));
    RENDER_OK(app);
    capture(app, "14_search_results");

    /* OK on a result opens its own item menu. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuResultsItem);
    CHECK_STR(app->action_path, "/ext/docs/notes.txt");
    CHECK(t_action_count(app) >= 6);
    RENDER_OK(app);
    capture(app, "15_results_item_menu");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenResults);

    /* Long OK opens the results page menu; "Search again" reruns the scan. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuResultsPage);
    CHECK_INT(t_action_at(app, 0), FmpActSelectMode);
    CHECK_INT(t_action_at(app, 1), FmpActSearchEditFilters);
    CHECK_INT(t_action_at(app, 2), FmpActSearchAgain);
    CHECK(t_pick(app, FmpActSearchAgain));
    EXPECT_SCREEN(app, FmpScreenSearch);
    CHECK_INT(app->search.active, 1);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenResults);
    CHECK_INT(app->search.results.count, 1);

    /* Back from results returns to the form, then to the main menu. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenSearch);
    CHECK_INT(app->search.form_index, 6);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* A query without matches gives an empty, still drawable result list. */
    t_menu(app, 2);
    EXPECT_SCREEN(app, FmpScreenSearch);
    app->search.form_index = 0;
    fake_ok(app);
    CHECK(fake_text_submit(app, "zzzz-no-such-text"));
    for(int i = 0; i < 6; i++)
        t_down(app);
    fake_ok(app);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenResults);
    CHECK_INT(app->search.results.count, 0);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenSearch);

    /* Back during an active scan cancels it and shows partial results. */
    app->search.form_index = 0;
    fake_ok(app);
    CHECK(fake_text_submit(app, "e"));
    for(int i = 0; i < 6; i++)
        t_down(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenSearch);
    CHECK_INT(app->search.active, 1);
    fmp_ui_tick(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenResults);
    CHECK_INT(app->search.active, 0);
    CHECK_INT(app->search.cancelled, 1);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenSearch);

    /* Row 7 resets every filter and the query. */
    app->search.form_index = 7;
    fake_ok(app);
    CHECK_INT(app->search.form_index, 0);
    CHECK_STR(app->search.query, "");
    CHECK_INT(app->search.type, 0);
    CHECK_INT(app->search.scope, 0);
    CHECK_INT(app->search.size, 0);
    CHECK_INT(app->search.date, 0);
    CHECK_INT(app->search.recursive, 1);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* Editing filters from the results page menu re-enters the form. */
    t_app_free(app);
}

/* ---- tests: storage analyzer ------------------------------------------- */

static void test_storage_flow(void) {
    T_BEGIN("ui.storage_flow");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 3);
    EXPECT_SCREEN(app, FmpScreenStorage);
    RENDER_OK(app);
    capture(app, "16_storage_start");

    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenStorage);
    CHECK_INT(app->storage_scan.phase, 1);
    fmp_ui_tick(app);
    if(app->storage_scan.phase == 1) {
        RENDER_OK(app);
        capture(app, "17_storage_scanning");
    }
    CHECK(t_ticks(app) > 0);
    CHECK_INT(app->storage_scan.phase, 2);
    CHECK(app->storage_scan.scan_files >= 9);
    CHECK(app->storage_scan.free_space > 0);
    CHECK(app->storage_scan.used > 0);
    CHECK(app->storage_scan.largest_count >= 1);
    CHECK(app->storage_scan.folder_count >= 1);
    CHECK(app->storage_scan.ext_count >= 1);
    CHECK_STR(
        app->storage_scan.largest[0].path, "/ext/apps/tool.fap"); /* 300 bytes, the biggest */
    RENDER_OK(app);
    capture(app, "18_storage_summary");

    /* The summary has 8 rows; Up/Down wrap around. */
    for(int i = 0; i < 8; i++)
        t_down(app);
    CHECK_INT(app->storage_scan.cursor, 0);
    t_up(app);
    CHECK_INT(app->storage_scan.cursor, 7);
    CHECK_INT(app->storage_scan.top, 2); /* 7 - 6 + 1 */
    RENDER_OK(app);
    t_down(app);
    CHECK_INT(app->storage_scan.cursor, 0);

    /* OK opens the details menu; the largest-file list has its own menu. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuStorageDetails);
    CHECK_INT(t_action_count(app), 4);
    CHECK_INT(t_action_at(app, 0), FmpActStorageLargest);
    CHECK_INT(t_action_at(app, 1), FmpActStorageFolders);
    CHECK_INT(t_action_at(app, 2), FmpActStorageExts);
    CHECK_INT(t_action_at(app, 3), FmpActStorageRescan);
    RENDER_OK(app);
    CHECK(t_pick(app, FmpActStorageLargest));
    EXPECT_SCREEN(app, FmpScreenLargest);
    CHECK(app->storage_scan.largest_count >= 9); /* every file is ranked; capacity is 12 */
    RENDER_OK(app);
    capture(app, "19_storage_largest");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuLargestItem);
    CHECK_INT(t_action_count(app), 6);
    CHECK_STR(app->action_path, "/ext/apps/tool.fap");
    RENDER_OK(app);
    capture(app, "20_largest_item_menu");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenLargest);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenStorage);

    /* Folder and extension lists. */
    fake_ok(app);
    CHECK(t_pick(app, FmpActStorageFolders));
    EXPECT_SCREEN(app, FmpScreenStorageFolders);
    CHECK(app->storage_scan.folder_count >= 1);
    RENDER_OK(app);
    capture(app, "21_storage_folders");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenStorage);
    fake_ok(app);
    CHECK(t_pick(app, FmpActStorageExts));
    EXPECT_SCREEN(app, FmpScreenStorageExts);
    CHECK(app->storage_scan.ext_count >= 1);
    RENDER_OK(app);
    capture(app, "22_storage_exts");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenStorage);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* Back during a scan cancels it; the cancelled page still draws. */
    t_menu(app, 3);
    fake_ok(app);
    CHECK_INT(app->storage_scan.phase, 1);
    fake_back(app);
    CHECK_INT(app->storage_scan.phase, 3);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_app_free(app);
}

/* ---- tests: duplicate finder ------------------------------------------- */

#define DUP_PAYLOAD_A "identical payload A 0123456789"
#define DUP_PAYLOAD_B "a second duplicate body 0123456789"

static int dup_group_with_size(FmpApp* app, uint64_t size) {
    for(uint8_t i = 0; i < app->dup.group_count; i++)
        if(app->dup.groups[i].size == size) return (int)i;
    return -1;
}

static void test_dup_flow(void) {
    T_BEGIN("ui.dup_flow");
    ui_fixture();
    /* Two independent duplicate groups, plus same-size non-duplicates. */
    t_put("/ext/docs/dupA.bin", DUP_PAYLOAD_A);
    t_put("/ext/pics/dupB.bin", DUP_PAYLOAD_A);
    t_put("/ext/docs/dupC.txt", DUP_PAYLOAD_B);
    t_put("/ext/empty/dupD.txt", DUP_PAYLOAD_B);
    t_put("/ext/empty/other1.bin", "DIFFERENT PAYLOAD A 0123456789");
    t_put("/ext/empty/other2.bin", "DIFFERENT PAYLOAD A 0123456789X");
    FmpApp* app = t_app_new();
    t_menu(app, 4);
    EXPECT_SCREEN(app, FmpScreenDupStats);
    RENDER_OK(app);
    capture(app, "23_dup_start");

    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenDupStats);
    CHECK(app->dup.phase == 1 || app->dup.phase == 2);
    fmp_ui_tick(app);
    if(app->dup.phase != 3) {
        RENDER_OK(app);
        capture(app, "24_dup_scanning");
    }
    CHECK(t_ticks(app) > 0);
    CHECK_INT(app->dup.phase, 3);
    CHECK_INT(app->dup.group_count, 2);
    /* Group order follows scan order, so look each group up by its size. */
    int gA = dup_group_with_size(app, strlen(DUP_PAYLOAD_A));
    int gB = dup_group_with_size(app, strlen(DUP_PAYLOAD_B));
    CHECK(gA >= 0 && gB >= 0 && gA != gB);
    RENDER_OK(app);
    capture(app, "25_dup_summary");

    /* Long OK on the summary opens its action menu. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuDupStats);
    CHECK_INT(t_action_count(app), 3);
    CHECK_INT(t_action_at(app, 0), FmpActDupTrash);
    CHECK_INT(t_action_at(app, 1), FmpActDupDelete);
    CHECK_INT(t_action_at(app, 2), FmpActDupResetSelection);
    RENDER_OK(app);
    capture(app, "26_dup_group_menu");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenDupStats);

    /* --- group 0: verify, select, recycle the extra copies ---------------- */
    app->dup.current_group = 0;
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenDupGroup);
    FmpDupGroup* g = &app->dup.groups[0];
    CHECK_INT(g->count, 2);
    CHECK_INT(g->verified, 1);
    CHECK_INT(g->selected_mask, 0x2); /* the second copy is marked, the first kept */
    CHECK(fmp_op_dup_selected_count(g) == 1);
    char keep0[FMP_PATH_MAX], drop0[FMP_PATH_MAX];
    fmp_strlcpy(keep0, app->dup.files[g->members[0]].path, sizeof(keep0));
    fmp_strlcpy(drop0, app->dup.files[g->members[1]].path, sizeof(drop0));
    RENDER_OK(app);
    capture(app, "27_dup_group");

    /* Selecting every copy is refused before any confirmation. */
    fake_ok(app); /* toggle the first copy on */
    CHECK_INT(g->selected_mask, 0x3);
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuDupGroup);
    CHECK_INT(t_action_count(app), 5);
    CHECK_INT(t_action_at(app, 0), FmpActOpen);
    CHECK_INT(t_action_at(app, 1), FmpActInfo);
    CHECK_INT(t_action_at(app, 2), FmpActDupTrash);
    CHECK_INT(t_action_at(app, 3), FmpActDupDelete);
    CHECK_INT(t_action_at(app, 4), FmpActDupResetSelection);
    RENDER_OK(app);
    capture(app, "28_dup_item_menu");
    CHECK(t_pick(app, FmpActDupDelete));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Invalid Selection");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenDupGroup);

    /* Reset selection restores the safe default (first copy unselected). */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActDupResetSelection));
    EXPECT_SCREEN(app, FmpScreenDupGroup);
    CHECK_INT(app->dup.groups[0].selected_mask, 0x2);

    /* "Move to Recycle Bin" removes the marked copy without a confirm dialog. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActDupTrash));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Moved to Recycle Bin");
    CHECK_STR(app->message.lines[0], "1 copies recycled");
    CHECK(t_exists(keep0));
    CHECK(!t_exists(drop0));
    CHECK_INT(app->recycle.count, 1);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenDupGroup);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenDupStats);

    /* --- group 1: permanent delete asks first, defaulting to Cancel ------- */
    app->dup.current_group = 1;
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenDupGroup);
    g = &app->dup.groups[1];
    CHECK_INT(g->count, 2);
    CHECK_INT(g->selected_mask, 0x2);
    char keep1[FMP_PATH_MAX], drop1[FMP_PATH_MAX];
    fmp_strlcpy(keep1, app->dup.files[g->members[0]].path, sizeof(keep1));
    fmp_strlcpy(drop1, app->dup.files[g->members[1]].path, sizeof(drop1));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActDupDelete));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmDupDelete);
    CHECK_STR(app->confirm.title, "Delete Permanently?");
    CHECK_INT(app->confirm.selected, 1); /* destructive: Cancel preselected */
    RENDER_OK(app);
    capture(app, "29_dup_delete_confirm");
    /* Cancel keeps everything. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenDupGroup);
    CHECK(t_exists(drop1));
    /* Confirm and delete. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActDupDelete));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    t_right(app);
    CHECK_INT(app->confirm.selected, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Deleted Forever");
    CHECK(t_exists(keep1));
    CHECK(!t_exists(drop1));
    CHECK_INT(app->recycle.count, 1); /* permanent delete did not add to the bin */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenDupGroup);

    /* Open in the group menu jumps straight to the member's viewer. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK(t_pick(app, FmpActOpen));
    CHECK(
        app->screen == FmpScreenHex || app->screen == FmpScreenText ||
        app->screen == FmpScreenMessage);
    if(app->screen == FmpScreenMessage)
        fake_ok(app);
    else
        fake_back(app);
    EXPECT_SCREEN(app, FmpScreenDupGroup);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenDupStats);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_app_free(app);
}

/* ---- tests: recycle bin ------------------------------------------------ */

static void trash_for_test(FmpApp* app, const char* path) {
    FmpPathList list;
    fmp_list_init(&list, 1);
    fmp_list_push(&list, path);
    bool ok = fmp_job_start(app, FmpJobTrash, "/ext", &list, FmpScreenBrowse, true);
    fmp_list_free(&list);
    if(ok) {
        app->screen = FmpScreenProgress;
        t_ticks(app);
    }
    app->screen = FmpScreenMenu;
}

static int recycle_index_of(FmpApp* app, const char* original) {
    for(uint16_t i = 0; i < app->recycle.count; i++)
        if(strcmp(app->recycle.items[i].original, original) == 0) return (int)i;
    return -1;
}

static void select_recycle(FmpApp* app, const char* original) {
    int idx = recycle_index_of(app, original);
    CHECK(idx >= 0);
    if(idx >= 0) app->recycle.cursor = (uint16_t)idx;
}

static void test_recycle_flow(void) {
    T_BEGIN("ui.recycle_flow");
    ui_fixture();
    FmpApp* app = t_app_new();
    trash_for_test(app, "/ext/top.txt");
    trash_for_test(app, "/ext/docs/config.cfg");
    trash_for_test(app, "/ext/docs/archive");
    CHECK(!t_exists("/ext/top.txt"));
    CHECK(!t_exists("/ext/docs/config.cfg"));
    CHECK(!t_exists("/ext/docs/archive"));

    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 3);
    CHECK(app->recycle.total > 0);
    RENDER_OK(app);
    capture(app, "30_recycle_bin");

    /* Short OK opens the entry's menu. A free original offers 3 choices. */
    select_recycle(app, "/ext/top.txt");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuRecycleItem);
    CHECK_INT(t_action_count(app), 3);
    CHECK_INT(t_action_at(app, 0), FmpActRestore);
    CHECK_INT(t_action_at(app, 1), FmpActRestoreKeep);
    CHECK_INT(t_action_at(app, 2), FmpActDeleteForever);
    RENDER_OK(app);
    capture(app, "31_recycle_item_menu");

    /* Restore puts the item back at its original path. */
    CHECK(t_pick(app, FmpActRestore));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Restored");
    CHECK(content_is("/ext/top.txt", "Top level text\n"));
    CHECK_INT(app->recycle.count, 2);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);

    /* Long OK opens the bin-level menu. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuRecyclePage);
    CHECK_INT(t_action_count(app), 2);
    CHECK_INT(t_action_at(app, 0), FmpActRestoreAll);
    CHECK_INT(t_action_at(app, 1), FmpActEmptyBin);
    RENDER_OK(app);
    capture(app, "32_recycle_page_menu");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);

    /* Delete forever asks first and defaults to Cancel. */
    select_recycle(app, "/ext/docs/archive");
    fake_ok(app);
    CHECK(t_pick(app, FmpActDeleteForever));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmBinDelete);
    CHECK_STR(app->confirm.title, "Delete Forever?");
    CHECK_INT(app->confirm.selected, 1);
    RENDER_OK(app);
    capture(app, "33_recycle_delete_confirm");
    fake_ok(app); /* Cancel keeps the item */
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 2);
    select_recycle(app, "/ext/docs/archive");
    fake_ok(app);
    CHECK(t_pick(app, FmpActDeleteForever));
    t_right(app);
    CHECK_INT(app->confirm.selected, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Deleted Forever");
    CHECK_INT(app->recycle.count, 1);
    CHECK(!t_exists("/ext/docs/archive"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);

    /* Restoring when the original is occupied: "Keep both" makes a copy. */
    t_put("/ext/empty/dup.txt", "recycled copy");
    trash_for_test(app, "/ext/empty/dup.txt");
    t_put("/ext/empty/dup.txt", "resident file");
    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 2);
    select_recycle(app, "/ext/empty/dup.txt");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(t_action_count(app), 4); /* Replace appears because the path is occupied */
    CHECK_INT(t_action_at(app, 2), FmpActRestoreReplace);
    CHECK(t_pick(app, FmpActRestoreKeep));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Restored");
    CHECK(content_is("/ext/empty/dup.txt", "resident file"));
    CHECK_INT(t_count_entries("/ext/empty"), 2); /* original + restored copy under a new name */
    CHECK_INT(app->recycle.count, 1);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);

    /* "Replace" asks first (destructive -> Cancel preselected) then swaps. */
    t_put("/ext/empty/swap.txt", "old version");
    trash_for_test(app, "/ext/empty/swap.txt");
    t_put("/ext/empty/swap.txt", "new version");
    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    select_recycle(app, "/ext/empty/swap.txt");
    fake_ok(app);
    CHECK(t_pick(app, FmpActRestoreReplace));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmRestoreReplace);
    CHECK_INT(app->confirm.selected, 1);
    fake_ok(app); /* Cancel leaves the resident file */
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK(content_is("/ext/empty/swap.txt", "new version"));
    select_recycle(app, "/ext/empty/swap.txt");
    fake_ok(app);
    CHECK(t_pick(app, FmpActRestoreReplace));
    t_right(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Restored");
    CHECK(content_is("/ext/empty/swap.txt", "old version"));
    CHECK(!t_has_leftovers("/ext/empty", ".fmp-"));
    CHECK_INT(app->recycle.count, 1); /* only docs/config.cfg is left */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);

    /* Restore all puts the remaining entry back. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActRestoreAll));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Restore Finished");
    CHECK_STR(app->message.lines[0], "1 item(s) restored");
    CHECK(content_is("/ext/docs/config.cfg", "Brightness=70\nDebug=1\n"));
    CHECK_INT(app->recycle.count, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    RENDER_OK(app); /* empty bin still draws an explanation */

    /* Empty the bin from its page menu; "Empty" is destructive, so it asks. */
    trash_for_test(app, "/ext/top.txt");
    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 1);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActEmptyBin));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmBinEmpty);
    CHECK_STR(app->confirm.title, "Empty Recycle Bin?");
    CHECK_INT(app->confirm.selected, 1);
    fake_ok(app); /* Cancel: nothing removed */
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 1);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActEmptyBin));
    t_right(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Bin Emptied");
    CHECK_STR(app->message.lines[0], "1 entries removed");
    CHECK_INT(app->recycle.count, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_app_free(app);
}

/* ---- tests: favorites, recent and history ------------------------------- */

static void
    copy_file_via_ui(FmpApp* app, const char* src_dir, const char* name, const char* dst_dir) {
    t_open_dir(app, src_dir);
    CHECK(t_select_name(app, name));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCopy));
    EXPECT_SCREEN(app, FmpScreenMessage);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    t_open_dir(app, dst_dir);
    CHECK(open_page_menu(app));
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    if(app->screen == FmpScreenMessage) fake_ok(app);
}

/* Opens a text file from the browser and backs out to the folder. */
static void open_file_via_ui(FmpApp* app, const char* dir, const char* name) {
    t_open_dir(app, dir);
    CHECK(t_select_name(app, name));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
}

static void test_fav_recent_history(void) {
    T_BEGIN("ui.fav_recent_history");
    ui_fixture();
    FmpApp* app = t_app_new();

    /* Favorites start empty. */
    t_menu(app, 6);
    EXPECT_SCREEN(app, FmpScreenFavorites);
    CHECK_INT(app->fav_count, 0);
    RENDER_OK(app);
    fake_ok(app); /* OK on an empty list does nothing */
    EXPECT_SCREEN(app, FmpScreenFavorites);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* Add a file and a folder from the browse item menu. */
    t_open_dir(app, "/ext/docs");
    CHECK(t_select_name(app, "notes.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActAddFav));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Favorite Added");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(t_select_name(app, "archive"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActAddFav));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->fav_count, 2);

    /* Adding the same path twice is refused. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActAddFav));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Not Added");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    t_menu(app, 6);
    EXPECT_SCREEN(app, FmpScreenFavorites);
    CHECK_INT(app->fav_count, 2);
    CHECK_STR(app->favs[0].path, "/ext/docs/notes.txt");
    CHECK_STR(app->favs[1].path, "/ext/docs/archive");
    CHECK_INT(app->favs[1].is_dir, 1);
    RENDER_OK(app);
    capture(app, "46_favorites");

    /* Short OK opens the entry and Back returns to Favorites. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK_STR(app->text.path, "/ext/docs/notes.txt");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenFavorites);
    t_down(app);
    CHECK_INT(app->fav_index, 1);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_STR(app->browse.path, "/ext/docs/archive");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenFavorites);

    /* Long OK opens Open / Info / Remove; Remove drops the entry. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuFavItem);
    CHECK_INT(t_action_count(app), 3);
    CHECK_INT(t_action_at(app, 0), FmpActOpen);
    CHECK_INT(t_action_at(app, 1), FmpActInfo);
    CHECK_INT(t_action_at(app, 2), FmpActFavRemove);
    RENDER_OK(app);
    capture(app, "47_favorites_menu");
    CHECK(t_pick(app, FmpActFavRemove));
    EXPECT_SCREEN(app, FmpScreenFavorites);
    CHECK_INT(app->fav_count, 1);
    CHECK_STR(app->favs[0].path, "/ext/docs/notes.txt");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* Favorites persist across an app restart. */
    t_app_free(app);
    app = t_app_new();
    CHECK_INT(app->fav_count, 1);

    /* Opening files records them in Recent, newest first; the earlier
     * favorites visit already opened notes.txt before the restart. */
    open_file_via_ui(app, "/ext/docs", "config.cfg");
    CHECK_INT(app->recent_count, 2);
    CHECK_STR(app->recent[0].path, "/ext/docs/config.cfg");
    CHECK_STR(app->recent[1].path, "/ext/docs/notes.txt");

    /* Two copy jobs give the history some content, without touching Recent. */
    copy_file_via_ui(app, "/ext", "top.txt", "/ext/empty");
    copy_file_via_ui(app, "/ext", "top.txt", "/ext/docs");
    CHECK_INT(app->recent_count, 2);

    t_menu(app, 7);
    EXPECT_SCREEN(app, FmpScreenRecent);
    CHECK_INT(app->recent_count, 2);
    RENDER_OK(app);
    capture(app, "48_recent");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK_STR(app->text.path, "/ext/docs/config.cfg");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenRecent);

    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuRecentItem);
    CHECK_INT(t_action_count(app), 4);
    CHECK_INT(t_action_at(app, 0), FmpActOpen);
    CHECK_INT(t_action_at(app, 1), FmpActInfo);
    CHECK_INT(t_action_at(app, 2), FmpActRecentRemove);
    CHECK_INT(t_action_at(app, 3), FmpActRecentClear);
    RENDER_OK(app);
    capture(app, "49_recent_menu");
    CHECK(t_pick(app, FmpActRecentRemove));
    EXPECT_SCREEN(app, FmpScreenRecent);
    CHECK_INT(app->recent_count, 1);

    /* Clear asks first; "Clear" is destructive so Cancel is preselected. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActRecentClear));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmRecentClear);
    CHECK_INT(app->confirm.selected, 1);
    fake_ok(app); /* Cancel keeps the entry */
    EXPECT_SCREEN(app, FmpScreenRecent);
    CHECK_INT(app->recent_count, 1);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActRecentClear));
    t_right(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecent);
    CHECK_INT(app->recent_count, 0);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* History lists both copy operations with details. */
    t_menu(app, 9);
    EXPECT_SCREEN(app, FmpScreenHistory);
    CHECK_INT(app->history_count, 2);
    CHECK_INT(app->history[0].type, 0); /* newest first: copy */
    CHECK_INT(app->history[0].ok, 1);
    RENDER_OK(app);
    capture(app, "50_history");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation");
    CHECK_STR(app->message.lines[1], "Items: 1");
    CHECK_STR(app->message.lines[2], "Result: completed");
    RENDER_OK(app);
    capture(app, "51_history_details");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenHistory);

    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuHistoryPage);
    CHECK_INT(t_action_count(app), 2);
    CHECK_INT(t_action_at(app, 0), FmpActHistoryDetails);
    CHECK_INT(t_action_at(app, 1), FmpActHistoryClear);
    CHECK(t_pick(app, FmpActHistoryClear));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmHistoryClear);
    CHECK_INT(app->confirm.selected, 1);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenHistory);
    CHECK_INT(app->history_count, 2);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActHistoryClear));
    t_right(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenHistory);
    CHECK_INT(app->history_count, 0);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_app_free(app);
}

/* ---- tests: text viewer, editor, hex viewer, info ----------------------- */

static void test_viewer_editor_hex(void) {
    T_BEGIN("ui.viewer_editor_hex");
    ui_fixture();
    FmpApp* app = t_app_new();

    /* Opening a text file from the browser shows the text viewer. */
    t_open_dir(app, "/ext/docs");
    CHECK(t_select_name(app, "notes.txt"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK_STR(app->text.path, "/ext/docs/notes.txt");
    CHECK(app->text.pages >= 2);
    CHECK(app->text.row_count > 0);
    CHECK_INT(app->text.page, 0);
    RENDER_OK(app);
    capture(app, "34_text_viewer");

    /* Short OK and Right go to the next page; Up/Left go back. */
    fake_ok(app);
    CHECK_INT(app->text.page, 1);
    t_right(app);
    CHECK_INT(app->text.page, 2);
    t_up(app);
    CHECK_INT(app->text.page, 1);
    t_left(app);
    CHECK_INT(app->text.page, 0);
    RENDER_OK(app);

    /* Long OK opens the viewer menu; no "Find next" before the first find. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuText);
    CHECK_INT(t_action_count(app), 8);
    CHECK_INT(t_action_at(app, 2), FmpActTextFind);
    CHECK_INT(t_action_at(app, 3), FmpActTextGoto);
    CHECK_INT(t_action_at(app, 6), FmpActTextHex);
    RENDER_OK(app);
    capture(app, "36_text_viewer_menu");

    /* Find jumps to the matching page and adds the "Find next" entry. */
    CHECK(t_pick(app, FmpActTextFind));
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputTextFind);
    CHECK(fake_text_submit(app, "needle"));
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK_INT(app->text.has_find, 1);
    CHECK_STR(app->text.find_query, "needle");
    RENDER_OK(app);
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(t_action_count(app), 9);
    CHECK_INT(t_action_at(app, 3), FmpActTextFindNext);

    /* Line numbers toggle and the page is rebuilt. */
    CHECK(t_pick(app, FmpActTextLines));
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK_INT(app->text.line_numbers, 1);
    RENDER_OK(app);
    capture(app, "35_text_viewer_lines");

    /* Go to page through the keyboard; numbers past the end clamp. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextGoto));
    CHECK(fake_text_visible(app));
    CHECK(fake_text_submit(app, "1"));
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK_INT(app->text.page, 0);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextGoto));
    CHECK(fake_text_submit(app, "999"));
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK_INT(app->text.page, app->text.pages - 1);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextGoto));
    CHECK(fake_text_submit(app, "12x")); /* not a page number */
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Invalid Page");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);

    /* Find next either moves to another match or reports none left. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextFindNext));
    if(app->screen == FmpScreenMessage) {
        CHECK_STR(app->message.title, "Not Found");
        fake_ok(app);
    }
    EXPECT_SCREEN(app, FmpScreenText);

    /* Prev/Next wrap at the ends of the preview without error. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextPrev));
    EXPECT_SCREEN(app, FmpScreenText);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextNext));
    EXPECT_SCREEN(app, FmpScreenText);

    /* Hex view of the same text file. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextHex));
    EXPECT_SCREEN(app, FmpScreenHex);
    CHECK_STR(app->hex.path, "/ext/docs/notes.txt");
    CHECK_INT(app->hex.page, 0);
    CHECK(app->hex.pages >= 2);
    CHECK_INT(app->hex.data_len, 16);
    CHECK_INT(app->hex.ascii, 1); /* ASCII column is shown by default */
    RENDER_OK(app);
    capture(app, "41_hex_view");

    t_right(app);
    CHECK_INT(app->hex.selected, 1);
    t_down(app);
    CHECK_INT(app->hex.selected, 5);
    t_up(app);
    t_left(app);
    CHECK_INT(app->hex.selected, 0);
    fake_ok(app);
    CHECK_INT(app->hex.ascii, 0); /* OK toggles the ASCII column off */
    RENDER_OK(app);
    capture(app, "42_hex_no_ascii");
    fake_ok(app);
    CHECK_INT(app->hex.ascii, 1);

    /* Hex menu: toggle, jump, edit (text file), info. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuHex);
    CHECK_INT(t_action_count(app), 4);
    CHECK_INT(t_action_at(app, 0), FmpActHexToggle);
    CHECK_INT(t_action_at(app, 1), FmpActHexJump);
    CHECK_INT(t_action_at(app, 2), FmpActTextEdit);
    CHECK_INT(t_action_at(app, 3), FmpActInfo);
    RENDER_OK(app);
    capture(app, "43_hex_menu");

    CHECK(t_pick(app, FmpActHexJump));
    CHECK(fake_text_visible(app));
    CHECK(fake_text_submit(app, "0x20"));
    EXPECT_SCREEN(app, FmpScreenHex);
    CHECK_INT(app->hex.page, 2);
    CHECK_INT(app->hex.selected, 0);
    /* Down at the end of a page continues on the next page. */
    t_down(app);
    t_down(app);
    t_down(app);
    t_down(app);
    CHECK_INT(app->hex.selected, 0);
    CHECK(app->hex.page >= 3 || app->hex.pages == 3);
    RENDER_OK(app);

    fake_long_ok(app);
    CHECK(t_pick(app, FmpActHexJump));
    CHECK(fake_text_submit(app, "xyz"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Invalid Offset");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenHex);

    fake_long_ok(app);
    CHECK(t_pick(app, FmpActInfo));
    EXPECT_SCREEN(app, FmpScreenInfo);
    CHECK_STR(app->info.name, "notes.txt");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenHex);

    /* Back from hex returns to the text viewer, then to the browser. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenText);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* --- editor --------------------------------------------------------- */
    CHECK(t_select_name(app, "config.cfg"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextEdit));
    EXPECT_SCREEN(app, FmpScreenEditor);
    /* "Brightness=70\nDebug=1\n" is three lines: the final newline leaves an
     * empty last line, and saving keeps it so the file ends the same way. */
    CHECK_INT(app->editor.line_count, 3);
    CHECK_INT(app->editor.line_len[2], 0);
    CHECK_INT(app->editor.cursor, 0);
    CHECK_INT(app->editor.dirty, 0);
    CHECK_INT(app->editor.backup, 1); /* follows the global .bak setting */
    CHECK_STR(app->editor.path, "/ext/docs/config.cfg");
    RENDER_OK(app);
    capture(app, "37_editor");

    /* Short OK edits the highlighted line. */
    fake_ok(app);
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputEditLine);
    CHECK(fake_text_submit(app, "Brightness=42"));
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.dirty, 1);
    CHECK_INT(app->editor.line_len[0], 13);

    /* Editor menu: 7 entries; add after, insert before, delete line. */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuEditor);
    CHECK_INT(t_action_count(app), 7);
    CHECK_INT(t_action_at(app, 0), FmpActEditLine);
    CHECK_INT(t_action_at(app, 1), FmpActEditAddAfter);
    CHECK_INT(t_action_at(app, 2), FmpActEditInsertBefore);
    CHECK_INT(t_action_at(app, 3), FmpActEditDeleteLine);
    CHECK_INT(t_action_at(app, 4), FmpActEditSave);
    CHECK_INT(t_action_at(app, 5), FmpActEditBackup);
    CHECK_INT(t_action_at(app, 6), FmpActEditExit);
    RENDER_OK(app);
    capture(app, "38_editor_menu");

    CHECK(t_pick(app, FmpActEditAddAfter));
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.line_count, 4);
    CHECK_INT(app->editor.cursor, 1);
    fake_ok(app); /* edit the freshly inserted empty line */
    CHECK(fake_text_visible(app));
    CHECK(fake_text_submit(app, "Mode=2"));
    EXPECT_SCREEN(app, FmpScreenEditor);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActEditInsertBefore));
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.line_count, 5);
    CHECK_INT(app->editor.cursor, 1);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActEditDeleteLine));
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.line_count, 4);
    CHECK_INT(app->editor.line_len[1], 6); /* "Mode=2" moved up */
    RENDER_OK(app);

    /* Back with unsaved edits asks first; "Discard" is destructive. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmEditDiscard);
    CHECK_STR(app->confirm.title, "Discard Changes?");
    CHECK_INT(app->confirm.selected, 1);
    RENDER_OK(app);
    capture(app, "40_editor_discard_confirm");
    fake_ok(app); /* Cancel: stay in the editor, edits intact */
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.dirty, 1);
    CHECK_INT(app->editor.line_count, 4);

    /* The backup toggle flips the per-save .bak choice both ways. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActEditBackup));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, ".bak Backup");
    CHECK_STR(app->message.lines[0], "No .bak copy saved.");
    CHECK_INT(app->editor.backup, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenEditor);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActEditBackup));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.lines[0], "A .bak copy is kept.");
    CHECK_INT(app->editor.backup, 1);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenEditor);

    /* Saving asks first; "Save" is not destructive, so it is preselected. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActEditSave));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmEditSave);
    CHECK_STR(app->confirm.title, "Save Changes?");
    CHECK_STR(app->confirm.lines[1], "29 bytes, 4 lines");
    CHECK(strncmp(app->confirm.lines[2], "Save with .bak", 14) == 0);
    CHECK_INT(app->confirm.selected, 0);
    RENDER_OK(app);
    capture(app, "39_editor_save_confirm");
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Saved");
    CHECK(content_is("/ext/docs/config.cfg", "Brightness=42\nMode=2\nDebug=1\n"));
    CHECK(content_is("/ext/docs/config.cfg.bak", "Brightness=70\nDebug=1\n"));
    CHECK(!t_has_leftovers("/ext/docs", ".fmp-"));
    CHECK_INT(app->editor.dirty, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenEditor);

    /* With nothing unsaved, Back leaves straight to a refreshed text viewer. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK_STR(app->text.path, "/ext/docs/config.cfg");
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Discarding really throws the edits away. */
    CHECK(t_select_name(app, "config.cfg"));
    fake_ok(app);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextEdit));
    EXPECT_SCREEN(app, FmpScreenEditor);
    fake_ok(app);
    CHECK(fake_text_submit(app, "GARBAGE"));
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenConfirm);
    t_right(app); /* move from Cancel to Discard */
    CHECK_INT(app->confirm.selected, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    CHECK(content_is("/ext/docs/config.cfg", "Brightness=42\nMode=2\nDebug=1\n"));
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* --- info ----------------------------------------------------------- */
    CHECK(t_select_name(app, "notes.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActInfo));
    EXPECT_SCREEN(app, FmpScreenInfo);
    CHECK_INT(app->info.loaded, 1);
    CHECK_STR(app->info.name, "notes.txt");
    CHECK_STR(app->info.dir, "/ext/docs");
    CHECK_INT(app->info.is_dir, 0);
    CHECK_INT(app->info.writable, 1);
    CHECK(app->info.size > 0);
    CHECK_INT(app->info.type, FmpTypeText);
    RENDER_OK(app);
    capture(app, "44_info_file");
    for(int i = 0; i < 8; i++)
        t_down(app);
    CHECK_INT(app->info_index, 0); /* 8 rows wrap */
    t_down(app);
    t_down(app);
    t_down(app);
    CHECK_INT(app->info_index, 3);
    CHECK_INT(app->info_top, 0);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    CHECK(t_select_name(app, "archive"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActInfo));
    EXPECT_SCREEN(app, FmpScreenInfo);
    CHECK_INT(app->info.is_dir, 1);
    CHECK_STR(app->info.name, "archive");
    CHECK_INT(app->info.writable, 0); /* "Writable" is a file attribute; folders show "Folder" */
    RENDER_OK(app);
    capture(app, "45_info_folder");
    t_down(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    t_app_free(app);
}

/* ---- tests: settings and about ----------------------------------------- */

static void test_settings_about(void) {
    T_BEGIN("ui.settings_about");
    ui_fixture();
    FmpApp* app = t_app_new();
    t_menu(app, 10);
    EXPECT_SCREEN(app, FmpScreenSettings);
    CHECK_INT(app->settings_index, 0);
    RENDER_OK(app);
    capture(app, "52_settings");

    /* Row 0: hidden files. */
    CHECK_INT(app->settings.hidden, 0);
    t_right(app);
    CHECK_INT(app->settings.hidden, 1);
    t_left(app);
    CHECK_INT(app->settings.hidden, 0);
    t_right(app);
    CHECK_INT(app->settings.hidden, 1);

    /* Row 1: sort key cycles through 4 keys. */
    t_down(app);
    CHECK_INT(app->settings_index, 1);
    uint8_t k0 = app->settings.sort_key;
    t_right(app);
    CHECK_INT(app->settings.sort_key, (k0 + 1) % 4);
    t_left(app); /* Left behaves like Right on a cycle setting */
    CHECK_INT(app->settings.sort_key, (k0 + 2) % 4);
    t_right(app);
    t_right(app);
    CHECK_INT(app->settings.sort_key, k0);

    /* Row 2: descending order. */
    t_down(app);
    CHECK_INT(app->settings_index, 2);
    uint8_t d0 = app->settings.sort_desc;
    fake_ok(app); /* OK also toggles */
    CHECK_INT(app->settings.sort_desc, !d0);
    t_right(app);
    CHECK_INT(app->settings.sort_desc, d0);

    /* Rows 3..8 flip one at a time; track each result. */
    t_down(app);
    CHECK_INT(app->settings_index, 3);
    uint8_t r3 = app->settings.recycle;
    t_right(app);
    CHECK_INT(app->settings.recycle, !r3);
    t_down(app);
    CHECK_INT(app->settings_index, 4);
    uint8_t r4 = app->settings.confirm_del;
    t_right(app);
    CHECK_INT(app->settings.confirm_del, !r4);
    t_down(app);
    uint8_t r5 = app->settings.history;
    t_right(app);
    CHECK_INT(app->settings.history, !r5);
    t_down(app);
    uint8_t r6 = app->settings.recent;
    t_right(app);
    CHECK_INT(app->settings.recent, !r6);
    t_down(app);
    uint8_t r7 = app->settings.backup;
    t_right(app);
    CHECK_INT(app->settings.backup, !r7);
    t_down(app);
    CHECK_INT(app->settings_index, 8);
    uint8_t r8 = app->settings.vibro;
    t_right(app);
    CHECK_INT(app->settings.vibro, !r8);
    CHECK_INT(app->settings_top, 3); /* 9 rows, 6 visible: top row is 3 at the end */
    RENDER_OK(app);
    for(int i = 0; i < 4; i++)
        t_up(app);
    CHECK_INT(app->settings_index, 4);
    CHECK_INT(app->settings_top, 3); /* row 4 is still inside the visible window */
    t_up(app);
    CHECK_INT(app->settings_index, 3);
    CHECK_INT(app->settings_top, 3); /* row 3 is the first visible row */
    t_up(app);
    t_up(app);
    CHECK_INT(app->settings_index, 1);
    CHECK_INT(app->settings_top, 1);
    t_up(app);
    CHECK_INT(app->settings_index, 0);
    CHECK_INT(app->settings_top, 0);
    RENDER_OK(app);

    /* Settings are saved to the SD card and restored on the next start. */
    CHECK(t_exists("/ext/.file_manager_pro/settings.cfg"));
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_app_free(app);
    app = t_app_new();
    CHECK_INT(app->settings.hidden, 1);
    CHECK_INT(app->settings.sort_key, k0);
    CHECK_INT(app->settings.sort_desc, d0);
    CHECK_INT(app->settings.recycle, !r3);
    CHECK_INT(app->settings.confirm_del, !r4);
    CHECK_INT(app->settings.history, !r5);
    CHECK_INT(app->settings.recent, !r6);
    CHECK_INT(app->settings.backup, !r7);
    CHECK_INT(app->settings.vibro, !r8);

    /* About: four pages (app, features, receive steps 1-2, steps 3-5);
     * Left/Right/Up/Down step one page and clamp, OK/Back close. */
    t_menu(app, 11);
    EXPECT_SCREEN(app, FmpScreenAbout);
    CHECK_INT(app->about_page, 0);
    RENDER_OK(app);
    capture(app, "53_about_page1");
    t_right(app);
    CHECK_INT(app->about_page, 1);
    RENDER_OK(app);
    capture(app, "54_about_page2");
    t_right(app);
    CHECK_INT(app->about_page, 2);
    RENDER_OK(app);
    capture(app, "64_about_page3");
    t_down(app);
    CHECK_INT(app->about_page, 3);
    RENDER_OK(app);
    capture(app, "65_about_page4");
    t_right(app); /* stays on the last page */
    CHECK_INT(app->about_page, 3);
    t_left(app);
    CHECK_INT(app->about_page, 2);
    t_up(app);
    CHECK_INT(app->about_page, 1);
    t_left(app);
    CHECK_INT(app->about_page, 0);
    t_down(app);
    CHECK_INT(app->about_page, 1);
    t_up(app);
    CHECK_INT(app->about_page, 0);
    t_left(app); /* stays on the first page */
    CHECK_INT(app->about_page, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_menu(app, 11);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);
    t_app_free(app);
}

/* ---- tests: remaining menus, scrolling and the progress page ------------ */

static void test_misc_menus(void) {
    T_BEGIN("ui.misc_menus");
    ui_fixture();
    FmpApp* app = t_app_new();

    /* Root browsing: capture and scrolling. */
    t_menu(app, 0);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_STR(app->browse.path, "/ext");
    RENDER_OK(app);
    capture(app, "02_browse_root");
    for(int i = 0; i < 7; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 7);
    CHECK_INT(app->browse.top, 2); /* 7 - 6 + 1 */
    RENDER_OK(app);
    for(int i = 0; i < 7; i++)
        t_up(app);
    CHECK_INT(app->browse.top, 0);

    /* Folder item menu: 10 entries including Add shortcut and Delete. */
    CHECK(t_select_name(app, "docs"));
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowseItem);
    CHECK_INT(app->action_path_is_dir, 1);
    CHECK_INT(t_action_count(app), 10);
    CHECK_INT(t_action_at(app, 0), FmpActOpen);
    CHECK_INT(t_action_at(app, 1), FmpActCopy);
    CHECK_INT(t_action_at(app, 2), FmpActCut);
    CHECK_INT(t_action_at(app, 3), FmpActAddQuick);
    CHECK_INT(t_action_at(app, 4), FmpActRename);
    CHECK_INT(t_action_at(app, 5), FmpActDelete);
    CHECK_INT(t_action_at(app, 9), FmpActPageMenu);
    RENDER_OK(app);
    capture(app, "06_folder_item_actions");
    /* No footer bar: six entries fit on the menu and the window follows the
     * cursor from the seventh entry on. */
    for(int i = 0; i < 5; i++)
        t_down(app);
    CHECK_INT(app->action_index, 5);
    CHECK_INT(app->action_top, 0);
    t_down(app);
    CHECK_INT(app->action_index, 6);
    CHECK_INT(app->action_top, 1);
    RENDER_OK(app);
    for(int i = 0; i < 6; i++)
        t_up(app);
    CHECK_INT(app->action_index, 0);
    CHECK_INT(app->action_top, 0);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Protected folder (/ext/apps itself): Delete is not offered at all. */
    CHECK(t_select_name(app, "apps"));
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(t_action_count(app), 9);
    CHECK_INT(t_action_at(app, 3), FmpActAddQuick);
    CHECK_INT(t_action_at(app, 4), FmpActRename);
    CHECK_INT(t_action_at(app, 5), FmpActAddFav);
    CHECK_INT(t_action_at(app, 8), FmpActPageMenu);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Page menu and filter menu. */
    t_open_dir(app, "/ext/docs");
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowsePage);
    RENDER_OK(app);
    capture(app, "07_page_menu");
    CHECK(t_pick(app, FmpActFilterMenu));
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowseFilter);
    CHECK_INT(t_action_count(app), 5);
    CHECK_INT(t_action_at(app, 0), FmpActFilterNfc);
    CHECK_INT(t_action_at(app, 4), FmpActFilterApps);
    RENDER_OK(app);
    capture(app, "09_filter_menu");
    CHECK(t_pick(app, FmpActFilterText));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_STR(app->browse.filter_ext, "txt,md,csv,log");
    CHECK_INT(app->browse.cache.count, 2); /* notes.txt, plus the archive folder */
    RENDER_OK(app);

    /* With a filter active the filter menu offers "Clear" first. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActPageMenu));
    CHECK(t_pick(app, FmpActFilterMenu));
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(t_action_count(app), 6);
    CHECK_INT(t_action_at(app, 0), FmpActFilterClear);
    CHECK(t_pick(app, FmpActFilterClear));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_STR(app->browse.filter_ext, "");
    CHECK_INT(app->browse.cache.count, 3);

    /* Select mode -> batch menu -> Select by Type (8 groups). */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectMode));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->select_active, 1);
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBatch);
    CHECK(t_pick(app, FmpActSelectExt));
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuSelectExt);
    CHECK_INT(t_action_count(app), 8);
    CHECK_INT(t_action_at(app, 0), FmpActSelectExtNfc);
    CHECK_INT(t_action_at(app, 7), FmpActSelectExtCustom);
    RENDER_OK(app);
    capture(app, "08_select_extension_menu");
    CHECK(t_pick(app, FmpActSelectExtConfig));
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(fmp_op_is_selected(app, "/ext/docs/config.cfg"));
    CHECK_INT(app->selected.count, 1);
    fmp_op_selection_clear(app);
    app->select_active = 0;
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* Progress page while a 60 KB copy is mid-flight. */
    t_putn("/ext/pics/big.bin", 60000, 9);
    t_open_dir(app, "/ext/pics");
    CHECK(t_select_name(app, "big.bin"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActCopy));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Copied");
    fake_ok(app);
    t_open_dir(app, "/ext/empty");
    fake_long_ok(app); /* an empty folder opens the page menu directly */
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuBrowsePage);
    CHECK(t_pick(app, FmpActPaste));
    EXPECT_SCREEN(app, FmpScreenProgress);
    for(int i = 0; i < 8 && fmp_job_active(app); i++)
        fmp_ui_tick(app);
    if(app->screen == FmpScreenProgress && fmp_job_active(app)) {
        CHECK(app->job.done_bytes > 0);
        RENDER_OK(app);
        capture(app, "55_progress");
    }
    t_ticks(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK_INT(t_size("/ext/empty/big.bin"), 60000);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    t_app_free(app);
}

/* ---- tests: long editor lines cannot be silently cut by the text input --- */

static void test_edit_long_line_refused(void) {
    T_BEGIN("ui.edit_long_line");
    t_wipe_all();
    t_dir("/ext/docs");
    /* Line 0 is 600 characters: more than the 511-character text input can
     * hold. Editing it used to open the input pre-filled with 511 characters,
     * and confirming silently replaced the 600-character line with the
     * shorter text (or with anything typed from that truncated start). */
    char body[620];
    memset(body, 'A', 600);
    memcpy(body + 600, "\nshort\n", 8);
    t_put("/ext/docs/longline.txt", body);
    /* 511 characters is the longest line the input CAN hold: still editable. */
    char edge[530];
    memset(edge, 'B', 511);
    memcpy(edge + 511, "\nedge\n", 7);
    t_put("/ext/docs/edgeline.txt", edge);

    FmpApp* app = t_app_new();
    t_open_dir(app, "/ext/docs");
    CHECK(t_select_name(app, "longline.txt"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextEdit));
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.line_count, 3);
    CHECK_INT(app->editor.line_len[0], 600);
    RENDER_OK(app);

    /* Short OK on the 600-character line explains the refusal instead. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cannot Edit Line");
    CHECK_STR(app->message.lines[0], "Line is too long.");
    CHECK(!fake_text_visible(app));
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.line_len[0], 600);
    CHECK_INT(app->editor.dirty, 0);

    /* The short line below it still edits normally; line 0 is untouched. */
    t_down(app);
    CHECK_INT(app->editor.cursor, 1);
    fake_ok(app);
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputEditLine);
    CHECK_STR(app->input_buf, "short");
    CHECK(fake_text_submit(app, "changed"));
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.dirty, 1);
    CHECK_INT(app->editor.line_len[0], 600);
    CHECK_INT(app->editor.line_len[1], 7);
    CHECK(memcmp(app->editor.buf + app->editor.line_off[1], "changed", 7) == 0);
    bool untouched = true;
    for(int i = 0; i < 600; i++)
        if(app->editor.buf[i] != 'A') untouched = false;
    CHECK(untouched);
    CHECK(app->editor.line_len[2] == 0);

    /* Leave without saving (Discard), then the 511-character boundary line. */
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenConfirm);
    t_right(app); /* move from Cancel to Discard */
    CHECK_INT(app->confirm.selected, 0);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    CHECK(t_select_name(app, "edgeline.txt"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActTextEdit));
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.line_len[0], 511);
    fake_ok(app);
    CHECK(fake_text_visible(app));
    CHECK_INT(app->input_action, FmpInputEditLine);
    CHECK(strlen(app->input_buf) == 511); /* the whole line, nothing cut */
    bool prefill = true;
    for(int i = 0; i < 511; i++)
        if(app->input_buf[i] != 'B') prefill = false;
    CHECK(prefill);
    CHECK(fake_text_submit(app, "edge ok"));
    EXPECT_SCREEN(app, FmpScreenEditor);
    CHECK_INT(app->editor.line_len[0], 7);
    CHECK(memcmp(app->editor.buf, "edge ok", 7) == 0);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenConfirm);
    t_right(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenText);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    t_app_free(app);
}

/* ---- tests: worst-case content for every text drawer --------------------- *
 * Each frame below is rendered through capture(), so the unified inset rule
 * is enforced on it: outside full-width bars (title bar, highlight bars,
 * conflict option bars, confirm buttons) and the 2-px scrollbar (track on
 * rows 10..62), columns 0..1 and 126..127 must be blank, and row 63 must be
 * empty on every frame. The content is deliberately the longest / largest
 * the state can hold (max names, sizes near 2^64, 4 GiB - 1 hex size,
 * 6-digit line numbers, maximum index text in the title bar, two long
 * confirm labels, ...). */

static void test_inset_worst_cases(void) {
    T_BEGIN("ui.inset_worst_cases");
    t_wipe_all();
    t_dir("/ext/very_long_folder_name_for_inset_checks");
    t_dir("/ext/docs");
    for(int i = 0; i < 14; i++) {
        char path[200];
        snprintf(
            path,
            sizeof(path),
            "/ext/very_long_folder_name_for_inset_checks/WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW_%02d_a_very_long_tail_name.txt",
            i);
        t_put(path, "x");
    }
    t_put("/ext/docs/LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL_info.txt", "info");
    char edit_body[700];
    size_t eu = 0;
    for(int i = 0; i < 8; i++)
        eu += (size_t)snprintf(
            edit_body + eu, sizeof(edit_body) - eu, "ROW %d = 0123456789ABCDEFGHIJ\n", i + 1);
    t_put("/ext/docs/QQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQ_long_edit_name.cfg", edit_body);

    FmpApp* app = t_app_new();

    /* --- browse: 14 files with 90-character names, scrolled to the end --- */
    t_open_dir(app, "/ext/very_long_folder_name_for_inset_checks");
    CHECK_INT(app->browse.cache.count, 14);
    RENDER_OK(app);
    for(int i = 0; i < 13; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 13);
    CHECK_INT(app->browse.top, 8); /* 13 - 6 + 1 */
    RENDER_OK(app);

    /* Action menu on the long name (title is the fitted item name). */
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    RENDER_OK(app);
    fake_back(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* --- info: 64-bit size, max timestamp, long name and folder ---------- */
    fmp_info_load(app, "/ext/docs/LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL_info.txt");
    CHECK_INT(app->info.loaded, 1);
    app->info.size = 0xFFFFFFFFFFFFFFFFULL;
    app->info.mtime = 0xFFFFFFFFU;
    app->info_index = 6;
    app->info_top = 3;
    app->screen = FmpScreenInfo;
    RENDER_OK(app);
    fmp_info_load(app, "/ext/very_long_folder_name_for_inset_checks");
    CHECK_INT(app->info.is_dir, 1);
    memset(app->info.name, 'M', 60);
    app->info.name[60] = 0;
    app->info.size = 0xFFFFFFFFFFFFFFFFULL;
    app->info.mtime = 0xFFFFFFFFU;
    app->info_index = 1;
    app->info_top = 0;
    app->screen = FmpScreenInfo;
    RENDER_OK(app);

    /* --- confirm: four full 20-character lines + "Overwrite" / "Cancel" -- */
    {
        FmpConfirmState* cs = &app->confirm;
        memset(cs, 0, sizeof(*cs));
        fmp_strlcpy(cs->title, "Overwrite Existing?", sizeof(cs->title));
        fmp_strlcpy(cs->lines[0], "MMMMMMMMMMMMMMMMMMMM", sizeof(cs->lines[0]));
        fmp_strlcpy(cs->lines[1], "Destination differs!", sizeof(cs->lines[1])); /* exactly 20 */
        fmp_strlcpy(cs->lines[2], "WWWWWWWWWWWWWWWWWWWW", sizeof(cs->lines[2]));
        fmp_strlcpy(cs->lines[3], "Overwrite it anyway?", sizeof(cs->lines[3]));
        fmp_strlcpy(cs->ok_label, "Overwrite", sizeof(cs->ok_label));
        fmp_strlcpy(cs->cancel_label, "Cancel", sizeof(cs->cancel_label));
        cs->selected = 0;
        app->screen = FmpScreenConfirm;
        RENDER_OK(app);
        cs->selected = 1;
        RENDER_OK(app);
    }

    /* --- storage: summary, largest files, folders, extensions ------------ */
    {
        FmpStorageState* st = &app->storage_scan;
        memset(st, 0, sizeof(*st));
        CHECK(fmp_storage_largest_ensure(app));
        st->phase = 2;
        st->total = 0xFFFFFFFFFFFFFFFFULL;
        st->used = 0xFFFFFFFFFFFFFFFFULL;
        st->free_space = 0xFFFFFFFFFFFFFFFFULL;
        st->scan_files = 0xFFFFFFFFU;
        for(int i = 0; i < 5; i++)
            st->cat[i] = 0xFFFFFFFFFFFFFFFFULL - (uint64_t)i * 777777ULL;
        st->largest_count = FMP_STORAGE_LARGEST;
        for(int i = 0; i < st->largest_count; i++) {
            snprintf(
                st->largest[i].path,
                sizeof(st->largest[i].path),
                "/ext/very_long_folder_name_for_inset_checks/WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW_%02d_a_very_long_tail_name.txt",
                i);
            st->largest[i].size = 0xFFFFFFFFFFFFFFFFULL - (uint64_t)i * 1000003ULL;
        }
        st->folder_count = FMP_STORAGE_FOLDERS;
        for(int i = 0; i < st->folder_count; i++) {
            memset(st->folders[i].name, 'N', 39);
            st->folders[i].name[39] = 0;
            st->folders[i].size = 0xFFFFFFFFFFFFFFFFULL - (uint64_t)i * 1000003ULL;
        }
        st->ext_count = FMP_STORAGE_EXTS;
        for(int i = 0; i < st->ext_count; i++) {
            fmp_strlcpy(st->exts[i].ext, "someverylongextension", sizeof(st->exts[i].ext));
            st->exts[i].count = 0xFFFFFFFFU - (uint32_t)i;
            st->exts[i].bytes = 0xFFFFFFFFFFFFFFFFULL - (uint64_t)i * 1000003ULL;
        }
        st->cursor = 2;
        st->top = 0;
        app->screen = FmpScreenStorage;
        RENDER_OK(app);
        st->cursor = 7;
        st->top = 3;
        RENDER_OK(app);
        st->top = 0;
        st->cursor = 1;
        app->screen = FmpScreenLargest;
        RENDER_OK(app);
        st->top = 3;
        st->cursor = 7;
        RENDER_OK(app);
        st->top = 0;
        st->cursor = 4;
        app->screen = FmpScreenStorageFolders;
        RENDER_OK(app);
        st->top = 3;
        st->cursor = 7;
        RENDER_OK(app);
        st->top = 0;
        st->cursor = 0;
        app->screen = FmpScreenStorageExts;
        RENDER_OK(app);
        st->top = 11;
        st->cursor = 15;
        st->exts[15].bytes = 7;
        st->exts[15].count = 1; /* "7 B" + "1": the widest extension column */
        RENDER_OK(app);
    }

    /* --- recycle bin: 6 long original paths, huge sizes, hidden count ---- */
    {
        FmpBinItem items[6];
        memset(items, 0, sizeof(items));
        for(int i = 0; i < 6; i++) {
            snprintf(
                items[i].original,
                sizeof(items[i].original),
                "/ext/very_long_folder_name_for_inset_checks/WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW_%02d_a_very_long_tail_name.txt",
                i);
            items[i].size = 0xFFFFFFFFFFFFFFFFULL - (uint64_t)i * 99991ULL;
            items[i].when = 0xFFFFFFFFU;
            items[i].is_dir = (uint8_t)(i == 1);
        }
        FmpRecycleState* r = &app->recycle;
        r->items = items;
        r->count = 6;
        r->cursor = 2;
        r->top = 1;
        r->hidden = 999;
        r->total = 0xFFFFFFFFFFFFFFFFULL;
        app->screen = FmpScreenRecycle;
        RENDER_OK(app); /* title-bar label "99+ older" (999 hidden, shown as 99+) */
        r->hidden = 99;
        RENDER_OK(app); /* "+99 older": the widest exact form */
        r->hidden = 65535;
        RENDER_OK(app); /* "99+ older" again (clamped, never cut to "..") */
        r->hidden = 0;
        RENDER_OK(app); /* "6 items" */
        r->items = NULL;
        r->count = 0;
        r->top = 0;
        r->cursor = 0;
        r->hidden = 0;
    }

    /* --- history: every operation kind, max time, max count -------------- */
    {
        for(int i = 0; i < FMP_HISTORY_MAX; i++) {
            app->history[i].when = 0xFFFFFFFFU - (uint32_t)i * 86400U;
            app->history[i].count = 0xFFFFU; /* uint16_t: the largest count */
            app->history[i].type = (uint8_t)(i % 10);
            app->history[i].ok = 1;
        }
        app->history_count = FMP_HISTORY_MAX;
        app->history_index = 1;
        app->history_top = 11;
        app->screen = FmpScreenHistory;
        RENDER_OK(app);
        app->history_index = 0;
        app->history_top = 0;
        RENDER_OK(app);
    }

    /* --- text viewer: line gutter at 3, 4, 5 and 6 digits ---------------- */
    {
        FmpTextState* t = &app->text;
        memset(t, 0, sizeof(*t));
        fmp_strlcpy(
            t->path,
            "/ext/very_long_folder_name_for_inset_checks/QQQQQQQQQQQQQQQQQQQQQQQQ_notes.txt",
            sizeof(t->path));
        static const uint32_t lns[5] = {7, 999, 10000, 99999, 262144};
        static const char* const rows[5] = {
            "MMMMMMMMMMMMMMMMMMMM",
            "NNNNNNNNNNNNNNNNNNNN",
            "OOOOOOOOOOOOOOOOOOOO",
            "PPPPPPPPPPPPPPPPPPPP",
            "QQQQQQQQQQQQQQQQQQQQ",
        };
        for(int r = 0; r < 5; r++) {
            fmp_strlcpy(t->rows[r], rows[r], sizeof(t->rows[r]));
            t->row_line[r] = lns[r];
        }
        t->row_count = 5;
        t->size = 262144;
        t->preview_size = 262144;
        t->pages = 59999;
        t->page = 52512;
        t->line_numbers = 1;
        t->has_find = 1;
        app->screen = FmpScreenText;
        RENDER_OK(app); /* "52513/59999" is 11 columns: only "52513" fits the 9-column label */
        t->line_numbers = 0; /* no gutter: full 20 columns, no Find tag */
        t->has_find = 0;
        RENDER_OK(app);
        t->pages = 1668; /* ceil(10006 rows / 6): the medium-preview size */
        t->page = 1233;
        RENDER_OK(app); /* pager "1234/1668": the widest bare form (9 columns) */
        t->pages = 999;
        t->page = 998;
        RENDER_OK(app); /* "Pg 999/999" is 10 columns: bare "999/999" */
        t->pages = 15;
        t->page = 0;
        RENDER_OK(app); /* pager "Pg 1/15" when it fits */
    }

    /* --- hex: clamped 4 GiB - 1 size on the last page, byte 15 selected -- */
    {
        FmpHexState* h = &app->hex;
        memset(h, 0, sizeof(*h));
        fmp_strlcpy(
            h->path,
            "/ext/very_long_folder_name_for_inset_checks/WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW_00_a_very_long_tail_name.bin",
            sizeof(h->path));
        h->size = 0xFFFFFFFFU;
        h->pages = fmp_hex_page_count(h->size);
        h->page = h->pages - 1;
        h->selected = 15;
        h->data_len = 16;
        for(int i = 0; i < 16; i++)
            h->data[i] = (uint8_t)(0x41 + i);
        h->ascii = 1;
        app->screen = FmpScreenHex;
        RENDER_OK(app);
        h->ascii = 0;
        RENDER_OK(app);
        h->selected = 0;
        h->data[0] = 0xFF;
        h->ascii = 1;
        RENDER_OK(app);
    }

    /* --- editor: 40-character file name, scrolled to the last lines ------ */
    {
        CHECK(fmp_editor_load(
            app, "/ext/docs/QQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQQ_long_edit_name.cfg"));
        app->editor.top = 3;
        app->editor.cursor = 7;
        app->screen = FmpScreenEditor;
        RENDER_OK(app);
        app->editor.top = 0;
        app->editor.cursor = 0;
        RENDER_OK(app);
        fmp_editor_unload(app);
    }

    /* --- message: 23-character title, five full 20-character lines ------- */
    fmp_message_open(
        app,
        FmpScreenMenu,
        "WWWWWWWWWWWWWWWWWWWWWWW",
        "MMMMMMMMMMMMMMMMMMMM",
        "NNNNNNNNNNNNNNNNNNNN",
        "OOOOOOOOOOOOOOOOOOOO",
        "PPPPPPPPPPPPPPPPPPPP",
        "QQQQQQQQQQQQQQQQQQQQ");
    EXPECT_SCREEN(app, FmpScreenMessage);
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMenu);

    /* --- About, all four pages (every line is 20 columns or fewer) -------- */
    app->screen = FmpScreenAbout;
    for(uint8_t pg = 0; pg < FMP_ABOUT_PAGES; pg++) {
        app->about_page = pg;
        RENDER_OK(app);
    }

    t_app_free(app);
}

/* ---- tests: About page table -------------------------------------------- */

static void test_about_lines(void) {
    T_BEGIN("ui.about_lines");
    /* Every page is a non-empty, NULL-terminated list of at most FMP_ROWS
     * lines; each line fits in FMP_TEXT_COLS (20) columns and has no control
     * characters (non-ASCII is rejected because fmp_d_text only draws ASCII). */
    CHECK_INT(FMP_ABOUT_PAGES, 4);
    const size_t text_cols = 20; /* FMP_TEXT_COLS in fmp_ui.c: x = 2..120 */
    bool all_fit = true, all_ascii = true, all_terminated = true, all_nonempty = true;
    for(int pg = 0; pg < FMP_ABOUT_PAGES; pg++) {
        const char* const* lines = fmp_about_lines[pg];
        if(!lines[0] || !lines[0][0]) all_nonempty = false;
        int used = 0;
        for(int i = 0; i <= FMP_ROWS; i++) {
            if(!lines[i]) {
                if(i == 0) all_terminated = false;
                break;
            }
            if(i == FMP_ROWS) all_terminated = false; /* no sentinel in a full page */
            used++;
            size_t n = strlen(lines[i]);
            if(n > text_cols) all_fit = false;
            for(size_t k = 0; k < n; k++) {
                unsigned char ch = (unsigned char)lines[i][k];
                if(ch < 0x20 || ch > 0x7E) all_ascii = false;
            }
        }
        if(used == 0) all_nonempty = false;
        CHECK(used >= 1 && used <= FMP_ROWS);
    }
    CHECK(all_fit);
    CHECK(all_ascii);
    CHECK(all_terminated);
    CHECK(all_nonempty);

    /* Content checks: page 1 names the app and version, page 2 lists
     * features, pages 3 and 4 are the "Receive from Phone" guide and mention
     * the phone page, a browser, the menu path and connecting. */
    CHECK_STR(fmp_about_lines[0][0], "File Manager Pro");
    CHECK_STR(fmp_about_lines[0][1], "Version " FMP_APP_VERSION);
    bool p2_features = false;
    for(int i = 0; i < FMP_ROWS && fmp_about_lines[1][i]; i++)
        if(strstr(fmp_about_lines[1][i], "Browse")) p2_features = true;
    CHECK(p2_features);
    CHECK_STR(fmp_about_lines[2][0], "Receive from Phone:");
    CHECK_STR(fmp_about_lines[3][0], "Receive from Phone:");
    /* The two guide pages join into a numbered 1..5 list with a "Connect"
     * step, the phone page name and a browser name. */
    char guide[256] = "";
    for(int pg = 2; pg <= 3; pg++)
        for(int i = 0; i < FMP_ROWS && fmp_about_lines[pg][i]; i++) {
            fmp_strlcpy(
                guide + strlen(guide), fmp_about_lines[pg][i], sizeof(guide) - strlen(guide));
            fmp_strlcpy(guide + strlen(guide), "\n", sizeof(guide) - strlen(guide));
        }
    CHECK(strstr(guide, "1. ") != NULL);
    CHECK(strstr(guide, "2. ") != NULL);
    CHECK(strstr(guide, "3. ") != NULL);
    CHECK(strstr(guide, "4. ") != NULL);
    CHECK(strstr(guide, "5. ") != NULL);
    CHECK(strstr(guide, "fmp_receive.html") != NULL);
    CHECK(strstr(guide, "Chrome") != NULL);
    CHECK(strstr(guide, "More...") != NULL);
    CHECK(strstr(guide, "Receive from") != NULL);
    CHECK(strstr(guide, "Connect") != NULL);
    /* Steps 3-5 share page 4 with a second "Receive from Phone:" heading, so
     * that page holds a heading plus five rows: the heading is line 0 and
     * "5. Connect and send." must still be inside the six drawn rows. */
    CHECK_STR(fmp_about_lines[3][FMP_ROWS - 1], "5. Connect and send.");
}

/* ---- entry -------------------------------------------------------------- */

void run_tests_ui(void) {
    test_menu_nav();
    test_menu_targets();
    test_browse_nav();
    test_browse_selection();
    test_browse_menus();
    test_misc_menus();
    test_copy_paste_flow();
    test_conflict_ui();
    test_text_input_flow();
    test_quick_flow();
    test_search_flow();
    test_storage_flow();
    test_dup_flow();
    test_recycle_flow();
    test_fav_recent_history();
    test_viewer_editor_hex();
    test_settings_about();
    test_edit_long_line_refused();
    test_inset_worst_cases();
    test_about_lines();
}

/* Screenshot mode runs the whole UI suite with PBM capture switched on, so
 * every page is saved right after the same assertions that keep it honest. */
int fmp_test_shot(FmpApp* app, const char* name) {
    return capture(app, name);
}

void screenshots_capture(const char* out_dir) {
    g_shot_dir = out_dir;
    run_tests_ui();
    shots_capture_send();
    g_shot_dir = NULL;
}
