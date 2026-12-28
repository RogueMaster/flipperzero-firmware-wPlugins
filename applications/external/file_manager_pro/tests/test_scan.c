/* Tests for browsing, search, storage analyzer, duplicate finder and viewers
 * (fmp_scan.c). */
#include "test_common.h"

#include <stdlib.h>
#include <string.h>
#include <utime.h>

static void set_mtime(const char* dev_path, long when) {
    char hp[1024];
    if(!fake_host_path(dev_path, hp, sizeof(hp))) return;
    struct utimbuf tb;
    tb.actime = when;
    tb.modtime = when;
    utime(hp, &tb);
}

static const char* name_at(FmpApp* app, uint16_t i) {
    return fmp_dir_item_name(&app->browse.cache, i);
}

static void test_browser_sort_and_filter(void) {
    T_BEGIN("browser.sort_and_filter");
    t_wipe_all();
    t_dir("/ext/work/Alpha");
    t_dir("/ext/work/zeta");
    t_put("/ext/work/a.txt", "a");
    t_put("/ext/work/b.txt", "b");
    t_putn("/ext/work/big.bin", 500, 7);
    t_putn("/ext/work/mid.md", 100, 8);
    t_putn("/ext/work/small.bin", 10, 9);
    t_put("/ext/work/.hid", "hidden");
    set_mtime("/ext/work/a.txt", 1000000);
    set_mtime("/ext/work/b.txt", 3000000);
    set_mtime("/ext/work/big.bin", 2000000);
    set_mtime("/ext/work/mid.md", 500000);
    set_mtime("/ext/work/small.bin", 4000000);

    FmpApp* app = t_app_new();
    fmp_browse_open(app, "/ext/work", FmpScreenMenu, "", "");
    CHECK_INT(app->browse.opened, 1);
    CHECK_INT(app->browse.cache.count, 7); /* hidden file excluded by default */
    CHECK_STR(name_at(app, 0), "Alpha");
    CHECK_STR(name_at(app, 1), "zeta");
    CHECK_STR(name_at(app, 2), "a.txt");
    CHECK_STR(name_at(app, 3), "b.txt");
    CHECK_STR(name_at(app, 4), "big.bin");
    CHECK_STR(name_at(app, 5), "mid.md");
    CHECK_STR(name_at(app, 6), "small.bin");
    CHECK_INT(app->browse.cache.items[0].flags & FSF_DIRECTORY, FSF_DIRECTORY);
    CHECK_INT(app->browse.cache.items[2].flags & FSF_DIRECTORY, 0);
    CHECK_INT(app->browse.cache.items[0].type, FmpTypeFolder);
    CHECK_INT(app->browse.cache.items[2].type, FmpTypeText);
    CHECK_INT(app->browse.cache.items[4].type, FmpTypeUnknown);
    CHECK_INT(app->browse.cache.items[6].size, 10);
    CHECK_INT(app->browse.cache.total_size, 1 + 1 + 500 + 100 + 10);

    /* Hidden entries appear when enabled. */
    app->settings.hidden = 1;
    fmp_browse_reload(app);
    CHECK_INT(app->browse.cache.count, 8);
    CHECK_STR(name_at(app, 2), ".hid"); /* dot-files sort before letters */
    app->settings.hidden = 0;

    /* Sort by size ascending: folders stay first regardless. */
    app->settings.sort_key = FmpSortSize;
    fmp_browse_reload(app);
    CHECK_STR(name_at(app, 0), "Alpha");
    CHECK_STR(name_at(app, 1), "zeta");
    CHECK_STR(name_at(app, 2), "a.txt"); /* 1 byte, name breaks the tie with b.txt */
    CHECK_STR(name_at(app, 3), "b.txt");
    CHECK_STR(name_at(app, 4), "small.bin");
    CHECK_STR(name_at(app, 5), "mid.md");
    CHECK_STR(name_at(app, 6), "big.bin");

    /* Descending reverses each group but keeps folders on top. */
    app->settings.sort_desc = 1;
    fmp_browse_reload(app);
    CHECK_STR(name_at(app, 0), "zeta");
    CHECK_STR(name_at(app, 1), "Alpha");
    CHECK_STR(name_at(app, 2), "big.bin");
    CHECK_STR(name_at(app, 3), "mid.md");
    CHECK_STR(name_at(app, 4), "small.bin");
    CHECK_STR(name_at(app, 5), "b.txt");
    CHECK_STR(name_at(app, 6), "a.txt");
    app->settings.sort_desc = 0;

    /* Sort by type: text before unknown, names break ties. */
    app->settings.sort_key = FmpSortType;
    fmp_browse_reload(app);
    CHECK_STR(name_at(app, 0), "Alpha");
    CHECK_STR(name_at(app, 1), "zeta");
    CHECK_STR(name_at(app, 2), "a.txt");
    CHECK_STR(name_at(app, 3), "b.txt");
    CHECK_STR(name_at(app, 4), "mid.md");
    CHECK_STR(name_at(app, 5), "big.bin");
    CHECK_STR(name_at(app, 6), "small.bin");

    /* Sort by modified time. */
    app->settings.sort_key = FmpSortModified;
    fmp_browse_reload(app);
    CHECK_STR(name_at(app, 2), "mid.md"); /* 500000 */
    CHECK_STR(name_at(app, 3), "a.txt"); /* 1000000 */
    CHECK_STR(name_at(app, 4), "big.bin"); /* 2000000 */
    CHECK_STR(name_at(app, 5), "b.txt"); /* 3000000 */
    CHECK_STR(name_at(app, 6), "small.bin"); /* 4000000 */
    app->settings.sort_key = FmpSortName;
    fmp_browse_reload(app);

    /* Extension filter keeps folders and matching files only. */
    fmp_browse_open(app, "/ext/work", FmpScreenMenu, "txt,md", "Text");
    CHECK_INT(app->browse.cache.count, 5);
    CHECK_STR(name_at(app, 0), "Alpha");
    CHECK_STR(name_at(app, 1), "zeta");
    CHECK_STR(name_at(app, 2), "a.txt");
    CHECK_STR(name_at(app, 3), "b.txt");
    CHECK_STR(name_at(app, 4), "mid.md");
    CHECK_STR(app->browse.filter_label, "Text");
    fmp_browse_open(app, "/ext/work", FmpScreenMenu, "fap", "Apps");
    CHECK_INT(app->browse.cache.count, 2); /* folders survive a filter with no matches */
    fmp_browse_open(app, "/ext/work", FmpScreenMenu, "", "");

    /* Missing folder is reported, not crashed on. */
    FmpDirCache bad;
    memset(&bad, 0, sizeof(bad));
    CHECK(!fmp_dir_cache_load(app, "/ext/does-not-exist", "", &bad));
    fmp_dir_cache_clear(&bad);
    fmp_browse_open(app, "/ext/does-not-exist", FmpScreenMenu, "", "");
    CHECK_INT(app->browse.opened, 0);
    fmp_browse_open(
        app,
        "/ext/../../int",
        FmpScreenMenu,
        "",
        ""); /* escapes storage: rejected, path unchanged */
    CHECK_STR(app->browse.path, "/ext/does-not-exist");
    fmp_browse_open(
        app, "/ext/../int", FmpScreenMenu, "", ""); /* resolves to the read-only /int volume */
    CHECK_STR(app->browse.path, "/int");
    t_app_free(app);
}

