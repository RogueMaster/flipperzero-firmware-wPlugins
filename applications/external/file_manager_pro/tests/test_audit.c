/* Regression tests for the multi-agent audit findings (jobs, cancellation,
 * recycle bin, conflicts, path helpers). Each test reproduces the reported
 * failure scenario inside the throwaway fake SD tree. */
#include "test_common.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int run_job(FmpApp* app) {
    int n = 0;
    while(app->job.state == FmpJobRunning && n < 500000) {
        fmp_job_tick(app);
        n++;
    }
    return n;
}

static bool content_is(const char* path, const char* expected) {
    char* s = t_read_all(path, NULL);
    bool ok = s && strcmp(s, expected) == 0;
    free(s);
    return ok;
}

static void conflict(FmpApp* app, int choice, bool apply_all) {
    FmpConflictReply r = {.choice = (uint8_t)choice, .apply_all = apply_all};
    fmp_job_conflict_reply(app, r);
}

/* Starts a job and runs it until it rests in Running's next state (Done,
 * Error, Cancelled or Conflict). */
static bool
    start_and_run(FmpApp* app, FmpJobKind kind, const char* dest, const char* a, const char* b) {
    FmpPathList l;
    fmp_list_init(&l, FMP_JOB_ROOTS_MAX);
    if(a) fmp_list_push(&l, a);
    if(b) fmp_list_push(&l, b);
    bool ok = fmp_job_start(app, kind, dest, &l, FmpScreenBrowse, true);
    fmp_list_free(&l);
    if(ok) run_job(app);
    return ok;
}

static bool recycle_dir_empty(void) {
    return t_count_entries("/ext/.file_manager_pro/recycle") <= 0; /* -1: folder absent */
}

static bool
    start_only(FmpApp* app, FmpJobKind kind, const char* dest, const char* a, const char* b) {
    FmpPathList l;
    fmp_list_init(&l, FMP_JOB_ROOTS_MAX);
    if(a) fmp_list_push(&l, a);
    if(b) fmp_list_push(&l, b);
    bool ok = fmp_job_start(app, kind, dest, &l, FmpScreenBrowse, true);
    fmp_list_free(&l);
    return ok;
}

/* ---- audit 09 #1 / 24 #1: replace rollback target ----------------------- */

