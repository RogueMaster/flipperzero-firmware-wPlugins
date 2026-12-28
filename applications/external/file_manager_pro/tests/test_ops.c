/* Tests for file operations, the conflict-aware job engine, recycle bin,
 * duplicate cleanup and editor saving (fmp_ops.c). */
#include "test_common.h"

#include <stdlib.h>
#include <string.h>

/* ---- helpers ------------------------------------------------------------ */

static int run_job(FmpApp* app) {
    int n = 0;
    while(app->job.state == FmpJobRunning && n < 500000) {
        fmp_job_tick(app);
        n++;
    }
    return n;
}

static bool
    job_with(FmpApp* app, FmpJobKind kind, const char* dest, const char* a, const char* b) {
    FmpPathList l;
    fmp_list_init(&l, FMP_JOB_ROOTS_MAX);
    if(a) fmp_list_push(&l, a);
    if(b) fmp_list_push(&l, b);
    bool ok = fmp_job_start(app, kind, dest, &l, FmpScreenBrowse, true);
    fmp_list_free(&l);
    return ok;
}

static void conflict(FmpApp* app, int choice, bool apply_all) {
    FmpConflictReply r = {.choice = (uint8_t)choice, .apply_all = apply_all};
    fmp_job_conflict_reply(app, r);
}

static bool content_is(const char* path, const char* expected) {
    char* s = t_read_all(path, NULL);
    bool ok = s && strcmp(s, expected) == 0;
    free(s);
    return ok;
}

static int bin_index(FmpApp* app, const char* original) {
    fmp_recycle_load(app);
    for(uint16_t i = 0; i < app->recycle.count; i++) {
        if(strcmp(app->recycle.items[i].original, original) == 0) return (int)i;
    }
    return -1;
}

/* ---- tests -------------------------------------------------------------- */

static void test_hash(void) {
    T_BEGIN("ops.hash");
    uint64_t h = 14695981039346656037ULL;
    CHECK(h == 1469598103934665603ULL * 10ULL + 7ULL); /* FNV offset basis */
    CHECK(fmp_hash_update(h, (const uint8_t*)"", 0) == h);
    CHECK(fmp_hash_update(h, (const uint8_t*)"a", 1) == 0xaf63dc4c8601ec8cULL);
    CHECK(fmp_hash_update(h, (const uint8_t*)"foobar", 6) == 0x85944171f73967e8ULL);
    /* Feeding in two chunks equals feeding at once. */
    uint64_t once = fmp_hash_update(h, (const uint8_t*)"hello world", 11);
    uint64_t twice = fmp_hash_update(
        fmp_hash_update(h, (const uint8_t*)"hello ", 6), (const uint8_t*)"world", 5);
    CHECK(once == twice);
    CHECK(fmp_hash_update(h, (const uint8_t*)"hello worle", 11) != once);
}

static void test_create(void) {
    T_BEGIN("ops.create");
    t_wipe_all();
    t_dir("/ext/w");
    t_dir("/ext/apps");
    t_dir("/ext/.file_manager_pro");
    t_dir("/ext/.fseventsd");
    FmpApp* app = t_app_new();
    char err[96];

    err[0] = 0;
    CHECK(fmp_op_create(app, true, "NewDir", "/ext/w", err, sizeof(err)));
    CHECK(t_is_dir("/ext/w/NewDir"));
    CHECK_STR(err, "");
    CHECK_INT(app->history_count, 1);
    CHECK_INT(app->history[0].type, 6);
    CHECK_INT(app->history[0].ok, 1);

    CHECK(fmp_op_create(app, false, "notes.txt", "/ext/w", err, sizeof(err)));
    CHECK(t_exists("/ext/w/notes.txt"));
    CHECK(t_is_dir("/ext/w/notes.txt") == false);
    CHECK(t_size("/ext/w/notes.txt") == 0);

    /* Existing name is refused, never overwritten. */
    CHECK(!fmp_op_create(app, true, "notes.txt", "/ext/w", err, sizeof(err)));
    CHECK_STR(err, "Name already in use");
    CHECK(t_is_dir("/ext/w/notes.txt") == false);

    /* Invalid names. */
    const char* bad_names[] = {
        "", ".", "..", "a/b", "a\\b", "a:b", "a*b", "a?b", "a\"b", "a<b", "a>b", "a|b", "trailing "};
    for(size_t i = 0; i < sizeof(bad_names) / sizeof(bad_names[0]); i++) {
        CHECK(!fmp_op_create(app, true, bad_names[i], "/ext/w", err, sizeof(err)));
        if(bad_names[i][0]) CHECK_STR(err, "Name has bad chars");
    }
    char longname[300];
    memset(longname, 'x', sizeof(longname) - 1);
    longname[sizeof(longname) - 1] = 0;
    CHECK(!fmp_op_create(app, false, longname, "/ext/w", err, sizeof(err)));
    CHECK(err[0] != 0);

    /* Leading/trailing whitespace is trimmed by the name validation rules? Must not create odd names. */
    CHECK(!fmp_op_create(app, true, " lead", "/ext/w", err, sizeof(err)));

    /* Protected and unwritable folders. */
    CHECK(!fmp_op_create(app, true, "x", "/ext/.file_manager_pro", err, sizeof(err)));
    CHECK_STR(err, "Folder not writable");
    CHECK(!fmp_op_create(app, true, "x", "/ext/missing", err, sizeof(err)));
    CHECK_STR(err, "Folder not writable");
    CHECK(!fmp_op_create(app, true, "x", "/int", err, sizeof(err)));
    CHECK(!fmp_op_create(app, true, "x", "/ext/../int", err, sizeof(err)));
    CHECK(!t_exists("/ext/.file_manager_pro/x"));
    CHECK(!t_exists("/ext/apps/x"));

    /* Creating a dotfile explicitly is allowed inside a writable folder. */
    CHECK(fmp_op_create(app, false, ".hidden", "/ext/w", err, sizeof(err)));
    CHECK(t_exists("/ext/w/.hidden"));
    /* Children of /ext/apps are writable. */
    CHECK(fmp_op_create(app, true, "sub", "/ext/apps", err, sizeof(err)));
    CHECK(t_is_dir("/ext/apps/sub"));
    CHECK(!fmp_path_writable("/ext/.fseventsd"));
    CHECK(!fmp_path_writable("/ext/.fseventsd/x"));
    CHECK(!fmp_path_writable("/ext/apps"));
    CHECK(fmp_path_writable("/ext/apps/new.fap"));
    CHECK(fmp_path_writable("/ext/apps/sub"));
    CHECK(fmp_path_writable("/ext/.file_manager_pro2"));
    t_app_free(app);
}

