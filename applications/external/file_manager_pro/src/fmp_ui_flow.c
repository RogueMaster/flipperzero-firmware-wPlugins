/* File Manager Pro - input handling and screen flows. */
#include "fmp.h"

#include <stdlib.h>
#include <string.h>

#define FMP_EV_TAP(e) ((e)->type == InputTypeShort || (e)->type == InputTypeRepeat)

/* ------------------------------------------------------------------------- */
/* Cursor helpers                                                            */
/* ------------------------------------------------------------------------- */

/* Moves a cursor through a list that shows `rows` entries at a time and keeps
 * `top` so the cursor stays visible. */
static void fmp_move8_rows(uint8_t* idx, uint8_t* top, uint8_t count, int dir, uint8_t rows) {
    if(count == 0) {
        *idx = 0;
        *top = 0;
        return;
    }
    int v = (int)*idx + dir;
    if(v < 0) v = count - 1;
    if(v >= count) v = 0;
    *idx = (uint8_t)v;
    if(*idx < *top) *top = *idx;
    if(*idx >= *top + rows) *top = (uint8_t)(*idx - rows + 1);
    if(*top + rows > count) *top = (count > rows) ? (uint8_t)(count - rows) : 0;
}

static void fmp_move8(uint8_t* idx, uint8_t* top, uint8_t count, int dir) {
    fmp_move8_rows(idx, top, count, dir, FMP_ROWS);
}

static void fmp_move16(uint16_t* idx, uint16_t* top, uint16_t count, int dir) {
    if(count == 0) {
        *idx = 0;
        *top = 0;
        return;
    }
    int v = (int)*idx + dir;
    if(v < 0) v = count - 1;
    if(v >= count) v = 0;
    *idx = (uint16_t)v;
    if(*idx < *top) *top = *idx;
    if(*idx >= *top + FMP_ROWS) *top = (uint16_t)(*idx - FMP_ROWS + 1);
    if(*top + FMP_ROWS > count) *top = (count > FMP_ROWS) ? (uint16_t)(count - FMP_ROWS) : 0;
}

/* ------------------------------------------------------------------------- */
/* Open helpers                                                              */
/* ------------------------------------------------------------------------- */

void fmp_action_menu_open(
    FmpApp* app,
    uint8_t kind,
    const char* title,
    FmpScreen return_screen,
    const uint16_t* ids,
    uint8_t count) {
    if(!app) return;
    if(count > 14) count = 14;
    app->action_kind = kind;
    app->action_return = return_screen;
    app->action_index = 0;
    app->action_top = 0;
    app->action_count = count;
    for(uint8_t i = 0; i < count; i++)
        app->action_ids[i] = ids[i];
    fmp_fit_text(title ? title : "", app->action_title, 20, 0);
    app->screen = FmpScreenActionMenu;
}

void fmp_message_open(
    FmpApp* app,
    FmpScreen return_screen,
    const char* title,
    const char* l1,
    const char* l2,
    const char* l3,
    const char* l4,
    const char* l5) {
    if(!app) return;
    FmpMessageState* m = &app->message;
    memset(m, 0, sizeof(*m));
    m->return_screen = return_screen;
    fmp_strlcpy(m->title, title ? title : "", sizeof(m->title));
    const char* src[5] = {l1, l2, l3, l4, l5};
    for(int i = 0; i < 5; i++) {
        if(src[i]) fmp_fit_text(src[i], m->lines[i], 20, 0);
    }
    app->screen = FmpScreenMessage;
}

static bool fmp_label_is_destructive(const char* ok) {
    static const char* const DANGER[] = {
        "Delete", "Replace", "Discard", "Clear", "Empty", "Overwrite"};
    for(size_t i = 0; i < sizeof(DANGER) / sizeof(DANGER[0]); i++) {
        if(strcmp(ok, DANGER[i]) == 0) return true;
    }
    return false;
}

void fmp_confirm_open(
    FmpApp* app,
    uint8_t id,
    const char* title,
    const char* l1,
    const char* l2,
    const char* l3,
    const char* l4,
    const char* ok_label,
    FmpScreen return_screen,
    uint16_t arg) {
    if(!app) return;
    FmpConfirmState* s = &app->confirm;
    memset(s, 0, sizeof(*s));
    s->id = id;
    s->return_screen = return_screen;
    s->arg = arg;
    fmp_strlcpy(s->title, title ? title : "Confirm", sizeof(s->title));
    const char* src[4] = {l1, l2, l3, l4};
    for(int i = 0; i < 4; i++) {
        if(src[i]) fmp_fit_text(src[i], s->lines[i], 20, 0);
    }
    fmp_strlcpy(s->ok_label, ok_label ? ok_label : "OK", sizeof(s->ok_label));
    fmp_strlcpy(s->cancel_label, "Cancel", sizeof(s->cancel_label));
    /* Default to Cancel for destructive actions so a stray OK is harmless. */
    s->selected = fmp_label_is_destructive(s->ok_label) ? 1 : 0;
    app->screen = FmpScreenConfirm;
}

void fmp_input_open(
    FmpApp* app,
    uint8_t action,
    const char* header,
    const char* initial,
    bool clear_default,
    FmpScreen return_screen) {
    if(!app) return;
    app->input_action = action;
    app->input_return = return_screen;
    app->input_active = 1;
    /* The screen behind the keyboard should be the one we return to, so that
     * cancelling the keyboard lands on a consistent page. */
    app->screen = return_screen;
    fmp_text_input_begin(app, header, initial, clear_default);
}

/* ------------------------------------------------------------------------- */
/* Navigation                                                                */
/* ------------------------------------------------------------------------- */

/* Clamps a list cursor/scroll top after an entry was removed in place. */
static void fmp_clamp8(uint8_t* idx, uint8_t* top, uint8_t count) {
    if(count == 0) {
        *idx = 0;
        *top = 0;
        return;
    }
    if(*idx >= count) *idx = (uint8_t)(count - 1);
    if(*idx < *top) *top = *idx;
    if(*idx >= *top + FMP_ROWS) *top = (uint8_t)(*idx - FMP_ROWS + 1);
    if(*top + FMP_ROWS > count) *top = (count > FMP_ROWS) ? (uint8_t)(count - FMP_ROWS) : 0;
}

/* Drops search results that no longer exist (renamed, moved, deleted, or a
 * folder turned into a file for a folders-only search) and re-clamps the
 * cursor and scroll position. Selected paths that vanished are dropped too,
 * so a batch action never runs on entries the list no longer shows. */
static void fmp_results_prune(FmpApp* app) {
    FmpPathList* r = &app->search.results;
    uint16_t keep = 0;
    for(uint16_t i = 0; i < r->count; i++) {
        FileInfo fi;
        bool ok = storage_common_stat(app->storage, r->items[i], &fi) == FSE_OK;
        if(ok && app->search.type == 9 && !(fi.flags & FSF_DIRECTORY)) ok = false;
        if(ok) {
            if(keep != i) memcpy(r->items[keep], r->items[i], FMP_PATH_MAX);
            keep++;
        }
    }
    r->count = keep;

    if(app->select_active) {
        FmpPathList* sel = &app->selected;
        uint16_t sk = 0;
        for(uint16_t i = 0; i < sel->count; i++) {
            FileInfo fi;
            if(storage_common_stat(app->storage, sel->items[i], &fi) == FSE_OK) {
                if(sk != i) memcpy(sel->items[sk], sel->items[i], FMP_PATH_MAX);
                sk++;
            }
        }
        sel->count = sk;
    }

    if(r->count == 0) {
        app->search.cursor = 0;
        app->search.top = 0;
        return;
    }
    if(app->search.cursor >= r->count) app->search.cursor = (uint16_t)(r->count - 1);
    if(app->search.cursor < app->search.top) app->search.top = app->search.cursor;
    if(app->search.cursor >= app->search.top + FMP_ROWS)
        app->search.top = (uint16_t)(app->search.cursor - FMP_ROWS + 1);
    if(app->search.top + FMP_ROWS > r->count)
        app->search.top = (r->count > FMP_ROWS) ? (uint16_t)(r->count - FMP_ROWS) : 0;
}

void fmp_after_screen_refresh(FmpApp* app, FmpScreen screen) {
    if(!app) return;
    switch(screen) {
    case FmpScreenBrowse:
        if(app->browse.path[0]) fmp_browse_reload(app);
        break;
    case FmpScreenRecycle:
        fmp_recycle_load(app);
        break;
    case FmpScreenFavorites:
        fmp_favorites_load(app);
        break;
    case FmpScreenRecent:
        fmp_recent_load(app);
        break;
    case FmpScreenHistory:
        fmp_history_load(app);
        break;
    case FmpScreenQuick:
        fmp_quick_load(app);
        break;
    case FmpScreenResults:
        fmp_results_prune(app);
        break;
    default:
        break;
    }
}

void fmp_ui_screen_enter(FmpApp* app, FmpScreen screen) {
    if(!app) return;
    app->screen = screen;
    switch(screen) {
    case FmpScreenMenu:
        app->menu_index = 0;
        app->menu_top = 0;
        break;
    case FmpScreenSettings:
        app->settings_index = 0;
        app->settings_top = 0;
        break;
    case FmpScreenAbout:
        app->about_page = 0;
        break;
    default:
        break;
    }
}

void fmp_go_back(FmpApp* app) {
    if(!app) return;
    FmpScreen ret = FmpScreenMenu;
    switch(app->screen) {
    case FmpScreenActionMenu:
        ret = app->action_return;
        app->screen = ret;
        if(ret != FmpScreenConflict) fmp_after_screen_refresh(app, ret);
        break;
    case FmpScreenMessage:
        ret = app->message.return_screen;
        app->screen = ret;
        fmp_after_screen_refresh(app, ret);
        break;
    case FmpScreenConfirm:
        ret = app->confirm.return_screen;
        app->screen = ret;
        if(ret != FmpScreenConflict) fmp_after_screen_refresh(app, ret);
        break;
    case FmpScreenInfo:
        ret = app->info_return;
        app->screen = ret;
        fmp_after_screen_refresh(app, ret);
        break;
    case FmpScreenText:
        ret = app->text_return;
        app->screen = ret;
        fmp_after_screen_refresh(app, ret);
        break;
    case FmpScreenHex:
        ret = app->hex_return;
        app->screen = ret;
        fmp_after_screen_refresh(app, ret);
        break;
    default:
        app->screen = FmpScreenMenu;
        break;
    }
}

static void fmp_browse_leave(FmpApp* app) {
    FmpBrowseState* b = &app->browse;
    FmpScreen origin = (FmpScreen)b->origin;
    if(origin == FmpScreenBrowse || origin == FmpScreenActionMenu || origin == FmpScreenMessage ||
       origin == FmpScreenConfirm || origin == FmpScreenConflict || origin == FmpScreenProgress) {
        origin = FmpScreenMenu;
    }
    app->screen = origin;
    fmp_after_screen_refresh(app, origin);
}

void fmp_ui_job_sync(FmpApp* app);

void fmp_open_path(FmpApp* app, const char* path, FmpScreen return_screen) {
    if(!app || !path || !fmp_path_valid(path)) return;
    if(fmp_path_is_dir(app, path)) {
        fmp_browse_open(app, path, return_screen, "", "");
        app->screen = FmpScreenBrowse;
        return;
    }
    if(!fmp_path_exists(app, path)) {
        fmp_message_open(
            app, return_screen, "Not Found", "This item is gone.", NULL, NULL, NULL, NULL);
        return;
    }
    FmpFileType type = fmp_type_from_name(path, false);
    if(type == FmpTypeText || type == FmpTypeConfig) {
        if(fmp_text_open(app, path)) {
            fmp_recent_add(app, path);
            app->text_return = return_screen;
            app->screen = FmpScreenText;
            return;
        }
    }
    FileInfo fi;
    if(storage_common_stat(app->storage, path, &fi) == FSE_OK && !(fi.flags & FSF_DIRECTORY)) {
        fmp_hex_open(app, path);
        fmp_recent_add(app, path);
        app->hex_return = return_screen;
        app->screen = FmpScreenHex;
        return;
    }
    fmp_message_open(
        app, return_screen, "Cannot Open", "Could not read file.", NULL, NULL, NULL, NULL);
}

void fmp_open_in_folder(FmpApp* app, const char* path, FmpScreen origin) {
    if(!app || !path) return;
    char parent[FMP_PATH_MAX];
    fmp_dirname(path, parent, sizeof(parent));
    fmp_browse_open(app, parent, origin, "", "");
    if(!app->browse.opened) {
        app->screen = FmpScreenBrowse;
        return;
    }
    FmpBrowseState* b = &app->browse;
    const char* base = fmp_basename(path);
    for(uint16_t i = 0; i < b->cache.count; i++) {
        if(strcmp(fmp_dir_item_name(&b->cache, i), base) == 0) {
            b->cursor = i;
            break;
        }
    }
    b->top = 0;
    if(b->cursor >= FMP_ROWS) b->top = (uint16_t)(b->cursor - FMP_ROWS + 1);
    app->screen = FmpScreenBrowse;
}