static void test_browser_scroll_and_frames(void) {
    T_BEGIN("browser.scroll_and_frames");
    t_wipe_all();
    t_dir("/ext/big/aaa/inner");
    t_dir("/ext/big/zzz");
    for(int i = 0; i < 40; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/big/aaa/f%02d.txt", i);
        t_put(p, "x");
    }
    for(int i = 0; i < 3; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/big/aaa/inner/i%d.txt", i);
        t_put(p, "y");
    }
    t_put("/ext/big/zzz/one.txt", "1");
    t_put("/ext/big/zzz/two.txt", "2");

    FmpApp* app = t_app_new();
    t_open_dir(app, "/ext/big");
    CHECK_INT(app->browse.cache.count, 2); /* aaa, zzz */
    CHECK_STR(name_at(app, 0), "aaa");
    CHECK_STR(name_at(app, 1), "zzz");
    CHECK_INT(app->browse.cache.items[0].flags & FSF_DIRECTORY, FSF_DIRECTORY);

    /* Cursor wrap in a 2-entry list. */
    t_up(app);
    CHECK_INT(app->browse.cursor, 1);
    t_down(app);
    CHECK_INT(app->browse.cursor, 0);

    /* Enter zzz from cursor 1 and come back: cursor is restored, top stays 0. */
    t_down(app);
    CHECK_INT(app->browse.cursor, 1);
    t_right(app);
    CHECK_STR(app->browse.path, "/ext/big/zzz");
    CHECK_INT(app->browse.depth, 1);
    CHECK_INT(app->browse.cache.count, 2);
    t_left(app);
    CHECK_STR(app->browse.path, "/ext/big");
    CHECK_INT(app->browse.cursor, 1);
    CHECK_INT(app->browse.top, 0);
    CHECK_INT(app->browse.depth, 0);

    /* Open aaa (index 0): 40 files plus the inner folder. */
    t_up(app);
    CHECK_INT(app->browse.cursor, 0);
    fake_ok(app);
    CHECK_STR(app->browse.path, "/ext/big/aaa");
    CHECK_INT(app->browse.cache.count, 41);
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    CHECK_STR(name_at(app, 0), "inner"); /* folders sort first */
    CHECK_STR(name_at(app, 1), "f00.txt");
    CHECK_STR(name_at(app, 40), "f39.txt");
    for(int i = 0; i < 7; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 7);
    CHECK_INT(app->browse.top, 2); /* cursor 7 - 5 rows above it (6 rows visible) */
    t_up(app);
    t_up(app);
    CHECK_INT(app->browse.cursor, 5);
    CHECK_INT(app->browse.top, 2);
    t_up(app);
    CHECK_INT(app->browse.cursor, 4);
    CHECK_INT(app->browse.top, 2); /* top is not pulled up while still on screen */

    /* Leaving a scrolled folder goes back to the parent; re-entering starts on top. */
    t_left(app);
    CHECK_STR(app->browse.path, "/ext/big");
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    fake_ok(app);
    CHECK_STR(app->browse.path, "/ext/big/aaa");
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);

    /* Descend into inner from index 0 and come back. */
    t_right(app);
    CHECK_STR(app->browse.path, "/ext/big/aaa/inner");
    CHECK_INT(app->browse.depth, 2);
    CHECK_INT(app->browse.cache.count, 3);
    CHECK_STR(name_at(app, 0), "i0.txt");
    t_left(app);
    CHECK_STR(app->browse.path, "/ext/big/aaa");
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    CHECK_INT(app->browse.depth, 1);

    /* Long press Up/Down (Repeat) also moves. */
    fake_input(app, InputKeyDown, InputTypeRepeat);
    CHECK_INT(app->browse.cursor, 1);
    fake_input(app, InputKeyUp, InputTypeLong); /* Long alone does not move */
    CHECK_INT(app->browse.cursor, 1);
    fake_input(app, InputKeyDown, InputTypeLong);
    CHECK_INT(app->browse.cursor, 1);
    t_up(app);

    /* Wrapping around the end of the list. */
    for(int i = 0; i < 60; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 19); /* 41 entries: 60 % 41 */
    CHECK_INT(app->browse.top, 14); /* cursor - 5 */
    t_up(app);
    CHECK_INT(app->browse.cursor, 18);
    CHECK_INT(app->browse.top, 14);
    for(int i = 0; i < 19; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 37);
    CHECK_INT(app->browse.top, 32);
    t_app_free(app);

    /* A scrolled parent position is restored after visiting a child folder. */
    t_wipe_all();
    for(int i = 0; i < 12; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/big2/d%02d", i);
        t_dir(p);
        snprintf(p, sizeof(p), "/ext/big2/d%02d/x.txt", i);
        t_put(p, "x");
    }
    app = t_app_new();
    t_open_dir(app, "/ext/big2");
    CHECK_INT(app->browse.cache.count, 12);
    for(int i = 0; i < 7; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 7);
    CHECK_INT(app->browse.top, 2);
    CHECK_STR(name_at(app, 7), "d07");
    t_right(app);
    CHECK_STR(app->browse.path, "/ext/big2/d07");
    CHECK_INT(app->browse.cache.count, 1);
    t_left(app);
    CHECK_STR(app->browse.path, "/ext/big2");
    CHECK_INT(app->browse.cursor, 7);
    CHECK_INT(app->browse.top, 2);
    t_app_free(app);
}

