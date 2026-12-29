/*
 * App Grid - the Flipper side: finds the apps on the SD card, remembers pins
 * and recents, and starts the chosen app as this one exits.
 * The grid, renderer and themes also run in the desktop simulator.
 *
 * The grid from the last run is shown straight away. A thread then checks it
 * against the card, and reads only the apps that are new or replaced.
 *
 * A chosen app is queued with the loader together with the grid itself, so that
 * leaving the app comes back here, to the same place.
 *
 * Holding Back opens the settings: the layout and the highlight, kept with the pins.
 */

#include <furi.h>
#include <flipper_application/flipper_application.h>
#include <gui/gui.h>
#include <input/input.h>
#include <loader/firmware_api/firmware_api.h>
#include <loader/loader.h>
#include <storage/storage.h>
#include <toolbox/compress.h>

#include "grid.h"
#include "app_grid_icons.h"

#define APPS         EXT_PATH("apps")
#define INDEX_PATH   APP_DATA_PATH("index.bin")
#define STATE_PATH   APP_DATA_PATH("state.bin")
#define STYLE_SAVED  0x31595453u /* "STY1": the style fields of State are filled in */
#define NAME_STEP_MS 300 /* how often a long name moves on a letter */
#define INDEX_MAGIC  0x33445247u /* "GRD3"; change it when the items or built-in icons do */

typedef struct {
    Grid grid;
    FuriMutex* lock;
    FuriMessageQueue* input;
    ViewPort* view;
    Storage* storage;
    uint16_t found, read; /* progress while the index is rebuilt */
    bool indexing; /* nothing to show yet */
    volatile bool stop;
    uint32_t fingerprint; /* of the listing the grid was made from */
    GridPlace start; /* where to put the highlight, coming back from an app */
    bool name_moves; /* the last frame showed part of a long name */
} App;

/* what an app that ships without an icon reads back as */
static const uint8_t no_icon[20] = {0};

/* Apps that ship without an icon of their own get one of these, drawn as
 * app/icons/<name>.png (see the README there) and built into the app as I_<name>.
 * Name the PNG after the .fap file and add a line here. */
static const struct {
    const char* file;
    const Icon* icon;
} own_icons[] = {
    {"Settings/about.fap", &I_about},
    {"Settings/bt_settings.fap", &I_bt_settings},
    {"Settings/clock_settings.fap", &I_clock_settings},
    {"Settings/desktop_settings.fap", &I_desktop_settings},
    {"Settings/expansion_settings.fap", &I_expansion_settings},
    {"Settings/input_settings.fap", &I_input_settings},
    {"Settings/notification_settings.fap", &I_notification_settings},
    {"Settings/passport.fap", &I_passport},
};

/* 5 x 7 digits and capitals for the monograms: a byte per column, top row in bit 0 */
static const uint8_t glyphs[36][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, {0x00, 0x42, 0x7F, 0x40, 0x00}, {0x42, 0x61, 0x51, 0x49, 0x46},
    {0x21, 0x41, 0x45, 0x4B, 0x31}, {0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03}, {0x36, 0x49, 0x49, 0x49, 0x36},
    {0x06, 0x49, 0x49, 0x29, 0x1E}, {0x7E, 0x11, 0x11, 0x11, 0x7E}, {0x7F, 0x49, 0x49, 0x49, 0x36},
    {0x3E, 0x41, 0x41, 0x41, 0x22}, {0x7F, 0x41, 0x41, 0x22, 0x1C}, {0x7F, 0x49, 0x49, 0x49, 0x41},
    {0x7F, 0x09, 0x09, 0x09, 0x01}, {0x3E, 0x41, 0x49, 0x49, 0x7A}, {0x7F, 0x08, 0x08, 0x08, 0x7F},
    {0x00, 0x41, 0x7F, 0x41, 0x00}, {0x20, 0x40, 0x41, 0x3F, 0x01}, {0x7F, 0x08, 0x14, 0x22, 0x41},
    {0x7F, 0x40, 0x40, 0x40, 0x40}, {0x7F, 0x02, 0x0C, 0x02, 0x7F}, {0x7F, 0x04, 0x08, 0x10, 0x7F},
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, {0x7F, 0x09, 0x09, 0x09, 0x06}, {0x3E, 0x41, 0x51, 0x21, 0x5E},
    {0x7F, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31}, {0x01, 0x01, 0x7F, 0x01, 0x01},
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, {0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x3F, 0x40, 0x38, 0x40, 0x3F},
    {0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07}, {0x61, 0x51, 0x49, 0x45, 0x43},
};

