/* Unit tests: string/path utilities, formatting, types, persistence. */
#include "test_common.h"

static void test_paths(void) {
    T_BEGIN("util.paths");
    CHECK(fmp_path_valid("/ext"));
    CHECK(fmp_path_valid("/ext/a.txt"));
    CHECK(fmp_path_valid("/int/apps_data/x"));
    CHECK(!fmp_path_valid(NULL));
    CHECK(!fmp_path_valid(""));
    CHECK(!fmp_path_valid("ext/a"));
    CHECK(!fmp_path_valid("/ext/"));
    CHECK(!fmp_path_valid("/ext//a"));
    CHECK(!fmp_path_valid("/ext/./a"));
    CHECK(!fmp_path_valid("/ext/a/../b"));
    CHECK(!fmp_path_valid("/ext/.."));
    CHECK(!fmp_path_valid("/sd/a"));
    CHECK(!fmp_path_valid("/extx/a"));
    CHECK(!fmp_path_valid("/external"));
    char big[FMP_PATH_MAX + 40];
    memset(big, 'a', sizeof(big));
    memcpy(big, "/ext/", 5);
    big[FMP_PATH_MAX] = 0;
    CHECK(!fmp_path_valid(big)); /* FMP_PATH_MAX characters: too long */
    big[FMP_PATH_MAX - 1] = 0;
    CHECK(!fmp_path_valid(
        big)); /* one 250-character segment exceeds the 200-character segment cap */
    strcpy(big, "/ext/");
    for(int i = 0; i < 40; i++)
        strcat(big, "abcde/");
    strcat(big, "abcdefghij");
    CHECK_INT(strlen(big), FMP_PATH_MAX - 1);
    CHECK(fmp_path_valid(big)); /* longest allowed: 255 characters in ordinary segments */
    big[FMP_PATH_MAX - 1] = 'a';
    big[FMP_PATH_MAX] = 'a';
    big[FMP_PATH_MAX + 1] = 0;
    CHECK(!fmp_path_valid(big)); /* 257 characters: too long again */
    strcpy(big, "/ext/");
    memset(big + 5, 'x', 200);
    big[205] = 0;
    CHECK(fmp_path_valid(big)); /* 200-character segment is the maximum */
    big[205] = 'x';
    big[206] = 0;
    CHECK(!fmp_path_valid(big)); /* 201-character segment is refused */

    char norm[FMP_PATH_MAX];
    CHECK(fmp_path_normalize("/ext//a/./b/../c", norm, sizeof(norm)));
    CHECK_STR(norm, "/ext/a/c");
    CHECK(fmp_path_normalize("/", norm, sizeof(norm)));
    CHECK_STR(norm, "/");
    CHECK(fmp_path_normalize("/ext/..", norm, sizeof(norm)));
    CHECK_STR(norm, "/");
    CHECK(!fmp_path_normalize("/ext/../..", norm, sizeof(norm))); /* cannot climb above the root */
    CHECK(!fmp_path_normalize("ext/a", norm, sizeof(norm)));
    CHECK(!fmp_path_normalize("/ext/a", norm, 4)); /* no room */

    char joined[FMP_PATH_MAX];
    CHECK(fmp_path_join(joined, sizeof(joined), "/ext", "a.txt"));
    CHECK_STR(joined, "/ext/a.txt");
    CHECK(fmp_path_join(joined, sizeof(joined), "/", "a"));
    CHECK_STR(joined, "/a");
    CHECK(fmp_path_join(joined, sizeof(joined), "/ext/", "b"));
    CHECK_STR(joined, "/ext/b"); /* a trailing slash on the folder is trimmed */
    CHECK(!fmp_path_join(joined, 6, "/ext", "abcdef"));
    CHECK(!fmp_path_join(joined, sizeof(joined), NULL, "x"));
    /* A joined name must be exactly one plain component (no traversal, no slashes). */
    CHECK(!fmp_path_join(joined, sizeof(joined), "/ext", ".."));
    CHECK(!fmp_path_join(joined, sizeof(joined), "/ext", "."));
    CHECK(!fmp_path_join(joined, sizeof(joined), "/ext", "a/b"));
    CHECK(!fmp_path_join(joined, sizeof(joined), "/ext", ""));
    CHECK(!fmp_path_join(joined, sizeof(joined), "/ext", "../int/x"));
    CHECK(!fmp_path_join(joined, sizeof(joined), "/", ".."));

    CHECK_STR(fmp_basename("/ext/a/b.txt"), "b.txt");
    CHECK_STR(fmp_basename("/ext/a/"), "");
    CHECK_STR(fmp_basename("plain"), "plain");
    char dir[FMP_PATH_MAX];
    fmp_dirname("/ext/a/b.txt", dir, sizeof(dir));
    CHECK_STR(dir, "/ext/a");
    fmp_dirname("/a", dir, sizeof(dir));
    CHECK_STR(dir, "/");
    fmp_dirname("plain", dir, sizeof(dir));
    CHECK_STR(dir, ".");

    CHECK(fmp_path_is_descendant("/ext/a", "/ext/a/b"));
    CHECK(fmp_path_is_descendant("/ext/a", "/ext/a"));
    CHECK(!fmp_path_is_descendant("/ext/a", "/ext/ab"));
    CHECK(!fmp_path_is_descendant("/ext/a", "/ext"));

    /* Write protection: roots, internal storage, app data, OS metadata. */
    CHECK(!fmp_path_writable("/ext"));
    CHECK(!fmp_path_writable("/int"));
    CHECK(!fmp_path_writable("/int/anything"));
    CHECK(!fmp_path_writable("/ext/.file_manager_pro"));
    CHECK(!fmp_path_writable("/ext/.file_manager_pro/recycle"));
    CHECK(
        fmp_path_writable("/ext/.file_manager_proX")); /* only the real app folder is protected */
    CHECK(fmp_path_writable(
        "/ext/.file_manager_proX/file")); /* prefix check respects folder boundaries */
    CHECK(!fmp_path_writable("/ext/.fseventsd/x"));
    CHECK(!fmp_path_writable("/ext/.Trashes/x"));
    CHECK(!fmp_path_writable("/ext/System Volume Information/x"));
    CHECK(!fmp_path_writable("/ext/apps"));
    CHECK(fmp_path_writable("/ext/apps/foo.fap"));
    CHECK(fmp_path_writable("/ext/notes/a.txt"));
    CHECK(!fmp_path_writable("/ext/../int/x"));
    CHECK(!fmp_path_writable("relative"));

    /* File names. */
    CHECK(fmp_name_valid("a.txt"));
    CHECK(fmp_name_valid("My File (1).txt"));
    CHECK(fmp_name_valid(".hidden"));
    CHECK(fmp_name_valid("a..b"));
    CHECK(!fmp_name_valid(""));
    CHECK(!fmp_name_valid(NULL));
    CHECK(!fmp_name_valid("."));
    CHECK(!fmp_name_valid(".."));
    CHECK(!fmp_name_valid("a/b"));
    CHECK(!fmp_name_valid("a\\b"));
    CHECK(!fmp_name_valid("a:b"));
    CHECK(!fmp_name_valid("a*b"));
    CHECK(!fmp_name_valid("a?b"));
    CHECK(!fmp_name_valid("a\"b"));
    CHECK(!fmp_name_valid("a<b"));
    CHECK(!fmp_name_valid("a>b"));
    CHECK(!fmp_name_valid("a|b"));
    CHECK(!fmp_name_valid("trail "));
    CHECK(!fmp_name_valid(" lead"));
    CHECK(!fmp_name_valid("trail."));
    CHECK(!fmp_name_valid("tab\tname"));
    CHECK(!fmp_name_valid("nl\nname"));
    char nm[FMP_PATH_MAX + 8];
    memset(nm, 'n', sizeof(nm));
    nm[FMP_PATH_MAX - 16] = 0;
    CHECK(!fmp_name_valid(nm)); /* 240 chars is above the limit */
    nm[201] = 0;
    CHECK(!fmp_name_valid(nm)); /* one over the 200-char segment limit is refused */
    nm[200] = 0;
    CHECK(fmp_name_valid(nm)); /* exactly the limit fmp_path_valid() accepts */
    CHECK(fmp_name_is_hidden(".foo"));
    CHECK(!fmp_name_is_hidden("foo"));
    CHECK(!fmp_name_is_hidden("."));
    CHECK(!fmp_name_is_hidden(".."));
    CHECK(!fmp_name_is_hidden(NULL));
}