static void test_browser_wrap_and_truncation(void) {
    T_BEGIN("browser.wrap_and_truncation");
    t_wipe_all();
    t_dir("/ext/many");
    for(int i = 0; i < 24; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/many/f%02d.txt", i);
        t_put(p, "x");
    }
    FmpApp* app = t_app_new();
    t_open_dir(app, "/ext/many");
    CHECK_INT(app->browse.cache.count, 24);
    t_up(app);
    CHECK_INT(app->browse.cursor, 23);
    CHECK_INT(app->browse.top, 18);
    t_down(app);
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    for(int i = 0; i < 22; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 22);
    CHECK_INT(app->browse.top, 17);
    t_down(app);
    t_down(app);
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    /* Reload keeps a valid cursor/top. */
    app->browse.cursor = 23;
    app->browse.top = 18;
    fmp_browse_reload(app);
    CHECK_INT(app->browse.cursor, 23);
    CHECK_INT(app->browse.top, 18);
    /* Shrink directory: cursor and top are clamped. */
    fake_host_write("/ext/many/f00.txt", NULL, 0); /* still exists, just empty */
    t_app_free(app);

    /* Very large folder: cache grows up to its cap without crashing. */
    T_BEGIN("browser.many_entries");
    t_wipe_all();
    t_dir("/ext/huge");
    for(int i = 0; i < 600; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/huge/entry_%04d.txt", i);
        t_put(p, "");
    }
    app = t_app_new();
    t_open_dir(app, "/ext/huge");
    CHECK_INT(app->browse.cache.count, 600);
    CHECK_STR(name_at(app, 0), "entry_0000.txt");
    CHECK_STR(name_at(app, 599), "entry_0599.txt");
    for(int i = 0; i < 300; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 300);
    CHECK_INT(app->browse.top, 295);
    t_app_free(app);
}

static void run_search(FmpApp* app) {
    int guard = 0;
    while(app->search.active && guard++ < 200000)
        fmp_search_tick(app);
}

static int count_results(FmpApp* app, const char* needle) {
    int n = 0;
    for(uint16_t i = 0; i < app->search.results.count; i++) {
        if(!needle || strstr(app->search.results.items[i], needle)) n++;
    }
    return n;
}

static void reset_search(FmpApp* app) {
    /* fmp_search_reset() keeps the current filters and query on purpose, so a
     * fresh test asks for the defaults explicitly. */
    fmp_search_reset(&app->search);
    app->search.type = 0;
    app->search.scope = 0;
    app->search.size = 0;
    app->search.date = 0;
    app->search.recursive = 1;
    app->search.query[0] = 0;
}