/* For an app with no icon of its own: the first letter or digit of its name, cut
 * out of a rounded tile, so that several such apps can still be told apart */
static void monogram(const char* name, uint8_t icon[20]) {
    memset(icon, 0, 20);
    for(int row = 0; row < 10; row++) {
        for(int col = 0; col < 10; col++) {
            if((row == 0 || row == 9) && (col == 0 || col == 9)) continue;
            icon[row * 2 + col / 8] |= (uint8_t)(1 << (col % 8));
        }
    }
    const uint8_t* glyph = NULL;
    for(const char* p = name; *p && !glyph; p++) {
        char ch = *p >= 'a' && *p <= 'z' ? (char)(*p - 32) : *p;
        if(ch >= '0' && ch <= '9') glyph = glyphs[ch - '0'];
        if(ch >= 'A' && ch <= 'Z') glyph = glyphs[10 + ch - 'A'];
    }
    for(int col = 0; glyph && col < 5; col++) {
        for(int row = 0; row < 7; row++) {
            if(glyph[col] >> row & 1)
                icon[(row + 1) * 2 + (col + 2) / 8] &= (uint8_t) ~(1 << ((col + 2) % 8));
        }
    }
}

/* the app's own icon, else one of ours, else its monogram */
static void icon_for(GridItem* it, const uint8_t* pixels, CompressIcon* decoder) {
    if(memcmp(pixels, no_icon, sizeof(no_icon))) {
        memcpy(it->icon, pixels, sizeof(it->icon));
        return;
    }
    for(size_t i = 0; i < COUNT_OF(own_icons); i++) {
        if(strcmp(own_icons[i].file, it->file)) continue;
        uint8_t* ours;
        compress_icon_decode(decoder, icon_get_frame_data(own_icons[i].icon, 0), &ours);
        memcpy(it->icon, ours, sizeof(it->icon));
        return;
    }
    monogram(it->name, it->icon);
}

/* what is kept between runs: file names, since item numbers change when apps do */
typedef struct {
    char pins[GRID_PINS][GRID_FILE];
    char recent[GRID_RECENTS][GRID_FILE];
    uint32_t layout; /* missing from files written before 1.4 */
    /* missing from files written before 1.7, where style_saved is then not STYLE_SAVED */
    uint32_t style_saved;
    uint8_t mark;
} State;

typedef struct {
    uint32_t magic, fingerprint;
    uint16_t count;
    uint8_t group_count, reserved;
} IndexHeader;

/* ---- finding apps -------------------------------------------------------- */

static uint32_t mix(uint32_t hash, const void* data, size_t len) {
    for(const uint8_t* p = data; len--; p++)
        hash = (hash ^ *p) * 16777619u;
    return hash;
}

typedef struct {
    uint32_t name, type, flags, addr, offset, size, link, info, align, entry_size;
} ElfSection;

/* Reads the manifest out of a .fap in a few large reads. The firmware's own
 * function seeks around for every section in the file, which is several times
 * slower; it is the fallback for anything that looks unusual here. */