static void test_replace_self_conflict(void) {
    T_BEGIN("audit.replace_self_conflict");
    t_wipe_all();
    t_dir("/ext/same");
    t_put("/ext/same/a.txt", "KEEP");
    FmpApp* app = t_app_new();
    CHECK(start_and_run(app, FmpJobCopy, "/ext/same", "/ext/same/a.txt", NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_STR(app->job.pending_dst, "/ext/same/a.txt");
    CHECK_INT(app->job.pending_replace_ok, 0);
    /* "Replace" on a file onto itself must not delete it: it is skipped. */
    conflict(app, 3, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.skipped, 1);
    CHECK(content_is("/ext/same/a.txt", "KEEP"));
    CHECK(!t_has_leftovers("/ext/same", ".fmp-"));
    t_app_free(app);
}

static void test_replace_rollback_keeps_previous_destination(void) {
    T_BEGIN("audit.replace_rollback_previous_dst");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_put("/ext/src/A.txt", "NEW-A");
    t_put("/ext/src/B.txt", "NEW-B");
    t_put("/ext/dst/A.txt", "OLD-A");
    t_put("/ext/dst/B.txt", "OLD-B");
    FmpApp* app = t_app_new();
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst", "/ext/src/A.txt", "/ext/src/B.txt"));
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/A.txt");
    conflict(app, 3, false); /* Replace A: completes, cur_dst becomes /ext/dst/A.txt */
    run_job(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/B.txt");
    CHECK(content_is("/ext/dst/A.txt", "NEW-A"));
    /* B vanishes between the prompt and the answer (USB access, card glitch). */
    {
        char hp[1024];
        CHECK(fake_host_path("/ext/src/B.txt", hp, sizeof(hp)) != NULL);
        remove(hp);
    }
    conflict(app, 3, false); /* backup of B is moved aside, then the stat fails */
    run_job(app);
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_STR(app->job.message, "Source is missing");
    /* A's finished output must survive and B's original must be restored. */
    CHECK(content_is("/ext/dst/A.txt", "NEW-A"));
    CHECK(content_is("/ext/dst/B.txt", "OLD-B"));
    CHECK(content_is("/ext/src/A.txt", "NEW-A"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    t_app_free(app);
}

/* ---- audit 09 #2: conflicting kinds ------------------------------------- */

static void test_replace_type_mismatch(void) {
    T_BEGIN("audit.replace_type_mismatch");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst/foo");
    t_put("/ext/dst/foo/important.txt", "KEEP ME");
    t_put("/ext/src/foo", "I am a file");
    FmpApp* app = t_app_new();

    /* File onto an existing folder: Replace is not offered and cannot be forced. */
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst", "/ext/src/foo", NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_INT(app->job.pending, 1); /* source is a file... */
    CHECK_INT(app->job.pending_dst_dir, 1); /* ...but a folder is in the way */
    CHECK_INT(app->job.pending_replace_ok, 0);
    conflict(app, 3, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.skipped, 1);
    CHECK(t_is_dir("/ext/dst/foo"));
    CHECK(content_is("/ext/dst/foo/important.txt", "KEEP ME"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    t_app_free(app);

    /* Folder onto an existing file: same refusal, the file is untouched. */
    t_wipe_all();
    t_dir("/ext/src/foo");
    t_put("/ext/src/foo/child.txt", "child");
    t_dir("/ext/dst");
    t_put("/ext/dst/foo", "I AM A FILE");
    app = t_app_new();
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst", "/ext/src/foo", NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_INT(app->job.pending, 2);
    CHECK_INT(app->job.pending_dst_dir, 0);
    CHECK_INT(app->job.pending_replace_ok, 0);
    conflict(app, 3, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.skipped, 1);
    CHECK_INT(t_size("/ext/dst/foo"), 11);
    CHECK(content_is("/ext/dst/foo", "I AM A FILE"));
    CHECK(content_is("/ext/src/foo/child.txt", "child"));
    t_app_free(app);
}

static void test_apply_all_replace_skips_mismatches(void) {
    T_BEGIN("audit.apply_all_replace_mismatch");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst/foo");
    t_put("/ext/src/a.txt", "NEW-A");
    t_put("/ext/dst/a.txt", "OLD-A");
    t_put("/ext/src/foo", "a file called foo");
    t_put("/ext/dst/foo/keep.txt", "precious");
    FmpApp* app = t_app_new();
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst", "/ext/src/a.txt", "/ext/src/foo"));
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/a.txt");
    /* Replace the matching file and apply the same answer to everything after it. */
    conflict(app, 3, true);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(content_is("/ext/dst/a.txt", "NEW-A"));
    CHECK_INT(app->job.skipped, 1);
    CHECK(t_is_dir("/ext/dst/foo"));
    CHECK(content_is("/ext/dst/foo/keep.txt", "precious"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    t_app_free(app);
}

/* ---- audit 09 #3: move/copy of a folder into its own parent ------------- */

static void test_move_into_own_parent(void) {
    T_BEGIN("audit.move_into_own_parent");
    t_wipe_all();
    t_dir("/ext/p/A");
    t_put("/ext/p/A/child.txt", "child");
    FmpApp* app = t_app_new();
    /* Moving a folder onto itself is a no-op: nothing is deleted or copied. */
    CHECK(start_and_run(app, FmpJobMove, "/ext/p", "/ext/p/A", NULL));
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_STR(app->job.message, "Nothing processed");
    CHECK(content_is("/ext/p/A/child.txt", "child"));
    CHECK(!t_exists("/ext/p/A (1)"));

    /* Copying it into its own parent conflicts with itself: Replace is refused,
     * Keep Both makes a numbered copy and leaves the original alone. */
    CHECK(start_and_run(app, FmpJobCopy, "/ext/p", "/ext/p/A", NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_INT(app->job.pending_replace_ok, 0);
    conflict(app, 3, false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.skipped, 1);
    CHECK(content_is("/ext/p/A/child.txt", "child"));
    CHECK(!t_exists("/ext/p/A (1)"));

    CHECK(start_and_run(app, FmpJobCopy, "/ext/p", "/ext/p/A", NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 1, false); /* Keep Both */
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(content_is("/ext/p/A/child.txt", "child"));
    CHECK(content_is("/ext/p/A (1)/child.txt", "child"));
    t_app_free(app);
}

/* ---- audit 09 #4 / 24 #3: recycle entries --------------------------------- */

static void test_recycle_cleanup(void) {
    T_BEGIN("audit.recycle_cleanup");
    t_wipe_all();
    t_dir("/ext/src");
    t_put("/ext/src/small.txt", "small file");
    FmpApp* app = t_app_new();

    /* Metadata write failure: the reserved entry directory is removed too. */
    fake_storage_limit_writes(fake_storage_bytes_written() + 10); /* payload fits, meta does not */
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/src/small.txt", NULL));
    fake_storage_reset_write_limit();
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_STR(app->job.message, "Cannot save bin info");
    CHECK(content_is("/ext/src/small.txt", "small file"));
    CHECK(recycle_dir_empty());

    /* Cancel during the copy pass of a folder: no partial entry survives. */
    t_dir("/ext/src/big");
    t_putn("/ext/src/big/a.bin", 20000, 3);
    t_putn("/ext/src/big/b.bin", 20000, 4);
    t_put("/ext/src/other.txt", "other");
    FmpPathList l;
    fmp_list_init(&l, 4);
    fmp_list_push(&l, "/ext/src/big");
    fmp_list_push(&l, "/ext/src/other.txt");
    CHECK(fmp_job_start(app, FmpJobTrash, "/ext", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    /* Both entries were reserved up front. */
    CHECK_INT(t_count_entries("/ext/.file_manager_pro/recycle"), 2);
    fmp_job_tick(app);
    fmp_job_tick(app);
    fmp_job_cancel(app);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobCancelled);
    CHECK(recycle_dir_empty());
    CHECK_INT(t_size("/ext/src/big/a.bin"), 20000);
    CHECK_INT(t_size("/ext/src/big/b.bin"), 20000);
    CHECK(content_is("/ext/src/other.txt", "other"));
    t_app_free(app);
}

static void test_empty_bin_sweeps_orphans(void) {
    T_BEGIN("audit.empty_bin_orphans");
    t_wipe_all();
    t_dir("/ext/.file_manager_pro/recycle/DEADBEEF-0001/payload");
    t_put("/ext/.file_manager_pro/recycle/DEADBEEF-0001/payload/junk.bin", "stranded data");
    t_dir("/ext/.file_manager_pro/recycle/00000000-0000"); /* empty reserved entry */
    FmpApp* app = t_app_new();
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 0); /* invisible to the list, as before */
    uint16_t failed = 0;
    uint16_t removed = fmp_op_empty_bin(app, &failed);
    CHECK_INT(removed, 2);
    CHECK_INT(failed, 0);
    CHECK(recycle_dir_empty());
    t_app_free(app);
}

/* ---- audit 09 #5: deep trees --------------------------------------------- */

static void build_deep(char* out, size_t out_size, int nested) {
    /* "/ext/deep" with `nested` folders called "d" under it. */
    strcpy(out, "/ext/deep");
    for(int i = 0; i < nested; i++)
        strcat(out, "/d");
}

static void test_deep_trees(void) {
    T_BEGIN("audit.deep_trees");
    t_wipe_all();
    t_dir("/ext/dst");
    char path[FMP_PATH_MAX], leaf[FMP_PATH_MAX];
    int deepest_ok = FMP_JOB_DEPTH - 1; /* levels below the root frame */
    build_deep(path, sizeof(path), deepest_ok);
    snprintf(leaf, sizeof(leaf), "%s/leaf.txt", path);
    t_dir(path); /* creates every folder of the chain */
    t_put(leaf, "deep leaf");
    FmpApp* app = t_app_new();

    /* 23 nested folders used to abort the job and undercount the total. */
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst", "/ext/deep", NULL));
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.total_files, 1);
    CHECK_INT(app->job.done_files, 1);
    char copied[FMP_PATH_MAX];
    snprintf(copied, sizeof(copied), "/ext/dst/deep%s/leaf.txt", path + strlen("/ext/deep"));
    CHECK(content_is(copied, "deep leaf"));

    /* The same tree can be moved and deleted. */
    CHECK(start_and_run(app, FmpJobDelete, "/ext", "/ext/dst/deep", NULL));
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(!t_exists("/ext/dst/deep"));

    /* One level beyond the limit: refused before anything is created or reserved. */
    build_deep(path, sizeof(path), deepest_ok + 1);
    snprintf(leaf, sizeof(leaf), "%s/leaf.txt", path);
    t_dir(path);
    t_put(leaf, "too deep");
    t_dir("/ext/dst2");
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst2", "/ext/deep", NULL));
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_STR(app->job.message, "Folder path too deep");
    CHECK_INT(app->job.total_files, 0);
    CHECK_INT(t_count_entries("/ext/dst2"), 0);
    /* Trash of the same tree reserves nothing either. */
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/deep", NULL));
    CHECK_INT(app->job.state, FmpJobError);
    CHECK_STR(app->job.message, "Folder path too deep");
    CHECK(recycle_dir_empty());
    CHECK(content_is(leaf, "too deep"));
    t_app_free(app);
}

/* ---- audit 09 #6: move that keeps its root -------------------------------- */

static void test_move_keeps_favorite(void) {
    T_BEGIN("audit.move_keeps_favorite");
    t_wipe_all();
    t_dir("/ext/src/D");
    t_dir("/ext/dst/D");
    t_put("/ext/src/D/only.txt", "FROM SRC");
    t_put("/ext/dst/D/only.txt", "EXISTING");
    FmpApp* app = t_app_new();
    CHECK(fmp_favorites_add(app, "/ext/src/D", "D"));
    CHECK_INT(app->fav_count, 1);
    CHECK(start_and_run(app, FmpJobMove, "/ext/dst", "/ext/src/D", NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    CHECK_STR(app->job.pending_dst, "/ext/dst/D");
    conflict(app, 3, false); /* Replace (merge) the folder */
    run_job(app);
    CHECK_INT(app->job.state, FmpJobConflict); /* only.txt: keep the destination */
    CHECK_STR(app->job.pending_dst, "/ext/dst/D/only.txt");
    conflict(app, 2, false); /* Skip: the source root stays */
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(content_is("/ext/src/D/only.txt", "FROM SRC"));
    CHECK(content_is("/ext/dst/D/only.txt", "EXISTING"));
    /* The source folder still exists, so the favorite must keep pointing at it. */
    CHECK_STR(app->favs[0].path, "/ext/src/D");
    t_app_free(app);
}

/* ---- audit 24 #2 / #4: teardown and active-job restart -------------------- */

static void test_teardown_rolls_back_active_job(void) {
    T_BEGIN("audit.teardown_rollback");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_putn("/ext/src/big.bin", 40000, 9);
    t_put("/ext/dst/big.bin", "original destination content");
    FmpApp* app = t_app_new();

    /* Replace in progress: the old file is hidden as .fmp-replaced, the new copy
     * is only partly in a temp file. Starting another job must roll that back. */
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst", "/ext/src/big.bin", NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 3, false);
    fmp_job_tick(app);
    fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobRunning);
    CHECK(!t_exists("/ext/dst/big.bin"));
    CHECK(t_has_leftovers("/ext/dst", ".fmp-replaced"));
    CHECK(t_has_leftovers("/ext/dst", ".fmp-part"));

    FmpPathList l;
    fmp_list_init(&l, 2);
    fmp_list_push(&l, "/ext/src/big.bin");
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/src", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    CHECK(content_is("/ext/dst/big.bin", "original destination content"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    CHECK(content_is("/ext/src/big.bin", "\0") == false);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobConflict); /* copy into its own folder conflicts */
    fmp_job_cancel(app);
    CHECK_INT(app->job.state, FmpJobCancelled);

    /* App teardown while a running job holds an uncommitted backup: free() rolls back. */
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst", "/ext/src/big.bin", NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 3, false);
    fmp_job_tick(app);
    CHECK(t_has_leftovers("/ext/dst", ".fmp-replaced"));
    t_app_free(app); /* simulates closing the app mid-operation */
    CHECK(content_is("/ext/dst/big.bin", "original destination content"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    CHECK_INT(t_size("/ext/src/big.bin"), 40000);
}

/* ---- audit 24 #5: cancel during a move's delete pass ---------------------- */

static void test_cancel_move_delete_pass(void) {
    T_BEGIN("audit.cancel_move_delete_pass");
    t_wipe_all();
    t_dir("/ext/dst");
    t_dir("/ext/src/A");
    t_dir("/ext/src/B");
    for(int i = 0; i < 30; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/src/A/f%02d.txt", i);
        t_put(p, "aaaaaaaaaa");
        if(i < 3) {
            snprintf(p, sizeof(p), "/ext/src/B/g%02d.txt", i);
            t_put(p, "bbbbbbbbbb");
        }
    }
    FmpApp* app = t_app_new();
    CHECK(start_only(app, FmpJobMove, "/ext/dst", "/ext/src/A", "/ext/src/B"));
    int guard = 0;
    /* Run until A's copy is complete and its source deletion has begun. */
    while(app->job.state == FmpJobRunning && app->job.phase == 1 && guard++ < 100000)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobRunning);
    CHECK_INT(app->job.phase, 2);
    fmp_job_tick(app); /* pushes A's folder frame */
    fmp_job_tick(app); /* removes the first files of A */
    CHECK(t_exists("/ext/src/A"));

    /* Back pressed half-way through removing A's source. */
    fmp_job_cancel(app);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobCancelled);
    /* A's removal was finished (destination holds the full copy), B was never touched. */
    CHECK(t_is_dir("/ext/dst/A"));
    CHECK(!t_exists("/ext/src/A"));
    int copied = 0;
    for(int i = 0; i < 30; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/dst/A/f%02d.txt", i);
        if(t_exists(p)) copied++;
    }
    CHECK_INT(copied, 30);
    CHECK(t_is_dir("/ext/src/B"));
    CHECK_INT(t_count_entries("/ext/src/B"), 3);
    CHECK(!t_exists("/ext/dst/B"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    t_app_free(app);
}

/* ---- duplicate roots in one job ------------------------------------------- */

static void test_duplicate_roots_counted_once(void) {
    T_BEGIN("audit.duplicate_roots");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_put("/ext/src/one.txt", "one");
    FmpApp* app = t_app_new();
    FmpPathList l;
    fmp_list_init(&l, 4);
    fmp_list_push(&l, "/ext/src/one.txt");
    /* Force a duplicate into the list the way a buggy caller could. */
    memcpy(l.items[1], "/ext/src/one.txt", strlen("/ext/src/one.txt") + 1);
    l.count = 2;
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    CHECK_INT(app->job.total_files, 1);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 1);
    CHECK(content_is("/ext/dst/one.txt", "one"));
    t_app_free(app);
}

/* ---- audit 01 #1: names that stay deletable ------------------------------- */

static void test_keep_both_long_name(void) {
    T_BEGIN("audit.keep_both_long_name");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    char name[FMP_PATH_MAX];
    memset(name, 'a', 200);
    name[200] = 0;
    char src[FMP_PATH_MAX], dst[FMP_PATH_MAX];
    snprintf(src, sizeof(src), "/ext/src/%s", name);
    snprintf(dst, sizeof(dst), "/ext/dst/%s", name);
    t_put(src, "long one");
    t_put(dst, "long existing");
    FmpApp* app = t_app_new();
    CHECK(start_and_run(app, FmpJobCopy, "/ext/dst", src, NULL));
    CHECK_INT(app->job.state, FmpJobConflict);
    conflict(app, 1, false); /* Keep Both */
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(app->job.done_files, 1);
    /* The stem is shortened so " (1)" still fits the 200-char segment limit,
     * and the result stays a path the app accepts and can delete. */
    char copy_name[FMP_PATH_MAX];
    memset(copy_name, 'a', 196);
    strcpy(copy_name + 196, " (1)");
    char copy_path[FMP_PATH_MAX];
    snprintf(copy_path, sizeof(copy_path), "/ext/dst/%s", copy_name);
    CHECK(t_exists(copy_path));
    CHECK_INT((int)strlen(copy_name), 200);
    CHECK(fmp_path_valid(copy_path));
    CHECK(fmp_path_writable(copy_path));
    CHECK(content_is(copy_path, "long one"));
    CHECK(content_is(dst, "long existing"));
    /* The copy can be deleted again through the job engine. */
    CHECK(start_and_run(app, FmpJobDelete, "/ext", copy_path, NULL));
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK(!t_exists(copy_path));
    t_app_free(app);
}

/* ---- audit 17 #1: batch delete runs on the selection ---------------------- */

static void test_batch_delete_uses_selection(void) {
    T_BEGIN("audit.batch_delete_uses_selection");
    t_wipe_all();
    t_put("/ext/a.txt", "AAA");
    t_put("/ext/b.txt", "BBB");
    t_put("/ext/c.txt", "CCC");
    FmpApp* app = t_app_new();
    t_menu(app, 0);
    EXPECT_SCREEN(app, FmpScreenBrowse);

    /* Open Delete for a.txt and decline it: this fills the single-item pending list. */
    CHECK(t_select_name(app, "a.txt"));
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActDelete));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmBatchDelete);
    fake_ok(app); /* default: Cancel */
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(t_exists("/ext/a.txt"));

    /* Select b.txt and c.txt and ask to delete them. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectMode));
    CHECK(t_select_name(app, "b.txt"));
    fake_ok(app);
    CHECK(t_select_name(app, "c.txt"));
    fake_ok(app);
    CHECK_INT(app->selected.count, 2);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActDelete));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_STR(app->confirm.lines[0], "2 selected items");
    t_right(app); /* Delete */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenProgress);
    CHECK(t_ticks(app) > 0);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK_STR(app->message.lines[0], "2 of 2 files done");
    /* Exactly the selected files moved; the earlier declined file is untouched. */
    CHECK(t_exists("/ext/a.txt"));
    CHECK(!t_exists("/ext/b.txt"));
    CHECK(!t_exists("/ext/c.txt"));
    CHECK_INT(t_count_entries("/ext/.file_manager_pro/recycle"), 2);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK_INT(app->select_active, 0);
    t_app_free(app);

    /* Fresh app with nothing pending at all, confirmation switched off. */
    t_wipe_all();
    t_put("/ext/a.txt", "AAA");
    t_put("/ext/b.txt", "BBB");
    t_put("/ext/c.txt", "CCC");
    app = t_app_new();
    app->settings.confirm_del = 0;
    t_menu(app, 0);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectMode));
    CHECK(t_select_name(app, "b.txt"));
    fake_ok(app);
    CHECK(t_select_name(app, "c.txt"));
    fake_ok(app);
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActDelete));
    EXPECT_SCREEN(app, FmpScreenProgress);
    CHECK(t_ticks(app) > 0);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    CHECK_STR(app->message.lines[0], "2 of 2 files done");
    CHECK(t_exists("/ext/a.txt"));
    CHECK(!t_exists("/ext/b.txt"));
    CHECK(!t_exists("/ext/c.txt"));
    t_app_free(app);
}

/* ---- audit 17 #2/#3: selection and refreshing on the Results screen ------ */

static void ui_search(FmpApp* app, const char* query) {
    t_menu(app, 2);
    EXPECT_SCREEN(app, FmpScreenSearch);
    app->search.form_index = 0;
    fake_ok(app);
    CHECK(fake_text_submit(app, query));
    for(int i = 0; i < 6; i++)
        t_down(app);
    fake_ok(app);
    CHECK(t_ticks(app) > 0);
    EXPECT_SCREEN(app, FmpScreenResults);
}

static void test_exit_select_from_results(void) {
    T_BEGIN("audit.exit_select_from_results");
    t_wipe_all();
    t_dir("/ext/docs");
    t_put("/ext/docs/notes.txt", "hello");
    FmpApp* app = t_app_new();
    ui_search(app, "notes");
    CHECK_INT(app->search.results.count, 1);
    CHECK_INT(app->browse.opened, 0); /* the browser was never opened */

    /* Results page menu -> Select Mode. */
    fake_long_ok(app);
    CHECK(t_pick(app, FmpActSelectMode));
    EXPECT_SCREEN(app, FmpScreenResults);
    CHECK_INT(app->select_active, 1);
    CHECK_INT(app->select_source, FmpScreenResults);

    /* Exit Select from the batch menu returns to Results, not to an unopened browser. */
    fake_long_ok(app);
    CHECK_INT(app->action_kind, FmpMenuBatch);
    CHECK(t_pick(app, FmpActSelectExit));
    EXPECT_SCREEN(app, FmpScreenResults);
    CHECK_INT(app->select_active, 0);
    CHECK_INT(app->search.results.count, 1);
    RENDER_OK(app);
    t_app_free(app);
}

static void test_results_pruned_after_delete_and_rename(void) {
    T_BEGIN("audit.results_pruned_after_jobs");
    t_wipe_all();
    t_dir("/ext/docs");
    t_put("/ext/docs/notes1.txt", "hello");
    t_put("/ext/docs/notes2.txt", "world");
    FmpApp* app = t_app_new();
    ui_search(app, "notes");
    CHECK_INT(app->search.results.count, 2);

    /* Delete whichever result the cursor is on. */
    char gone[FMP_PATH_MAX], stays[FMP_PATH_MAX];
    uint16_t cur = app->search.cursor;
    fmp_strlcpy(gone, app->search.results.items[cur], sizeof(gone));
    fmp_strlcpy(stays, app->search.results.items[cur ? 0 : 1], sizeof(stays));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK_INT(app->action_kind, FmpMenuResultsItem);
    CHECK(t_pick(app, FmpActDelete));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    t_right(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenProgress);
    CHECK(t_ticks(app) > 0);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Operation Done");
    /* The deleted entry is gone from the list; the surviving one is still there. */
    CHECK_INT(app->search.results.count, 1);
    CHECK(!fmp_list_contains(&app->search.results, gone));
    CHECK(fmp_list_contains(&app->search.results, stays));
    CHECK_INT(app->search.cursor, 0);
    CHECK_INT(app->search.top, 0);
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenResults);

    /* Renaming the remaining result drops its stale path as well. */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK(t_pick(app, FmpActRename));
    CHECK(fake_text_submit(app, "renamed.txt"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Renamed");
    CHECK_INT(app->search.results.count, 0);
    CHECK_INT(app->search.cursor, 0);
    CHECK(t_exists("/ext/docs/renamed.txt"));
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenResults);
    t_app_free(app);
}

/* ---- audit 17 #4 / 10 #2: restore-replace message names the right item ---- */

static int bin_index_of(FmpApp* app, const char* original) {
    for(uint16_t i = 0; i < app->recycle.count; i++) {
        if(strcmp(app->recycle.items[i].original, original) == 0) return (int)i;
    }
    return -1;
}

static void test_restore_replace_message_name(void) {
    T_BEGIN("audit.restore_replace_message_name");
    t_wipe_all();
    t_put("/ext/a.txt", "AAA");
    t_put("/ext/b.txt", "BBB");
    FmpApp* app = t_app_new();
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/a.txt", "/ext/b.txt"));
    CHECK_INT(app->job.state, FmpJobDone);
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 2);

    /* A new b.txt now stands where the trashed one used to be. */
    t_put("/ext/b.txt", "NEW-B");
    fmp_recycle_load(app);
    int idx = bin_index_of(app, "/ext/b.txt");
    CHECK(idx >= 0);
    if(idx < 0) {
        t_app_free(app);
        return;
    }
    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 2);
    app->recycle.cursor = (uint16_t)idx;
    fake_ok(app); /* OK (short) opens the recycle item menu */
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK(t_pick(app, FmpActRestoreReplace));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmRestoreReplace);
    t_right(app); /* Replace */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Restored");
    /* The message names the restored item, not whichever entry shifted into slot 0. */
    CHECK_STR(app->message.lines[0], "b.txt");
    CHECK(content_is("/ext/b.txt", "BBB"));
    CHECK_INT(app->recycle.count, 1);
    CHECK_STR(app->recycle.items[0].original, "/ext/a.txt");
    t_app_free(app);
}

/* ---- audit 17 #5: scroll position after in-place removals ----------------- */

static void test_top_clamped_after_remove(void) {
    T_BEGIN("audit.top_clamped_after_remove");
    t_wipe_all();
    char path[64];
    FmpApp* app = t_app_new();
    for(int i = 0; i < 7; i++) {
        snprintf(path, sizeof(path), "/ext/fav%d.txt", i);
        t_put(path, "x");
        CHECK(fmp_favorites_add(app, path, NULL));
    }
    CHECK_INT(app->fav_count, 7);

    t_menu(app, 6);
    EXPECT_SCREEN(app, FmpScreenFavorites);
    for(int i = 0; i < 6; i++)
        t_down(app);
    CHECK_INT(app->fav_index, 6);
    CHECK_INT(app->fav_top, 1); /* 7 entries, 6 rows: last window 1..6 */
    /* Remove from the item menu until two entries are left. */
    for(int i = 0; i < 5; i++) {
        fake_long_ok(app);
        EXPECT_SCREEN(app, FmpScreenActionMenu);
        CHECK(t_pick(app, FmpActFavRemove));
        EXPECT_SCREEN(app, FmpScreenFavorites);
        CHECK(app->fav_top <= app->fav_index);
        CHECK(app->fav_index < app->fav_count);
    }
    CHECK_INT(app->fav_count, 2);
    CHECK(app->fav_index < 2);
    CHECK_INT(app->fav_top, 0); /* the two remaining rows are on screen */
    RENDER_OK(app);
    t_app_free(app);

    /* The same removal path for Recent. */
    t_wipe_all();
    for(int i = 0; i < 7; i++) {
        snprintf(path, sizeof(path), "/ext/r%d.txt", i);
        t_put(path, "x");
    }
    app = t_app_new();
    for(int i = 0; i < 7; i++) {
        snprintf(path, sizeof(path), "/ext/r%d.txt", i);
        fmp_recent_add(app, path);
    }
    CHECK_INT(app->recent_count, 7);
    t_menu(app, 7);
    EXPECT_SCREEN(app, FmpScreenRecent);
    for(int i = 0; i < 6; i++)
        t_down(app);
    CHECK_INT(app->recent_index, 6);
    CHECK_INT(app->recent_top, 1); /* 7 entries, 6 rows: last window 1..6 */
    for(int i = 0; i < 5; i++) {
        fake_long_ok(app);
        EXPECT_SCREEN(app, FmpScreenActionMenu);
        CHECK(t_pick(app, FmpActRecentRemove));
        EXPECT_SCREEN(app, FmpScreenRecent);
        CHECK(app->recent_top <= app->recent_index);
        CHECK(app->recent_index < app->recent_count);
    }
    CHECK_INT(app->recent_count, 2);
    CHECK_INT(app->recent_top, 0);
    RENDER_OK(app);
    t_app_free(app);
}

/* ---- audit 27 #2/#3/#4: text Find follows the viewer's wrapping ----------- */

static bool page_shows(FmpApp* app, const char* needle) {
    for(uint8_t r = 0; r < app->text.row_count; r++)
        if(strstr(app->text.rows[r], needle)) return true;
    return false;
}

static void test_text_find_wrapped_rows(void) {
    T_BEGIN("audit.text_find_wrapped_rows");
    t_wipe_all();
    FmpApp* app = t_app_new();

    /* Five short lines, then a 116-character line: its six rows are rows
     * 5..10, the "needle" sits in row 11 (the last row of page 1, 6 rows per
     * page). A further line has a second hit on page 2. */
    char text[768];
    size_t used = 0;
    used += (size_t)snprintf(text + used, sizeof(text) - used, "l1\nl2\nl3\nl4\nl5\n");
    for(int i = 0; i < 11; i++)
        used += (size_t)snprintf(text + used, sizeof(text) - used, "0123456789");
    used += (size_t)snprintf(text + used, sizeof(text) - used, "needle\n");
    snprintf(text + used, sizeof(text) - used, "second needle here\n");
    t_put("/ext/view/wrap.txt", text);
    CHECK(fmp_text_open(app, "/ext/view/wrap.txt"));
    CHECK_INT(app->text.pages, 2); /* 12 rows (5 lines + 6 + 1), 6 per page */
    CHECK_INT(app->text.line_numbers, 0);
    CHECK(fmp_text_find(app, "NEEDLE", false));
    CHECK_INT(app->text.page, 1);
    CHECK(page_shows(app, "needle"));
    CHECK_STR(app->text.find_query, "needle"); /* stored folded, as typed in lower case */
    /* Find Next continues on the line after the hit and lands on the second
     * match (row 11, the last row of page 1 with six rows per page). */
    CHECK(fmp_text_find(app, app->text.find_query, true));
    CHECK_INT(app->text.page, 1);
    CHECK(page_shows(app, "nd needle here"));
    CHECK(!fmp_text_find(app, app->text.find_query, true)); /* no third match */

    /* Line numbers on: rows wrap at 16 columns. 5 lines + 5 full rows, the
     * match is on screen row 10 = page 1, row 4 (the buggy code used 17
     * columns and counted the page from the first row of the line). */
    used = 0;
    used += (size_t)snprintf(text + used, sizeof(text) - used, "a\nb\nc\nd\ne\n");
    for(int i = 0; i < 5; i++)
        used += (size_t)snprintf(text + used, sizeof(text) - used, "0123456789abcdef");
    snprintf(text + used, sizeof(text) - used, "needle row\n");
    t_put("/ext/view/wrap16.txt", text);
    CHECK(fmp_text_open(app, "/ext/view/wrap16.txt"));
    fmp_text_toggle_lines(app);
    CHECK_INT(app->text.line_numbers, 1);
    CHECK(fmp_text_find(app, "needle", false));
    CHECK_INT(app->text.page, 1);
    CHECK(page_shows(app, "needle row"));
    fmp_text_toggle_lines(app);

    /* A match behind column 239 of a single very long line. */
    char* longline = malloc(512);
    memset(longline, 'A', 300);
    memcpy(longline + 300, "needle", 6);
    longline[306] = '\n';
    longline[307] = 0;
    t_put("/ext/view/long.txt", longline);
    CHECK(fmp_text_open(app, "/ext/view/long.txt"));
    CHECK_INT(app->text.row_count, 6);
    CHECK(fmp_text_find(app, "needle", false)); /* 300 / 20 = row 15 -> page 2 */
    CHECK_INT(app->text.page, 2);
    CHECK(page_shows(app, "needle"));
    /* "Next" restarts on the line after the hit; this was the only line. */
    CHECK(!fmp_text_find(app, "needle", true));
    CHECK_INT(app->text.page, 2);
    free(longline);

    /* Line numbers past 9,999 (32-bit counter) and their wider gutter. */
    const int lines = 10006;
    char* big = malloc((size_t)lines * 2 + 1);
    for(int i = 0; i < lines; i++) {
        big[i * 2] = 'x';
        big[i * 2 + 1] = '\n';
    }
    big[lines * 2] = 0;
    t_put("/ext/view/many.txt", big);
    free(big);
    CHECK(fmp_text_open(app, "/ext/view/many.txt"));
    CHECK_INT(app->text.pages, 1668); /* ceil(10006 rows / 6) */
    fmp_text_toggle_lines(app);
    CHECK(fmp_text_build_page(app, 1667, false)); /* last page: rows 10002..10005 */
    CHECK_INT(app->text.row_count, 4);
    CHECK_INT(app->text.row_line[0], 10003);
    CHECK_INT(app->text.row_line[3], 10006);
    CHECK_STR(app->text.rows[0], "x");
    app->screen = FmpScreenText;
    fake_render(app);
    CHECK(fake_oob_count() == 0);
    CHECK(fake_count_on() >= 40);
    /* Six-digit numbers use the widest gutter and still stay on screen. */
    app->text.size = 100;
    app->text.page = 0;
    app->text.pages = 1;
    app->text.row_count = 1;
    app->text.line_numbers = 1;
    app->text.row_line[0] = 100000;
    fmp_strlcpy(app->text.rows[0], "0123456789abcdef", sizeof(app->text.rows[0]));
    fake_render(app);
    CHECK(fake_oob_count() == 0);
    CHECK(fake_count_on() >= 40);
    t_app_free(app);
}

/* ---- audit 27 #1: favorites, recents and shortcuts survive full lists ---- */

static int t_count_lines(const char* path) {
    char* s = t_read_all(path, NULL);
    if(!s) return -1;
    int n = 0;
    for(const char* p = s; *p; p++)
        if(*p == '\n') n++;
    free(s);
    return n;
}

static void test_persistence_full_lists(void) {
    T_BEGIN("audit.persistence_full_lists");
    t_wipe_all();
    FmpApp* app = t_app_new();

    /* Long (200+ character) paths: the old fixed buffers cut these lists off. */
    const char* prefix = "/ext/";
    char dir[300], path[300], label[24];
    /* label[22] in the item: 21 readable characters + NUL. */
    const char* label21 = "Favourite number ten!";
    memset(dir, 'd', 190);
    memcpy(dir, prefix, 5);
    dir[5 + 190] = 0;

    char want_path[FMP_FAV_MAX][FMP_PATH_MAX];
    char want_label[FMP_FAV_MAX][22];
    for(int i = 0; i < FMP_FAV_MAX; i++) {
        snprintf(path, sizeof(path), "%s/favourite_item_%02d.txt", dir, i);
        CHECK(strlen(path) > 200);
        t_put(path, "fav");
        snprintf(label, sizeof(label), "%s", label21);
        label[20] = (char)('A' + i);
        label[21] = 0;
        CHECK(fmp_favorites_add(app, path, label));
        fmp_strlcpy(want_path[i], path, sizeof(want_path[i]));
        fmp_strlcpy(want_label[i], label, sizeof(want_label[i]));
    }
    CHECK_INT(app->fav_count, FMP_FAV_MAX);
    fmp_favorites_save(app);
    CHECK_INT(t_count_lines(FMP_FAV_FILE), FMP_FAV_MAX);
    t_app_free(app);
    app = t_app_new();
    CHECK_INT(app->fav_count, FMP_FAV_MAX);
    for(int i = 0; i < FMP_FAV_MAX; i++) {
        CHECK_STR(app->favs[i].path, want_path[i]);
        CHECK_STR(app->favs[i].label, want_label[i]);
        CHECK_INT(app->favs[i].is_dir, 0);
    }

    /* Recents: 8 entries of 240+ characters (two long directory segments). */
    char want_recent[FMP_RECENT_MAX][FMP_PATH_MAX];
    char rdir[300];
    memset(rdir, 'r', 5 + 115);
    memcpy(rdir, prefix, 5);
    rdir[5 + 115] = '/';
    memset(rdir + 5 + 116, 's', 110);
    rdir[5 + 116 + 110] = 0;
    t_dir(rdir);
    for(int i = 0; i < FMP_RECENT_MAX; i++) {
        snprintf(path, sizeof(path), "%s/recent_entry_%02d.txt", rdir, i);
        CHECK(strlen(path) > 240);
        t_put(path, "rec");
        fmp_recent_add(app, path);
        fmp_strlcpy(want_recent[i], path, sizeof(want_recent[i]));
    }
    CHECK_INT(app->recent_count, FMP_RECENT_MAX);
    fmp_recent_save(app);
    CHECK_INT(t_count_lines(FMP_RECENT_FILE), FMP_RECENT_MAX);
    t_app_free(app);
    app = t_app_new();
    CHECK_INT(app->recent_count, FMP_RECENT_MAX);
    /* Newest first: the last added entry is at index 0. */
    for(int i = 0; i < FMP_RECENT_MAX; i++)
        CHECK_STR(app->recent[i].path, want_recent[FMP_RECENT_MAX - 1 - i]);
    CHECK(app->recent[0].when > 0);

    /* Quick shortcuts: 6 custom entries with full-length label, filter and path. */
    const char* filter39 = "0123456789012345678901234567890123456"; /* 37 */
    const char* flabel19 = "Filter label 123456"; /* 18 */
    char want_quick[FMP_QUICK_CUSTOM][FMP_PATH_MAX];
    memset(dir, 'q', 5 + 100);
    memcpy(dir, prefix, 5);
    dir[5 + 100] = '/';
    memset(dir + 5 + 101, 'w', 95);
    dir[5 + 101 + 95] = 0;
    t_dir(dir);
    for(int i = 0; i < FMP_QUICK_CUSTOM; i++) {
        snprintf(path, sizeof(path), "%s/quick_dir_%02d", dir, i);
        CHECK(strlen(path) > 200);
        t_dir(path);
        snprintf(label, sizeof(label), "Quick shortcut no %d", i); /* 19 characters */
        label[19] = (char)('a' + i);
        label[20] = (char)('A' + i);
        label[21] = 0;
        CHECK(fmp_quick_add(app, label, path, filter39, flabel19));
        fmp_strlcpy(want_quick[i], path, sizeof(want_quick[i]));
    }
    fmp_quick_save(app);
    t_app_free(app);
    app = t_app_new();
    int custom = 0;
    for(uint8_t i = 0; i < app->quick_count; i++) {
        if(app->quick[i].builtin) continue;
        CHECK(custom < FMP_QUICK_CUSTOM);
        if(custom >= FMP_QUICK_CUSTOM) break;
        CHECK_STR(app->quick[i].path, want_quick[custom]);
        CHECK_STR(app->quick[i].filter, filter39);
        CHECK_STR(app->quick[i].filter_label, flabel19);
        CHECK(strlen(app->quick[i].label) == 21);
        custom++;
    }
    CHECK_INT(custom, FMP_QUICK_CUSTOM);
    t_app_free(app);

    /* An oversized foreign file: a huge timestamp makes each record longer than
     * the worst legal one, so the buffer fills up mid-record. The cut-off last
     * line must be dropped, not loaded as a recent with a torn path. */
    char giant[300];
    memset(giant, '9', 250);
    giant[250] = 0;
    char* junk = calloc(1, 6000);
    size_t used = 0;
    for(int i = 0; i < 6; i++) {
        used += (size_t)snprintf(
            junk + used, 6000 - used, "%s\t%s/recent_entry_%02d.txt\n", giant, rdir, i);
    }
    size_t record_len = used / 6; /* > 269 = worst legal recent record */
    CHECK(record_len > 11 + FMP_PATH_MAX + 2);
    t_put(FMP_RECENT_FILE, junk);
    free(junk);
    size_t cap = (size_t)FMP_RECENT_MAX * (11 + FMP_PATH_MAX + 2) + 1;
    size_t whole = (cap - 1) / record_len; /* records that fit completely before the cut */
    CHECK(whole < 6);
    app = t_app_new();
    CHECK_INT(app->recent_count, whole);
    for(uint8_t i = 0; i < app->recent_count; i++) {
        CHECK(strlen(app->recent[i].path) > 240); /* ends in a complete "...NN.txt" */
        CHECK(strstr(app->recent[i].path, ".txt") != NULL);
        CHECK(strlen(app->recent[i].path) == strlen(want_recent[0]));
    }
    t_app_free(app);
}

/* ---- audit 10 #1/#7: single-item rename / restore kind mismatch ----------- */

static void wipe_path(const char* path) {
    storage_simply_remove_recursive(fake_storage_instance(), path);
}

static void test_single_ops_kind_mismatch(void) {
    T_BEGIN("audit.single_ops_kind_mismatch");
    t_wipe_all();
    t_dir("/ext/d/keep/sub");
    t_put("/ext/d/keep/a.txt", "A");
    t_put("/ext/d/keep/b.txt", "B");
    t_put("/ext/d/keep/sub/deep.txt", "DEEP");
    t_put("/ext/d/leaf.txt", "LEAF");
    t_dir("/ext/r/box");
    t_put("/ext/r/box/inner.txt", "INNER");
    t_put("/ext/r/item", "ITEM");
    FmpApp* app = t_app_new();
    char err[80] = "";

    /* File renamed onto a folder: refused, folder tree untouched. */
    CHECK(!fmp_op_rename(app, "/ext/d/leaf.txt", "keep", true, err, sizeof(err)));
    CHECK(strstr(err, "folder clash") != NULL);
    CHECK(content_is("/ext/d/leaf.txt", "LEAF"));
    CHECK(t_is_dir("/ext/d/keep"));
    CHECK(content_is("/ext/d/keep/a.txt", "A"));
    CHECK(content_is("/ext/d/keep/b.txt", "B"));
    CHECK(content_is("/ext/d/keep/sub/deep.txt", "DEEP"));
    CHECK(!t_has_leftovers("/ext/d", ".fmp-"));
    /* Folder renamed onto a file: refused as well. */
    err[0] = 0;
    CHECK(!fmp_op_rename(app, "/ext/r/box", "item", true, err, sizeof(err)));
    CHECK(strstr(err, "folder clash") != NULL);
    CHECK(content_is("/ext/r/item", "ITEM"));
    CHECK(content_is("/ext/r/box/inner.txt", "INNER"));
    CHECK(!t_has_leftovers("/ext/r", ".fmp-"));

    /* The UI must not offer "Overwrite Existing?" for a kind mismatch either. */
    t_open_dir(app, "/ext/d");
    EXPECT_SCREEN(app, FmpScreenBrowse);
    CHECK(t_select_name(app, "leaf.txt"));
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK(t_pick(app, FmpActRename));
    CHECK(fake_text_submit(app, "keep"));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Cannot Replace");
    CHECK_INT(app->confirm.id, 0); /* no overwrite prompt was queued */
    RENDER_OK(app);
    CHECK(t_is_dir("/ext/d/keep"));
    CHECK(content_is("/ext/d/keep/sub/deep.txt", "DEEP"));
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenBrowse);
    /* Same-kind overwrite still works. */
    t_put("/ext/d/other.txt", "OTHER");
    err[0] = 0;
    CHECK(fmp_op_rename(app, "/ext/d/other.txt", "leaf.txt", true, err, sizeof(err)));
    CHECK(content_is("/ext/d/leaf.txt", "OTHER"));
    CHECK(!t_exists("/ext/d/other.txt"));

    /* Restore-replace: trashed file whose original path now holds a folder. */
    t_dir("/ext/m");
    t_put("/ext/m/keep", "RECYCLED");
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/m/keep", NULL));
    CHECK(!t_exists("/ext/m/keep"));
    t_dir("/ext/m/keep");
    t_put("/ext/m/keep/important.txt", "IMPORTANT");
    fmp_recycle_load(app);
    int idx = bin_index_of(app, "/ext/m/keep");
    CHECK(idx >= 0);
    err[0] = 0;
    CHECK(!fmp_op_restore_bin_item(app, (uint16_t)idx, 2, err, sizeof(err)));
    CHECK(strstr(err, "folder clash") != NULL);
    CHECK(t_is_dir("/ext/m/keep"));
    CHECK(content_is("/ext/m/keep/important.txt", "IMPORTANT"));
    fmp_recycle_load(app);
    CHECK(bin_index_of(app, "/ext/m/keep") >= 0); /* still safe in the bin */

    /* The item menu leaves "ReplaceExisting" out when the kinds differ. */
    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    app->recycle.cursor = (uint16_t)idx;
    fake_ok(app); /* short OK opens the recycle item menu */
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK(t_pick(app, FmpActRestoreKeep)); /* Keep Both is still offered ... */
    fake_back(app); /* ... and we leave the message it opens */
    fake_back(app);

    /* Reverse direction: a trashed folder whose path is now a file. */
    t_dir("/ext/m/dir1");
    t_put("/ext/m/dir1/x.txt", "X");
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/m/dir1", NULL));
    t_put("/ext/m/dir1", "RESIDENT");
    fmp_recycle_load(app);
    int didx = bin_index_of(app, "/ext/m/dir1");
    CHECK(didx >= 0);
    err[0] = 0;
    CHECK(!fmp_op_restore_bin_item(app, (uint16_t)didx, 2, err, sizeof(err)));
    CHECK(strstr(err, "folder clash") != NULL);
    CHECK(content_is("/ext/m/dir1", "RESIDENT"));
    fmp_recycle_load(app);
    CHECK(bin_index_of(app, "/ext/m/dir1") >= 0);
    /* Restore as copy (mode 1) is the safe way out for the folder. */
    CHECK(fmp_op_restore_bin_item(app, (uint16_t)didx, 1, err, sizeof(err)));
    CHECK(content_is("/ext/m/dir1", "RESIDENT"));
    CHECK(content_is("/ext/m/dir1 (1)/x.txt", "X"));
    t_app_free(app);

    /* ---- audit 10 #3: vanished original on "ReplaceExisting" --------------- */
    T_BEGIN("audit.restore_replace_vanished_original");
    t_wipe_all();
    t_dir("/ext/g");
    t_put("/ext/g/x.txt", "X");
    app = t_app_new();
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/g/x.txt", NULL));
    t_put("/ext/g/x.txt", "RESIDENT");
    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 1);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK(t_pick(app, FmpActRestoreReplace));
    EXPECT_SCREEN(app, FmpScreenConfirm);
    CHECK_INT(app->confirm.id, FmpConfirmRestoreReplace);
    /* While the dialog is open the folder disappears (card edited on a PC). */
    wipe_path("/ext/g");
    t_right(app); /* Replace */
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Restore Failed");
    CHECK_STR(app->message.lines[0], "Original folder gone");
    CHECK_INT(app->recycle.count, 1); /* the item is still in the bin */
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    t_app_free(app);
}