static void test_format(void) {
    T_BEGIN("util.format");
    char buf[64];
    fmp_human_size(0, buf, sizeof(buf));
    CHECK_STR(buf, "0 B");
    fmp_human_size(1, buf, sizeof(buf));
    CHECK_STR(buf, "1 B");
    fmp_human_size(1023, buf, sizeof(buf));
    CHECK_STR(buf, "1023 B");
    fmp_human_size(1024, buf, sizeof(buf));
    CHECK_STR(buf, "1.0 KB");
    fmp_human_size(1536, buf, sizeof(buf));
    CHECK_STR(buf, "1.5 KB");
    fmp_human_size(10 * 1024 + 512, buf, sizeof(buf)); /* 10.5 KB -> two digits, no decimal */
    CHECK_STR(buf, "10 KB");
    fmp_human_size(1572864, buf, sizeof(buf));
    CHECK_STR(buf, "1.5 MB");
    fmp_human_size(10ULL * 1024 * 1024, buf, sizeof(buf));
    CHECK_STR(buf, "10 MB");
    fmp_human_size(1024ULL * 1024 * 1024 + 512ULL * 1024 * 1024, buf, sizeof(buf));
    CHECK_STR(buf, "1.5 GB");
    fmp_human_size(3ULL * 1024 * 1024 * 1024 * 1024, buf, sizeof(buf));
    CHECK_STR(buf, "3.0 TB");
    fmp_human_size(9ULL * 1024 * 1024 * 1024 * 1024, buf, sizeof(buf));
    CHECK_STR(buf, "9.0 TB");

    fmp_format_date(0, buf, sizeof(buf));
    CHECK_STR(buf, "Unknown");
    fmp_format_time(0, buf, sizeof(buf));
    CHECK_STR(buf, "Unknown time");
    fmp_format_date(1766000000U, buf, sizeof(buf));
    CHECK_STR(buf, "17 Dec 2025");
    fmp_format_time(1766000000U, buf, sizeof(buf));
    CHECK_STR(buf, "17 Dec 19:33");
    fmp_format_date(1709164800U, buf, sizeof(buf)); /* leap day */
    CHECK_STR(buf, "29 Feb 2024");
    fmp_format_date(946684800U, buf, sizeof(buf));
    CHECK_STR(buf, "01 Jan 2000");
    fmp_format_date(4102444800U, buf, sizeof(buf));
    CHECK_STR(buf, "01 Jan 2100");
    fmp_format_date(
        4107542400U, buf, sizeof(buf)); /* 2100 is not a leap year: 28 Feb + 1 day = 1 Mar */
    CHECK_STR(buf, "01 Mar 2100");
    fmp_format_date(4294967295U, buf, sizeof(buf));
    CHECK_STR(buf, "07 Feb 2106");
    fmp_format_time(4294967295U, buf, sizeof(buf));
    CHECK_STR(buf, "07 Feb 06:28");
    fmp_format_time(86399U, buf, sizeof(buf));
    CHECK_STR(buf, "01 Jan 23:59");
    fmp_format_time(86400U, buf, sizeof(buf));
    CHECK_STR(buf, "02 Jan 00:00");

    fmp_fit_text("abc", buf, 21, 0);
    CHECK_STR(buf, "abc");
    fmp_fit_text("0123456789", buf, 10, 0);
    CHECK_STR(buf, "0123456789");
    fmp_fit_text("0123456789", buf, 6, 0);
    CHECK_STR(buf, "0123..");
    fmp_fit_text("0123456789", buf, 6, 1);
    CHECK_STR(buf, "6789..");
    fmp_fit_text("ab\x01z", buf, 21, 0);
    CHECK_STR(buf, "ab?z");
    fmp_fit_text("longtext", buf, 2, 0);
    CHECK_STR(buf, "..");
    fmp_fit_text(NULL, buf, 5, 0);
    CHECK_STR(buf, "");

    char lines[3][25];
    fmp_wrap_text("hello world this is a long sentence to wrap", lines, 3, 10);
    CHECK_STR(lines[0], "hello");
    CHECK_STR(lines[1], "world this");
    CHECK_STR(lines[2], "is a long");
    fmp_wrap_text("abcdefghijklmnop rest", lines, 3, 8);
    CHECK_STR(lines[0], "abcdefgh");
    CHECK_STR(lines[1], "ijklmnop");
    CHECK_STR(lines[2], "rest");
    fmp_wrap_text("", lines, 3, 10);
    CHECK_STR(lines[0], "");

    fmp_hex_u32(0x1A2B, buf, sizeof(buf));
    CHECK_STR(buf, "0x00001A2B");
    uint32_t off = 0;
    CHECK(fmp_parse_offset("123", &off));
    CHECK_INT(off, 123);
    CHECK(fmp_parse_offset(" 42 ", &off));
    CHECK_INT(off, 42);
    CHECK(fmp_parse_offset("0x1F", &off));
    CHECK_INT(off, 31);
    CHECK(fmp_parse_offset("1Fh", &off));
    CHECK_INT(off, 31);
    CHECK(fmp_parse_offset("ff", &off));
    CHECK_INT(off, 255);
    CHECK(!fmp_parse_offset("", &off));
    CHECK(!fmp_parse_offset("0x", &off));
    CHECK(!fmp_parse_offset("12x", &off));
    CHECK(!fmp_parse_offset("12 34", &off));
    CHECK(!fmp_parse_offset("-1", &off));
    CHECK(!fmp_parse_offset("99999999999999999999", &off));
    CHECK(!fmp_parse_offset(NULL, &off));

    fmp_str_tolower(buf, "AbC.TXT", sizeof(buf));
    CHECK_STR(buf, "abc.txt");
    CHECK(fmp_str_icontains("Hello World", "world"));
    CHECK(fmp_str_icontains("abc", ""));
    CHECK(!fmp_str_icontains("abc", "xyz"));

    /* Path lists */
    FmpPathList list;
    fmp_list_init(&list, 3);
    CHECK(fmp_list_push(&list, "/ext/a"));
    CHECK(fmp_list_push(&list, "/ext/a")); /* duplicate: accepted but stored once */
    CHECK_INT(list.count, 1);
    CHECK(fmp_list_push(&list, "/ext/b"));
    CHECK(fmp_list_push(&list, "/ext/c"));
    CHECK(!fmp_list_push(&list, "/ext/d")); /* limit reached */
    CHECK_INT(list.count, 3);
    CHECK(fmp_list_contains(&list, "/ext/b"));
    CHECK(fmp_list_contains(&list, "/ext/c"));
    CHECK(!fmp_list_contains(&list, "/ext/d"));
    fmp_list_free(&list);
    CHECK(list.items == NULL);
}

