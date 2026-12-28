/* File Manager Pro - path, formatting and small persistent-store helpers. */
#include "fmp.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Accounts for a snprintf() result inside a fixed buffer. Returns false when
 * the text did not fit completely; the buffer stays valid NUL-terminated. */
static bool fmp_buf_append(char* buf, size_t cap, size_t* used, int n) {
    (void)buf; /* the text is already in the buffer; only the fill level matters */
    if(n <= 0) return false;
    if(*used >= cap) {
        *used = cap - 1;
        return false;
    }
    if((size_t)n >= cap - *used) {
        *used = cap - 1;
        return false;
    }
    *used += (size_t)n;
    return true;
}

/* ------------------------------------------------------------------------- */
/* Guarded heap allocation                                                   */
/* ------------------------------------------------------------------------- */

/* The firmware heap allocator aborts the whole application when a request
 * cannot be satisfied, and its calloc() does not zero memory. Every dynamic
 * allocation of the app goes through fmp_zalloc() instead: it refuses a
 * request that would leave the system (GUI, loader, our own bookkeeping)
 * without headroom, so a low heap turns into a NULL result and a message on
 * screen instead of a crash, and the memory is always zeroed. */
#define FMP_ALLOC_HEADROOM  3072
#define FMP_ALLOC_BLOCK_PAD 256

void* fmp_zalloc(size_t size) {
    if(!size) return NULL;
#ifndef FMP_HOST_TEST
    if(memmgr_get_free_heap() < size + FMP_ALLOC_HEADROOM) return NULL;
    if(memmgr_heap_get_max_free_block() < size + FMP_ALLOC_BLOCK_PAD) return NULL;
#endif
    void* p = calloc(1, size);
    if(p) memset(p, 0, size);
    return p;
}

/* ------------------------------------------------------------------------- */
/* Path lists                                                                */
/* ------------------------------------------------------------------------- */

void fmp_list_init(FmpPathList* list, uint16_t limit) {
    memset(list, 0, sizeof(*list));
    list->limit = limit ? limit : FMP_SELECT_MAX;
}

static bool fmp_list_reserve(FmpPathList* list, uint16_t want) {
    if(want <= list->cap) return true;
    if(want > list->limit) return false;
    uint16_t cap = list->cap ? list->cap : 4;
    while(cap < want)
        cap = (uint16_t)(cap + (cap >> 1) + 1);
    if(cap > list->limit) cap = list->limit;
    char(*p)[FMP_PATH_MAX] = fmp_zalloc((size_t)cap * FMP_PATH_MAX);
    if(!p) return false;
    if(list->items && list->count) memcpy(p, list->items, (size_t)list->count * FMP_PATH_MAX);
    free(list->items);
    list->items = p;
    list->cap = cap;
    return true;
}

bool fmp_list_push(FmpPathList* list, const char* path) {
    if(!list || !path || !*path) return false;
    size_t len = strlen(path);
    if(len >= FMP_PATH_MAX) return false;
    if(list->limit == 0) list->limit = FMP_SELECT_MAX;
    if(list->count >= list->limit) return false;
    if(fmp_list_contains(list, path)) return true;
    if(!fmp_list_reserve(list, (uint16_t)(list->count + 1))) return false;
    memcpy(list->items[list->count], path, len + 1);
    list->count++;
    return true;
}

void fmp_list_free(FmpPathList* list) {
    if(!list) return;
    free(list->items);
    memset(list, 0, sizeof(*list));
}

bool fmp_list_contains(const FmpPathList* list, const char* path) {
    if(!list || !path) return false;
    for(uint16_t i = 0; i < list->count; i++) {
        if(strcmp(list->items[i], path) == 0) return true;
    }
    return false;
}

void fmp_list_copy(FmpPathList* dst, const FmpPathList* src, uint16_t limit) {
    fmp_list_init(dst, limit);
    if(!src) return;
    for(uint16_t i = 0; i < src->count; i++)
        fmp_list_push(dst, src->items[i]);
}

/* ------------------------------------------------------------------------- */
/* String helpers                                                            */
/* ------------------------------------------------------------------------- */

void fmp_strlcpy(char* dst, const char* src, size_t dst_size) {
    if(!dst || dst_size == 0) return;
    if(!src) {
        dst[0] = 0;
        return;
    }
    size_t len = strlen(src);
    if(len >= dst_size) len = dst_size - 1;
    memcpy(dst, src, len);
    dst[len] = 0;
}

void fmp_strlcat(char* dst, const char* src, size_t dst_size) {
    if(!dst || !src || dst_size == 0) return;
    size_t used = strlen(dst);
    if(used >= dst_size - 1) return;
    fmp_strlcpy(dst + used, src, dst_size - used);
}

void fmp_trim(char* s) {
    if(!s) return;
    char* p = fmp_trim_ptr(s);
    if(p != s) memmove(s, p, strlen(p) + 1);
}

char* fmp_trim_ptr(char* s) {
    if(!s) return s;
    while(*s && isspace((unsigned char)*s))
        s++;
    size_t n = strlen(s);
    while(n && isspace((unsigned char)s[n - 1]))
        s[--n] = 0;
    return s;
}

void fmp_str_tolower(char* dst, const char* src, size_t dst_size) {
    if(!dst || dst_size == 0) return;
    size_t i = 0;
    if(src) {
        for(; src[i] && i + 1 < dst_size; i++)
            dst[i] = (char)tolower((unsigned char)src[i]);
    }
    dst[i] = 0;
}

bool fmp_str_icontains(const char* haystack, const char* needle) {
    if(!haystack || !needle || !*needle) return true;
    size_t nlen = strlen(needle);
    for(const char* p = haystack; *p; p++) {
        size_t i = 0;
        while(i < nlen && p[i] &&
              tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i]))
            i++;
        if(i == nlen) return true;
    }
    return false;
}

/* ------------------------------------------------------------------------- */
/* Paths                                                                     */
/* ------------------------------------------------------------------------- */

const char* fmp_basename(const char* path) {
    if(!path) return "";
    const char* slash = strrchr(path, '/');
    if(!slash) return path;
    if(slash[1] == 0) return "";
    return slash + 1;
}

void fmp_dirname(const char* path, char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    if(!path || !*path) {
        out[0] = 0;
        return;
    }
    const char* slash = strrchr(path, '/');
    if(!slash) {
        fmp_strlcpy(out, ".", out_size);
    } else if(slash == path) {
        fmp_strlcpy(out, "/", out_size);
    } else {
        size_t n = (size_t)(slash - path);
        if(n >= out_size) n = out_size - 1;
        memcpy(out, path, n);
        out[n] = 0;
    }
}