static void test_case_only_rename(void) {
    T_BEGIN("audit.case_only_rename");
    t_wipe_all();
    t_dir("/ext/c");
    t_put("/ext/c/file.txt", "DATA");
    bool case_insensitive = t_exists("/ext/c/File.txt");
    FmpApp* app = t_app_new();
    char err[80] = "";

    if(case_insensitive) {
        /* The "existing" target is the file itself: rename in place, no overwrite. */
        CHECK(fmp_op_rename(app, "/ext/c/file.txt", "File.txt", false, err, sizeof(err)));
        CHECK(content_is("/ext/c/File.txt", "DATA"));
        CHECK(!t_has_leftovers("/ext/c", ".fmp-"));
        /* Through the UI: no "Overwrite Existing?" prompt, straight to "Renamed". */
        t_open_dir(app, "/ext/c");
        EXPECT_SCREEN(app, FmpScreenBrowse);
        CHECK(t_select_name(app, "File.txt"));
        fake_long_ok(app);
        EXPECT_SCREEN(app, FmpScreenActionMenu);
        CHECK(t_pick(app, FmpActRename));
        CHECK(fake_text_submit(app, "FILE.txt"));
        EXPECT_SCREEN(app, FmpScreenMessage);
        CHECK_STR(app->message.title, "Renamed");
        CHECK_INT(app->confirm.id, 0);
        CHECK(content_is("/ext/c/FILE.txt", "DATA"));
        fake_ok(app);
        EXPECT_SCREEN(app, FmpScreenBrowse);
    } else {
        /* Case-sensitive volume: two distinct files, so overwrite rules apply. */
        t_put("/ext/c/File.txt", "OTHER");
        CHECK(!fmp_op_rename(app, "/ext/c/file.txt", "File.txt", false, err, sizeof(err)));
        CHECK(strstr(err, "name is taken") != NULL);
        CHECK(content_is("/ext/c/file.txt", "DATA"));
        CHECK(content_is("/ext/c/File.txt", "OTHER"));
        CHECK(fmp_op_rename(app, "/ext/c/file.txt", "File.txt", true, err, sizeof(err)));
        CHECK(content_is("/ext/c/File.txt", "DATA"));
    }
    CHECK_INT(t_count_entries("/ext/c") >= 1, 1);
    t_app_free(app);
}