static bool manifest_read(File* file, const char* path, FlipperApplicationManifest* manifest) {
    uint8_t head[52];
    uint32_t table_at = 0;
    uint16_t entry_size = 0, count = 0, names_index = 0;
    ElfSection* table = NULL;
    char* names = NULL;
    bool ok = false;
    do {
        if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) break;
        if(storage_file_read(file, head, sizeof(head)) != sizeof(head) ||
           memcmp(head, "\177ELF", 4))
            break;
        memcpy(&table_at, head + 0x20, sizeof(table_at));
        memcpy(&entry_size, head + 0x2E, sizeof(entry_size));
        memcpy(&count, head + 0x30, sizeof(count));
        memcpy(&names_index, head + 0x32, sizeof(names_index));
        if(entry_size != sizeof(ElfSection) || !count || count > 100 || names_index >= count)
            break;

        size_t table_size = count * sizeof(ElfSection);
        table = malloc(table_size);
        if(!storage_file_seek(file, table_at, true) ||
           storage_file_read(file, table, table_size) != table_size)
            break;

        size_t names_size = table[names_index].size;
        if(!names_size || names_size > 4096) break;
        names = malloc(names_size + 1);
        names[names_size] = 0;
        if(!storage_file_seek(file, table[names_index].offset, true) ||
           storage_file_read(file, names, names_size) != names_size) {
            break;
        }

        for(uint16_t i = 0; i < count && !ok; i++) {
            if(table[i].name >= names_size || strcmp(names + table[i].name, ".fapmeta")) continue;
            ok = table[i].size >= sizeof(*manifest) &&
                 storage_file_seek(file, table[i].offset, true) &&
                 storage_file_read(file, manifest, sizeof(*manifest)) == sizeof(*manifest);
            break;
        }
    } while(false);
    free(names);
    free(table);
    storage_file_close(file);
    return ok && flipper_application_manifest_is_valid(manifest) &&
           flipper_application_manifest_is_target_compatible(manifest) &&
           manifest->base.api_version.major == firmware_api_interface->api_version_major;
}

typedef struct {
    App* app;
    Grid* out; /* NULL to only take the fingerprint */
    const Grid* old;
    uint32_t fingerprint;
    File* fap;
    FuriString *path, *name;
    CompressIcon* decoder;
    FlipperApplicationManifest* manifest;
} Walk;

/* Adds one app to the grid, copied from the old one if it is unchanged */
static void walk_app(Walk* w, const char* folder, const char* file, uint32_t size) {
    Grid* out = w->out;
    if(out->count >= out->room || strlen(folder) + 1 + strlen(file) >= GRID_FILE) return;
    GridItem* it = &out->items[out->count];
    memset(it, 0, sizeof(*it));
    strlcpy(it->file, folder, sizeof(it->file));
    strlcat(it->file, "/", sizeof(it->file));
    strlcat(it->file, file, sizeof(it->file));
    it->size = size;

    /* apps in deeper folders go with the top one: Games/Arcade/doom.fap is in Games */
    char group[sizeof(out->groups[0])];
    strlcpy(group, folder, sizeof(group));
    char* slash = strchr(group, '/');
    if(slash) *slash = 0;
    bool listed = out->group_count && !strcmp(out->groups[out->group_count - 1], group);
    if(!listed && out->group_count >= GRID_GROUPS) return;

    const GridItem* same = NULL;
    for(uint16_t i = 0; w->old && !same && i < w->old->count; i++) {
        if(w->old->items[i].size == size && !strcmp(w->old->items[i].file, it->file))
            same = &w->old->items[i];
    }
    if(same) {
        memcpy(it->name, same->name, sizeof(it->name));
        memcpy(it->icon, same->icon, sizeof(it->icon));
    } else {
        uint8_t packed[FAP_MANIFEST_MAX_ICON_SIZE] = {0};
        uint8_t *icon = packed, *pixels;
        furi_string_printf(w->path, APPS "/%s", it->file);
        if(manifest_read(w->fap, furi_string_get_cstr(w->path), w->manifest)) {
            if(w->manifest->has_icon) memcpy(packed, w->manifest->icon, sizeof(packed));
            strlcpy(it->name, w->manifest->name, sizeof(it->name));
        } else if(flipper_application_load_name_and_icon(
                      w->path, w->app->storage, &icon, w->name)) {
            strlcpy(it->name, furi_string_get_cstr(w->name), sizeof(it->name));
        } else {
            return;
        }
        compress_icon_decode(w->decoder, packed, &pixels);
        icon_for(it, pixels, w->decoder);
    }
    if(!listed) strlcpy(out->groups[out->group_count++], group, sizeof(out->groups[0]));
    it->group = (uint8_t)(out->group_count - 1);
    out->count++;
}

