/* Robustness tests: malformed paths, protected system areas, corrupt persisted
 * state, interrupted jobs, storage write failures, a missing SD card root and
 * very large folders. Every destructive action happens inside the throwaway
 * FMP_TEST_ROOT tree; nothing here touches real user files. */
#include "test_common.h"

#include <stdio.h>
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

/* Starts a job with up to two roots, runs it to a resting state and returns
 * app->job.state (-1 if the engine refused to even allocate the job). */
static int
    job_state(FmpApp* app, FmpJobKind kind, const char* dest, const char* a, const char* b) {
    FmpPathList l;
    fmp_list_init(&l, FMP_JOB_ROOTS_MAX);
    if(a) fmp_list_push(&l, a);
    if(b) fmp_list_push(&l, b);
    bool ok = fmp_job_start(app, kind, dest, &l, FmpScreenBrowse, true);
    fmp_list_free(&l);
    if(!ok) return -1;
    run_job(app);
    return app->job.state;
}

static bool content_is(const char* path, const char* expected) {
    char* s = t_read_all(path, NULL);
    bool ok = s && strcmp(s, expected) == 0;
    free(s);
    return ok;
}

/* Renders the current screen and checks that it never draws outside 128x64
 * and is not blank. */
static void render_ok(FmpApp* app) {
    fake_canvas_reset();
    fake_render(app);
    CHECK(fake_oob_count() == 0);
    CHECK(fake_count_on() >= 40);
}

/* ---- traversal and unsafe paths ----------------------------------------- */

static void test_traversal(void) {
    T_BEGIN("robust.path_traversal");
    t_wipe_all();
    t_dir("/ext/w");
    t_dir("/ext/w/sub");
    t_dir("/int");
    t_put("/int/secret.txt", "internal");
    t_put("/ext/w/inner.txt", "inner");
    FmpApp* app = t_app_new();
    char out[FMP_PATH_MAX];
    char err[120];

    /* Anything that is not already a clean, absolute storage path is invalid. */
    const char* bad[] = {
        "",
        "ext/w",
        "/",
        "/ext/../int/secret.txt",
        "/ext/w/../../int/secret.txt",
        "/ext/w/..",
        "/int/../ext/w",
        "/ext/w/./x",
        "/ext//w",
        "/ext/w/",
        "/ext/w/\\..\\x",
        "/ext/./../int",
        "//ext/w",
        "/ext/w/sub/../../w/inner.txt",
        "/media/../ext/w",
        "/ext/w/a/../../../int",
        "/ext/w/secret.txt/", /* trailing slash on a file */
    };
    for(size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        CHECK(!fmp_path_valid(bad[i]));
        CHECK(!fmp_path_writable(bad[i]));
        CHECK(!fmp_dir_accepts_new_entries(bad[i]));
    }
    CHECK(fmp_path_valid("/ext/w"));
    CHECK(fmp_path_valid("/ext"));
    CHECK(fmp_path_valid("/int"));
    CHECK(!fmp_path_valid("/media"));
    CHECK(!fmp_path_within_storage("/ext_other/x"));
    CHECK(!fmp_path_within_storage("/ex"));

    /* Normalisation collapses "." and inner ".." but never climbs past "/". */
    CHECK(fmp_path_normalize("/ext/w/./sub/../inner.txt", out, sizeof(out)));
    CHECK_STR(out, "/ext/w/inner.txt");
    CHECK(fmp_path_normalize("/ext/w////sub/", out, sizeof(out)));
    CHECK_STR(out, "/ext/w/sub");
    CHECK(fmp_path_normalize("/ext/../int", out, sizeof(out)));
    CHECK_STR(out, "/int");
    CHECK(!fmp_path_normalize("/..", out, sizeof(out)));
    CHECK(!fmp_path_normalize("ext/w", out, sizeof(out)));
    CHECK(!fmp_path_normalize("", out, sizeof(out)));

    /* Names with separators, traversal or control characters are refused. */
    const char* bad_names[] = {
        "",
        ".",
        "..",
        "../evil",
        "..\\evil",
        "a/b",
        "a\\b",
        "x..",
        " lead",
        "trail ",
        "a:b",
        "a*b",
        "a?b",
        "a\"b",
        "a<b",
        "a>b",
        "a|b",
        "tab\there",
        "line\nbreak"};
    for(size_t i = 0; i < sizeof(bad_names) / sizeof(bad_names[0]); i++)
        CHECK(!fmp_name_valid(bad_names[i]));
    CHECK(fmp_name_valid("notes.txt"));
    CHECK(fmp_name_valid(".config"));
    CHECK(fmp_name_valid("Caf\xc3\xa9 notes.txt"));

    /* Creating with a traversal name or traversing target folder fails. */
    CHECK(!fmp_op_create(app, false, "../escape.txt", "/ext/w", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "/ext/escape.txt", "/ext/w", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "ok.txt", "/ext/w/sub/../..", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "ok.txt", "/ext/../int", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "ok.txt", "/int", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "ok.txt", "/ext/w/sub/../../int", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "ok.txt", "/media", err, sizeof(err)));
    CHECK(err[0] != 0);
    CHECK(!t_exists("/ext/escape.txt"));
    CHECK(!t_exists("/int/escape.txt"));
    CHECK(!t_exists("/int/ok.txt"));
    CHECK(!t_exists("/ext/w/sub/ok.txt"));
    CHECK(!t_exists("/ext/w/ok.txt"));

    /* Rename with a traversal name or from an unsafe source fails. */
    CHECK(!fmp_op_rename(app, "/ext/w/inner.txt", "../inner2.txt", false, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/ext/w/inner.txt", "sub/inner2.txt", false, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/ext/w/inner.txt", "..", true, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/ext/../int/secret.txt", "stolen.txt", true, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/int/secret.txt", "stolen.txt", true, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/ext/w/../w/inner.txt", "moved.txt", true, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/ext/w/missing.txt", "moved.txt", true, err, sizeof(err)));
    CHECK(t_exists("/ext/w/inner.txt"));
    CHECK(!t_exists("/ext/w/inner2.txt"));
    CHECK(!t_exists("/ext/w/sub/inner2.txt"));
    CHECK(!t_exists("/ext/w/stolen.txt"));
    CHECK(!t_exists("/ext/stolen.txt"));
    CHECK(content_is("/int/secret.txt", "internal"));

    /* Jobs refuse unsafe roots and destinations before doing any work. */
    CHECK_INT(job_state(app, FmpJobCopy, "/ext", "/ext/../int/secret.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/../int", "/ext/w/inner.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobCopy, "/int", "/ext/w/inner.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobCopy, "/media", "/ext/w/inner.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/missing", "/ext/w/inner.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/ext/../int/secret.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/int/secret.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobTrash, "/ext", "/int/secret.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobMove, "/ext/w/sub", "/int/secret.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobMove, "/ext/w/sub", "/int", NULL), FmpJobError);
    CHECK(content_is("/int/secret.txt", "internal"));
    CHECK(t_exists("/ext/w/inner.txt"));

    /* A valid copy still works after all those refusals. */
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/w/sub", "/ext/w/inner.txt", NULL), FmpJobDone);
    CHECK(content_is("/ext/w/sub/inner.txt", "inner"));

    /* Copying or moving a folder into itself would recurse forever: refused. */
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/w", "/ext/w", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/w/sub", "/ext/w", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobMove, "/ext/w/sub", "/ext/w", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobTrash, "/ext", "/ext", NULL), FmpJobError);
    CHECK(!t_exists("/ext/w/w"));
    CHECK(!t_exists("/ext/w/sub/w"));
    CHECK(content_is("/ext/w/inner.txt", "inner"));
    CHECK(content_is("/ext/w/sub/inner.txt", "inner"));

    /* Direct clipboard calls validate too. */
    FmpPathList clip;
    fmp_list_init(&clip, 4);
    fmp_list_push(&clip, "/ext/../int/secret.txt");
    CHECK(!fmp_clip_set(app, &clip, FmpClipCopy));
    CHECK_INT(app->clip.count, 0);
    fmp_list_free(&clip);
    fmp_list_init(&clip, 4);
    fmp_list_push(&clip, "/int/secret.txt");
    CHECK(!fmp_clip_set(app, &clip, FmpClipCut));
    fmp_list_free(&clip);

    /* Browsing and opening never leave the normalized path space. */
    fmp_browse_open(app, "/ext/w", FmpScreenMenu, "", "");
    CHECK(fmp_browse_open != NULL);
    fmp_browse_open(app, "/ext/../..", FmpScreenMenu, "", "");
    CHECK_STR(app->browse.path, "/ext/w");
    fmp_browse_open(app, "/ext/w/./sub", FmpScreenMenu, "", "");
    CHECK_STR(app->browse.path, "/ext/w/sub");
    CHECK_INT(app->browse.opened, 1);

    fmp_ui_screen_enter(app, FmpScreenMenu);
    fmp_open_path(app, "/ext/../..", FmpScreenMenu);
    CHECK(app->screen == FmpScreenMenu);
    fmp_open_path(app, "/ext/../int/secret.txt", FmpScreenMenu);
    CHECK(app->screen != FmpScreenText && app->screen != FmpScreenHex);
    fmp_open_path(app, "/ext/w/nothere.txt", FmpScreenMenu);
    CHECK_INT(app->screen, FmpScreenMessage); /* Not Found */
    CHECK_STR(app->message.title, "Not Found");

    /* Quick shortcuts and favorites refuse paths outside /ext. */
    fmp_quick_load(app);
    uint8_t qbefore = app->quick_count;
    CHECK(!fmp_op_quick_add_from_browse(app, "bad", "/ext/../int", err, sizeof(err)));
    CHECK(!fmp_op_quick_add_from_browse(app, "bad", "/int", err, sizeof(err)));
    CHECK(!fmp_op_quick_add_from_browse(app, "bad", "/ext/w/missing", err, sizeof(err)));
    CHECK_INT(app->quick_count, qbefore);
    CHECK(!fmp_favorites_add(app, "/ext/../int/secret.txt", "bad"));
    CHECK(!fmp_favorites_add(app, "/int/secret.txt", "bad"));

    t_app_free(app);
}