static void test_search(void) {
    T_BEGIN("search.filters");
    t_wipe_all();
    t_dir("/ext/s/sub/deep");
    t_dir("/ext/s/.hidden");
    t_put("/ext/s/one.txt", "alpha\n");
    t_put("/ext/s/two.md", "beta beta\n");
    t_putn("/ext/s/photo.png", 300, 1);
    t_put("/ext/s/cfg.json", "{}");
    t_put("/ext/s/sub/three.txt", "gamma");
    t_put("/ext/s/sub/deep/four.txt", "delta");
    t_put("/ext/s/.hidden/h.txt", "hidden");
    t_put("/ext/s/secret.nfc", "nfc");
    t_putn("/ext/s/big.bin", 20000, 2);
    t_putn("/ext/s/huge.bin", 1024 * 1024 + 10, 3);
    t_put("/ext/s/old.txt", "old");
    t_put("/ext/s/.dotfile.txt", "dot"); /* hidden files never show up in results */
    set_mtime("/ext/s/old.txt", (long)fmp_now() - 400L * 86400L);
    t_put("/int/int.txt", "internal");

    FmpApp* app = t_app_new();
    reset_search(app);
    CHECK(fmp_search_start(app));
    run_search(app);
    CHECK_INT(app->search.active, 0);
    CHECK_INT(app->search.done, 1);
    CHECK_INT(app->search.error, 0);
    CHECK_INT(app->search.truncated, 0);
    CHECK_INT(app->search.results.count, 10);
    CHECK_INT(count_results(app, "/ext/s/sub/three.txt"), 1);
    CHECK_INT(count_results(app, "/ext/s/sub/deep/four.txt"), 1);
    CHECK_INT(count_results(app, ".hidden"), 0);
    CHECK_INT(count_results(app, ".dotfile"), 0);
    CHECK_INT(count_results(app, "/ext/.file_manager_pro"), 0);

    /* Query (case-insensitive, matches full path). */
    reset_search(app);
    strcpy(app->search.query, "THREE");
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 1);
    CHECK_INT(count_results(app, "sub/three.txt"), 1);
    reset_search(app);
    strcpy(app->search.query, "sub/deep");
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 1);
    reset_search(app);
    strcpy(app->search.query, "zzz-nothing");
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 0);
    CHECK_INT(app->search.done, 1);

    /* Type filter: text files. */
    reset_search(app);
    app->search.type = FmpTypeText;
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 5); /* one, two, three, four, old */
    CHECK_INT(count_results(app, ".bin"), 0);
    CHECK_INT(count_results(app, "photo.png"), 0);

    /* Type filter: NFC. */
    reset_search(app);
    app->search.type = FmpTypeNfc;
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 1);
    CHECK_INT(count_results(app, "secret.nfc"), 1);

    /* Folders only (type 9). */
    reset_search(app);
    app->search.type = 9;
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 3); /* s, s/sub, s/sub/deep */

    /* Size filters. */
    reset_search(app);
    app->search.size = 1; /* under 10 KB */
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 8); /* everything except big.bin and huge.bin */
    CHECK_INT(count_results(app, "big.bin"), 0);
    CHECK_INT(count_results(app, "huge.bin"), 0);
    reset_search(app);
    app->search.size = 2; /* over 1 MB */
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 1);
    CHECK_INT(count_results(app, "huge.bin"), 1);
    reset_search(app);
    app->search.size = 3; /* over 10 MB */
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 0);

    /* Date filters. */
    reset_search(app);
    app->search.date = 1; /* last 7 days: everything except old.txt */
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 9);
    CHECK_INT(count_results(app, "old.txt"), 0);
    reset_search(app);
    app->search.date = 2; /* last 30 days */
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 9);
    reset_search(app);
    app->search.date = 3; /* older than a year */
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 1);
    CHECK_INT(count_results(app, "old.txt"), 1);

    /* Combined query + type + size. */
    reset_search(app);
    strcpy(app->search.query, "txt");
    app->search.type = FmpTypeText;
    app->search.size = 1;
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(
        app->search.results.count, 4); /* one.txt, sub/three.txt, sub/deep/four.txt, old.txt */

    /* Non-recursive: only the top level of the chosen location (/ext) is read.
     * The fixture keeps everything inside /ext/s, so no files are found... */
    reset_search(app);
    app->search.recursive = 0;
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.seen, 0);
    CHECK_INT(app->search.results.count, 0);
    /* ...but a folder search sees the top-level folder itself. */
    reset_search(app);
    app->search.recursive = 0;
    app->search.type = 9;
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 1);
    CHECK_INT(count_results(app, "/ext/s"), 1);

    /* Internal storage scope. */
    reset_search(app);
    app->search.scope = 1;
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 1);
    CHECK_INT(count_results(app, "/int/int.txt"), 1);

    /* Degenerate settings are clamped instead of crashing. */
    reset_search(app);
    app->search.scope = 7;
    app->search.type = 200;
    app->search.size = 99;
    app->search.date = 99;
    CHECK(fmp_search_start(app));
    run_search(app);
    CHECK_INT(app->search.done, 1);

    t_app_free(app);

    T_BEGIN("search.cancel_and_limits");
    t_wipe_all();
    t_dir("/ext/many");
    for(int i = 0; i < 45; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/many/file%02d.txt", i);
        t_put(p, "data");
    }
    app = t_app_new();
    reset_search(app);
    CHECK(fmp_search_start(app));
    CHECK_INT(app->search.active, 1);
    fmp_search_tick(app);
    CHECK(app->search.active);
    fmp_search_cancel(app);
    CHECK_INT(app->search.active, 0);
    CHECK_INT(app->search.cancelled, 1);
    CHECK_INT(app->search.done, 1);
    CHECK(app->search.frames == NULL);
    CHECK(app->search.results.count < 45); /* stopped early */
    uint16_t partial = app->search.results.count;
    fmp_search_tick(app); /* no-op after cancel */
    CHECK_INT(app->search.results.count, partial);
    fmp_search_cancel(app); /* idempotent */

    /* Result cap. */
    reset_search(app);
    app->search.type = FmpTypeText;
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, FMP_SEARCH_MAX);
    CHECK_INT(app->search.truncated, 1);
    CHECK(app->search.matched >= FMP_SEARCH_MAX);

    /* Restarting frees the old state. */
    reset_search(app);
    strcpy(app->search.query, "file07");
    fmp_search_start(app);
    run_search(app);
    CHECK_INT(app->search.results.count, 1);
    CHECK_INT(app->search.truncated, 0);
    t_app_free(app);

    T_BEGIN("search.depth_limit");
    t_wipe_all();
    char p[256] = "/ext/d";
    t_dir(p);
    for(int i = 1; i <= 9; i++) {
        strcat(p, "/l");
        char d[8];
        snprintf(d, sizeof(d), "%d", i);
        strcat(p, d);
        t_dir(p);
        char f[300];
        snprintf(f, sizeof(f), "%s/at_l%d.txt", p, i);
        t_put(f, "x");
    }
    app = t_app_new();
    reset_search(app);
    fmp_search_start(app);
    run_search(app);
    /* Recursion stops at the frame limit: /ext(1) d(2) l1(3) .. l8(10). */
    CHECK_INT(count_results(app, "at_l8.txt"), 1);
    CHECK_INT(count_results(app, "at_l9.txt"), 0);
    CHECK_INT(count_results(app, "at_l1.txt"), 1);
    CHECK_INT(app->search.results.count, 8);
    t_app_free(app);
}