static void test_types(void) {
    T_BEGIN("util.types");
    CHECK_INT(fmp_type_from_name("x.nfc", false), FmpTypeNfc);
    CHECK_INT(fmp_type_from_name("x.IR", false), FmpTypeIr);
    CHECK_INT(fmp_type_from_name("x.sub", false), FmpTypeSubghz);
    CHECK_INT(fmp_type_from_name("x.fap", false), FmpTypeApp);
    CHECK_INT(fmp_type_from_name("x.txt", false), FmpTypeText);
    CHECK_INT(fmp_type_from_name("x.md", false), FmpTypeText);
    CHECK_INT(fmp_type_from_name("x.cfg", false), FmpTypeConfig);
    CHECK_INT(fmp_type_from_name("x.json", false), FmpTypeConfig);
    CHECK_INT(fmp_type_from_name("x.png", false), FmpTypeImage);
    CHECK_INT(fmp_type_from_name("x.bmp", false), FmpTypeImage);
    CHECK_INT(fmp_type_from_name("x.bin", false), FmpTypeUnknown);
    CHECK_INT(fmp_type_from_name("README", false), FmpTypeUnknown);
    CHECK_INT(fmp_type_from_name(".txt", false), FmpTypeUnknown); /* dot-file, no extension */
    CHECK_INT(fmp_type_from_name("x.txt", true), FmpTypeFolder);
    CHECK_STR(fmp_ext("/ext/a/b.TXT"), "TXT");
    CHECK_STR(fmp_ext("README"), "");
    CHECK_STR(fmp_ext(".profile"), "");
    CHECK_STR(fmp_ext("a.tar.gz"), "gz");
    CHECK(fmp_ext_in_list("TXT", "txt,md"));
    CHECK(fmp_ext_in_list("md", "txt, md"));
    CHECK(fmp_ext_in_list("bin", "")); /* empty filter accepts everything */
    CHECK(fmp_ext_in_list("bin", "*"));
    CHECK(!fmp_ext_in_list("bin", "txt,md"));
    for(int t = 0; t < FmpTypeCount; t++) {
        CHECK(fmp_type_label((FmpFileType)t) != NULL);
        CHECK(strlen(fmp_type_label((FmpFileType)t)) > 0);
        CHECK(strlen(fmp_type_short((FmpFileType)t)) > 0);
    }
}