bool fmp_path_join(char* out, size_t out_size, const char* dir, const char* name) {
    if(!out || !out_size || !dir || !name) return false;
    /* A joined name must be one plain path component: never a traversal. */
    if(!name[0] || strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || strchr(name, '/'))
        return false;
    size_t dlen = strlen(dir);
    while(dlen > 1 && dir[dlen - 1] == '/')
        dlen--;
    size_t nlen = strlen(name);
    bool root = (dlen == 1 && dir[0] == '/');
    size_t need = dlen + (root ? 0 : 1) + nlen + 1;
    if(need > out_size) return false;
    memcpy(out, dir, dlen);
    size_t pos = dlen;
    if(!root) out[pos++] = '/';
    memcpy(out + pos, name, nlen + 1);
    return true;
}

bool fmp_path_normalize(const char* in, char* out, size_t out_size) {
    if(!in || !out || out_size < 2 || in[0] != '/') return false;
    uint16_t starts[64];
    uint16_t lens[64];
    uint8_t depth = 0;
    const char* p = in;
    while(*p) {
        while(*p == '/')
            p++;
        if(!*p) break;
        const char* start = p;
        while(*p && *p != '/')
            p++;
        size_t len = (size_t)(p - start);
        if(len == 1 && start[0] == '.') continue;
        if(len == 2 && start[0] == '.' && start[1] == '.') {
            if(depth == 0) return false;
            depth--;
            continue;
        }
        if(depth >= 63 || len > FMP_SEGMENT_MAX) return false;
        starts[depth] = (uint16_t)(start - in);
        lens[depth] = (uint16_t)len;
        depth++;
    }
    size_t pos = 0;
    if(depth == 0) {
        out[0] = '/';
        out[1] = 0;
        return true;
    }
    for(uint8_t i = 0; i < depth; i++) {
        if(pos + 1 + lens[i] + 1 > out_size) return false;
        out[pos++] = '/';
        memcpy(out + pos, in + starts[i], lens[i]);
        pos += lens[i];
    }
    out[pos] = 0;
    return true;
}

bool fmp_path_within_storage(const char* path) {
    if(!path || path[0] != '/') return false;
    if(strcmp(path, "/ext") == 0 || strncmp(path, "/ext/", 5) == 0) return true;
    if(strcmp(path, "/int") == 0 || strncmp(path, "/int/", 5) == 0) return true;
    return false;
}

bool fmp_path_valid(const char* path) {
    if(!path || !*path || strlen(path) >= FMP_PATH_MAX) return false;
    /* Backslashes and control bytes are not path separators here; a name
     * containing one could look like a path to another tool, so refuse it. */
    for(size_t i = 0; path[i]; i++) {
        unsigned char c = (unsigned char)path[i];
        if(c < 32 || c == 127 || c == '\\') return false;
    }
    char norm[FMP_PATH_MAX];
    if(!fmp_path_normalize(path, norm, sizeof(norm))) return false;
    if(strcmp(norm, path) != 0) return false;
    return fmp_path_within_storage(path);
}

/* Shortcuts and favorites are shortcuts into the user's SD card. */
bool fmp_path_on_ext(const char* path) {
    if(!fmp_path_valid(path)) return false;
    return strcmp(path, "/ext") == 0 || strncmp(path, "/ext/", 5) == 0;
}

static bool fmp_path_has_prefix(const char* path, const char* prefix) {
    size_t n = strlen(prefix);
    return strncmp(path, prefix, n) == 0 && (path[n] == 0 || path[n] == '/');
}

bool fmp_path_is_descendant(const char* parent, const char* child) {
    if(!parent || !child) return false;
    char p[FMP_PATH_MAX], c[FMP_PATH_MAX];
    if(!fmp_path_normalize(parent, p, sizeof(p))) return false;
    if(!fmp_path_normalize(child, c, sizeof(c))) return false;
    return fmp_path_has_prefix(c, p);
}

/* Writes are refused on storage roots, the whole internal volume, the app's
 * private bookkeeping area and well-known OS metadata folders. */
bool fmp_path_writable(const char* path) {
    if(!fmp_path_valid(path)) return false;
    if(strcmp(path, "/ext") == 0 || strcmp(path, "/int") == 0) return false;
    if(fmp_path_has_prefix(path, "/int")) return false;
    if(fmp_path_has_prefix(path, FMP_BASE_DIR)) return false;
    if(fmp_path_has_prefix(path, "/ext/.fseventsd")) return false;
    if(fmp_path_has_prefix(path, "/ext/.Trashes")) return false;
    if(fmp_path_has_prefix(path, "/ext/System Volume Information")) return false;
    if(strcmp(path, "/ext/apps") == 0) return false; /* contents remain writable */
    return true;
}

/* True when new items may be created directly inside this folder. The storage
 * root and the apps folder cannot be renamed or deleted themselves, yet new
 * entries may be added to them. */
bool fmp_dir_accepts_new_entries(const char* dir) {
    if(!fmp_path_valid(dir)) return false;
    if(strcmp(dir, "/ext") == 0 || strcmp(dir, "/ext/apps") == 0) return true;
    return fmp_path_writable(dir);
}

bool fmp_name_valid(const char* name) {
    if(!name || !*name) return false;
    size_t len = strlen(name);
    if(len > FMP_SEGMENT_MAX) return false;
    if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return false;
    if(name[len - 1] == ' ' || name[len - 1] == '.') return false;
    if(name[0] == ' ') return false; /* no leading blanks: invisible and confusing */
    for(size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if(c < 32 || c == 127) return false;
        if(strchr("/\\:*?\"<>|", (int)c)) return false;
    }
    return true;
}

bool fmp_name_is_hidden(const char* name) {
    return name && name[0] == '.' && name[1] != 0 && strcmp(name, "..") != 0;
}

bool fmp_path_exists(FmpApp* app, const char* path) {
    FileInfo info;
    return app && path && storage_common_stat(app->storage, path, &info) == FSE_OK;
}

bool fmp_path_is_dir(FmpApp* app, const char* path) {
    FileInfo info;
    if(!app || !path) return false;
    if(storage_common_stat(app->storage, path, &info) != FSE_OK) return false;
    return (info.flags & FSF_DIRECTORY) != 0;
}