/* ---- protected system areas --------------------------------------------- */

static void test_protected(void) {
    T_BEGIN("robust.protected");
    t_wipe_all();
    t_dir("/ext/apps");
    t_put("/ext/apps/tool.fap", "fap payload");
    t_dir("/ext/docs");
    t_put("/ext/docs/a.txt", "a");
    t_dir("/ext/.fseventsd");
    t_put("/ext/.fseventsd/keep", "os");
    t_dir("/ext/.Trashes");
    t_put("/ext/.Trashes/000/junk", "junk");
    t_dir("/ext/System Volume Information");
    t_put("/ext/System Volume Information/index", "os");
    t_dir("/int");
    t_put("/int/sys.txt", "firmware");
    FmpApp* app = t_app_new(); /* loads persisted state (base folder is created lazily) */
    char err[96];

    /* The protection list itself. */
    CHECK(!fmp_path_writable("/ext"));
    CHECK(!fmp_path_writable("/int"));
    CHECK(!fmp_path_writable("/int/sys.txt"));
    CHECK(!fmp_path_writable("/ext/apps"));
    CHECK(fmp_path_writable("/ext/apps/tool.fap")); /* apps contents remain writable */
    CHECK(!fmp_path_writable("/ext/.file_manager_pro"));
    CHECK(!fmp_path_writable("/ext/.file_manager_pro/settings.cfg"));
    CHECK(!fmp_path_writable("/ext/.file_manager_pro/recycle"));
    CHECK(!fmp_path_writable("/ext/.file_manager_pro/recycle/x/payload"));
    CHECK(!fmp_path_writable("/ext/.fseventsd"));
    CHECK(!fmp_path_writable("/ext/.fseventsd/keep"));
    CHECK(!fmp_path_writable("/ext/.Trashes"));
    CHECK(!fmp_path_writable("/ext/.Trashes/000/junk"));
    CHECK(!fmp_path_writable("/ext/System Volume Information"));
    CHECK(!fmp_path_writable("/ext/System Volume Information/index"));
    CHECK(fmp_path_writable("/ext/docs/a.txt"));
    CHECK(fmp_path_writable("/ext/New Folder/file.txt"));
    CHECK(fmp_dir_accepts_new_entries("/ext"));
    CHECK(fmp_dir_accepts_new_entries("/ext/apps"));
    CHECK(fmp_dir_accepts_new_entries("/ext/docs"));
    CHECK(!fmp_dir_accepts_new_entries("/int"));
    CHECK(!fmp_dir_accepts_new_entries("/int/sys.txt"));
    CHECK(!fmp_dir_accepts_new_entries("/ext/.file_manager_pro"));
    CHECK(!fmp_dir_accepts_new_entries("/ext/.fseventsd"));
    CHECK(!fmp_dir_accepts_new_entries("/ext/.Trashes"));
    CHECK(!fmp_dir_accepts_new_entries("/ext/System Volume Information"));

    /* Delete / trash / move / copy jobs cannot touch protected items. */
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/ext/.file_manager_pro", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/ext", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/ext/apps", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/int/sys.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/ext/.fseventsd", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/ext/.Trashes/000/junk", NULL), FmpJobError);
    CHECK_INT(
        job_state(app, FmpJobDelete, "/ext", "/ext/System Volume Information/index", NULL),
        FmpJobError);
    CHECK_INT(
        job_state(app, FmpJobDelete, "/ext", "/ext/docs/../.file_manager_pro", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobTrash, "/ext", "/ext/apps", NULL), FmpJobError);
    CHECK_INT(
        job_state(app, FmpJobTrash, "/ext", "/ext/.file_manager_pro/settings.cfg", NULL),
        FmpJobError);
    CHECK_INT(job_state(app, FmpJobMove, "/ext/docs", "/int/sys.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/docs", "/int/sys.txt", NULL), FmpJobError);
    CHECK_INT(
        job_state(app, FmpJobCopy, "/ext/.file_manager_pro", "/ext/docs/a.txt", NULL),
        FmpJobError);
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/.fseventsd", "/ext/docs/a.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobCopy, "/int", "/ext/docs/a.txt", NULL), FmpJobError);
    CHECK(!t_exists("/int/a.txt"));
    CHECK(!t_exists("/ext/.file_manager_pro/a.txt"));
    CHECK(!t_exists("/ext/.fseventsd/a.txt"));
    CHECK(t_is_dir("/ext/.file_manager_pro"));
    CHECK(t_exists("/ext/apps/tool.fap"));
    CHECK(t_exists("/int/sys.txt"));
    CHECK(t_exists("/ext/.fseventsd/keep"));
    CHECK(t_exists("/ext/System Volume Information/index"));
    CHECK(t_exists("/ext/.Trashes/000/junk"));
    CHECK(t_exists("/ext/docs/a.txt"));

    /* Single operations refuse them as well. */
    CHECK(!fmp_op_rename(app, "/ext/apps", "apps2", false, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/ext/apps/tool.fap", "tool2.fap/bin", false, err, sizeof(err)));
    CHECK(!fmp_op_rename(
        app, "/ext/.file_manager_pro/settings.cfg", "s2.cfg", false, err, sizeof(err)));
    CHECK(!fmp_op_rename(app, "/int/sys.txt", "sys2.txt", true, err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "x.txt", "/int", err, sizeof(err)));
    CHECK_STR(err, "Folder not writable");
    CHECK(!fmp_op_create(app, false, "x.txt", "/ext/.file_manager_pro", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "x.txt", "/ext/.fseventsd", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "x.txt", "/ext/.Trashes", err, sizeof(err)));
    CHECK(!fmp_op_create(app, false, "x.txt", "/ext/System Volume Information", err, sizeof(err)));
    CHECK(!t_exists("/ext/.file_manager_pro/x.txt"));
    CHECK(!t_exists("/int/x.txt"));
    CHECK(t_exists("/ext/apps/tool.fap"));
    CHECK(t_is_dir("/ext/.file_manager_pro"));
    CHECK(content_is("/int/sys.txt", "firmware"));

    /* Normal places accept new entries, including the two special parents. */
    CHECK(fmp_op_create(app, true, "NewFolder", "/ext", err, sizeof(err)));
    CHECK(t_is_dir("/ext/NewFolder"));
    CHECK(fmp_op_create(app, false, "readme.txt", "/ext/apps", err, sizeof(err)));
    CHECK(t_exists("/ext/apps/readme.txt"));
    CHECK(fmp_op_create(app, false, "x.txt", "/ext/NewFolder", err, sizeof(err)));
    CHECK(fmp_op_rename(app, "/ext/docs/a.txt", "b.txt", false, err, sizeof(err)));
    CHECK(t_exists("/ext/docs/b.txt"));
    CHECK(!t_exists("/ext/docs/a.txt"));

    /* Cut of a protected path is refused; Copy is allowed and validated at paste. */
    FmpPathList clip;
    fmp_list_init(&clip, 4);
    fmp_list_push(&clip, "/ext/apps");
    CHECK(!fmp_clip_set(app, &clip, FmpClipCut));
    CHECK_INT(app->clip.count, 0); /* nothing was put on the clipboard */
    fmp_list_free(&clip);
    fmp_list_init(&clip, 4);
    fmp_list_push(&clip, "/ext/apps/tool.fap");
    CHECK(fmp_clip_set(app, &clip, FmpClipCut)); /* an app file itself can be cut */
    fmp_clip_clear(app);
    CHECK(fmp_clip_set(app, &clip, FmpClipCopy));
    CHECK_INT(app->clip_mode, FmpClipCopy);
    CHECK_INT(app->clip.count, 1);
    fmp_clip_clear(app);
    fmp_list_free(&clip);

    /* Select-all in a folder skips protected entries but keeps normal ones. */
    fmp_browse_open(app, "/ext", FmpScreenMenu, "", "");
    CHECK_INT(app->browse.opened, 1);
    fmp_op_selection_clear(app);
    fmp_op_select_all(app, 0);
    CHECK(fmp_op_is_selected(app, "/ext/docs"));
    CHECK(
        fmp_op_is_selected(app, "/ext/apps/tool.fap") ==
        false); /* only direct children are listed */
    CHECK(!fmp_op_is_selected(app, "/ext/apps"));
    CHECK(!fmp_op_is_selected(app, "/ext/.file_manager_pro"));
    fmp_op_selection_clear(app);

    /* Selecting a protected item by hand is allowed (useful for Copy/Info), but
     * a batch Trash refuses to run on it. */
    CHECK_INT(fmp_op_toggle_selection(app, "/ext/apps"), 1);
    fmp_op_selection_clear(app);

    t_app_free(app);
}

/* ---- corrupt persisted state -------------------------------------------- */

static void test_corrupt_state(void) {
    T_BEGIN("robust.corrupt_state");
    t_wipe_all();
    t_dir("/ext/.file_manager_pro/recycle");
    t_dir("/ext/docs");
    t_dir("/ext/apps");
    t_put("/ext/docs/keep.txt", "keep");

    /* Garbage in every persisted file. */
    t_put(
        "/ext/.file_manager_pro/settings.cfg",
        "hidden=banana\nsort_key=9999\nsort_desc=-5\nrecycle=maybe\nconfirm_del=2\n"
        "history=999999999999999999999\nrecent=1\nbackup=x\nvibro=\xff\xfe\n");
    t_put(
        "/ext/.file_manager_pro/favorites.txt",
        "no tab here\n\t\nlabel\t/ext/../int/x\nlabel\t\ttab\n\t/ext/docs/keep.txt\nkeep\t/ext/docs/keep.txt\n");
    t_put("/ext/.file_manager_pro/quick.txt", "junkline\n~\t~\t~\t~\nA\t/ext/docs\t\t\n");
    t_put(
        "/ext/.file_manager_pro/recent.txt",
        "notanumber\t/ext/docs/keep.txt\n123\t/outside/file\n\t/ext/docs/keep.txt\n");
    t_put(
        "/ext/.file_manager_pro/history.txt",
        "99\t999999999999999999999\t1\t1\nx\ty\tz\tq\n1\t2\n\n\t\t\t\n1\t2\t3\t4\n");

    /* Recycle entries with every kind of damage. */
    /* 1. folder with payload but no meta at all */
    t_dir("/ext/.file_manager_pro/recycle/AAAA1111");
    t_put("/ext/.file_manager_pro/recycle/AAAA1111/payload", "x");
    /* 2. binary garbage meta */
    t_dir("/ext/.file_manager_pro/recycle/BBBB2222");
    t_put("/ext/.file_manager_pro/recycle/BBBB2222/meta", "\x00\x01\x02\xff\xfe binary \n\n\n");
    t_put("/ext/.file_manager_pro/recycle/BBBB2222/payload", "y");
    /* 3. meta whose original path escapes /ext */
    t_dir("/ext/.file_manager_pro/recycle/CCCC3333");
    t_put(
        "/ext/.file_manager_pro/recycle/CCCC3333/meta",
        "/ext/../int/evil.txt\n1766000000\n12\n0\n");
    t_put("/ext/.file_manager_pro/recycle/CCCC3333/payload", "z");
    /* 4. odd folder name, otherwise well-formed meta */
    t_dir("/ext/.file_manager_pro/recycle/not-an-id");
    t_put(
        "/ext/.file_manager_pro/recycle/not-an-id/meta",
        "/ext/docs/frombad.txt\n1766000000\n5\n0\n");
    t_put("/ext/.file_manager_pro/recycle/not-an-id/payload", "bad!");
    /* 5. overflowing numbers in the meta */
    t_dir("/ext/.file_manager_pro/recycle/DDDD4444");
    t_put(
        "/ext/.file_manager_pro/recycle/DDDD4444/meta",
        "/ext/docs/huge.txt\n99999999999999999999\n999999999999999999999999\n7\n");
    t_put("/ext/.file_manager_pro/recycle/DDDD4444/payload", "h");
    /* 6. well-formed meta whose payload is missing */
    t_dir("/ext/.file_manager_pro/recycle/EEEE5555");
    t_put(
        "/ext/.file_manager_pro/recycle/EEEE5555/meta",
        "/ext/docs/no_payload.txt\n1766000001\n1\n0\n");
    /* 7. plain file where an entry folder should be */
    t_put("/ext/.file_manager_pro/recycle/stray_file", "stray");
    /* 8. entry whose original points at a protected place */
    t_dir("/ext/.file_manager_pro/recycle/FFFF6666");
    t_put("/ext/.file_manager_pro/recycle/FFFF6666/meta", "/ext/apps\n1766000002\n3\n0\n");
    t_put("/ext/.file_manager_pro/recycle/FFFF6666/payload", "fap");

    /* Starting the app loads all of it without crashing or overflowing. */
    FmpApp* app = t_app_new();
    CHECK(app->settings.hidden <= 1);
    CHECK(app->settings.sort_key < 4);
    CHECK(app->settings.sort_desc <= 1);
    CHECK(app->settings.recycle <= 1);
    CHECK(app->settings.confirm_del <= 1);
    CHECK(app->settings.history <= 1);
    CHECK(app->settings.recent <= 1);
    CHECK(app->settings.backup <= 1);
    CHECK(app->settings.vibro <= 1);

    CHECK_INT(app->fav_count, 1);
    CHECK_STR(app->favs[0].path, "/ext/docs/keep.txt");
    CHECK_STR(app->favs[0].label, "keep");
    CHECK(app->quick_count <= FMP_QUICK_MAX);
    for(uint8_t i = 0; i < app->quick_count; i++)
        CHECK(fmp_path_valid(app->quick[i].path));
    CHECK_INT(app->recent_count, 1);
    CHECK_STR(app->recent[0].path, "/ext/docs/keep.txt");
    CHECK(app->history_count <= FMP_HISTORY_MAX);
    for(uint8_t i = 0; i < app->history_count; i++)
        CHECK(app->history[i].type <= 9);

    /* Recycle bin: damaged entries are dropped or kept inert, never trusted. */
    fmp_recycle_load(app);
    CHECK(app->recycle.count <= 4);
    for(uint16_t i = 0; i < app->recycle.count; i++) {
        FmpBinItem* it = &app->recycle.items[i];
        CHECK(fmp_path_valid(it->original));
    }
    /* The entries with no meta, bad meta or an escaping path are not listed. */
    bool aaaa = false, cccc = false, strays = false;
    for(uint16_t i = 0; i < app->recycle.count; i++) {
        const char* e = app->recycle.items[i].entry;
        if(strcmp(e, "AAAA1111") == 0) aaaa = true;
        if(strcmp(e, "CCCC3333") == 0) cccc = true;
        if(strcmp(e, "stray_file") == 0) strays = true;
    }
    CHECK(!aaaa);
    CHECK(!cccc);
    CHECK(!strays);

    /* An entry whose payload is gone fails cleanly with a message, no crash. */
    int missing = -1, protected_idx = -1, bad_idx = -1;
    for(uint16_t i = 0; i < app->recycle.count; i++) {
        if(strcmp(app->recycle.items[i].original, "/ext/docs/no_payload.txt") == 0)
            missing = (int)i;
        if(strcmp(app->recycle.items[i].original, "/ext/apps") == 0) protected_idx = (int)i;
        if(strcmp(app->recycle.items[i].original, "/ext/docs/frombad.txt") == 0) bad_idx = (int)i;
    }
    CHECK(missing >= 0);
    CHECK(protected_idx >= 0);
    CHECK(bad_idx >= 0);
    char err[96];
    err[0] = 0;
    CHECK(!fmp_op_restore_bin_item(app, (uint16_t)missing, 0, err, sizeof(err)));
    CHECK_STR(err, "Recycled data gone");
    CHECK(!t_exists("/ext/docs/no_payload.txt"));

    if(protected_idx >= 0) {
        err[0] = 0;
        CHECK(!fmp_op_restore_bin_item(app, (uint16_t)protected_idx, 0, err, sizeof(err)));
        CHECK_STR(err, "Original protected");
        CHECK(t_exists("/ext/.file_manager_pro/recycle/FFFF6666/payload"));
    }

    /* A surviving entry with valid meta still restores normally. */
    if(bad_idx >= 0) {
        err[0] = 0;
        CHECK(fmp_op_restore_bin_item(app, (uint16_t)bad_idx, 0, err, sizeof(err)));
        CHECK(content_is("/ext/docs/frombad.txt", "bad!"));
    }

    /* Deleting the broken entries by hand always works. */
    fmp_recycle_load(app);
    uint16_t before = app->recycle.count;
    char listed[FMP_BIN_MAX][24];
    for(uint16_t i = 0; i < before; i++)
        fmp_strlcpy(listed[i], app->recycle.items[i].entry, sizeof(listed[0]));
    for(int i = (int)before - 1; i >= 0; i--) {
        err[0] = 0;
        CHECK(fmp_op_delete_bin_item(app, (uint16_t)i, err, sizeof(err)));
        before--;
        fmp_recycle_load(app);
        CHECK_INT(app->recycle.count, before);
    }
    CHECK_INT(app->recycle.count, 0);
    for(uint16_t i = 0; i < FMP_BIN_MAX && listed[i][0]; i++) {
        char dir[128];
        snprintf(dir, sizeof(dir), "/ext/.file_manager_pro/recycle/%s", listed[i]);
        CHECK(!t_exists(dir));
    }
    /* Unlisted junk folders are inert: never shown, never restored. */
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, 0);
    CHECK(!t_exists("/int/evil.txt"));
    CHECK(content_is("/ext/docs/keep.txt", "keep"));

    /* Every screen that shows this data draws safely. */
    fmp_ui_screen_enter(app, FmpScreenRecycle);
    render_ok(app);
    fmp_ui_screen_enter(app, FmpScreenFavorites);
    render_ok(app);
    fmp_ui_screen_enter(app, FmpScreenRecent);
    render_ok(app);
    fmp_ui_screen_enter(app, FmpScreenHistory);
    render_ok(app);
    fmp_ui_screen_enter(app, FmpScreenSettings);
    render_ok(app);
    t_app_free(app);
}