/* `folder` is below the apps folder, or empty for the apps folder itself, where
 * loose files are ignored. `deeper` is how many more levels to go down. */
static void walk_folder(Walk* w, const char* folder, int deeper) {
    App* app = w->app;
    FileInfo info;
    char file[64];
    File* dir = storage_file_alloc(app->storage);
    furi_string_printf(w->path, folder[0] ? APPS "/%s" : APPS "%s", folder);
    bool open = storage_dir_open(dir, furi_string_get_cstr(w->path));
    while(open && !app->stop && storage_dir_read(dir, &info, file, sizeof(file))) {
        size_t len = strlen(file);
        if(file[0] == '.') continue;
        if(file_info_is_dir(&info)) {
            char below[GRID_FILE];
            int n = snprintf(below, sizeof(below), "%s%s%s", folder, folder[0] ? "/" : "", file);
            if(deeper && n < (int)sizeof(below)) walk_folder(w, below, deeper - 1);
            continue;
        }
        if(!folder[0] || len < 5 || strcmp(file + len - 4, ".fap")) continue;
        uint32_t seen = mix(mix(w->fingerprint, folder, strlen(folder)), file, len);
        w->fingerprint = mix(seen, &info.size, sizeof(info.size));
        if(!w->out) {
            app->found++;
            continue;
        }
        walk_app(w, folder, file, (uint32_t)info.size);
        if(app->indexing) {
            furi_mutex_acquire(app->lock, FuriWaitForever);
            bool step = !(++app->read % 4); /* drawing slows the reading down */
            furi_mutex_release(app->lock);
            if(step) view_port_update(app->view);
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
}

/* Visits every .fap up to three folders down and returns a fingerprint of the
 * listing (names and sizes). With `out` it also fills in that grid's apps, copying
 * those that are unchanged from `old` and reading the rest. */
static uint32_t walk(App* app, Grid* out, const Grid* old) {
    Walk w = {
        .app = app,
        .out = out,
        .old = old,
        /* another major API changes which apps can run */
        .fingerprint = 2166136261u ^ firmware_api_interface->api_version_major,
        .fap = storage_file_alloc(app->storage),
        .path = furi_string_alloc(),
        .name = furi_string_alloc(),
        .decoder = compress_icon_alloc(64),
        .manifest = malloc(sizeof(FlipperApplicationManifest)),
    };
    walk_folder(&w, "", 3);
    free(w.manifest);
    compress_icon_free(w.decoder);
    furi_string_free(w.name);
    furi_string_free(w.path);
    storage_file_free(w.fap);
    return w.fingerprint;
}

static int compare(const char* a, const char* b) {
    for(;; a++, b++) {
        int ca = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, cb = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if(ca != cb || !ca) return ca - cb;
    }
}

/* folders in alphabetical order, apps by name within each */
static void sort(Grid* g) {
    char names[GRID_GROUPS][sizeof(g->groups[0])];
    memcpy(names, g->groups, sizeof(names));
    for(uint16_t i = 1; i < g->count; i++) {
        GridItem moving = g->items[i];
        uint16_t at = i;
        for(; at; at--) {
            const GridItem* before = &g->items[at - 1];
            int order = compare(names[before->group], names[moving.group]);
            if(order < 0 || (order == 0 && compare(before->name, moving.name) <= 0)) break;
            g->items[at] = *before;
        }
        g->items[at] = moving;
    }
    /* renumber the folders in the order they now appear */
    g->group_count = 0;
    for(uint16_t i = 0; i < g->count; i++) {
        const char* folder = names[g->items[i].group];
        if(!g->group_count || strcmp(g->groups[g->group_count - 1], folder)) {
            strlcpy(g->groups[g->group_count++], folder, sizeof(g->groups[0]));
        }
        g->items[i].group = (uint8_t)(g->group_count - 1);
    }
}

/* ---- files --------------------------------------------------------------- */

static void file_write(
    App* app,
    const char* path,
    const void* a,
    size_t an,
    const void* b,
    size_t bn,
    const void* c,
    size_t cn) {
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, a, an);
        if(bn) storage_file_write(file, b, bn);
        if(cn) storage_file_write(file, c, cn);
    }
    storage_file_close(file);
    storage_file_free(file);
}