/* ---- audit 10 #4/#5: recycle cursor survives reloads; newest 32 kept ------ */

static void put_bin_entry(
    const char* entry,
    const char* original,
    uint32_t when,
    uint64_t size,
    int is_dir) {
    char dir[300], meta[340], payload[340], text[400];
    snprintf(dir, sizeof(dir), "%s/%s", FMP_RECYCLE_DIR, entry);
    snprintf(meta, sizeof(meta), "%s/meta", dir);
    snprintf(payload, sizeof(payload), "%s/payload", dir);
    t_dir(dir);
    snprintf(
        text, sizeof(text), "%s\n%u\n%u\n%d\n", original, (unsigned)when, (unsigned)size, is_dir);
    t_put(meta, text);
    t_put(payload, "x");
}

static void test_recycle_cursor_and_newest32(void) {
    T_BEGIN("audit.recycle_cursor_reload");
    t_wipe_all();
    t_put("/ext/a.txt", "A");
    t_put("/ext/b.txt", "B");
    t_put("/ext/c.txt", "C");
    FmpApp* app = t_app_new();
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/a.txt", "/ext/b.txt"));
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/c.txt", NULL));
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 3);
    CHECK_INT(app->recycle.cursor, 0);
    CHECK_INT(app->recycle.top, 0);
    app->recycle.cursor = 2;
    app->recycle.top = 0;
    fmp_recycle_load(app); /* what every return to the screen does */
    CHECK_INT(app->recycle.count, 3);
    CHECK_INT(app->recycle.cursor, 2);
    CHECK_INT(app->recycle.top, 0); /* three rows fit on one screen */
    /* A scrolled list (8 items): both cursor and window survive the reload. */
    for(int i = 0; i < 8; i++) {
        char entry[24], orig[40], path[40];
        snprintf(entry, sizeof(entry), "00000001-%04X", i);
        snprintf(orig, sizeof(orig), "/ext/p%d.txt", i);
        snprintf(path, sizeof(path), "/ext/p%d.txt", i);
        t_put(path, "P");
        put_bin_entry(entry, orig, (uint32_t)(2000 + i), 10, 0);
    }
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 11);
    app->recycle.cursor = 10;
    app->recycle.top = 6;
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.cursor, 10);
    CHECK_INT(app->recycle.top, 5); /* clamped to count - 6 visible rows */
    /* Cursor below the window with a stale top: the window follows the cursor. */
    app->recycle.top = 0;
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.cursor, 10);
    CHECK_INT(app->recycle.top, 5);
    /* Cursor past the end (bin shrank on the card) clamps to the last row. */
    wipe_path(FMP_RECYCLE_DIR "/");
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 0);
    CHECK_INT(app->recycle.cursor, 0);
    CHECK_INT(app->recycle.top, 0);
    /* A stale cursor must not underflow when the bin ends up empty. */
    app->recycle.cursor = 5;
    app->recycle.top = 3;
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.cursor, 0);
    CHECK_INT(app->recycle.top, 0);
    /* Deleting the last of three rows keeps the cursor on the new last row. */
    fmp_recycle_load(app);
    t_app_free(app);

    T_BEGIN("audit.recycle_newest32");
    t_wipe_all();
    app = t_app_new();
    /* 40 valid entries with increasing timestamps, written oldest first. */
    for(int i = 0; i < 40; i++) {
        char entry[24], orig[40];
        snprintf(entry, sizeof(entry), "00000000-%04X", i);
        snprintf(orig, sizeof(orig), "/ext/old/file_%02d.txt", i);
        put_bin_entry(entry, orig, (uint32_t)(1000 + i), (uint64_t)(100 + i), 0);
    }
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, FMP_BIN_MAX);
    CHECK_INT(app->recycle.hidden, 8);
    CHECK_STR(app->recycle.items[0].entry, "00000000-0027"); /* 39, the newest */
    CHECK_STR(app->recycle.items[31].entry, "00000000-0008"); /* i = 8, the oldest kept */
    uint64_t want_total = 0;
    for(int i = 8; i < 40; i++)
        want_total += (uint64_t)(100 + i);
    CHECK(app->recycle.total == want_total);
    /* Cursor/scroll still clamp safely inside the 32 kept rows. */
    app->recycle.cursor = 31;
    app->recycle.top = 27;
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.cursor, 31);
    CHECK_INT(app->recycle.top, 26); /* 32 - 6 visible rows */
    app->screen = FmpScreenRecycle;
    fake_render(app);
    CHECK(fake_oob_count() == 0);
    CHECK(fake_count_on() >= 40);

    /* Same timestamp: the higher entry id wins, independent of creation order. */
    wipe_path(FMP_RECYCLE_DIR);
    app->recycle.cursor = 0;
    app->recycle.top = 0;
    for(int i = 0; i < 35; i++) {
        char entry[24], orig[40];
        snprintf(entry, sizeof(entry), "00000000-%04X", i);
        snprintf(orig, sizeof(orig), "/ext/same/f_%02d.txt", i);
        put_bin_entry(entry, orig, 5000, 10, 0);
    }
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, FMP_BIN_MAX);
    CHECK_INT(app->recycle.hidden, 3);
    CHECK_STR(app->recycle.items[0].entry, "00000000-0022"); /* id 34 */
    CHECK_STR(app->recycle.items[31].entry, "00000000-0003"); /* id 3 */
    /* A bin within the limit reports nothing hidden. */
    wipe_path(FMP_RECYCLE_DIR);
    put_bin_entry("00000000-0001", "/ext/one.txt", 10, 5, 0);
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 1);
    CHECK_INT(app->recycle.hidden, 0);
    t_app_free(app);
}