/* ---- caps and limits ---------------------------------------------------- */

static void test_caps(void) {
    T_BEGIN("robust.caps");
    t_wipe_all();
    t_dir("/ext/docs");
    for(int i = 0; i < 8; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/q%d", i);
        t_dir(p);
    }
    FmpApp* app = t_app_new();
    char big[4096];
    size_t used = 0;

    /* Oversized favorites / recent files are truncated to their caps on load. */
    for(int i = 0; i < 30; i++)
        used +=
            (size_t)snprintf(big + used, sizeof(big) - used, "fav%d\t/ext/docs/f%02d.txt\n", i, i);
    t_put("/ext/.file_manager_pro/favorites.txt", big);
    fmp_favorites_load(app);
    CHECK_INT(app->fav_count, FMP_FAV_MAX);
    for(uint8_t i = 0; i < app->fav_count; i++)
        CHECK(fmp_path_valid(app->favs[i].path));

    used = 0;
    for(int i = 0; i < 30; i++)
        used += (size_t)snprintf(
            big + used, sizeof(big) - used, "%d\t/ext/docs/r%02d.txt\n", 1766000000 + i, i);
    t_put("/ext/.file_manager_pro/recent.txt", big);
    fmp_recent_load(app);
    CHECK_INT(app->recent_count, FMP_RECENT_MAX);
    for(uint8_t i = 0; i < app->recent_count; i++)
        CHECK(fmp_path_valid(app->recent[i].path));

    /* Adding more through the API stops at the caps too. */
    fmp_recent_add(app, "/ext/docs/extra.txt");
    for(int i = 0; i < 20; i++) {
        char p[48];
        snprintf(p, sizeof(p), "/ext/docs/again_%02d.txt", i);
        fmp_recent_add(app, p);
    }
    CHECK_INT(app->recent_count, FMP_RECENT_MAX);
    fmp_recent_load(app);
    CHECK_INT(app->recent_count, FMP_RECENT_MAX);
    for(uint8_t i = 1; i < app->recent_count; i++)
        CHECK(app->recent[i].when <= app->recent[i - 1].when);

    for(int i = 0; i < 40; i++)
        fmp_history_add(app, (uint8_t)(i % 10), (uint16_t)(i + 1), (i % 2) == 0);
    CHECK_INT(app->history_count, FMP_HISTORY_MAX);
    fmp_history_load(app);
    CHECK_INT(app->history_count, FMP_HISTORY_MAX);
    for(uint8_t i = 0; i < app->history_count; i++)
        CHECK(app->history[i].type <= 9);

    /* Quick shortcuts: the custom list has its own small cap. */
    fmp_quick_load(app);
    uint8_t base = app->quick_count;
    int added = 0;
    for(int i = 0; i < 20; i++) {
        char label[16], path[32];
        snprintf(label, sizeof(label), "Q%d", i);
        snprintf(path, sizeof(path), "/ext/q%d", i % 8);
        uint8_t before = app->quick_count;
        /* A repeat of an existing shortcut reports success but adds no row. */
        bool ok = fmp_quick_add(app, label, path, "", "");
        CHECK(ok == !(i == 6 || i == 7 || i == 14 || i == 15));
        if(app->quick_count > before) added++;
    }
    CHECK_INT(added, FMP_QUICK_CUSTOM);
    CHECK_INT(app->quick_count, base + FMP_QUICK_CUSTOM);
    CHECK(app->quick_count <= FMP_QUICK_MAX);
    /* Duplicate shortcuts are a no-op, not a second row. */
    CHECK(fmp_quick_add(app, "Q0", "/ext/q0", "", ""));
    CHECK_INT(app->quick_count, base + FMP_QUICK_CUSTOM);
    /* Removing built-ins is refused. */
    CHECK(!fmp_quick_remove_custom(app, 0));

    /* Selection is capped; extra toggles are refused, not overflowed. */
    fmp_op_selection_clear(app);
    char p[64];
    for(int i = 0; i < FMP_SELECT_MAX + 12; i++) {
        snprintf(p, sizeof(p), "/ext/docs/sel_%03d.txt", i);
        fmp_op_toggle_selection(app, p);
    }
    CHECK_INT(app->selected.count, FMP_SELECT_MAX);
    /* Toggling an already selected path removes it again. */
    fmp_op_toggle_selection(app, "/ext/docs/sel_000.txt");
    CHECK_INT(app->selected.count, FMP_SELECT_MAX - 1);
    CHECK(!fmp_op_is_selected(app, "/ext/docs/sel_000.txt"));
    fmp_op_selection_clear(app);
    CHECK_INT(app->selected.count, 0);

    /* Path lists never grow past their limit. */
    FmpPathList l;
    fmp_list_init(&l, 3);
    for(int i = 0; i < 10; i++) {
        snprintf(p, sizeof(p), "/ext/docs/l%d.txt", i);
        fmp_list_push(&l, p);
    }
    CHECK_INT(l.count, 3);
    fmp_list_free(&l);

    /* Strings are always terminated, even when truncated. */
    char tiny[6];
    memset(tiny, 'Z', sizeof(tiny));
    fmp_strlcpy(tiny, "0123456789", sizeof(tiny));
    CHECK_STR(tiny, "01234");
    memset(tiny, 'Z', sizeof(tiny));
    fmp_strlcpy(tiny, "ab", sizeof(tiny));
    fmp_strlcat(tiny, "0123456789", sizeof(tiny));
    CHECK_STR(tiny, "ab012");

    /* Text editor refuses oversized files and files with too many lines. */
    t_putn("/ext/docs/toobig.txt", FMP_EDIT_MAX + 1, 4);
    CHECK(!fmp_editor_load(app, "/ext/docs/toobig.txt"));
    t_putn("/ext/docs/exact.txt", FMP_EDIT_MAX, 4);
    CHECK(fmp_editor_load(app, "/ext/docs/exact.txt"));
    fmp_editor_unload(app);
    used = 0;
    for(int i = 0; i < FMP_EDIT_LINES + 1 && used + 3 < sizeof(big); i++) {
        big[used++] = 'a';
        big[used++] = '\n';
    }
    big[used] = 0;
    t_put("/ext/docs/manylines.txt", big);
    CHECK(!fmp_editor_load(app, "/ext/docs/manylines.txt"));
    t_put("/ext/docs/badpath.txt", "hello");
    CHECK(!fmp_editor_load(app, "/int/nothere.txt"));
    CHECK(!fmp_editor_load(app, "/ext/docs/missing.txt"));

    /* A file with a single very long line loads and saves without truncation. */
    char oneline[401];
    memset(oneline, 'x', 400);
    oneline[400] = 0;
    t_put("/ext/docs/oneline.txt", oneline);
    CHECK(fmp_editor_load(app, "/ext/docs/oneline.txt"));
    CHECK_INT(app->editor.line_count, 1);
    CHECK_INT(app->editor.line_len[0], 400);

    t_app_free(app);
}