static void fmp_start_paste_dest(FmpApp* app, const char* dest, FmpScreen ret) {
    if(!app->clip.count || app->clip_mode == FmpClipNone) {
        fmp_message_open(
            app, ret, "Clipboard Empty", "Copy or cut first.", NULL, NULL, NULL, NULL);
        return;
    }
    if(!dest || !fmp_path_is_dir(app, dest)) {
        fmp_message_open(
            app, ret, "Folder Missing", "Open another folder", "then try again.", NULL, NULL, NULL);
        return;
    }
    FmpJobKind kind = (app->clip_mode == FmpClipCut) ? FmpJobMove : FmpJobCopy;
    bool ok = fmp_job_start(app, kind, dest, &app->clip, ret, true);
    if(!ok) {
        fmp_message_open(app, ret, "Cannot Start", "Out of memory.", NULL, NULL, NULL, NULL);
        return;
    }
    if(kind == FmpJobMove) fmp_job_mark_clipboard(app);
    app->screen = FmpScreenProgress;
    app->conflict_index = 0;
    app->conflict_apply_all = 0;
    app->action_kind = FmpMenuNone;
    fmp_ui_job_sync(app);
}

void fmp_start_paste(FmpApp* app) {
    if(!app) return;
    const char* dest = (app->browse.opened && app->browse.path[0]) ? app->browse.path : "/ext";
    fmp_start_paste_dest(app, dest, app->browse.opened ? FmpScreenBrowse : FmpScreenMenu);
}

/* ------------------------------------------------------------------------- */
/* Job completion                                                            */
/* ------------------------------------------------------------------------- */

void fmp_ui_job_sync(FmpApp* app) {
    if(!app) return;
    FmpJob* j = &app->job;
    if((app->screen != FmpScreenProgress && app->screen != FmpScreenConflict)) return;
    if(j->state == FmpJobRunning) return;
    if(j->state == FmpJobConflict) {
        if(app->screen != FmpScreenConflict) {
            app->screen = FmpScreenConflict;
            app->conflict_index = 0;
        }
        return;
    }
    /* Terminal state: Done, Cancelled or Error. */
    const char* title = "Interrupted";
    bool ok = false;
    const char* note = NULL;
    if(j->state == FmpJobDone) {
        title = "Operation Done";
        ok = true;
    } else if(j->state == FmpJobCancelled) {
        title = "Cancelled";
    } else if(j->state == FmpJobError) {
        title = "Operation Failed";
    } else {
        return;
    }
    const char* note2 = NULL;
    if(j->kind == FmpJobMove) {
        if(ok) {
            note = "Sources were moved.";
        } else {
            note = "Moved files are kept"; /* 20 characters: full message row */
            /* Cancelling finishes the root whose source deletion had started, so
             * only a hard error can leave a root half-removed. */
            note2 = (j->state == FmpJobCancelled) ? "Other sources kept." : "Source not complete.";
        }
    } else if(j->kind == FmpJobTrash || j->kind == FmpJobDelete) {
        note = ok ? NULL : "Unreached items kept"; /* 20 characters */
    } else if(!ok) {
        note = "Existing files kept.";
    }
    char l1[40], l2[128];
    uint32_t units = j->done_files;
    if(units > j->total_files) units = j->total_files;
    if(j->kind == FmpJobDelete)
        snprintf(l1, sizeof(l1), "%lu files deleted", (unsigned long)units);
    else
        snprintf(
            l1,
            sizeof(l1),
            "%lu of %lu files done",
            (unsigned long)units,
            (unsigned long)j->total_files);
    if(j->skipped)
        snprintf(
            l2, sizeof(l2), "%lu skipped, %s", (unsigned long)j->skipped, ok ? "completed" : title);
    else
        fmp_fit_text(j->message, l2, 20, 0);
    FmpScreen ret = (FmpScreen)j->return_screen;
    bool reload = j->return_reload != 0;
    if(ret == FmpScreenProgress || ret == FmpScreenConflict || ret == FmpScreenMessage ||
       ret == FmpScreenConfirm) {
        ret = FmpScreenBrowse;
    }
    if(j->from_clipboard) {
        /* Any move work, finished or not, leaves the cut list stale. */
        fmp_clip_clear(app);
    }
    fmp_feedback(app, ok);
    fmp_job_free(app);
    app->action_kind = FmpMenuNone;
    app->screen = ret;
    if(reload) fmp_after_screen_refresh(app, ret);
    fmp_message_open(app, ret, title, l1, l2, note, note2, NULL);
}

/* ------------------------------------------------------------------------- */
/* Action menus                                                              */
/* ------------------------------------------------------------------------- */

static bool fmp_browse_cursor_path(FmpApp* app, char* out, size_t out_size) {
    FmpBrowseState* b = &app->browse;
    if(!b->opened || b->cursor >= b->cache.count) return false;
    return fmp_path_join(out, out_size, b->path, fmp_dir_item_name(&b->cache, b->cursor));
}

static const char* fmp_results_cursor_path(FmpApp* app) {
    FmpSearchState* s = &app->search;
    if(s->cursor >= s->results.count) return NULL;
    return s->results.items[s->cursor];
}

static void fmp_open_item_menu(
    FmpApp* app,
    uint8_t kind,
    FmpScreen ret,
    const char* path,
    bool is_dir,
    bool in_results) {
    uint16_t ids[14];
    uint8_t n = 0;
    ids[n++] = FmpActOpen;
    if(in_results) ids[n++] = FmpActOpenFolder;
    ids[n++] = FmpActCopy;
    ids[n++] = FmpActCut;
    if(is_dir) ids[n++] = FmpActAddQuick;
    ids[n++] = FmpActRename;
    if(fmp_path_writable(path)) ids[n++] = FmpActDelete;
    ids[n++] = FmpActAddFav;
    ids[n++] = FmpActSelectMode;
    ids[n++] = FmpActInfo;
    ids[n++] = FmpActPageMenu;
    fmp_action_menu_open(app, kind, fmp_basename(path), ret, ids, n);
    fmp_strlcpy(app->action_path, path, sizeof(app->action_path));
    app->action_path_is_dir = is_dir ? 1 : 0;
}

static void fmp_open_page_menu(FmpApp* app) {
    uint16_t ids[14];
    uint8_t n = 0;
    ids[n++] = FmpActNewFolder;
    ids[n++] = FmpActNewFile;
    if(app->clip.count) ids[n++] = FmpActPaste;
    ids[n++] = FmpActReceivePhone;
    ids[n++] = FmpActSelectMode;
    ids[n++] = FmpActSortByName;
    ids[n++] = FmpActSortBySize;
    ids[n++] = FmpActSortByType;
    ids[n++] = FmpActSortByModified;
    ids[n++] = FmpActSortToggleOrder;
    ids[n++] = FmpActFilterMenu;
    ids[n++] = FmpActRefresh;
    if(app->clip.count) ids[n++] = FmpActClipClear;
    char title[24];
    if(app->browse.depth == 0 && strcmp(app->browse.path, "/ext") == 0)
        fmp_strlcpy(title, "SD Card", sizeof(title));
    else
        fmp_fit_text(fmp_basename(app->browse.path), title, 20, 0);
    fmp_action_menu_open(app, FmpMenuBrowsePage, title, FmpScreenBrowse, ids, n);
}

static void fmp_open_batch_menu(FmpApp* app) {
    uint16_t ids[14];
    uint8_t n = 0;
    ids[n++] = FmpActCopy;
    ids[n++] = FmpActCut;
    ids[n++] = FmpActDelete;
    ids[n++] = FmpActAddFav;
    ids[n++] = FmpActSelectAll;
    ids[n++] = FmpActDeselectAll;
    ids[n++] = FmpActInvert;
    ids[n++] = FmpActSelectExt;
    ids[n++] = FmpActSelectExit;
    char title[24];
    snprintf(title, sizeof(title), "%u Selected", (unsigned)app->selected.count);
    FmpScreen src = (app->select_source == FmpScreenResults) ? FmpScreenResults : FmpScreenBrowse;
    fmp_action_menu_open(app, FmpMenuBatch, title, src, ids, n);
}

static void fmp_open_results_page_menu(FmpApp* app) {
    uint16_t ids[14];
    uint8_t n = 0;
    ids[n++] = FmpActSelectMode;
    ids[n++] = FmpActSearchEditFilters;
    ids[n++] = FmpActSearchAgain;
    if(app->clip.count) ids[n++] = FmpActClipClear;
    fmp_action_menu_open(app, FmpMenuResultsPage, "Search Results", FmpScreenResults, ids, n);
}

static void fmp_open_selectext_menu(FmpApp* app) {
    static const uint16_t IDS[8] = {
        FmpActSelectExtNfc,
        FmpActSelectExtIr,
        FmpActSelectExtSubghz,
        FmpActSelectExtApps,
        FmpActSelectExtText,
        FmpActSelectExtConfig,
        FmpActSelectExtImage,
        FmpActSelectExtCustom,
    };
    FmpScreen src = (app->select_source == FmpScreenResults) ? FmpScreenResults : FmpScreenBrowse;
    fmp_action_menu_open(app, FmpMenuSelectExt, "Select by Type", src, IDS, 8);
}

static void fmp_open_filter_menu(FmpApp* app) {
    uint16_t ids[8];
    uint8_t n = 0;
    if(app->browse.filter_ext[0]) ids[n++] = FmpActFilterClear;
    ids[n++] = FmpActFilterNfc;
    ids[n++] = FmpActFilterIr;
    ids[n++] = FmpActFilterSubghz;
    ids[n++] = FmpActFilterText;
    ids[n++] = FmpActFilterApps;
    fmp_action_menu_open(app, FmpMenuBrowseFilter, "Filters", FmpScreenBrowse, ids, n);
}

static void fmp_open_clipboard_menu(FmpApp* app) {
    uint16_t ids[4];
    uint8_t n = 0;
    if(app->clip.count) {
        ids[n++] = FmpActPaste;
        ids[n++] = FmpActPasteRoot;
        ids[n++] = FmpActClipClear;
    }
    char title[40];
    if(app->clip.count) {
        snprintf(
            title,
            sizeof(title),
            "%u %s",
            (unsigned)app->clip.count,
            app->clip_mode == FmpClipCut ? "cut" : "copied");
    } else {
        fmp_strlcpy(title, "Clipboard", sizeof(title));
    }
    fmp_action_menu_open(app, FmpMenuClipboard, title, FmpScreenMenu, ids, n);
}

/* ------------------------------------------------------------------------- */
/* Shared action implementations                                             */
/* ------------------------------------------------------------------------- */

static void fmp_do_copy_cut(FmpApp* app, bool cut) {
    FmpScreen ret = (FmpScreen)app->action_return;
    bool batch = app->select_active &&
                 (app->action_kind == FmpMenuBatch || app->action_kind == FmpMenuSelectExt);
    FmpPathList tmp;
    const FmpPathList* src = NULL;
    bool temp = false;
    if(batch) {
        src = &app->selected;
    } else {
        fmp_list_init(&tmp, 1);
        if(app->action_path[0]) fmp_list_push(&tmp, app->action_path);
        src = &tmp;
        temp = true;
    }
    if(!src->count) {
        if(temp) fmp_list_free(&tmp);
        fmp_message_open(
            app, ret, "Nothing Selected", "Select items first.", NULL, NULL, NULL, NULL);
        return;
    }
    uint16_t count = src->count;
    bool ok = fmp_clip_set(app, src, cut ? FmpClipCut : FmpClipCopy);
    if(temp) fmp_list_free(&tmp);
    if(!ok) {
        fmp_message_open(
            app,
            ret,
            cut ? "Cannot Cut" : "Cannot Copy",
            "Some items are",
            "protected.",
            NULL,
            NULL,
            NULL);
        return;
    }
    char l1[25];
    snprintf(l1, sizeof(l1), "%u item(s)", (unsigned)count);
    fmp_message_open(
        app,
        ret,
        cut ? "Cut to Clipboard" : "Copied",
        l1,
        cut ? "Paste to move them." : "Then open a folder",
        cut ? "Sources stay until" : "and Paste.",
        cut ? "pasted." : NULL,
        NULL);
}

static void fmp_start_delete_pending(FmpApp* app, FmpScreen ret) {
    FmpJobKind kind = app->pending_permanent ? FmpJobDelete : FmpJobTrash;
    /* In select mode the confirmation described app->selected, so the job must
     * run on exactly that list - never on a stale single-item pending list. */
    FmpPathList* paths = app->select_active ? &app->selected : &app->pending_paths;
    bool ok = fmp_job_start(app, kind, "/ext", paths, ret, true);
    if(!ok) {
        fmp_message_open(app, ret, "Cannot Delete", "Out of memory.", NULL, NULL, NULL, NULL);
        return;
    }
    if(app->select_active) fmp_op_selection_clear(app);
    app->screen = FmpScreenProgress;
    app->conflict_index = 0;
    app->conflict_apply_all = 0;
    app->action_kind = FmpMenuNone;
    fmp_ui_job_sync(app);
}

static void fmp_ask_delete_current(FmpApp* app, FmpScreen ret) {
    bool batch = app->select_active;
    FmpPathList* paths = batch ? &app->selected : &app->pending_paths;
    if(batch) {
        if(app->selected.count == 0) {
            fmp_message_open(
                app, ret, "Nothing Selected", "Select items first.", NULL, NULL, NULL, NULL);
            return;
        }
    } else {
        fmp_list_free(&app->pending_paths);
        fmp_list_init(&app->pending_paths, 1);
        fmp_list_push(&app->pending_paths, app->action_path);
        if(app->pending_paths.count == 0) return;
    }
    app->pending_permanent = app->settings.recycle ? 0 : 1;
    char l1[25], l2[25];
    if(paths->count == 1)
        fmp_fit_text(fmp_basename(paths->items[0]), l1, 20, 0);
    else
        snprintf(l1, sizeof(l1), "%u selected items", (unsigned)paths->count);
    fmp_strlcpy(
        l2, app->pending_permanent ? "Permanently deleted." : "Move to Recycle Bin?", sizeof(l2));
    bool is_batch = batch;
    if(app->settings.confirm_del) {
        fmp_confirm_open(
            app,
            FmpConfirmBatchDelete,
            app->pending_permanent ? "Delete Permanently?" : "Recycle Items?",
            l1,
            l2,
            NULL,
            NULL,
            "Delete",
            ret,
            is_batch ? 1 : 0);
    } else {
        fmp_start_delete_pending(app, ret);
    }
}