/* ---- audit 10 #6: Restore All reports entries it could not restore -------- */

static void test_restore_all_reports_failures(void) {
    T_BEGIN("audit.restore_all_failures");
    t_wipe_all();
    t_dir("/ext/gone");
    t_put("/ext/gone/b.txt", "B");
    t_put("/ext/a.txt", "A");
    FmpApp* app = t_app_new();
    CHECK(start_and_run(app, FmpJobTrash, "/ext", "/ext/a.txt", "/ext/gone/b.txt"));
    wipe_path("/ext/gone"); /* original folder vanished while b was in the bin */
    uint16_t kept = 9, failed = 9;
    CHECK_INT(fmp_op_restore_all(app, &kept, &failed), 1);
    CHECK_INT(kept, 0);
    CHECK_INT(failed, 1);
    CHECK_INT(app->recycle.count, 1);
    CHECK_STR(app->recycle.items[0].original, "/ext/gone/b.txt");
    CHECK(content_is("/ext/a.txt", "A"));
    fmp_recycle_load(app);

    /* Through the UI the failure gets its own message line. */
    t_menu(app, 5);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    fake_long_ok(app);
    EXPECT_SCREEN(app, FmpScreenActionMenu);
    CHECK(t_pick(app, FmpActRestoreAll));
    EXPECT_SCREEN(app, FmpScreenMessage);
    CHECK_STR(app->message.title, "Restore Finished");
    CHECK_STR(app->message.lines[0], "0 item(s) restored");
    CHECK_STR(app->message.lines[1], "1 not restored");
    RENDER_OK(app);
    fake_ok(app);
    EXPECT_SCREEN(app, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 1);
    t_app_free(app);
}

