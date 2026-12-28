/* Shared helpers for the host test suite. */
#include "test_common.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int g_checks = 0;
int g_fails = 0;
const char* g_current_test = "";

/* ---- fixtures ----------------------------------------------------------- */

static void rm_rf_host(const char* hp) {
    struct stat st;
    if(lstat(hp, &st) != 0) return;
    if(!S_ISDIR(st.st_mode)) {
        unlink(hp);
        return;
    }
    DIR* d = opendir(hp);
    if(d) {
        struct dirent* e;
        while((e = readdir(d)) != NULL) {
            if(strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
            char child[2048];
            snprintf(child, sizeof(child), "%s/%s", hp, e->d_name);
            rm_rf_host(child);
        }
        closedir(d);
    }
    rmdir(hp);
}

void t_wipe_all(void) {
    const char* roots[] = {"/ext", "/int"};
    for(int i = 0; i < 2; i++) {
        char hp[1024];
        if(!fake_host_path(roots[i], hp, sizeof(hp))) continue;
        rm_rf_host(hp);
    }
    fake_host_mkdir("/ext");
    fake_host_mkdir("/int");
    fake_storage_reset_write_limit();
}

/* Simulates pulling the SD card: the whole /ext tree is moved aside. Anything
 * the app does afterwards lands in a fresh phantom tree with the same name. */
bool t_detach_ext(char* off_out, size_t off_size) {
    char hp[1024], off[1100];
    if(!fake_host_path("/ext", hp, sizeof(hp))) return false;
    snprintf(off, sizeof(off), "%s.off", hp);
    rm_rf_host(off);
    if(rename(hp, off) != 0) return false;
    if(off_out) snprintf(off_out, off_size, "%s", off);
    return true;
}

/* Puts the card back: the phantom tree is discarded and the real one returns. */
bool t_attach_ext(const char* off) {
    char hp[1024];
    if(!off || !fake_host_path("/ext", hp, sizeof(hp))) return false;
    rm_rf_host(hp);
    return rename(off, hp) == 0;
}

FmpApp* t_app_new(void) {
    FmpApp* app = fmp_host_alloc();
    if(!app) return NULL;
    /* The firmware loads these when their screen is first opened; the tests
     * expect them ready right after app creation, as the old startup did. */
    fmp_quick_load(app);
    fmp_favorites_load(app);
    fmp_recent_load(app);
    fmp_history_load(app);
    return app;
}

void t_app_free(FmpApp* app) {
    fmp_host_free(app);
}

void t_dir(const char* path) {
    fake_host_mkdir(path);
}

void t_put(const char* path, const char* text) {
    fake_host_write(path, text ? text : "", text ? strlen(text) : 0);
}

void t_putn(const char* path, size_t size, unsigned seed) {
    unsigned char* buf = (unsigned char*)malloc(size ? size : 1);
    uint32_t x = seed * 2654435761U + 12345U;
    for(size_t i = 0; i < size; i++) {
        x = x * 1664525U + 1013904223U;
        buf[i] = (unsigned char)(x >> 24);
    }
    fake_host_write(path, buf, size);
    free(buf);
}

bool t_exists(const char* path) {
    return fake_host_exists(path);
}

bool t_is_dir(const char* path) {
    return fake_host_is_dir(path);
}

size_t t_read(const char* path, void* out, size_t max) {
    return fake_host_read(path, out, max);
}

uint64_t t_size(const char* path) {
    return fake_host_size(path);
}

char* t_read_all(const char* path, size_t* out_len) {
    uint64_t sz = fake_host_size(path);
    if(!fake_host_exists(path)) return NULL;
    char* buf = (char*)malloc((size_t)sz + 1);
    if(!buf) return NULL;
    size_t got = fake_host_read(path, buf, (size_t)sz);
    buf[got] = 0;
    if(out_len) *out_len = got;
    return buf;
}

int t_count_entries(const char* dir) {
    return fake_host_count_entries(dir);
}

int t_count_marker(const char* dir, const char* marker) {
    char hp[1024];
    if(!fake_host_path(dir, hp, sizeof(hp))) return -1;
    DIR* d = opendir(hp);
    if(!d) return -1;
    int n = 0;
    struct dirent* e;
    while((e = readdir(d)) != NULL) {
        if(strstr(e->d_name, marker) != NULL) n++;
    }
    closedir(d);
    return n;
}

bool t_has_leftovers(const char* dir, const char* marker) {
    return t_count_marker(dir, marker) > 0;
}

/* ---- UI driving --------------------------------------------------------- */

void t_down(FmpApp* app) {
    fake_tap(app, InputKeyDown);
}

void t_up(FmpApp* app) {
    fake_tap(app, InputKeyUp);
}

void t_left(FmpApp* app) {
    fake_tap(app, InputKeyLeft);
}

void t_right(FmpApp* app) {
    fake_tap(app, InputKeyRight);
}

void t_menu(FmpApp* app, int idx) {
    fmp_ui_screen_enter(app, FmpScreenMenu);
    app->menu_index = 0;
    app->menu_top = 0;
    for(int i = 0; i < idx; i++)
        t_down(app);
    fake_ok(app);
}

void t_open_dir(FmpApp* app, const char* path) {
    fmp_browse_open(app, path, FmpScreenMenu, "", "");
    app->screen = FmpScreenBrowse;
}

bool t_select_name(FmpApp* app, const char* name) {
    FmpBrowseState* b = &app->browse;
    if(!b->opened) return false;
    b->cursor = 0;
    b->top = 0;
    for(uint16_t i = 0; i < b->cache.count; i++) {
        if(strcmp(fmp_dir_item_name(&b->cache, i), name) == 0) return true;
        t_down(app);
    }
    return false;
}

int t_action_count(FmpApp* app) {
    return (app->screen == FmpScreenActionMenu) ? app->action_count : 0;
}

uint16_t t_action_at(FmpApp* app, int idx) {
    if(app->screen != FmpScreenActionMenu || idx < 0 || idx >= app->action_count) return 0;
    return app->action_ids[idx];
}

bool t_pick(FmpApp* app, uint16_t id) {
    if(app->screen != FmpScreenActionMenu) return false;
    for(uint8_t i = 0; i < app->action_count; i++) {
        if(app->action_ids[i] == id) {
            app->action_index = i;
            app->action_top = (i >= FMP_MENU_ROWS) ? (uint8_t)(i - FMP_MENU_ROWS + 1) : 0;
            fake_ok(app);
            return true;
        }
    }
    return false;
}

void t_pick_offset(FmpApp* app, int idx) {
    if(app->screen != FmpScreenActionMenu) return;
    app->action_index = 0;
    app->action_top = 0;
    for(int i = 0; i < idx; i++)
        t_down(app);
    fake_ok(app);
}

bool t_item_action(FmpApp* app, uint16_t id) {
    if(app->screen != FmpScreenBrowse) return false;
    fake_long_ok(app);
    if(app->screen != FmpScreenActionMenu) return false;
    return t_pick(app, id);
}

int t_ticks(FmpApp* app) {
    int n = 0;
    while(n < 200000) {
        if(app->screen == FmpScreenConflict) break;
        if(!fmp_ui_needs_tick(app)) break;
        fmp_ui_tick(app);
        n++;
    }
    return n;
}

int t_ticks_resolve(FmpApp* app, int choice, bool apply_all, int max_conflicts) {
    int total = 0;
    int conflicts = 0;
    while(total < 200000) {
        total += t_ticks(app);
        if(app->screen != FmpScreenConflict) break;
        if(conflicts >= max_conflicts) break;
        conflicts++;
        if(apply_all != (app->conflict_apply_all != 0)) t_right(app);
        app->conflict_index = (uint8_t)(choice == 5 ? 4 : (choice - 1)); /* 5 = toggle apply-all */
        fake_ok(app);
        if(app->screen == FmpScreenConfirm) {
            /* Only reached if a Replace confirmation is pending; the caller decides. */
            break;
        }
        total++;
    }
    return total;
}
