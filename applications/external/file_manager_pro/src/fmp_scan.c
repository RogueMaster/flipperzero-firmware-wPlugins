/* File Manager Pro - directory cache, background scans, viewers state. */
#include "fmp.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ------------------------------------------------------------------------- */
/* Directory cache                                                           */
/* ------------------------------------------------------------------------- */

void fmp_dir_cache_clear(FmpDirCache* cache) {
    if(!cache) return;
    free(cache->items);
    free(cache->names);
    memset(cache, 0, sizeof(*cache));
}

static FmpApp* g_sort_app;
static FmpDirCache* g_sort_cache;

static int fmp_name_cmp(const char* a, const char* b) {
    for(;; a++, b++) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if(ca != cb) return ca < cb ? -1 : 1;
        if(!ca) return 0;
    }
}

static int fmp_cache_cmp(const void* pa, const void* pb) {
    const FmpDirItem* a = (const FmpDirItem*)pa;
    const FmpDirItem* b = (const FmpDirItem*)pb;
    const char* an = g_sort_cache->names + a->name_off;
    const char* bn = g_sort_cache->names + b->name_off;
    bool ad = (a->flags & FSF_DIRECTORY) != 0;
    bool bd = (b->flags & FSF_DIRECTORY) != 0;
    if(ad != bd) return ad ? -1 : 1; /* folders always first */
    int r = 0;
    switch(g_sort_app->settings.sort_key) {
    case FmpSortSize:
        r = (a->size < b->size) ? -1 : (a->size > b->size ? 1 : 0);
        break;
    case FmpSortType:
        r = (int)a->type - (int)b->type;
        break;
    case FmpSortModified:
        r = (a->mtime < b->mtime) ? -1 : (a->mtime > b->mtime ? 1 : 0);
        break;
    case FmpSortName:
    default:
        break;
    }
    if(r == 0) r = fmp_name_cmp(an, bn);
    if(g_sort_app->settings.sort_desc) r = -r;
    return r;
}

/* In-place heapsort: the firmware does not export qsort() to apps. */
static void fmp_cache_sort(FmpDirItem* items, uint16_t count) {
    if(count < 2) return;
    /* Build a max-heap. */
    for(uint32_t start = count / 2; start-- > 0;) {
        uint32_t root = start;
        while(true) {
            uint32_t child = root * 2 + 1;
            if(child >= count) break;
            if(child + 1 < count && fmp_cache_cmp(&items[child], &items[child + 1]) < 0) child++;
            if(fmp_cache_cmp(&items[root], &items[child]) < 0) {
                FmpDirItem tmp = items[root];
                items[root] = items[child];
                items[child] = tmp;
                root = child;
            } else {
                break;
            }
        }
    }
    /* Repeatedly move the maximum to the end. */
    for(uint32_t end = count - 1; end > 0; end--) {
        FmpDirItem tmp = items[0];
        items[0] = items[end];
        items[end] = tmp;
        uint32_t root = 0;
        while(true) {
            uint32_t child = root * 2 + 1;
            if(child >= end) break;
            if(child + 1 < end && fmp_cache_cmp(&items[child], &items[child + 1]) < 0) child++;
            if(fmp_cache_cmp(&items[root], &items[child]) < 0) {
                tmp = items[root];
                items[root] = items[child];
                items[child] = tmp;
                root = child;
            } else {
                break;
            }
        }
    }
}

static bool
    fmp_cache_add(FmpDirCache* cache, const char* name, bool is_dir, uint64_t size, uint32_t mtime) {
    size_t nlen = strlen(name);
    if(cache->count >= cache->cap) {
        uint16_t ncap = cache->cap ? (uint16_t)(cache->cap * 2) : 32;
        if(ncap > FMP_CACHE_ITEMS_MAX) return false;
        FmpDirItem* p = fmp_zalloc((size_t)ncap * sizeof(FmpDirItem));
        if(!p) return false;
        if(cache->items && cache->count)
            memcpy(p, cache->items, (size_t)cache->count * sizeof(FmpDirItem));
        free(cache->items);
        cache->items = p;
        cache->cap = ncap;
    }
    if(cache->names_len + nlen + 1 > cache->names_cap) {
        uint32_t ncap = cache->names_cap ? cache->names_cap * 2 : 512;
        while(ncap < cache->names_len + nlen + 1)
            ncap *= 2;
        if(ncap > FMP_CACHE_NAMES_MAX) return false;
        char* p = fmp_zalloc(ncap);
        if(!p) return false;
        if(cache->names && cache->names_len) memcpy(p, cache->names, cache->names_len);
        free(cache->names);
        cache->names = p;
        cache->names_cap = ncap;
    }
    FmpDirItem* it = &cache->items[cache->count++];
    it->name_off = cache->names_len;
    it->name_len = (uint16_t)nlen;
    it->type = (uint8_t)fmp_type_from_name(name, is_dir);
    it->flags = is_dir ? FSF_DIRECTORY : 0;
    it->size = size;
    it->mtime = mtime;
    memcpy(cache->names + cache->names_len, name, nlen + 1);
    cache->names_len += (uint32_t)nlen + 1;
    if(!is_dir) cache->total_size += size;
    return true;
}