bool fmp_unique_dir_entry(
    FmpApp* app,
    const char* dir,
    const char* base,
    char* out,
    size_t out_size) {
    if(!app || !dir || !base || !out) return false;
    char candidate[FMP_PATH_MAX];
    if(!fmp_path_join(candidate, sizeof(candidate), dir, base)) return false;
    if(!fmp_path_exists(app, candidate)) {
        fmp_strlcpy(out, candidate, out_size);
        return true;
    }
    /* Split "stem.ext" at the final dot, except for dot-files without another dot. */
    const char* dot = strrchr(base, '.');
    size_t stem_len = strlen(base);
    const char* ext = "";
    if(dot && dot != base && dot[1]) {
        stem_len = (size_t)(dot - base);
        ext = dot; /* includes '.' */
    }
    size_t ext_len = strlen(ext);
    for(uint32_t n = 1; n < 10000; n++) {
        char suffix[16];
        snprintf(suffix, sizeof(suffix), " (%lu)", (unsigned long)n);
        size_t suffix_len = strlen(suffix);
        /* Leave room for the directory, a slash and the terminator, and keep
         * the name itself within the per-segment limit fmp_path_valid() checks. */
        size_t room = (strlen(dir) + 1 < FMP_PATH_MAX) ? (FMP_PATH_MAX - strlen(dir) - 2) : 0;
        if(room > FMP_SEGMENT_MAX) room = FMP_SEGMENT_MAX;
        if(room <= ext_len + suffix_len) return false;
        size_t use_stem = stem_len;
        if(use_stem + suffix_len + ext_len > room) use_stem = room - suffix_len - ext_len;
        char name[FMP_PATH_MAX];
        memcpy(name, base, use_stem);
        memcpy(name + use_stem, suffix, suffix_len);
        memcpy(name + use_stem + suffix_len, ext, ext_len + 1);
        if(!fmp_path_join(candidate, sizeof(candidate), dir, name)) return false;
        if(!fmp_path_exists(app, candidate)) {
            fmp_strlcpy(out, candidate, out_size);
            return true;
        }
    }
    return false;
}

bool fmp_unique_path(FmpApp* app, const char* wanted, char* out, size_t out_size) {
    if(!wanted || !out) return false;
    char dir[FMP_PATH_MAX];
    fmp_dirname(wanted, dir, sizeof(dir));
    return fmp_unique_dir_entry(app, dir, fmp_basename(wanted), out, out_size);
}

/* ------------------------------------------------------------------------- */
/* File types                                                                */
/* ------------------------------------------------------------------------- */

const char* fmp_ext(const char* name) {
    if(!name) return "";
    const char* base = fmp_basename(name);
    const char* dot = strrchr(base, '.');
    if(!dot || dot == base) return "";
    return dot + 1;
}

static bool fmp_ext_is(const char* ext, const char* const* list, size_t count) {
    for(size_t i = 0; i < count; i++) {
        if(strcasecmp(ext, list[i]) == 0) return true;
    }
    return false;
}

FmpFileType fmp_type_from_name(const char* name, bool is_dir) {
    if(is_dir) return FmpTypeFolder;
    const char* ext = fmp_ext(name);
    static const char* const nfc[] = {"nfc"};
    static const char* const ir[] = {"ir"};
    static const char* const sub[] = {"sub"};
    static const char* const app[] = {"fap"};
    static const char* const text[] = {
        "txt",
        "md",
        "csv",
        "log",
        "nfo",
        "asc",
        "rst",
        "c",
        "h",
        "cpp",
        "hpp",
        "py",
        "js",
        "ts",
        "sh",
        "bat",
        "ps1"};
    static const char* const cfg[] = {
        "cfg", "conf", "ini", "json", "yaml", "yml", "xml", "toml", "properties", "env"};
    static const char* const img[] = {
        "png", "jpg", "jpeg", "bmp", "gif", "xbm", "webp", "ico", "tga", "pcx"};
    if(!ext[0]) return FmpTypeUnknown;
    if(fmp_ext_is(ext, nfc, 1)) return FmpTypeNfc;
    if(fmp_ext_is(ext, ir, 1)) return FmpTypeIr;
    if(fmp_ext_is(ext, sub, 1)) return FmpTypeSubghz;
    if(fmp_ext_is(ext, app, 1)) return FmpTypeApp;
    if(fmp_ext_is(ext, text, sizeof(text) / sizeof(text[0]))) return FmpTypeText;
    if(fmp_ext_is(ext, cfg, sizeof(cfg) / sizeof(cfg[0]))) return FmpTypeConfig;
    if(fmp_ext_is(ext, img, sizeof(img) / sizeof(img[0]))) return FmpTypeImage;
    return FmpTypeUnknown;
}

FmpFileType fmp_type_from_path(const char* path) {
    return fmp_type_from_name(path, false);
}

const char* fmp_type_label(FmpFileType type) {
    switch(type) {
    case FmpTypeFolder:
        return "Folder";
    case FmpTypeNfc:
        return "NFC File";
    case FmpTypeIr:
        return "Infrared File";
    case FmpTypeSubghz:
        return "Sub-GHz File";
    case FmpTypeApp:
        return "Application";
    case FmpTypeText:
        return "Text File";
    case FmpTypeConfig:
        return "Configuration File";
    case FmpTypeImage:
        return "Image File";
    default:
        return "Unknown File";
    }
}

const char* fmp_type_short(FmpFileType type) {
    switch(type) {
    case FmpTypeFolder:
        return "DIR";
    case FmpTypeNfc:
        return "NFC";
    case FmpTypeIr:
        return "IR";
    case FmpTypeSubghz:
        return "SUB";
    case FmpTypeApp:
        return "FAP";
    case FmpTypeText:
        return "TXT";
    case FmpTypeConfig:
        return "CFG";
    case FmpTypeImage:
        return "IMG";
    default:
        return "BIN";
    }
}

bool fmp_ext_in_list(const char* ext, const char* list) {
    if(!list || !*list) return true;
    if(!ext) ext = "";
    const char* p = list;
    char token[24];
    while(*p) {
        while(*p == ',' || *p == ' ')
            p++;
        if(!*p) break;
        const char* start = p;
        while(*p && *p != ',' && *p != ' ')
            p++;
        size_t n = (size_t)(p - start);
        if(n == 1 && start[0] == '*') return true;
        if(n >= sizeof(token)) n = sizeof(token) - 1;
        memcpy(token, start, n);
        token[n] = 0;
        if(strcasecmp(token, ext) == 0) return true;
    }
    return false;
}

bool fmp_ext_matches_type(const char* ext, uint8_t type_filter) {
    if(type_filter == 0) return true;
    if(type_filter == 9) return false; /* folders only */
    char name[32];
    snprintf(name, sizeof(name), "x.%s", (ext && *ext) ? ext : "");
    return (uint8_t)fmp_type_from_name(name, false) == type_filter;
}

/* ------------------------------------------------------------------------- */
/* Display helpers                                                           */
/* ------------------------------------------------------------------------- */