static void test_persistence(void) {
    T_BEGIN("persistence.settings");
    t_wipe_all();
    FmpApp* app = t_app_new();
    CHECK(app != NULL);
    /* Defaults */
    CHECK_INT(app->settings.recycle, 1);
    CHECK_INT(app->settings.confirm_del, 1);
    CHECK_INT(app->settings.sort_key, FmpSortName);
    CHECK_INT(app->settings.vibro, 1);
    app->settings.hidden = 1;
    app->settings.sort_key = FmpSortSize;
    app->settings.sort_desc = 1;
    app->settings.recycle = 0;
    app->settings.backup = 0;
    fmp_settings_save(app);
    t_app_free(app);

    app = t_app_new();
    CHECK_INT(app->settings.hidden, 1);
    CHECK_INT(app->settings.sort_key, FmpSortSize);
    CHECK_INT(app->settings.sort_desc, 1);
    CHECK_INT(app->settings.recycle, 0);
    CHECK_INT(app->settings.backup, 0);
    CHECK_INT(app->settings.confirm_del, 1);
    CHECK(t_exists(FMP_SETTINGS_FILE));
    /* Saving twice replaces the file (storage_common_rename overwrite path). */
    app->settings.vibro = 0;
    fmp_settings_save(app);
    t_app_free(app);
    app = t_app_new();
    CHECK_INT(app->settings.vibro, 0);
    /* Corrupt values fall back safely. */
    t_put(FMP_SETTINGS_FILE, "sort_key=99\nrecycle=7\nhidden=x\n");
    fmp_settings_load(app);
    CHECK_INT(app->settings.sort_key, FmpSortName);
    CHECK_INT(app->settings.recycle, 1);
    CHECK_INT(app->settings.hidden, 0);
    t_app_free(app);

    T_BEGIN("persistence.favorites");
    t_wipe_all();
    app = t_app_new();
    t_dir("/ext/favdir");
    t_put("/ext/favdir/note.txt", "hi");
    CHECK(fmp_favorites_add(app, "/ext/favdir", "My Folder"));
    CHECK(fmp_favorites_add(app, "/ext/favdir/note.txt", "My Note"));
    CHECK(fmp_favorites_add(app, "/ext/favdir", "Duplicate is a no-op"));
    CHECK_INT(app->fav_count, 2);
    CHECK(!fmp_favorites_add(app, "/ext/../int/x", "bad path"));
    CHECK_INT(app->fav_count, 2);
    CHECK_STR(app->favs[0].label, "My Folder");
    CHECK_INT(app->favs[0].is_dir, 1);
    CHECK_INT(app->favs[1].is_dir, 0);
    for(int i = 2; i < FMP_FAV_MAX; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/favdir/f%d.txt", i);
        CHECK(fmp_favorites_add(app, p, NULL));
    }
    CHECK_INT(app->fav_count, FMP_FAV_MAX);
    CHECK(!fmp_favorites_add(app, "/ext/favdir/overflow.txt", "too many"));
    /* Label with tab/newline gets sanitised. */
    CHECK(fmp_favorites_remove(app, 1));
    CHECK(fmp_favorites_add(app, "/ext/favdir/tab.txt", "a\tb\nc"));
    CHECK_STR(app->favs[app->fav_count - 1].label, "a b c");
    t_app_free(app);
    app = t_app_new();
    CHECK_INT(app->fav_count, FMP_FAV_MAX);
    CHECK_STR(app->favs[0].label, "My Folder");
    CHECK(fmp_favorites_remove(app, 0));
    CHECK(!fmp_favorites_remove(app, 99));
    t_app_free(app);

    /* Hand-edited metadata cannot inject internal-storage shortcuts: both the
     * favourites and the quick-access loader only accept /ext paths. */
    t_put(FMP_FAV_FILE, "IntFile\t/int/settings.txt\nIntDir\t/int\nGood\t/ext/favdir\n");
    t_put(FMP_QUICK_FILE, "IntQuick\t/int\t\t\nGoodQuick\t/ext/favdir\t\t\n");
    app = t_app_new();
    CHECK_INT(app->fav_count, 1);
    CHECK_STR(app->favs[0].path, "/ext/favdir");
    bool int_quick = false, good_quick = false;
    for(uint8_t i = 0; i < app->quick_count; i++) {
        if(strncmp(app->quick[i].path, "/int", 4) == 0) int_quick = true;
        if(strcmp(app->quick[i].path, "/ext/favdir") == 0 && !app->quick[i].builtin)
            good_quick = true;
    }
    CHECK(!int_quick);
    CHECK(good_quick);
    t_app_free(app);

    T_BEGIN("persistence.quick");
    t_wipe_all();
    t_dir("/ext/apps");
    t_dir("/ext/nfc");
    t_dir("/ext/notes");
    t_put("/ext/nfc/a.nfc", "x");
    app = t_app_new();
    /* Detected folders become browse shortcuts; missing ones become type searches. */
    bool apps_ok = false, nfc_dir = false, nfc_search = false, notes_ok = false, ir_search = false;
    for(uint8_t i = 0; i < app->quick_count; i++) {
        FmpQuickItem* q = &app->quick[i];
        if(strcmp(q->path, "/ext/apps") == 0 && q->mode == 0 && strcmp(q->filter, "") == 0)
            apps_ok = true;
        if(strcmp(q->path, "/ext/nfc") == 0 && q->mode == 0 && strcmp(q->filter, "nfc") == 0)
            nfc_dir = true;
        if(strcmp(q->filter, "nfc") != 0 && q->mode == 1 && q->search_type == FmpTypeNfc)
            nfc_search = true;
        if(strcmp(q->path, "/ext/notes") == 0 && q->mode == 0) notes_ok = true;
        if(q->mode == 1 && q->search_type == FmpTypeIr) ir_search = true;
    }
    CHECK(apps_ok);
    CHECK(nfc_dir);
    CHECK(!nfc_search); /* /ext/nfc exists, so no fallback search shortcut */
    CHECK(notes_ok);
    CHECK(ir_search); /* /ext/infrared does not exist */
    int builtin_count = app->quick_count;
    CHECK(builtin_count >= 6);

    CHECK(fmp_quick_add(app, "Docs", "/ext/notes", "", ""));
    CHECK(fmp_quick_add(app, "Docs again", "/ext/notes", "", "")); /* same path: no duplicate */
    CHECK_INT(app->quick_count, builtin_count + 1);
    CHECK(!fmp_quick_add(app, "Missing", "/ext/nope", "", ""));
    CHECK(!fmp_quick_add(app, "Bad", "/ext/../etc", "", ""));
    CHECK(!fmp_quick_add(app, "", "/ext/notes", "", ""));
    for(int i = 1; i < FMP_QUICK_CUSTOM + 2; i++) {
        char d[64], l[32];
        snprintf(d, sizeof(d), "/ext/q%d", i);
        snprintf(l, sizeof(l), "Q%d", i);
        t_dir(d);
        fmp_quick_add(app, l, d, "", "");
    }
    int custom = 0;
    for(uint8_t i = 0; i < app->quick_count; i++)
        if(!app->quick[i].builtin) custom++;
    CHECK_INT(custom, FMP_QUICK_CUSTOM);
    CHECK(app->quick_count <= FMP_QUICK_MAX);
    if(!t_exists("/ext/q1")) {
        /* first custom slot was "Docs" (/ext/notes) */
    }
    t_app_free(app);
    app = t_app_new();
    int custom2 = 0;
    for(uint8_t i = 0; i < app->quick_count; i++)
        if(!app->quick[i].builtin) custom2++;
    CHECK_INT(custom2, FMP_QUICK_CUSTOM);
    /* Remove a builtin: refused. Remove first custom: allowed and persisted. */
    CHECK(!fmp_quick_remove_custom(app, 0));
    uint8_t idx = 0;
    for(uint8_t i = 0; i < app->quick_count; i++)
        if(!app->quick[i].builtin) {
            idx = i;
            break;
        }
    CHECK(fmp_quick_remove_custom(app, idx));
    CHECK_INT(app->quick_count, builtin_count + FMP_QUICK_CUSTOM - 1);
    t_app_free(app);
    app = t_app_new();
    int custom3 = 0;
    for(uint8_t i = 0; i < app->quick_count; i++) {
        if(!app->quick[i].builtin) {
            custom3++;
            CHECK(
                strcmp(app->quick[i].path, "/ext/notes") !=
                0); /* the removed "Docs" entry stays gone */
        }
    }
    CHECK_INT(custom3, FMP_QUICK_CUSTOM - 1);
    t_app_free(app);

    T_BEGIN("persistence.recent_history");
    t_wipe_all();
    app = t_app_new();
    for(int i = 0; i < FMP_RECENT_MAX + 5; i++) {
        char p[64];
        snprintf(p, sizeof(p), "/ext/r%d.txt", i);
        fmp_recent_add(app, p);
    }
    CHECK_INT(app->recent_count, FMP_RECENT_MAX);
    CHECK_STR(app->recent[0].path, "/ext/r12.txt"); /* newest first */
    fmp_recent_add(app, "/ext/r10.txt"); /* re-adding moves to front, no dup */
    CHECK_INT(app->recent_count, FMP_RECENT_MAX);
    CHECK_STR(app->recent[0].path, "/ext/r10.txt");
    CHECK(!fmp_recent_remove(app, FMP_RECENT_MAX));
    CHECK(fmp_recent_remove(app, 0));
    CHECK_STR(app->recent[0].path, "/ext/r12.txt");
    app->settings.recent = 0;
    fmp_recent_add(app, "/ext/ignored.txt");
    CHECK_STR(app->recent[0].path, "/ext/r12.txt");
    app->settings.recent = 1;
    t_app_free(app);
    app = t_app_new();
    CHECK_INT(app->recent_count, FMP_RECENT_MAX - 1);
    CHECK_STR(app->recent[0].path, "/ext/r12.txt");

    for(int i = 0; i < FMP_HISTORY_MAX + 3; i++)
        fmp_history_add(app, (uint8_t)(i % 10), (uint16_t)(i + 1), (i % 2) == 0);
    CHECK_INT(app->history_count, FMP_HISTORY_MAX);
    CHECK_INT(app->history[0].count, FMP_HISTORY_MAX + 3);
    CHECK_INT(app->history[1].count, FMP_HISTORY_MAX + 2);
    app->settings.history = 0;
    fmp_history_add(app, 0, 999, true);
    CHECK_INT(app->history[0].count, FMP_HISTORY_MAX + 3);
    app->settings.history = 1;
    CHECK_STR(fmp_history_label(0), "COPY");
    CHECK_STR(fmp_history_label(9), "OTHER");
    CHECK_STR(fmp_history_label(200), "OTHER");
    t_app_free(app);
    app = t_app_new();
    CHECK_INT(app->history_count, FMP_HISTORY_MAX);
    CHECK_INT(app->history[0].count, FMP_HISTORY_MAX + 3);
    CHECK_INT(
        app->history[0].ok,
        ((FMP_HISTORY_MAX + 3 - 1) % 2) == 0 ? 1 : 0); /* 18 -> even index 18 -> i%2==0 -> ok */
    t_app_free(app);

    T_BEGIN("persistence.atomic_write_failure");
    t_wipe_all();
    app = t_app_new();
    app->settings.recycle = 0;
    fake_storage_limit_writes(0); /* all writes fail */
    fmp_settings_save(app);
    fake_storage_reset_write_limit();
    CHECK(!t_has_leftovers(
        FMP_BASE_DIR, ".write.tmp")); /* failed temp write leaves nothing behind */
    FmpApp* app2 = t_app_new();
    CHECK_INT(
        app2->settings.recycle,
        1); /* old settings (defaults) still intact, nothing half-written */
    t_app_free(app2);
    t_app_free(app);
}

void run_tests_util(void) {
    test_paths();
    test_format();
    test_types();
    test_persistence();
}