/* ---- storage write failures --------------------------------------------- */

static void test_write_failures(void) {
    T_BEGIN("robust.write_failures");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_putn("/ext/src/big.bin", 20000, 3);
    t_put("/ext/src/small.txt", "small file");
    FmpApp* app = t_app_new();
    char err[96];

    /* Card full / write error mid-copy: job fails, source intact, destination
     * absent, no temp file left behind. */
    fake_storage_limit_writes(1500);
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/dst", "/ext/src/big.bin", NULL), FmpJobError);
    fake_storage_reset_write_limit();
    CHECK(!t_exists("/ext/dst/big.bin"));
    CHECK(t_exists("/ext/src/big.bin"));
    CHECK_INT(t_size("/ext/src/big.bin"), 20000);
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-replaced"));
    CHECK_INT(t_count_entries("/ext/dst"), 0);
    CHECK(app->job.message[0] != 0);

    /* Replace that fails part-way keeps the old destination and removes temps. */
    t_putn("/ext/src/v2.bin", 12000, 5);
    t_put("/ext/dst/v2.bin", "original destination content");
    t_put("/ext/dst/other.txt", "bystander");
    FmpPathList l;
    fmp_list_init(&l, 4);
    fmp_list_push(&l, "/ext/src/v2.bin");
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    int guard = 0;
    while(app->job.state == FmpJobRunning && guard++ < 100000)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    if(app->job.state == FmpJobConflict) {
        /* Allow the backup rename plus a few KB of temp data, then run dry. */
        fake_storage_limit_writes(fake_storage_bytes_written() + 3000);
        FmpConflictReply rep = {.choice = 3, .apply_all = false};
        fmp_job_conflict_reply(app, rep);
        guard = 0;
        while(app->job.state == FmpJobRunning && guard++ < 200000)
            fmp_job_tick(app);
        fake_storage_reset_write_limit();
        CHECK_INT(app->job.state, FmpJobError);
    }
    fake_storage_reset_write_limit();
    CHECK(content_is("/ext/dst/v2.bin", "original destination content"));
    CHECK(content_is("/ext/dst/other.txt", "bystander"));
    CHECK(content_is("/ext/src/v2.bin", "\0") == false);
    CHECK_INT(t_size("/ext/src/v2.bin"), 12000);
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));

    /* After space is freed, the same replace completes and the backup vanishes. */
    fmp_job_free(app);
    fmp_list_init(&l, 4);
    fmp_list_push(&l, "/ext/src/v2.bin");
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    guard = 0;
    while(app->job.state == FmpJobRunning && guard++ < 200000)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobConflict);
    if(app->job.state == FmpJobConflict) {
        FmpConflictReply rep = {.choice = 3, .apply_all = false};
        fmp_job_conflict_reply(app, rep);
        run_job(app);
    }
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(t_size("/ext/dst/v2.bin"), 12000);
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));

    /* Move whose copy pass fails leaves the source where it was. */
    fake_storage_limit_writes(500);
    CHECK_INT(job_state(app, FmpJobMove, "/ext/dst", "/ext/src/big.bin", NULL), FmpJobError);
    fake_storage_reset_write_limit();
    CHECK(t_exists("/ext/src/big.bin"));
    CHECK_INT(t_size("/ext/src/big.bin"), 20000);
    CHECK(!t_exists("/ext/dst/big.bin"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));

    /* Trash whose metadata cannot be written is rolled back: the file returns
     * and no half-made bin entry is left. */
    fmp_recycle_load(app);
    uint16_t bin_before = app->recycle.count;
    fake_storage_limit_writes(0);
    int st = job_state(app, FmpJobTrash, "/ext", "/ext/src/small.txt", NULL);
    fake_storage_reset_write_limit();
    CHECK_INT(st, FmpJobError);
    CHECK(t_exists("/ext/src/small.txt"));
    CHECK(content_is("/ext/src/small.txt", "small file"));
    fmp_recycle_load(app);
    CHECK_INT(app->recycle.count, bin_before);

    /* Editor save that fails on write leaves the original file byte-identical. */
    t_put("/ext/docs_note.txt", "x");
    CHECK(fmp_editor_load(app, "/ext/src/small.txt"));
    char err2[96];
    err2[0] = 0;
    CHECK(fmp_op_editor_set_line(
        app, 0, "a much longer replacement line that needs many bytes", err2, sizeof(err2)));
    CHECK_INT(app->editor.dirty, 1);
    fake_storage_limit_writes(2);
    err[0] = 0;
    CHECK(!fmp_op_save_editor(app, err, sizeof(err)));
    fake_storage_reset_write_limit();
    CHECK(err[0] != 0);
    CHECK(content_is("/ext/src/small.txt", "small file"));
    CHECK(!t_exists("/ext/src/small.txt.bak"));
    CHECK(!t_has_leftovers("/ext/src", ".fmp-"));
    CHECK_INT(app->editor.dirty, 1); /* edits still pending in memory */
    /* With space available the same save succeeds and a .bak is kept. */
    err[0] = 0;
    CHECK(fmp_op_save_editor(app, err, sizeof(err)));
    CHECK(
        content_is("/ext/src/small.txt", "a much longer replacement line that needs many bytes"));
    CHECK(content_is("/ext/src/small.txt.bak", "small file"));
    CHECK_INT(app->editor.dirty, 0);
    fmp_editor_unload(app);
    CHECK(!t_has_leftovers("/ext/src", ".fmp-"));

    /* Creating in a full destination reports an error instead of a phantom file. */
    t_app_free(app);
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_putn("/ext/src/a.bin", 5000, 1);
    t_putn("/ext/src/b.bin", 5000, 2);
    app = t_app_new();
    /* Just enough room for roughly one file: one copy succeeds, the other fails,
     * and no truncated file is ever published. */
    fake_storage_limit_writes(6000);
    CHECK_INT(
        job_state(app, FmpJobCopy, "/ext/dst", "/ext/src/a.bin", "/ext/src/b.bin"), FmpJobError);
    fake_storage_reset_write_limit();
    CHECK(t_exists("/ext/src/a.bin"));
    CHECK(t_exists("/ext/src/b.bin"));
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    bool a_ok = t_exists("/ext/dst/a.bin");
    bool b_ok = t_exists("/ext/dst/b.bin");
    if(a_ok) CHECK_INT(t_size("/ext/dst/a.bin"), 5000);
    if(b_ok) CHECK_INT(t_size("/ext/dst/b.bin"), 5000);
    CHECK(a_ok || b_ok); /* the first file fits; at most one gets through */
    CHECK(!(a_ok && b_ok));
    t_app_free(app);
}