static void test_rename(void) {
    T_BEGIN("ops.rename");
    t_wipe_all();
    t_dir("/ext/rn");
    t_dir("/ext/apps");
    t_put("/ext/rn/a.txt", "AAA");
    t_put("/ext/rn/b.txt", "BBB");
    t_put("/ext/apps/tool.fap", "fap");
    FmpApp* app = t_app_new();
    char err[96];

    fmp_favorites_add(app, "/ext/rn/a.txt", "a.txt");
    fmp_recent_add(app, "/ext/rn/a.txt");
    FmpPathList l;
    fmp_list_init(&l, 8);
    fmp_list_push(&l, "/ext/rn/a.txt");
    CHECK(fmp_clip_set(app, &l, FmpClipCopy));
    fmp_list_free(&l);

    CHECK(fmp_op_rename(app, "/ext/rn/a.txt", "c.txt", false, err, sizeof(err)));
    CHECK(!t_exists("/ext/rn/a.txt"));
    CHECK(content_is("/ext/rn/c.txt", "AAA"));
    CHECK(content_is("/ext/rn/b.txt", "BBB"));
    CHECK_STR(app->favs[0].path, "/ext/rn/c.txt");
    CHECK_STR(app->recent[0].path, "/ext/rn/c.txt");
    CHECK_INT(app->clip_mode, FmpClipNone);
    CHECK_INT(app->history[0].type, 5);
    CHECK_INT(app->history[0].ok, 1);
    CHECK(!t_has_leftovers("/ext/rn", ".fmp-rename-old"));

    /* Existing destination, no overwrite: refused and both files survive. */
    CHECK(!fmp_op_rename(app, "/ext/rn/c.txt", "b.txt", false, err, sizeof(err)));
    CHECK_STR(err, "That name is taken");
    CHECK(content_is("/ext/rn/c.txt", "AAA"));
    CHECK(content_is("/ext/rn/b.txt", "BBB"));

    /* Overwrite: destination becomes source content, old destination is gone, no backup left. */
    CHECK(fmp_op_rename(app, "/ext/rn/c.txt", "b.txt", true, err, sizeof(err)));
    CHECK(!t_exists("/ext/rn/c.txt"));
    CHECK(content_is("/ext/rn/b.txt", "AAA"));
    CHECK(!t_has_leftovers("/ext/rn", ".fmp-rename-old"));
    CHECK_INT(t_count_entries("/ext/rn"), 1);

    /* Overwriting a folder with a folder merges nothing: old folder is replaced wholesale. */
    t_dir("/ext/rn/d1/sub");
    t_put("/ext/rn/d1/sub/old.txt", "old");
    t_dir("/ext/rn/d2");
    t_put("/ext/rn/d2/new.txt", "new");
    CHECK(fmp_op_rename(app, "/ext/rn/d2", "d1", true, err, sizeof(err)));
    CHECK(t_is_dir("/ext/rn/d1"));
    CHECK(t_exists("/ext/rn/d1/new.txt"));
    CHECK(!t_exists("/ext/rn/d1/sub/old.txt"));
    CHECK(!t_exists("/ext/rn/d2"));

    /* Refusals. */
    CHECK(!fmp_op_rename(app, "/ext/rn/b.txt", "b.txt", false, err, sizeof(err)));
    CHECK_STR(err, "Name is unchanged");
    CHECK(!fmp_op_rename(app, "/ext/rn/b.txt", "bad/name", false, err, sizeof(err)));
    CHECK_STR(err, "Name has bad chars");
    CHECK(!fmp_op_rename(app, "/ext/rn/b.txt", "..", false, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/ext/rn/missing.txt", "x.txt", false, err, sizeof(err)));
    CHECK_STR(err, "Cannot rename source");
    CHECK(!fmp_op_rename(app, "/ext/apps", "apps2", true, err, sizeof(err)));
    CHECK_STR(err, "Cannot rename source");
    /* The /ext/apps folder itself is protected, but apps inside it can be renamed. */
    CHECK(fmp_op_rename(app, "/ext/apps/tool.fap", "t2.fap", false, err, sizeof(err)));
    CHECK(t_exists("/ext/apps/t2.fap"));
    CHECK(!t_exists("/ext/apps/tool.fap"));
    /* The parent of a rename target is fixed, so "../" names cannot escape. */
    CHECK(!fmp_op_rename(app, "/ext/rn/b.txt", "../escaped.txt", false, err, sizeof(err)));
    CHECK(!t_exists("/ext/escaped.txt"));
    CHECK(content_is("/ext/rn/b.txt", "AAA"));
    t_app_free(app);
}

static void test_clipboard_and_selection(void) {
    T_BEGIN("ops.clipboard");
    t_wipe_all();
    t_dir("/ext/sel/dir");
    t_dir("/ext/apps");
    t_put("/ext/sel/a.txt", "aaaa");
    t_put("/ext/sel/b.md", "bbbbbb");
    t_putn("/ext/sel/c.bin", 20, 1);
    t_put("/ext/sel/dir/d.txt", "ddddd");
    t_put("/ext/sel/dir/e.txt", "eeeee");
    FmpApp* app = t_app_new();

    FmpPathList l;
    fmp_list_init(&l, FMP_JOB_ROOTS_MAX);
    fmp_list_push(&l, "/ext/sel/a.txt");
    fmp_list_push(&l, "/ext/sel/b.md");
    CHECK(fmp_clip_set(app, &l, FmpClipCopy));
    CHECK_INT(app->clip_mode, FmpClipCopy);
    CHECK_INT(app->clip.count, 2);
    CHECK(fmp_clip_is_source(app, "/ext/sel/a.txt"));
    CHECK(!fmp_clip_is_source(app, "/ext/sel/c.bin"));
    CHECK(fmp_clip_is_source(app, "/ext/sel/a.txt"));
    CHECK(!fmp_clip_is_source(app, "/ext/sel/a.txt ")); /* exact match only */
    CHECK(!fmp_clip_is_source(app, "/ext/sel"));

    /* Cut is refused when any source is protected and leaves the previous clipboard intact. */
    FmpPathList prot;
    fmp_list_init(&prot, FMP_JOB_ROOTS_MAX);
    fmp_list_push(&prot, "/ext/sel/a.txt");
    fmp_list_push(&prot, "/ext/apps");
    CHECK(!fmp_clip_set(app, &prot, FmpClipCut));
    CHECK_INT(app->clip_mode, FmpClipCopy);
    CHECK_INT(app->clip.count, 2);
    fmp_list_free(&prot);

    CHECK(fmp_clip_set(app, &l, FmpClipCut));
    CHECK_INT(app->clip_mode, FmpClipCut);
    CHECK_INT(app->clip.count, 2);

    FmpPathList empty;
    fmp_list_init(&empty, 8);
    CHECK(!fmp_clip_set(app, &empty, FmpClipCopy));
    CHECK(fmp_clip_is_source(app, "/ext/sel/a.txt")); /* unchanged */
    fmp_list_free(&empty);

    fmp_clip_clear(app);
    CHECK_INT(app->clip_mode, FmpClipNone);
    CHECK(!fmp_clip_is_source(app, "/ext/sel/a.txt"));
    CHECK_INT(app->clip.count, 0);
    fmp_list_free(&l);

    /* Selection toggling. */
    t_open_dir(app, "/ext/sel");
    CHECK_INT(app->browse.cache.count, 4);
    CHECK_INT(fmp_op_toggle_selection(app, "/ext/sel/a.txt"), 1);
    CHECK_INT(fmp_op_toggle_selection(app, "/ext/sel/b.md"), 2);
    CHECK(fmp_op_is_selected(app, "/ext/sel/a.txt"));
    CHECK_INT(fmp_op_toggle_selection(app, "/ext/sel/a.txt"), 1); /* toggle off */
    CHECK(!fmp_op_is_selected(app, "/ext/sel/a.txt"));
    CHECK_INT(fmp_op_toggle_selection(app, "/ext/sel/a.txt"), 2);
    CHECK_INT(
        fmp_op_toggle_selection(app, "/nope/x"), 2); /* invalid path ignored, count unchanged */
    CHECK(!fmp_op_is_selected(app, "/nope/x"));
    fmp_op_selection_clear(app);

    /* Select all / none / invert. */
    fmp_op_select_all(app, 0);
    CHECK_INT(app->selected.count, 4);
    uint16_t files = 0, dirs = 0;
    uint64_t bytes = fmp_op_selection_size(app, &files, &dirs);
    CHECK_INT(files, 3);
    CHECK_INT(dirs, 1);
    CHECK(bytes == 4 + 6 + 20 + 10);
    fmp_op_select_all(app, 1);
    CHECK_INT(app->selected.count, 0);
    fmp_op_toggle_selection(app, "/ext/sel/a.txt");
    fmp_op_select_all(app, 2); /* invert: a.txt removed, the other three added */
    CHECK_INT(app->selected.count, 3);
    CHECK(!fmp_op_is_selected(app, "/ext/sel/a.txt"));
    CHECK(fmp_op_is_selected(app, "/ext/sel/dir"));
    fmp_op_select_all(app, 1);

    /* Select by extension. */
    char err[64];
    CHECK(fmp_op_select_ext(app, "txt,md", err, sizeof(err)));
    CHECK_INT(app->selected.count, 2);
    CHECK(fmp_op_is_selected(app, "/ext/sel/a.txt"));
    CHECK(fmp_op_is_selected(app, "/ext/sel/b.md"));
    CHECK(!fmp_op_select_ext(app, "zzz", err, sizeof(err)));
    CHECK_STR(err, "No matching files");
    CHECK(!fmp_op_select_ext(app, "", err, sizeof(err)));
    CHECK_STR(err, "No extensions given");
    fmp_op_selection_clear(app);

    /* Adding the selection to favorites. */
    fmp_op_select_all(app, 0);
    uint8_t added = 0;
    CHECK(fmp_op_add_selected_to_favorites(app, &added));
    CHECK_INT(added, 4);
    CHECK_INT(app->fav_count, 4);
    CHECK(!fmp_op_add_selected_to_favorites(app, &added)); /* already present */
    CHECK_INT(added, 0);
    fmp_op_selection_clear(app);

    /* Protected entries are never bulk-selected. */
    t_dir("/ext/misc");
    t_open_dir(app, "/ext");
    fmp_op_select_all(app, 0);
    CHECK(!fmp_op_is_selected(app, "/ext/apps"));
    CHECK(fmp_op_is_selected(app, "/ext/misc"));
    CHECK(fmp_op_is_selected(app, "/ext/sel"));
    fmp_op_selection_clear(app);

    /* Selection is capped at FMP_SELECT_MAX. */
    t_dir("/ext/many");
    for(int i = 0; i < 70; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/many/f%02d.txt", i);
        t_put(p, "x");
    }
    t_open_dir(app, "/ext/many");
    fmp_op_select_all(app, 0);
    CHECK_INT(app->selected.count, FMP_SELECT_MAX);
    CHECK_INT(fmp_op_toggle_selection(app, "/ext/many/zzz-new.txt"), FMP_SELECT_MAX);
    fmp_op_selection_clear(app);
    t_app_free(app);
}

static void test_copy_basic(void) {
    T_BEGIN("ops.copy_file");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_put("/ext/src/a.txt", "hello world");
    FmpApp* app = t_app_new();

    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/a.txt", NULL));
    CHECK_INT(app->job.state, FmpJobRunning);
    CHECK_INT(app->job.root_count, 1);
    CHECK_INT(app->job.total_files, 1);
    CHECK(app->job.total_bytes == 11);
    int ticks = run_job(app);
    CHECK(ticks > 2);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 1);
    CHECK_INT(app->job.skipped, 0);
    CHECK(app->job.done_bytes == app->job.total_bytes);
    CHECK_STR(app->job.message, "Completed");
    CHECK(content_is("/ext/dst/a.txt", "hello world"));
    CHECK(content_is("/ext/src/a.txt", "hello world"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-replaced"));
    CHECK_INT(t_count_entries("/ext/dst"), 1);
    CHECK_INT(app->history_count, 1);
    CHECK_INT(app->history[0].type, 0);
    CHECK_INT(app->history[0].count, 1);
    CHECK_INT(app->history[0].ok, 1);
    char status[40];
    fmp_job_status_line(app, status, sizeof(status));
    CHECK_STR(status, "Copying 1/1");

    /* Multi-chunk binary file (bigger than one 4 KB copy chunk) survives byte-for-byte. */
    t_putn("/ext/src/big.bin", 25000, 42);
    unsigned char* want = (unsigned char*)malloc(25000);
    unsigned char* got = (unsigned char*)malloc(25000);
    t_read("/ext/src/big.bin", want, 25000);
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/big.bin", NULL));
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(t_size("/ext/dst/big.bin") == 25000);
    t_read("/ext/dst/big.bin", got, 25000);
    CHECK(memcmp(want, got, 25000) == 0);
    free(want);
    free(got);

    /* Empty file. */
    t_put("/ext/src/empty.txt", "");
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/empty.txt", NULL));
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(t_exists("/ext/dst/empty.txt"));
    CHECK(t_size("/ext/dst/empty.txt") == 0);

    /* Copy into the same folder as the source: conflict -> keep both. */
    CHECK(job_with(app, FmpJobCopy, "/ext/src", "/ext/src/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_INT(app->job.pending, 1);
    CHECK_STR(app->job.pending_dst, "/ext/src/a.txt");
    conflict(app, 1, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(content_is("/ext/src/a (1).txt", "hello world"));
    CHECK(content_is("/ext/src/a.txt", "hello world"));

    /* Bad destinations are reported as an error, not started. */
    CHECK(job_with(app, FmpJobCopy, "/ext/nope", "/ext/src/a.txt", NULL));
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_STR(app->job.message, "Target not writable");
    CHECK(job_with(app, FmpJobCopy, "/ext/.file_manager_pro", "/ext/src/a.txt", NULL));
    CHECK_INT(app->job.state, FmpJobError);
    t_app_free(app);
}

static void test_copy_conflicts(void) {
    T_BEGIN("ops.conflict_keep_both");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_put("/ext/src/a.txt", "NEW");
    t_put("/ext/dst/a.txt", "OLD");
    FmpApp* app = t_app_new();

    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/a.txt", NULL));
    int guard = 0;
    while(app->job.state == FmpJobRunning && guard++ < 1000)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_INT(app->job.pending, 1);
    CHECK_INT(app->job.done_files, 0);
    /* Reply validation: out-of-range choices are ignored. */
    FmpConflictReply bad = {.choice = 0, .apply_all = false};
    fmp_job_conflict_reply(app, bad);
    CHECK_INT(app->job.state, FmpJobConflict);
    bad.choice = 9;
    fmp_job_conflict_reply(app, bad);
    CHECK_INT(app->job.state, FmpJobConflict);

    conflict(app, 1, false); /* keep both */
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 1);
    CHECK_INT(app->job.skipped, 0);
    CHECK(content_is("/ext/dst/a.txt", "OLD")); /* existing file untouched */
    CHECK(content_is("/ext/dst/a (1).txt", "NEW"));
    CHECK(content_is("/ext/src/a.txt", "NEW"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK_INT(app->history[0].ok, 1);

    T_BEGIN("ops.conflict_skip");
    /* Keeping again from a second copy produces "a (2).txt". */
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/a.txt");
    conflict(app, 1, false);
    run_job(app);
    CHECK(content_is("/ext/dst/a (2).txt", "NEW"));
    CHECK(content_is("/ext/dst/a (1).txt", "NEW"));

    /* Skip leaves the destination untouched and counts as skipped. */
    t_put("/ext/dst/a.txt", "OLD2");
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 2, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.skipped, 1);
    CHECK_INT(app->job.done_files, 0);
    CHECK(content_is("/ext/dst/a.txt", "OLD2"));
    CHECK_INT(t_count_marker("/ext/dst", "a ("), 2); /* nothing new */
    CHECK_INT(app->history[0].type, 0);
    CHECK_INT(app->history[0].count, 0);
    CHECK_INT(app->history[0].ok, 1);

    T_BEGIN("ops.conflict_replace");
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 3, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 1);
    CHECK(content_is("/ext/dst/a.txt", "NEW"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-replaced"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK_INT(t_count_entries("/ext/dst"), 3); /* a.txt, a (1).txt, a (2).txt */

    T_BEGIN("ops.conflict_cancel");
    t_put("/ext/dst/a.txt", "KEEP-ME");
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 4, false);
    CHECK_INT(app->job.state, FmpJobCancelled);
    CHECK_STR(app->job.message, "Cancelled by user");
    CHECK(content_is("/ext/dst/a.txt", "KEEP-ME"));
    CHECK(content_is("/ext/src/a.txt", "NEW"));
    CHECK_INT(app->history[0].type, 0);
    CHECK_INT(app->history[0].ok, 0);
    t_app_free(app);
}

static void test_apply_all(void) {
    T_BEGIN("ops.apply_all_keep");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    const char* names[3] = {"f1.txt", "f2.txt", "f3.txt"};
    const char* fresh[3] = {"one", "two", "three"};
    const char* stale[3] = {"x", "y", "z"};
    for(int i = 0; i < 3; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/src/%s", names[i]);
        t_put(p, fresh[i]);
        snprintf(p, sizeof(p), "/ext/dst/%s", names[i]);
        t_put(p, stale[i]);
    }
    FmpApp* app = t_app_new();
    FmpPathList roots;
    fmp_list_init(&roots, 8);
    fmp_list_push(&roots, "/ext/src/f1.txt");
    fmp_list_push(&roots, "/ext/src/f2.txt");
    fmp_list_push(&roots, "/ext/src/f3.txt");

    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &roots, FmpScreenBrowse, true));
    CHECK_INT(app->job.total_files, 3);
    int conflicts = 0;
    while(app->job.state != FmpJobDone && conflicts < 10) {
        while(app->job.state == FmpJobRunning)
            fmp_job_tick(app);
        if(app->job.state != FmpJobConflict) break;
        conflicts++;
        conflict(app, 1, conflicts == 1); /* apply "keep both" to all */
    }
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(conflicts, 1);
    CHECK_INT(app->job.done_files, 3);
    CHECK_INT(app->job.skipped, 0);
    for(int i = 0; i < 3; i++) {
        char p[64], u[72];
        snprintf(p, sizeof(p), "/ext/dst/%s", names[i]);
        snprintf(u, sizeof(u), "/ext/dst/f%d (1).txt", i + 1);
        CHECK(content_is(p, stale[i]));
        CHECK(content_is(u, fresh[i]));
    }

    T_BEGIN("ops.apply_all_replace");
    for(int i = 0; i < 3; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/dst/f%d (1).txt", i + 1);
        storage_simply_remove(app->storage, p);
    }
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &roots, FmpScreenBrowse, true));
    conflicts = 0;
    while(app->job.state != FmpJobDone && conflicts < 10) {
        while(app->job.state == FmpJobRunning)
            fmp_job_tick(app);
        if(app->job.state != FmpJobConflict) break;
        conflicts++;
        conflict(app, 3, conflicts == 1); /* replace all */
    }
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(conflicts, 1);
    CHECK_INT(app->job.done_files, 3);
    for(int i = 0; i < 3; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/dst/%s", names[i]);
        CHECK(content_is(p, fresh[i]));
    }
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-replaced"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));

    T_BEGIN("ops.apply_all_skip");
    for(int i = 0; i < 3; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/dst/%s", names[i]);
        t_put(p, stale[i]);
    }
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &roots, FmpScreenBrowse, true));
    conflicts = 0;
    while(app->job.state != FmpJobDone && conflicts < 10) {
        while(app->job.state == FmpJobRunning)
            fmp_job_tick(app);
        if(app->job.state != FmpJobConflict) break;
        conflicts++;
        conflict(app, 2, conflicts == 1); /* skip all */
    }
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(conflicts, 1);
    CHECK_INT(app->job.done_files, 0);
    CHECK_INT(app->job.skipped, 3);
    for(int i = 0; i < 3; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/dst/%s", names[i]);
        CHECK(content_is(p, stale[i]));
    }
    CHECK_INT(t_count_marker("/ext/dst", " ("), 0);
    fmp_list_free(&roots);
    t_app_free(app);
}