static void fmp_do_info(FmpApp* app) {
    fmp_info_load(app, app->action_path);
    app->info_index = 0;
    app->info_top = 0;
    app->info_return = (FmpScreen)app->action_return;
    app->screen = FmpScreenInfo;
}

static void fmp_do_add_fav(FmpApp* app) {
    FmpScreen ret = (FmpScreen)app->action_return;
    if(app->select_active) {
        uint8_t added = 0;
        bool any = fmp_op_add_selected_to_favorites(app, &added);
        char l1[25];
        snprintf(l1, sizeof(l1), "%u item(s) added", (unsigned)added);
        fmp_message_open(
            app,
            ret,
            any ? "Favorites Updated" : "Not Added",
            any ? l1 : "Already saved or",
            any ? "Max 10 favorites." : "the list is full.",
            NULL,
            NULL,
            NULL);
        return;
    }
    /* fmp_favorites_add() treats a duplicate as a harmless no-op and returns
     * true, so check for an existing entry first to report "Not Added". */
    bool already = false;
    for(uint8_t i = 0; i < app->fav_count; i++)
        if(strcmp(app->favs[i].path, app->action_path) == 0) {
            already = true;
            break;
        }
    bool ok = !already && fmp_favorites_add(app, app->action_path, fmp_basename(app->action_path));
    fmp_message_open(
        app,
        ret,
        ok ? "Favorite Added" : "Not Added",
        ok ? fmp_basename(app->action_path) : "Already saved or",
        ok ? NULL : "the list is full.",
        NULL,
        NULL,
        NULL);
}

static void fmp_quick_activate(FmpApp* app) {
    if(app->quick_index >= app->quick_count) return;
    FmpQuickItem* q = &app->quick[app->quick_index];
    if(q->mode == 0) {
        fmp_browse_open(app, q->path, FmpScreenQuick, q->filter, q->filter_label);
        app->screen = FmpScreenBrowse;
        return;
    }
    FmpSearchState* s = &app->search;
    if(s->active) fmp_search_cancel(app);
    fmp_search_reset(s);
    s->type = q->search_type;
    s->scope = 0;
    s->size = 0;
    s->date = 0;
    s->recursive = 1;
    s->query[0] = 0;
    s->form_index = 0;
    if(!fmp_search_start(app)) {
        fmp_message_open(
            app, FmpScreenQuick, "Search Failed", "Out of memory.", NULL, NULL, NULL, NULL);
        return;
    }
    app->screen = FmpScreenSearch;
}

static void fmp_apply_filter(FmpApp* app, const char* ext, const char* label) {
    FmpBrowseState* b = &app->browse;
    fmp_strlcpy(b->filter_ext, ext ? ext : "", sizeof(b->filter_ext));
    fmp_strlcpy(b->filter_label, label ? label : "", sizeof(b->filter_label));
    b->cursor = 0;
    b->top = 0;
    if(b->path[0]) fmp_browse_load(app);
    app->screen = FmpScreenBrowse;
}

static void fmp_start_search_from_form(FmpApp* app) {
    FmpSearchState* s = &app->search;
    if(s->active) fmp_search_cancel(app);
    if(!fmp_search_start(app)) {
        fmp_message_open(
            app, FmpScreenSearch, "Search Failed", "Out of memory.", NULL, NULL, NULL, NULL);
        return;
    }
    app->screen = FmpScreenSearch;
}

static void fmp_leave_editor(FmpApp* app) {
    FmpEditorState* e = &app->editor;
    FmpScreen er = app->editor_return;
    char path[FMP_PATH_MAX];
    fmp_strlcpy(path, e->path, sizeof(path));
    bool dirty_was_saved = e->dirty == 0;
    fmp_editor_unload(app);
    app->screen = er;
    switch(er) {
    case FmpScreenText:
        if(path[0]) fmp_text_open(app, path);
        break;
    case FmpScreenHex:
        fmp_hex_load_page(app);
        break;
    case FmpScreenBrowse:
        fmp_browse_reload(app);
        break;
    default:
        break;
    }
    (void)dirty_was_saved;
}

static void fmp_editor_request_exit(FmpApp* app) {
    FmpEditorState* e = &app->editor;
    if(e->buf && e->dirty) {
        char l1[25];
        fmp_fit_text(fmp_basename(e->path), l1, 20, 0);
        fmp_confirm_open(
            app,
            FmpConfirmEditDiscard,
            "Discard Changes?",
            l1,
            "Unsaved edits",
            "will be lost.",
            NULL,
            "Discard",
            FmpScreenEditor,
            0);
    } else {
        fmp_leave_editor(app);
    }
}

static void fmp_editor_menu_open(FmpApp* app) {
    static const uint16_t IDS[7] = {
        FmpActEditLine,
        FmpActEditAddAfter,
        FmpActEditInsertBefore,
        FmpActEditDeleteLine,
        FmpActEditSave,
        FmpActEditBackup,
        FmpActEditExit,
    };
    fmp_action_menu_open(app, FmpMenuEditor, "Editor", FmpScreenEditor, IDS, 7);
}

static void fmp_open_hex_from(FmpApp* app, const char* path, FmpScreen ret) {
    if(!fmp_path_exists(app, path) || fmp_path_is_dir(app, path)) {
        fmp_message_open(app, ret, "Not Found", "This file is gone.", NULL, NULL, NULL, NULL);
        return;
    }
    fmp_hex_open(app, path);
    app->hex_return = ret;
    app->screen = FmpScreenHex;
}

static void fmp_try_edit(FmpApp* app, const char* path, FmpScreen ret) {
    FmpEditorState* e = &app->editor;
    char l1[25];
    fmp_fit_text(fmp_basename(path), l1, 20, 0);
    if(!fmp_path_exists(app, path) || fmp_path_is_dir(app, path)) {
        fmp_message_open(app, ret, "Cannot Edit", l1, "File not found.", NULL, NULL, NULL);
        return;
    }
    if(!fmp_path_writable(path)) {
        fmp_message_open(app, ret, "Cannot Edit", l1, "File is read-only.", NULL, NULL, NULL);
        return;
    }
    FileInfo fi;
    if(storage_common_stat(app->storage, path, &fi) != FSE_OK) {
        fmp_message_open(app, ret, "Cannot Edit", l1, "File not readable.", NULL, NULL, NULL);
        return;
    }
    if(fi.size > FMP_EDIT_MAX) {
        fmp_message_open(app, ret, "Cannot Edit", l1, "Editor limit: 8 KB.", NULL, NULL, NULL);
        return;
    }
    if(!fmp_editor_load(app, path)) {
        fmp_message_open(
            app, ret, "Cannot Edit", l1, "Too many lines.", "Max is 256 lines.", NULL, NULL);
        return;
    }
    e->top = 0;
    app->editor_return = ret;
    app->screen = FmpScreenEditor;
}

static void fmp_dup_menu_open(FmpApp* app, uint8_t kind, FmpScreen ret) {
    uint16_t ids[8];
    uint8_t n = 0;
    if(kind == FmpMenuDupGroup) ids[n++] = FmpActOpen;
    if(kind == FmpMenuDupGroup) ids[n++] = FmpActInfo;
    ids[n++] = FmpActDupTrash;
    ids[n++] = FmpActDupDelete;
    ids[n++] = FmpActDupResetSelection;
    char title[24];
    if(kind == FmpMenuDupGroup)
        snprintf(title, sizeof(title), "Group %u", (unsigned)(app->dup.current_group + 1));
    else
        snprintf(title, sizeof(title), "%u Groups", (unsigned)app->dup.group_count);
    fmp_action_menu_open(app, kind, title, ret, ids, n);
}

static void fmp_dup_do_trash(FmpApp* app, bool permanent) {
    FmpDupState* d = &app->dup;
    FmpScreen ret = (FmpScreen)app->action_return;
    char err[64];
    char l1[25];
    if(d->phase != 3 || d->current_group >= d->group_count) {
        fmp_message_open(app, ret, "No Group", "Run the scan again.", NULL, NULL, NULL, NULL);
        return;
    }
    uint8_t count = fmp_op_dup_selected_count(&d->groups[d->current_group]);
    if(fmp_op_dup_trash(app, permanent, err, sizeof(err))) {
        snprintf(
            l1, sizeof(l1), "%u copies %s", (unsigned)count, permanent ? "deleted" : "recycled");
        fmp_message_open(
            app,
            ret,
            permanent ? "Deleted Forever" : "Moved to Recycle Bin",
            l1,
            "Original kept as",
            "a backup copy.",
            NULL,
            NULL);
    } else {
        fmp_message_open(app, ret, "Cannot Remove", err, NULL, NULL, NULL, NULL);
    }
}

/* ------------------------------------------------------------------------- */
/* Action dispatcher                                                         */
/* ------------------------------------------------------------------------- */

/* Opens the "Receive from Phone" screen: files sent from the phone over
 * Bluetooth LE are saved into the folder being browsed. Shows a message and
 * stays put when Bluetooth or memory is not available. */
static void fmp_receive_start(FmpApp* app, FmpScreen ret) {
    char dir[FMP_PATH_MAX];
    if(app->browse.opened && app->browse.path[0])
        fmp_strlcpy(dir, app->browse.path, sizeof(dir));
    else
        fmp_strlcpy(dir, "/ext", sizeof(dir));
    if(!fmp_dir_accepts_new_entries(dir)) {
        fmp_message_open(
            app,
            ret,
            "Receive from Phone",
            "Cannot save here.",
            "Open another folder.",
            NULL,
            NULL,
            NULL);
        return;
    }
    if(!fmp_share_link_start(app)) {
        fmp_message_open(
            app,
            ret,
            "Receive from Phone",
            "Bluetooth not ready.",
            "Nothing was saved.",
            NULL,
            NULL,
            NULL);
        return;
    }
    if(!fmp_share_begin_receive(app, dir, ret)) {
        fmp_share_link_stop(app);
        fmp_message_open(
            app,
            ret,
            "Receive from Phone",
            "Out of memory.",
            "Nothing was saved.",
            NULL,
            NULL,
            NULL);
        return;
    }
    app->screen = FmpScreenSend;
}