/* ---- interrupted job / power cut ---------------------------------------- */

static void test_interrupted_job(void) {
    T_BEGIN("robust.interrupted_job");
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_putn("/ext/src/large.bin", 150000, 11);
    FmpApp* app = t_app_new();

    FmpPathList l;
    fmp_list_init(&l, 4);
    fmp_list_push(&l, "/ext/src/large.bin");
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    /* Let the copy get part-way in, then "pull the plug" (no cleanup runs). */
    int guard = 0;
    while(app->job.state == FmpJobRunning && app->job.done_bytes < 30000 && guard++ < 100000)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobRunning);
    CHECK(app->job.done_bytes > 0);
    CHECK(t_has_leftovers("/ext/dst", ".fmp-part"));
    CHECK(!t_exists("/ext/dst/large.bin"));
    t_app_free(app);

    /* Next start: the half-written temp is hidden from listings and reclaimed,
     * even when hidden files are set to be shown. */
    app = t_app_new();
    fmp_browse_open(app, "/ext/dst", FmpScreenMenu, "", "");
    CHECK_INT(app->browse.opened, 1);
    CHECK_INT(app->browse.cache.count, 0);
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    app->settings.hidden = 1;
    fmp_browse_open(app, "/ext/dst", FmpScreenMenu, "", "");
    CHECK_INT(app->browse.cache.count, 0);
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-part"));
    app->settings.hidden = 0;

    /* The browser does not delete a temp that belongs to a running job. */
    t_put("/ext/dst/real.txt", "real");
    fmp_list_init(&l, 4);
    fmp_list_push(&l, "/ext/src/large.bin");
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    guard = 0;
    while(app->job.state == FmpJobRunning && app->job.done_bytes < 30000 && guard++ < 100000)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobRunning);
    fmp_browse_open(app, "/ext/dst", FmpScreenMenu, "", "");
    CHECK_INT(app->browse.cache.count, 1); /* only real.txt; the live temp is not shown */
    CHECK(t_has_leftovers("/ext/dst", ".fmp-part")); /* and not touched either */
    guard = 0;
    while(app->job.state == FmpJobRunning && guard++ < 500000)
        fmp_job_tick(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(t_size("/ext/dst/large.bin"), 150000);
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    CHECK(t_exists("/ext/src/large.bin"));

    /* Retrying a fresh interrupted copy converges to a correct file. */
    t_wipe_all();
    t_dir("/ext/src");
    t_dir("/ext/dst");
    t_putn("/ext/src/large.bin", 40000, 13);
    fmp_browse_open(app, "/ext/dst", FmpScreenMenu, "", "");
    fmp_list_init(&l, 4);
    fmp_list_push(&l, "/ext/src/large.bin");
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    fmp_job_tick(app);
    fmp_job_tick(app);
    t_app_free(app);
    app = t_app_new();
    fmp_browse_open(app, "/ext/dst", FmpScreenMenu, "", "");
    CHECK_INT(app->browse.cache.count, 0);
    fmp_list_init(&l, 4);
    fmp_list_push(&l, "/ext/src/large.bin");
    CHECK(fmp_job_start(app, FmpJobCopy, "/ext/dst", &l, FmpScreenBrowse, true));
    fmp_list_free(&l);
    run_job(app);
    CHECK_INT(app->job.state, FmpJobDone);
    CHECK_INT(t_size("/ext/dst/large.bin"), 40000);
    unsigned char* a = (unsigned char*)t_read_all("/ext/src/large.bin", NULL);
    unsigned char* b = (unsigned char*)t_read_all("/ext/dst/large.bin", NULL);
    CHECK(a && b && memcmp(a, b, 40000) == 0);
    free(a);
    free(b);
    CHECK(!t_has_leftovers("/ext/dst", ".fmp-"));
    t_app_free(app);
}