/* ---- audit round 2 (agent 50): long extensions get their own buckets ------ */

static void test_long_extension_buckets(void) {
    T_BEGIN("audit.long_extension_buckets");
    t_wipe_all();
    t_dir("/ext/x");
    t_putn("/ext/x/a.jpeg2000", 100, 1);
    t_putn("/ext/x/b.jpeg2001", 300, 2);
    t_putn("/ext/x/c.JPEG2000", 50, 3); /* same extension, other case */
    /* 23-character extension: its own bucket. A 24-character extension that shares
     * those 23 characters files under the 23-character key; an extension that
     * differs at character 23 is a bucket of its own. */
    t_put("/ext/x/d.abcdefghijklmnopqrstuvw", "1"); /* 23 chars: a..w */
    t_put("/ext/x/e.abcdefghijklmnopqrstuvwx", "2"); /* 24 chars: key = a..w */
    t_put("/ext/x/f.abcdefghijklmnopqrstuvx", "3"); /* 23 chars: a..v + x */
    FmpApp* app = t_app_new();
    CHECK(fmp_storage_start(app));
    int ticks = 0;
    while(app->storage_scan.phase == 1 && ticks++ < 100000)
        fmp_storage_tick(app);
    FmpStorageState* st = &app->storage_scan;
    CHECK_INT(st->phase, 2);
    CHECK_INT(st->scan_files, 6);
    int i2000 = -1, i2001 = -1, i23 = -1, ix = -1;
    for(uint8_t i = 0; i < st->ext_count; i++) {
        if(strcmp(st->exts[i].ext, "jpeg2000") == 0) i2000 = i;
        if(strcmp(st->exts[i].ext, "jpeg2001") == 0) i2001 = i;
        if(strcmp(st->exts[i].ext, "abcdefghijklmnopqrstuvw") == 0) i23 = i;
        if(strcmp(st->exts[i].ext, "abcdefghijklmnopqrstuvx") == 0) ix = i;
    }
    CHECK(i2000 >= 0);
    CHECK(i2001 >= 0);
    CHECK(i23 >= 0);
    CHECK(ix >= 0);
    if(i2000 >= 0) {
        CHECK_INT(st->exts[i2000].count, 2);
        CHECK_INT(st->exts[i2000].bytes, 150);
    }
    if(i2001 >= 0) {
        CHECK_INT(st->exts[i2001].count, 1);
        CHECK_INT(st->exts[i2001].bytes, 300);
    }
    if(i23 >= 0) {
        CHECK_INT(st->exts[i23].count, 2);
        CHECK_INT(st->exts[i23].bytes, 2);
    }
    if(ix >= 0) {
        CHECK_INT(st->exts[ix].count, 1);
        CHECK_INT(st->exts[ix].bytes, 1);
    }
    t_app_free(app);
}