static void fmp_handle_action(FmpApp* app, uint16_t id) {
    switch(id) {
    case FmpActOpen:
        if(app->action_kind == FmpMenuFavItem) {
            fmp_open_path(app, app->favs[app->fav_index].path, FmpScreenFavorites);
        } else if(app->action_kind == FmpMenuRecentItem) {
            fmp_open_path(app, app->recent[app->recent_index].path, FmpScreenRecent);
        } else if(app->action_kind == FmpMenuQuickItem) {
            fmp_quick_activate(app);
        } else if(app->action_kind == FmpMenuDupStats) {
            app->dup.cursor = 0;
            app->dup.top = 0;
            app->screen = FmpScreenDupGroup;
        } else if(app->action_kind == FmpMenuDupGroup) {
            FmpDupState* d = &app->dup;
            if(d->current_group < d->group_count) {
                FmpDupGroup* g = &d->groups[d->current_group];
                if(d->cursor < g->count)
                    fmp_open_path(app, d->files[g->members[d->cursor]].path, FmpScreenDupGroup);
            }
        } else {
            fmp_open_path(app, app->action_path, (FmpScreen)app->action_return);
        }
        break;

    case FmpActOpenFolder:
        fmp_open_in_folder(app, app->action_path, (FmpScreen)app->action_return);
        break;

    case FmpActReceivePhone:
        fmp_receive_start(app, (FmpScreen)app->action_return);
        break;

    case FmpActPageMenu:
        fmp_open_page_menu(app);
        break;

    case FmpActCopy:
        fmp_do_copy_cut(app, false);
        break;

    case FmpActCut:
        fmp_do_copy_cut(app, true);
        break;

    case FmpActPaste:
        if(app->action_kind == FmpMenuClipboard) {
            const char* dest = (app->browse.opened && app->browse.path[0]) ? app->browse.path :
                                                                             "/ext";
            fmp_start_paste_dest(app, dest, app->browse.opened ? FmpScreenBrowse : FmpScreenMenu);
        } else {
            fmp_start_paste(app);
        }
        break;

    case FmpActPasteRoot:
        fmp_start_paste_dest(app, "/ext", FmpScreenMenu);
        break;

    case FmpActClipClear: {
        fmp_clip_clear(app);
        FmpScreen ret = (FmpScreen)app->action_return;
        fmp_message_open(app, ret, "Clipboard Cleared", NULL, NULL, NULL, NULL, NULL);
        break;
    }

    case FmpActRename:
        fmp_input_open(
            app,
            FmpInputRename,
            "Rename to",
            fmp_basename(app->action_path),
            false,
            (FmpScreen)app->action_return);
        break;

    case FmpActDelete:
        fmp_ask_delete_current(app, (FmpScreen)app->action_return);
        break;

    case FmpActNewFolder:
        fmp_input_open(app, FmpInputNewFolder, "New folder name", "", true, FmpScreenBrowse);
        break;

    case FmpActNewFile:
        fmp_input_open(app, FmpInputNewFile, "New file name", "", true, FmpScreenBrowse);
        break;

    case FmpActInfo:
        if(app->action_kind == FmpMenuDupGroup) {
            FmpDupState* d = &app->dup;
            if(d->current_group < d->group_count) {
                FmpDupGroup* g = &d->groups[d->current_group];
                if(d->cursor < g->count) {
                    fmp_strlcpy(
                        app->action_path,
                        d->files[g->members[d->cursor]].path,
                        sizeof(app->action_path));
                    fmp_do_info(app);
                }
            }
        } else {
            fmp_do_info(app);
        }
        break;

    case FmpActAddFav:
        fmp_do_add_fav(app);
        break;

    case FmpActAddQuick: {
        const char* path = app->action_path;
        if(app->action_kind == FmpMenuQuickItem) {
            fmp_message_open(
                app,
                FmpScreenQuick,
                "Already a Shortcut",
                "Remove it first,",
                "then add it again.",
                NULL,
                NULL,
                NULL);
            break;
        }
        fmp_strlcpy(app->input_aux_path, path, sizeof(app->input_aux_path));
        char label[22];
        fmp_fit_text(fmp_basename(path), label, 20, 0);
        fmp_input_open(
            app, FmpInputQuickLabel, "Shortcut label", label, false, (FmpScreen)app->action_return);
        break;
    }

    case FmpActQuickAdd:
        fmp_input_open(app, FmpInputQuickPath, "Folder path", "/ext/", true, FmpScreenQuick);
        break;

    case FmpActQuickRemove:
        if(app->action_kind == FmpMenuQuickItem) {
            fmp_quick_remove_custom(app, app->quick_index);
            fmp_clamp8(&app->quick_index, &app->quick_top, app->quick_count);
            app->screen = FmpScreenQuick;
        }
        break;

    case FmpActSelectMode: {
        FmpScreen src = (FmpScreen)app->action_return;
        if(src != FmpScreenResults) src = FmpScreenBrowse;
        app->select_active = 1;
        app->select_source = (uint8_t)src;
        fmp_list_free(&app->selected);
        app->screen = src;
        break;
    }

    case FmpActSelectAll:
    case FmpActDeselectAll:
    case FmpActInvert:
        if(id == FmpActSelectAll)
            fmp_op_select_all(app, 0);
        else if(id == FmpActDeselectAll)
            fmp_op_select_all(app, 1);
        else
            fmp_op_select_all(app, 2);
        snprintf(
            app->action_title,
            sizeof(app->action_title),
            "%u Selected",
            (unsigned)app->selected.count);
        break;

    case FmpActSelectExt:
        fmp_open_selectext_menu(app);
        break;

    case FmpActSelectExtNfc:
    case FmpActSelectExtIr:
    case FmpActSelectExtSubghz:
    case FmpActSelectExtApps:
    case FmpActSelectExtText:
    case FmpActSelectExtConfig:
    case FmpActSelectExtImage: {
        static const char* const GROUPS[] = {"nfc", "ir", "sub", "fap", "txt", "cfg", "bmp,png"};
        static const uint16_t KEYS[] = {
            FmpActSelectExtNfc,
            FmpActSelectExtIr,
            FmpActSelectExtSubghz,
            FmpActSelectExtApps,
            FmpActSelectExtText,
            FmpActSelectExtConfig,
            FmpActSelectExtImage,
        };
        const char* group = GROUPS[0];
        for(uint8_t i = 0; i < 7; i++)
            if(KEYS[i] == id) group = GROUPS[i];
        char err[64];
        FmpScreen src = (app->select_source == FmpScreenResults) ? FmpScreenResults :
                                                                   FmpScreenBrowse;
        if(!fmp_op_select_ext(app, group, err, sizeof(err))) {
            app->screen = src;
            fmp_message_open(app, src, "Nothing Selected", err, NULL, NULL, NULL, NULL);
        } else {
            app->screen = src;
        }
        break;
    }

    case FmpActSelectExtCustom:
        fmp_input_open(
            app,
            FmpInputSelectExt,
            "Extensions (e.g. txt,png)",
            "",
            true,
            (FmpScreen)(app->select_source ? app->select_source : FmpScreenBrowse));
        break;

    case FmpActSelectExit: {
        /* select_source is cleared together with the selection, so read it first. */
        FmpScreen src = (FmpScreen)app->select_source;
        fmp_op_selection_clear(app);
        app->screen = (src == FmpScreenResults) ? FmpScreenResults : FmpScreenBrowse;
        break;
    }

    case FmpActSortByName:
    case FmpActSortBySize:
    case FmpActSortByType:
    case FmpActSortByModified:
        app->settings.sort_key = (uint8_t)(id - FmpActSortByName);
        fmp_settings_save(app);
        fmp_browse_reload(app);
        app->screen = FmpScreenBrowse;
        break;

    case FmpActSortToggleOrder:
        app->settings.sort_desc = !app->settings.sort_desc;
        fmp_settings_save(app);
        fmp_browse_reload(app);
        app->screen = FmpScreenBrowse;
        break;

    case FmpActRefresh:
        fmp_browse_reload(app);
        app->screen = FmpScreenBrowse;
        break;

    case FmpActFilterMenu:
        fmp_open_filter_menu(app);
        break;

    case FmpActFilterClear:
        fmp_apply_filter(app, "", "");
        break;

    case FmpActFilterNfc:
        fmp_apply_filter(app, "nfc", "NFC");
        break;

    case FmpActFilterIr:
        fmp_apply_filter(app, "ir", "IrDA");
        break;

    case FmpActFilterSubghz:
        fmp_apply_filter(app, "sub", "SubGHz");
        break;

    case FmpActFilterText:
        fmp_apply_filter(app, "txt,md,csv,log", "Text");
        break;

    case FmpActFilterApps:
        fmp_apply_filter(app, "fap", "Apps");
        break;

    case FmpActSearchRun:
    case FmpActSearchAgain:
        fmp_start_search_from_form(app);
        break;

    case FmpActSearchEditQuery:
        fmp_input_open(
            app, FmpInputSearchQuery, "Search text", app->search.query, false, FmpScreenSearch);
        break;

    case FmpActSearchEditFilters:
        app->screen = FmpScreenSearch;
        app->search.form_index = 1;
        break;

    case FmpActSearchCancel:
        if(app->search.active) fmp_search_cancel(app);
        app->screen = FmpScreenResults;
        break;

    case FmpActStorageLargest:
        app->storage_scan.cursor = 0;
        app->storage_scan.top = 0;
        app->screen = FmpScreenLargest;
        break;

    case FmpActStorageFolders:
        app->storage_scan.cursor = 0;
        app->storage_scan.top = 0;
        app->screen = FmpScreenStorageFolders;
        break;

    case FmpActStorageExts:
        app->storage_scan.cursor = 0;
        app->storage_scan.top = 0;
        app->screen = FmpScreenStorageExts;
        break;

    case FmpActStorageRescan:
        fmp_storage_start(app);
        app->screen = FmpScreenStorage;
        break;

    case FmpActDupScan:
        fmp_dup_start(app);
        app->screen = FmpScreenDupStats;
        break;

    case FmpActDupView:
        if(app->dup.phase == 3 && app->dup.current_group < app->dup.group_count) {
            app->dup.cursor = 0;
            app->dup.top = 0;
            app->screen = FmpScreenDupGroup;
        }
        break;

    case FmpActDupTrash:
        fmp_dup_do_trash(app, false);
        break;

    case FmpActDupDelete: {
        FmpDupState* d = &app->dup;
        FmpScreen ret = (FmpScreen)app->action_return;
        if(d->phase != 3 || d->current_group >= d->group_count) break;
        FmpDupGroup* g = &d->groups[d->current_group];
        if(fmp_op_dup_selected_count(g) == 0 ||
           g->selected_mask == (uint16_t)((1U << g->count) - 1U)) {
            fmp_message_open(
                app,
                ret,
                "Invalid Selection",
                "Keep at least one",
                "copy unselected.",
                NULL,
                NULL,
                NULL);
            break;
        }
        char l1[25], l2[25];
        snprintf(l1, sizeof(l1), "%u identical copies", (unsigned)fmp_op_dup_selected_count(g));
        fmp_strlcpy(l2, "Cannot be undone.", sizeof(l2));
        fmp_confirm_open(
            app, FmpConfirmDupDelete, "Delete Permanently?", l1, l2, NULL, NULL, "Delete", ret, 0);
        break;
    }

    case FmpActDupResetSelection: {
        FmpDupState* d = &app->dup;
        if(d->current_group < d->group_count) {
            FmpDupGroup* g = &d->groups[d->current_group];
            g->selected_mask = (uint16_t)(((1U << g->count) - 1U) & ~1U);
        }
        app->screen = (FmpScreen)app->action_return;
        break;
    }

    case FmpActRestore:
    case FmpActRestoreKeep:
    case FmpActRestoreReplace: {
        uint16_t idx = app->recycle.cursor;
        char err[64];
        if(idx >= app->recycle.count) break;
        char l1[25];
        fmp_fit_text(fmp_basename(app->recycle.items[idx].original), l1, 20, 0);
        if(id == FmpActRestoreReplace) {
            const FmpBinItem* it = &app->recycle.items[idx];
            if(!fmp_path_exists(app, it->original)) {
                /* The obstruction is gone (card edited in between): a plain
                 * restore is the right thing, and its result must be shown. */
                bool ok = fmp_op_restore_bin_item(app, idx, 0, err, sizeof(err));
                app->screen = FmpScreenRecycle;
                if(ok)
                    fmp_message_open(
                        app, FmpScreenRecycle, "Restored", l1, NULL, NULL, NULL, NULL);
                else
                    fmp_message_open(
                        app, FmpScreenRecycle, "Restore Failed", err, NULL, NULL, NULL, NULL);
                break;
            }
            if(fmp_path_is_dir(app, it->original) != (it->is_dir != 0)) {
                app->screen = FmpScreenRecycle;
                fmp_message_open(
                    app,
                    FmpScreenRecycle,
                    "Cannot Replace",
                    "A file and a folder",
                    "cannot replace each",
                    "other.",
                    NULL,
                    NULL);
                break;
            }
            fmp_confirm_open(
                app,
                FmpConfirmRestoreReplace,
                "Replace Existing?",
                l1,
                "Name already used.",
                "Replace it with",
                "this one?",
                "Replace",
                FmpScreenRecycle,
                idx);
            break;
        }
        uint8_t mode = (id == FmpActRestoreKeep) ? 1 : 0;
        if(fmp_op_restore_bin_item(app, idx, mode, err, sizeof(err))) {
            app->screen = FmpScreenRecycle;
            fmp_message_open(app, FmpScreenRecycle, "Restored", l1, NULL, NULL, NULL, NULL);
        } else {
            app->screen = FmpScreenRecycle;
            fmp_message_open(app, FmpScreenRecycle, "Restore Failed", err, NULL, NULL, NULL, NULL);
        }
        break;
    }

    case FmpActRestoreAll: {
        uint16_t kept = 0, failed = 0;
        uint16_t n = fmp_op_restore_all(app, &kept, &failed);
        char l1[40], l2[64], l3[64];
        snprintf(l1, sizeof(l1), "%u item(s) restored", (unsigned)n);
        /* Each line stays within 20 columns for any count that fits. */
        if(kept) snprintf(l2, sizeof(l2), "%u kept as a copy", (unsigned)kept);
        if(failed) snprintf(l3, sizeof(l3), "%u not restored", (unsigned)failed);
        /* Pack the optional lines: the message screen keeps NULL slots empty. */
        const char* a2 = NULL;
        const char* a3 = NULL;
        if(kept) a2 = l2;
        if(failed) {
            if(a2)
                a3 = l3;
            else
                a2 = l3;
        }
        app->screen = FmpScreenRecycle;
        fmp_message_open(app, FmpScreenRecycle, "Restore Finished", l1, a2, a3, NULL, NULL);
        break;
    }

    case FmpActDeleteForever: {
        uint16_t idx = app->recycle.cursor;
        if(idx >= app->recycle.count) break;
        char l1[25];
        fmp_fit_text(fmp_basename(app->recycle.items[idx].original), l1, 20, 0);
        fmp_confirm_open(
            app,
            FmpConfirmBinDelete,
            "Delete Forever?",
            l1,
            "Cannot be undone.",
            NULL,
            NULL,
            "Delete",
            FmpScreenRecycle,
            idx);
        break;
    }

    case FmpActEmptyBin:
        fmp_confirm_open(
            app,
            FmpConfirmBinEmpty,
            "Empty Recycle Bin?",
            "All recycled items",
            "will be deleted",
            "permanently.",
            NULL,
            "Empty",
            FmpScreenRecycle,
            0);
        break;

    case FmpActTextPrev:
    case FmpActTextNext: {
        FmpTextState* t = &app->text;
        uint16_t pages = t->pages ? t->pages : 1;
        if(id == FmpActTextPrev && t->page > 0)
            fmp_text_build_page(app, (uint16_t)(t->page - 1), true);
        if(id == FmpActTextNext && t->page + 1 < pages)
            fmp_text_build_page(app, (uint16_t)(t->page + 1), true);
        app->screen = FmpScreenText;
        break;
    }

    case FmpActTextFind:
        fmp_input_open(
            app, FmpInputTextFind, "Find text", app->text.find_query, false, FmpScreenText);
        break;

    case FmpActTextFindNext:
        app->screen = FmpScreenText;
        if(!app->text.has_find || !fmp_text_find(app, app->text.find_query, true)) {
            fmp_message_open(
                app,
                FmpScreenText,
                "Not Found",
                "No more matches",
                "in the preview.",
                NULL,
                NULL,
                NULL);
        }
        break;

    case FmpActTextGoto:
        fmp_input_open(app, FmpInputTextGoto, "Go to page", "", true, FmpScreenText);
        break;

    case FmpActTextLines:
        fmp_text_toggle_lines(app);
        app->screen = FmpScreenText;
        break;

    case FmpActTextEdit:
        fmp_try_edit(app, app->text.path, FmpScreenText);
        break;

    case FmpActTextHex:
        fmp_open_hex_from(app, app->text.path, FmpScreenText);
        break;

    case FmpActHexToggle:
        app->hex.ascii = !app->hex.ascii;
        app->screen = FmpScreenHex;
        break;

    case FmpActHexJump:
        fmp_input_open(app, FmpInputHexJump, "Offset (hex or dec)", "", true, FmpScreenHex);
        break;

    case FmpActEditLine: {
        FmpEditorState* e = &app->editor;
        if(!e->buf || e->cursor >= e->line_count) break;
        char initial[FMP_INPUT_MAX];
        uint16_t len = e->line_len[e->cursor];
        if(len >= sizeof(initial)) {
            /* The text input holds at most 511 characters. Opening a longer
             * line would silently cut it, and confirming the input would then
             * replace the whole line with the shorter text. Refuse instead. */
            fmp_message_open(
                app,
                FmpScreenEditor,
                "Cannot Edit Line",
                "Line is too long.",
                NULL,
                NULL,
                NULL,
                NULL);
            break;
        }
        memcpy(initial, e->buf + e->line_off[e->cursor], len);
        initial[len] = 0;
        char header[24];
        snprintf(header, sizeof(header), "Edit line %u", (unsigned)(e->cursor + 1));
        fmp_input_open(app, FmpInputEditLine, header, initial, false, FmpScreenEditor);
        break;
    }

    case FmpActEditAddAfter:
    case FmpActEditInsertBefore: {
        FmpEditorState* e = &app->editor;
        app->screen = FmpScreenEditor;
        if(!fmp_op_editor_add_line(app, id == FmpActEditAddAfter)) {
            fmp_message_open(
                app,
                FmpScreenEditor,
                "Cannot Insert",
                "Max is 8 KB or",
                "256 lines.",
                NULL,
                NULL,
                NULL);
        } else {
            if(e->top + FMP_ROWS <= e->cursor) e->top = (uint16_t)(e->cursor - FMP_ROWS + 1);
            if(e->cursor < e->top) e->top = e->cursor;
        }
        break;
    }

    case FmpActEditDeleteLine: {
        FmpEditorState* e = &app->editor;
        app->screen = FmpScreenEditor;
        if(fmp_op_editor_delete_line(app)) {
            if(e->cursor < e->top) e->top = e->cursor;
            if(e->top + FMP_ROWS > e->line_count)
                e->top = (e->line_count > FMP_ROWS) ? (uint16_t)(e->line_count - FMP_ROWS) : 0;
        }
        break;
    }

    case FmpActEditSave: {
        FmpEditorState* e = &app->editor;
        app->screen = FmpScreenEditor;
        if(!e->buf) break;
        if(!e->dirty) {
            fmp_message_open(
                app, FmpScreenEditor, "No Changes", "Nothing to save.", NULL, NULL, NULL, NULL);
            break;
        }
        char l1[25], l2[25], l3[25];
        fmp_fit_text(fmp_basename(e->path), l1, 20, 0);
        snprintf(
            l2, sizeof(l2), "%u bytes, %u lines", (unsigned)e->buf_len, (unsigned)e->line_count);
        fmp_strlcpy(l3, e->backup ? "Save with .bak copy?" : "Save without .bak?", sizeof(l3));
        fmp_confirm_open(
            app, FmpConfirmEditSave, "Save Changes?", l1, l2, l3, NULL, "Save", FmpScreenEditor, 0);
        break;
    }

    case FmpActEditBackup:
        app->editor.backup = !app->editor.backup;
        app->screen = FmpScreenEditor;
        /* Message lines are limited to 20 characters on the 128x64 screen. */
        fmp_message_open(
            app,
            FmpScreenEditor,
            ".bak Backup",
            app->editor.backup ? "A .bak copy is kept." : "No .bak copy saved.",
            NULL,
            NULL,
            NULL,
            NULL);
        break;

    case FmpActEditExit:
    case FmpActEditDiscard:
        fmp_editor_request_exit(app);
        break;

    case FmpActFavRemove:
        fmp_favorites_remove(app, app->fav_index);
        fmp_clamp8(&app->fav_index, &app->fav_top, app->fav_count);
        app->screen = FmpScreenFavorites;
        break;

    case FmpActRecentRemove:
        fmp_recent_remove(app, app->recent_index);
        fmp_clamp8(&app->recent_index, &app->recent_top, app->recent_count);
        app->screen = FmpScreenRecent;
        break;

    case FmpActRecentClear:
        fmp_confirm_open(
            app,
            FmpConfirmRecentClear,
            "Clear Recent List?",
            "All recent entries",
            "will be removed.",
            NULL,
            NULL,
            "Clear",
            FmpScreenRecent,
            0);
        break;

    case FmpActHistoryClear:
        fmp_confirm_open(
            app,
            FmpConfirmHistoryClear,
            "Clear History?",
            "All records will",
            "be removed.",
            NULL,
            NULL,
            "Clear",
            FmpScreenHistory,
            0);
        break;

    case FmpActHistoryDetails: {
        FmpHistoryItem* h = &app->history[app->history_index];
        char l1[25], l2[25], l3[25], l4[25];
        fmp_fit_text(fmp_history_label(h->type), l1, 20, 0);
        snprintf(l2, sizeof(l2), "Items: %u", (unsigned)h->count);
        fmp_strlcpy(l3, h->ok ? "Result: completed" : "Result: incomplete", sizeof(l3));
        fmp_format_time(h->when, l4, sizeof(l4));
        fmp_message_open(app, FmpScreenHistory, "Operation", l1, l2, l3, l4, NULL);
        break;
    }

    default:
        break;
    }
}