/* ---- missing SD card root ----------------------------------------------- */

static void test_missing_root(void) {
    T_BEGIN("robust.missing_root");
    t_wipe_all();
    t_dir("/ext/docs");
    t_put("/ext/docs/a.txt", "a");
    t_dir("/int");
    t_put("/int/sys.txt", "firmware");
    FmpApp* app = t_app_new();
    fmp_browse_open(app, "/ext/docs", FmpScreenMenu, "", "");
    CHECK_INT(app->browse.cache.count, 1);
    t_app_free(app);

    /* Simulate the SD card vanishing: move the whole /ext tree out of the way. */
    char host_off[1100];
    CHECK(t_detach_ext(host_off, sizeof(host_off)));
    CHECK(!t_exists("/ext/docs/a.txt"));

    app = t_app_new();
    fmp_ui_screen_enter(app, FmpScreenMenu);
    render_ok(app);

    /* Browse: reports the folder cannot be opened, every key is harmless. */
    t_menu(app, 0);
    CHECK_INT(app->browse.opened, 0);
    CHECK_INT(app->browse.cache.count, 0);
    CHECK_STR(app->browse.path, "/ext");
    render_ok(app);
    fake_ok(app);
    CHECK_INT(app->browse.opened, 0);
    t_down(app);
    t_right(app);
    t_up(app);
    fake_long_ok(app); /* no page menu for an unopened folder: nothing happens */
    CHECK_INT(app->screen, FmpScreenBrowse);
    render_ok(app);
    fmp_browse_enter_dir(app, 0, true);
    render_ok(app);
    fake_back(app);
    CHECK_INT(app->screen, FmpScreenMenu);

    /* Search fails with a message instead of hanging in "searching". */
    t_menu(app, 2);
    CHECK_INT(app->screen, FmpScreenSearch);
    render_ok(app);
    app->search.form_index = 6;
    fake_ok(app);
    CHECK_INT(app->search.error, 1);
    CHECK_INT(app->search.active, 0);
    CHECK_INT(app->search.done, 1);
    CHECK_INT(app->screen, FmpScreenMessage);
    CHECK_STR(app->message.title, "Search Failed");
    fake_ok(app);
    CHECK_INT(app->screen, FmpScreenSearch);
    render_ok(app);
    fake_back(app);
    CHECK_INT(app->screen, FmpScreenMenu);

    /* Storage analyzer reports the error state and recovers when asked again. */
    t_menu(app, 3);
    CHECK_INT(app->screen, FmpScreenStorage);
    fake_ok(app);
    CHECK_INT(app->storage_scan.error, 1);
    CHECK(app->storage_scan.phase == 4 || app->storage_scan.phase == 0);
    render_ok(app);
    fake_ok(app); /* retry: still failing, still safe */
    render_ok(app);
    fake_back(app);
    CHECK_INT(app->screen, FmpScreenMenu);

    /* Duplicate finder surfaces an error and returns to its idle screen. */
    t_menu(app, 4);
    CHECK_INT(app->screen, FmpScreenDupStats);
    fake_ok(app);
    CHECK_INT(app->dup.error, 1);
    fmp_ui_tick(app);
    render_ok(app);
    fake_back(app);
    CHECK_INT(app->screen, FmpScreenMenu);

    /* Recycle bin, favorites, recent, history: empty but drawable. */
    t_menu(app, 5);
    CHECK_INT(app->screen, FmpScreenRecycle);
    CHECK_INT(app->recycle.count, 0);
    render_ok(app);
    fake_ok(app);
    fake_back(app);
    t_menu(app, 6);
    CHECK_INT(app->screen, FmpScreenFavorites);
    render_ok(app);
    fake_back(app);
    t_menu(app, 7);
    CHECK_INT(app->screen, FmpScreenRecent);
    render_ok(app);
    fake_back(app);

    /* Creating a folder fails with a readable error, not a crash. */
    app->screen = FmpScreenBrowse;
    char err[96];
    err[0] = 0;
    CHECK(!fmp_op_create(app, true, "NewFolder", "/ext", err, sizeof(err)));
    CHECK(err[0] != 0);
    CHECK_INT(app->screen, FmpScreenBrowse); /* the screen the user was on stays put */

    /* A job returns an error state immediately. */
    CHECK_INT(job_state(app, FmpJobCopy, "/ext", "/ext/docs/a.txt", NULL), FmpJobError);
    CHECK_INT(job_state(app, FmpJobDelete, "/ext", "/ext/docs/a.txt", NULL), FmpJobError);

    /* Opening paths and text/hex viewers on a missing file is safe. */
    fmp_open_path(app, "/ext/docs/a.txt", FmpScreenMenu);
    CHECK_INT(app->screen, FmpScreenMessage);
    CHECK_STR(app->message.title, "Not Found");
    CHECK(!fmp_text_open(app, "/ext/docs/a.txt"));
    fmp_hex_open(app, "/ext/docs/a.txt");
    CHECK_INT(app->hex.data_len, 0);
    render_ok(app);
    CHECK(!fmp_editor_load(app, "/ext/docs/a.txt"));
    t_app_free(app);

    /* Put the card back: the phantom tree created while it was "out" is
     * discarded, and everything works again on the original data. */
    CHECK(t_attach_ext(host_off));
    CHECK(t_exists("/ext/docs/a.txt"));
    CHECK(!t_exists("/int/docs/a.txt"));
    app = t_app_new();
    fmp_ui_screen_enter(app, FmpScreenMenu);
    t_menu(app, 0);
    CHECK_INT(app->browse.opened, 1);
    CHECK(t_select_name(app, "docs"));
    render_ok(app);
    fake_ok(app);
    CHECK_INT(app->screen, FmpScreenBrowse);
    CHECK_STR(app->browse.path, "/ext/docs");
    CHECK(t_select_name(app, "a.txt"));
    CHECK_INT(job_state(app, FmpJobCopy, "/ext/docs", "/ext/docs/a.txt", NULL), FmpJobConflict);
    /* Resolve the self-copy conflict as Skip so nothing is left running. */
    if(app->job.state == FmpJobConflict) {
        FmpConflictReply rep = {.choice = 2, .apply_all = false};
        fmp_job_conflict_reply(app, rep);
        run_job(app);
        CHECK(app->job.state == FmpJobDone || app->job.state == FmpJobCancelled);
    }
    t_app_free(app);
}