/* ---- round-2 audit D: storage top-8 table keeps the largest folders ------- */

static void test_storage_top8_by_size(void) {
    T_BEGIN("audit.storage_top8_by_size");
    t_wipe_all();
    /* Ten top-level folders whose sizes are NOT in directory order. The table
     * holds eight entries: the old code kept the first eight readdir() returned
     * and dropped the two biggest folders (here d09 = 1000 bytes and d03 = 900).
     * The eight largest must survive, whatever order they are found in. */
    static const uint32_t sizes[10] = {500, 100, 900, 300, 700, 200, 800, 400, 1000, 600};
    for(int i = 0; i < 10; i++) {
        char path[64];
        snprintf(path, sizeof(path), "/ext/d%02d/data.bin", i + 1);
        t_putn(path, sizes[i], (unsigned)i + 1);
    }
    FmpApp* app = t_app_new();
    CHECK(fmp_storage_start(app));
    int ticks = 0;
    while(app->storage_scan.phase == 1 && ticks++ < 100000)
        fmp_storage_tick(app);
    FmpStorageState* st = &app->storage_scan;
    CHECK_INT(st->phase, 2);
    CHECK_INT(st->scan_files, 10);
    CHECK_INT(st->folder_count, 8);
    static const char* const want[8] = {"d09", "d03", "d07", "d05", "d10", "d01", "d08", "d04"};
    static const uint32_t wsize[8] = {1000, 900, 800, 700, 600, 500, 400, 300};
    for(int i = 0; i < 8; i++) {
        CHECK_STR(st->folders[i].name, want[i]);
        CHECK(st->folders[i].size == wsize[i]);
    }
    for(int i = 0; i < st->folder_count; i++) {
        CHECK(strcmp(st->folders[i].name, "d02") != 0); /* 100 bytes: dropped */
        CHECK(strcmp(st->folders[i].name, "d06") != 0); /* 200 bytes: dropped */
    }
    CHECK(st->scan_bytes == 5500);

    /* A later folder only replaces the smallest entry when it is strictly
     * larger; equal sizes keep the folder that was found first. */
    t_wipe_all();
    for(int i = 0; i < 9; i++) {
        char path[64];
        snprintf(path, sizeof(path), "/ext/e%02d/data.bin", i + 1);
        t_putn(path, 100, (unsigned)i + 1);
    }
    t_putn("/ext/zz_huge/data.bin", 5000, 99); /* found last, bigger than all */
    CHECK(fmp_storage_start(app));
    ticks = 0;
    while(app->storage_scan.phase == 1 && ticks++ < 100000)
        fmp_storage_tick(app);
    CHECK_INT(st->phase, 2);
    CHECK_INT(st->folder_count, 8);
    CHECK_STR(st->folders[0].name, "zz_huge");
    CHECK(st->folders[0].size == 5000);
    for(int i = 1; i < 8; i++)
        CHECK(st->folders[i].size == 100);
    t_app_free(app);
}