/* ------------------------------------------------------------------------- */
/* Screen input handlers                                                     */
/* ------------------------------------------------------------------------- */

static void fmp_menu_activate(FmpApp* app, uint8_t idx) {
    switch(idx) {
    case 0:
        fmp_browse_open(app, "/ext", FmpScreenMenu, "", "");
        app->screen = FmpScreenBrowse;
        break;
    case 1:
        fmp_quick_load(app);
        app->screen = FmpScreenQuick;
        break;
    case 2:
        if(app->search.active) fmp_search_cancel(app);
        app->screen = FmpScreenSearch;
        break;
    case 3:
        fmp_storage_reset(app);
        app->screen = FmpScreenStorage;
        break;
    case 4:
        if(app->dup.phase != 3) fmp_dup_free(app);
        app->screen = FmpScreenDupStats;
        break;
    case 5:
        app->recycle.cursor = 0;
        app->recycle.top = 0;
        fmp_recycle_load(app);
        app->screen = FmpScreenRecycle;
        break;
    case 6:
        fmp_favorites_load(app);
        app->fav_index = 0;
        app->fav_top = 0;
        app->screen = FmpScreenFavorites;
        break;
    case 7:
        fmp_recent_load(app);
        app->recent_index = 0;
        app->recent_top = 0;
        app->screen = FmpScreenRecent;
        break;
    case 8:
        fmp_open_clipboard_menu(app);
        break;
    case 9:
        fmp_history_load(app);
        app->history_index = 0;
        app->history_top = 0;
        app->screen = FmpScreenHistory;
        break;
    case 10:
        fmp_ui_screen_enter(app, FmpScreenSettings);
        break;
    default:
        fmp_ui_screen_enter(app, FmpScreenAbout);
        break;
    }
}

static bool fmp_in_menu(FmpApp* app, InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move8(&app->menu_index, &app->menu_top, 12, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move8(&app->menu_index, &app->menu_top, 12, 1);
        return true;
    case InputKeyOk:
        if(event->type == InputTypeShort) fmp_menu_activate(app, app->menu_index);
        return true;
    case InputKeyBack:
        return false; /* let the dispatcher stop the app */
    default:
        return true;
    }
}

static bool fmp_in_quick(FmpApp* app, InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move8(&app->quick_index, &app->quick_top, app->quick_count, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move8(&app->quick_index, &app->quick_top, app->quick_count, 1);
        return true;
    case InputKeyOk:
        if(app->quick_count == 0) return true;
        if(event->type == InputTypeShort) {
            fmp_quick_activate(app);
        } else if(event->type == InputTypeLong) {
            FmpQuickItem* q = &app->quick[app->quick_index];
            uint16_t ids[4];
            uint8_t n = 0;
            ids[n++] = FmpActOpen;
            ids[n++] = FmpActQuickAdd;
            if(!q->builtin) ids[n++] = FmpActQuickRemove;
            fmp_action_menu_open(app, FmpMenuQuickItem, q->label, FmpScreenQuick, ids, n);
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_browse(FmpApp* app, InputEvent* event) {
    FmpBrowseState* b = &app->browse;
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move16(&b->cursor, &b->top, b->opened ? b->cache.count : 0, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move16(&b->cursor, &b->top, b->opened ? b->cache.count : 0, 1);
        return true;
    case InputKeyLeft:
        if(event->type != InputTypeShort) return true;
        if(app->select_active) {
            fmp_op_selection_clear(app);
            return true;
        }
        if(b->depth > 0)
            fmp_browse_parent(app);
        else
            fmp_browse_leave(app);
        return true;
    case InputKeyRight:
        if(event->type == InputTypeShort && b->opened && b->cursor < b->cache.count &&
           (b->cache.items[b->cursor].flags & FSF_DIRECTORY)) {
            if(app->select_active) {
                char full[FMP_PATH_MAX];
                if(fmp_browse_cursor_path(app, full, sizeof(full)))
                    fmp_op_toggle_selection(app, full);
            } else {
                fmp_browse_enter_dir(app, b->cursor, true);
            }
        }
        return true;
    case InputKeyOk: {
        if(event->type == InputTypeLong) {
            if(!b->opened || b->cache.count == 0) {
                if(b->opened) fmp_open_page_menu(app);
                return true;
            }
            if(app->select_active) {
                fmp_open_batch_menu(app);
            } else {
                char full[FMP_PATH_MAX];
                if(fmp_browse_cursor_path(app, full, sizeof(full))) {
                    bool is_dir = (b->cache.items[b->cursor].flags & FSF_DIRECTORY) != 0;
                    fmp_open_item_menu(
                        app, FmpMenuBrowseItem, FmpScreenBrowse, full, is_dir, false);
                }
            }
            return true;
        }
        if(event->type != InputTypeShort) return true;
        if(!b->opened) return true;
        if(b->cache.count == 0) {
            fmp_open_page_menu(app);
            return true;
        }
        if(b->cursor >= b->cache.count) return true;
        char full[FMP_PATH_MAX];
        if(!fmp_browse_cursor_path(app, full, sizeof(full))) return true;
        bool is_dir = (b->cache.items[b->cursor].flags & FSF_DIRECTORY) != 0;
        if(app->select_active) {
            fmp_op_toggle_selection(app, full);
            fmp_feedback(app, false);
        } else if(is_dir) {
            fmp_browse_enter_dir(app, b->cursor, true);
        } else {
            fmp_open_path(app, full, FmpScreenBrowse);
        }
        return true;
    }
    case InputKeyBack:
        if(app->select_active) {
            fmp_op_selection_clear(app);
            return true;
        }
        if(b->depth > 0)
            fmp_browse_parent(app);
        else
            fmp_browse_leave(app);
        return true;
    default:
        return true;
    }
}

static bool fmp_in_action(FmpApp* app, InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event))
            fmp_move8_rows(
                &app->action_index, &app->action_top, app->action_count, -1, FMP_MENU_ROWS);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event))
            fmp_move8_rows(
                &app->action_index, &app->action_top, app->action_count, 1, FMP_MENU_ROWS);
        return true;
    case InputKeyOk:
        if(event->type == InputTypeShort && app->action_index < app->action_count) {
            uint16_t id = app->action_ids[app->action_index];
            fmp_handle_action(app, id);
        }
        return true;
    case InputKeyBack:
        fmp_go_back(app);
        return true;
    default:
        return true;
    }
}