/* whether that many apps fit in memory, leaving enough for everything else */
static bool room_for(uint16_t apps) {
    return memmgr_heap_get_max_free_block() >
           apps * (sizeof(GridItem) + sizeof(uint16_t)) + 16 * 1024;
}

static bool index_load(App* app) {
    Grid* g = &app->grid;
    IndexHeader head;
    File* file = storage_file_alloc(app->storage);
    bool ok = false;
    if(storage_file_open(file, INDEX_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(file, &head, sizeof(head)) == sizeof(head) && head.magic == INDEX_MAGIC &&
       head.count <= GRID_MAX && head.group_count <= GRID_GROUPS && room_for(head.count)) {
        size_t groups = head.group_count * sizeof(g->groups[0]),
               items = head.count * sizeof(GridItem);
        grid_make_room(g, head.count);
        ok = storage_file_read(file, g->groups, groups) == groups &&
             (!items || storage_file_read(file, g->items, items) == items);
    }
    storage_file_close(file);
    storage_file_free(file);
    if(ok) {
        g->count = head.count;
        g->group_count = head.group_count;
        app->fingerprint = head.fingerprint;
    }
    return ok;
}

static void index_save(App* app, const Grid* g, uint32_t fingerprint) {
    IndexHeader head = {INDEX_MAGIC, fingerprint, g->count, g->group_count, 0};
    file_write(
        app,
        INDEX_PATH,
        &head,
        sizeof(head),
        g->groups,
        g->group_count * sizeof(g->groups[0]),
        g->items,
        g->count * sizeof(GridItem));
}

static void state_load(App* app) {
    Grid* g = &app->grid;
    State* state = malloc(sizeof(State));
    memset(state, 0, sizeof(State));
    File* file = storage_file_alloc(app->storage);
    bool ok = storage_file_open(file, STATE_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(file, state, sizeof(State)) >= offsetof(State, layout);
    storage_file_close(file);
    storage_file_free(file);
    g->recent_count = 0;
    g->layout = ok && state->layout < GridLayoutCount ? (uint8_t)state->layout : GridLayoutIcons;
    bool styled = ok && state->style_saved == STYLE_SAVED;
    g->mark = styled && state->mark < GridMarkCount ? state->mark : GridMarkFill;
    for(uint16_t i = 0; i < g->count; i++) {
        g->items[i].pinned = 0;
        for(int p = 0; ok && p < GRID_PINS; p++) {
            if(!strncmp(state->pins[p], g->items[i].file, GRID_FILE)) g->items[i].pinned = 1;
        }
    }
    for(int r = 0; ok && r < GRID_RECENTS; r++) {
        for(uint16_t i = 0; state->recent[r][0] && i < g->count; i++) {
            if(!strncmp(state->recent[r], g->items[i].file, GRID_FILE))
                g->recent[g->recent_count++] = i;
        }
    }
    free(state);
}

static void state_save(App* app) {
    const Grid* g = &app->grid;
    State* state = malloc(sizeof(State));
    memset(state, 0, sizeof(State));
    int pins = 0;
    for(uint16_t i = 0; i < g->count && pins < GRID_PINS; i++) {
        if(g->items[i].pinned) memcpy(state->pins[pins++], g->items[i].file, GRID_FILE);
    }
    for(int r = 0; r < g->recent_count; r++)
        memcpy(state->recent[r], g->items[g->recent[r]].file, GRID_FILE);
    state->layout = g->layout;
    state->style_saved = STYLE_SAVED;
    state->mark = g->mark;
    file_write(app, STATE_PATH, state, sizeof(State), NULL, 0, NULL, 0);
    free(state);
}

/* ---- keeping up with the card -------------------------------------------- */

static int32_t check_card(void* ctx) {
    App* app = ctx;
    uint32_t fingerprint = walk(app, NULL, NULL);
    if(app->stop || (!app->indexing && fingerprint == app->fingerprint)) return 0;

    Grid* g = &app->grid;
    GridPlace place;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    grid_remember(g, &place);
    if(!g->cell_count) place = app->start;
    uint16_t room = MIN(app->found, GRID_MAX);
    if(!room_for(room)) {
        /* too many apps to hold both lists: let the old one go and read them all */
        grid_make_room(g, 0);
        app->indexing = true;
        while(room && !room_for(room))
            room--;
    }
    furi_mutex_release(app->lock);

    Grid* fresh = malloc(sizeof(Grid));
    memset(fresh, 0, sizeof(Grid));
    grid_make_room(fresh, room);
    walk(app, fresh, app->indexing ? NULL : g);
    if(!app->stop) {
        sort(fresh);
        index_save(app, fresh, fingerprint);

        furi_mutex_acquire(app->lock, FuriWaitForever);
        if(!app->indexing) grid_remember(g, &place);
        bool settings = g->settings; /* the settings page may be open over the old list */
        uint8_t setting = g->setting;
        grid_make_room(g, 0);
        *g = *fresh;
        fresh->items = NULL;
        fresh->cells = NULL;
        state_load(app);
        g->settings = settings;
        g->setting = setting;
        grid_layout(g);
        grid_return(g, &place);
        app->indexing = false;
        furi_mutex_release(app->lock);
        view_port_update(app->view);
    }
    grid_make_room(fresh, 0);
    free(fresh);
    return 0;
}

/* ---- coming back from an app --------------------------------------------- */

/* longer than it takes the loader to start the grid again with nothing in between */
#define STRAIGHT_BACK_MS 1000
/* so that a very slow card can't keep the grid stepping aside forever */
#define STEP_ASIDE_MAX   8

/* Queues the grid to start again. The argument says when it was queued and where
 * the highlight was: "ticks\ntimes it stepped aside\nrows below the top\nsection\nfile". */
static void queue_return(Loader* loader, const GridPlace* place, uint32_t times) {
    FuriString* path = furi_string_alloc();
    if(loader_get_application_launch_path(loader, path)) {
        FuriString* args = furi_string_alloc_printf(
            "%lu\n%lu\n%u\n%s\n%s",
            furi_get_tick(),
            times,
            place->below_top,
            place->section,
            place->file);
        loader_enqueue_launch(
            loader,
            furi_string_get_cstr(path),
            furi_string_get_cstr(args),
            LoaderDeferredLaunchFlagNone);
        furi_string_free(args);
    }
    furi_string_free(path);
}

/* Reads that argument back. True means to step aside: an app has run since, and it
 * may have queued others (NFC does, to go to MFKey and back) that are now waiting
 * behind the grid. Going to the end of the queue lets them all finish first. */
static bool coming_back(const char* args, GridPlace* place) {
    char* at;
    uint32_t queued = strtoul(args, &at, 10);
    if(*at != '\n') return false;
    uint32_t times = strtoul(at + 1, &at, 10);
    if(*at != '\n') return false;
    place->below_top = (uint8_t)strtoul(at + 1, &at, 10);
    const char* section = *at == '\n' ? at + 1 : NULL;
    const char* file = section ? strchr(section, '\n') : NULL;
    if(!file) return false;
    size_t len = MIN((size_t)(file - section), sizeof(place->section) - 1);
    memcpy(place->section, section, len);
    place->section[len] = 0;
    strlcpy(place->file, file + 1, sizeof(place->file));

    if(furi_get_tick() - queued < furi_ms_to_ticks(STRAIGHT_BACK_MS) || times >= STEP_ASIDE_MAX)
        return false;
    Loader* loader = furi_record_open(RECORD_LOADER);
    queue_return(loader, place, times + 1);
    furi_record_close(RECORD_LOADER);
    return true;
}

/* ---- screen and keys ----------------------------------------------------- */

/* Momentum's API does not export canvas_get_buffer: there, icons are always drawn box by box */
#ifdef FW_ORIGIN_Momentum
#define DIRECT_DRAW 0
#else
#define DIRECT_DRAW 1
#endif

#if DIRECT_DRAW
/* Whether this frame may write icons straight into the screen buffer. Drawing an
 * icon box by box costs a call per lit pixel, which is most of a frame in the
 * busier layouts. The buffer holds 8 rows to a byte, top row in bit 0, a byte per
 * column. A probe at the start of each frame finds where three dots land: as is,
 * or turned half round for the left-handed setting. Anything else (an offset,
 * another layout) keeps the boxes. */
typedef enum {
    DirectOff,
    DirectUpright,
    DirectTurned
} Direct;
static Direct direct;

static void probe(Canvas* canvas) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_dot(canvas, 0, 0);
    canvas_draw_dot(canvas, 0, 1);
    canvas_draw_dot(canvas, 1, 0);
    const uint8_t* buf = canvas_get_buffer(canvas);
    const uint8_t* end = buf + 7 * 128; /* the bottom row of bytes */
    direct = DirectOff;
    if(canvas_width(canvas) == 128 && canvas_height(canvas) == 64 &&
       canvas_get_buffer_size(canvas) >= 128 * 8) {
        if(buf[0] == 0x03 && buf[1] == 0x01 && buf[2] == 0 && buf[128] == 0 && end[127] == 0) {
            direct = DirectUpright;
        } else if(end[127] == 0xC0 && end[126] == 0x80 && end[125] == 0 && buf[0] == 0) {
            direct = DirectTurned;
        }
    }
    canvas_clear(canvas);
}

static bool blit(Canvas* canvas, const uint8_t* icon, int x, int y, int scale, bool white) {
    int height = 10 * scale;
    if(!direct || scale < 1 || scale > 4 || y < 0 || y + height > 64) return false;
    uint8_t* buf = canvas_get_buffer(canvas);
    bool turned = direct == DirectTurned;
    int top = turned ? 64 - y - height : y; /* in the buffer */
    uint64_t fill = (1u << scale) - 1;
    for(int col = 0; col < 10; col++) {
        uint64_t column = 0; /* this column of the icon as it lies in the buffer, enlarged */
        for(int row = 0; row < 10; row++) {
            if(!(icon[row * 2 + col / 8] >> (col % 8) & 1)) continue;
            column |= fill << ((turned ? 9 - row : row) * scale);
        }
        if(!column) continue;
        column <<= top % 8;
        for(int dx = 0; dx < scale; dx++) {
            int px = x + col * scale + dx;
            if(px < 0 || px >= 128) continue;
            if(turned) px = 127 - px;
            uint64_t bits = column;
            for(int page = top / 8; bits && page < 8; page++, bits >>= 8) {
                uint8_t byte = (uint8_t)bits;
                if(white)
                    buf[page * 128 + px] &= (uint8_t)~byte;
                else
                    buf[page * 128 + px] |= byte;
            }
        }
    }
    return true;
}
#endif

static void draw(Canvas* canvas, void* ctx) {
    App* app = ctx;
#if DIRECT_DRAW
    probe(canvas);
#endif
    furi_mutex_acquire(app->lock, FuriWaitForever);
    if(app->indexing) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 24, AlignCenter, AlignCenter, "Reading apps");
        canvas_draw_rframe(canvas, 14, 36, 100, 9, 2);
        if(app->found) canvas_draw_box(canvas, 16, 38, (size_t)(96 * app->read / app->found), 5);
    } else {
        app->name_moves = grid_draw(&app->grid, canvas);
    }
    furi_mutex_release(app->lock);
}