bool fmp_dir_cache_load(FmpApp* app, const char* path, const char* filter_ext, FmpDirCache* cache) {
    fmp_dir_cache_clear(cache);
    cache->listed = 1;
    File* dir = storage_file_alloc(app->storage);
    bool opened = storage_dir_open(dir, path);
    if(!opened) {
        storage_file_free(dir);
        return false;
    }
    FileInfo fi;
    char name[FMP_PATH_MAX];
    char full[FMP_PATH_MAX];
    while(storage_dir_read(dir, &fi, name, sizeof(name))) {
        if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        bool is_dir = (fi.flags & FSF_DIRECTORY) != 0;
        /* ".fmp-part*" files are unfinished copies. A job that is still running
         * owns its temp file, but one found while no job is active was left
         * behind by a power cut or card pull: it is never a real file, so keep
         * it out of the listing and reclaim the space. */
        if(!is_dir && strncmp(name, ".fmp-part", 9) == 0 && !fmp_job_active(app)) {
            if(fmp_path_join(full, sizeof(full), path, name))
                storage_common_remove(app->storage, full);
            continue;
        }
        if(fmp_name_is_hidden(name) && !app->settings.hidden) continue;
        if(!is_dir && filter_ext && *filter_ext) {
            if(!fmp_ext_in_list(fmp_ext(name), filter_ext)) continue;
        }
        uint32_t mtime = 0;
        if(fmp_path_join(full, sizeof(full), path, name)) {
            storage_common_timestamp(app->storage, full, &mtime);
        }
        if(!fmp_cache_add(cache, name, is_dir, fi.size, mtime)) {
            cache->truncated = 1;
            break;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    if(cache->count > 1) {
        g_sort_app = app;
        g_sort_cache = cache;
        fmp_cache_sort(cache->items, cache->count);
    }
    return true;
}

const char* fmp_dir_item_name(const FmpDirCache* cache, uint16_t index) {
    if(!cache || index >= cache->count) return "";
    return cache->names + cache->items[index].name_off;
}

/* ------------------------------------------------------------------------- */
/* Browser state                                                             */
/* ------------------------------------------------------------------------- */

void fmp_browse_load(FmpApp* app) {
    FmpBrowseState* b = &app->browse;
    if(!fmp_dir_cache_load(app, b->path, b->filter_ext, &b->cache)) {
        b->opened = 0;
        b->cursor = 0;
        b->top = 0;
        return;
    }
    b->opened = 1;
    if(b->cache.count == 0) {
        b->cursor = 0;
        b->top = 0;
    } else {
        if(b->cursor >= b->cache.count) b->cursor = (uint16_t)(b->cache.count - 1);
        if(b->cursor < b->top) b->top = b->cursor;
        if(b->cursor >= b->top + FMP_ROWS) b->top = (uint16_t)(b->cursor - FMP_ROWS + 1);
        if(b->top + FMP_ROWS > b->cache.count) {
            b->top = (b->cache.count > FMP_ROWS) ? (uint16_t)(b->cache.count - FMP_ROWS) : 0;
        }
    }
}

void fmp_browse_reload(FmpApp* app) {
    fmp_browse_load(app);
}

void fmp_browse_open(
    FmpApp* app,
    const char* path,
    FmpScreen origin,
    const char* filter_ext,
    const char* filter_label) {
    char norm[FMP_PATH_MAX];
    if(!fmp_path_normalize(path, norm, sizeof(norm))) return;
    FmpBrowseState* b = &app->browse;
    fmp_strlcpy(b->path, norm, sizeof(b->path));
    fmp_strlcpy(b->home, norm, sizeof(b->home));
    fmp_strlcpy(b->filter_ext, filter_ext ? filter_ext : "", sizeof(b->filter_ext));
    fmp_strlcpy(b->filter_label, filter_label ? filter_label : "", sizeof(b->filter_label));
    b->origin = (uint8_t)origin;
    b->depth = 0;
    b->cursor = 0;
    b->top = 0;
    memset(b->saved_cursor, 0, sizeof(b->saved_cursor));
    memset(b->saved_top, 0, sizeof(b->saved_top));
    fmp_browse_load(app);
}

void fmp_browse_enter_dir(FmpApp* app, uint16_t index, bool save_position) {
    FmpBrowseState* b = &app->browse;
    if(!b->opened || index >= b->cache.count) return;
    if(!(b->cache.items[index].flags & FSF_DIRECTORY)) return;
    char name[FMP_PATH_MAX];
    fmp_strlcpy(name, fmp_dir_item_name(&b->cache, index), sizeof(name));
    if(save_position && b->depth < 12) {
        b->saved_cursor[b->depth] = b->cursor;
        b->saved_top[b->depth] = b->top;
    }
    char next[FMP_PATH_MAX];
    if(!fmp_path_join(next, sizeof(next), b->path, name)) return;
    fmp_strlcpy(b->path, next, sizeof(b->path));
    if(b->depth < 12) b->depth++;
    b->cursor = 0;
    b->top = 0;
    fmp_browse_load(app);
}

void fmp_browse_parent(FmpApp* app) {
    FmpBrowseState* b = &app->browse;
    if(b->depth == 0) return;
    b->depth--;
    char parent[FMP_PATH_MAX];
    fmp_dirname(b->path, parent, sizeof(parent));
    fmp_strlcpy(b->path, parent, sizeof(b->path));
    b->cursor = b->saved_cursor[b->depth];
    b->top = b->saved_top[b->depth];
    fmp_browse_load(app);
}

/* ------------------------------------------------------------------------- */
/* Generic directory frame stack                                             */
/* ------------------------------------------------------------------------- */

FmpScanFrames* fmp_scan_frames_alloc(FmpApp* app, const char* root) {
    FmpScanFrames* frames = fmp_zalloc(sizeof(FmpScanFrames));
    if(!frames) return NULL;
    File* f = storage_file_alloc(app->storage);
    if(!storage_dir_open(f, root)) {
        storage_file_free(f);
        free(frames);
        return NULL;
    }
    frames->frames[0].file = f;
    fmp_strlcpy(frames->frames[0].path, root, sizeof(frames->frames[0].path));
    frames->depth = 1;
    return frames;
}

void fmp_scan_frames_free(FmpScanFrames** frames) {
    if(!frames || !*frames) return;
    FmpScanFrames* f = *frames;
    for(uint8_t i = 0; i < f->depth; i++) {
        if(f->frames[i].file) {
            storage_dir_close(f->frames[i].file);
            storage_file_free(f->frames[i].file);
            f->frames[i].file = NULL;
        }
    }
    free(f);
    *frames = NULL;
}

/* ------------------------------------------------------------------------- */
/* Search                                                                    */
/* ------------------------------------------------------------------------- */

void fmp_search_reset(FmpSearchState* s) {
    fmp_list_free(&s->results);
    fmp_scan_frames_free(&s->frames);
    uint8_t keep_type = s->type;
    uint8_t keep_scope = s->scope;
    uint8_t keep_size = s->size;
    uint8_t keep_date = s->date;
    uint8_t keep_rec = s->recursive;
    char keep_query[sizeof(s->query)];
    fmp_strlcpy(keep_query, s->query, sizeof(keep_query));
    memset(s, 0, sizeof(*s));
    /* Sensible defaults for a brand new search. */
    s->scope = 0;
    s->recursive = 1;
    s->type = keep_type;
    s->scope = keep_scope;
    s->size = keep_size;
    s->date = keep_date;
    s->recursive = keep_rec;
    fmp_strlcpy(s->query, keep_query, sizeof(s->query));
}

void fmp_search_free(FmpSearchState* s) {
    fmp_list_free(&s->results);
    fmp_scan_frames_free(&s->frames);
    s->active = 0;
}

uint8_t fmp_search_type_count(void) {
    return 10;
}

const char* fmp_search_type_label(uint8_t type) {
    switch(type) {
    case 0:
        return "All Files";
    case 1:
        return "NFC";
    case 2:
        return "Infrared";
    case 3:
        return "Sub-GHz";
    case 4:
        return "Apps";
    case 5:
        return "Text";
    case 6:
        return "Config";
    case 7:
        return "Image";
    case 8:
        return "Other";
    case 9:
        return "Folders";
    default:
        return "All Files";
    }
}

const char* fmp_search_scope_label(uint8_t scope) {
    return scope ? "Internal" : "SD Card";
}

const char* fmp_search_size_label(uint8_t size) {
    switch(size) {
    case 1:
        return "< 10 KB";
    case 2:
        return "> 1 MB";
    case 3:
        return "> 10 MB";
    default:
        return "Any";
    }
}

const char* fmp_search_date_label(uint8_t date) {
    switch(date) {
    case 1:
        return "Last 7 days";
    case 2:
        return "Last 30 days";
    case 3:
        return "Older 1 yr";
    default:
        return "Any";
    }
}

bool fmp_search_tick_needed(const FmpApp* app) {
    return app->search.active != 0;
}

bool fmp_search_start(FmpApp* app) {
    FmpSearchState* s = &app->search;
    fmp_scan_frames_free(&s->frames);
    fmp_list_free(&s->results);
    fmp_list_init(&s->results, FMP_SEARCH_MAX);
    s->active = 1;
    s->done = 0;
    s->cancelled = 0;
    s->error = 0;
    s->truncated = 0;
    s->seen = 0;
    s->matched = 0;
    s->tick_entries = 0;
    s->started_at = fmp_now();
    s->cursor = 0;
    s->top = 0;
    if(s->scope > 1) s->scope = 0;
    if(s->type >= fmp_search_type_count()) s->type = 0;
    const char* root = s->scope ? "/int" : "/ext";
    s->frames = fmp_scan_frames_alloc(app, root);
    if(!s->frames) {
        s->active = 0;
        s->done = 1;
        s->error = 1;
        return false;
    }
    return true;
}

void fmp_search_cancel(FmpApp* app) {
    FmpSearchState* s = &app->search;
    if(!s->active) return;
    s->active = 0;
    s->cancelled = 1;
    s->done = 1;
    fmp_scan_frames_free(&s->frames);
}

static bool fmp_search_match(
    FmpApp* app,
    const char* full,
    const char* name,
    bool is_dir,
    uint64_t size,
    uint32_t mtime) {
    FmpSearchState* s = &app->search;
    if(is_dir) {
        if(s->type != 9) return false;
    } else {
        if(s->type == 9) return false;
        if(s->type != 0 && (uint8_t)fmp_type_from_name(name, false) != s->type) return false;
    }
    if(s->query[0] && !fmp_str_icontains(full, s->query)) return false;
    if(!is_dir) {
        if(s->size == 1 && !(size < 10UL * 1024UL)) return false;
        if(s->size == 2 && !(size > 1024UL * 1024UL)) return false;
        if(s->size == 3 && !(size > 10UL * 1024UL * 1024UL)) return false;
    }
    if(s->date) {
        if(!mtime) return false;
        uint32_t now = s->started_at ? s->started_at : fmp_now();
        if(s->date == 1 && (uint64_t)mtime + 7UL * 86400UL < now) return false;
        if(s->date == 2 && (uint64_t)mtime + 30UL * 86400UL < now) return false;
        if(s->date == 3 && (uint64_t)mtime + 365UL * 86400UL > now) return false;
    }
    return true;
}

void fmp_search_tick(FmpApp* app) {
    FmpSearchState* s = &app->search;
    if(!s->active || !s->frames) return;
    FmpScanFrames* frames = s->frames;
    uint8_t budget = 14;
    while(budget-- && frames->depth > 0) {
        FmpScanFrame* fr = &frames->frames[frames->depth - 1];
        FileInfo fi;
        char name[FMP_PATH_MAX];
        if(!storage_dir_read(fr->file, &fi, name, sizeof(name))) {
            storage_dir_close(fr->file);
            storage_file_free(fr->file);
            fr->file = NULL;
            frames->depth--;
            continue;
        }
        if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        bool is_dir = (fi.flags & FSF_DIRECTORY) != 0;
        bool hidden = fmp_name_is_hidden(name);
        char full[FMP_PATH_MAX];
        if(!fmp_path_join(full, sizeof(full), fr->path, name)) continue;
        uint32_t mtime = 0;
        storage_common_timestamp(app->storage, full, &mtime);
        if(is_dir) {
            if(s->type == 9 && !hidden &&
               fmp_search_match(app, full, name, true, fi.size, mtime)) {
                if(!fmp_list_push(&s->results, full)) {
                    s->truncated = 1;
                    break;
                }
                s->matched++;
            }
            if(s->recursive && !hidden && frames->depth < FMP_SCAN_DEPTH) {
                File* child = storage_file_alloc(app->storage);
                if(storage_dir_open(child, full)) {
                    FmpScanFrame* nf = &frames->frames[frames->depth++];
                    nf->file = child;
                    fmp_strlcpy(nf->path, full, sizeof(nf->path));
                } else {
                    storage_file_free(child);
                }
            }
        } else {
            s->seen++;
            if(!hidden && fmp_search_match(app, full, name, false, fi.size, mtime)) {
                if(!fmp_list_push(&s->results, full)) {
                    s->truncated = 1;
                    break;
                }
                s->matched++;
                if(s->results.count >= s->results.limit) {
                    s->truncated = 1;
                    break;
                }
            }
        }
        s->tick_entries++;
    }
    if(s->truncated || frames->depth == 0) {
        fmp_scan_frames_free(&s->frames);
        s->active = 0;
        s->done = 1;
    }
}

/* ------------------------------------------------------------------------- */
/* Storage analyzer                                                          */
/* ------------------------------------------------------------------------- */

bool fmp_storage_largest_ensure(FmpApp* app) {
    if(!app) return false;
    if(!app->storage_scan.largest)
        app->storage_scan.largest = fmp_zalloc((size_t)FMP_STORAGE_LARGEST * sizeof(FmpLargeFile));
    return app->storage_scan.largest != NULL;
}

void fmp_storage_free(FmpApp* app) {
    fmp_scan_frames_free(&app->storage_scan.frames);
    free(app->storage_scan.largest);
    app->storage_scan.largest = NULL;
    app->storage_scan.phase = 0;
}

void fmp_storage_reset(FmpApp* app) {
    fmp_storage_free(app);
    memset(&app->storage_scan, 0, sizeof(app->storage_scan));
}

bool fmp_storage_tick_needed(const FmpApp* app) {
    return app->storage_scan.phase == 1;
}

bool fmp_storage_start(FmpApp* app) {
    fmp_storage_reset(app);
    FmpStorageState* st = &app->storage_scan;
    if(storage_common_fs_info(app->storage, "/ext", &st->total, &st->free_space) != FSE_OK) {
        st->phase = 4;
        st->error = 1;
        return false;
    }
    st->used = (st->total >= st->free_space) ? st->total - st->free_space : 0;
    st->frames = fmp_scan_frames_alloc(app, "/ext");
    if(!st->frames || !fmp_storage_largest_ensure(app)) {
        st->phase = 4;
        st->error = 1;
        return false;
    }
    st->phase = 1;
    return true;
}

void fmp_storage_cancel(FmpApp* app) {
    FmpStorageState* st = &app->storage_scan;
    if(st->phase != 1) return;
    fmp_scan_frames_free(&st->frames);
    st->phase = 3;
}

static uint8_t fmp_category_index(const char* full) {
    const char* p = full;
    if(strncmp(p, "/ext/", 5) == 0)
        p += 5;
    else
        return 4;
    if(strncmp(p, "apps/", 5) == 0 || strcmp(p, "apps") == 0) return 0;
    if(strncmp(p, "nfc/", 4) == 0 || strcmp(p, "nfc") == 0) return 1;
    if(strncmp(p, "infrared/", 9) == 0 || strcmp(p, "infrared") == 0) return 2;
    if(strncmp(p, "subghz/", 7) == 0 || strcmp(p, "subghz") == 0) return 3;
    return 4;
}

static void fmp_storage_add_top(FmpStorageState* st, const char* full, uint64_t size) {
    char top[40] = "(root files)";
    const char* p = full;
    if(strncmp(p, "/ext/", 5) == 0) {
        p += 5;
        const char* slash = strchr(p, '/');
        size_t n = slash ? (size_t)(slash - p) : strlen(p);
        if(n > 0 && slash) {
            if(n >= sizeof(top)) n = sizeof(top) - 1;
            memcpy(top, p, n);
            top[n] = 0;
        }
    }
    for(uint8_t i = 0; i < st->folder_count; i++) {
        if(strcmp(st->folders[i].name, top) == 0) {
            st->folders[i].size += size;
            return;
        }
    }
    if(st->folder_count < FMP_STORAGE_FOLDERS) {
        fmp_strlcpy(st->folders[st->folder_count].name, top, sizeof(st->folders[0].name));
        st->folders[st->folder_count].size = size;
        st->folder_count++;
        return;
    }
    /* Table full: keep the eight largest folders, whatever order readdir()
     * returns them in. A new folder replaces the smallest entry only when it
     * is larger (ties keep the folder found first). */
    uint8_t smallest = 0;
    for(uint8_t i = 1; i < st->folder_count; i++) {
        if(st->folders[i].size < st->folders[smallest].size) smallest = i;
    }
    if(size > st->folders[smallest].size) {
        fmp_strlcpy(st->folders[smallest].name, top, sizeof(st->folders[0].name));
        st->folders[smallest].size = size;
    }
}

static void fmp_storage_add_largest(FmpStorageState* st, const char* full, uint64_t size) {
    if(!st->largest) return;
    if(st->largest_count < FMP_STORAGE_LARGEST) {
        FmpLargeFile* l = &st->largest[st->largest_count++];
        fmp_strlcpy(l->path, full, sizeof(l->path));
        l->size = size;
        return;
    }
    uint8_t smallest = 0;
    for(uint8_t i = 1; i < st->largest_count; i++) {
        if(st->largest[i].size < st->largest[smallest].size) smallest = i;
    }
    if(size > st->largest[smallest].size) {
        fmp_strlcpy(st->largest[smallest].path, full, sizeof(st->largest[smallest].path));
        st->largest[smallest].size = size;
    }
}

static void fmp_storage_add_ext(FmpStorageState* st, const char* name, uint64_t size) {
    /* Whole extension (up to 23 characters) so different long extensions stay
     * separate buckets; only an extension longer than that shares a prefix key. */
    char ext[FMP_EXT_KEY_MAX];
    fmp_str_tolower(ext, fmp_ext(name), sizeof(ext));
    if(!ext[0]) fmp_strlcpy(ext, "(none)", sizeof(ext));
    for(uint8_t i = 0; i < st->ext_count; i++) {
        if(strcmp(st->exts[i].ext, ext) == 0) {
            st->exts[i].count++;
            st->exts[i].bytes += size;
            return;
        }
    }
    if(st->ext_count < FMP_STORAGE_EXTS) {
        FmpExtStat* e = &st->exts[st->ext_count++];
        fmp_strlcpy(e->ext, ext, sizeof(e->ext));
        e->count = 1;
        e->bytes = size;
    } else {
        st->ext_overflow++;
    }
}

static void fmp_storage_sort(FmpStorageState* st) {
    for(uint8_t i = 0; st->largest && i < st->largest_count; i++) {
        for(uint8_t j = (uint8_t)(i + 1); j < st->largest_count; j++) {
            if(st->largest[j].size > st->largest[i].size) {
                FmpLargeFile t = st->largest[i];
                st->largest[i] = st->largest[j];
                st->largest[j] = t;
            }
        }
    }
    for(uint8_t i = 0; i < st->folder_count; i++) {
        for(uint8_t j = (uint8_t)(i + 1); j < st->folder_count; j++) {
            if(st->folders[j].size > st->folders[i].size) {
                FmpNamedSize t = st->folders[i];
                st->folders[i] = st->folders[j];
                st->folders[j] = t;
            }
        }
    }
    for(uint8_t i = 0; i < st->ext_count; i++) {
        for(uint8_t j = (uint8_t)(i + 1); j < st->ext_count; j++) {
            if(st->exts[j].count > st->exts[i].count) {
                FmpExtStat t = st->exts[i];
                st->exts[i] = st->exts[j];
                st->exts[j] = t;
            }
        }
    }
}

void fmp_storage_tick(FmpApp* app) {
    FmpStorageState* st = &app->storage_scan;
    if(st->phase != 1 || !st->frames) return;
    FmpScanFrames* frames = st->frames;
    uint8_t budget = 18;
    while(budget-- && frames->depth > 0) {
        FmpScanFrame* fr = &frames->frames[frames->depth - 1];
        FileInfo fi;
        char name[FMP_PATH_MAX];
        if(!storage_dir_read(fr->file, &fi, name, sizeof(name))) {
            storage_dir_close(fr->file);
            storage_file_free(fr->file);
            fr->file = NULL;
            frames->depth--;
            continue;
        }
        if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        bool is_dir = (fi.flags & FSF_DIRECTORY) != 0;
        bool hidden = fmp_name_is_hidden(name);
        char full[FMP_PATH_MAX];
        if(!fmp_path_join(full, sizeof(full), fr->path, name)) continue;
        st->scan_entries++;
        if(is_dir) {
            st->scan_dirs++;
            if(!hidden && frames->depth < FMP_SCAN_DEPTH) {
                File* child = storage_file_alloc(app->storage);
                if(storage_dir_open(child, full)) {
                    FmpScanFrame* nf = &frames->frames[frames->depth++];
                    nf->file = child;
                    fmp_strlcpy(nf->path, full, sizeof(nf->path));
                } else {
                    storage_file_free(child);
                }
            }
        } else {
            st->scan_files++;
            st->scan_bytes += fi.size;
            st->cat[fmp_category_index(full)] += fi.size;
            fmp_storage_add_top(st, full, fi.size);
            fmp_storage_add_largest(st, full, fi.size);
            fmp_storage_add_ext(st, name, fi.size);
        }
    }
    if(frames->depth == 0) {
        fmp_scan_frames_free(&st->frames);
        fmp_storage_sort(st);
        st->phase = 2;
    }
}

/* ------------------------------------------------------------------------- */
/* Duplicate finder                                                          */
/* ------------------------------------------------------------------------- */

static const uint64_t FMP_HASH_SEED = 1469598103934665603ULL;

static void fmp_dup_close(File** f, bool close_file) {
    if(!f || !*f) return;
    if(close_file) storage_file_close(*f);
    storage_file_free(*f);
    *f = NULL;
}

void fmp_dup_free(FmpApp* app) {
    FmpDupState* d = &app->dup;
    fmp_scan_frames_free(&d->frames);
    fmp_dup_close(&d->file, d->scan_has_file != 0);
    fmp_dup_close(&d->va, true);
    fmp_dup_close(&d->vb, true);
    free(d->files);
    free(d->groups);
    uint16_t file_cap = d->file_cap;
    uint8_t group_cap = d->group_cap;
    (void)file_cap;
    (void)group_cap;
    memset(d, 0, sizeof(*d));
}

void fmp_dup_reset(FmpApp* app) {
    fmp_dup_free(app);
}

bool fmp_dup_tick_needed(const FmpApp* app) {
    return app->dup.phase == 1 || app->dup.phase == 2;
}

bool fmp_dup_start(FmpApp* app) {
    fmp_dup_free(app);
    FmpDupState* d = &app->dup;
    d->files = fmp_zalloc((size_t)FMP_DUP_FILES * sizeof(FmpDupFile));
    d->groups = fmp_zalloc((size_t)FMP_DUP_GROUPS * sizeof(FmpDupGroup));
    if(!d->files || !d->groups) {
        fmp_dup_free(app);
        d->phase = 5;
        d->error = 1;
        return false;
    }
    d->file_cap = FMP_DUP_FILES;
    d->group_cap = FMP_DUP_GROUPS;
    d->frames = fmp_scan_frames_alloc(app, "/ext");
    if(!d->frames) {
        fmp_dup_free(app);
        d->phase = 5;
        d->error = 1;
        return false;
    }
    d->phase = 1;
    d->current_group = 0;
    return true;
}

void fmp_dup_cancel(FmpApp* app) {
    FmpDupState* d = &app->dup;
    if(d->phase != 1 && d->phase != 2) return;
    fmp_dup_free(app);
    d->phase = 4;
}

static void fmp_dup_build_groups(FmpApp* app) {
    FmpDupState* d = &app->dup;
    for(uint16_t i = 0; i < d->file_count; i++) {
        if(d->files[i].grouped) continue;
        uint8_t members[FMP_DUP_MEMBERS];
        uint8_t mcount = 0;
        members[mcount++] = (uint8_t)i;
        for(uint16_t j = (uint16_t)(i + 1); j < d->file_count && mcount < FMP_DUP_MEMBERS; j++) {
            if(!d->files[j].grouped && d->files[j].size == d->files[i].size &&
               d->files[j].hash == d->files[i].hash) {
                members[mcount++] = (uint8_t)j;
            }
        }
        if(mcount < 2) continue; /* singleton: stays ungrouped (no later file can match it) */
        if(d->group_count >= d->group_cap) {
            d->truncated = 1;
            break;
        }
        for(uint8_t k = 0; k < mcount; k++)
            d->files[members[k]].grouped = 1;
        FmpDupGroup* g = &d->groups[d->group_count++];
        memset(g, 0, sizeof(*g));
        g->size = d->files[i].size;
        g->count = mcount;
        memcpy(g->members, members, mcount);
        g->selected_mask =
            (uint16_t)(((1U << mcount) - 1U) & ~1U); /* keep first copy unselected */
        d->potential += (uint64_t)(mcount - 1) * g->size;
    }
}

static void fmp_dup_verify_advance(FmpDupState* d) {
    fmp_dup_close(&d->va, true);
    fmp_dup_close(&d->vb, true);
    d->verify_pos = 0;
    FmpDupGroup* g = &d->groups[d->verify_group];
    if(g->verified == 2) {
        d->verify_member = g->count;
    }
    if(d->verify_member >= g->count) {
        if(g->verified != 2) g->verified = 1;
        d->verify_group++;
        d->verify_member = 1;
        d->verify_pos = 0;
    }
}

void fmp_dup_tick(FmpApp* app) {
    FmpDupState* d = &app->dup;
    if(d->phase == 1) {
        if(!d->frames) {
            d->phase = 3;
            return;
        }
        if(d->scan_has_file) {
            /* Hash up to 8 chunks (32 KB) per tick to keep the UI responsive. */
            uint8_t chunks = 8;
            uint8_t buf[FMP_COPY_CHUNK];
            while(chunks-- && d->scan_has_file) {
                uint64_t remaining = d->scan_size - d->scan_pos;
                size_t want = remaining > sizeof(buf) ? sizeof(buf) : (size_t)remaining;
                size_t got = want ? storage_file_read(d->file, buf, want) : 0;
                if(got) {
                    d->scan_hash = fmp_hash_update(d->scan_hash, buf, got);
                    d->scan_pos += got;
                }
                if(got < want || d->scan_pos >= d->scan_size) {
                    storage_file_close(d->file);
                    storage_file_free(d->file);
                    d->file = NULL;
                    d->scan_has_file = 0;
                    d->files_scanned++;
                    if(d->file_count < d->file_cap) {
                        FmpDupFile* f = &d->files[d->file_count++];
                        fmp_strlcpy(f->path, d->scan_path, sizeof(f->path));
                        f->size = d->scan_size;
                        f->hash = d->scan_hash;
                        f->grouped = 0;
                    } else {
                        d->truncated = 1;
                    }
                }
            }
            return;
        }
        FmpScanFrames* frames = d->frames;
        uint8_t budget = 18;
        while(budget-- && frames->depth > 0) {
            FmpScanFrame* fr = &frames->frames[frames->depth - 1];
            FileInfo fi;
            char name[FMP_PATH_MAX];
            if(!storage_dir_read(fr->file, &fi, name, sizeof(name))) {
                storage_dir_close(fr->file);
                storage_file_free(fr->file);
                fr->file = NULL;
                frames->depth--;
                continue;
            }
            if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
            bool is_dir = (fi.flags & FSF_DIRECTORY) != 0;
            bool hidden = fmp_name_is_hidden(name);
            char full[FMP_PATH_MAX];
            if(!fmp_path_join(full, sizeof(full), fr->path, name)) continue;
            if(is_dir) {
                if(!hidden && frames->depth < FMP_SCAN_DEPTH) {
                    File* child = storage_file_alloc(app->storage);
                    if(storage_dir_open(child, full)) {
                        FmpScanFrame* nf = &frames->frames[frames->depth++];
                        nf->file = child;
                        fmp_strlcpy(nf->path, full, sizeof(nf->path));
                    } else {
                        storage_file_free(child);
                    }
                }
            } else {
                d->files_seen++;
                if(fi.size == 0) continue;
                File* f = storage_file_alloc(app->storage);
                if(storage_file_open(f, full, FSAM_READ, FSOM_OPEN_EXISTING)) {
                    d->file = f;
                    fmp_strlcpy(d->scan_path, full, sizeof(d->scan_path));
                    d->scan_size = fi.size;
                    d->scan_pos = 0;
                    d->scan_hash = FMP_HASH_SEED;
                    d->scan_has_file = 1;
                    break;
                }
                storage_file_free(f);
            }
        }
        if(!d->scan_has_file && frames->depth == 0) {
            fmp_scan_frames_free(&d->frames);
            fmp_dup_build_groups(app);
            d->verify_group = 0;
            d->verify_member = 1;
            d->verify_pos = 0;
            if(d->group_count == 0) {
                d->phase = 3;
            } else {
                d->phase = 2;
            }
        }
        return;
    }
    if(d->phase == 2) {
        uint8_t budget = 8;
        while(budget-- && d->verify_group < d->group_count) {
            FmpDupGroup* g = &d->groups[d->verify_group];
            if(g->verified == 2) {
                d->verify_group++;
                d->verify_member = 1;
                d->verify_pos = 0;
                continue;
            }
            if(d->verify_member >= g->count) {
                g->verified = 1;
                d->verify_group++;
                d->verify_member = 1;
                d->verify_pos = 0;
                continue;
            }
            if(!d->va || !d->vb) {
                fmp_dup_close(&d->va, true);
                fmp_dup_close(&d->vb, true);
                d->va = storage_file_alloc(app->storage);
                d->vb = storage_file_alloc(app->storage);
                bool oka = storage_file_open(
                    d->va, d->files[g->members[0]].path, FSAM_READ, FSOM_OPEN_EXISTING);
                bool okb = storage_file_open(
                    d->vb,
                    d->files[g->members[d->verify_member]].path,
                    FSAM_READ,
                    FSOM_OPEN_EXISTING);
                d->verify_pos = 0;
                if(!oka || !okb) {
                    g->verified = 2;
                    fmp_dup_close(&d->va, true);
                    fmp_dup_close(&d->vb, true);
                    fmp_dup_verify_advance(d);
                    continue;
                }
            }
            uint8_t a[512], b[512];
            uint64_t remaining = (g->size > d->verify_pos) ? g->size - d->verify_pos : 0;
            size_t want = remaining > sizeof(a) ? sizeof(a) : (size_t)remaining;
            size_t ra = want ? storage_file_read(d->va, a, want) : 0;
            size_t rb = want ? storage_file_read(d->vb, b, want) : 0;
            if(ra != rb || ra != want || (ra && memcmp(a, b, ra) != 0)) {
                g->verified = 2;
                fmp_dup_verify_advance(d);
                continue;
            }
            d->verify_pos += ra;
            if(d->verify_pos >= g->size) {
                fmp_dup_close(&d->va, true);
                fmp_dup_close(&d->vb, true);
                d->verify_member++;
                d->verify_pos = 0;
                if(d->verify_member >= g->count) {
                    g->verified = 1;
                    d->verify_group++;
                    d->verify_member = 1;
                }
            }
        }
        if(d->verify_group >= d->group_count) {
            fmp_dup_close(&d->va, true);
            fmp_dup_close(&d->vb, true);
            d->phase = 3;
        }
    }
}

uint8_t fmp_op_dup_selected_count(const FmpDupGroup* g) {
    if(!g) return 0;
    uint8_t n = 0;
    for(uint8_t i = 0; i < g->count; i++)
        if(g->selected_mask & (1U << i)) n++;
    return n;
}

uint64_t fmp_dup_recoverable(const FmpDupGroup* g) {
    if(!g) return 0;
    return (uint64_t)fmp_op_dup_selected_count(g) * g->size;
}

bool fmp_dup_group_valid_paths(const FmpDupGroup* g) {
    return g && g->count >= 2 && g->verified == 1;
}

bool fmp_dup_reverify_group(FmpApp* app, uint8_t group_idx) {
    FmpDupState* d = &app->dup;
    if(group_idx >= d->group_count) return false;
    FmpDupGroup* g = &d->groups[group_idx];
    /* Choose the first unselected member as the preserved reference copy. */
    int ref = -1;
    for(uint8_t i = 0; i < g->count; i++) {
        if(!(g->selected_mask & (1U << i))) {
            ref = d->files[g->members[i]].path[0] ? (int)i : -1;
            break;
        }
    }
    if(ref < 0) return false;
    File* a = storage_file_alloc(app->storage);
    File* b = storage_file_alloc(app->storage);
    bool ok = false;
    bool oka = storage_file_open(a, d->files[g->members[ref]].path, FSAM_READ, FSOM_OPEN_EXISTING);
    if(oka) {
        ok = true;
        for(uint8_t i = 0; i < g->count && ok; i++) {
            if(!(g->selected_mask & (1U << i))) continue;
            if(!storage_file_open(b, d->files[g->members[i]].path, FSAM_READ, FSOM_OPEN_EXISTING)) {
                ok = false;
                break;
            }
            if(storage_file_size(b) != g->size) ok = false;
            if(ok) {
                storage_file_seek(a, 0, true);
                uint32_t pos = 0;
                while(pos < g->size) {
                    uint8_t ba[256], bb[256];
                    size_t want = (g->size - pos > sizeof(ba)) ? sizeof(ba) :
                                                                 (size_t)(g->size - pos);
                    size_t ra = storage_file_read(a, ba, want);
                    size_t rb = storage_file_read(b, bb, want);
                    if(ra != want || rb != want || memcmp(ba, bb, ra) != 0) {
                        ok = false;
                        break;
                    }
                    pos += (uint32_t)ra;
                }
            }
            storage_file_close(b);
        }
    }
    storage_file_close(a);
    storage_file_close(b);
    storage_file_free(a);
    storage_file_free(b);
    /* A failed re-check marks the group unverified so its copies cannot be removed. */
    g->verified = ok ? 1 : 2;
    return ok;
}

/* ------------------------------------------------------------------------- */
/* Recycle bin loader                                                        */
/* ------------------------------------------------------------------------- */

void fmp_recycle_free(FmpApp* app) {
    free(app->recycle.items);
    memset(&app->recycle, 0, sizeof(app->recycle));
}

static bool fmp_recycle_read_meta(FmpApp* app, const char* meta_path, FmpBinItem* out) {
    char buf[FMP_PATH_MAX + 64];
    File* f = storage_file_alloc(app->storage);
    bool ok = false;
    if(storage_file_open(f, meta_path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t n = storage_file_read(f, buf, sizeof(buf) - 1);
        buf[n] = 0;
        char* save = NULL;
        char* l1 = strtok_r(buf, "\n", &save);
        char* l2 = l1 ? strtok_r(NULL, "\n", &save) : NULL;
        char* l3 = l2 ? strtok_r(NULL, "\n", &save) : NULL;
        char* l4 = l3 ? strtok_r(NULL, "\n", &save) : NULL;
        if(l1 && l2 && l3) {
            fmp_trim(l1);
            fmp_trim(l2);
            fmp_trim(l3);
            if(fmp_path_valid(l1)) {
                fmp_strlcpy(out->original, l1, sizeof(out->original));
                out->when = (uint32_t)strtoul(l2, NULL, 10);
                out->size = (uint64_t)strtoull(l3, NULL, 10);
                out->is_dir = (l4 && atoi(l4)) ? 1 : 0;
                ok = true;
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

/* True when entry `a` is older than entry `b` (same order as the list: newest
 * first, ties broken by entry id so readdir() order never matters). */
static bool fmp_bin_older(const FmpBinItem* a, const FmpBinItem* b) {
    if(a->when != b->when) return a->when < b->when;
    return strcmp(a->entry, b->entry) < 0;
}

void fmp_recycle_load(FmpApp* app) {
    /* Cursor and scroll survive a reload: coming back from a message or a
     * menu, or deleting/restoring one item, should not jump to the top. */
    uint16_t prev_cursor = app->recycle.cursor;
    uint16_t prev_top = app->recycle.top;
    fmp_recycle_free(app);
    FmpRecycleState* r = &app->recycle;
    r->loaded = 1;
    r->items = fmp_zalloc((size_t)FMP_BIN_MAX * sizeof(FmpBinItem));
    if(!r->items) return;
    File* dir = storage_file_alloc(app->storage);
    if(!storage_dir_open(dir, FMP_RECYCLE_DIR)) {
        storage_file_free(dir);
        return;
    }
    FileInfo fi;
    char name[FMP_PATH_MAX];
    while(storage_dir_read(dir, &fi, name, sizeof(name))) {
        if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if(!(fi.flags & FSF_DIRECTORY)) continue;
        char meta[FMP_PATH_MAX];
        char entry_path[FMP_PATH_MAX];
        if(!fmp_path_join(entry_path, sizeof(entry_path), FMP_RECYCLE_DIR, name)) continue;
        if(!fmp_path_join(meta, sizeof(meta), entry_path, "meta")) continue;
        FmpBinItem item;
        memset(&item, 0, sizeof(item));
        if(!fmp_recycle_read_meta(app, meta, &item)) continue;
        fmp_strlcpy(item.entry, name, sizeof(item.entry));
        if(r->count < FMP_BIN_MAX) {
            r->items[r->count++] = item;
            continue;
        }
        /* More than FMP_BIN_MAX valid entries: keep the newest ones, whatever
         * order the directory is read in. The others stay on the card (Empty
         * Bin still reclaims them) and are counted in `hidden`. */
        uint16_t oldest = 0;
        for(uint16_t i = 1; i < r->count; i++) {
            if(fmp_bin_older(&r->items[i], &r->items[oldest])) oldest = i;
        }
        if(fmp_bin_older(&r->items[oldest], &item)) r->items[oldest] = item;
        r->hidden++;
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    /* Newest first. Entries created within the same second are ordered by
     * entry id (which counts up), so the order never depends on readdir(). */
    for(uint16_t i = 0; i < r->count; i++) {
        for(uint16_t j = (uint16_t)(i + 1); j < r->count; j++) {
            if(fmp_bin_older(&r->items[i], &r->items[j])) {
                FmpBinItem t = r->items[i];
                r->items[i] = r->items[j];
                r->items[j] = t;
            }
        }
    }
    for(uint16_t i = 0; i < r->count; i++)
        r->total += r->items[i].size;

    if(r->count == 0) {
        r->cursor = 0;
        r->top = 0;
        return;
    }
    r->cursor = (prev_cursor < r->count) ? prev_cursor : (uint16_t)(r->count - 1);
    r->top = (prev_top <= r->cursor) ? prev_top : r->cursor;
    /* Keep the cursor inside the visible FMP_ROWS window. */
    if((uint32_t)r->top + FMP_ROWS <= r->cursor) r->top = (uint16_t)(r->cursor + 1 - FMP_ROWS);
    if((uint32_t)r->top + FMP_ROWS > r->count)
        r->top = (r->count > FMP_ROWS) ? (uint16_t)(r->count - FMP_ROWS) : 0;
}

/* ------------------------------------------------------------------------- */
/* Text viewer                                                               */
/* ------------------------------------------------------------------------- */

typedef struct {
    uint16_t pages;
    uint8_t row_count;
    char rows[FMP_ROWS][22];
    uint32_t row_line[FMP_ROWS];
} FmpTextScan;

/* Characters on one text-viewer row. Without line numbers a row is 20 columns
 * (x = 2 .. 120). With line numbers the gutter sits at x = 2 and the text
 * starts at x = 28 with 16 columns; a 5- or 6-digit line number moves the text
 * one or two 6-pixel columns right in fmp_draw_text(), so the row loses one
 * column per extra digit (15 or 14) and still ends before column 126. */
static uint8_t fmp_text_wrap_cols(bool line_numbers, uint32_t line) {
    if(!line_numbers) return 20;
    if(line > 99999) return 14;
    if(line > 9999) return 15;
    return 16;
}

static void fmp_text_scan_run(FmpApp* app, uint32_t target, bool line_numbers, FmpTextScan* out) {
    memset(out, 0, sizeof(*out));
    const uint32_t preview = app->text.preview_size;
    File* f = storage_file_alloc(app->storage);
    if(!storage_file_open(f, app->text.path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(f);
        out->pages = 1;
        out->row_count = 1;
        out->row_line[0] = 1;
        fmp_strlcpy(out->rows[0], "(unreadable)", sizeof(out->rows[0]));
        return;
    }
    uint8_t buf[512];
    uint32_t read_total = 0;
    uint32_t line = 1; /* 32-bit: a 256 KB preview can hold 131,072 lines */
    uint8_t width = fmp_text_wrap_cols(line_numbers, line);
    uint8_t col = 0;
    char cur[22];
    cur[0] = 0;
    uint32_t total_rows = 0;
    uint8_t row = 0;
    uint32_t page_idx = 0;
    bool any = false;

#define FMP_FLUSH_ROW()                                       \
    do {                                                      \
        if(page_idx == target && out->row_count < FMP_ROWS) { \
            uint8_t rr = out->row_count++;                    \
            cur[col] = 0;                                     \
            memcpy(out->rows[rr], cur, (size_t)col + 1);      \
            out->row_line[rr] = line;                         \
        }                                                     \
        total_rows++;                                         \
        col = 0;                                              \
        any = false;                                          \
        if(++row >= FMP_ROWS) {                               \
            row = 0;                                          \
            page_idx++;                                       \
        }                                                     \
    } while(0)

    while(read_total < preview) {
        size_t got = storage_file_read(
            f,
            buf,
            (preview - read_total > sizeof(buf)) ? sizeof(buf) : (size_t)(preview - read_total));
        if(!got) break;
        for(size_t i = 0; i < got; i++) {
            unsigned char c = buf[i];
            if(c == '\r') continue;
            if(c == '\n') {
                FMP_FLUSH_ROW();
                line++;
                width = fmp_text_wrap_cols(line_numbers, line);
                continue;
            }
            if(c == '\t') {
                uint8_t n = (uint8_t)(4 - (col % 4));
                for(uint8_t k = 0; k < n; k++) {
                    cur[col++] = ' ';
                    any = true;
                    if(col == width) FMP_FLUSH_ROW();
                }
                continue;
            }
            cur[col++] = (c >= 32 && c <= 126) ? (char)c : '?';
            any = true;
            if(col == width) FMP_FLUSH_ROW();
        }
        read_total += (uint32_t)got;
    }
    if(any || total_rows == 0) FMP_FLUSH_ROW();
#undef FMP_FLUSH_ROW
    storage_file_close(f);
    storage_file_free(f);
    out->pages = (uint16_t)((total_rows + FMP_ROWS - 1) / FMP_ROWS);
    if(out->pages == 0) out->pages = 1;
}

bool fmp_text_build_page(FmpApp* app, uint16_t page, bool compute_total) {
    (void)compute_total;
    FmpTextScan scan;
    fmp_text_scan_run(app, page, app->text.line_numbers != 0, &scan);
    if(page >= scan.pages) {
        page = (uint16_t)(scan.pages - 1);
        fmp_text_scan_run(app, page, app->text.line_numbers != 0, &scan);
    }
    app->text.page = page;
    app->text.pages = scan.pages;
    app->text.row_count = scan.row_count;
    memcpy(app->text.rows, scan.rows, sizeof(app->text.rows));
    memcpy(app->text.row_line, scan.row_line, sizeof(app->text.row_line));
    return true;
}

bool fmp_text_open(FmpApp* app, const char* path) {
    FileInfo fi;
    if(storage_common_stat(app->storage, path, &fi) != FSE_OK) return false;
    FmpTextState* t = &app->text;
    memset(t, 0, sizeof(*t));
    fmp_strlcpy(t->path, path, sizeof(t->path));
    t->size = (uint32_t)(fi.size > 0xFFFFFFFFULL ? 0xFFFFFFFFULL : fi.size);
    t->preview_size = t->size > FMP_TEXT_PREVIEW ? (uint32_t)FMP_TEXT_PREVIEW : t->size;
    t->line_numbers = 0;
    t->page = 0;
    t->find_from = 0;
    return fmp_text_build_page(app, 0, true);
}

void fmp_text_toggle_lines(FmpApp* app) {
    app->text.line_numbers = !app->text.line_numbers;
    fmp_text_build_page(app, app->text.page, true);
}

/* Returns the offset just past the next '\n' in the preview, starting at index
 * `k` of `buf` (which holds bytes [base, base + avail) and follows the file
 * position base + avail). Falls back to `preview` when there is no newline. */
static uint32_t fmp_text_line_after(
    File* f,
    uint8_t* buf,
    size_t buf_size,
    uint32_t base,
    size_t k,
    size_t avail,
    uint32_t preview) {
    for(;;) {
        while(k < avail) {
            if(buf[k] == '\n') return base + (uint32_t)k + 1;
            k++;
        }
        base += (uint32_t)avail;
        if(base >= preview) return preview;
        size_t want = (preview - base > buf_size) ? buf_size : (size_t)(preview - base);
        avail = storage_file_read(f, buf, want);
        if(!avail) return preview;
        k = 0;
    }
}

/* Finds `query` (case-insensitive) in the preview and jumps to the page that
 * shows it. Characters are expanded and wrapped with exactly the same rules as
 * fmp_text_scan_run(), so the page number is the page of the screen row that
 * holds the first character of the match - also for matches on a wrapped
 * continuation row, behind tabs, after very long lines, or with line numbers
 * switched on. `from_current` continues with the line after the previous hit. */
bool fmp_text_find(FmpApp* app, const char* query, bool from_current) {
    FmpTextState* t = &app->text;
    if(!query || !*query) return false;
    char q[FMP_FIND_MAX + 1];
    fmp_strlcpy(q, query, sizeof(q));
    size_t qlen = strlen(q);
    if(qlen == 0) return false;
    for(size_t i = 0; i < qlen; i++)
        q[i] = (char)tolower((unsigned char)q[i]);

    const bool line_numbers = t->line_numbers != 0;
    uint32_t line = 1;
    uint8_t width = fmp_text_wrap_cols(line_numbers, line);
    const uint32_t start_from = from_current ? t->find_from : 0;
    File* f = storage_file_alloc(app->storage);
    if(!storage_file_open(f, t->path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(f);
        return false;
    }

    uint8_t rbuf[512];
    uint32_t read_total = 0;
    size_t got = 0;
    uint32_t row_base = 0; /* rows completed before the current screen row */
    uint8_t col = 0; /* columns used in the current screen row */
    bool line_ok = (0 >= start_from); /* the first line starts at offset 0 */
    char win[FMP_FIND_MAX + 1]; /* folded characters of the current line, last qlen kept */
    uint32_t win_row[FMP_FIND_MAX + 1]; /* screen row each of them sits on */
    uint8_t win_pos = 0;
    uint8_t win_len = 0;
    bool found = false;
    uint32_t hit_at = 0;
    uint32_t hit_row = 0;

    while(read_total < t->preview_size && !found) {
        size_t want = (t->preview_size - read_total > sizeof(rbuf)) ?
                          sizeof(rbuf) :
                          (size_t)(t->preview_size - read_total);
        got = storage_file_read(f, rbuf, want);
        if(!got) break;
        for(size_t i = 0; i < got && !found; i++) {
            uint32_t abs_pos = read_total + (uint32_t)i;
            unsigned char c = rbuf[i];
            if(c == '\r') continue; /* never displayed, never counted (same as the viewer) */
            if(c == '\n') {
                /* The viewer always finishes the row here, even when it is empty. */
                row_base++;
                col = 0;
                line++;
                width = fmp_text_wrap_cols(line_numbers, line);
                line_ok = (abs_pos + 1 >= start_from);
                win_pos = 0;
                win_len = 0;
                continue;
            }
            /* Expand the character into what the viewer puts on screen. */
            char d[4];
            uint8_t n;
            if(c == '\t') {
                n = (uint8_t)(4 - (col % 4));
                for(uint8_t k = 0; k < n; k++)
                    d[k] = ' ';
            } else {
                n = 1;
                d[0] = (c >= 32 && c <= 126) ? (char)c : '?';
            }
            for(uint8_t k = 0; k < n; k++) {
                uint32_t char_row = row_base;
                col++;
                if(col == width) { /* this character filled the row */
                    col = 0;
                    row_base++;
                }
                if(!line_ok) continue;
                win[win_pos] = (char)tolower((unsigned char)d[k]);
                win_row[win_pos] = char_row;
                win_pos = (uint8_t)((win_pos + 1) % qlen);
                if(win_len < qlen) win_len++;
                if(win_len < qlen) continue;
                size_t j = 0;
                while(j < qlen && win[(size_t)(win_pos + j) % qlen] == q[j])
                    j++;
                if(j == qlen) {
                    hit_row =
                        win_row[win_pos]; /* screen row holding the match's first character */
                    hit_at = abs_pos;
                    found = true;
                    break;
                }
            }
        }
        if(found) break;
        read_total += (uint32_t)got;
    }

    if(found) {
        /* The next "Find" starts on the line after the line holding the match. */
        t->find_from = fmp_text_line_after(
            f,
            rbuf,
            sizeof(rbuf),
            read_total,
            (size_t)(hit_at - read_total) + 1,
            got,
            t->preview_size);
    }
    storage_file_close(f);
    storage_file_free(f);
    if(!found) return false;
    fmp_strlcpy(t->find_query, q, sizeof(t->find_query));
    t->has_find = 1;
    uint32_t hit_page = hit_row / FMP_ROWS;
    if(hit_page > 0xFFFF) hit_page = 0xFFFF;
    t->find_hit_page = (uint16_t)hit_page;
    fmp_text_build_page(app, (uint16_t)hit_page, true);
    return true;
}

/* ------------------------------------------------------------------------- */
/* Hex viewer                                                                */
/* ------------------------------------------------------------------------- */

void fmp_hex_load_page(FmpApp* app) {
    FmpHexState* h = &app->hex;
    memset(h->data, 0, sizeof(h->data));
    h->data_len = 0;
    File* f = storage_file_alloc(app->storage);
    if(storage_file_open(f, h->path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint32_t offset = h->page * 16U;
        if(offset < h->size && storage_file_seek(f, offset, true)) {
            h->data_len = (uint8_t)storage_file_read(f, h->data, 16);
        }
    }
    storage_file_close(f);
    storage_file_free(f);
}

uint32_t fmp_hex_page_count(uint32_t size) {
    /* 64-bit sum: at the 4 GiB - 1 clamp the 32-bit size + 15 would wrap, which
     * used to report zero pages (or one page for the last 15 bytes). */
    return size ? (uint32_t)(((uint64_t)size + 15ULL) / 16ULL) : 1;
}

void fmp_hex_open(FmpApp* app, const char* path) {
    FileInfo fi;
    if(storage_common_stat(app->storage, path, &fi) != FSE_OK) return;
    FmpHexState* h = &app->hex;
    memset(h, 0, sizeof(*h));
    fmp_strlcpy(h->path, path, sizeof(h->path));
    h->size = (uint32_t)(fi.size > 0xFFFFFFFFULL ? 0xFFFFFFFFULL : fi.size);
    h->pages = fmp_hex_page_count(h->size);
    h->page = 0;
    h->selected = 0;
    h->ascii = 1;
    fmp_hex_load_page(app);
}

void fmp_hex_goto_page(FmpApp* app, uint32_t page) {
    FmpHexState* h = &app->hex;
    if(!h->pages) h->pages = 1;
    if(page >= h->pages) page = h->pages - 1;
    h->page = page;
    h->selected = 0;
    fmp_hex_load_page(app);
}

/* ------------------------------------------------------------------------- */
/* Info and text editor loading                                              */
/* ------------------------------------------------------------------------- */

void fmp_info_load(FmpApp* app, const char* path) {
    FmpInfoState* info = &app->info;
    memset(info, 0, sizeof(*info));
    fmp_strlcpy(info->path, path, sizeof(info->path));
    fmp_dirname(path, info->dir, sizeof(info->dir));
    fmp_fit_text(fmp_basename(path), info->name, 26, 0);
    FileInfo fi;
    if(storage_common_stat(app->storage, path, &fi) != FSE_OK) {
        info->loaded = 0;
        return;
    }
    info->loaded = 1;
    info->size = fi.size;
    info->is_dir = (fi.flags & FSF_DIRECTORY) ? 1 : 0;
    storage_common_timestamp(app->storage, path, &info->mtime);
    info->type = (uint8_t)fmp_type_from_name(path, info->is_dir != 0);
    info->writable = (!info->is_dir && fmp_path_writable(path)) ? 1 : 0;
}

void fmp_editor_unload(FmpApp* app) {
    free(app->editor.buf);
    free(app->editor.line_off);
    free(app->editor.line_len);
    memset(&app->editor, 0, sizeof(app->editor));
}

void fmp_editor_rebuild_lines(FmpApp* app) {
    FmpEditorState* e = &app->editor;
    e->line_count = 0;
    if(!e->buf || !e->line_off || !e->line_len) return;
    uint16_t start = 0;
    for(uint16_t i = 0; i <= e->buf_len && e->line_count < FMP_EDIT_LINES; i++) {
        if(i == e->buf_len || e->buf[i] == '\n') {
            uint16_t end = i;
            if(i < e->buf_len) e->buf[i] = 0;
            if(end > start && e->buf[end - 1] == '\r') {
                e->buf[end - 1] = 0;
                end--;
            }
            e->line_off[e->line_count] = start;
            e->line_len[e->line_count] = (uint16_t)(end - start);
            e->line_count++;
            start = (uint16_t)(i + 1);
        }
    }
    if(e->line_count == 0) {
        e->line_off[0] = 0;
        e->line_len[0] = 0;
        e->line_count = 1;
    }
    if(e->cursor >= e->line_count) e->cursor = (uint16_t)(e->line_count - 1);
}

bool fmp_editor_load(FmpApp* app, const char* path) {
    fmp_editor_unload(app);
    FmpEditorState* e = &app->editor;
    FileInfo fi;
    if(storage_common_stat(app->storage, path, &fi) != FSE_OK) return false;
    if(fi.flags & FSF_DIRECTORY) return false;
    if(fi.size > FMP_EDIT_MAX || !fmp_path_writable(path)) return false;
    /* Reject files with too many logical lines before allocating editor state. */
    File* f = storage_file_alloc(app->storage);
    if(!storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_free(f);
        return false;
    }
    e->buf = fmp_zalloc(FMP_EDIT_MAX + 1);
    if(!e->buf) {
        storage_file_close(f);
        storage_file_free(f);
        return false;
    }
    e->buf_cap = FMP_EDIT_MAX + 1;
    size_t got = storage_file_read(f, e->buf, FMP_EDIT_MAX + 1);
    storage_file_close(f);
    storage_file_free(f);
    if(got != fi.size) {
        fmp_editor_unload(app);
        return false;
    }
    e->buf_len = (uint16_t)got;
    e->buf[e->buf_len] = 0;
    fmp_strlcpy(e->path, path, sizeof(e->path));
    /* Count logical lines first. */
    uint16_t lines = 1;
    for(uint16_t i = 0; i < e->buf_len; i++)
        if(e->buf[i] == '\n') lines++;
    if(lines > FMP_EDIT_LINES) {
        fmp_editor_unload(app);
        return false;
    }
    e->line_off = fmp_zalloc((size_t)(FMP_EDIT_LINES + 1) * sizeof(uint16_t));
    e->line_len = fmp_zalloc((size_t)(FMP_EDIT_LINES + 1) * sizeof(uint16_t));
    if(!e->line_off || !e->line_len) {
        fmp_editor_unload(app);
        return false;
    }
    e->line_count = 0;
    /* Rebuild while preserving buf_len; newlines become NUL separators. */
    uint16_t start = 0;
    for(uint16_t i = 0; i <= e->buf_len; i++) {
        if(i == e->buf_len || e->buf[i] == '\n') {
            uint16_t end = i;
            if(i < e->buf_len) e->buf[i] = 0;
            if(end > start && e->buf[end - 1] == '\r') {
                e->buf[end - 1] = 0;
                end--;
            }
            e->line_off[e->line_count] = start;
            e->line_len[e->line_count] = (uint16_t)(end - start);
            e->line_count++;
            start = (uint16_t)(i + 1);
        }
    }
    e->cursor = 0;
    e->top = 0;
    e->dirty = 0;
    e->backup = app->settings.backup;
    return true;
}