static void fmp_confirm_ok(FmpApp* app) {
    FmpConfirmState* c = &app->confirm;
    FmpScreen back = c->return_screen;
    char err[80];
    switch(c->id) {
    case FmpConfirmConflictReplace: {
        FmpConflictReply r = {.choice = 3, .apply_all = app->conflict_apply_all != 0};
        app->screen = FmpScreenProgress;
        fmp_job_conflict_reply(app, r);
        fmp_ui_job_sync(app);
        break;
    }
    case FmpConfirmBatchDelete:
        app->screen = FmpScreenProgress;
        fmp_start_delete_pending(app, back);
        break;
    case FmpConfirmBinDelete: {
        app->screen = FmpScreenRecycle;
        if(fmp_op_delete_bin_item(app, c->arg, err, sizeof(err))) {
            fmp_message_open(
                app, FmpScreenRecycle, "Deleted Forever", NULL, NULL, NULL, NULL, NULL);
        } else {
            fmp_message_open(app, FmpScreenRecycle, "Delete Failed", err, NULL, NULL, NULL, NULL);
        }
        break;
    }
    case FmpConfirmBinEmpty: {
        uint16_t failed = 0;
        uint16_t n = fmp_op_empty_bin(app, &failed);
        char l1[40], l2[64];
        app->screen = FmpScreenRecycle;
        snprintf(l1, sizeof(l1), "%u entries removed", (unsigned)n);
        if(failed) {
            snprintf(l2, sizeof(l2), "%u could not be removed", (unsigned)failed);
            fmp_message_open(app, FmpScreenRecycle, "Bin Emptied", l1, l2, NULL, NULL, NULL);
        } else {
            fmp_message_open(app, FmpScreenRecycle, "Bin Emptied", l1, NULL, NULL, NULL, NULL);
        }
        break;
    }
    case FmpConfirmRestoreReplace: {
        /* The restore reloads the bin, so capture the name of the item being
         * restored before the list shifts underneath it. */
        char restored[25];
        if(c->arg < app->recycle.count)
            fmp_fit_text(fmp_basename(app->recycle.items[c->arg].original), restored, 20, 0);
        else
            fmp_strlcpy(restored, "item", sizeof(restored));
        app->screen = FmpScreenRecycle;
        if(fmp_op_restore_bin_item(app, c->arg, 2, err, sizeof(err))) {
            fmp_message_open(app, FmpScreenRecycle, "Restored", restored, NULL, NULL, NULL, NULL);
        } else {
            fmp_message_open(app, FmpScreenRecycle, "Restore Failed", err, NULL, NULL, NULL, NULL);
        }
        break;
    }
    case FmpConfirmEditSave: {
        app->screen = FmpScreenEditor;
        if(fmp_op_save_editor(app, err, sizeof(err))) {
            fmp_message_open(
                app, FmpScreenEditor, "Saved", "Saved to SD card.", NULL, NULL, NULL, NULL);
        } else {
            fmp_message_open(app, FmpScreenEditor, "Save Failed", err, NULL, NULL, NULL, NULL);
        }
        break;
    }
    case FmpConfirmEditDiscard:
        fmp_leave_editor(app);
        break;
    case FmpConfirmHistoryClear:
        app->history_count = 0;
        app->history_index = 0;
        app->history_top = 0;
        fmp_history_save(app);
        app->screen = FmpScreenHistory;
        break;
    case FmpConfirmRecentClear:
        app->recent_count = 0;
        app->recent_index = 0;
        app->recent_top = 0;
        fmp_recent_save(app);
        app->screen = FmpScreenRecent;
        break;
    case FmpConfirmRenameOverwrite:
        if(fmp_op_rename(app, app->action_path, app->input_buf, true, err, sizeof(err))) {
            app->screen = back;
            fmp_after_screen_refresh(app, back);
            fmp_message_open(app, back, "Renamed", app->input_buf, NULL, NULL, NULL, NULL);
        } else {
            app->screen = back;
            fmp_after_screen_refresh(app, back);
            fmp_message_open(app, back, "Rename Failed", err, NULL, NULL, NULL, NULL);
        }
        break;
    case FmpConfirmDupDelete: {
        app->screen = back;
        FmpDupState* d = &app->dup;
        if(d->phase == 3 && d->current_group < d->group_count) {
            uint8_t count = fmp_op_dup_selected_count(&d->groups[d->current_group]);
            char l1[25];
            if(fmp_op_dup_trash(app, true, err, sizeof(err))) {
                snprintf(l1, sizeof(l1), "%u copies deleted", (unsigned)count);
                fmp_message_open(
                    app,
                    back,
                    "Deleted Forever",
                    l1,
                    "Original kept as",
                    "a backup copy.",
                    NULL,
                    NULL);
            } else {
                fmp_message_open(app, back, "Delete Failed", err, NULL, NULL, NULL, NULL);
            }
        }
        break;
    }
    default:
        break;
    }
}

static bool fmp_in_confirm(FmpApp* app, InputEvent* event) {
    FmpConfirmState* s = &app->confirm;
    switch(event->key) {
    case InputKeyLeft:
    case InputKeyRight:
    case InputKeyUp:
    case InputKeyDown:
        if(FMP_EV_TAP(event)) s->selected = s->selected ? 0 : 1;
        return true;
    case InputKeyOk:
        if(event->type == InputTypeShort) {
            if(s->selected == 0)
                fmp_confirm_ok(app);
            else
                fmp_go_back(app);
        }
        return true;
    case InputKeyBack:
        fmp_go_back(app);
        return true;
    default:
        return true;
    }
}

static bool fmp_in_message(FmpApp* app, InputEvent* event) {
    if(event->key == InputKeyOk || event->key == InputKeyBack) {
        if(event->type == InputTypeShort || event->type == InputTypeLong) fmp_go_back(app);
    }
    return true;
}

static void fmp_search_form_change(FmpApp* app, uint8_t row, int dir) {
    FmpSearchState* s = &app->search;
    uint8_t types = fmp_search_type_count();
    switch(row) {
    case 1:
        s->type = (uint8_t)((s->type + types + dir) % types);
        break;
    case 2:
        s->scope = s->scope ? 0 : 1;
        break;
    case 3:
        s->size = (uint8_t)((s->size + 4 + dir) % 4);
        break;
    case 4:
        s->date = (uint8_t)((s->date + 4 + dir) % 4);
        break;
    case 5:
        s->recursive = !s->recursive;
        break;
    default:
        break;
    }
}