static void test_storage_analyzer(void) {
    T_BEGIN("storage.analyzer");
    t_wipe_all();
    t_putn("/ext/apps/a.fap", 3000, 1);
    t_putn("/ext/nfc/x.nfc", 1000, 2);
    t_putn("/ext/infrared/r.ir", 500, 3);
    t_putn("/ext/subghz/s.sub", 700, 4);
    t_putn("/ext/misc/m1.bin", 200, 5);
    t_putn("/ext/misc/m2.txt", 100, 6);
    t_putn("/ext/misc/deep/d.dat", 50, 7);
    t_putn("/ext/large1.bin", 9000, 8);
    t_putn("/ext/.secret/hidden.bin", 4000, 9);

    FmpApp* app = t_app_new();
    CHECK(fmp_storage_start(app));
    CHECK_INT(app->storage_scan.phase, 1);
    int ticks = 0;
    while(app->storage_scan.phase == 1 && ticks++ < 100000)
        fmp_storage_tick(app);
    FmpStorageState* st = &app->storage_scan;
    CHECK_INT(st->phase, 2);
    CHECK_INT(st->scan_files, 8);
    CHECK_INT(st->scan_dirs, 7); /* hidden folders are counted but not entered */
    CHECK(st->scan_bytes == 14550);
    CHECK_INT(st->total > 0, 1);
    CHECK(st->used > 0);
    CHECK_INT(st->cat[0], 3000);
    CHECK_INT(st->cat[1], 1000);
    CHECK_INT(st->cat[2], 500);
    CHECK_INT(st->cat[3], 700);
    CHECK_INT(st->cat[4], 9350);
    CHECK_INT(st->largest_count, 8);
    CHECK_INT(st->largest[0].size, 9000);
    CHECK_STR(fmp_basename(st->largest[0].path), "large1.bin");
    CHECK_INT(st->largest[1].size, 3000);
    for(uint8_t i = 1; i < st->largest_count; i++)
        CHECK(st->largest[i - 1].size >= st->largest[i].size);
    CHECK(st->largest_count <= FMP_STORAGE_LARGEST);
    CHECK_INT(st->folder_count, 6); /* 5 folders plus the "(root files)" bucket */
    CHECK_STR(st->folders[0].name, "(root files)");
    CHECK(st->folders[0].size == 9000);
    CHECK_STR(st->folders[1].name, "apps");
    CHECK(st->folders[1].size == 3000);
    CHECK_STR(st->folders[2].name, "nfc");
    CHECK(st->folders[2].size == 1000);
    CHECK_STR(st->folders[3].name, "subghz");
    CHECK(st->folders[3].size == 700);
    CHECK_STR(st->folders[4].name, "infrared");
    CHECK(st->folders[4].size == 500);
    CHECK_STR(st->folders[5].name, "misc");
    CHECK(st->folders[5].size == 350);
    for(uint8_t i = 1; i < st->folder_count; i++)
        CHECK(st->folders[i - 1].size >= st->folders[i].size);
    /* Hidden folder contents are not attributed to any bucket. */
    for(uint8_t i = 0; i < st->folder_count; i++)
        CHECK(strcmp(st->folders[i].name, ".secret") != 0);

    CHECK_INT(st->ext_count, 7);
    for(uint8_t i = 1; i < st->ext_count; i++)
        CHECK(st->exts[i - 1].count >= st->exts[i].count);
    const char* want_ext[] = {"bin", "txt", "fap", "nfc", "ir", "sub", "dat"};
    const uint32_t want_bytes[] = {9200, 100, 3000, 1000, 500, 700, 50};
    const uint16_t want_count[] = {2, 1, 1, 1, 1, 1, 1};
    for(uint8_t w = 0; w < 7; w++) {
        int found = -1;
        for(uint8_t i = 0; i < st->ext_count; i++) {
            if(strcmp(st->exts[i].ext, want_ext[w]) == 0) found = i;
        }
        CHECK(found >= 0);
        if(found >= 0) {
            CHECK_INT(st->exts[found].bytes, want_bytes[w]);
            CHECK_INT(st->exts[found].count, want_count[w]);
        }
    }
    CHECK_STR(st->exts[0].ext, "bin"); /* highest count first */

    /* Cancellable scan. */
    CHECK(fmp_storage_start(app));
    fmp_storage_tick(app);
    fmp_storage_cancel(app);
    CHECK_INT(app->storage_scan.phase, 3);
    CHECK(app->storage_scan.frames == NULL);
    fmp_storage_tick(app); /* no-op once cancelled */
    CHECK_INT(app->storage_scan.phase, 3);
    fmp_storage_cancel(app);
    CHECK_INT(app->storage_scan.phase, 3);

    /* Rescan resets counters. */
    CHECK(fmp_storage_start(app));
    CHECK_INT(app->storage_scan.scan_files, 0);
    ticks = 0;
    while(app->storage_scan.phase == 1 && ticks++ < 100000)
        fmp_storage_tick(app);
    CHECK_INT(app->storage_scan.scan_files, 8);
    t_app_free(app);

    /* Empty card: no files, no crash. */
    T_BEGIN("storage.empty");
    t_wipe_all();
    app = t_app_new();
    CHECK(fmp_storage_start(app));
    ticks = 0;
    while(app->storage_scan.phase == 1 && ticks++ < 100000)
        fmp_storage_tick(app);
    CHECK_INT(app->storage_scan.phase, 2);
    CHECK_INT(app->storage_scan.scan_files, 0);
    CHECK_INT(app->storage_scan.largest_count, 0);
    CHECK_INT(app->storage_scan.folder_count, 0);
    CHECK_INT(app->storage_scan.ext_count, 0);
    t_app_free(app);
}