static void test_copy_dirs(void) {
    T_BEGIN("ops.copy_dir_recursive");
    t_wipe_all();
    t_dir("/ext/tree/sub/deep");
    t_dir("/ext/tree/empty");
    t_dir("/ext/dst");
    t_put("/ext/tree/a.txt", "top");
    t_put("/ext/tree/sub/b.txt", "middle");
    t_put("/ext/tree/sub/deep/c.txt", "bottom");
    t_putn("/ext/tree/sub/data.bin", 9000, 3);
    FmpApp* app = t_app_new();

    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/tree", NULL));
    CHECK_INT(app->job.total_files, 4);
    CHECK(app->job.total_bytes == 3 + 6 + 6 + 9000);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 4);
    CHECK(t_is_dir("/ext/dst/tree"));
    CHECK(t_is_dir("/ext/dst/tree/empty"));
    CHECK(content_is("/ext/dst/tree/a.txt", "top"));
    CHECK(content_is("/ext/dst/tree/sub/b.txt", "middle"));
    CHECK(content_is("/ext/dst/tree/sub/deep/c.txt", "bottom"));
    CHECK(t_size("/ext/dst/tree/sub/data.bin") == 9000);
    CHECK(t_is_dir("/ext/src") == false);
    CHECK(t_exists("/ext/tree/sub/deep/c.txt"));
    CHECK(!t_has_leftovers("/ext/dst/tree", ".fmp-part"));
    CHECK(!t_has_leftovers("/ext/dst/tree/sub/deep", ".fmp-part"));
    CHECK_INT(app->history[0].count, 4);

    /* Copying a folder into itself (or a descendant) is refused up front. */
    CHECK(job_with(app, FmpJobCopy, "/ext/tree/sub", "/ext/tree", NULL));
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_INT(app->job.root_count, 0);
    CHECK_STR(app->job.message, "Nothing processed");
    CHECK(!t_exists("/ext/tree/sub/tree"));

    /* Copying a folder into its own parent: conflict on the root folder. */
    CHECK(job_with(app, FmpJobCopy, "/ext", "/ext/tree", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_INT(app->job.pending, 2);
    CHECK_INT(app->job.pending_is_root, 1);
    CHECK_STR(app->job.pending_dst, "/ext/tree");
    conflict(app, 1, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(content_is("/ext/tree (1)/a.txt", "top"));
    CHECK(content_is("/ext/tree (1)/sub/deep/c.txt", "bottom"));
    CHECK(content_is("/ext/tree/a.txt", "top"));

    /* Folder replace merges: new and changed files land, unrelated files survive. */
    T_BEGIN("ops.copy_dir_merge_replace");
    t_wipe_all();
    t_dir("/ext/tree/sub");
    t_dir("/ext/t2/tree/sub");
    t_put("/ext/tree/a.txt", "TOP-NEW");
    t_put("/ext/tree/added.txt", "added");
    t_put("/ext/tree/sub/b.txt", "NEW-B");
    t_put("/ext/t2/tree/a.txt", "OLD-A");
    t_put("/ext/t2/tree/keep.me", "keep");
    t_put("/ext/t2/tree/sub/b.txt", "OLD-B");
    CHECK(job_with(app, FmpJobCopy, "/ext/t2", "/ext/tree", NULL));
    int guard = 0, conflicts = 0;
    while(app->job.state != FmpJobDone && guard++ < 10000) {
        while(app->job.state == FmpJobRunning)
            fmp_job_tick(app);
        if(app->job.state != FmpJobConflict) break;
        int is_root_conflict = (app->job.pending_is_root != 0);
        conflicts++;
        conflict(
            app, 3, !is_root_conflict); /* merge the folders; replace the file clashes inside */
    }
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(conflicts, 2); /* the root folder, then a.txt where "apply to all" was chosen;
                                the sub folder and sub/b.txt are replaced without asking again */
    CHECK(content_is("/ext/t2/tree/a.txt", "TOP-NEW"));
    CHECK(content_is("/ext/t2/tree/added.txt", "added"));
    CHECK(content_is("/ext/t2/tree/keep.me", "keep"));
    CHECK(content_is("/ext/t2/tree/sub/b.txt", "NEW-B"));
    CHECK(content_is("/ext/tree/a.txt", "TOP-NEW")); /* source untouched */
    CHECK(!t_has_leftovers("/ext/t2/tree", ".fmp-replaced"));
    CHECK(!t_has_leftovers("/ext/t2/tree/sub", ".fmp-replaced"));
    CHECK(!t_has_leftovers("/ext/t2/tree", ".fmp-part"));
    CHECK_INT(app->job.done_files, 3);
    CHECK_INT(app->job.skipped, 0);
    t_app_free(app);
}

static void test_insufficient_space(void) {
    T_BEGIN("ops.insufficient_space");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_putn("/ext/src/big.bin", 20000, 9);
    FmpApp* app = t_app_new();

    /* Budget smaller than one 4 KB chunk: the very first write fails. */
    fake_storage_limit_writes(3000);
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/big.bin", NULL));
    run_job(app);
    int64_t written = fake_storage_bytes_written(); /* read before the budget is cleared */
    fake_storage_reset_write_limit();
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_STR(app->job.message, "Write failed (full?)");
    CHECK(!t_exists("/ext/dst/big.bin"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK_INT(t_count_entries("/ext/dst"), 0);
    CHECK(t_size("/ext/src/big.bin") == 20000);
    CHECK_INT(app->history[0].type, 0);
    CHECK_INT(app->history[0].ok, 0);
    CHECK(written == 3000); /* the partial chunk was written, then the short write was detected */

    /* Budget covers the first chunk but not the second: partial temp must be removed. */
    fake_storage_limit_writes(6000);
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/big.bin", NULL));
    run_job(app);
    fake_storage_reset_write_limit();
    CHECK_INT(app->job.state, FmpJobError);
    CHECK(!t_exists("/ext/dst/big.bin"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK_INT(t_count_entries("/ext/dst"), 0);
    CHECK(t_size("/ext/src/big.bin") == 20000);

    /* A successful retry afterwards works normally. */
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/big.bin", NULL));
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(t_size("/ext/dst/big.bin") == 20000);

    /* Replace that runs out of space: the original destination is restored. */
    T_BEGIN("ops.replace_failure_restores");
    t_put("/ext/dst/big.bin", "PRECIOUS-OLD");
    t_putn("/ext/src/new.bin", 12000, 21);
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/new.bin", NULL));
    fake_storage_reset_write_limit();
    /* Pre-create the conflicting destination under the name the source would get. */
    t_put("/ext/dst/new.bin", "PRECIOUS-OLD-2");
    /* Restart so the conflict is detected on the existing destination. */
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/new.bin", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    fake_storage_limit_writes(5000);
    conflict(app, 3, false);
    run_job(app);
    fake_storage_reset_write_limit();
    CHECK_INT(app->job.state, FmpJobError);
    CHECK(content_is("/ext/dst/new.bin", "PRECIOUS-OLD-2")); /* rolled back */
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-replaced"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK(content_is("/ext/src/new.bin", "") == false);
    CHECK(t_size("/ext/src/new.bin") == 12000);

    /* Cancelling mid-copy leaves no destination file or temp files. */
    T_BEGIN("ops.cancel_mid_copy");
    t_putn("/ext/src/cancel.bin", 20000, 31);
    CHECK(job_with(app, FmpJobCopy, "/ext/dst", "/ext/src/cancel.bin", NULL));
    for(int i = 0; i < 3; i++)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobRunning);
    fmp_job_cancel(app);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobCancelled);
    CHECK_STR(app->job.message, "Cancelled by user");
    CHECK(!t_exists("/ext/dst/cancel.bin"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK(t_size("/ext/src/cancel.bin") == 20000);
    CHECK(t_size("/ext/src/big.bin") == 20000);
    CHECK_INT(app->history[0].ok, 0);
    CHECK_INT(app->history[0].type, 0);
    t_app_free(app);
}

static void test_move(void) {
    T_BEGIN("ops.move_file");
    t_wipe_all();
    t_dir("/ext/mv");
    t_dir("/ext/mv2");
    t_put("/ext/mv/a.txt", "move me");
    FmpApp* app = t_app_new();

    CHECK(job_with(app, FmpJobMove, "/ext/mv2", "/ext/mv/a.txt", NULL));
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 1);
    CHECK(!t_exists("/ext/mv/a.txt"));
    CHECK(content_is("/ext/mv2/a.txt", "move me"));
    CHECK_INT(app->history[0].type, 1);
    CHECK_INT(app->history[0].count, 1);
    CHECK_INT(app->history[0].ok, 1);
    CHECK(!t_has_leftovers("/ext/mv2", ".fmp-part"));

    /* Moving a folder moves its whole tree. */
    t_dir("/ext/mvd/x");
    t_dir("/ext/mvd/y");
    t_put("/ext/mvd/x/1.txt", "one");
    t_put("/ext/mvd/y/2.txt", "two");
    CHECK(job_with(app, FmpJobMove, "/ext/mv2", "/ext/mvd", NULL));
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 2);
    CHECK(!t_exists("/ext/mvd"));
    CHECK(content_is("/ext/mv2/mvd/x/1.txt", "one"));
    CHECK(content_is("/ext/mv2/mvd/y/2.txt", "two"));

    /* Conflict + keep both: source is removed, copy gets a new name, old destination intact. */
    T_BEGIN("ops.move_conflicts");
    t_put("/ext/mv/a.txt", "newer");
    t_put("/ext/mv2/a.txt", "older");
    CHECK(job_with(app, FmpJobMove, "/ext/mv2", "/ext/mv/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 1, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(!t_exists("/ext/mv/a.txt"));
    CHECK(content_is("/ext/mv2/a.txt", "older"));
    CHECK(content_is("/ext/mv2/a (1).txt", "newer"));

    /* Conflict + skip: the source must be kept. */
    t_put("/ext/mv/a.txt", "skip-me");
    CHECK(job_with(app, FmpJobMove, "/ext/mv2", "/ext/mv/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 2, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.skipped, 1);
    CHECK_INT(app->job.done_files, 0);
    CHECK(content_is("/ext/mv/a.txt", "skip-me"));
    CHECK(content_is("/ext/mv2/a.txt", "older"));

    /* Conflict + cancel: source kept, destination kept. */
    CHECK(job_with(app, FmpJobMove, "/ext/mv2", "/ext/mv/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 4, false);
    CHECK_INT(app->job.state, FmpJobCancelled);
    CHECK(content_is("/ext/mv/a.txt", "skip-me"));
    CHECK(content_is("/ext/mv2/a.txt", "older"));

    /* Conflict + replace: destination takes new content, source file is removed. */
    CHECK(job_with(app, FmpJobMove, "/ext/mv2", "/ext/mv/a.txt", NULL));
    while(app->job.state == FmpJobRunning)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 3, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(!t_exists("/ext/mv/a.txt"));
    CHECK(content_is("/ext/mv2/a.txt", "skip-me"));
    CHECK(!t_has_leftovers("/ext/mv2", ".fmp-replaced"));

    /* Moving a folder onto an existing folder of the same name: replace = merge. */
    T_BEGIN("ops.move_dir_merge");
    t_dir("/ext/mm1/sub");
    t_dir("/ext/mm2/sub");
    t_put("/ext/mm1/sub/same.txt", "src-same");
    t_put("/ext/mm1/sub/only.txt", "src-only");
    t_put("/ext/mm2/sub/same.txt", "dst-same");
    t_put("/ext/mm2/sub/stay.txt", "dst-stay");
    CHECK(job_with(app, FmpJobMove, "/ext/mm2", "/ext/mm1/sub", NULL));
    int guard = 0, conflicts = 0;
    while(app->job.state != FmpJobDone && guard++ < 5000) {
        while(app->job.state == FmpJobRunning)
            fmp_job_tick(app);
        if(app->job.state != FmpJobConflict) break;
        int is_inner = (app->job.pending_is_root == 0);
        conflict(app, 3, is_inner); /* replace/merge the folder, replace the conflicting file */
        conflicts++;
    }
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(conflicts, 2);
    CHECK(content_is("/ext/mm2/sub/same.txt", "src-same"));
    CHECK(content_is("/ext/mm2/sub/only.txt", "src-only"));
    CHECK(content_is("/ext/mm2/sub/stay.txt", "dst-stay"));
    CHECK(!t_exists("/ext/mm1/sub"));

    /* Move merge where the user skips the inner conflict: source folder must survive with its file. */
    t_dir("/ext/mm3/sub");
    t_put("/ext/mm3/sub/same.txt", "src-again");
    t_put("/ext/mm3/sub/extra.txt", "src-extra");
    CHECK(job_with(app, FmpJobMove, "/ext/mm2", "/ext/mm3/sub", NULL));
    guard = 0;
    conflicts = 0;
    while(app->job.state != FmpJobDone && guard++ < 5000) {
        while(app->job.state == FmpJobRunning)
            fmp_job_tick(app);
        if(app->job.state != FmpJobConflict) break;
        int is_inner = (app->job.pending_is_root == 0);
        conflict(app, is_inner ? 2 : 3, false); /* merge dirs, skip the one conflicting file */
        conflicts++;
    }
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(conflicts, 2);
    CHECK(content_is("/ext/mm2/sub/same.txt", "src-same"));
    CHECK(content_is("/ext/mm2/sub/extra.txt", "src-extra"));
    CHECK(content_is("/ext/mm3/sub/same.txt", "src-again")); /* skipped file kept in source */
    CHECK(!t_exists("/ext/mm3/sub/extra.txt")); /* moved file removed from source */
    t_app_free(app);
}

static void test_recycle_bin(void) {
    T_BEGIN("ops.trash_job");
    t_wipe_all();
    t_dir("/ext/tr/sub");
    t_put("/ext/tr/a.txt", "trash me");
    t_put("/ext/tr/sub/b.txt", "inner");
    FmpApp* app = t_app_new();
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 0);
    CHECK(app->recycle.loaded);

    CHECK(job_with(app, FmpJobTrash, "/ext", "/ext/tr/a.txt", "/ext/tr/sub"));
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 2);
    CHECK(!t_exists("/ext/tr/a.txt"));
    CHECK(!t_exists("/ext/tr/sub"));
    CHECK_INT(app->history[0].type, 2);
    CHECK_INT(app->history[0].count, 2);
    CHECK_INT(app->history[0].ok, 1);

    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 2);
    CHECK(app->recycle.total == 8 + 5);
    int ia = bin_index(app, "/ext/tr/a.txt");
    int is = bin_index(app, "/ext/tr/sub");
    CHECK(ia >= 0);
    CHECK(is >= 0);
    if(ia >= 0) {
        FmpBinItem* it = &app->recycle.items[ia];
        CHECK_INT(it->is_dir, 0);
        CHECK(it->size == 8);
        CHECK(it->when == 1766000000U);
        char p[320];
        snprintf(p, sizeof(p), "/ext/.file_manager_pro/recycle/%s/payload", it->entry);
        CHECK(content_is(p, "trash me"));
        snprintf(p, sizeof(p), "/ext/.file_manager_pro/recycle/%s/meta", it->entry);
        char* meta = t_read_all(p, NULL);
        CHECK(meta != NULL);
        if(meta) {
            CHECK(strncmp(meta, "/ext/tr/a.txt\n1766000000\n8\n0\n", 29) == 0);
            free(meta);
        }
    }
    if(is >= 0) {
        FmpBinItem* it = &app->recycle.items[is];
        CHECK_INT(it->is_dir, 1);
        CHECK(it->size == 5);
        char p[320];
        snprintf(p, sizeof(p), "/ext/.file_manager_pro/recycle/%s/payload/b.txt", it->entry);
        CHECK(content_is(p, "inner")); /* payload holds the recycled folder itself */
    }

    /* Restore plain: back at the original path, entry consumed. */
    T_BEGIN("ops.recycle_restore");
    char err[96];
    CHECK(fmp_op_restore_bin_item(app, (uint16_t)ia, 0, err, sizeof(err)));
    CHECK(content_is("/ext/tr/a.txt", "trash me"));
    CHECK_INT(app->recycle.count, 1);
    CHECK_INT(app->history[0].type, 4);
    CHECK_INT(app->history[0].ok, 1);
    CHECK(!t_has_leftovers("/ext/.file_manager_pro/recycle", ".tmp"));

    /* Restore onto an occupied path: plain fails, keep-both renames, replace overwrites. */
    t_dir("/ext/tr/sub");
    t_put("/ext/tr/sub/b.txt", "existing");
    is = bin_index(app, "/ext/tr/sub");
    CHECK(is >= 0);
    CHECK(!fmp_op_restore_bin_item(app, (uint16_t)is, 0, err, sizeof(err)));
    CHECK_STR(err, "Original path in use");
    CHECK_INT(app->recycle.count, 1);
    CHECK(fmp_op_restore_bin_item(app, (uint16_t)is, 1, err, sizeof(err)));
    CHECK_INT(app->recycle.count, 0);
    CHECK(content_is("/ext/tr/sub/b.txt", "existing"));
    CHECK(content_is("/ext/tr/sub (1)/b.txt", "inner"));

    /* Replace mode. */
    t_put("/ext/rp/x.txt", "fresh-src");
    CHECK(job_with(app, FmpJobTrash, "/ext", "/ext/rp/x.txt", NULL));
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(!t_exists("/ext/rp/x.txt"));
    t_put("/ext/rp/x.txt", "existing-dst");
    is = bin_index(app, "/ext/rp/x.txt");
    CHECK(is >= 0);
    if(is >= 0) {
        CHECK(fmp_op_restore_bin_item(app, (uint16_t)is, 2, err, sizeof(err)));
        CHECK(content_is("/ext/rp/x.txt", "fresh-src"));
        CHECK(!t_has_leftovers("/ext/rp", ".fmp-restore-old"));
        CHECK_INT(t_count_entries("/ext/rp"), 1);
    }

    /* Restoring to a folder that no longer exists fails cleanly and keeps the entry. */
    t_dir("/ext/rp/deep");
    t_put("/ext/rp/deep/y.txt", "y");
    CHECK(job_with(app, FmpJobTrash, "/ext", "/ext/rp/deep/y.txt", NULL));
    run_job(app);
    storage_simply_remove_recursive(app->storage, "/ext/rp/deep");
    is = bin_index(app, "/ext/rp/deep/y.txt");
    CHECK(is >= 0);
    if(is >= 0) {
        CHECK(!fmp_op_restore_bin_item(app, (uint16_t)is, 0, err, sizeof(err)));
        CHECK_STR(err, "Original folder gone");
        CHECK_INT(app->recycle.count, 1);
    }

    /* Out-of-range indexes and bad metadata. */
    CHECK(!fmp_op_restore_bin_item(app, 99, 0, err, sizeof(err)));
    CHECK(!fmp_op_delete_bin_item(app, 99, err, sizeof(err)));

    /* Restore all: conflicts are kept under a new name, untouched items go home. */
    T_BEGIN("ops.recycle_restore_all");
    t_wipe_all();
    t_dir("/ext/ra");
    t_put("/ext/ra/p.txt", "P");
    t_put("/ext/ra/q.txt", "Q");
    t_put("/ext/ra/r.txt", "R");
    CHECK(job_with(app, FmpJobTrash, "/ext", "/ext/ra/p.txt", "/ext/ra/q.txt"));
    run_job(app);
    CHECK(job_with(app, FmpJobTrash, "/ext", "/ext/ra/r.txt", NULL));
    run_job(app);
    t_put("/ext/ra/q.txt", "occupied");
    uint16_t kept = 0;
    CHECK_INT(fmp_op_restore_all(app, &kept, NULL), 3);
    CHECK_INT(kept, 1);
    CHECK_INT(app->recycle.count, 0);
    CHECK(content_is("/ext/ra/p.txt", "P"));
    CHECK(content_is("/ext/ra/q.txt", "occupied"));
    CHECK(content_is("/ext/ra/q (1).txt", "Q"));
    CHECK(content_is("/ext/ra/r.txt", "R"));

    /* Delete one entry forever, then empty the rest. */
    T_BEGIN("ops.recycle_delete_empty");
    t_put("/ext/rb/d1.txt", "1");
    t_put("/ext/rb/d2.txt", "2");
    t_put("/ext/rb/d3.txt", "3");
    CHECK(job_with(app, FmpJobTrash, "/ext", "/ext/rb/d1.txt", "/ext/rb/d2.txt"));
    run_job(app);
    CHECK(job_with(app, FmpJobTrash, "/ext", "/ext/rb/d3.txt", NULL));
    run_job(app);
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 3);
    char entry_copy[48];
    fmp_strlcpy(entry_copy, app->recycle.items[1].entry, sizeof(entry_copy));
    CHECK(fmp_op_delete_bin_item(app, 1, err, sizeof(err)));
    CHECK_INT(app->recycle.count, 2);
    CHECK_INT(app->history[0].type, 3);
    char entry_path[300];
    snprintf(entry_path, sizeof(entry_path), "/ext/.file_manager_pro/recycle/%s", entry_copy);
    CHECK(!t_exists(entry_path));
    uint16_t failed = 99;
    CHECK_INT(fmp_op_empty_bin(app, &failed), 2);
    CHECK_INT(failed, 0);
    CHECK_INT(app->recycle.count, 0);
    CHECK_INT(app->history[0].type, 8);
    CHECK_INT(app->history[0].count, 2);
    CHECK_INT(t_count_entries("/ext/.file_manager_pro/recycle"), 0);
    t_app_free(app);
}

static void test_delete_permanent(void) {
    T_BEGIN("ops.delete_permanent");
    t_wipe_all();
    t_dir("/ext/del/tree/a");
    t_dir("/ext/del/tree/b");
    t_put("/ext/del/tree/top.txt", "top");
    t_put("/ext/del/tree/a/1.txt", "1");
    t_put("/ext/del/tree/a/2.txt", "2");
    t_put("/ext/del/tree/b/3.txt", "3");
    t_put("/ext/del/single.txt", "single");
    t_dir("/ext/apps");
    t_put("/ext/apps/tool.fap", "fap");
    FmpApp* app = t_app_new();

    CHECK(job_with(app, FmpJobDelete, NULL, "/ext/del/tree", NULL));
    CHECK_INT(app->job.total_files, 4);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 4);
    CHECK(!t_exists("/ext/del/tree"));
    CHECK(t_is_dir("/ext/del"));
    CHECK_INT(app->history[0].type, 3);
    CHECK_INT(app->history[0].count, 4);
    CHECK_INT(app->history[0].ok, 1);
    /* Permanent delete never touches the recycle bin. */
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 0);

    /* Deleting several roots at once; missing roots are skipped silently. */
    CHECK(job_with(app, FmpJobDelete, NULL, "/ext/del/single.txt", "/ext/del/does-not-exist"));
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(!t_exists("/ext/del/single.txt"));

    /* Protected roots are refused before anything starts. */
    fmp_feedback(app, false);
    int vib = fake_vibro_count();
    CHECK(job_with(app, FmpJobDelete, NULL, "/ext/apps", NULL));
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_INT(app->job.root_count, 0);
    CHECK_STR(app->job.message, "Nothing processed");
    CHECK(t_exists("/ext/apps/tool.fap"));
    (void)vib;

    /* Path traversal in the roots list is ignored. */
    CHECK(job_with(app, FmpJobDelete, NULL, "/ext/../int", NULL));
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_INT(app->job.root_count, 0);
    t_app_free(app);
}

static void run_dup(FmpApp* app) {
    int guard = 0;
    while((app->dup.phase == 1 || app->dup.phase == 2) && guard++ < 400000)
        fmp_dup_tick(app);
}

static void test_dup_trash(void) {
    T_BEGIN("ops.dup_trash");
    t_wipe_all();
    t_dir("/ext/dups");
    t_put("/ext/dups/a.txt", "identical-content");
    t_put("/ext/dups/b.txt", "identical-content");
    t_put("/ext/dups/c.txt", "identical-content");
    FmpApp* app = t_app_new();

    CHECK(fmp_dup_start(app));
    run_dup(app);
    CHECK_INT(app->dup.phase, 3);
    CHECK_INT(app->dup.group_count, 1);
    CHECK_INT(app->dup.current_group, 0);
    FmpDupGroup* g = &app->dup.groups[0];
    CHECK_INT(g->count, 3);
    char* selected_paths[3] = {NULL, NULL, NULL};
    for(uint8_t i = 0, k = 0; i < 3; i++) {
        if(g->selected_mask & (1U << i))
            selected_paths[k++] = strdup(app->dup.files[g->members[i]].path);
    }
    CHECK(selected_paths[0] && selected_paths[1]);

    char err[96];
    /* All copies selected is refused. */
    uint16_t saved_mask = g->selected_mask;
    g->selected_mask = 0x7;
    CHECK(!fmp_op_dup_trash(app, true, err, sizeof(err)));
    CHECK_STR(err, "Keep one unselected");
    /* None selected is refused. */
    g->selected_mask = 0;
    CHECK(!fmp_op_dup_trash(app, true, err, sizeof(err)));
    CHECK_STR(err, "No copies selected");
    /* Corruption after scanning is caught by the byte-by-byte re-verification. */
    g->selected_mask = saved_mask;
    if(selected_paths[0]) t_put(selected_paths[0], "CORRUPTED-CONTENT");
    CHECK(!fmp_op_dup_trash(app, true, err, sizeof(err)));
    CHECK_STR(err, "Changed - scan again");
    CHECK_INT(app->dup.groups[0].verified, 2);
    /* Restore the byte, then delete permanently: one copy stays, two go. */
    if(selected_paths[0]) t_put(selected_paths[0], "identical-content");
    CHECK(fmp_op_dup_trash(app, true, err, sizeof(err)));
    CHECK_INT(t_count_entries("/ext/dups"), 1);
    const char* cand[3] = {"/ext/dups/a.txt", "/ext/dups/b.txt", "/ext/dups/c.txt"};
    const char* left = NULL;
    for(int i = 0; i < 3; i++) {
        if(t_exists(cand[i])) left = cand[i];
    }
    CHECK(left != NULL); /* exactly the unselected original copy survives */
    if(left) CHECK(content_is(left, "identical-content"));
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 0);
    CHECK_INT(app->history[0].type, 3);
    CHECK_INT(app->history[0].count, 2);
    CHECK_INT(g->selected_mask, 0);
    free(selected_paths[0]);
    free(selected_paths[1]);

    /* Trash instead of permanent delete: copies land in the recycle bin. */
    T_BEGIN("ops.dup_trash_recycle");
    t_wipe_all();
    t_dir("/ext/dups");
    t_put("/ext/dups/a.txt", "identical-content");
    t_put("/ext/dups/b.txt", "identical-content");
    t_put("/ext/dups/c.txt", "identical-content");
    CHECK(fmp_dup_start(app));
    run_dup(app);
    CHECK_INT(app->dup.phase, 3);
    CHECK(fmp_op_dup_trash(app, false, err, sizeof(err)));
    CHECK_INT(t_count_entries("/ext/dups"), 1);
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 2);
    CHECK_INT(app->history[0].type, 2);
    CHECK_INT(app->history[0].count, 2);
    /* Every recycled payload holds the full duplicate content. */
    for(uint16_t i = 0; i < app->recycle.count; i++) {
        char p[320];
        snprintf(
            p, sizeof(p), "/ext/.file_manager_pro/recycle/%s/payload", app->recycle.items[i].entry);
        CHECK(content_is(p, "identical-content"));
        CHECK(strncmp(app->recycle.items[i].original, "/ext/dups/", 10) == 0);
    }
    /* No group selected (current_group out of range) is refused. */
    app->dup.current_group = 5;
    CHECK(!fmp_op_dup_trash(app, true, err, sizeof(err)));
    CHECK_STR(err, "No group selected");
    t_app_free(app);
}

static void test_editor_save_failure(void) {
    T_BEGIN("ops.editor_save_failure");
    t_wipe_all();
    t_dir("/ext/ed");
    t_put("/ext/ed/x.txt", "original\n");
    FmpApp* app = t_app_new();
    char err[96];
    CHECK(fmp_editor_load(app, "/ext/ed/x.txt"));
    CHECK(fmp_op_editor_set_line(app, 0, "changed", err, sizeof(err)));
    fake_storage_limit_writes(3);
    CHECK(!fmp_op_save_editor(app, err, sizeof(err)));
    fake_storage_reset_write_limit();
    CHECK_STR(err, "Write failed (full?)");
    CHECK_INT(app->editor.dirty, 1);
    CHECK(content_is("/ext/ed/x.txt", "original\n"));
    CHECK(!t_has_leftovers("/ext/ed", ".fmp-edit-new"));
    CHECK(!t_has_leftovers("/ext/ed", ".fmp-edit-old"));
    CHECK_INT(t_count_entries("/ext/ed"), 1);
    /* Retry succeeds without a backup when disabled, and replaces the file. */
    app->settings.backup = 0;
    CHECK(fmp_op_save_editor(app, err, sizeof(err)));
    CHECK_INT(app->editor.dirty, 0);
    CHECK(content_is("/ext/ed/x.txt", "changed\n"));
    CHECK_INT(app->history[0].type, 7);
    CHECK(!t_has_leftovers("/ext/ed", ".fmp-edit"));
    fmp_editor_unload(app);
    t_app_free(app);
}

static void test_batch_trash_and_status(void) {
    T_BEGIN("ops.batch_trash");
    t_wipe_all();
    t_dir("/ext/b");
    t_put("/ext/b/one.txt", "1");
    t_put("/ext/b/two.txt", "2");
    t_put("/ext/b/three.txt", "3");
    FmpApp* app = t_app_new();
    t_open_dir(app, "/ext/b");
    fmp_op_toggle_selection(app, "/ext/b/one.txt");
    fmp_op_toggle_selection(app, "/ext/b/three.txt");
    CHECK(fmp_op_batch_trash(app));
    CHECK_INT(app->job.kind, FmpJobTrash);
    CHECK_INT(app->selected.count, 0); /* selection is cleared when the job starts */
    CHECK_INT(app->select_active, 0);
    char status[40];
    fmp_job_status_line(app, status, sizeof(status));
    CHECK_STR(status, "Recycling 0/2");
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(!t_exists("/ext/b/one.txt"));
    CHECK(!t_exists("/ext/b/three.txt"));
    CHECK(content_is("/ext/b/two.txt", "2"));
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 2);
    CHECK_STR(app->recycle.items[0].original, "/ext/b/three.txt"); /* newest first */

    /* With recycle disabled, batch trash performs permanent delete instead. */
    T_BEGIN("ops.batch_delete");
    app->settings.recycle = 0;
    fmp_op_toggle_selection(app, "/ext/b/two.txt");
    CHECK(fmp_op_batch_trash(app));
    CHECK_INT(app->job.kind, FmpJobDelete);
    CHECK_STR(status, "Recycling 0/2");
    fmp_job_status_line(app, status, sizeof(status));
    CHECK_STR(status, "Deleting 0/1");
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(!t_exists("/ext/b/two.txt"));
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 2); /* unchanged */

    /* Empty selection: nothing starts. */
    CHECK(!fmp_op_batch_trash(app));
    t_app_free(app);
}

void run_tests_ops(void) {
    test_hash();
    test_create();
    test_rename();
    test_clipboard_and_selection();
    test_copy_basic();
    test_copy_conflicts();
    test_apply_all();
    test_copy_dirs();
    test_insufficient_space();
    test_move();
    test_recycle_bin();
    test_delete_permanent();
    test_dup_trash();
    test_editor_save_failure();
    test_batch_trash_and_status();
}