static bool fmp_in_search(FmpApp* app, InputEvent* event) {
    FmpSearchState* s = &app->search;
    if(s->active) {
        if((event->key == InputKeyBack) &&
           (event->type == InputTypeShort || event->type == InputTypeLong)) {
            fmp_search_cancel(app);
            s->cursor = 0;
            s->top = 0;
            app->screen = FmpScreenResults;
        }
        return true;
    }
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event) && s->form_index > 0) s->form_index--;
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event) && s->form_index < 7) s->form_index++;
        return true;
    case InputKeyLeft:
        if(event->type == InputTypeShort) fmp_search_form_change(app, s->form_index, -1);
        return true;
    case InputKeyRight:
        if(event->type == InputTypeShort) fmp_search_form_change(app, s->form_index, 1);
        return true;
    case InputKeyOk:
        if(event->type != InputTypeShort) return true;
        switch(s->form_index) {
        case 0:
            fmp_input_open(
                app, FmpInputSearchQuery, "Search text", s->query, false, FmpScreenSearch);
            break;
        case 6:
            fmp_start_search_from_form(app);
            break;
        case 7:
            s->query[0] = 0;
            s->type = 0;
            s->scope = 0;
            s->size = 0;
            s->date = 0;
            s->recursive = 1;
            s->form_index = 0;
            break;
        default:
            fmp_search_form_change(app, s->form_index, 1);
            break;
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_results(FmpApp* app, InputEvent* event) {
    FmpSearchState* s = &app->search;
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move16(&s->cursor, &s->top, s->results.count, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move16(&s->cursor, &s->top, s->results.count, 1);
        return true;
    case InputKeyOk: {
        const char* path = fmp_results_cursor_path(app);
        if(event->type == InputTypeLong) {
            if(app->select_active)
                fmp_open_batch_menu(app);
            else
                fmp_open_results_page_menu(app);
            return true;
        }
        if(event->type != InputTypeShort) return true;
        if(!path) return true;
        if(app->select_active) {
            fmp_op_toggle_selection(app, path);
            fmp_feedback(app, false);
        } else {
            fmp_open_item_menu(
                app, FmpMenuResultsItem, FmpScreenResults, path, fmp_path_is_dir(app, path), true);
        }
        return true;
    }
    case InputKeyBack:
        if(app->select_active) {
            fmp_op_selection_clear(app);
        } else {
            app->screen = FmpScreenSearch;
        }
        return true;
    default:
        return true;
    }
}

static bool fmp_in_storage(FmpApp* app, InputEvent* event) {
    FmpStorageState* st = &app->storage_scan;
    if(st->phase == 1) {
        if(event->key == InputKeyBack &&
           (event->type == InputTypeShort || event->type == InputTypeLong)) {
            fmp_storage_cancel(app);
        }
        return true;
    }
    switch(event->key) {
    case InputKeyUp:
        if(st->phase == 2 && FMP_EV_TAP(event)) fmp_move16(&st->cursor, &st->top, 8, -1);
        return true;
    case InputKeyDown:
        if(st->phase == 2 && FMP_EV_TAP(event)) fmp_move16(&st->cursor, &st->top, 8, 1);
        return true;
    case InputKeyOk:
        if(event->type != InputTypeShort) return true;
        if(st->phase == 0 || st->phase == 3 || st->phase == 4) {
            fmp_storage_start(app);
            app->screen = FmpScreenStorage;
        } else if(st->phase == 2) {
            static const uint16_t IDS[4] = {
                FmpActStorageLargest, FmpActStorageFolders, FmpActStorageExts, FmpActStorageRescan};
            fmp_action_menu_open(app, FmpMenuStorageDetails, "Storage", FmpScreenStorage, IDS, 4);
        }
        return true;
    case InputKeyBack:
        if(st->phase == 1) {
            fmp_storage_cancel(app);
            return true;
        }
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_storage_list(FmpApp* app, InputEvent* event) {
    FmpStorageState* st = &app->storage_scan;
    uint16_t count = 0;
    if(app->screen == FmpScreenLargest)
        count = st->largest_count;
    else if(app->screen == FmpScreenStorageFolders)
        count = st->folder_count;
    else
        count = st->ext_count;
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move16(&st->cursor, &st->top, count, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move16(&st->cursor, &st->top, count, 1);
        return true;
    case InputKeyOk:
        if(app->screen == FmpScreenLargest && event->type == InputTypeShort &&
           st->cursor < st->largest_count) {
            uint16_t ids[6] = {
                FmpActOpen, FmpActOpenFolder, FmpActCopy, FmpActCut, FmpActInfo, FmpActAddFav};
            fmp_action_menu_open(
                app,
                FmpMenuLargestItem,
                fmp_basename(st->largest[st->cursor].path),
                FmpScreenLargest,
                ids,
                6);
            fmp_strlcpy(app->action_path, st->largest[st->cursor].path, sizeof(app->action_path));
            app->action_path_is_dir = 0;
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenStorage;
        st->cursor = 0;
        st->top = 0;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_dupstats(FmpApp* app, InputEvent* event) {
    FmpDupState* d = &app->dup;
    if(d->phase == 1 || d->phase == 2) {
        if(event->key == InputKeyBack &&
           (event->type == InputTypeShort || event->type == InputTypeLong)) {
            fmp_dup_cancel(app);
        }
        return true;
    }
    if(d->phase != 3 || d->group_count == 0) {
        switch(event->key) {
        case InputKeyOk:
            if(event->type == InputTypeShort) {
                fmp_dup_start(app);
                app->screen = FmpScreenDupStats;
            }
            return true;
        case InputKeyBack:
            app->screen = FmpScreenMenu;
            return true;
        default:
            return true;
        }
    }
    switch(event->key) {
    case InputKeyUp:
    case InputKeyLeft:
        if(FMP_EV_TAP(event)) {
            d->current_group = (uint8_t)((d->current_group + d->group_count - 1) % d->group_count);
            d->cursor = 0;
            d->top = 0;
        }
        return true;
    case InputKeyDown:
    case InputKeyRight:
        if(FMP_EV_TAP(event)) {
            d->current_group = (uint8_t)((d->current_group + 1) % d->group_count);
            d->cursor = 0;
            d->top = 0;
        }
        return true;
    case InputKeyOk:
        if(event->type == InputTypeShort) {
            d->cursor = 0;
            d->top = 0;
            app->screen = FmpScreenDupGroup;
        } else if(event->type == InputTypeLong) {
            fmp_dup_menu_open(app, FmpMenuDupStats, FmpScreenDupStats);
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_dupgroup(FmpApp* app, InputEvent* event) {
    FmpDupState* d = &app->dup;
    if(d->phase != 3 || d->current_group >= d->group_count) {
        app->screen = FmpScreenDupStats;
        return true;
    }
    FmpDupGroup* g = &d->groups[d->current_group];
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move8(&d->cursor, &d->top, g->count, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move8(&d->cursor, &d->top, g->count, 1);
        return true;
    case InputKeyOk:
        if(event->type == InputTypeLong) {
            fmp_dup_menu_open(app, FmpMenuDupGroup, FmpScreenDupGroup);
        } else if(event->type == InputTypeShort && d->cursor < g->count) {
            if(g->verified != 1) {
                fmp_message_open(
                    app,
                    FmpScreenDupGroup,
                    "Not Verified",
                    "These files differ.",
                    NULL,
                    NULL,
                    NULL,
                    NULL);
                break;
            }
            g->selected_mask ^= (uint16_t)(1U << d->cursor);
            fmp_feedback(app, false);
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenDupStats;
        return true;
    default:
        return true;
    }
    return true;
}

static bool fmp_in_recycle(FmpApp* app, InputEvent* event) {
    FmpRecycleState* r = &app->recycle;
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move16(&r->cursor, &r->top, r->count, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move16(&r->cursor, &r->top, r->count, 1);
        return true;
    case InputKeyOk:
        if(event->type == InputTypeLong) {
            if(r->count) {
                static const uint16_t IDS[2] = {FmpActRestoreAll, FmpActEmptyBin};
                fmp_action_menu_open(
                    app, FmpMenuRecyclePage, "Recycle Bin", FmpScreenRecycle, IDS, 2);
            }
        } else if(event->type == InputTypeShort && r->count && r->cursor < r->count) {
            uint16_t ids[6];
            uint8_t n = 0;
            ids[n++] = FmpActRestore;
            ids[n++] = FmpActRestoreKeep;
            if(fmp_path_exists(app, r->items[r->cursor].original) &&
               fmp_path_is_dir(app, r->items[r->cursor].original) ==
                   (r->items[r->cursor].is_dir != 0))
                ids[n++] = FmpActRestoreReplace;
            ids[n++] = FmpActDeleteForever;
            fmp_action_menu_open(
                app,
                FmpMenuRecycleItem,
                fmp_basename(r->items[r->cursor].original),
                FmpScreenRecycle,
                ids,
                n);
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_info(FmpApp* app, InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move8(&app->info_index, &app->info_top, 8, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move8(&app->info_index, &app->info_top, 8, 1);
        return true;
    case InputKeyBack:
        fmp_go_back(app);
        return true;
    default:
        return true;
    }
}

static void fmp_text_menu_open(FmpApp* app) {
    uint16_t ids[10];
    uint8_t n = 0;
    ids[n++] = FmpActTextNext;
    ids[n++] = FmpActTextPrev;
    ids[n++] = FmpActTextFind;
    if(app->text.has_find) ids[n++] = FmpActTextFindNext;
    ids[n++] = FmpActTextGoto;
    ids[n++] = FmpActTextLines;
    ids[n++] = FmpActTextEdit;
    ids[n++] = FmpActTextHex;
    ids[n++] = FmpActInfo;
    fmp_action_menu_open(app, FmpMenuText, "Text Viewer", FmpScreenText, ids, n);
    fmp_strlcpy(app->action_path, app->text.path, sizeof(app->action_path));
    app->action_path_is_dir = 0;
}

static bool fmp_in_text(FmpApp* app, InputEvent* event) {
    FmpTextState* t = &app->text;
    uint16_t pages = t->pages ? t->pages : 1;
    switch(event->key) {
    case InputKeyUp:
    case InputKeyLeft:
        if(FMP_EV_TAP(event)) {
            if(t->page > 0) fmp_text_build_page(app, (uint16_t)(t->page - 1), true);
        }
        return true;
    case InputKeyDown:
    case InputKeyRight:
        if(FMP_EV_TAP(event)) {
            if(t->page + 1 < pages) fmp_text_build_page(app, (uint16_t)(t->page + 1), true);
        }
        return true;
    case InputKeyOk:
        if(event->type == InputTypeLong)
            fmp_text_menu_open(app);
        else if(event->type == InputTypeShort) {
            if(t->page + 1 < pages) fmp_text_build_page(app, (uint16_t)(t->page + 1), true);
        }
        return true;
    case InputKeyBack:
        fmp_go_back(app);
        return true;
    default:
        return true;
    }
}

static void fmp_hex_menu_open(FmpApp* app) {
    uint16_t ids[6];
    uint8_t n = 0;
    ids[n++] = FmpActHexToggle;
    ids[n++] = FmpActHexJump;
    FmpFileType type = fmp_type_from_name(app->hex.path, false);
    if(type == FmpTypeText || type == FmpTypeConfig) {
        ids[n++] = FmpActTextEdit;
        fmp_strlcpy(app->action_path, app->hex.path, sizeof(app->action_path));
        app->action_path_is_dir = 0;
    }
    ids[n++] = FmpActInfo;
    fmp_action_menu_open(app, FmpMenuHex, fmp_basename(app->hex.path), FmpScreenHex, ids, n);
    fmp_strlcpy(app->action_path, app->hex.path, sizeof(app->action_path));
    app->action_path_is_dir = 0;
}

static bool fmp_in_hex(FmpApp* app, InputEvent* event) {
    FmpHexState* h = &app->hex;
    if(h->data_len == 0) {
        if(event->key == InputKeyBack)
            fmp_go_back(app);
        else if(event->key == InputKeyOk && event->type == InputTypeLong)
            fmp_hex_menu_open(app);
        return true;
    }
    uint8_t last = (uint8_t)(h->data_len - 1);
    switch(event->key) {
    case InputKeyLeft:
        if(FMP_EV_TAP(event)) {
            if(h->selected > 0) h->selected--;
        }
        return true;
    case InputKeyRight:
        if(FMP_EV_TAP(event)) {
            if(h->selected < last) h->selected++;
        }
        return true;
    case InputKeyUp:
        if(FMP_EV_TAP(event)) {
            if(h->selected >= 4) {
                h->selected = (uint8_t)(h->selected - 4);
            } else if(h->page > 0) {
                fmp_hex_goto_page(app, h->page - 1);
                h->selected = (uint8_t)(h->data_len ? h->data_len - 1 : 0);
            }
        }
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) {
            if((uint16_t)h->selected + 4 < h->data_len) {
                h->selected = (uint8_t)(h->selected + 4);
            } else if(h->page + 1 < h->pages) {
                fmp_hex_goto_page(app, h->page + 1);
                h->selected = 0;
            } else if(h->selected < last) {
                h->selected = last;
            }
        }
        return true;
    case InputKeyOk:
        if(event->type == InputTypeLong)
            fmp_hex_menu_open(app);
        else if(event->type == InputTypeShort)
            h->ascii = !h->ascii;
        return true;
    case InputKeyBack:
        fmp_go_back(app);
        return true;
    default:
        return true;
    }
}

static bool fmp_in_editor(FmpApp* app, InputEvent* event) {
    FmpEditorState* e = &app->editor;
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) {
            fmp_move16(&e->cursor, &e->top, e->line_count, -1);
            if(e->top + FMP_ROWS > e->line_count)
                e->top = (e->line_count > FMP_ROWS) ? (uint16_t)(e->line_count - FMP_ROWS) : 0;
        }
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) {
            fmp_move16(&e->cursor, &e->top, e->line_count, 1);
            if(e->top + FMP_ROWS > e->line_count)
                e->top = (e->line_count > FMP_ROWS) ? (uint16_t)(e->line_count - FMP_ROWS) : 0;
        }
        return true;
    case InputKeyOk:
        if(event->type == InputTypeLong) {
            fmp_editor_menu_open(app);
        } else if(event->type == InputTypeShort) {
            fmp_handle_action(app, FmpActEditLine);
        }
        return true;
    case InputKeyBack:
        fmp_editor_request_exit(app);
        return true;
    default:
        return true;
    }
}

static void fmp_fav_activate(FmpApp* app) {
    if(app->fav_index >= app->fav_count) return;
    FmpFavItem* f = &app->favs[app->fav_index];
    fmp_open_path(app, f->path, FmpScreenFavorites);
}

static bool fmp_in_favorites(FmpApp* app, InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move8(&app->fav_index, &app->fav_top, app->fav_count, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move8(&app->fav_index, &app->fav_top, app->fav_count, 1);
        return true;
    case InputKeyOk:
        if(app->fav_count == 0) return true;
        if(event->type == InputTypeShort) {
            fmp_fav_activate(app);
        } else if(event->type == InputTypeLong) {
            static const uint16_t IDS[3] = {FmpActOpen, FmpActInfo, FmpActFavRemove};
            fmp_action_menu_open(
                app, FmpMenuFavItem, app->favs[app->fav_index].label, FmpScreenFavorites, IDS, 3);
            fmp_strlcpy(
                app->action_path, app->favs[app->fav_index].path, sizeof(app->action_path));
            app->action_path_is_dir = app->favs[app->fav_index].is_dir;
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_recent(FmpApp* app, InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event))
            fmp_move8(&app->recent_index, &app->recent_top, app->recent_count, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event))
            fmp_move8(&app->recent_index, &app->recent_top, app->recent_count, 1);
        return true;
    case InputKeyOk:
        if(app->recent_count == 0) return true;
        if(event->type == InputTypeShort) {
            fmp_open_path(app, app->recent[app->recent_index].path, FmpScreenRecent);
        } else if(event->type == InputTypeLong) {
            uint16_t ids[4];
            uint8_t n = 0;
            ids[n++] = FmpActOpen;
            ids[n++] = FmpActInfo;
            ids[n++] = FmpActRecentRemove;
            ids[n++] = FmpActRecentClear;
            fmp_action_menu_open(
                app,
                FmpMenuRecentItem,
                fmp_basename(app->recent[app->recent_index].path),
                FmpScreenRecent,
                ids,
                n);
            fmp_strlcpy(
                app->action_path, app->recent[app->recent_index].path, sizeof(app->action_path));
            app->action_path_is_dir = 0;
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_history(FmpApp* app, InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event))
            fmp_move8(&app->history_index, &app->history_top, app->history_count, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event))
            fmp_move8(&app->history_index, &app->history_top, app->history_count, 1);
        return true;
    case InputKeyOk:
        if(app->history_count == 0 || event->type == InputTypeRepeat) return true;
        if(event->type == InputTypeLong) {
            static const uint16_t IDS[2] = {FmpActHistoryDetails, FmpActHistoryClear};
            fmp_action_menu_open(app, FmpMenuHistoryPage, "History", FmpScreenHistory, IDS, 2);
        } else {
            fmp_handle_action(app, FmpActHistoryDetails);
        }
        return true;
    case InputKeyBack:
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static void fmp_setting_change(FmpApp* app, uint8_t idx, int dir) {
    FmpSettings* s = &app->settings;
    (void)dir;
    switch(idx) {
    case 0:
        s->hidden = !s->hidden;
        break;
    case 1:
        s->sort_key = (uint8_t)((s->sort_key + 1) % FmpSortKeyCount);
        break;
    case 2:
        s->sort_desc = !s->sort_desc;
        break;
    case 3:
        s->recycle = !s->recycle;
        break;
    case 4:
        s->confirm_del = !s->confirm_del;
        break;
    case 5:
        s->history = !s->history;
        break;
    case 6:
        s->recent = !s->recent;
        break;
    case 7:
        s->backup = !s->backup;
        break;
    case 8:
        s->vibro = !s->vibro;
        break;
    default:
        break;
    }
    fmp_settings_save(app);
    if(idx <= 2 && app->browse.path[0]) fmp_browse_reload(app);
}

static bool fmp_in_settings(FmpApp* app, InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event)) fmp_move8(&app->settings_index, &app->settings_top, 9, -1);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) fmp_move8(&app->settings_index, &app->settings_top, 9, 1);
        return true;
    case InputKeyLeft:
        if(event->type == InputTypeShort) fmp_setting_change(app, app->settings_index, -1);
        return true;
    case InputKeyRight:
    case InputKeyOk:
        if(event->type == InputTypeShort) fmp_setting_change(app, app->settings_index, 1);
        return true;
    case InputKeyBack:
        app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_about(FmpApp* app, InputEvent* event) {
    /* Pages step one at a time and stop at the first and last page. */
    switch(event->key) {
    case InputKeyLeft:
    case InputKeyUp:
        if(event->type == InputTypeShort && app->about_page > 0) app->about_page--;
        return true;
    case InputKeyRight:
    case InputKeyDown:
        if(event->type == InputTypeShort && app->about_page + 1 < FMP_ABOUT_PAGES)
            app->about_page++;
        return true;
    case InputKeyOk:
    case InputKeyBack:
        if(event->type == InputTypeShort || event->type == InputTypeLong)
            app->screen = FmpScreenMenu;
        return true;
    default:
        return true;
    }
}

static bool fmp_in_progress(FmpApp* app, InputEvent* event) {
    if(event->key == InputKeyBack &&
       (event->type == InputTypeShort || event->type == InputTypeLong)) {
        fmp_job_cancel(app);
    }
    return true;
}

/* Leaves the phone screen: stops the BLE link and refreshes the screen we came from. */
static void fmp_send_leave(FmpApp* app) {
    fmp_share_link_stop(app);
    FmpScreen ret = app->share_return;
    if(ret == FmpScreenMenu || (unsigned)ret > (unsigned)FmpScreenAbout) ret = FmpScreenBrowse;
    app->screen = ret;
    fmp_after_screen_refresh(app, ret);
}

static bool fmp_in_send(FmpApp* app, InputEvent* event) {
    bool short_press = (event->type == InputTypeShort || event->type == InputTypeLong);
    if(!short_press) return true;
    if(event->key == InputKeyBack) {
        if(fmp_share_active(app)) {
            fmp_share_cancel(app); /* first Back cancels, second Back leaves */
        } else {
            fmp_send_leave(app);
        }
        return true;
    }
    if(event->key == InputKeyOk || event->key == InputKeyRight) {
        if(!fmp_share_active(app) && app->share.phase != FmpShareIdle) fmp_send_leave(app);
        return true;
    }
    return true;
}

static void fmp_conflict_reply(FmpApp* app, uint8_t choice) {
    FmpConflictReply r = {.choice = choice, .apply_all = app->conflict_apply_all != 0};
    app->screen = FmpScreenProgress;
    fmp_job_conflict_reply(app, r);
    fmp_ui_job_sync(app);
}

static bool fmp_in_conflict(FmpApp* app, InputEvent* event) {
    FmpJob* j = &app->job;
    const uint8_t count = 5;
    switch(event->key) {
    case InputKeyUp:
        if(FMP_EV_TAP(event))
            app->conflict_index = (uint8_t)((app->conflict_index + count - 1) % count);
        return true;
    case InputKeyDown:
        if(FMP_EV_TAP(event)) app->conflict_index = (uint8_t)((app->conflict_index + 1) % count);
        return true;
    case InputKeyLeft:
    case InputKeyRight:
        if(FMP_EV_TAP(event)) app->conflict_apply_all = !app->conflict_apply_all;
        return true;
    case InputKeyOk:
        if(event->type != InputTypeShort) return true;
        switch(app->conflict_index) {
        case 0:
            fmp_conflict_reply(app, 1);
            break;
        case 1:
            fmp_conflict_reply(app, 2);
            break;
        case 2: {
            if(!j->pending_replace_ok) {
                /* Replacing a folder with a file (or the reverse), or an item with
                 * itself, would destroy data the user did not mean to touch. */
                bool mismatch = (j->pending_dst_dir != (uint8_t)(j->pending == 2));
                fmp_message_open(
                    app,
                    FmpScreenConflict,
                    "Cannot Replace",
                    mismatch ? "A file and a folder" : "Source and target",
                    mismatch ? "cannot replace each" : "are the same place.",
                    mismatch ? "other. Use Skip." : "Use Skip or Keep",
                    mismatch ? NULL : "Both.",
                    NULL);
                break;
            }
            char l1[25];
            fmp_fit_text(fmp_basename(j->pending_dst), l1, 20, 0);
            const char* l2 = (j->pending == 2) ? "Folders are merged." : "File is replaced";
            const char* l3 = (j->pending == 2) ? "Files that clash" : "only after the new";
            const char* l4 = (j->pending == 2) ? "ask separately." : "copy is verified.";
            fmp_confirm_open(
                app,
                FmpConfirmConflictReplace,
                "Replace Existing?",
                l1,
                l2,
                l3,
                l4,
                "Replace",
                FmpScreenConflict,
                0);
            break;
        }
        case 3:
            fmp_conflict_reply(app, 4);
            break;
        default:
            app->conflict_apply_all = !app->conflict_apply_all;
            break;
        }
        return true;
    case InputKeyBack:
        fmp_conflict_reply(app, 4);
        return true;
    default:
        return true;
    }
}

bool fmp_ui_input(FmpApp* app, InputEvent* event) {
    if(!app || !event) return false;
    if(event->type == InputTypePress || event->type == InputTypeRelease) return false;
    if(app->input_active) return false;
    bool handled = true;
    switch(app->screen) {
    case FmpScreenMenu:
        handled = fmp_in_menu(app, event);
        break;
    case FmpScreenBrowse:
        handled = fmp_in_browse(app, event);
        break;
    case FmpScreenActionMenu:
        handled = fmp_in_action(app, event);
        break;
    case FmpScreenConfirm:
        handled = fmp_in_confirm(app, event);
        break;
    case FmpScreenMessage:
        handled = fmp_in_message(app, event);
        break;
    case FmpScreenQuick:
        handled = fmp_in_quick(app, event);
        break;
    case FmpScreenSearch:
        handled = fmp_in_search(app, event);
        break;
    case FmpScreenResults:
        handled = fmp_in_results(app, event);
        break;
    case FmpScreenStorage:
        handled = fmp_in_storage(app, event);
        break;
    case FmpScreenStorageFolders:
    case FmpScreenStorageExts:
    case FmpScreenLargest:
        handled = fmp_in_storage_list(app, event);
        break;
    case FmpScreenDupStats:
        handled = fmp_in_dupstats(app, event);
        break;
    case FmpScreenDupGroup:
        handled = fmp_in_dupgroup(app, event);
        break;
    case FmpScreenRecycle:
        handled = fmp_in_recycle(app, event);
        break;
    case FmpScreenInfo:
        handled = fmp_in_info(app, event);
        break;
    case FmpScreenText:
        handled = fmp_in_text(app, event);
        break;
    case FmpScreenEditor:
        handled = fmp_in_editor(app, event);
        break;
    case FmpScreenHex:
        handled = fmp_in_hex(app, event);
        break;
    case FmpScreenFavorites:
        handled = fmp_in_favorites(app, event);
        break;
    case FmpScreenRecent:
        handled = fmp_in_recent(app, event);
        break;
    case FmpScreenHistory:
        handled = fmp_in_history(app, event);
        break;
    case FmpScreenSettings:
        handled = fmp_in_settings(app, event);
        break;
    case FmpScreenAbout:
        handled = fmp_in_about(app, event);
        break;
    case FmpScreenProgress:
        handled = fmp_in_progress(app, event);
        break;
    case FmpScreenConflict:
        handled = fmp_in_conflict(app, event);
        break;
    case FmpScreenSend:
        handled = fmp_in_send(app, event);
        break;
    default:
        handled = false;
        break;
    }
    if(handled) fmp_redraw(app);
    return handled;
}

/* ------------------------------------------------------------------------- */
/* Text input results                                                        */
/* ------------------------------------------------------------------------- */

void fmp_ui_input_done(FmpApp* app) {
    if(!app) return;
    uint8_t act = app->input_action;
    app->input_action = FmpInputNone;
    app->input_active = 0;
    FmpScreen ret = app->input_return;
    char err[80];
    err[0] = 0;
    app->input_buf[sizeof(app->input_buf) - 1] = 0;
    switch(act) {
    case FmpInputSearchQuery:
        fmp_strlcpy(app->search.query, app->input_buf, sizeof(app->search.query));
        app->screen = FmpScreenSearch;
        break;
    case FmpInputNewFolder:
    case FmpInputNewFile: {
        bool folder = (act == FmpInputNewFolder);
        bool ok = fmp_op_create(app, folder, app->input_buf, app->browse.path, err, sizeof(err));
        app->screen = FmpScreenBrowse;
        if(ok) {
            fmp_browse_reload(app);
            char l1[25];
            fmp_fit_text(app->input_buf, l1, 20, 0);
            fmp_message_open(
                app,
                FmpScreenBrowse,
                folder ? "Folder Created" : "File Created",
                l1,
                NULL,
                NULL,
                NULL,
                NULL);
        } else {
            fmp_message_open(app, FmpScreenBrowse, "Cannot Create", err, NULL, NULL, NULL, NULL);
        }
        break;
    }
    case FmpInputRename:
        if(fmp_op_rename(app, app->action_path, app->input_buf, false, err, sizeof(err))) {
            app->screen = ret;
            fmp_after_screen_refresh(app, ret);
            char l1[25];
            fmp_fit_text(app->input_buf, l1, 20, 0);
            fmp_message_open(app, ret, "Renamed", l1, NULL, NULL, NULL, NULL);
        } else if(strstr(err, "name is taken") != NULL) {
            char parent[FMP_PATH_MAX], target[FMP_PATH_MAX];
            fmp_dirname(app->action_path, parent, sizeof(parent));
            bool kinds_differ = fmp_path_join(target, sizeof(target), parent, app->input_buf) &&
                                fmp_path_exists(app, target) &&
                                fmp_path_is_dir(app, target) !=
                                    fmp_path_is_dir(app, app->action_path);
            app->screen = ret;
            fmp_after_screen_refresh(app, ret);
            if(kinds_differ) {
                /* Same rule as the job engine: a folder is never replaced by a
                 * file (or the reverse), so do not offer "Overwrite". */
                fmp_message_open(
                    app,
                    ret,
                    "Cannot Replace",
                    "A file and a folder",
                    "cannot replace each",
                    "other.",
                    NULL,
                    NULL);
            } else {
                char l1[25];
                fmp_fit_text(app->input_buf, l1, 20, 0);
                fmp_confirm_open(
                    app,
                    FmpConfirmRenameOverwrite,
                    "Overwrite Existing?",
                    l1,
                    "Name already used.",
                    "Replace it with",
                    "this one?",
                    "Overwrite",
                    ret,
                    0);
            }
        } else {
            app->screen = ret;
            fmp_after_screen_refresh(app, ret);
            fmp_message_open(app, ret, "Rename Failed", err, NULL, NULL, NULL, NULL);
        }
        break;
    case FmpInputSelectExt: {
        char exts[48];
        fmp_str_tolower(exts, app->input_buf, sizeof(exts));
        FmpScreen sel = (FmpScreen)(app->select_source ? app->select_source : FmpScreenBrowse);
        app->screen = sel;
        if(fmp_op_select_ext(app, exts, err, sizeof(err))) {
            fmp_feedback(app, false);
        } else {
            fmp_message_open(app, sel, "Nothing Selected", err, NULL, NULL, NULL, NULL);
        }
        break;
    }
    case FmpInputHexJump: {
        uint32_t off = 0;
        app->screen = FmpScreenHex;
        if(fmp_parse_offset(app->input_buf, &off)) {
            fmp_hex_goto_page(app, off / 16U);
        } else {
            fmp_message_open(
                app,
                FmpScreenHex,
                "Invalid Offset",
                "Use hex like 0x1F",
                "or decimal.",
                NULL,
                NULL,
                NULL);
        }
        break;
    }
    case FmpInputTextFind:
        app->screen = FmpScreenText;
        if(fmp_text_find(app, app->input_buf, false)) {
            fmp_feedback(app, false);
        } else {
            fmp_message_open(
                app, FmpScreenText, "Not Found", "No match in", "the preview.", NULL, NULL, NULL);
        }
        break;
    case FmpInputTextGoto: {
        uint32_t page = 0;
        app->screen = FmpScreenText;
        if(fmp_parse_offset(app->input_buf, &page) && page >= 1) {
            uint16_t pages = app->text.pages ? app->text.pages : 1;
            if(page > pages) page = pages;
            fmp_text_build_page(app, (uint16_t)(page - 1), true);
        } else {
            fmp_message_open(
                app,
                FmpScreenText,
                "Invalid Page",
                "Enter a page",
                "number from 1.",
                NULL,
                NULL,
                NULL);
        }
        break;
    }
    case FmpInputEditLine:
        app->screen = FmpScreenEditor;
        if(!fmp_op_editor_set_line(app, app->editor.cursor, app->input_buf, err, sizeof(err))) {
            fmp_message_open(
                app, FmpScreenEditor, "Cannot Edit Line", err, NULL, NULL, NULL, NULL);
        }
        break;
    case FmpInputQuickLabel:
        app->screen = ret;
        if(fmp_op_quick_add_from_browse(
               app, app->input_buf, app->input_aux_path, err, sizeof(err))) {
            char l1[25];
            fmp_quick_load(app);
            fmp_fit_text(app->input_buf, l1, 20, 0);
            fmp_message_open(app, ret, "Shortcut Added", l1, NULL, NULL, NULL, NULL);
        } else {
            fmp_message_open(app, ret, "Cannot Add Shortcut", err, NULL, NULL, NULL, NULL);
        }
        break;
    case FmpInputQuickPath: {
        char norm[FMP_PATH_MAX];
        app->screen = FmpScreenQuick;
        if(app->input_buf[0] && fmp_path_normalize(app->input_buf, norm, sizeof(norm)) &&
           fmp_path_is_dir(app, norm)) {
            fmp_strlcpy(app->input_aux_path, norm, sizeof(app->input_aux_path));
            char label[22];
            fmp_fit_text(fmp_basename(norm), label, 20, 0);
            fmp_input_open(
                app, FmpInputQuickLabel, "Shortcut label", label, false, FmpScreenQuick);
        } else {
            fmp_message_open(
                app,
                FmpScreenQuick,
                "Folder Not Found",
                "Enter an existing",
                "folder path.",
                NULL,
                NULL,
                NULL);
        }
        break;
    }
    case FmpInputFavLabel:
    default:
        app->screen = ret;
        break;
    }
}

/* ------------------------------------------------------------------------- */
/* Tick                                                                      */
/* ------------------------------------------------------------------------- */

bool fmp_ui_needs_tick(const FmpApp* app) {
    if(!app) return false;
    if(fmp_job_active(app)) return true;
    if(app->search.active) return true;
    if(app->storage_scan.phase == 1) return true;
    if(app->dup.phase == 1 || app->dup.phase == 2) return true;
    if(app->screen == FmpScreenSend) return true;
    if(fmp_share_active(app)) return true;
    return false;
}

void fmp_ui_tick(FmpApp* app) {
    if(!app || app->input_active) return;
    bool redraw = false;
    if(app->screen == FmpScreenProgress || app->screen == FmpScreenConflict) {
        FmpJob* j = &app->job;
        if((j->state == FmpJobRunning || j->state == FmpJobConflict) &&
           app->screen == FmpScreenProgress) {
            fmp_job_tick(app);
            redraw = true;
        }
        FmpJobState before = (FmpJobState)j->state;
        FmpScreen sb = app->screen;
        fmp_ui_job_sync(app);
        if(app->screen != sb || (FmpJobState)j->state != before) redraw = true;
    } else if(app->screen == FmpScreenSend) {
        fmp_share_tick(app);
        redraw = true;
    } else if(app->screen == FmpScreenSearch && app->search.active) {
        fmp_search_tick(app);
        redraw = true;
        if(!app->search.active) {
            app->search.cursor = 0;
            app->search.top = 0;
            app->screen = FmpScreenResults;
            fmp_feedback(app, false);
        }
    } else if(app->screen == FmpScreenStorage && app->storage_scan.phase == 1) {
        fmp_storage_tick(app);
        redraw = true;
        if(app->storage_scan.phase == 2) fmp_feedback(app, false);
    } else if(app->screen == FmpScreenDupStats && (app->dup.phase == 1 || app->dup.phase == 2)) {
        uint8_t before = app->dup.phase;
        fmp_dup_tick(app);
        redraw = true;
        if(before != 3 && app->dup.phase == 3) {
            app->dup.current_group = 0;
            app->dup.cursor = 0;
            app->dup.top = 0;
            fmp_feedback(app, app->dup.group_count > 0);
        }
    }
    if(redraw) fmp_redraw(app);
}

bool fmp_ui_custom(FmpApp* app, uint32_t event) {
    (void)app;
    (void)event;
    /* FMP_EVT_TICK / FMP_EVT_STOP are handled by the dispatcher in file_manager.c. */
    return false;
}