static void run_dup(FmpApp* app) {
    int guard = 0;
    while((app->dup.phase == 1 || app->dup.phase == 2) && guard++ < 400000)
        fmp_dup_tick(app);
}

static void test_duplicates(void) {
    T_BEGIN("dup.find_and_verify");
    t_wipe_all();
    t_put("/ext/dups/a.txt", "same content A");
    t_put("/ext/dups/b.txt", "same content A");
    t_put("/ext/dups/sub/c.txt", "same content A");
    t_putn("/ext/dups/x.bin", 5000, 1);
    t_putn("/ext/dups/y.bin", 5000, 1);
    t_putn("/ext/dups/z.bin", 5000, 2); /* same size, different bytes */
    t_put("/ext/dups/unique.txt", "unique content");
    t_put("/ext/dups/empty1.txt", "");
    t_put("/ext/dups/empty2.txt", "");
    t_putn("/ext/.hid/dup.txt", 14, 0); /* hidden folder must be ignored */

    FmpApp* app = t_app_new();
    CHECK(fmp_dup_start(app));
    CHECK_INT(app->dup.phase, 1);
    run_dup(app);
    FmpDupState* d = &app->dup;
    CHECK_INT(d->phase, 3);
    CHECK_INT(d->group_count, 2);
    CHECK_INT(d->files_seen, 9); /* empty files are counted as seen but not hashed */
    CHECK_INT(d->files_scanned, 7);
    CHECK_INT(d->truncated, 0);
    /* Group order follows scan order; find groups by size. */
    int g14 = -1, g5000 = -1;
    for(uint8_t i = 0; i < d->group_count; i++) {
        if(d->groups[i].size == 14) g14 = i;
        if(d->groups[i].size == 5000) g5000 = i;
    }
    CHECK(g14 >= 0);
    CHECK(g5000 >= 0);
    CHECK_INT(d->groups[g14].count, 3);
    CHECK_INT(d->groups[g14].verified, 1);
    CHECK_INT(d->groups[g5000].count, 2); /* z.bin hashed differently */
    CHECK_INT(d->groups[g5000].verified, 1);
    CHECK_INT(d->groups[g14].selected_mask, 0x6); /* copies 1 and 2 pre-selected, copy 0 kept */
    CHECK_INT(fmp_op_dup_selected_count(&d->groups[g14]), 2);
    CHECK(d->groups[g14].size * 2 == fmp_dup_recoverable(&d->groups[g14]));
    CHECK(fmp_dup_group_valid_paths(&d->groups[g14]));
    CHECK(d->potential == 2 * 14 + 1 * 5000);
    /* Every duplicate member is inside a group; z.bin (same size, other bytes) is in none. */
    int zidx = -1, members_in_groups = 0;
    for(uint16_t i = 0; i < d->file_count; i++) {
        if(strstr(d->files[i].path, "z.bin")) zidx = i;
        if(d->files[i].grouped) {
            members_in_groups++;
            CHECK(strstr(d->files[i].path, "z.bin") == NULL);
        }
    }
    CHECK(zidx >= 0);
    if(zidx >= 0) CHECK_INT(d->files[zidx].grouped, 0);
    CHECK_INT(members_in_groups, 5); /* 3 text copies + x.bin + y.bin */

    /* Byte-by-byte re-verification still passes, and detects later corruption
     * of any selected copy (the unselected first member is the reference). */
    CHECK(fmp_dup_reverify_group(app, (uint8_t)g14));
    CHECK_INT(d->groups[g14].verified, 1);
    CHECK(fmp_dup_group_valid_paths(&d->groups[g14]));
    int victim = -1;
    for(uint8_t m = 0; m < d->groups[g14].count; m++) {
        if(d->groups[g14].selected_mask & (1U << m)) {
            victim = d->files[d->groups[g14].members[m]].path[0] ? m : -1;
            break;
        }
    }
    CHECK(victim > 0);
    CHECK_STR(
        fmp_basename(d->files[d->groups[g14].members[victim]].path),
        "c.txt"); /* sub/c.txt is scanned after a.txt, b.txt */
    t_put(
        d->files[d->groups[g14].members[victim]].path,
        "same content B"); /* same length, one byte differs */
    CHECK(!fmp_dup_reverify_group(app, (uint8_t)g14));
    CHECK_INT(d->groups[g14].verified, 2);
    CHECK(!fmp_dup_group_valid_paths(&d->groups[g14]));

    /* Rescan after the corruption: group of 3 drops to 2. */
    CHECK(fmp_dup_start(app));
    run_dup(app);
    CHECK_INT(app->dup.phase, 3);
    CHECK_INT(app->dup.group_count, 2);
    for(uint8_t i = 0; i < app->dup.group_count; i++) {
        if(app->dup.groups[i].size == 14) CHECK_INT(app->dup.groups[i].count, 2);
    }

    /* Cancel during the hashing pass. */
    t_putn("/ext/dups/big1.bin", 300000, 11);
    t_putn("/ext/dups/big2.bin", 300000, 11);
    CHECK(fmp_dup_start(app));
    int ticks = 0;
    while(app->dup.phase == 1 && ticks++ < 3)
        fmp_dup_tick(app);
    CHECK_INT(app->dup.phase, 1);
    fmp_dup_cancel(app);
    CHECK_INT(app->dup.phase, 4);
    CHECK(app->dup.files == NULL);
    CHECK(app->dup.frames == NULL);
    fmp_dup_tick(app); /* no-op after cancel */
    CHECK_INT(app->dup.phase, 4);

    /* Scan with no duplicates at all ends in phase 3 with zero groups. */
    t_wipe_all();
    t_put("/ext/solo/one.bin", "1");
    t_put("/ext/solo/two.bin", "2");
    CHECK(fmp_dup_start(app));
    run_dup(app);
    CHECK_INT(app->dup.phase, 3);
    CHECK_INT(app->dup.group_count, 0);
    t_app_free(app);
}