void fmp_human_size(uint64_t bytes, char* out, size_t out_size) {
    static const char* const units[] = {"B", "KB", "MB", "GB", "TB"};
    if(!out || out_size == 0) return;
    if(bytes < 1024) {
        snprintf(out, out_size, "%lu B", (unsigned long)bytes);
        return;
    }
    uint64_t div = 1024;
    uint8_t u = 1;
    while(u < 4 && (bytes / div) >= 1024) {
        div *= 1024;
        u++;
    }
    uint64_t whole = bytes / div;
    uint64_t tenth = ((bytes % div) * 10 + div / 2) / div;
    if(tenth >= 10) {
        whole++;
        tenth = 0;
    }
    if(whole < 10) {
        snprintf(
            out, out_size, "%lu.%lu %s", (unsigned long)whole, (unsigned long)tenth, units[u]);
    } else {
        snprintf(out, out_size, "%lu %s", (unsigned long)whole, units[u]);
    }
}

/* Converts a Unix timestamp to UTC calendar fields without relying on gmtime_r (not exported to apps). */
static void fmp_epoch_to_utc(
    uint32_t epoch,
    int* year,
    uint8_t* mon,
    uint8_t* mday,
    uint8_t* hour,
    uint8_t* min,
    uint8_t* sec) {
    int32_t days = (int32_t)(epoch / 86400U);
    uint32_t rem = epoch % 86400U;
    *hour = (uint8_t)(rem / 3600U);
    rem %= 3600U;
    *min = (uint8_t)(rem / 60U);
    *sec = (uint8_t)(rem % 60U);
    /* Civil-from-days algorithm (proleptic Gregorian calendar). */
    days += 719468;
    int32_t era = (days >= 0 ? days : days - 146096) / 146097;
    uint32_t doe = (uint32_t)(days - era * 146097);
    uint32_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    int32_t y = (int32_t)yoe + era * 400;
    uint32_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    uint32_t mp = (5U * doy + 2U) / 153U;
    uint32_t d = doy - (153U * mp + 2U) / 5U + 1U;
    uint32_t m = (mp < 10U) ? (mp + 3U) : (mp - 9U);
    if(m <= 2U) y += 1;
    *year = y;
    *mon = (uint8_t)(m - 1U);
    *mday = (uint8_t)d;
}

