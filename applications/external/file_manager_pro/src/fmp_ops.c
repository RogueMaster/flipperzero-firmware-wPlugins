/* File Manager Pro - file operations, conflict-aware jobs, selection, bin. */
#include "fmp.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ------------------------------------------------------------------------- */
/* Hashing and tree helpers                                                  */
/* ------------------------------------------------------------------------- */

uint64_t fmp_hash_update(uint64_t hash, const uint8_t* data, size_t len) {
    /* FNV-1a 64-bit, one byte at a time: deterministic across builds. */
    for(size_t i = 0; i < len; i++) {
        hash ^= (uint64_t)data[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

typedef struct {
    File* dir;
    char path[FMP_PATH_MAX];
} FmpMeasureFrame;

/* Totals the files below `root` with an explicit heap stack (no recursion, so
 * deep trees cannot overflow the 8 KB app stack). Trees deeper than a job can
 * walk are reported through *overflow and not counted. */
static uint64_t fmp_measure_tree(FmpApp* app, const char* root, uint32_t* files, bool* overflow) {
    if(overflow) *overflow = false;
    FmpMeasureFrame* stack = fmp_zalloc((size_t)FMP_JOB_DEPTH * sizeof(FmpMeasureFrame));
    if(!stack) return 0;
    uint64_t total = 0;
    uint8_t depth = 0;
    File* root_dir = storage_file_alloc(app->storage);
    if(storage_dir_open(root_dir, root)) {
        stack[0].dir = root_dir;
        fmp_strlcpy(stack[0].path, root, FMP_PATH_MAX);
        depth = 1;
    } else {
        storage_file_free(root_dir);
    }
    while(depth > 0) {
        FmpMeasureFrame* fr = &stack[depth - 1];
        FileInfo fi;
        char name[FMP_PATH_MAX];
        if(!storage_dir_read(fr->dir, &fi, name, sizeof(name))) {
            storage_dir_close(fr->dir);
            storage_file_free(fr->dir);
            fr->dir = NULL;
            depth--;
            continue;
        }
        if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if(fi.flags & FSF_DIRECTORY) {
            char child[FMP_PATH_MAX];
            if(depth >= FMP_JOB_DEPTH || !fmp_path_join(child, sizeof(child), fr->path, name)) {
                if(overflow) *overflow = true;
                continue;
            }
            File* d = storage_file_alloc(app->storage);
            if(!storage_dir_open(d, child)) {
                storage_file_free(d);
                continue;
            }
            FmpMeasureFrame* nf = &stack[depth++];
            memset(nf, 0, sizeof(*nf));
            nf->dir = d;
            fmp_strlcpy(nf->path, child, FMP_PATH_MAX);
        } else {
            total += fi.size;
            if(files) (*files)++;
        }
    }
    free(stack);
    return total;
}

uint64_t fmp_tree_size(FmpApp* app, const char* path) {
    FileInfo fi;
    if(!app || !path || storage_common_stat(app->storage, path, &fi) != FSE_OK) return 0;
    if(fi.flags & FSF_DIRECTORY) return fmp_measure_tree(app, path, NULL, NULL);
    return fi.size;
}

static void fmp_safe_remove_tree(FmpApp* app, const char* path) {
    /* Only used on paths the job itself generated as temp/backup/entry paths. */
    if(!path || !*path) return;
    FileInfo fi;
    if(storage_common_stat(app->storage, path, &fi) != FSE_OK) return;
    storage_simply_remove_recursive(app->storage, path);
}

static bool fmp_copy_plain_file(FmpApp* app, const char* src, const char* dst) {
    /* Straight byte copy used for editor backups; temp file is renamed on success. */
    File* in = storage_file_alloc(app->storage);
    File* out = storage_file_alloc(app->storage);
    bool ok = false;
    if(storage_file_open(in, src, FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_open(out, dst, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            uint8_t buf[1024];
            ok = true;
            for(;;) {
                size_t got = storage_file_read(in, buf, sizeof(buf));
                if(!got) break;
                if(storage_file_write(out, buf, got) != got) {
                    ok = false;
                    break;
                }
            }
            storage_file_sync(out);
        }
    }
    storage_file_close(in);
    storage_file_close(out);
    storage_file_free(in);
    storage_file_free(out);
    if(!ok && dst && *dst) storage_simply_remove(app->storage, dst);
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Clipboard and selection                                                   */
/* ------------------------------------------------------------------------- */

bool fmp_clip_set(FmpApp* app, const FmpPathList* src, FmpClipMode mode) {
    if(!app || !src || !src->count || mode == FmpClipNone) return false;
    for(uint16_t i = 0; i < src->count; i++) {
        if(!fmp_path_valid(src->items[i])) return false;
        if(mode == FmpClipCut && !fmp_path_writable(src->items[i])) return false;
    }
    fmp_clip_clear(app);
    fmp_list_copy(&app->clip, src, FMP_JOB_ROOTS_MAX);
    app->clip_mode = mode;
    return app->clip.count > 0;
}

void fmp_clip_clear(FmpApp* app) {
    if(!app) return;
    fmp_list_free(&app->clip);
    app->clip_mode = FmpClipNone;
}

bool fmp_clip_is_source(const FmpApp* app, const char* path) {
    if(!app || !path || app->clip_mode == FmpClipNone) return false;
    return fmp_list_contains(&app->clip, path);
}

uint16_t fmp_op_toggle_selection(FmpApp* app, const char* path) {
    if(!app || !path || !fmp_path_valid(path)) return app ? app->selected.count : 0;
    for(uint16_t i = 0; i < app->selected.count; i++) {
        if(strcmp(app->selected.items[i], path) == 0) {
            for(uint16_t k = (uint16_t)(i + 1); k < app->selected.count; k++) {
                memcpy(app->selected.items[k - 1], app->selected.items[k], FMP_PATH_MAX);
            }
            app->selected.count--;
            return app->selected.count;
        }
    }
    if(app->selected.count >= FMP_SELECT_MAX) return app->selected.count;
    fmp_list_push(&app->selected, path);
    return app->selected.count;
}

bool fmp_op_is_selected(const FmpApp* app, const char* path) {
    return app && path && fmp_list_contains(&app->selected, path);
}

/* Enumerates selectable rows; returns path, or NULL at the end. */
static bool fmp_selection_row(const FmpApp* app, uint16_t index, char* path, size_t path_size) {
    if(app->select_source == FmpScreenResults) {
        if(index >= app->search.results.count) return false;
        fmp_strlcpy(path, app->search.results.items[index], path_size);
        return true;
    }
    const FmpBrowseState* b = &app->browse;
    if(!b->opened || index >= b->cache.count) return false;
    return fmp_path_join(path, path_size, b->path, fmp_dir_item_name(&b->cache, index));
}

void fmp_op_select_all(FmpApp* app, uint8_t mode) {
    if(!app) return;
    if(mode == 1) {
        fmp_list_free(&app->selected);
        return;
    }
    if(mode == 0) fmp_list_free(&app->selected);
    uint16_t count = (app->select_source == FmpScreenResults) ?
                         app->search.results.count :
                         (app->browse.opened ? app->browse.cache.count : 0);
    for(uint16_t i = 0; i < count && app->selected.count < FMP_SELECT_MAX; i++) {
        char path[FMP_PATH_MAX];
        if(!fmp_selection_row(app, i, path, sizeof(path))) continue;
        if(!fmp_path_writable(path)) continue; /* never bulk-select protected entries */
        if(mode == 2) {
            fmp_op_toggle_selection(app, path);
        } else if(!fmp_op_is_selected(app, path)) {
            fmp_list_push(&app->selected, path);
        }
    }
}

bool fmp_op_select_ext(FmpApp* app, const char* ext_group, char* err, size_t err_size) {
    if(!app || !ext_group) return false;
    if(!*ext_group) {
        if(err) fmp_strlcpy(err, "No extensions given", err_size);
        return false;
    }
    uint16_t count = (app->select_source == FmpScreenResults) ?
                         app->search.results.count :
                         (app->browse.opened ? app->browse.cache.count : 0);
    uint16_t before = app->selected.count;
    for(uint16_t i = 0; i < count && app->selected.count < FMP_SELECT_MAX; i++) {
        char path[FMP_PATH_MAX];
        if(!fmp_selection_row(app, i, path, sizeof(path))) continue;
        if(!fmp_path_writable(path)) continue;
        if(app->select_source == FmpScreenResults) {
            /* Result rows are files except folder-type searches; type-check by stat. */
            if(fmp_path_is_dir(app, path) && !fmp_ext_in_list("", ext_group)) continue;
            if(!fmp_ext_in_list(fmp_ext(path), ext_group)) continue;
        } else {
            uint16_t idx = i;
            if(app->browse.cache.items[idx].flags & FSF_DIRECTORY) continue;
            if(!fmp_ext_in_list(fmp_ext(path), ext_group)) continue;
        }
        if(!fmp_op_is_selected(app, path)) fmp_list_push(&app->selected, path);
    }
    if(app->selected.count == before) {
        if(err) fmp_strlcpy(err, "No matching files", err_size);
        return false;
    }
    return true;
}

uint64_t fmp_op_selection_size(FmpApp* app, uint16_t* files, uint16_t* dirs) {
    uint64_t bytes = 0;
    uint16_t fc = 0, dc = 0;
    if(!app) return 0;
    for(uint16_t i = 0; i < app->selected.count; i++) {
        FileInfo fi;
        if(storage_common_stat(app->storage, app->selected.items[i], &fi) != FSE_OK) continue;
        if(fi.flags & FSF_DIRECTORY) {
            dc++;
            bytes += fmp_measure_tree(app, app->selected.items[i], NULL, NULL);
        } else {
            fc++;
            bytes += fi.size;
        }
    }
    if(files) *files = fc;
    if(dirs) *dirs = dc;
    return bytes;
}

void fmp_op_selection_clear(FmpApp* app) {
    if(!app) return;
    fmp_list_free(&app->selected);
    app->select_active = 0;
    app->select_source = 0;
}

bool fmp_op_add_selected_to_favorites(FmpApp* app, uint8_t* added) {
    uint8_t n = 0;
    if(added) *added = 0;
    if(!app) return false;
    for(uint16_t i = 0; i < app->selected.count; i++) {
        uint8_t before = app->fav_count;
        if(fmp_favorites_add(app, app->selected.items[i], fmp_basename(app->selected.items[i])) &&
           app->fav_count > before)
            n++;
        if(app->fav_count >= FMP_FAV_MAX) break;
    }
    if(added) *added = n;
    return n > 0;
}

/* ------------------------------------------------------------------------- */
/* Simple operations: create, rename, quick shortcut                         */
/* ------------------------------------------------------------------------- */

bool fmp_op_create(
    FmpApp* app,
    bool folder,
    const char* name,
    const char* dir,
    char* err,
    size_t err_size) {
    if(!app || !name || !dir) return false;
    if(!fmp_name_valid(name)) {
        if(err) fmp_strlcpy(err, "Name has bad chars", err_size);
        return false;
    }
    if(!fmp_path_valid(dir) || !fmp_path_is_dir(app, dir) || !fmp_dir_accepts_new_entries(dir)) {
        if(err) fmp_strlcpy(err, "Folder not writable", err_size);
        return false;
    }
    char target[FMP_PATH_MAX];
    if(!fmp_path_join(target, sizeof(target), dir, name) || !fmp_path_valid(target) ||
       !fmp_path_writable(target)) {
        if(err) fmp_strlcpy(err, "Folder not writable", err_size);
        return false;
    }
    if(fmp_path_exists(app, target)) {
        if(err) fmp_strlcpy(err, "Name already in use", err_size);
        return false;
    }
    bool ok = false;
    if(folder) {
        ok = (storage_common_mkdir(app->storage, target) == FSE_OK);
    } else {
        File* f = storage_file_alloc(app->storage);
        if(storage_file_open(f, target, FSAM_WRITE, FSOM_CREATE_NEW)) {
            storage_file_sync(f);
            ok = true;
        }
        storage_file_close(f);
        storage_file_free(f);
    }
    if(!ok) {
        if(err) fmp_strlcpy(err, "Cannot create item", err_size);
        return false;
    }
    fmp_history_add(app, 6 /* NEW */, 1, true);
    return true;
}

/* True when `dir` holds an entry whose name is exactly `name` (case matters).
 * Used to tell a case-only rename on a case-insensitive volume (where the
 * "existing" target is the source itself) from two distinct entries on a
 * case-sensitive volume. */
static bool fmp_dir_has_exact(FmpApp* app, const char* dir, const char* name) {
    File* d = storage_file_alloc(app->storage);
    bool found = false;
    if(storage_dir_open(d, dir)) {
        FileInfo fi;
        /* Full FAT long-name room (255 + NUL): a longer entry on the card must be
         * read whole, never cut to a 200-character prefix that could match a name. */
        char nbuf[FMP_PATH_MAX];
        while(storage_dir_read(d, &fi, nbuf, sizeof(nbuf))) {
            if(strcmp(nbuf, name) == 0) {
                found = true;
                break;
            }
        }
    }
    storage_dir_close(d);
    storage_file_free(d);
    return found;
}

bool fmp_op_rename(
    FmpApp* app,
    const char* src,
    const char* new_name,
    bool overwrite,
    char* err,
    size_t err_size) {
    if(!app || !src || !new_name) return false;
    if(!fmp_path_valid(src) || !fmp_path_writable(src) || !fmp_path_exists(app, src)) {
        if(err) fmp_strlcpy(err, "Cannot rename source", err_size);
        return false;
    }
    if(!fmp_name_valid(new_name)) {
        if(err) fmp_strlcpy(err, "Name has bad chars", err_size);
        return false;
    }
    char parent[FMP_PATH_MAX], target[FMP_PATH_MAX];
    fmp_dirname(src, parent, sizeof(parent));
    if(!fmp_path_join(target, sizeof(target), parent, new_name) || !fmp_path_valid(target) ||
       !fmp_path_writable(target)) {
        if(err) fmp_strlcpy(err, "Invalid new name", err_size);
        return false;
    }
    if(strcmp(src, target) == 0) {
        if(err) fmp_strlcpy(err, "Name is unchanged", err_size);
        return false;
    }
    if(fmp_path_is_descendant(src, target) || fmp_path_is_descendant(target, src)) {
        if(err) fmp_strlcpy(err, "Target is the source", err_size);
        return false;
    }
    /* Case-only rename (file.txt -> File.txt): on a case-insensitive volume
     * the "existing" target is the source entry itself. Renaming it aside
     * would move the very file we are renaming, so change the name in place
     * (with a temporary name as fallback) and never ask to overwrite. */
    if(strcasecmp(src, target) == 0 && !fmp_dir_has_exact(app, parent, new_name)) {
        char tmp[FMP_PATH_MAX];
        FS_Error re = storage_common_rename_safe(app->storage, src, target);
        if(re != FSE_OK &&
           fmp_unique_dir_entry(app, parent, ".fmp-rename-tmp", tmp, sizeof(tmp))) {
            if(storage_common_rename_safe(app->storage, src, tmp) == FSE_OK) {
                re = storage_common_rename_safe(app->storage, tmp, target);
                if(re != FSE_OK) storage_common_rename_safe(app->storage, tmp, src);
            }
        }
        if(re != FSE_OK) {
            if(err) fmp_strlcpy(err, "Rename failed", err_size);
            return false;
        }
        goto renamed;
    }
    char backup[FMP_PATH_MAX];
    backup[0] = 0;
    bool had_target = fmp_path_exists(app, target);
    if(had_target) {
        if(!overwrite) {
            if(err) fmp_strlcpy(err, "That name is taken", err_size);
            return false;
        }
        /* Same rule as the job engine: a file never replaces a folder and a
         * folder never replaces a file. Both single-item paths used to delete
         * a whole folder tree here after a prompt that never mentioned it. */
        if(fmp_path_is_dir(app, target) != fmp_path_is_dir(app, src)) {
            if(err) fmp_strlcpy(err, "File vs folder clash", err_size);
            return false;
        }
        if(!fmp_unique_dir_entry(app, parent, ".fmp-rename-old", backup, sizeof(backup))) {
            if(err) fmp_strlcpy(err, "No free backup name", err_size);
            return false;
        }
        if(storage_common_rename_safe(app->storage, target, backup) != FSE_OK) {
            if(err) fmp_strlcpy(err, "Cannot move old item", err_size);
            return false;
        }
    }
    FS_Error re = storage_common_rename_safe(app->storage, src, target);
    if(re != FSE_OK) {
        if(backup[0]) storage_common_rename_safe(app->storage, backup, target);
        if(err) fmp_strlcpy(err, "Rename failed", err_size);
        return false;
    }
    if(backup[0]) fmp_safe_remove_tree(app, backup);
renamed:
    fmp_favorites_update_path(app, src, target);
    for(uint16_t i = 0; i < app->clip.count; i++) {
        if(fmp_path_is_descendant(src, app->clip.items[i])) {
            fmp_clip_clear(app);
            break;
        }
    }
    fmp_recent_add(app, target);
    fmp_history_add(app, 5 /* RENAME */, 1, true);
    return true;
}

bool fmp_op_quick_add_from_browse(
    FmpApp* app,
    const char* label,
    const char* path,
    char* err,
    size_t err_size) {
    if(!app || !path) return false;
    if(!fmp_path_on_ext(path) || !fmp_path_is_dir(app, path)) {
        if(err) fmp_strlcpy(err, "Folder not found", err_size);
        return false;
    }
    const char* use_label = (label && *label) ? label : fmp_basename(path);
    if(!fmp_quick_add(app, use_label, path, "", "")) {
        if(err) fmp_strlcpy(err, "Shortcut list full", err_size);
        return false;
    }
    return true;
}

/* ------------------------------------------------------------------------- */
/* Recycle bin primitives                                                    */
/* ------------------------------------------------------------------------- */

static bool fmp_bin_entry_valid(const char* entry) {
    return entry && *entry && !strchr(entry, '/') && strcmp(entry, ".") != 0 &&
           strcmp(entry, "..") != 0;
}

static bool fmp_write_trash_meta(
    FmpApp* app,
    const char* entry_dir,
    const char* original,
    uint64_t size,
    bool is_dir) {
    char meta[FMP_PATH_MAX];
    if(!fmp_path_join(meta, sizeof(meta), entry_dir, "meta")) return false;
    char buf[FMP_PATH_MAX + 64];
    uint32_t now = fmp_now();
    int n = snprintf(
        buf,
        sizeof(buf),
        "%s\n%lu\n%llu\n%u\n",
        original,
        (unsigned long)now,
        (unsigned long long)size,
        is_dir ? 1U : 0U);
    if(n <= 0) return false;
    File* f = storage_file_alloc(app->storage);
    bool ok = false;
    if(storage_file_open(f, meta, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        ok = (storage_file_write(f, buf, (size_t)n) == (size_t)n);
        storage_file_sync(f);
    }
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

static bool fmp_trash_reserve_entry(FmpApp* app, char* entry_dir, size_t entry_size) {
    storage_simply_mkdir(app->storage, FMP_BASE_DIR);
    storage_simply_mkdir(app->storage, FMP_RECYCLE_DIR);
    uint32_t base = fmp_now();
    for(uint16_t n = 0; n < 1000; n++) {
        char name[40];
        snprintf(name, sizeof(name), "%08lX-%04X", (unsigned long)base, (unsigned)(n & 0xFFFF));
        char dir[FMP_PATH_MAX];
        if(!fmp_path_join(dir, sizeof(dir), FMP_RECYCLE_DIR, name)) continue;
        if(fmp_path_exists(app, dir)) continue;
        if(storage_common_mkdir(app->storage, dir) == FSE_OK) {
            fmp_strlcpy(entry_dir, dir, entry_size);
            return true;
        }
    }
    return false;
}

/* Moves one file/folder into a fresh recycle entry using rename (same volume).
 * If the metadata cannot be written the rename is undone, so nothing is lost. */
static bool fmp_recycle_direct(FmpApp* app, const char* src, char* err, size_t err_size) {
    if(!fmp_path_valid(src) || !fmp_path_writable(src) || !fmp_path_exists(app, src)) {
        if(err) fmp_strlcpy(err, "Cannot recycle item", err_size);
        return false;
    }
    FileInfo fi;
    storage_common_stat(app->storage, src, &fi);
    uint64_t size = (fi.flags & FSF_DIRECTORY) ? fmp_measure_tree(app, src, NULL, NULL) : fi.size;
    char entry[FMP_PATH_MAX];
    if(!fmp_trash_reserve_entry(app, entry, sizeof(entry))) {
        if(err) fmp_strlcpy(err, "Cannot add to bin", err_size);
        return false;
    }
    char payload[FMP_PATH_MAX];
    fmp_path_join(payload, sizeof(payload), entry, "payload");
    if(storage_common_rename_safe(app->storage, src, payload) != FSE_OK) {
        storage_simply_remove(app->storage, entry);
        if(err) fmp_strlcpy(err, "Cannot move to bin", err_size);
        return false;
    }
    if(!fmp_write_trash_meta(app, entry, src, size, (fi.flags & FSF_DIRECTORY) != 0)) {
        storage_common_rename_safe(app->storage, payload, src);
        storage_simply_remove(app->storage, entry);
        if(err) fmp_strlcpy(err, "Cannot save bin info", err_size);
        return false;
    }
    return true;
}

static bool
    fmp_restore_low(FmpApp* app, const FmpBinItem* item, uint8_t mode, char* err, size_t err_size) {
    if(!fmp_bin_entry_valid(item->entry) || !fmp_path_valid(item->original)) {
        if(err) fmp_strlcpy(err, "Bin data is corrupt", err_size);
        return false;
    }
    if(!fmp_path_writable(item->original)) {
        if(err) fmp_strlcpy(err, "Original protected", err_size);
        return false;
    }
    char entry_dir[FMP_PATH_MAX], payload[FMP_PATH_MAX], meta[FMP_PATH_MAX];
    if(!fmp_path_join(entry_dir, sizeof(entry_dir), FMP_RECYCLE_DIR, item->entry) ||
       !fmp_path_join(payload, sizeof(payload), entry_dir, "payload") ||
       !fmp_path_join(meta, sizeof(meta), entry_dir, "meta")) {
        if(err) fmp_strlcpy(err, "Bin path too long", err_size);
        return false;
    }
    if(!fmp_path_exists(app, payload)) {
        if(err) fmp_strlcpy(err, "Recycled data gone", err_size);
        return false;
    }
    char parent[FMP_PATH_MAX];
    fmp_dirname(item->original, parent, sizeof(parent));
    if(!fmp_path_is_dir(app, parent)) {
        if(err) fmp_strlcpy(err, "Original folder gone", err_size);
        return false;
    }
    char target[FMP_PATH_MAX];
    fmp_strlcpy(target, item->original, sizeof(target));
    if(fmp_path_exists(app, target)) {
        if(mode == 0) {
            if(err) fmp_strlcpy(err, "Original path in use", err_size);
            return false;
        }
        if(mode == 1) {
            if(!fmp_unique_dir_entry(app, parent, fmp_basename(target), target, sizeof(target))) {
                if(err) fmp_strlcpy(err, "No free name found", err_size);
                return false;
            }
        }
    }
    char backup[FMP_PATH_MAX];
    backup[0] = 0;
    bool replace = (mode == 2) && fmp_path_exists(app, target);
    if(replace) {
        /* Replacing means the resident item is deleted afterwards: never let a
         * file replace a folder (or the reverse), as the job engine also refuses. */
        if(fmp_path_is_dir(app, target) != fmp_path_is_dir(app, payload)) {
            if(err) fmp_strlcpy(err, "File vs folder clash", err_size);
            return false;
        }
        if(!fmp_unique_dir_entry(app, parent, ".fmp-restore-old", backup, sizeof(backup))) {
            if(err) fmp_strlcpy(err, "No free backup name", err_size);
            return false;
        }
        if(storage_common_rename_safe(app->storage, target, backup) != FSE_OK) {
            if(err) fmp_strlcpy(err, "Cannot move old item", err_size);
            return false;
        }
    }
    if(storage_common_rename_safe(app->storage, payload, target) != FSE_OK) {
        if(backup[0]) storage_common_rename_safe(app->storage, backup, target);
        if(err) fmp_strlcpy(err, "Restore failed", err_size);
        return false;
    }
    if(backup[0]) fmp_safe_remove_tree(app, backup);
    storage_simply_remove(app->storage, meta);
    storage_simply_remove(app->storage, entry_dir);
    return true;
}

bool fmp_op_restore_bin_item(FmpApp* app, uint16_t index, uint8_t mode, char* err, size_t err_size) {
    if(!app) return false;
    fmp_recycle_load(app); /* always work from what is on the card right now */
    if(!app->recycle.items || index >= app->recycle.count) return false;
    FmpBinItem item = app->recycle.items[index];
    bool ok = fmp_restore_low(app, &item, mode, err, err_size);
    if(ok) {
        fmp_history_add(app, 4 /* RESTORE */, 1, true);
        fmp_feedback(app, false);
    }
    fmp_recycle_load(app);
    return ok;
}

uint16_t fmp_op_restore_all(FmpApp* app, uint16_t* conflicts_kept, uint16_t* failed) {
    uint16_t restored = 0, kept = 0, bad = 0;
    if(!app) return 0;
    fmp_recycle_load(app);
    if(!app->recycle.items) return 0;
    uint16_t n = app->recycle.count;
    for(uint16_t i = 0; i < n; i++) {
        FmpBinItem item = app->recycle.items[i];
        uint8_t mode = 0;
        if(item.original[0] && fmp_path_exists(app, item.original)) {
            mode = 1;
            kept++;
        }
        if(fmp_restore_low(app, &item, mode, NULL, 0)) {
            restored++;
        } else {
            /* Counted regardless of mode: an entry whose original folder is
             * gone or whose payload is missing used to vanish from the report. */
            if(mode == 1) kept--;
            bad++;
        }
    }
    if(restored) {
        fmp_history_add(app, 4 /* RESTORE */, restored, true);
        fmp_feedback(app, false);
    }
    if(conflicts_kept) *conflicts_kept = kept;
    if(failed) *failed = bad;
    fmp_recycle_load(app);
    return restored;
}

bool fmp_op_delete_bin_item(FmpApp* app, uint16_t index, char* err, size_t err_size) {
    if(!app || !app->recycle.items || index >= app->recycle.count) return false;
    const char* entry = app->recycle.items[index].entry;
    if(!fmp_bin_entry_valid(entry)) {
        if(err) fmp_strlcpy(err, "Invalid bin entry", err_size);
        return false;
    }
    char dir[FMP_PATH_MAX];
    if(!fmp_path_join(dir, sizeof(dir), FMP_RECYCLE_DIR, entry)) {
        if(err) fmp_strlcpy(err, "Bin path too long", err_size);
        return false;
    }
    storage_simply_remove_recursive(app->storage, dir);
    if(fmp_path_exists(app, dir)) {
        if(err) fmp_strlcpy(err, "Bin data not removed", err_size);
        return false;
    }
    fmp_history_add(app, 3 /* DELETE */, 1, true);
    fmp_feedback(app, false);
    fmp_recycle_load(app);
    return true;
}

uint16_t fmp_op_empty_bin(FmpApp* app, uint16_t* failed) {
    uint16_t removed = 0, fail = 0;
    if(!app) return 0;
    /* Sweep the whole recycle folder, not just listed entries: a reserved entry
     * whose metadata never got written (power loss, full card) is invisible to
     * the loader but must still be reclaimable here. */
    FmpPathList entries;
    fmp_list_init(&entries, 512);
    File* dir = storage_file_alloc(app->storage);
    if(storage_dir_open(dir, FMP_RECYCLE_DIR)) {
        FileInfo fi;
        char name[FMP_PATH_MAX];
        while(storage_dir_read(dir, &fi, name, sizeof(name))) {
            if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
            if(!(fi.flags & FSF_DIRECTORY)) continue;
            fmp_list_push(&entries, name);
        }
        storage_dir_close(dir);
    }
    storage_file_free(dir);
    for(uint16_t i = 0; i < entries.count; i++) {
        const char* entry = entries.items[i];
        if(!fmp_bin_entry_valid(entry)) {
            fail++;
            continue;
        }
        char path[FMP_PATH_MAX];
        if(!fmp_path_join(path, sizeof(path), FMP_RECYCLE_DIR, entry)) {
            fail++;
            continue;
        }
        storage_simply_remove_recursive(app->storage, path);
        if(fmp_path_exists(app, path))
            fail++;
        else
            removed++;
    }
    fmp_list_free(&entries);
    if(removed) {
        fmp_history_add(app, 8 /* EMPTY */, removed, true);
        fmp_feedback(app, true);
    }
    if(failed) *failed = fail;
    fmp_recycle_load(app);
    return removed;
}

/* ------------------------------------------------------------------------- */
/* Text editor operations                                                    */
/* ------------------------------------------------------------------------- */

static void fmp_ed_emit(
    char* out,
    uint16_t* pos,
    uint16_t* count,
    const char* src,
    uint16_t len,
    uint16_t cap) {
    if(*count > 0) {
        if(*pos < cap) out[(*pos)++] = '\n';
    }
    if((uint32_t)*pos + len > cap) len = (uint16_t)(cap - *pos);
    if(len) memcpy(out + *pos, src, len);
    *pos = (uint16_t)(*pos + len);
    (*count)++;
}

static bool fmp_ed_commit(FmpApp* app, char* nb, uint16_t nlen, uint16_t new_cursor) {
    FmpEditorState* e = &app->editor;
    free(e->buf);
    e->buf = nb;
    e->buf_cap = FMP_EDIT_MAX + 1;
    e->buf_len = nlen;
    e->buf[nlen] = 0;
    fmp_editor_rebuild_lines(app);
    if(new_cursor >= e->line_count) new_cursor = (uint16_t)(e->line_count - 1);
    e->cursor = new_cursor;
    e->dirty = 1;
    return true;
}

bool fmp_op_editor_add_line(FmpApp* app, bool after) {
    FmpEditorState* e = &app->editor;
    if(!e->buf || e->line_count >= FMP_EDIT_LINES) return false;
    uint32_t total = e->buf_len + 1; /* one more separator */
    if(total > FMP_EDIT_MAX) return false;
    char* nb = fmp_zalloc(FMP_EDIT_MAX + 1);
    if(!nb) return false;
    uint16_t ins = (uint16_t)(e->cursor + (after ? 1 : 0));
    if(ins > e->line_count) ins = e->line_count;
    uint16_t pos = 0, count = 0;
    for(uint16_t i = 0; i < e->line_count; i++) {
        if(i == ins) fmp_ed_emit(nb, &pos, &count, "", 0, FMP_EDIT_MAX);
        fmp_ed_emit(nb, &pos, &count, e->buf + e->line_off[i], e->line_len[i], FMP_EDIT_MAX);
    }
    if(ins == e->line_count) fmp_ed_emit(nb, &pos, &count, "", 0, FMP_EDIT_MAX);
    return fmp_ed_commit(app, nb, pos, ins);
}

bool fmp_op_editor_delete_line(FmpApp* app) {
    FmpEditorState* e = &app->editor;
    if(!e->buf) return false;
    if(e->line_count <= 1) {
        e->buf[0] = 0;
        e->buf_len = 0;
        e->line_off[0] = 0;
        e->line_len[0] = 0;
        e->dirty = 1;
        return true;
    }
    char* nb = fmp_zalloc(FMP_EDIT_MAX + 1);
    if(!nb) return false;
    uint16_t pos = 0, count = 0;
    for(uint16_t i = 0; i < e->line_count; i++) {
        if(i == e->cursor) continue;
        fmp_ed_emit(nb, &pos, &count, e->buf + e->line_off[i], e->line_len[i], FMP_EDIT_MAX);
    }
    uint16_t cur = (e->cursor >= count) ? (uint16_t)(count - 1) : e->cursor;
    return fmp_ed_commit(app, nb, pos, cur);
}

bool fmp_op_editor_set_line(
    FmpApp* app,
    uint16_t line,
    const char* text,
    char* err,
    size_t err_size) {
    FmpEditorState* e = &app->editor;
    if(!e->buf || line >= e->line_count) return false;
    if(!text) text = "";
    size_t tlen = strlen(text);
    if(tlen > FMP_EDIT_MAX) {
        if(err) fmp_strlcpy(err, "Line is too long", err_size);
        return false;
    }
    uint32_t total = (uint32_t)e->buf_len - e->line_len[line] + (uint32_t)tlen;
    if(total > FMP_EDIT_MAX) {
        if(err) fmp_strlcpy(err, "Editor limit is 8 KB", err_size);
        return false;
    }
    char* nb = fmp_zalloc(FMP_EDIT_MAX + 1);
    if(!nb) {
        if(err) fmp_strlcpy(err, "Out of memory", err_size);
        return false;
    }
    uint16_t pos = 0, count = 0;
    for(uint16_t i = 0; i < e->line_count; i++) {
        if(i == line)
            fmp_ed_emit(nb, &pos, &count, text, (uint16_t)tlen, FMP_EDIT_MAX);
        else
            fmp_ed_emit(nb, &pos, &count, e->buf + e->line_off[i], e->line_len[i], FMP_EDIT_MAX);
    }
    return fmp_ed_commit(app, nb, pos, line);
}

bool fmp_op_save_editor(FmpApp* app, char* err, size_t err_size) {
    FmpEditorState* e = &app->editor;
    if(!e->buf) {
        if(err) fmp_strlcpy(err, "No file open", err_size);
        return false;
    }
    if(!fmp_path_valid(e->path) || !fmp_path_writable(e->path)) {
        if(err) fmp_strlcpy(err, "File is protected", err_size);
        return false;
    }
    /* Build final text (lines separated by '\n', no extra trailing newline added). */
    uint32_t total = 0;
    for(uint16_t i = 0; i < e->line_count; i++) {
        total += e->line_len[i] + (i ? 1 : 0);
    }
    if(total > FMP_EDIT_MAX) {
        if(err) fmp_strlcpy(err, "File is over 8 KB.", err_size);
        return false;
    }
    char* out = fmp_zalloc(total + 1);
    if(!out) {
        if(err) fmp_strlcpy(err, "Out of memory", err_size);
        return false;
    }
    uint32_t pos = 0;
    for(uint16_t i = 0; i < e->line_count; i++) {
        if(i) out[pos++] = '\n';
        memcpy(out + pos, e->buf + e->line_off[i], e->line_len[i]);
        pos += e->line_len[i];
    }
    out[pos] = 0;
    char parent[FMP_PATH_MAX], tmp[FMP_PATH_MAX], rollback[FMP_PATH_MAX], backup[FMP_PATH_MAX];
    fmp_dirname(e->path, parent, sizeof(parent));
    tmp[0] = rollback[0] = backup[0] = 0;
    bool ok = false;
    if(!fmp_unique_dir_entry(app, parent, ".fmp-edit-new", tmp, sizeof(tmp)) ||
       !fmp_unique_dir_entry(app, parent, ".fmp-edit-old", rollback, sizeof(rollback))) {
        if(err) fmp_strlcpy(err, "Cannot reserve .tmp", err_size);
        free(out);
        return false;
    }
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, tmp, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        ok = (storage_file_write(f, out, pos) == pos);
        storage_file_sync(f);
    }
    storage_file_close(f);
    storage_file_free(f);
    free(out);
    if(!ok) {
        fmp_safe_remove_tree(app, tmp);
        if(err) fmp_strlcpy(err, "Write failed (full?)", err_size);
        return false;
    }
    bool had_old = fmp_path_exists(app, e->path);
    if(had_old && storage_common_rename_safe(app->storage, e->path, rollback) != FSE_OK) {
        fmp_safe_remove_tree(app, tmp);
        if(err) fmp_strlcpy(err, "Cannot replace file", err_size);
        return false;
    }
    if(storage_common_rename_safe(app->storage, tmp, e->path) != FSE_OK) {
        if(had_old) storage_common_rename_safe(app->storage, rollback, e->path);
        fmp_safe_remove_tree(app, tmp);
        if(err) fmp_strlcpy(err, "Cannot finalize file", err_size);
        return false;
    }
    if(had_old && e->backup) {
        /* Best-effort "<file>.bak" copy; save already succeeded atomically. The
         * per-save choice starts from the global setting and can be toggled in
         * the editor menu, so it is e->backup (not the setting) that decides. */
        char wanted[FMP_PATH_MAX];
        if(fmp_path_join(wanted, sizeof(wanted), parent, fmp_basename(e->path)) &&
           strlen(wanted) + 4 < sizeof(wanted)) {
            strcat(wanted, ".bak");
            if(fmp_unique_path(app, wanted, backup, sizeof(backup))) {
                if(!fmp_copy_plain_file(app, rollback, backup)) fmp_safe_remove_tree(app, backup);
            }
        }
    }
    if(had_old) fmp_safe_remove_tree(app, rollback);
    e->dirty = 0;
    fmp_history_add(app, 7 /* EDIT */, 1, true);
    return true;
}

/* ------------------------------------------------------------------------- */
/* Duplicate finder actions                                                  */
/* ------------------------------------------------------------------------- */

bool fmp_op_dup_trash(FmpApp* app, bool permanent, char* err, size_t err_size) {
    if(!app) return false;
    FmpDupState* d = &app->dup;
    if(d->phase != 3 || d->current_group >= d->group_count) {
        if(err) fmp_strlcpy(err, "No group selected", err_size);
        return false;
    }
    FmpDupGroup* g = &d->groups[d->current_group];
    if(g->verified == 2) {
        /* A previous check failed (for example after a transient change): look again
         * before refusing, so fixing the file on disk is enough to continue. */
        if(!fmp_dup_reverify_group(app, d->current_group)) {
            if(err) fmp_strlcpy(err, "Changed - scan again", err_size);
            return false;
        }
    }
    if(!fmp_dup_group_valid_paths(g)) {
        if(err) fmp_strlcpy(err, "Cannot verify group", err_size);
        return false;
    }
    if(fmp_op_dup_selected_count(g) == 0) {
        if(err) fmp_strlcpy(err, "No copies selected", err_size);
        return false;
    }
    if(g->selected_mask == (uint16_t)((1U << g->count) - 1U)) {
        if(err) fmp_strlcpy(err, "Keep one unselected", err_size);
        return false;
    }
    for(uint8_t i = 0; i < g->count; i++) {
        if(g->selected_mask & (1U << i)) {
            if(!fmp_path_writable(d->files[g->members[i]].path)) {
                if(err) fmp_strlcpy(err, "Copy is protected", err_size);
                return false;
            }
        }
    }
    if(!fmp_dup_reverify_group(app, d->current_group)) {
        if(err) fmp_strlcpy(err, "Changed - scan again", err_size);
        return false;
    }
    uint8_t removed = 0;
    char first_err[64];
    first_err[0] = 0;
    for(uint8_t i = 0; i < g->count; i++) {
        if(!(g->selected_mask & (1U << i))) continue;
        const char* path = d->files[g->members[i]].path;
        bool ok;
        if(permanent) {
            ok =
                (storage_common_remove(app->storage, path) == FSE_OK &&
                 !fmp_path_exists(app, path));
            if(!ok && !first_err[0])
                fmp_strlcpy(first_err, "Cannot delete a copy", sizeof(first_err));
        } else {
            ok = fmp_recycle_direct(app, path, NULL, 0);
            if(!ok && !first_err[0])
                fmp_strlcpy(first_err, "Cannot recycle copy", sizeof(first_err));
        }
        if(ok)
            removed++;
        else
            break;
    }
    if(removed) {
        g->selected_mask = 0;
        fmp_history_add(app, permanent ? 3 : 2, removed, removed > 0);
        fmp_recycle_load(app);
        fmp_feedback(app, removed > 1);
    }
    if(first_err[0]) {
        if(err) fmp_strlcpy(err, first_err, err_size);
        return false;
    }
    return removed > 0;
}

/* ------------------------------------------------------------------------- */
/* Background job engine: copy / move / trash / permanent delete             */
/* ------------------------------------------------------------------------- */

static uint8_t fmp_job_history_type(uint8_t kind) {
    switch(kind) {
    case FmpJobCopy:
        return 0;
    case FmpJobMove:
        return 1;
    case FmpJobTrash:
        return 2;
    case FmpJobDelete:
        return 3;
    default:
        return 9;
    }
}

static void fmp_job_close_files(FmpJob* j) {
    if(j->src_file) {
        storage_file_close(j->src_file);
        storage_file_free(j->src_file);
        j->src_file = NULL;
    }
    if(j->dst_file) {
        storage_file_close(j->dst_file);
        storage_file_free(j->dst_file);
        j->dst_file = NULL;
    }
}

/* Folder walkers get a frame only when they descend: a job that copies one
 * file never allocates the 24-entry table (about 18 KB) it might need for a
 * deep folder tree. Returns NULL when out of memory or at the depth limit. */
static FmpJobFrame* fmp_job_push_frame(FmpJob* j) {
    if(j->depth >= FMP_JOB_DEPTH) return NULL;
    if(j->depth >= j->frames_cap) {
        uint8_t ncap = j->frames_cap ? (uint8_t)(j->frames_cap * 2) : 4;
        if(ncap > FMP_JOB_DEPTH) ncap = FMP_JOB_DEPTH;
        FmpJobFrame* p = fmp_zalloc((size_t)ncap * sizeof(FmpJobFrame));
        if(!p) return NULL;
        if(j->frames && j->depth) memcpy(p, j->frames, (size_t)j->depth * sizeof(FmpJobFrame));
        free(j->frames);
        j->frames = p;
        j->frames_cap = ncap;
    }
    FmpJobFrame* fr = &j->frames[j->depth++];
    memset(fr, 0, sizeof(*fr));
    return fr;
}

static void fmp_job_close_frames(FmpJob* j) {
    if(!j->frames) {
        j->depth = 0;
        return;
    }
    for(uint8_t i = 0; i < j->depth; i++) {
        if(j->frames[i].dir) {
            storage_dir_close(j->frames[i].dir);
            storage_file_free(j->frames[i].dir);
            j->frames[i].dir = NULL;
        }
    }
    j->depth = 0;
}

static void fmp_job_record_history(FmpApp* app) {
    FmpJob* j = &app->job;
    if(j->history_recorded) return;
    j->history_recorded = 1;
    bool ok = (j->state == FmpJobDone);
    uint16_t count = (uint16_t)(j->done_files > 0xFFFFU ? 0xFFFFU : j->done_files);
    if(j->state == FmpJobCancelled || j->state == FmpJobError || j->state == FmpJobDone) {
        fmp_history_add(app, fmp_job_history_type(j->kind), count, ok);
    }
}

/* Removes recycle entries this Trash job reserved but never committed. During
 * the copy pass the current root (root_idx) is uncommitted too; during the
 * delete pass its metadata is already written, so it counts as committed. */
static void fmp_job_drop_uncommitted_entries(FmpApp* app) {
    FmpJob* j = &app->job;
    if(j->kind != FmpJobTrash || !j->root_dst) return;
    uint8_t first = (uint8_t)(j->root_idx + (j->phase == 2 ? 1 : 0));
    for(uint8_t i = first; i < j->root_count; i++) {
        char entry[FMP_PATH_MAX];
        fmp_dirname(j->root_dst[i], entry, sizeof(entry));
        if(entry[0] && fmp_path_is_descendant(FMP_RECYCLE_DIR, entry) &&
           fmp_path_exists(app, entry))
            fmp_safe_remove_tree(app, entry);
    }
}

/* Undoes the in-flight work of a running job: restores an uncommitted replace
 * backup (to the path recorded for this item, never a previous one), deletes
 * the partial temp file and drops uncommitted recycle entries. */
static void fmp_job_rollback(FmpApp* app) {
    FmpJob* j = &app->job;
    fmp_job_close_files(j);
    if(j->cur_has_backup) {
        if(j->cur_dst[0]) {
            if(fmp_path_exists(app, j->cur_dst)) fmp_safe_remove_tree(app, j->cur_dst);
            if(j->cur_backup[0])
                storage_common_rename_safe(app->storage, j->cur_backup, j->cur_dst);
        }
        j->cur_has_backup = 0;
        j->cur_backup[0] = 0;
    }
    if(j->cur_tmp[0]) fmp_safe_remove_tree(app, j->cur_tmp);
    j->cur_tmp[0] = 0;
    fmp_job_drop_uncommitted_entries(app);
    fmp_job_close_frames(j);
    j->cur_active = 0;
}

static void fmp_job_fail(FmpApp* app, const char* message, bool cancelled) {
    FmpJob* j = &app->job;
    fmp_job_rollback(app);
    j->pending = 0;
    j->state = cancelled ? FmpJobCancelled : FmpJobError;
    fmp_strlcpy(
        j->message,
        message ? message : (cancelled ? "Cancelled" : "Operation failed"),
        sizeof(j->message));
    fmp_job_record_history(app);
    if(j->state == FmpJobCancelled)
        fmp_feedback(app, false);
    else
        fmp_feedback(app, true);
}

static void fmp_job_finish_ok(FmpApp* app) {
    FmpJob* j = &app->job;
    fmp_job_close_files(j);
    fmp_job_close_frames(j);
    j->pending = 0;
    j->cur_active = 0;
    j->done_bytes = j->total_bytes;
    j->state = FmpJobDone;
    fmp_strlcpy(j->message, "Completed", sizeof(j->message));
    fmp_job_record_history(app);
    fmp_feedback(app, true);
}

static bool fmp_job_is_skipped(const FmpJob* j, const char* src) {
    return fmp_list_contains(&j->skipped_src, src);
}

static void fmp_job_mark_skipped(FmpJob* j, const char* src) {
    if(!fmp_list_contains(&j->skipped_src, src)) fmp_list_push(&j->skipped_src, src);
}

static bool fmp_job_skipped_under(const FmpJob* j, const char* dir) {
    for(uint16_t i = 0; i < j->skipped_src.count; i++) {
        if(fmp_path_is_descendant(dir, j->skipped_src.items[i])) return true;
    }
    return false;
}

static void fmp_job_set_message(FmpJob* j, const char* verb, const char* name) {
    char short_name[28];
    fmp_fit_text(fmp_basename(name), short_name, 22, 0);
    snprintf(j->message, sizeof(j->message), "%s %s", verb, short_name);
}

static void fmp_job_resolve_pending(FmpApp* app, uint8_t choice);

static void
    fmp_job_set_conflict(FmpApp* app, const char* src, const char* dst, bool is_dir, bool is_root) {
    FmpJob* j = &app->job;
    bool dst_dir = fmp_path_is_dir(app, dst);
    j->pending = is_dir ? 2 : 1;
    j->pending_is_root = is_root ? 1 : 0;
    j->pending_can_keep = 1;
    j->pending_dst_dir = dst_dir ? 1 : 0;
    /* Replace is only safe between two items of the same kind that are not the
     * same path: a folder never replaces a file (or vice versa) and an item
     * never replaces itself. */
    j->pending_replace_ok = (dst_dir == is_dir && strcmp(src, dst) != 0) ? 1 : 0;
    fmp_strlcpy(j->pending_src, src, sizeof(j->pending_src));
    fmp_strlcpy(j->pending_dst, dst, sizeof(j->pending_dst));
    if(j->apply_choice) {
        /* "Apply to all" was chosen earlier: resolve without asking again. */
        fmp_job_resolve_pending(app, j->apply_choice);
        return;
    }
    j->conflict_has_choice = 0;
    j->state = FmpJobConflict;
}

/* Starts copying one file (or pushes one directory frame). */
static void fmp_job_begin_item(
    FmpApp* app,
    const char* src,
    const char* dst,
    bool is_dir,
    bool is_root,
    bool replace) {
    FmpJob* j = &app->job;
    if(is_dir) {
        if(j->depth >= FMP_JOB_DEPTH) {
            fmp_job_fail(app, "Folder path too deep", false);
            return;
        }
        if(fmp_path_exists(app, dst) && (!replace || !fmp_path_is_dir(app, dst))) {
            /* Either a normal clash, or a file sits where the folder should go. */
            fmp_job_set_conflict(app, src, dst, true, is_root);
            return;
        }
        if(!fmp_path_exists(app, dst) && storage_common_mkdir(app->storage, dst) != FSE_OK) {
            fmp_job_fail(app, "Cannot create folder", false);
            return;
        }
        File* d = storage_file_alloc(app->storage);
        if(!storage_dir_open(d, src)) {
            storage_file_free(d);
            fmp_job_fail(app, "Cannot open source", false);
            return;
        }
        FmpJobFrame* fr = fmp_job_push_frame(j);
        if(!fr) {
            storage_dir_close(d);
            storage_file_free(d);
            fmp_job_fail(app, "Out of memory", false);
            return;
        }
        fr->dir = d;
        fmp_strlcpy(fr->src_dir, src, sizeof(fr->src_dir));
        fmp_strlcpy(fr->dst_dir, dst, sizeof(fr->dst_dir));
        return;
    }
    /* Record where this item goes before anything can fail, so a rollback
     * always restores a replace backup to this item's path and never to the
     * previous item's destination. */
    fmp_strlcpy(j->cur_src, src, sizeof(j->cur_src));
    fmp_strlcpy(j->cur_dst, dst, sizeof(j->cur_dst));
    j->cur_tmp[0] = 0;
    FileInfo fi;
    if(storage_common_stat(app->storage, src, &fi) != FSE_OK) {
        fmp_job_fail(app, "Source is missing", false);
        return;
    }
    j->cur_active = 1;
    j->cur_phase = 1;
    j->cur_is_root = is_root ? 1 : 0;
    j->cur_replace = replace ? 1 : 0;
    j->cur_size = fi.size;
    j->cur_done = 0;
    j->cur_readback = 0;
    j->src_hash = 1469598103934665603ULL;
    j->dst_hash = 1469598103934665603ULL;
    if(!replace) {
        j->cur_has_backup = 0;
        j->cur_backup[0] = 0;
    }
    fmp_job_set_message(j, "Copying", src);
}

/* Called when a file has been copied and written back; returns after commit. */
static void fmp_job_copy_file_tick(FmpApp* app) {
    FmpJob* j = &app->job;
    const size_t chunk = FMP_COPY_CHUNK;

    if(j->cur_phase == 1 && !j->src_file && !j->dst_file) {
        j->src_file = storage_file_alloc(app->storage);
        j->dst_file = storage_file_alloc(app->storage);
        bool ok_src = storage_file_open(j->src_file, j->cur_src, FSAM_READ, FSOM_OPEN_EXISTING);
        bool ok_dst = false;
        if(ok_src) {
            char parent[FMP_PATH_MAX];
            fmp_dirname(j->cur_dst, parent, sizeof(parent));
            if(!fmp_unique_dir_entry(app, parent, ".fmp-part", j->cur_tmp, sizeof(j->cur_tmp))) {
                fmp_job_fail(app, "Cannot reserve .tmp", false);
                return;
            }
            ok_dst = storage_file_open(j->dst_file, j->cur_tmp, FSAM_WRITE, FSOM_CREATE_ALWAYS);
        }
        if(!ok_src || !ok_dst) {
            fmp_job_fail(app, !ok_src ? "Cannot read source" : "Cannot create file", false);
            return;
        }
        j->src_hash = 1469598103934665603ULL;
        j->dst_hash = 1469598103934665603ULL;
        j->cur_done = 0;
    }

    if(j->cur_phase == 1) {
        uint8_t buf[FMP_COPY_CHUNK];
        (void)chunk;
        uint64_t remain = (j->cur_size > j->cur_done) ? j->cur_size - j->cur_done : 0;
        size_t want = remain > sizeof(buf) ? sizeof(buf) : (size_t)remain;
        size_t got = want ? storage_file_read(j->src_file, buf, want) : 0;
        if(got < want) {
            fmp_job_fail(app, "Read error copying", false);
            return;
        }
        if(want) {
            size_t wr = storage_file_write(j->dst_file, buf, want);
            if(wr != want) {
                fmp_job_fail(app, "Write failed (full?)", false);
                return;
            }
            j->src_hash = fmp_hash_update(j->src_hash, buf, want);
            j->cur_done += want;
            j->done_bytes += want;
        }
        if(j->cur_done >= j->cur_size) {
            storage_file_sync(j->dst_file);
            storage_file_close(j->dst_file);
            storage_file_free(j->dst_file);
            j->dst_file = NULL;
            storage_file_close(j->src_file);
            storage_file_free(j->src_file);
            j->src_file = storage_file_alloc(app->storage);
            if(!storage_file_open(j->src_file, j->cur_tmp, FSAM_READ, FSOM_OPEN_EXISTING)) {
                fmp_job_fail(app, "Cannot reopen copy", false);
                return;
            }
            j->cur_phase = 2;
            j->cur_readback = 0;
            j->dst_hash = 1469598103934665603ULL;
            fmp_job_set_message(j, "Verifying", j->cur_dst);
        }
        return;
    }

    /* Phase 2: read the temporary file back and compare checksums. */
    if(j->cur_phase == 2) {
        uint8_t buf[FMP_COPY_CHUNK];
        uint64_t remain = (j->cur_size > j->cur_readback) ? j->cur_size - j->cur_readback : 0;
        size_t want = remain > sizeof(buf) ? sizeof(buf) : (size_t)remain;
        size_t got = want ? storage_file_read(j->src_file, buf, want) : 0;
        if(got < want || got != want) {
            fmp_job_fail(app, "Read-back mismatch", false);
            return;
        }
        if(want) {
            j->dst_hash = fmp_hash_update(j->dst_hash, buf, want);
            j->cur_readback += want;
        }
        if(j->cur_readback < j->cur_size) return;
        fmp_job_close_files(j);
        if(j->cur_readback != j->cur_size || j->dst_hash != j->src_hash) {
            fmp_job_fail(app, "Copy does not match", false);
            return;
        }
        if(fmp_path_exists(app, j->cur_dst)) {
            fmp_job_fail(app, "Target file appeared", false);
            return;
        }
        FS_Error re = storage_common_rename_safe(app->storage, j->cur_tmp, j->cur_dst);
        if(re != FSE_OK) {
            fmp_job_fail(app, "Cannot finalize file", false);
            return;
        }
        j->cur_tmp[0] = 0;
        if(j->cur_has_backup) {
            fmp_safe_remove_tree(app, j->cur_backup);
            j->cur_has_backup = 0;
            j->cur_backup[0] = 0;
        }
        j->cur_active = 0;
        j->done_files++;
        j->pending = 0;
        return;
    }
    fmp_job_fail(app, "Internal error", false);
}

static void fmp_job_delete_root_done(FmpApp* app) {
    FmpJob* j = &app->job;
    /* Only repoint favorites when the source root is really gone: a merge-move
     * that skipped a conflicting or protected child keeps the source folder. */
    if(j->kind == FmpJobMove && j->root_idx < j->root_count &&
       !fmp_path_exists(app, j->roots.items[j->root_idx])) {
        fmp_favorites_update_path(app, j->roots.items[j->root_idx], j->root_dst[j->root_idx]);
    }
    j->root_idx++;
    j->depth = 0;
    if(j->root_idx >= j->root_count) {
        fmp_job_finish_ok(app);
        return;
    }
    /* Move and trash go back to the copy pass for the next root; delete stays here. */
    if(j->kind != FmpJobDelete) j->phase = 1;
}

static void fmp_job_delete_root_failed(FmpApp* app, const char* msg) {
    fmp_job_fail(app, msg, false);
}

static void fmp_job_delete_tick(FmpApp* app) {
    FmpJob* j = &app->job;
    /* A move/recycle removes the source of one root only after that root was
     * copied completely. Once its deletion has started it is finished, so the
     * source is never left half-removed by a cancel; the job then stops before
     * the next root (the copy pass checks cancel before opening it). */
    if(j->cancel_requested && (j->kind == FmpJobDelete || j->root_idx >= j->root_count)) {
        fmp_job_fail(app, "Cancelled by user", true);
        return;
    }
    if(j->depth == 0) {
        if(j->root_idx >= j->root_count) {
            fmp_job_finish_ok(app);
            return;
        }
        const char* src = j->roots.items[j->root_idx];
        if(!fmp_path_exists(app, src) || fmp_job_is_skipped(j, src)) {
            fmp_job_delete_root_done(app);
            return;
        }
        if(!fmp_path_writable(src)) {
            fmp_job_delete_root_failed(app, "Path is protected");
            return;
        }
        FileInfo fi;
        if(storage_common_stat(app->storage, src, &fi) != FSE_OK) {
            fmp_job_delete_root_done(app);
            return;
        }
        if(fi.flags & FSF_DIRECTORY) {
            if(j->depth >= FMP_JOB_DEPTH) {
                fmp_job_delete_root_failed(app, "Folder path too deep");
                return;
            }
            File* d = storage_file_alloc(app->storage);
            if(!storage_dir_open(d, src)) {
                storage_file_free(d);
                fmp_job_delete_root_failed(app, "Cannot open folder");
                return;
            }
            FmpJobFrame* fr = fmp_job_push_frame(j);
            if(!fr) {
                storage_dir_close(d);
                storage_file_free(d);
                fmp_job_delete_root_failed(app, "Out of memory");
                return;
            }
            fr->dir = d;
            fmp_strlcpy(fr->src_dir, src, sizeof(fr->src_dir));
            return;
        }
        FS_Error re = storage_common_remove(app->storage, src);
        if(re != FSE_OK || fmp_path_exists(app, src)) {
            fmp_job_delete_root_failed(app, "Cannot delete file");
            return;
        }
        if(j->kind == FmpJobDelete) {
            j->done_files++;
            j->done_bytes += fi.size;
        }
        fmp_job_set_message(j, "Deleting", src);
        fmp_job_delete_root_done(app);
        return;
    }

    uint8_t budget = 12;
    while(budget-- && j->depth > 0) {
        FmpJobFrame* fr = &j->frames[j->depth - 1];
        FileInfo fi;
        char name[FMP_PATH_MAX];
        if(!storage_dir_read(fr->dir, &fi, name, sizeof(name))) {
            /* Close and remove this directory if nothing inside was skipped. */
            char dir_path[FMP_PATH_MAX];
            fmp_strlcpy(dir_path, fr->src_dir, sizeof(dir_path));
            storage_dir_close(fr->dir);
            storage_file_free(fr->dir);
            fr->dir = NULL;
            j->depth--;
            bool keep = fmp_job_is_skipped(j, dir_path) || fmp_job_skipped_under(j, dir_path);
            if(!keep) {
                FS_Error re = storage_common_remove(app->storage, dir_path);
                if(re != FSE_OK && fmp_path_exists(app, dir_path)) {
                    /* A skipped item may still be inside if our skip list was imprecise. */
                    if(!fmp_job_skipped_under(j, dir_path)) {
                        fmp_job_delete_root_failed(app, "Cannot remove folder");
                        return;
                    }
                }
            }
            if(j->depth == 0) {
                fmp_job_delete_root_done(app);
                return;
            }
            continue;
        }
        if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        char full[FMP_PATH_MAX];
        if(!fmp_path_join(full, sizeof(full), fr->src_dir, name)) continue;
        if(fmp_job_is_skipped(j, full)) continue;
        if(!fmp_path_writable(full)) {
            /* Treat protected children like skipped items: never delete them. */
            fmp_job_mark_skipped(j, full);
            continue;
        }
        if(fi.flags & FSF_DIRECTORY) {
            if(fmp_job_skipped_under(j, full)) {
                fmp_job_mark_skipped(j, full);
                continue;
            }
            if(j->depth >= FMP_JOB_DEPTH) {
                fmp_job_delete_root_failed(app, "Folder path too deep");
                return;
            }
            File* child = storage_file_alloc(app->storage);
            if(!storage_dir_open(child, full)) {
                storage_file_free(child);
                fmp_job_delete_root_failed(app, "Cannot open folder");
                return;
            }
            FmpJobFrame* nf = fmp_job_push_frame(j);
            if(!nf) {
                storage_dir_close(child);
                storage_file_free(child);
                fmp_job_delete_root_failed(app, "Out of memory");
                return;
            }
            nf->dir = child;
            fmp_strlcpy(nf->src_dir, full, sizeof(nf->src_dir));
            continue;
        }
        FS_Error re = storage_common_remove(app->storage, full);
        if(re != FSE_OK || fmp_path_exists(app, full)) {
            fmp_job_delete_root_failed(app, "Cannot delete file");
            return;
        }
        if(j->kind == FmpJobDelete) {
            j->done_files++;
            j->done_bytes += fi.size;
        }
        fmp_job_set_message(j, "Deleting", full);
    }
}

static void fmp_job_root_copy_done(FmpApp* app) {
    FmpJob* j = &app->job;
    if(j->kind == FmpJobCopy) {
        j->root_idx++;
        if(j->root_idx >= j->root_count) fmp_job_finish_ok(app);
        return;
    }
    if(j->kind == FmpJobTrash) {
        const char* src = j->roots.items[j->root_idx];
        char entry[FMP_PATH_MAX];
        fmp_dirname(j->root_dst[j->root_idx], entry, sizeof(entry));
        FileInfo fi;
        bool is_dir = false;
        uint64_t size = 0;
        if(storage_common_stat(app->storage, src, &fi) == FSE_OK) {
            is_dir = (fi.flags & FSF_DIRECTORY) != 0;
            size = is_dir ? fmp_measure_tree(app, src, NULL, NULL) : fi.size;
        }
        if(!fmp_write_trash_meta(app, entry, src, size, is_dir)) {
            fmp_job_fail(app, "Cannot save bin info", false);
            return;
        }
    }
    j->phase = 2;
    j->pending = 0;
}

/* Opens/creates a temp-free item in the copy pass. */
static void fmp_job_copy_tick(FmpApp* app) {
    FmpJob* j = &app->job;
    if(j->cancel_requested) {
        fmp_job_fail(app, "Cancelled by user", true);
        return;
    }
    if(j->cur_active) {
        fmp_job_copy_file_tick(app);
        /* A top-level file that just finished copying moves the job on to the
         * next source: a single file is a complete pass, not one that needs a
         * delete pass; folders and trash/move roots report through their frames. */
        if(!j->cur_active && j->state == FmpJobRunning && j->cur_is_root && j->depth == 0) {
            j->cur_is_root = 0;
            fmp_job_root_copy_done(app);
        }
        return;
    }
    if(j->depth == 0) {
        if(j->root_idx >= j->root_count) {
            fmp_job_finish_ok(app);
            return;
        }
        const char* src = j->roots.items[j->root_idx];
        const char* dst = j->root_dst[j->root_idx];
        if(!fmp_path_exists(app, src)) {
            j->skipped++;
            j->root_idx++;
            if(j->root_idx >= j->root_count) fmp_job_finish_ok(app);
            return;
        }
        /* Trash roots go to the app's own recycle area, which is otherwise protected. */
        if(!fmp_path_valid(dst) || (j->kind != FmpJobTrash && !fmp_path_writable(dst)) ||
           (j->kind == FmpJobTrash && !fmp_path_is_descendant(FMP_BASE_DIR "/recycle", dst))) {
            fmp_job_fail(app, "Target not writable", false);
            return;
        }
        if(fmp_path_exists(app, dst)) {
            fmp_job_set_conflict(app, src, dst, fmp_path_is_dir(app, src), true);
            return;
        }
        fmp_job_begin_item(app, src, dst, fmp_path_is_dir(app, src), true, false);
        return;
    }

    uint8_t budget = 10;
    while(budget-- && j->depth > 0 && !j->cur_active && j->state == FmpJobRunning) {
        if(j->cancel_requested) {
            fmp_job_fail(app, "Cancelled by user", true);
            return;
        }
        FmpJobFrame* fr = &j->frames[j->depth - 1];
        FileInfo fi;
        char name[FMP_PATH_MAX];
        if(!storage_dir_read(fr->dir, &fi, name, sizeof(name))) {
            /* Current directory fully copied and closed. */
            storage_dir_close(fr->dir);
            storage_file_free(fr->dir);
            fr->dir = NULL;
            j->depth--;
            if(j->depth == 0) {
                fmp_job_root_copy_done(app);
                return;
            }
            continue;
        }
        if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        char src[FMP_PATH_MAX], dst[FMP_PATH_MAX];
        if(!fmp_path_join(src, sizeof(src), fr->src_dir, name) ||
           !fmp_path_join(dst, sizeof(dst), fr->dst_dir, name)) {
            fmp_job_fail(app, "Path is too long", false);
            return;
        }
        bool is_dir = (fi.flags & FSF_DIRECTORY) != 0;
        if(!fmp_path_valid(src) || !fmp_path_writable(src)) {
            /* Protected source children are skipped, never copied or removed. */
            fmp_job_mark_skipped(j, src);
            continue;
        }
        if(fmp_path_exists(app, dst)) {
            if(j->apply_choice == 2) {
                fmp_job_mark_skipped(j, src);
                j->skipped++;
                continue;
            }
            if(j->apply_choice == 1) {
                char parent[FMP_PATH_MAX], uniq[FMP_PATH_MAX];
                fmp_dirname(dst, parent, sizeof(parent));
                if(!fmp_unique_dir_entry(app, parent, name, uniq, sizeof(uniq))) {
                    fmp_job_fail(app, "No free name found", false);
                    return;
                }
                fmp_strlcpy(dst, uniq, sizeof(dst));
            } else if(j->apply_choice == 3) {
                if(fmp_path_is_dir(app, dst) != is_dir || strcmp(src, dst) == 0) {
                    /* "Apply to all: Replace" never swaps a file for a folder, a
                     * folder for a file, or an item for itself: skip those safely. */
                    fmp_job_mark_skipped(j, src);
                    j->skipped++;
                    continue;
                }
                if(is_dir) {
                    /* Merge into existing folder; conflicting files inside are handled separately. */
                    fmp_job_begin_item(app, src, dst, true, false, true);
                } else {
                    /* Back up old file, then copy over it; backup is removed after verify. */
                    char parent[FMP_PATH_MAX], backup[FMP_PATH_MAX];
                    fmp_dirname(dst, parent, sizeof(parent));
                    if(!fmp_unique_dir_entry(
                           app, parent, ".fmp-replaced", backup, sizeof(backup))) {
                        fmp_job_fail(app, "No free backup name", false);
                        return;
                    }
                    if(storage_common_rename_safe(app->storage, dst, backup) != FSE_OK) {
                        fmp_job_fail(app, "Cannot move old file", false);
                        return;
                    }
                    j->cur_has_backup = 1;
                    fmp_strlcpy(j->cur_backup, backup, sizeof(j->cur_backup));
                    fmp_job_begin_item(app, src, dst, false, false, true);
                }
                continue;
            } else {
                fmp_job_set_conflict(app, src, dst, is_dir, false);
                return;
            }
        }
        fmp_job_begin_item(app, src, dst, is_dir, false, false);
    }
}

static void fmp_job_resolve_pending(FmpApp* app, uint8_t choice) {
    FmpJob* j = &app->job;
    bool is_dir = (j->pending == 2);
    bool is_root = j->pending_is_root != 0;
    char src[FMP_PATH_MAX], dst[FMP_PATH_MAX];
    fmp_strlcpy(src, j->pending_src, sizeof(src));
    fmp_strlcpy(dst, j->pending_dst, sizeof(dst));
    j->pending = 0;
    j->pending_is_root = 0;
    j->pending_src[0] = 0;
    j->pending_dst[0] = 0;

    if(choice == 2) { /* Skip */
        fmp_job_mark_skipped(j, src);
        j->skipped++;
        if(is_root) {
            j->root_idx++;
            if(j->root_idx >= j->root_count) fmp_job_finish_ok(app);
        }
        return;
    }
    if(choice == 1) { /* Keep both */
        char parent[FMP_PATH_MAX], uniq[FMP_PATH_MAX];
        fmp_dirname(dst, parent, sizeof(parent));
        if(!fmp_unique_dir_entry(app, parent, fmp_basename(dst), uniq, sizeof(uniq))) {
            fmp_job_fail(app, "No free name found", false);
            return;
        }
        fmp_strlcpy(dst, uniq, sizeof(dst));
        if(is_root) fmp_strlcpy(j->root_dst[j->root_idx], dst, sizeof(j->root_dst[j->root_idx]));
        fmp_job_begin_item(app, src, dst, is_dir, is_root, false);
        return;
    }
    if(choice == 3) { /* Replace */
        if(!j->pending_replace_ok) {
            /* Not allowed for mismatched kinds or an item onto itself: skip it. */
            fmp_job_mark_skipped(j, src);
            j->skipped++;
            if(is_root) {
                j->root_idx++;
                if(j->root_idx >= j->root_count) fmp_job_finish_ok(app);
            }
            return;
        }
        if(is_dir) {
            if(is_root)
                fmp_strlcpy(j->root_dst[j->root_idx], dst, sizeof(j->root_dst[j->root_idx]));
            fmp_job_begin_item(app, src, dst, true, is_root, true);
            return;
        }
        char parent[FMP_PATH_MAX], backup[FMP_PATH_MAX];
        fmp_dirname(dst, parent, sizeof(parent));
        if(!fmp_unique_dir_entry(app, parent, ".fmp-replaced", backup, sizeof(backup))) {
            fmp_job_fail(app, "No free backup name", false);
            return;
        }
        if(storage_common_rename_safe(app->storage, dst, backup) != FSE_OK) {
            fmp_job_fail(app, "Cannot move old file", false);
            return;
        }
        j->cur_has_backup = 1;
        fmp_strlcpy(j->cur_backup, backup, sizeof(j->cur_backup));
        fmp_job_begin_item(app, src, dst, false, is_root, true);
        return;
    }
    fmp_job_fail(app, "Cancelled by user", true);
}

void fmp_job_conflict_reply(FmpApp* app, FmpConflictReply reply) {
    FmpJob* j = &app->job;
    if(!app || j->state != FmpJobConflict || j->conflict_has_choice) return;
    if(reply.choice < 1 || reply.choice > 4) return;
    if(reply.choice == 4) {
        j->conflict_has_choice = 4;
        j->state = FmpJobRunning;
        fmp_job_fail(app, "Cancelled by user", true);
        return;
    }
    if(reply.apply_all) j->apply_choice = reply.choice;
    j->conflict_has_choice = reply.choice;
    j->state = FmpJobRunning;
    fmp_job_resolve_pending(app, reply.choice);
    j->conflict_has_choice = 0;
}

bool fmp_job_start(
    FmpApp* app,
    FmpJobKind kind,
    const char* dest_dir,
    const FmpPathList* roots,
    FmpScreen return_screen,
    bool return_reload) {
    if(!app || !roots || !roots->count || kind == FmpJobNone) return false;
    FmpJob* j = &app->job;
    /* Never abandon a running job silently: cancel it cleanly first (rollback,
     * history), then start the new one. */
    if(fmp_job_active(app)) fmp_job_fail(app, "Cancelled by user", true);
    fmp_job_free(app);

    if(kind == FmpJobCopy &&
       (!dest_dir || !fmp_path_valid(dest_dir) || !fmp_dir_accepts_new_entries(dest_dir) ||
        !fmp_path_is_dir(app, dest_dir))) {
        fmp_strlcpy(j->message, "Target not writable", sizeof(j->message));
        j->state = FmpJobError;
        j->return_screen = (uint8_t)return_screen;
        j->return_reload = return_reload ? 1 : 0;
        return true;
    }
    fmp_list_init(&j->skipped_src, 0);
    j->skipped_src.limit = 2048;
    fmp_list_init(&j->roots, FMP_JOB_ROOTS_MAX);
    /* Room for the destination of each root that was actually offered, not a
     * fixed 16 KB table; the folder-walk frames are allocated when used. */
    uint16_t dst_slots = roots->count < FMP_JOB_ROOTS_MAX ? roots->count : FMP_JOB_ROOTS_MAX;
    j->root_dst = fmp_zalloc((size_t)dst_slots * FMP_PATH_MAX);
    if(!j->root_dst) {
        fmp_job_free(app);
        return false;
    }
    j->kind = (uint8_t)kind;
    j->return_screen = (uint8_t)return_screen;
    j->return_reload = return_reload ? 1 : 0;
    j->state = FmpJobRunning;
    j->phase = (kind == FmpJobDelete) ? 2 : 1;
    j->total_files = 0;
    j->total_bytes = 0;

    uint32_t slots = 0;
    bool too_deep = false;
    for(uint16_t i = 0; i < roots->count && slots < FMP_JOB_ROOTS_MAX && !too_deep; i++) {
        const char* src = roots->items[i];
        if(!fmp_path_valid(src)) continue;
        if(!fmp_path_exists(app, src)) continue;
        if(!fmp_path_writable(src)) continue;
        bool src_dir = fmp_path_is_dir(app, src);
        char dst[FMP_PATH_MAX];
        dst[0] = 0;
        if(kind == FmpJobCopy || kind == FmpJobMove) {
            if(!dest_dir || !fmp_path_is_dir(app, dest_dir)) continue;
            if(src_dir && fmp_path_is_descendant(src, dest_dir)) {
                /* Copying or moving a folder into itself would recurse forever. */
                continue;
            }
            if(!fmp_path_join(dst, sizeof(dst), dest_dir, fmp_basename(src)) ||
               !fmp_path_valid(dst) || !fmp_path_writable(dst))
                continue;
            /* Moving a folder into its own parent is a no-op; copying it there is
             * left to the conflict dialog (Keep Both / Skip only, never Replace). */
            if(kind == FmpJobMove && src_dir && strcmp(dst, src) == 0) continue;
        } else if(kind == FmpJobDelete) {
            fmp_strlcpy(dst, src, sizeof(dst)); /* unused for delete */
        }
        uint32_t files = 0;
        uint64_t bytes;
        if(src_dir) {
            bool deep_overflow = false;
            bytes = fmp_measure_tree(app, src, &files, &deep_overflow);
            if(deep_overflow) {
                /* Refuse up front rather than failing (or under-counting) mid-way. */
                too_deep = true;
                break;
            }
        } else {
            FileInfo fi;
            if(storage_common_stat(app->storage, src, &fi) != FSE_OK) continue;
            bytes = fi.size;
            files = 1;
        }
        uint16_t slot = j->roots.count;
        if(!fmp_list_push(&j->roots, src) || j->roots.count == slot)
            continue; /* dup or no memory */
        if(kind == FmpJobTrash) {
            char entry[FMP_PATH_MAX];
            if(!fmp_trash_reserve_entry(app, entry, sizeof(entry)) ||
               !fmp_path_join(dst, sizeof(dst), entry, "payload")) {
                j->roots.count = slot; /* nothing was reserved: drop the root again */
                continue;
            }
        }
        fmp_strlcpy(j->root_dst[slot], dst, FMP_PATH_MAX);
        j->total_files += files;
        j->total_bytes += bytes;
        slots = j->roots.count;
    }
    j->root_count = (uint8_t)slots;
    if(too_deep) {
        /* Nothing may be touched: remove entries reserved for roots already queued. */
        j->root_idx = 0;
        j->phase = 1;
        fmp_job_drop_uncommitted_entries(app);
        j->roots.count = 0;
        j->root_count = 0;
        j->state = FmpJobError;
        fmp_strlcpy(j->message, "Folder path too deep", sizeof(j->message));
        fmp_job_record_history(app);
        return true;
    }
    if(slots == 0) {
        j->state = FmpJobError;
        fmp_strlcpy(j->message, "Nothing processed", sizeof(j->message));
        fmp_job_record_history(app);
        return true;
    }
    if(kind == FmpJobDelete) j->phase = 2;
    return true;
}

void fmp_job_tick(FmpApp* app) {
    if(!app) return;
    FmpJob* j = &app->job;
    if(j->state != FmpJobRunning) return;
    if(j->kind == FmpJobCopy || j->kind == FmpJobMove || j->kind == FmpJobTrash) {
        if(j->phase == 1)
            fmp_job_copy_tick(app);
        else if(j->phase == 2)
            fmp_job_delete_tick(app);
        else
            fmp_job_fail(app, "Internal error", false);
    } else if(j->kind == FmpJobDelete) {
        fmp_job_delete_tick(app);
    } else {
        fmp_job_fail(app, "Unknown operation", false);
    }
}

void fmp_job_cancel(FmpApp* app) {
    if(!app) return;
    FmpJob* j = &app->job;
    if(j->state == FmpJobRunning)
        j->cancel_requested = 1;
    else if(j->state == FmpJobConflict) {
        FmpConflictReply r = {.choice = 4, .apply_all = false};
        fmp_job_conflict_reply(app, r);
    }
}

void fmp_job_free(FmpApp* app) {
    if(!app) return;
    FmpJob* j = &app->job;
    /* Closing the app (or replacing the job) while it is still running must not
     * strand a hidden .fmp-replaced backup, a temp file or reserved entries. */
    if(j->state == FmpJobRunning || j->state == FmpJobConflict) fmp_job_rollback(app);
    fmp_job_close_files(j);
    fmp_job_close_frames(j);
    free(j->frames);
    j->frames = NULL;
    free(j->root_dst);
    j->root_dst = NULL;
    fmp_list_free(&j->roots);
    fmp_list_free(&j->skipped_src);
    /* Preserve nothing except the inert state. */
    uint8_t saved_state = j->state;
    memset(j, 0, sizeof(*j));
    if(saved_state == FmpJobDone || saved_state == FmpJobCancelled || saved_state == FmpJobError)
        j->state = saved_state;
}

bool fmp_job_active(const FmpApp* app) {
    return app && (app->job.state == FmpJobRunning || app->job.state == FmpJobConflict);
}

bool fmp_job_has_clipboard_work(const FmpApp* app) {
    return app && app->job.state == FmpJobDone && app->job.from_clipboard;
}

void fmp_job_status_line(const FmpApp* app, char* out, size_t out_size) {
    if(!out || !out_size) return;
    if(!app) {
        out[0] = 0;
        return;
    }
    const FmpJob* j = &app->job;
    const char* verb = "Working";
    switch(j->kind) {
    case FmpJobCopy:
        verb = "Copying";
        break;
    case FmpJobMove:
        verb = "Moving";
        break;
    case FmpJobTrash:
        verb = "Recycling";
        break;
    case FmpJobDelete:
        verb = "Deleting";
        break;
    default:
        verb = "Working";
        break;
    }
    uint32_t units = j->done_files + j->skipped;
    if(j->total_files) {
        if(units > j->total_files) units = j->total_files;
        snprintf(
            out, out_size, "%s %lu/%lu", verb, (unsigned long)units, (unsigned long)j->total_files);
    } else {
        fmp_strlcpy(out, verb, out_size);
    }
}

/* Convenience used by the UI after job_start for clipboard cut operations. */
void fmp_job_mark_clipboard(FmpApp* app) {
    if(app) app->job.from_clipboard = 1;
}

bool fmp_op_batch_trash(FmpApp* app) {
    if(!app || app->selected.count == 0) return false;
    FmpJobKind kind = app->settings.recycle ? FmpJobTrash : FmpJobDelete;
    const char* dest = "/ext";
    FmpScreen ret = (app->select_source == FmpScreenResults) ? FmpScreenResults : FmpScreenBrowse;
    bool ok = fmp_job_start(app, kind, dest, &app->selected, ret, true);
    if(ok) fmp_op_selection_clear(app);
    return ok;
}