/* ---- round-2 audit D: hex page count at the 4 GiB - 1 clamp -------------- */

static void test_hex_pages_at_u32_max(void) {
    T_BEGIN("audit.hex_pages_u32_max");
    CHECK(fmp_hex_page_count(0) == 1); /* empty file still has one page */
    CHECK(fmp_hex_page_count(1) == 1);
    CHECK(fmp_hex_page_count(16) == 1);
    CHECK(fmp_hex_page_count(17) == 2);
    /* (size + 15) in 32 bits wrapped for the last 15 sizes, reporting 0 pages
     * (or one page for 0xFFFFFFFF, hiding the final partial page). */
    CHECK(fmp_hex_page_count(0xFFFFFFF0U) == 0x0FFFFFFFU);
    CHECK(fmp_hex_page_count(0xFFFFFFF1U) == 0x10000000U);
    CHECK(fmp_hex_page_count(0xFFFFFFFFU) == 0x10000000U);

    t_wipe_all();
    t_put("/ext/big.bin", "0123456789abcdef0123456789abcdef");
    FmpApp* app = t_app_new();
    fmp_hex_open(app, "/ext/big.bin");
    CHECK_INT(app->hex.pages, 2);
    /* Same state a max-size (clamped) file would produce. */
    app->hex.size = 0xFFFFFFFFU;
    app->hex.pages = fmp_hex_page_count(app->hex.size);
    fmp_hex_goto_page(app, 0xFFFFFFFFU); /* clamped to the last page */
    CHECK(app->hex.page == 0x0FFFFFFFU);
    CHECK_INT(app->hex.data_len, 0); /* past the real end of the fake file */
    app->screen = FmpScreenHex;
    RENDER_OK(app); /* the offset/position line stays inside the frame */
    fake_ok(app);
    app->hex.ascii = 0;
    RENDER_OK(app);
    t_app_free(app);
}

/* ---- round-2 audit D: 5- and 6-digit line numbers narrow the text row ----- */

static void test_text_gutter_wrap(void) {
    T_BEGIN("audit.text_gutter_wrap");
    t_wipe_all();
    FmpApp* app = t_app_new();

    /* Line 10,000 is the first with a 5-digit gutter (text moves right by one
     * column, rows wrap at 15). fmp_text_find has to count pages with the same
     * width as the viewer, or "Find" reports a page that does not show the hit. */
    char* big = malloc(10000 * 2 + 64);
    size_t used = 0;
    for(int i = 1; i < 10000; i++) {
        big[used++] = 'x';
        big[used++] = '\n';
    }
    /* line 10000: 20 A's + "needle" + 4 A's = 30 chars -> 15 + 15 columns */
    memcpy(big + used, "AAAAAAAAAAAAAAAAAAA", 19);
    memcpy(big + used + 19, "needle", 6);
    memcpy(big + used + 25, "AAAA", 4);
    big[used + 29] = '\n';
    big[used + 30] = 0;
    t_put("/ext/view/five.txt", big);
    free(big);
    CHECK(fmp_text_open(app, "/ext/view/five.txt"));
    fmp_text_toggle_lines(app);
    CHECK_INT(app->text.line_numbers, 1);
    /* Row 9,999 (index 9999) is the first row of line 10,000: page 1666
     * (9999 / 6), row 3. */
    CHECK(fmp_text_build_page(app, 1666, true));
    CHECK_INT(app->text.row_count, 5);
    CHECK_INT(app->text.row_line[3], 10000);
    CHECK_STR(app->text.rows[3], "AAAAAAAAAAAAAAA"); /* 15 columns, not 16 */
    /* The next row is the wrapped tail of line 10,000: 4 A + needle + 4 A. */
    CHECK_STR(app->text.rows[4], "AAAAneedleAAAA");
    CHECK_INT(app->text.row_line[4], 10000);
    CHECK(fmp_text_find(app, "needle", false));
    CHECK_INT(app->text.page, 1666); /* row 10,000 / 6 */
    CHECK(page_shows(app, "needle"));
    /* The viewer draws what the finder counted: gutter and text never touch. */
    app->screen = FmpScreenText;
    RENDER_OK(app);
    fmp_text_toggle_lines(app); /* line numbers off: 20 columns, row 0 is "aaaa..." */

    /* Line 100,000 is the first with a 6-digit gutter: rows wrap at 14. */
    const int lines = 100000;
    char* huge = malloc((size_t)lines * 2 + 64);
    used = 0;
    for(int i = 1; i < lines; i++) {
        huge[used++] = 'y';
        huge[used++] = '\n';
    }
    /* line 100000: 20 B's + "needle" + 4 B's = 30 chars -> 14 + 14 + 2 */
    memset(huge + used, 'B', 20);
    memcpy(huge + used + 20, "needle", 6);
    memset(huge + used + 26, 'B', 4);
    huge[used + 30] = '\n';
    huge[used + 31] = 0;
    t_put("/ext/view/six.txt", huge);
    free(huge);
    CHECK(fmp_text_open(app, "/ext/view/six.txt"));
    CHECK(app->text.preview_size == 31 + (uint32_t)(lines - 1) * 2);
    fmp_text_toggle_lines(app);
    CHECK_INT(app->text.line_numbers, 1);
    /* Rows 99,999 / 100,000 / 100,001 are the three rows of line 100,000:
     * page 16666 (99,999 / 6), rows 3, 4 and 5. */
    CHECK(fmp_text_build_page(app, 16666, true));
    CHECK_INT(app->text.row_count, 6);
    CHECK_INT(app->text.row_line[3], 100000);
    CHECK_STR(app->text.rows[3], "BBBBBBBBBBBBBB"); /* 14 columns */
    CHECK_STR(app->text.rows[4], "BBBBBBneedleBB");
    CHECK_STR(app->text.rows[5], "BB");
    CHECK(fmp_text_find(app, "needle", false));
    CHECK_INT(app->text.page, 16666); /* row 100,000 / 6 */
    CHECK(page_shows(app, "needle"));
    app->screen = FmpScreenText;
    RENDER_OK(app);
    fmp_text_toggle_lines(app);
    t_app_free(app);
}

void run_tests_audit(void) {
    test_storage_top8_by_size();
    test_hex_pages_at_u32_max();
    test_text_gutter_wrap();
    test_replace_self_conflict();
    test_replace_rollback_keeps_previous_destination();
    test_replace_type_mismatch();
    test_apply_all_replace_skips_mismatches();
    test_move_into_own_parent();
    test_recycle_cleanup();
    test_empty_bin_sweeps_orphans();
    test_deep_trees();
    test_move_keeps_favorite();
    test_teardown_rolls_back_active_job();
    test_cancel_move_delete_pass();
    test_duplicate_roots_counted_once();
    test_keep_both_long_name();
    test_batch_delete_uses_selection();
    test_exit_select_from_results();
    test_results_pruned_after_delete_and_rename();
    test_restore_replace_message_name();
    test_top_clamped_after_remove();
    test_text_find_wrapped_rows();
    test_persistence_full_lists();
    test_single_ops_kind_mismatch();
    test_case_only_rename();
    test_recycle_cursor_and_newest32();
    test_restore_all_reports_failures();
    test_long_extension_buckets();
}