static const char* const fmp_months[] =
    {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

void fmp_format_date(uint32_t epoch, char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    if(!epoch) {
        fmp_strlcpy(out, "Unknown", out_size);
        return;
    }
    int year;
    uint8_t mon, mday, hour, min, sec;
    fmp_epoch_to_utc(epoch, &year, &mon, &mday, &hour, &min, &sec);
    snprintf(out, out_size, "%02u %s %04d", (unsigned)mday, fmp_months[mon % 12U], year);
}

void fmp_format_time(uint32_t epoch, char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    if(!epoch) {
        fmp_strlcpy(out, "Unknown time", out_size);
        return;
    }
    int year;
    uint8_t mon, mday, hour, min, sec;
    fmp_epoch_to_utc(epoch, &year, &mon, &mday, &hour, &min, &sec);
    snprintf(
        out,
        out_size,
        "%02u %s %02u:%02u",
        (unsigned)mday,
        fmp_months[mon % 12U],
        (unsigned)hour,
        (unsigned)min);
}

void fmp_fit_text(const char* src, char* out, size_t out_chars, uint8_t start_at_end) {
    if(!out || out_chars == 0) return;
    if(!src) src = "";
    size_t n = strlen(src);
    if(n <= out_chars) {
        size_t i = 0;
        for(; i < n; i++) {
            unsigned char c = (unsigned char)src[i];
            out[i] = (c >= 32 && c <= 126) ? (char)c : '?';
        }
        out[i] = 0;
        return;
    }
    if(out_chars <= 2) {
        for(size_t i = 0; i < out_chars; i++)
            out[i] = '.';
        out[out_chars] = 0;
        return;
    }
    size_t keep = out_chars - 2;
    size_t start = start_at_end ? n - keep : 0;
    for(size_t i = 0; i < keep; i++) {
        unsigned char c = (unsigned char)src[start + i];
        out[i] = (c >= 32 && c <= 126) ? (char)c : '?';
    }
    out[keep] = '.';
    out[keep + 1] = '.';
    out[out_chars] = 0;
}

void fmp_wrap_text(const char* src, char lines[][25], uint8_t max_lines, uint8_t width) {
    if(!lines) return;
    if(width > 24) width = 24;
    if(width < 4) width = 4;
    for(uint8_t i = 0; i < max_lines; i++)
        lines[i][0] = 0;
    if(!src) return;
    uint8_t li = 0;
    size_t used = 0;
    const char* p = src;
    bool joining = false; /* next chunk continues a token hard-broken on the previous line */
    while(li < max_lines) {
        const char* start;
        size_t avail;
        if(joining) {
            start = p;
            const char* q = p;
            while(*q && *q != ' ' && *q != '\n' && *q != '\r')
                q++;
            avail = (size_t)(q - p);
        } else {
            while(*p == ' ' || *p == '\n' || *p == '\r')
                p++;
            if(!*p) break;
            start = p;
            while(*p && *p != ' ' && *p != '\n' && *p != '\r')
                p++;
            avail = (size_t)(p - start);
        }
        size_t wl = (avail > width) ? (size_t)width : avail; /* hard-break an overlong token */
        if(used && used + (joining ? 0 : 1) + wl > width) {
            lines[li][used] = 0;
            li++;
            if(li >= max_lines) break;
            used = 0;
        }
        if(used && !joining) lines[li][used++] = ' ';
        for(size_t i = 0; i < wl && used < width; i++) {
            unsigned char c = (unsigned char)start[i];
            lines[li][used++] = (c >= 32 && c <= 126) ? (char)c : '?';
        }
        if(avail > wl) {
            p = start + wl;
            joining = true;
        } else {
            if(joining) p = start + wl;
            joining = false;
        }
    }
    if(li < max_lines) lines[li][used] = 0;
}

void fmp_hex_u32(uint32_t v, char* out, size_t out_size) {
    snprintf(out, out_size, "0x%08lX", (unsigned long)v);
}

bool fmp_parse_offset(const char* text, uint32_t* out) {
    if(!text || !out) return false;
    while(*text && isspace((unsigned char)*text))
        text++;
    if(!*text) return false;
    /* strtoul() would accept a sign and, on the 32-bit target, silently wrap
     * "-1" or an overflowing number to 0xFFFFFFFF. Reject both explicitly. */
    if(*text == '-' || *text == '+') return false;
    int base = 10;
    bool has_alpha = false;
    if(text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        text += 2;
    } else {
        for(const char* p = text; *p; p++) {
            if(isalpha((unsigned char)*p)) has_alpha = true;
        }
        if(has_alpha) base = 16;
    }
    if(!*text) return false;
    char* end = NULL;
    errno = 0;
    unsigned long v = strtoul(text, &end, base);
    if(end == text || errno == ERANGE) return false;
#if ULONG_MAX > 0xFFFFFFFFUL
    if(v > 0xFFFFFFFFUL) return false;
#endif
    while(*end && isspace((unsigned char)*end))
        end++;
    if(*end && !((*end == 'h' || *end == 'H') && end[1] == 0)) return false;
    *out = (uint32_t)v;
    return true;
}

/* ------------------------------------------------------------------------- */
/* File I/O helpers for small configuration files                            */
/* ------------------------------------------------------------------------- */

static bool fmp_read_small_file(FmpApp* app, const char* path, char* buf, size_t buf_size) {
    if(!buf || buf_size < 2) return false;
    buf[0] = 0;
    File* f = storage_file_alloc(app->storage);
    bool ok = false;
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t n = storage_file_read(f, buf, buf_size - 1);
        buf[n] = 0;
        ok = true;
    }
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

/* Reads a text store into buf (buf_size bytes) for line-by-line parsing. When
 * the buffer filled up completely (an oversized or foreign file), the last,
 * possibly cut-off line is dropped so that a half record is never parsed. */
static bool fmp_read_small_store(FmpApp* app, const char* path, char* buf, size_t buf_size) {
    if(!buf || buf_size < 2) return false;
    buf[0] = 0;
    File* f = storage_file_alloc(app->storage);
    bool ok = false;
    if(storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t n = storage_file_read(f, buf, buf_size - 1);
        buf[n] = 0;
        ok = true;
        if(n == buf_size - 1) {
            uint8_t extra;
            if(storage_file_read(f, &extra, 1) > 0) {
                char* nl = strrchr(buf, '\n');
                size_t cut = nl ? (size_t)(nl - buf + 1) : 0;
                buf[cut] = 0;
            }
        }
    }
    storage_file_close(f);
    storage_file_free(f);
    return ok;
}

/* Worst-case size of one line of a store: every field at its full length,
 * separators and the newline. */
#define FMP_QUICK_RECORD_MAX                                                \
    (sizeof(((FmpQuickItem*)0)->label) + sizeof(((FmpQuickItem*)0)->path) + \
     sizeof(((FmpQuickItem*)0)->filter) + sizeof(((FmpQuickItem*)0)->filter_label) + 3)
#define FMP_FAV_RECORD_MAX    (sizeof(((FmpFavItem*)0)->label) + sizeof(((FmpFavItem*)0)->path) + 2)
#define FMP_RECENT_RECORD_MAX (11 + sizeof(((FmpRecentItem*)0)->path) + 2)

static bool fmp_write_small_atomic(FmpApp* app, const char* path, const char* data, size_t len) {
    storage_simply_mkdir(app->storage, FMP_BASE_DIR);
    char tmp[FMP_PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s/.write.tmp", FMP_BASE_DIR);
    File* f = storage_file_alloc(app->storage);
    bool ok = false;
    if(storage_file_open(f, tmp, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        size_t n = storage_file_write(f, data, len);
        storage_file_sync(f);
        ok = (n == len);
    }
    storage_file_close(f);
    storage_file_free(f);
    if(ok) {
        FS_Error err = storage_common_rename(app->storage, tmp, path);
        ok = (err == FSE_OK);
    }
    if(!ok) storage_simply_remove(app->storage, tmp);
    return ok;
}

static uint8_t fmp_u8_attr(const char* text, const char* key, uint8_t def) {
    size_t klen = strlen(key);
    char pat[24];
    snprintf(pat, sizeof(pat), "%s=", key);
    (void)klen;
    const char* p = strstr(text, pat);
    if(!p) return def;
    p += strlen(pat);
    int v = atoi(p);
    return (uint8_t)((v < 0) ? 0 : (v > 255 ? 255 : v));
}

/* ------------------------------------------------------------------------- */
/* Settings                                                                  */
/* ------------------------------------------------------------------------- */

void fmp_settings_defaults(FmpSettings* s) {
    memset(s, 0, sizeof(*s));
    s->hidden = 0;
    s->sort_key = FmpSortName;
    s->sort_desc = 0;
    s->recycle = 1;
    s->confirm_del = 1;
    s->history = 1;
    s->recent = 1;
    s->backup = 1;
    s->vibro = 1;
}

void fmp_settings_load(FmpApp* app) {
    fmp_settings_defaults(&app->settings);
    char buf[512];
    if(!fmp_read_small_file(app, FMP_SETTINGS_FILE, buf, sizeof(buf))) return;
    FmpSettings* s = &app->settings;
    s->hidden = fmp_u8_attr(buf, "hidden", s->hidden) ? 1 : 0;
    s->sort_key = fmp_u8_attr(buf, "sort_key", s->sort_key);
    if(s->sort_key >= FmpSortKeyCount) s->sort_key = FmpSortName;
    s->sort_desc = fmp_u8_attr(buf, "sort_desc", s->sort_desc) ? 1 : 0;
    s->recycle = fmp_u8_attr(buf, "recycle", s->recycle) ? 1 : 0;
    s->confirm_del = fmp_u8_attr(buf, "confirm_del", s->confirm_del) ? 1 : 0;
    s->history = fmp_u8_attr(buf, "history", s->history) ? 1 : 0;
    s->recent = fmp_u8_attr(buf, "recent", s->recent) ? 1 : 0;
    s->backup = fmp_u8_attr(buf, "backup", s->backup) ? 1 : 0;
    s->vibro = fmp_u8_attr(buf, "vibro", s->vibro) ? 1 : 0;
}

void fmp_settings_save(FmpApp* app) {
    char buf[256];
    const FmpSettings* s = &app->settings;
    int n = snprintf(
        buf,
        sizeof(buf),
        "hidden=%u\nsort_key=%u\nsort_desc=%u\nrecycle=%u\nconfirm_del=%u\nhistory=%u\nrecent=%u\nbackup=%u\nvibro=%u\n",
        s->hidden,
        s->sort_key,
        s->sort_desc,
        s->recycle,
        s->confirm_del,
        s->history,
        s->recent,
        s->backup,
        s->vibro);
    if(n > 0) fmp_write_small_atomic(app, FMP_SETTINGS_FILE, buf, (size_t)n);
}

/* ------------------------------------------------------------------------- */
/* Quick access                                                              */
/* ------------------------------------------------------------------------- */

bool fmp_quick_ensure(FmpApp* app) {
    if(!app) return false;
    if(!app->quick) app->quick = fmp_zalloc((size_t)FMP_QUICK_MAX * sizeof(FmpQuickItem));
    return app->quick != NULL;
}

static void fmp_quick_builtin(
    FmpApp* app,
    const char* label,
    const char* path,
    const char* filter,
    const char* filter_label,
    uint8_t mode,
    uint8_t icon,
    uint8_t search_type) {
    if(!app->quick || app->quick_count >= FMP_QUICK_MAX) return;
    FmpQuickItem* q = &app->quick[app->quick_count++];
    memset(q, 0, sizeof(*q));
    fmp_strlcpy(q->label, label, sizeof(q->label));
    fmp_strlcpy(q->path, path, sizeof(q->path));
    fmp_strlcpy(q->filter, filter, sizeof(q->filter));
    fmp_strlcpy(q->filter_label, filter_label, sizeof(q->filter_label));
    q->mode = mode;
    q->icon = icon;
    q->builtin = 1;
    q->search_type = search_type;
}

static const char* fmp_detect_dir(FmpApp* app, const char* const* candidates, uint8_t count) {
    for(uint8_t i = 0; i < count; i++) {
        if(candidates[i] && fmp_path_is_dir(app, candidates[i])) return candidates[i];
    }
    return NULL;
}

void fmp_quick_load(FmpApp* app) {
    if(!fmp_quick_ensure(app)) return;
    app->quick_count = 0;
    app->quick_index = 0;
    app->quick_top = 0;

    static const char* const notes_dirs[] = {
        "/ext/apps_data/flipper_notes", "/ext/apps_data/notes", "/ext/notes", "/ext/Notes"};
    static const char* const music_dirs[] = {
        "/ext/apps_data/music_player", "/ext/music_player", "/ext/music", "/ext/Music"};
    static const char* const nfc_dirs[] = {"/ext/nfc", "/ext/NFC", "/ext/apps_data/nfc"};
    static const char* const ir_dirs[] = {
        "/ext/infrared", "/ext/Infrared", "/ext/apps_data/infrared"};
    static const char* const sub_dirs[] = {"/ext/subghz", "/ext/Sub-GHz", "/ext/apps_data/subghz"};

    if(fmp_path_is_dir(app, "/ext/apps"))
        fmp_quick_builtin(app, "Applications", "/ext/apps", "", "", 0, FmpTypeApp, 0);

    const char* dir = fmp_detect_dir(app, nfc_dirs, 3);
    if(dir)
        fmp_quick_builtin(app, "NFC Files", dir, "nfc", "NFC", 0, FmpTypeNfc, 0);
    else
        fmp_quick_builtin(app, "NFC Files", "/ext", "", "", 1, FmpTypeNfc, FmpTypeNfc);

    dir = fmp_detect_dir(app, ir_dirs, 3);
    if(dir)
        fmp_quick_builtin(app, "Infrared Remotes", dir, "ir", "Infrared", 0, FmpTypeIr, 0);
    else
        fmp_quick_builtin(app, "Infrared Remotes", "/ext", "", "", 1, FmpTypeIr, FmpTypeIr);

    dir = fmp_detect_dir(app, sub_dirs, 3);
    if(dir)
        fmp_quick_builtin(app, "Sub-GHz Files", dir, "sub", "Sub-GHz", 0, FmpTypeSubghz, 0);
    else
        fmp_quick_builtin(app, "Sub-GHz Files", "/ext", "", "", 1, FmpTypeSubghz, FmpTypeSubghz);

    fmp_quick_builtin(app, "Text Files", "/ext", "", "", 1, FmpTypeText, FmpTypeText);

    dir = fmp_detect_dir(app, notes_dirs, 4);
    if(dir) fmp_quick_builtin(app, "Notes", dir, "", "", 0, FmpTypeText, 0);

    dir = fmp_detect_dir(app, music_dirs, 4);
    if(dir) fmp_quick_builtin(app, "Music", dir, "", "", 0, FmpTypeUnknown, 0);

    /* Heap buffer sized for the largest possible list: 200-255 character
     * paths otherwise silently cut off the end of the shortcut list. */
    size_t cap = ((size_t)FMP_QUICK_MAX + 1) * FMP_QUICK_RECORD_MAX + 1;
    char* buf = fmp_zalloc(cap);
    if(!buf) return;
    if(fmp_read_small_store(app, FMP_QUICK_FILE, buf, cap)) {
        char* save = NULL;
        for(char* line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
            fmp_trim(line);
            if(!*line || *line == '#') continue;
            char* t1 = strchr(line, '\t');
            if(!t1) continue;
            *t1++ = 0;
            char* t2 = strchr(t1, '\t');
            char* filter = "";
            char* flabel = "";
            if(t2) {
                *t2++ = 0;
                filter = t2;
                char* t3 = strchr(filter, '\t');
                if(t3) {
                    *t3++ = 0;
                    flabel = t3;
                }
            }
            fmp_trim(line);
            fmp_trim(t1);
            fmp_trim(filter);
            fmp_trim(flabel);
            if(!*line || !fmp_path_on_ext(t1)) continue;
            uint8_t custom = 0;
            for(uint8_t i = 0; i < app->quick_count; i++)
                if(!app->quick[i].builtin) custom++;
            if(custom >= FMP_QUICK_CUSTOM || app->quick_count >= FMP_QUICK_MAX) break;
            fmp_quick_builtin(app, line, t1, filter, flabel, 0, FmpTypeFolder, 0);
            app->quick[app->quick_count - 1].builtin = 0;
        }
    }
    free(buf);
}

void fmp_quick_save(FmpApp* app) {
    if(!app->quick) return;
    uint8_t custom = 0;
    for(uint8_t i = 0; i < app->quick_count; i++)
        if(!app->quick[i].builtin) custom++;
    size_t cap = ((size_t)(custom ? custom : 1)) * FMP_QUICK_RECORD_MAX + 1;
    char* buf = fmp_zalloc(cap);
    if(!buf) return;
    size_t used = 0;
    for(uint8_t i = 0; i < app->quick_count; i++) {
        FmpQuickItem* q = &app->quick[i];
        if(q->builtin) continue;
        int n = snprintf(
            buf + used,
            cap - used,
            "%s\t%s\t%s\t%s\n",
            q->label,
            q->path,
            q->filter,
            q->filter_label);
        if(!fmp_buf_append(buf, cap, &used, n)) break;
    }
    fmp_write_small_atomic(app, FMP_QUICK_FILE, buf, used);
    free(buf);
}

bool fmp_quick_add(
    FmpApp* app,
    const char* label,
    const char* path,
    const char* filter,
    const char* filter_label) {
    if(!label || !*label || !fmp_path_on_ext(path) || !fmp_path_is_dir(app, path)) return false;
    if(!fmp_quick_ensure(app)) return false;
    uint8_t custom = 0;
    for(uint8_t i = 0; i < app->quick_count; i++) {
        if(!app->quick[i].builtin) {
            custom++;
            if(strcmp(app->quick[i].path, path) == 0 &&
               strcmp(app->quick[i].filter, filter ? filter : "") == 0)
                return true;
        }
    }
    if(custom >= FMP_QUICK_CUSTOM || app->quick_count >= FMP_QUICK_MAX) return false;
    FmpQuickItem* q = &app->quick[app->quick_count++];
    memset(q, 0, sizeof(*q));
    fmp_strlcpy(q->label, label, sizeof(q->label));
    fmp_strlcpy(q->path, path, sizeof(q->path));
    fmp_strlcpy(q->filter, filter ? filter : "", sizeof(q->filter));
    fmp_strlcpy(q->filter_label, filter_label ? filter_label : "", sizeof(q->filter_label));
    q->mode = 0;
    q->icon = FmpTypeFolder;
    q->builtin = 0;
    fmp_quick_save(app);
    return true;
}

bool fmp_quick_remove_custom(FmpApp* app, uint8_t index) {
    if(!app->quick || index >= app->quick_count || app->quick[index].builtin) return false;
    for(uint8_t i = index; i + 1 < app->quick_count; i++)
        app->quick[i] = app->quick[i + 1];
    app->quick_count--;
    if(app->quick_index >= app->quick_count && app->quick_index) app->quick_index--;
    fmp_quick_save(app);
    return true;
}

/* ------------------------------------------------------------------------- */
/* Favorites, recents and history                                            */
/* ------------------------------------------------------------------------- */

static void fmp_sanitize_field(const char* in, char* out, size_t out_size) {
    if(!out || out_size == 0) return;
    size_t i = 0;
    if(in) {
        for(; in[i] && i + 1 < out_size; i++) {
            unsigned char c = (unsigned char)in[i];
            out[i] = (c == '\t' || c == '\n' || c == '\r' || c < 32) ? ' ' : (char)c;
        }
    }
    out[i] = 0;
}

bool fmp_favorites_ensure(FmpApp* app) {
    if(!app) return false;
    if(!app->favs) app->favs = fmp_zalloc((size_t)FMP_FAV_MAX * sizeof(FmpFavItem));
    return app->favs != NULL;
}

void fmp_favorites_load(FmpApp* app) {
    /* The cursor is kept across reloads: coming back from viewing an item
     * should land on the same row, not jump to the top of the list. */
    if(!fmp_favorites_ensure(app)) return;
    app->fav_count = 0;
    size_t cap = (size_t)FMP_FAV_MAX * FMP_FAV_RECORD_MAX + 1;
    char* buf = fmp_zalloc(cap);
    if(!buf) return;
    if(!fmp_read_small_store(app, FMP_FAV_FILE, buf, cap)) {
        free(buf);
        return;
    }
    char* save = NULL;
    for(char* line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        fmp_trim(line);
        if(!*line) continue;
        char* tab = strchr(line, '\t');
        if(!tab) continue;
        *tab++ = 0;
        if(!fmp_path_on_ext(tab)) continue;
        if(app->fav_count >= FMP_FAV_MAX) break;
        FmpFavItem* f = &app->favs[app->fav_count++];
        memset(f, 0, sizeof(*f));
        fmp_strlcpy(f->label, *line ? line : fmp_basename(tab), sizeof(f->label));
        fmp_strlcpy(f->path, tab, sizeof(f->path));
        f->is_dir = fmp_path_is_dir(app, f->path) ? 1 : 0;
    }
    free(buf);
    if(app->fav_index >= app->fav_count)
        app->fav_index = app->fav_count ? (uint8_t)(app->fav_count - 1) : 0;
    if(app->fav_top > app->fav_index) app->fav_top = app->fav_index;
}

void fmp_favorites_save(FmpApp* app) {
    if(!app->favs) return;
    size_t cap = (size_t)FMP_FAV_MAX * FMP_FAV_RECORD_MAX + 1;
    char* buf = fmp_zalloc(cap);
    if(!buf) return;
    size_t used = 0;
    for(uint8_t i = 0; i < app->fav_count; i++) {
        int n =
            snprintf(buf + used, cap - used, "%s\t%s\n", app->favs[i].label, app->favs[i].path);
        if(!fmp_buf_append(buf, cap, &used, n)) break;
    }
    fmp_write_small_atomic(app, FMP_FAV_FILE, buf, used);
    free(buf);
}

bool fmp_favorites_add(FmpApp* app, const char* path, const char* label) {
    if(!path || !fmp_path_on_ext(path)) return false;
    if(!fmp_favorites_ensure(app)) return false;
    for(uint8_t i = 0; i < app->fav_count; i++)
        if(strcmp(app->favs[i].path, path) == 0) return true;
    if(app->fav_count >= FMP_FAV_MAX) return false;
    FmpFavItem* f = &app->favs[app->fav_count++];
    memset(f, 0, sizeof(*f));
    char clean[FMP_PATH_MAX];
    fmp_sanitize_field((label && *label) ? label : fmp_basename(path), clean, sizeof(clean));
    fmp_strlcpy(f->label, clean, sizeof(f->label));
    fmp_strlcpy(f->path, path, sizeof(f->path));
    f->is_dir = fmp_path_is_dir(app, path) ? 1 : 0;
    fmp_favorites_save(app);
    return true;
}

bool fmp_favorites_remove(FmpApp* app, uint8_t index) {
    if(!app->favs || index >= app->fav_count) return false;
    for(uint8_t i = index; i + 1 < app->fav_count; i++)
        app->favs[i] = app->favs[i + 1];
    app->fav_count--;
    if(app->fav_index >= app->fav_count && app->fav_index) app->fav_index--;
    fmp_favorites_save(app);
    return true;
}

void fmp_favorites_update_path(FmpApp* app, const char* old_path, const char* new_path) {
    if(!old_path || !new_path || !app->favs) return;
    bool changed = false;
    for(uint8_t i = 0; i < app->fav_count; i++) {
        if(!fmp_path_is_descendant(old_path, app->favs[i].path)) continue;
        char updated[FMP_PATH_MAX];
        size_t old_len = strlen(old_path);
        size_t new_len = strlen(new_path);
        size_t rest = strlen(app->favs[i].path + old_len);
        if(new_len + rest + 1 > sizeof(updated)) continue;
        memcpy(updated, new_path, new_len);
        memcpy(updated + new_len, app->favs[i].path + old_len, rest + 1);
        fmp_strlcpy(app->favs[i].path, updated, sizeof(app->favs[i].path));
        app->favs[i].is_dir = fmp_path_is_dir(app, app->favs[i].path) ? 1 : 0;
        changed = true;
    }
    if(changed) fmp_favorites_save(app);
}

bool fmp_recent_ensure(FmpApp* app) {
    if(!app) return false;
    if(!app->recent) app->recent = fmp_zalloc((size_t)FMP_RECENT_MAX * sizeof(FmpRecentItem));
    return app->recent != NULL;
}

void fmp_recent_load(FmpApp* app) {
    if(!fmp_recent_ensure(app)) return;
    app->recent_count = 0;
    size_t cap = (size_t)FMP_RECENT_MAX * FMP_RECENT_RECORD_MAX + 1;
    char* buf = fmp_zalloc(cap);
    if(!buf) return;
    if(fmp_read_small_store(app, FMP_RECENT_FILE, buf, cap)) {
        char* save = NULL;
        for(char* line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
            fmp_trim(line);
            char* tab = strchr(line, '\t');
            if(!tab) continue;
            *tab++ = 0;
            if(!fmp_path_valid(tab)) continue;
            if(app->recent_count >= FMP_RECENT_MAX) break;
            FmpRecentItem* r = &app->recent[app->recent_count++];
            r->when = (uint32_t)strtoul(line, NULL, 10);
            fmp_strlcpy(r->path, tab, sizeof(r->path));
        }
    }
    free(buf);
    /* Keep the cursor on the same row across refreshes (see favorites). */
    if(app->recent_index >= app->recent_count)
        app->recent_index = app->recent_count ? (uint8_t)(app->recent_count - 1) : 0;
    if(app->recent_top > app->recent_index) app->recent_top = app->recent_index;
}

void fmp_recent_save(FmpApp* app) {
    if(!app->recent) return;
    size_t cap = (size_t)FMP_RECENT_MAX * FMP_RECENT_RECORD_MAX + 1;
    char* buf = fmp_zalloc(cap);
    if(!buf) return;
    size_t used = 0;
    for(uint8_t i = 0; i < app->recent_count; i++) {
        int n = snprintf(
            buf + used,
            cap - used,
            "%lu\t%s\n",
            (unsigned long)app->recent[i].when,
            app->recent[i].path);
        if(!fmp_buf_append(buf, cap, &used, n)) break;
    }
    fmp_write_small_atomic(app, FMP_RECENT_FILE, buf, used);
    free(buf);
}

void fmp_recent_add(FmpApp* app, const char* path) {
    if(!path || !fmp_path_valid(path) || !app->settings.recent) return;
    if(!fmp_recent_ensure(app)) return;
    uint8_t existing = FMP_RECENT_MAX;
    for(uint8_t i = 0; i < app->recent_count; i++)
        if(strcmp(app->recent[i].path, path) == 0) {
            existing = i;
            break;
        }
    uint8_t count = app->recent_count;
    if(existing == FMP_RECENT_MAX) {
        if(count < FMP_RECENT_MAX) app->recent_count++;
    }
    /* Shifting down may never write past the last slot, whether the list was
     * full or the path was already present. */
    if(count > FMP_RECENT_MAX - 1) count = FMP_RECENT_MAX - 1;
    for(uint8_t i = count; i > 0; i--)
        app->recent[i] = app->recent[i - 1];
    fmp_strlcpy(app->recent[0].path, path, sizeof(app->recent[0].path));
    app->recent[0].when = fmp_now();
    fmp_recent_save(app);
}

bool fmp_recent_remove(FmpApp* app, uint8_t index) {
    if(!app->recent || index >= app->recent_count) return false;
    for(uint8_t i = index; i + 1 < app->recent_count; i++)
        app->recent[i] = app->recent[i + 1];
    app->recent_count--;
    if(app->recent_index >= app->recent_count && app->recent_index) app->recent_index--;
    fmp_recent_save(app);
    return true;
}

static const char* const FMP_HISTORY_NAMES[] =
    {"COPY", "MOVE", "RECYCLE", "DELETE", "RESTORE", "RENAME", "NEW", "EDIT", "EMPTY", "OTHER"};

const char* fmp_history_label(uint8_t type) {
    if(type >= sizeof(FMP_HISTORY_NAMES) / sizeof(FMP_HISTORY_NAMES[0])) return "OTHER";
    return FMP_HISTORY_NAMES[type];
}

void fmp_history_load(FmpApp* app) {
    app->history_count = 0;
    app->history_top = 0;
    char buf[768];
    if(!fmp_read_small_file(app, FMP_HISTORY_FILE, buf, sizeof(buf))) return;
    char* save = NULL;
    for(char* line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        unsigned long when = 0, count = 0, type = 0, ok = 0;
        if(sscanf(line, "%lu\t%lu\t%lu\t%lu", &when, &type, &count, &ok) != 4) continue;
        if(type > 9) continue; /* unknown operation kind: damaged line */
        if(app->history_count >= FMP_HISTORY_MAX) break;
        FmpHistoryItem* h = &app->history[app->history_count++];
        h->when = (uint32_t)when;
        h->type = (uint8_t)type;
        h->count = (uint16_t)count;
        h->ok = ok ? 1 : 0;
    }
}

void fmp_history_save(FmpApp* app) {
    char buf[1024];
    size_t used = 0;
    buf[0] = 0;
    for(uint8_t i = 0; i < app->history_count && used + 48 < sizeof(buf); i++) {
        FmpHistoryItem* h = &app->history[i];
        int n = snprintf(
            buf + used,
            sizeof(buf) - used,
            "%lu\t%u\t%u\t%u\n",
            (unsigned long)h->when,
            h->type,
            h->count,
            h->ok);
        if(!fmp_buf_append(buf, sizeof(buf), &used, n)) break;
    }
    fmp_write_small_atomic(app, FMP_HISTORY_FILE, buf, used);
}

void fmp_history_add(FmpApp* app, uint8_t type, uint16_t count, bool ok) {
    if(!app->settings.history) return;
    if(app->history_count >= FMP_HISTORY_MAX) app->history_count = FMP_HISTORY_MAX - 1;
    for(uint8_t i = app->history_count; i > 0; i--)
        app->history[i] = app->history[i - 1];
    app->history[0].when = fmp_now();
    app->history[0].type = type;
    app->history[0].count = count;
    app->history[0].ok = ok ? 1 : 0;
    app->history_count++;
    fmp_history_save(app);
}

uint32_t fmp_now(void) {
    return furi_hal_rtc_get_timestamp();
}

void fmp_feedback(FmpApp* app, bool double_pulse) {
    if(!app || !app->settings.vibro) return;
    notification_message(
        app->notifications, double_pulse ? &sequence_double_vibro : &sequence_single_vibro);
}