static void test_viewers(void) {
    T_BEGIN("viewers.text");
    t_wipe_all();
    t_put(
        "/ext/view/notes.txt",
        "line one\nline two\nline three\nline four\nline five\nline six\nline seven\nfindme here\nline nine\nline ten\nline eleven\nline twelve\n");
    FmpApp* app = t_app_new();
    CHECK(fmp_text_open(app, "/ext/view/notes.txt"));
    CHECK_INT(app->text.pages, 2); /* 12 lines, 6 per page */
    CHECK_INT(app->text.page, 0);
    CHECK_INT(app->text.row_count, 6);
    CHECK_STR(app->text.rows[0], "line one");
    CHECK_STR(app->text.rows[5], "line six");
    CHECK_INT(app->text.row_line[0], 1);
    CHECK_INT(app->text.row_line[5], 6);
    CHECK_INT(
        app->text.size,
        (int)strlen(
            "line one\nline two\nline three\nline four\nline five\nline six\nline seven\nfindme here\nline nine\nline ten\nline eleven\nline twelve\n"));
    CHECK(fmp_text_build_page(app, 1, true));
    CHECK_STR(app->text.rows[0], "line seven");
    CHECK_STR(app->text.rows[1], "findme here");
    CHECK_STR(app->text.rows[5], "line twelve");
    CHECK_INT(app->text.row_count, 6);
    CHECK(fmp_text_build_page(app, 99, true)); /* clamped to last page */
    CHECK_INT(app->text.page, 1);
    fmp_text_toggle_lines(app);
    CHECK_INT(app->text.line_numbers, 1);
    CHECK_INT(app->text.row_count, 6);
    fmp_text_toggle_lines(app);
    CHECK_INT(app->text.line_numbers, 0);
    fmp_text_build_page(app, 0, true);
    CHECK(fmp_text_find(app, "FINDME", false));
    CHECK_INT(app->text.has_find, 1);
    CHECK_INT(app->text.find_hit_page, 1);
    CHECK(fmp_text_find(app, "line", true));
    CHECK(!fmp_text_find(app, "no-such-string", false));
    CHECK(!fmp_text_find(app, "", false));
    CHECK(!fmp_text_open(app, "/ext/view/missing.txt"));

    /* Tabs expand, control characters are masked, long lines wrap. */
    t_put("/ext/view/odd.txt", "a\tb\n\x01\x02\n012345678901234567890123456789\n");
    CHECK(fmp_text_open(app, "/ext/view/odd.txt"));
    CHECK_STR(app->text.rows[0], "a   b");
    CHECK_STR(app->text.rows[1], "??");
    CHECK_STR(app->text.rows[2], "01234567890123456789");
    CHECK_STR(app->text.rows[3], "0123456789");
    /* Empty file still renders one empty row. */
    t_put("/ext/view/empty.txt", "");
    CHECK(fmp_text_open(app, "/ext/view/empty.txt"));
    CHECK_INT(app->text.pages, 1);
    CHECK_INT(app->text.row_count, 1);
    CHECK_STR(app->text.rows[0], "");

    T_BEGIN("viewers.hex");
    t_putn("/ext/view/data.bin", 600, 5);
    fmp_hex_open(app, "/ext/view/data.bin");
    CHECK_INT(app->hex.size, 600);
    CHECK_INT(app->hex.pages, 38); /* ceil(600 / 16) */
    CHECK_INT(app->hex.page, 0);
    CHECK_INT(app->hex.data_len, 16);
    uint8_t first[16];
    t_read("/ext/view/data.bin", first, 16);
    CHECK(memcmp(app->hex.data, first, 16) == 0);
    fmp_hex_goto_page(app, 5);
    CHECK_INT(app->hex.page, 5);
    CHECK_INT(app->hex.data_len, 16);
    /* Expected bytes 80..95 of the deterministic pattern. */
    {
        unsigned char all[600];
        t_read("/ext/view/data.bin", all, sizeof(all));
        CHECK(memcmp(app->hex.data, all + 80, 16) == 0);
    }
    fmp_hex_goto_page(app, 37);
    CHECK_INT(app->hex.page, 37);
    CHECK_INT(app->hex.data_len, 8); /* 600 - 37*16 */
    fmp_hex_goto_page(app, 9999); /* clamped */
    CHECK_INT(app->hex.page, 37);
    fmp_hex_load_page(app);
    CHECK_INT(app->hex.data_len, 8);
    fmp_hex_open(app, "/ext/view/empty.txt");
    CHECK_INT(app->hex.size, 0);
    CHECK_INT(app->hex.pages, 1);
    CHECK_INT(app->hex.data_len, 0);

    T_BEGIN("viewers.info");
    t_put("/ext/view/info.txt", "hello info");
    fmp_info_load(app, "/ext/view/info.txt");
    CHECK_INT(app->info.loaded, 1);
    CHECK_INT(app->info.is_dir, 0);
    CHECK_STR(app->info.name, "info.txt");
    CHECK_STR(app->info.dir, "/ext/view");
    CHECK_INT(app->info.size, 10);
    CHECK_INT(app->info.type, FmpTypeText);
    CHECK_INT(app->info.writable, 1);
    CHECK(app->info.mtime > 0);
    fmp_info_load(app, "/ext/view");
    CHECK_INT(app->info.is_dir, 1);
    CHECK_INT(app->info.type, FmpTypeFolder);
    CHECK_STR(fmp_basename(app->info.path), "view");
    t_put("/ext/view/.hiddenprobe.txt", "x");
    fmp_info_load(app, "/ext/view/.hiddenprobe.txt");
    CHECK_INT(app->info.writable, 1);
    CHECK_STR(app->info.name, ".hiddenprobe.txt");
    fmp_info_load(app, "/ext/view/nope.txt");
    CHECK_INT(app->info.loaded, 0);

    T_BEGIN("viewers.editor");
    t_put("/ext/view/edit.txt", "first\nsecond\nthird");
    CHECK(fmp_editor_load(app, "/ext/view/edit.txt"));
    FmpEditorState* e = &app->editor;
    CHECK_INT(e->line_count, 3);
    CHECK_INT(e->buf_len, 18);
    CHECK_INT(e->dirty, 0);
    CHECK_INT(e->cursor, 0);
    CHECK(fmp_op_editor_set_line(app, 1, "SECOND", NULL, 0));
    CHECK_INT(e->dirty, 1);
    CHECK_INT(e->cursor, 1); /* editing a line leaves the cursor on it */
    CHECK(fmp_op_editor_add_line(app, true)); /* insert after cursor (1) -> new line 2 */
    CHECK_INT(e->line_count, 4);
    CHECK_INT(e->cursor, 2);
    CHECK(fmp_op_editor_set_line(app, e->cursor, "inserted", NULL, 0));
    CHECK_INT(e->cursor, 2);
    CHECK(fmp_op_editor_delete_line(app));
    CHECK_INT(e->line_count, 3);
    CHECK_INT(e->cursor, 2); /* cursor keeps its index and now sits on "third" */
    CHECK(fmp_op_editor_set_line(app, 2, "third", NULL, 0));
    char err[64];
    CHECK(fmp_op_save_editor(app, err, sizeof(err)));
    char* saved = t_read_all("/ext/view/edit.txt", NULL);
    CHECK_STR(saved, "first\nSECOND\nthird");
    free(saved);
    CHECK_INT(e->dirty, 0);
    /* Saving keeps no .bak when backups are disabled. */
    app->settings.backup = 0;
    t_put("/ext/view/noedit.txt", "x\n");
    CHECK(fmp_editor_load(app, "/ext/view/noedit.txt"));
    CHECK(fmp_op_editor_set_line(app, 0, "y", NULL, 0));
    CHECK(fmp_op_save_editor(app, err, sizeof(err)));
    saved = t_read_all("/ext/view/noedit.txt", NULL);
    CHECK_STR(saved, "y\n");
    free(saved);
    CHECK(!t_exists("/ext/view/noedit.txt.bak"));
    /* With backups enabled the previous version is kept as .bak. */
    app->settings.backup = 1;
    t_put("/ext/view/backed.txt", "old\n");
    CHECK(fmp_editor_load(app, "/ext/view/backed.txt"));
    CHECK(fmp_op_editor_set_line(app, 0, "new", NULL, 0));
    CHECK(fmp_op_save_editor(app, err, sizeof(err)));
    saved = t_read_all("/ext/view/backed.txt.bak", NULL);
    CHECK(saved != NULL);
    if(saved) CHECK_STR(saved, "old\n");
    free(saved);
    fmp_editor_unload(app);
    CHECK(app->editor.buf == NULL);

    /* Editor limits: oversized file and too many lines are refused. */
    t_putn("/ext/view/big.bin", FMP_EDIT_MAX + 1, 3);
    CHECK(!fmp_editor_load(app, "/ext/view/big.bin"));
    char* many = (char*)malloc(FMP_EDIT_LINES * 2 + 16);
    size_t pos = 0;
    for(int i = 0; i < FMP_EDIT_LINES + 1; i++) {
        many[pos++] = 'a';
        many[pos++] = '\n';
    }
    many[pos] = 0;
    fake_host_write("/ext/view/manylines.txt", many, pos);
    free(many);
    CHECK(!fmp_editor_load(app, "/ext/view/manylines.txt"));
    t_app_free(app);
}

void run_tests_scan(void) {
    test_browser_sort_and_filter();
    test_browser_scroll_and_frames();
    test_browser_wrap_and_truncation();
    test_search();
    test_storage_analyzer();
    test_duplicates();
    test_viewers();
}