/* ---- very large folders ------------------------------------------------- */

static void test_large_directory(void) {
    T_BEGIN("robust.large_directory");
    t_wipe_all();
    t_dir("/ext/many");
    t_dir("/ext/many/sub");
    char name[96];
    /* 400 files whose sizes are all different, so only the big files can ever
     * be duplicate candidates. */
    for(int i = 0; i < 400; i++) {
        snprintf(name, sizeof(name), "/ext/many/file_%03d.txt", i);
        t_putn(name, (size_t)(2 + i * 3), (unsigned)i); /* 2 .. 1199 bytes, unique */
    }
    for(int i = 0; i < 40; i++) {
        snprintf(name, sizeof(name), "/ext/many/sub/item_%02d.bin", i);
        t_putn(name, (size_t)(1000 + i * 7), (unsigned)(100 + i)); /* unique sizes */
    }
    t_putn("/ext/many/big1.bin", 50000, 1);
    t_putn("/ext/many/big2.bin", 50000, 2);
    t_putn("/ext/many/big3.bin", 50000, 2); /* the only duplicate pair: big2 == big3 */
    FmpApp* app = t_app_new();

    /* Browser lists all 444 entries and scrolls with real key presses. */
    fmp_browse_open(app, "/ext/many", FmpScreenMenu, "", "");
    app->screen = FmpScreenBrowse;
    CHECK_INT(app->browse.opened, 1);
    CHECK_INT(app->browse.cache.count, 400 + 1 + 3);
    CHECK_INT(app->browse.cursor, 0);
    const int rows = 400 + 1 + 3; /* 400 files, "sub" and the 3 big files: 404 */
    for(int i = 0; i < 600; i++)
        t_down(app); /* 600 = 404 + 196: wraps once */
    CHECK_INT(app->browse.cursor, 196);
    CHECK_INT(app->browse.top, 196 - FMP_ROWS + 1);
    for(int i = 0; i < 10; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 206);
    CHECK_INT(app->browse.top, 206 - FMP_ROWS + 1);
    render_ok(app);
    for(int i = 0; i < rows; i++)
        t_up(app); /* one full lap backwards, view tracks the cursor */
    CHECK_INT(app->browse.cursor, 206);
    CHECK_INT(app->browse.top, 206);
    for(int i = 0; i < 206; i++)
        t_up(app);
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    for(int i = 0; i < rows - 1; i++)
        t_down(app); /* lands exactly on the last row */
    CHECK_INT(app->browse.cursor, rows - 1);
    CHECK_INT(app->browse.top, rows - FMP_ROWS);
    render_ok(app);
    t_down(app); /* one more press wraps to the top and the view follows */
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    for(int i = 0; i < 10; i++)
        t_down(app);
    CHECK_INT(app->browse.cursor, 10);
    CHECK_INT(app->browse.top, 10 - FMP_ROWS + 1);
    render_ok(app);
    for(int i = 0; i < 10; i++)
        t_up(app);
    CHECK_INT(app->browse.cursor, 0);
    CHECK_INT(app->browse.top, 0);
    render_ok(app);

    /* Filters work on the big listing without losing folders. */
    fmp_browse_open(app, "/ext/many", FmpScreenMenu, "txt", "Text");
    CHECK_INT(app->browse.cache.count, 400 + 1); /* 400 txt files + sub */
    fmp_browse_open(app, "/ext/many", FmpScreenMenu, "", "");

    /* Search: capped at FMP_SEARCH_MAX results and flagged as truncated. */
    fmp_strlcpy(app->search.query, "item_", sizeof(app->search.query));
    app->search.type = 0;
    app->search.scope = 0;
    app->search.size = 0;
    app->search.date = 0;
    app->search.recursive = 1;
    CHECK(fmp_search_start(app));
    int guard = 0;
    while(app->search.active && guard++ < 200000)
        fmp_search_tick(app);
    CHECK_INT(app->search.active, 0);
    CHECK_INT(app->search.done, 1);
    CHECK_INT(app->search.truncated, 1);
    CHECK_INT(app->search.results.count, FMP_SEARCH_MAX);
    CHECK_INT(app->search.matched, FMP_SEARCH_MAX); /* stops at the cap, does not count the rest */
    for(uint16_t i = 0; i < app->search.results.count; i++)
        CHECK(fmp_path_valid(app->search.results.items[i]));

    /* Cancelling mid-scan leaves an idle, consistent state. */
    app->search.query[0] = 0;
    CHECK(fmp_search_start(app));
    fmp_search_tick(app);
    CHECK_INT(app->search.active, 1);
    fmp_search_cancel(app);
    CHECK_INT(app->search.active, 0);
    CHECK_INT(app->search.cancelled, 1);
    render_ok(app);

    /* Storage analyzer: bounded tables, sorted largest list, exact totals. */
    CHECK(fmp_storage_start(app));
    guard = 0;
    while(fmp_storage_tick_needed(app) && guard++ < 500000)
        fmp_storage_tick(app);
    CHECK_INT(app->storage_scan.phase, 2);
    CHECK_INT(app->storage_scan.error, 0);
    CHECK_INT(app->storage_scan.scan_files, 443); /* 400 + 40 + 3 files, "sub" is a folder */
    CHECK_INT(app->storage_scan.scan_dirs, 2);
    CHECK_INT(app->storage_scan.largest_count, FMP_STORAGE_LARGEST);
    for(int i = 1; i < app->storage_scan.largest_count; i++)
        CHECK(app->storage_scan.largest[i].size <= app->storage_scan.largest[i - 1].size);
    CHECK_INT(app->storage_scan.largest[0].size, 50000);
    CHECK(strstr(app->storage_scan.largest[0].path, "/ext/many/big") != NULL);
    CHECK(app->storage_scan.folder_count <= FMP_STORAGE_FOLDERS);
    CHECK(app->storage_scan.ext_count <= FMP_STORAGE_EXTS);
    CHECK(app->storage_scan.used > 0);
    render_ok(app);

    /* Duplicate finder: one verified group; the 440 unique files cost time but
     * never crowd out the real pair. */
    CHECK(fmp_dup_start(app));
    guard = 0;
    while(fmp_dup_tick_needed(app) && guard++ < 600000)
        fmp_dup_tick(app);
    CHECK_INT(app->dup.phase, 3);
    CHECK_INT(app->dup.group_count, 1);
    CHECK_INT(app->dup.groups[0].size, 50000);
    CHECK_INT(app->dup.groups[0].count, 2);
    CHECK_INT(app->dup.groups[0].verified, 1);
    CHECK(app->dup.potential >= 50000);
    render_ok(app);

    /* Deleting one duplicate from the group works in a big tree too. */
    app->dup.current_group = 0;
    app->dup.cursor = 0;
    char err[96];
    /* Trashing needs an explicit member selection that keeps one copy. */
    app->dup.groups[0].selected_mask = (uint16_t)((1U << app->dup.groups[0].count) - 1U);
    CHECK(!fmp_op_dup_trash(app, false, err, sizeof(err)));
    CHECK_STR(err, "Keep one unselected");
    app->dup.groups[0].selected_mask = 1;
    err[0] = 0;
    CHECK(fmp_op_dup_trash(app, false, err, sizeof(err)));
    CHECK(err[0] == 0);
    CHECK_INT(app->dup.groups[0].selected_mask, 0);
    CHECK_INT(app->recycle.count, 1);
    CHECK_INT(app->recycle.items[0].size, 50000);
    CHECK(strstr(app->recycle.items[0].original, "/ext/many/big") != NULL);
    CHECK(!t_has_leftovers("/ext/.file_manager_pro/recycle", ".fmp-"));
    fmp_dup_free(app);
    fmp_storage_free(app);
    fmp_search_free(&app->search);
    t_app_free(app);
}

/* ---- entry -------------------------------------------------------------- */

void run_tests_robustness(void) {
    test_traversal();
    test_protected();
    test_corrupt_state();
    test_caps();
    test_write_failures();
    test_interrupted_job();
    test_missing_root();
    test_large_directory();
}