static void on_input(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->input, event, 0);
}

int32_t app_grid_app(void* p) {
    GridPlace start = {0};
    if(p && coming_back(p, &start)) return 0;
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->start = start;
    app->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->view = view_port_alloc();
    view_port_draw_callback_set(app->view, draw, app);
    view_port_input_callback_set(app->view, on_input, app);

#if DIRECT_DRAW
    grid_set_blit(blit);
#endif
    app->indexing = !index_load(app);
    state_load(app); /* with no index yet, the settings all the same */
    if(!app->indexing) {
        grid_layout(&app->grid);
        grid_return(&app->grid, &app->start);
    }
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app->view, GuiLayerFullscreen);
    FuriThread* checker = furi_thread_alloc_ex("AppGridCheck", 4 * 1024, check_card, app);
    furi_thread_start(checker);

    static const GridKey keys[] = {
        [InputKeyUp] = GridUp,
        [InputKeyDown] = GridDown,
        [InputKeyLeft] = GridLeft,
        [InputKeyRight] = GridRight,
        [InputKeyOk] = GridOk,
        [InputKeyBack] = GridBack,
    };
    for(;;) {
        InputEvent event;
        FuriStatus got =
            furi_message_queue_get(app->input, &event, furi_ms_to_ticks(NAME_STEP_MS));
        if(got == FuriStatusErrorTimeout) { /* no key: move a long name on */
            furi_mutex_acquire(app->lock, FuriWaitForever);
            bool moves = app->name_moves && !app->indexing;
            if(moves) app->grid.scroll++;
            furi_mutex_release(app->lock);
            if(moves) view_port_update(app->view);
            continue;
        }
        if(got != FuriStatusOk) break;
        if(event.key >= COUNT_OF(keys)) continue;
        if(event.type != InputTypeShort && event.type != InputTypeLong &&
           event.type != InputTypeRepeat)
            continue;
        GridPress press = event.type == InputTypeShort ? GridShort :
                          event.type == InputTypeLong  ? GridLong :
                                                         GridRepeat;

        furi_mutex_acquire(app->lock, FuriWaitForever);
        app->grid.scroll = 0; /* a long name starts again from its beginning */
        GridResult result = grid_key(&app->grid, keys[event.key], press);
        FuriString* path = NULL;
        GridPlace place;
        if(result == GridLaunch) {
            grid_remember(&app->grid, &place);
            const GridItem* chosen = grid_selected(&app->grid);
            grid_touch(&app->grid, (uint16_t)(chosen - app->grid.items));
            path = furi_string_alloc_printf(APPS "/%s", chosen->file);
        }
        if(result == GridChanged || result == GridLaunch) state_save(app);
        furi_mutex_release(app->lock);
        view_port_update(app->view);

        if(path) {
            /* the loader starts it once this app has gone, and then this one again */
            Loader* loader = furi_record_open(RECORD_LOADER);
            loader_enqueue_launch(
                loader, furi_string_get_cstr(path), NULL, LoaderDeferredLaunchFlagGui);
            queue_return(loader, &place, 0);
            furi_record_close(RECORD_LOADER);
            furi_string_free(path);
        }
        if(result == GridLaunch || result == GridExit) break;
    }

    app->stop = true;
    furi_thread_join(checker);
    furi_thread_free(checker);
    gui_remove_view_port(gui, app->view);
    view_port_free(app->view);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_STORAGE);
    furi_message_queue_free(app->input);
    furi_mutex_free(app->lock);
    grid_make_room(&app->grid, 0);
    free(app);
    return 0;
}
