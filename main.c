/**
 * @file main.c
 * @brief Celebrity, a party word-guessing game for Flipper Zero
 *
 * Builds against any firmware: it uses only the app-facing API, and bundles the
 * few icons it draws. See README.md.
 *
 * Screens are managed by view_dispatcher. Menus use the built-in submenu
 * module; everything else is drawn directly on a View, including the
 * word-wrapped text pages (see celebrity_draw_text_page).
 */

#include <furi.h>
#include <furi_hal_speaker.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
/* The firmware's built-in icon set (assets_icons.h) is not part of the
 * external-app SDK, so the button glyphs the key hints draw are bundled in
 * assets/ instead — that is what lets this app build against any firmware with
 * ufbt, rather than only from inside a firmware checkout. */
#include "celebrity_icons.h"
#include "celebrity_font.h"
#include "text_wrap.h"
#include <storage/storage.h>
#include <flipper_format/flipper_format.h>
#include <toolbox/compress.h>

#include <core/thread.h>

/* fbt hands the manifest's fap_version to the compiler, so the app can name the
 * version it actually is rather than a string someone has to remember to edit.
 * Only a compiler that was not told (someone building main.c by hand) needs the
 * fallback. */
#ifndef FAP_VERSION
#define FAP_VERSION "unknown"
#endif

/* Settings key names for file-based storage */
#define SETTING_SOUNDS "celebrity_sounds"
#define SETTING_CELEBRITY_COUNT "celebrity_count"
#define SETTING_GAME_TIMER "celebrity_timer"
#define SETTING_TEAM_COUNT "celebrity_teams"
/* One line per filter, so this key repeats:
 *
 *     celebrity_filter=Culture,greek,norse,
 *
 * The attribute first, then its values, every field terminated by a comma. That
 * is what keeps "no values" ("Culture,") distinct from "the blank value"
 * ("Culture,,"). Fields can never contain a comma — celebrity_row_split cuts
 * every CSV field at one — so the separator is unambiguous. */
#define SETTING_FILTER "celebrity_filter"
/* Superseded by SETTING_FILTER when a second attribute could be filtered. Read
 * so a choice made before the update survives it, never written. */
#define SETTING_PEOPLE_ATTR "celebrity_attr"
#define SETTING_PEOPLE_VALUES "celebrity_values"
#define SETTING_PEOPLE_VALUE "celebrity_value"

#define TIMER_SECONDS 30

#define XCENTER 64
#define DEFAULT_NUM_CELEBRITIES 40
/* Teams take turns; the pool of names is shared, so the game ends when every
 * name has been guessed rather than when one team's clock runs out. A round is
 * a separate thing: one turn for every team. */
#define DEFAULT_TEAM_COUNT 2
#define TEAM_MAX 4
/* Most people one game can ask for. The settings screen offers 20/40/60,
 * so this is the ceiling the reservoir has to accommodate. */
#define MAX_WORDS 64
/* Bytes per stored name, including the terminator. */
#define NAME_MAX 64
/* Read granularity while streaming the CSV. Independent of file size: the
 * whole point of streaming is that we never hold the file in memory. Each read
 * is a round trip to the storage service, though, so a larger chunk is what
 * keeps a whole-file scan quick: at 128 bytes it took about 1900 reads. */
#define CSV_CHUNK 512

#define SETTINGS_FILE "settings.cfg"
#define CELEBRITIES_FILE "celebrities.csv"
/* The people database again, compressed, carried inside the .fap. An app
 * installed from the app catalogue receives only the .fap — nothing else ever
 * lands on the card — so the full list has to travel with it. This copy is
 * unpacked to the data path on first run by celebrity_install_database(); it is
 * built by tools/pack_database.py, which has to be re-run when
 * data/celebrities.csv changes. */
#define CELEBRITIES_PACKED "celebrities.csv.hs"
/* The window and lookahead the packer compressed with. A stream that refers
 * further back than the decoder's window decodes to *wrong bytes* rather than
 * failing, so this is one setting split across two files: keep it in step with
 * tools/pack_database.py. */
#define CELEBRITIES_PACKED_WINDOW 13 /* 8 KiB of window */
#define CELEBRITIES_PACKED_LOOKAHEAD 4
/* Compressed bytes read at a time, and plain bytes written at a time. */
#define CELEBRITIES_PACKED_CHUNK 512

#define TAG "Celebrity"
/* App UI strings, in Flipper Format:
 *
 *     Filetype: Celebrity Strings
 *     Version: 1
 *     Title: * Celebrity *
 *     HowToPlay: First paragraph.\n\nSecond paragraph.
 *
 * Flipper Format values are single-line (the reader stops at the newline), so
 * line breaks are stored as "\n" and expanded on load.
 *
 * This lives in assets/ and so ships with the app — it is a developer artifact,
 * edited in the source tree and reinstalled by rebuilding. The people database,
 * by contrast, is end-user data and lives in APP_DATA_PATH. */
#define STRINGS_FILE "strings.txt"
/* Shown when the file is missing or lacks a key. Deliberately not a usable
 * fallback, so a missing string is obvious rather than masked. */
#define STRINGS_FAILED "Failed to load strings file."

/* The CSV is: Name, <attributes...>, Description. The attribute *names* are
 * read from the header row, so nothing about them is hardcoded — adding a
 * ninth attribute needs no code change.
 *
 * A row is buffered whole (rows average 140 bytes, longest is 183) because
 * filtering needs to reach whichever attribute column is selected. */
#define ROW_MAX 256
/* Attribute columns we can hold. The shipped database uses all eight, so this
 * count is deliberately above the file's: a column added to the CSV — a
 * "who chose this one" column, say — must show up in the picker rather than
 * being dropped off the end in silence. */
#define ATTR_MAX 12
/* Both fields leave room for a column added later: the shipped database's
 * longest attribute name and longest value are 13. A name longer than
 * ATTR_NAME_LEN - 1 is truncated; a value longer than VALUE_LEN - 1 is left out
 * of the picker, because a stored value has to equal a whole cell to match. */
#define ATTR_NAME_LEN 32
#define ATTR_VALUES_MAX 128 /* values held for the attribute being picked */
#define VALUE_LEN 32
/* How many values of one attribute can be selected at once. Raising it raises
 * the RAM this costs — FILTERS_MAX filters of FILTER_VALUES_MAX values — and the
 * length of the line a saved filter occupies. */
#define FILTER_VALUES_MAX 16
/* At most one filter per attribute, so this is also the ceiling on how many
 * attributes can be constrained at once. */
#define FILTERS_MAX ATTR_MAX

/* One filter: an attribute, and the values of it that count. Several filters are
 * ANDed; the values inside one are ORed. */
typedef struct {
    char attr[ATTR_NAME_LEN];
    char values[FILTER_VALUES_MAX][VALUE_LEN];
    uint8_t value_count;
} CelebrityFilter;

/* Default celebrities list */
static const char* DEFAULT_CELEBRITIES[] = {
    "Albert Einstein", "Marilyn Monroe", "Elvis Presley", "Michael Jackson",
    "Leonardo da Vinci", "Cleopatra", "William Shakespeare", "Napoleon Bonaparte",
    "Abraham Lincoln", "Martin Luther King Jr.", "Mahatma Gandhi", "Muhammad Ali",
    "Steve Jobs", "Bill Gates", "Oprah Winfrey", "Barack Obama",
    "Vladimir Putin", "Donald Trump", "Joe Biden", "Angela Merkel",
    "Taylor Swift", "Beyoncé", "Madonna", "Lady Gaga",
    "Brad Pitt", "Angelina Jolie", "Tom Cruise", "Johnny Depp",
    "Leonardo DiCaprio", "Jennifer Lawrence", "Emma Watson", "Daniel Radcliffe",
    "Robert Downey Jr.", "Chris Evans", "Scarlett Johansson", "Tom Holland",
    "Harry Potter", "Sherlock Holmes", "James Bond", "Batman",
    "Superman", "Spider-Man", "Wonder Woman", "Captain America",
    "Iron Man", "Thor", "Hulk", "Black Widow",
};

typedef enum {
    StateTitle,
    StateSettings,
    StatePeopleAttr, /* attribute picker, reached from Settings */
    StatePeopleValue, /* value picker, reached from the attribute picker */
    StateHowToPlay,
    StateAbout,
    StateGameActive,
    StateGamePaused,
    StatePausedDesc, /* pause-screen cheat: who is this? */
    StateTeamHandover, /* one team's clock ran out; hand over to the next */
    StateError,
    StateGameOver,
} CelebrityState;

typedef struct {
    Gui* gui;
    FuriThread* game_thread;

    /* Game state */
    CelebrityState state;
    bool sounds_enabled;
    uint8_t num_celebrities;
    uint8_t team_count; /* how many teams are playing */
    uint8_t current_team;
    uint32_t game_timer_seconds;
    bool running;

    /* Set when the last name is guessed; the timer thread plays the fanfare
     * once the game-over screen is up, rather than holding up the redraw. */
    bool game_over_sound_pending;

    uint8_t word_index;
    uint8_t team_score[TEAM_MAX]; /* one score per team */
    /* How many rounds have been played, a round being one turn for every team.
     * Counted and shown, and nothing else depends on it: the rules are the
     * players' business, not the app's. */
    uint8_t round;
    bool in_pool[MAX_WORDS];
    bool used[MAX_WORDS];
    uint32_t timer_remaining;
    uint32_t last_tick;
    char error_message[64];

    /* Pause-screen cheat: how many wrapped lines to scroll past, and how many
     * the text wraps to in total (measured during the draw, so scrolling can be
     * clamped to the end). */
    int8_t page_scroll;
    int8_t page_lines;

    /* The filter: one entry per attribute in use, ANDed; see the people filter
     * section for what an entry means. No entries at all is "All".
     *
     * Attributes and values are stored by name rather than column or list
     * index: a name is the stable identity (it comes from the CSV header), and
     * an index would silently point at something else the moment the file was
     * edited. A value that is the empty string means the attribute is blank,
     * which is how the "(none)" row is held. */
    CelebrityFilter filters[FILTERS_MAX];
    uint8_t filter_count;

    /* Which attribute's values the picker is showing. Not part of the filter and
     * not saved — it is where you are, not what is selected. */
    char filter_attr[ATTR_NAME_LEN];

    /* How many people the filter accepts, cached. The answer costs a read of the
     * whole CSV, and the filter changes far less often than the Count row is
     * redrawn, so it is remembered until the filter does change. Not known at
     * all until something asks. */
    uint32_t names_available;
    bool names_available_valid;

    /* GUI modules */
    Submenu* title_menu;
    Submenu* settings_menu;
    Submenu* people_menu;

    /* View dispatcher for screen management */
    ViewDispatcher* view_dispatcher;
    View* game_view;
} CelebrityApp;

/* Split the buffer at the end of the current line, returning where the next one
 * starts, or NULL if this was the last. Written by hand rather than with
 * strtok: official firmware withholds strtok *and* strtok_r from the app API,
 * and a .fap that calls a withheld function is refused when it loads. Any
 * combination of line breaks ends a line, so \r\n, \r and \n all work. */
static char* celebrity_next_line(char* line) {
    char* p = line;
    while(*p && *p != '\r' && *p != '\n') p++;
    if(*p == '\0') return NULL; /* the last line: nothing follows it */
    *p = '\0';                  /* terminate this one */
    do {
        p++;
    } while(*p == '\r' || *p == '\n');
    return *p ? p : NULL;
}

/* Read side of the stream decoder: hand it the next bytes of the packed file. */
typedef struct {
    File* file;
} CelebrityPackedReader;

static int32_t celebrity_packed_read_cb(void* context, uint8_t* buffer, size_t size) {
    CelebrityPackedReader* reader = context;
    return (int32_t)storage_file_read(reader->file, buffer, size);
}

/* Unpack the bundled database onto the card, once, when there is none there yet.
 *
 * The list is end-user data, so it belongs on the card where it can be edited —
 * but a .fap installed from the app catalogue arrives on its own, with nothing
 * else, so a compressed copy rides inside it and is unpacked here. A database
 * already present is the user's own and is never touched; deleting it and
 * relaunching restores this copy.
 *
 * The stream is inflated in chunks, so the 244 KB of plain CSV never has to fit
 * in RAM. */
static void celebrity_install_database(void) {
    static uint8_t plain[CELEBRITIES_PACKED_CHUNK];

    Storage* storage = furi_record_open(RECORD_STORAGE);

    File* probe = storage_file_alloc(storage);
    bool have_database = storage_file_open(
        probe, APP_DATA_PATH(CELEBRITIES_FILE), FSAM_READ, FSOM_OPEN_EXISTING);
    storage_file_close(probe);
    storage_file_free(probe);

    if(!have_database) {
        do {
            File* packed = storage_file_alloc(storage);
            if(!storage_file_open(
                   packed, APP_ASSETS_PATH(CELEBRITIES_PACKED), FSAM_READ, FSOM_OPEN_EXISTING)) {
                storage_file_free(packed);
                break;
            }

            /* The packed file opens with a little-endian length. Knowing it is
             * what lets the final read ask for exactly the bytes that remain: a
             * chunk that comes up short is how the decoder reports failure, so
             * over-asking at the end would look like one. */
            uint8_t size_field[4] = {0};
            size_t plain_size = 0;
            if(storage_file_read(packed, size_field, sizeof(size_field)) == sizeof(size_field)) {
                plain_size = (size_t)size_field[0] | ((size_t)size_field[1] << 8) |
                             ((size_t)size_field[2] << 16) | ((size_t)size_field[3] << 24);
            }

            if(plain_size == 0 || !storage_file_seek(packed, sizeof(size_field), true)) {
                storage_file_close(packed);
                storage_file_free(packed);
                break;
            }

            CelebrityPackedReader reader = {.file = packed};
            CompressConfigHeatshrink config = {
                .window_sz2 = CELEBRITIES_PACKED_WINDOW,
                .lookahead_sz2 = CELEBRITIES_PACKED_LOOKAHEAD,
                .input_buffer_sz = CELEBRITIES_PACKED_CHUNK,
            };
            CompressStreamDecoder* decoder = compress_stream_decoder_alloc(
                CompressTypeHeatshrink, &config, celebrity_packed_read_cb, &reader);

            File* database = storage_file_alloc(storage);
            bool wrote = decoder != NULL && storage_file_open(
                                                database,
                                                APP_DATA_PATH(CELEBRITIES_FILE),
                                                FSAM_WRITE,
                                                FSOM_CREATE_ALWAYS);

            size_t done = 0;
            while(wrote && done < plain_size) {
                size_t want = plain_size - done;
                if(want > sizeof(plain)) want = sizeof(plain);
                wrote = compress_stream_decoder_read(decoder, plain, want) &&
                        storage_file_write(database, plain, want) == want;
                done += want;
            }

            storage_file_close(database);
            if(!wrote) {
                /* Half a database would be worse than none: the sampler would
                 * read it as a short list. Drop it and fall back to the names
                 * compiled in. */
                storage_common_remove(storage, APP_DATA_PATH(CELEBRITIES_FILE));
                FURI_LOG_W(TAG, "could not unpack the bundled database");
            }

            storage_file_free(database);
            if(decoder) compress_stream_decoder_free(decoder);
            storage_file_close(packed);
            storage_file_free(packed);
        } while(false);
    }

    furi_record_close(RECORD_STORAGE);
}

/* --- The people filter ------------------------------------------------------
 *
 * A filter is one attribute and the values of it that count as a match. Its
 * values are ORed — a row is eligible if the cell equals any of them — and
 * several filters are ANDed, so a row has to satisfy every filter.
 *
 * A filter with no values is not a filter at all, and is dropped rather than
 * kept empty. That is what makes "nothing ticked" mean "this attribute is not
 * being constrained", and it is why the attribute list can show a tick for the
 * attributes in use and nothing at all for the rest. */

static const CelebrityFilter* celebrity_filter_find(const CelebrityApp* app, const char* attr) {
    for(uint8_t i = 0; i < app->filter_count; i++) {
        if(strcmp(app->filters[i].attr, attr) == 0) return &app->filters[i];
    }
    return NULL;
}

static bool celebrity_filter_group_has(const CelebrityFilter* group, const char* value) {
    if(!group) return false;
    for(uint8_t i = 0; i < group->value_count; i++) {
        if(strcmp(group->values[i], value) == 0) return true;
    }
    return false;
}

/* The filter for an attribute, created empty if there is none yet. NULL when
 * there is no room for another, which needs the attribute to be one the file
 * does not already have a filter for — see FILTERS_MAX. */
static CelebrityFilter* celebrity_filter_touch(CelebrityApp* app, const char* attr) {
    for(uint8_t i = 0; i < app->filter_count; i++) {
        if(strcmp(app->filters[i].attr, attr) == 0) return &app->filters[i];
    }
    if(app->filter_count >= FILTERS_MAX) return NULL;

    CelebrityFilter* filter = &app->filters[app->filter_count++];
    memset(filter, 0, sizeof(*filter));
    strncpy(filter->attr, attr, ATTR_NAME_LEN - 1);
    return filter;
}

/* Select one more value for an attribute. False only when that attribute's
 * filter is full, or there is no room for another filter — the one case a caller
 * has to say something about. */
static bool celebrity_filter_add(CelebrityApp* app, const char* attr, const char* value) {
    if(strlen(attr) >= ATTR_NAME_LEN) return false;
    if(strlen(value) >= VALUE_LEN) return false; /* too long to be a file value */

    const CelebrityFilter* existing = celebrity_filter_find(app, attr);
    if(celebrity_filter_group_has(existing, value)) return true;
    if(existing && existing->value_count >= FILTER_VALUES_MAX) return false;

    CelebrityFilter* filter = celebrity_filter_touch(app, attr);
    if(!filter) return false;

    strncpy(filter->values[filter->value_count], value, VALUE_LEN - 1);
    filter->values[filter->value_count][VALUE_LEN - 1] = '\0';
    filter->value_count++;
    return true;
}

/* Untick a value. The filter stops existing when its last value goes, so an
 * attribute with nothing selected leaves no trace in the filter. */
static void celebrity_filter_remove(CelebrityApp* app, const char* attr, const char* value) {
    for(uint8_t i = 0; i < app->filter_count; i++) {
        CelebrityFilter* filter = &app->filters[i];
        if(strcmp(filter->attr, attr) != 0) continue;

        for(uint8_t v = 0; v < filter->value_count; v++) {
            if(strcmp(filter->values[v], value) != 0) continue;
            /* Values are a set — nothing reads them in order — so fill the hole
             * from the end rather than shifting the tail down. */
            filter->value_count--;
            memcpy(filter->values[v], filter->values[filter->value_count], VALUE_LEN);
            if(filter->value_count == 0) {
                app->filter_count--;
                *filter = app->filters[app->filter_count];
            }
            return;
        }
        return;
    }
}

static void celebrity_filters_clear(CelebrityApp* app) {
    app->filter_count = 0;
}

/* Read one stored line — the attribute, then its values, every field terminated
 * by a comma:
 *
 *     Culture,greek,norse,
 *
 * so "Culture," carries no values and reads back as no filter, while
 * "Culture,," is the single blank value. Values and attribute names can never
 * contain a comma: every CSV field is cut at one. */
static void celebrity_filter_parse_line(CelebrityApp* app, const char* text) {
    char attr[ATTR_NAME_LEN];
    size_t n = 0;
    while(*text && *text != ',' && n < ATTR_NAME_LEN - 1) attr[n++] = *text++;
    attr[n] = '\0';
    while(*text && *text != ',') text++; /* an over-long name is stepped over */
    if(*text == ',') text++;
    if(attr[0] == '\0') return;

    while(*text) {
        char value[VALUE_LEN];
        size_t m = 0;
        while(*text && *text != ',' && m < VALUE_LEN - 1) value[m++] = *text++;
        value[m] = '\0';
        while(*text && *text != ',') text++;
        if(*text == ',') text++;
        celebrity_filter_add(app, attr, value);
    }
}

/* Write one filter in that form. Returns the length written, so a caller can
 * carry on appending after it. */
static size_t
    celebrity_filter_serialize_line(const CelebrityFilter* filter, char* out, size_t out_size) {
    size_t n = (size_t)snprintf(out, out_size, "%s,", filter->attr);
    for(uint8_t i = 0; i < filter->value_count && n < out_size; i++) {
        n += (size_t)snprintf(out + n, out_size - n, "%s,", filter->values[i]);
    }
    if(n >= out_size) n = out_size - 1;
    out[n] = '\0';
    return n;
}

static void celebrity_settings_load(CelebrityApp* app) {
    app->sounds_enabled = true;
    app->num_celebrities = DEFAULT_NUM_CELEBRITIES;
    app->game_timer_seconds = TIMER_SECONDS;
    app->filter_attr[0] = '\0'; /* no attribute open */
    celebrity_filters_clear(app);

    /* Settings written before several attributes could be filtered: an attribute
     * under one key and a single value under another. Collected here and turned
     * into one filter at the end, so an existing choice survives the update
     * instead of quietly resetting to All. */
    char legacy_attr[ATTR_NAME_LEN];
    char legacy_value[VALUE_LEN];
    legacy_attr[0] = '\0';
    legacy_value[0] = '\0';

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(
            file, APP_DATA_PATH(SETTINGS_FILE), FSAM_READ, FSOM_OPEN_EXISTING)) {
        /* Sized from the file rather than a fixed ceiling: how many filters are
         * saved decides how long it is, and a buffer big enough for the worst
         * case would be most of the app's stack. */
        size_t size = storage_file_size(file);
        char* buf = (size > 0) ? malloc(size + 1) : NULL;
        if(buf) {
            size_t read = storage_file_read(file, buf, size);
            buf[read] = '\0';

            char* line = buf;
            while(line && *line) {
                /* Terminate this line before parsing it, so a value can never
                 * run on into the next line. */
                char* next = celebrity_next_line(line);
                char* eq = strchr(line, '=');

                if(eq) {
                    char* key = line;
                    *eq = '\0';
                    char* val = eq + 1;

                    if(strcmp(key, SETTING_SOUNDS) == 0) {
                        app->sounds_enabled = strcmp(val, "true") == 0;
                    } else if(strcmp(key, SETTING_CELEBRITY_COUNT) == 0) {
                        /* The file is text a user can edit. An out-of-range
                         * value falls back to the default rather than becoming
                         * a count the game cannot honour: a count of 0 would
                         * start a round with no names at all. */
                        int count = atoi(val);
                        if(count >= 1 && count <= MAX_WORDS) {
                            app->num_celebrities = (uint8_t)count;
                        }
                    } else if(strcmp(key, SETTING_GAME_TIMER) == 0) {
                        int timer = atoi(val);
                        if(timer >= 1 && timer <= 3600) {
                            app->game_timer_seconds = (uint32_t)timer;
                        }
                    } else if(strcmp(key, SETTING_TEAM_COUNT) == 0) {
                        int teams = atoi(val);
                        if(teams >= 1 && teams <= TEAM_MAX) app->team_count = (uint8_t)teams;
                    } else if(strcmp(key, SETTING_FILTER) == 0) {
                        /* One line per filter, so the key repeats. */
                        celebrity_filter_parse_line(app, val);
                    } else if(strcmp(key, SETTING_PEOPLE_ATTR) == 0) {
                        strncpy(legacy_attr, val, ATTR_NAME_LEN - 1);
                        legacy_attr[ATTR_NAME_LEN - 1] = '\0';
                    } else if(strcmp(key, SETTING_PEOPLE_VALUES) == 0) {
                        /* The list key of the one-attribute version. */
                        strncpy(legacy_value, val, VALUE_LEN - 1);
                        legacy_value[VALUE_LEN - 1] = '\0';
                    } else if(strcmp(key, SETTING_PEOPLE_VALUE) == 0) {
                        strncpy(legacy_value, val, VALUE_LEN - 1);
                        legacy_value[VALUE_LEN - 1] = '\0';
                    }
                }

                line = next;
            }
            free(buf);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    if(app->filter_count == 0 && legacy_attr[0]) {
        celebrity_filter_add(app, legacy_attr, legacy_value);
    }
}

static void celebrity_settings_save(CelebrityApp* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(
            file, APP_DATA_PATH(SETTINGS_FILE), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char line[ATTR_NAME_LEN + FILTER_VALUES_MAX * VALUE_LEN + 32];

        /* The scalars first, then one line per filter — the filter key repeats,
         * since how many there are is not fixed. Each line is written as it is
         * built so the whole file never has to sit in a buffer. */
        int n = snprintf(line, sizeof(line), "%s=%s\n%s=%d\n%s=%d\n%s=%lu\n",
            SETTING_SOUNDS, app->sounds_enabled ? "true" : "false",
            SETTING_CELEBRITY_COUNT, app->num_celebrities,
            SETTING_TEAM_COUNT, app->team_count,
            SETTING_GAME_TIMER, app->game_timer_seconds);
        storage_file_write(file, line, (size_t)n);

        for(uint8_t i = 0; i < app->filter_count; i++) {
            size_t used = (size_t)snprintf(line, sizeof(line), "%s=", SETTING_FILTER);
            used += celebrity_filter_serialize_line(&app->filters[i], line + used, sizeof(line) - used);
            line[used++] = '\n';
            storage_file_write(file, line, used);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

/* The reservoir: at most MAX_WORDS names, no matter how big the CSV is. */
static char celebrity_storage[MAX_WORDS][NAME_MAX];
static const char* celebrities[MAX_WORDS];
static uint8_t num_words = 0;

/* Text for whichever wrapped page is on screen: the pause cheat, How to play,
 * or About. A ceiling, not a reservation: only the bytes the text needs are
 * used. Sized from the cheat's worst case — a name (63 bytes), the description,
 * and all ATTR_MAX attributes' labelled values — with room for a hand-edited
 * page of help text. */
#define PAGE_TEXT_MAX 1536
static char page_text[PAGE_TEXT_MAX];

/* The title menu's header text. The submenu centres the header on one line and
 * clips anything wider, so this is generous rather than exact. */
#define TITLE_MAX 32


/* Page text layout. Baselines, not tops — FontSecondary rises 7px above its
 * baseline, so the first one has to clear that. The key hints sit at y=54,
 * which leaves room for four lines. */
#define PAGE_FIRST_BASELINE 10
#define PAGE_LINE_STEP 11
#define PAGE_LAST_BASELINE 43
#define PAGE_VISIBLE_LINES 4

static void celebrity_store_name(uint8_t slot, const char* name) {
    strncpy(celebrity_storage[slot], name, NAME_MAX - 1);
    celebrity_storage[slot][NAME_MAX - 1] = '\0';
}

/* One CSV row, split in place on commas. field[0] is the name, the middle
 * fields are the attributes, and the last field is the description. */
typedef struct {
    char buf[ROW_MAX];
    char* field[ATTR_MAX + 2];
    uint8_t count;
} CelebrityRow;

static void celebrity_row_split(CelebrityRow* row) {
    row->count = 0;
    char* p = row->buf;
    if(*p == '\0') return;

    row->field[row->count++] = p;
    for(; *p && row->count < COUNT_OF(row->field); p++) {
        if(*p == ',') {
            *p = '\0';
            row->field[row->count++] = p + 1;
        }
    }
}

/* Resolve each filter's attribute to a column in the header row.
 *
 * A filter whose attribute is not in the file resolves to -1 and is then
 * ignored rather than matching nothing: editing the CSV should make a filter
 * stop applying, not make the game hand out no names at all. */
static void celebrity_filter_resolve_cols(
    const CelebrityApp* app,
    const CelebrityRow* header,
    int8_t* cols) {
    for(uint8_t f = 0; f < app->filter_count; f++) {
        cols[f] = -1;
        for(uint8_t i = 1; i + 1 < header->count; i++) {
            if(strcmp(header->field[i], app->filters[f].attr) == 0) {
                cols[f] = (int8_t)i;
                break;
            }
        }
    }
}

/* Does a row pass the people filter?
 *
 * Every filter has to pass (ANDed), and within one filter the cell has to equal
 * any one of its values (ORed) — so ticking two values widens the set, and
 * constraining a second attribute narrows it. A cell that is blank passes only
 * if blank was chosen. A row too short to reach the column counts as blank
 * rather than as a non-match.
 *
 * A function of its own because this is the rule the whole feature hangs on: it
 * is what the picked values mean, and the only part of the picker worth testing
 * on its own. */
static bool celebrity_row_matches_filter(
    const CelebrityApp* app,
    const int8_t* cols,
    const CelebrityRow* row) {
    for(uint8_t f = 0; f < app->filter_count; f++) {
        /* A filter with no values cannot exist — unticking the last value
         * removes it — but treating one as "no constraint" costs nothing and
         * means a corrupt settings file cannot empty the game. */
        if(cols[f] < 0 || app->filters[f].value_count == 0) continue;

        const char* cell = "";
        if((uint8_t)cols[f] < row->count) cell = row->field[cols[f]];

        bool eligible = false;
        for(uint8_t v = 0; v < app->filters[f].value_count; v++) {
            if(strcmp(cell, app->filters[f].values[v]) == 0) {
                eligible = true;
                break;
            }
        }
        if(!eligible) return false;
    }
    return true;
}

/* Return false to stop the walk early. */
typedef bool (*CelebrityRowFn)(CelebrityRow* row, void* ctx);

/* Walk the CSV, handing each row (header included) to `fn`.
 *
 * A row is buffered whole because the filter may target any attribute column.
 * Rows longer than ROW_MAX lose their tail — that is the description, which is
 * always last, so filtering is unaffected. */
static void celebrity_for_each_row(CelebrityRowFn fn, void* ctx) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);

    if(storage_file_open(file, APP_DATA_PATH(CELEBRITIES_FILE), FSAM_READ, FSOM_OPEN_EXISTING)) {
        char chunk[CSV_CHUNK];
        CelebrityRow row;
        size_t len = 0;
        bool stop = false;

        while(!stop) {
            size_t got = storage_file_read(file, chunk, sizeof(chunk));
            if(got == 0) break;

            for(size_t i = 0; i < got; i++) {
                char c = chunk[i];

                if(c == '\n') {
                    row.buf[len] = '\0';
                    celebrity_row_split(&row);
                    if(row.count > 0 && !fn(&row, ctx)) {
                        stop = true;
                        break;
                    }
                    len = 0;
                    continue;
                }
                if(c == '\r') continue; /* tolerate CRLF endings */

                if(len < ROW_MAX - 1) row.buf[len++] = c;
            }
        }

        /* a final row with no trailing newline */
        if(!stop && len > 0) {
            row.buf[len] = '\0';
            celebrity_row_split(&row);
            if(row.count > 0) fn(&row, ctx);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

/* Attribute names come from the header row. */
static char attr_name[ATTR_MAX][ATTR_NAME_LEN];
static uint8_t attr_count = 0;

/* Values of the attribute currently being picked. Only one attribute's values
 * are ever needed at a time, so this is a single list rather than one per
 * attribute — which keeps the RAM cost flat however large the vocabulary grows.
 * Costs ATTR_VALUES_MAX * VALUE_LEN bytes. */
static char attr_values[ATTR_VALUES_MAX][VALUE_LEN];
static uint8_t attr_value_count = 0;

static void celebrity_add_attr_value(const char* value) {
    size_t len = strlen(value);
    /* A value longer than the stored form cannot be offered: matching compares
     * the whole cell, so a truncated value would match nothing. */
    if(len >= VALUE_LEN) return;
    /* An empty value is kept. A blank cell is a value like any other — in this
     * data it is often the most common one — and it is what the picker shows as
     * "(none)", so dropping it here would make "only people with nothing
     * recorded here" impossible to ask for. */

    for(uint8_t i = 0; i < attr_value_count; i++) {
        if(strcmp(attr_values[i], value) == 0) return;
    }
    if(attr_value_count >= ATTR_VALUES_MAX) return;

    strncpy(attr_values[attr_value_count], value, VALUE_LEN - 1);
    attr_values[attr_value_count][VALUE_LEN - 1] = '\0';
    attr_value_count++;
}

/* Pass 1: the header row names the attributes. Stops after that row, so this
 * reads a single chunk rather than the whole file. */
static bool celebrity_header_row(CelebrityRow* row, void* ctx) {
    UNUSED(ctx);

    attr_count = 0;
    for(uint8_t i = 1; i + 1 < row->count && attr_count < ATTR_MAX; i++) {
        strncpy(attr_name[attr_count], row->field[i], ATTR_NAME_LEN - 1);
        attr_name[attr_count][ATTR_NAME_LEN - 1] = '\0';
        attr_count++;
    }
    return false; /* header read; stop */
}

static void celebrity_scan_attributes(void) {
    attr_count = 0;
    celebrity_for_each_row(celebrity_header_row, NULL);
}

/* Pass 2: collect the distinct values one attribute actually uses. */
typedef struct {
    bool header_done;
    const char* attr; /* attribute name */
    int8_t attr_col;
} CelebrityValueCtx;

static bool celebrity_value_row(CelebrityRow* row, void* ctx_) {
    CelebrityValueCtx* ctx = ctx_;

    if(!ctx->header_done) {
        ctx->header_done = true;
        ctx->attr_col = -1;
        for(uint8_t i = 1; i + 1 < row->count; i++) {
            if(strcmp(row->field[i], ctx->attr) == 0) {
                ctx->attr_col = (int8_t)i;
                break;
            }
        }
        return true; /* header */
    }

    if(ctx->attr_col >= 0) {
        /* A row that stops before this column has it blank, same as an empty
         * cell, so both count towards the "(none)" value. */
        const char* value = "";
        if((uint8_t)ctx->attr_col < row->count) value = row->field[ctx->attr_col];
        celebrity_add_attr_value(value);
    }
    return true;
}

static void celebrity_scan_values(const char* attr) {
    attr_value_count = 0;
    CelebrityValueCtx ctx = {.header_done = false, .attr = attr, .attr_col = -1};
    celebrity_for_each_row(celebrity_value_row, &ctx);
}

/* The pause-screen cheat looks one person up on demand: a file read, but no
 * RAM — keeping this for a whole round would be ~8 KB. `out` must already hold
 * whatever prefix the caller wants. */
static void celebrity_append(char* out, size_t out_size, const char* text) {
    size_t used = strlen(out);
    if(used >= out_size - 1) return;
    strncpy(out + used, text, out_size - used - 1);
    out[out_size - 1] = '\0';
}

/* Put this build's version where the text asks for it with "{VERSION}".
 *
 * fbt passes the manifest's fap_version to the compiler as FAP_VERSION, so the
 * About screen names the version the .fap actually is, and there is nothing to
 * keep in step by hand. "{VERSION}" is longer than a plain version number, so in
 * practice the text only shrinks — but a longer one ("1.1.0-rc1") is not
 * impossible, so the check below is what rules out an overrun. Text that would
 * not fit is left as it is rather than silently truncated. */
static void celebrity_substitute_version(char* text, size_t size) {
    static const char token[] = "{VERSION}";
    const size_t token_len = sizeof(token) - 1;
    const size_t version_len = strlen(FAP_VERSION);

    for(char* at = strstr(text, token); at != NULL; at = strstr(at + version_len, token)) {
        const size_t tail = strlen(at + token_len) + 1; /* the terminator too */
        if((size_t)(at - text) + version_len + tail > size) return;
        memmove(at + version_len, at + token_len, tail);
        memcpy(at, FAP_VERSION, version_len);
    }
}

/* Read one UI string from the strings file, expanding "\n" into real line breaks
 * and "{VERSION}" into this build's version. Returns false if the file or key is
 * missing, so the caller can report it — there is no compiled-in copy to fall
 * back on, deliberately, so a missing string is visible rather than masked by
 * text that would drift from the file.
 *
 * The value must be written as "Key: value" with exactly one space: the firmware
 * skips the colon plus one byte, so "Key:value" loses its first character. */
static bool celebrity_load_string(const char* key, char* out, size_t out_size) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* ff = flipper_format_file_alloc(storage);
    bool found = false;

    if(flipper_format_file_open_existing(ff, APP_ASSETS_PATH(STRINGS_FILE))) {
        FuriString* value = furi_string_alloc();
        flipper_format_rewind(ff);
        if(flipper_format_read_string(ff, key, value)) {
            const char* s = furi_string_get_cstr(value);
            size_t n = 0;
            while(*s && n < out_size - 1) {
                if(s[0] == '\\' && s[1] == 'n') {
                    out[n++] = '\n';
                    s += 2;
                } else {
                    out[n++] = *s++;
                }
            }
            out[n] = '\0';
            celebrity_substitute_version(out, out_size);
            found = true;
        }
        furi_string_free(value);
        flipper_format_file_close(ff);
    }
    flipper_format_free(ff);
    furi_record_close(RECORD_STORAGE);
    return found;
}

typedef struct {
    const char* name;
    char* out;
    size_t out_size;
    bool header_done;
    char header[ATTR_MAX][ATTR_NAME_LEN];
    uint8_t header_count;
    bool found;
} CelebrityDescCtx;

static bool celebrity_desc_row(CelebrityRow* row, void* ctx_) {
    CelebrityDescCtx* ctx = ctx_;

    if(!ctx->header_done) {
        /* Keep the header so the attributes below can be labelled. */
        ctx->header_done = true;
        ctx->header_count = 0;
        for(uint8_t i = 1; i + 1 < row->count && ctx->header_count < ATTR_MAX; i++) {
            strncpy(ctx->header[ctx->header_count], row->field[i], ATTR_NAME_LEN - 1);
            ctx->header[ctx->header_count][ATTR_NAME_LEN - 1] = '\0';
            ctx->header_count++;
        }
        return true;
    }

    if(strcmp(row->field[0], ctx->name) != 0) return true;

    /* Description is the last column. */
    celebrity_append(ctx->out, ctx->out_size, row->field[row->count - 1]);

    /* Then every attribute that has a value, after a blank line. */
    bool first_attr = true;
    for(uint8_t i = 0; i < ctx->header_count; i++) {
        uint8_t f = (uint8_t)(i + 1);
        if(f >= row->count || row->field[f][0] == '\0') continue;
        if(first_attr) {
            celebrity_append(ctx->out, ctx->out_size, "\n");
            first_attr = false;
        }
        celebrity_append(ctx->out, ctx->out_size, "\n");
        celebrity_append(ctx->out, ctx->out_size, ctx->header[i]);
        celebrity_append(ctx->out, ctx->out_size, ": ");
        celebrity_append(ctx->out, ctx->out_size, row->field[f]);
    }

    ctx->found = true;
    return false; /* found it; no need to read further */
}

static bool celebrity_lookup_person(const char* name, char* out, size_t out_size) {
    CelebrityDescCtx ctx = {
        .name = name, .out = out, .out_size = out_size, .header_done = false, .found = false};
    celebrity_for_each_row(celebrity_desc_row, &ctx);
    return ctx.found;
}

typedef struct {
    uint8_t want;
    uint32_t matched;
    uint32_t rows; /* data rows seen, matched or not */
    const CelebrityApp* app; /* the filter is read from here */
    int8_t cols[FILTERS_MAX]; /* one column per filter, resolved from the header */
    bool header_done;
} CelebritySampleCtx;

static bool celebrity_sample_row(CelebrityRow* row, void* ctx_) {
    CelebritySampleCtx* ctx = ctx_;

    if(!ctx->header_done) {
        /* Resolve the filter attributes to columns once, from the header — the
         * row we are already reading. */
        ctx->header_done = true;
        celebrity_filter_resolve_cols(ctx->app, row, ctx->cols);
        return true; /* the header is not a person */
    }

    ctx->rows++;
    if(!celebrity_row_matches_filter(ctx->app, ctx->cols, row)) return true;

    const char* name = row->field[0];
    ctx->matched++;
    if(ctx->matched <= ctx->want) {
        celebrity_store_name((uint8_t)(ctx->matched - 1), name);
    } else {
        /* The range grows with k, which is what keeps late rows from being
         * disadvantaged. */
        uint32_t j = rand() % ctx->matched;
        if(j < ctx->want) celebrity_store_name((uint8_t)j, name);
    }
    return true;
}

/* Stream the CSV once and keep a uniform random sample of up to `want` names
 * from the rows the current filter accepts: the chosen attribute holds any one
 * of the chosen values, or everyone if no filter is set.
 *
 * Reservoir sampling: after the k-th matching row, every one of those k rows
 * is held with probability want/k, so the final set is uniform over the whole
 * file — a person's position in the CSV does not affect their odds.
 *
 * Returns how many rows matched, which may exceed `want` (or fall short). */
static uint32_t celebrity_sample(const CelebrityApp* app, uint8_t want, uint32_t* rows_seen) {
    if(want > MAX_WORDS) want = MAX_WORDS;

    CelebritySampleCtx ctx = {
        .want = want,
        .matched = 0,
        .rows = 0,
        .app = app,
        .cols = {0},
        .header_done = false};
    celebrity_for_each_row(celebrity_sample_row, &ctx);

    *rows_seen = ctx.rows;
    num_words = (ctx.matched < want) ? (uint8_t)ctx.matched : want;

    /* Reservoir slots correlate with file order — slot 0 tends to hold the
     * earliest match. Shuffle so the first word of the round isn't always the
     * first row of the CSV. */
    for(size_t i = num_words; i > 1; i--) {
        size_t j = rand() % i;
        char tmp[NAME_MAX];
        memcpy(tmp, celebrity_storage[i - 1], NAME_MAX);
        memcpy(celebrity_storage[i - 1], celebrity_storage[j], NAME_MAX);
        memcpy(celebrity_storage[j], tmp, NAME_MAX);
    }

    for(uint8_t i = 0; i < num_words; i++) celebrities[i] = celebrity_storage[i];

    return ctx.matched;
}

/* How many people the filter accepts. This walks the whole CSV, so the answer is
 * kept in the app and only recomputed when the filter changes — see
 * names_available_valid.
 *
 * Counting through celebrity_sample() rather than a second walk of the file
 * keeps one definition of what "matches" means. The reservoir it fills is
 * overwritten the next time a round starts, so the side effect is harmless. */
static void celebrity_refresh_available(CelebrityApp* app) {
    uint32_t rows = 0;
    app->names_available = celebrity_sample(app, app->num_celebrities, &rows);
    app->names_available_valid = true;
}

/* Fallback when there is no CSV, or nothing usable in it. */
static void celebrity_sample_defaults(uint8_t want) {
    const size_t count = COUNT_OF(DEFAULT_CELEBRITIES);
    uint8_t order[COUNT_OF(DEFAULT_CELEBRITIES)];
    for(size_t i = 0; i < count; i++) order[i] = (uint8_t)i;

    for(size_t i = count; i > 1; i--) {
        size_t j = rand() % i;
        uint8_t tmp = order[i - 1];
        order[i - 1] = order[j];
        order[j] = tmp;
    }

    size_t take = (want < count) ? want : count;
    for(size_t i = 0; i < take; i++) {
        celebrity_store_name((uint8_t)i, DEFAULT_CELEBRITIES[order[i]]);
        celebrities[i] = celebrity_storage[i];
    }
    num_words = (uint8_t)take;
}

/* Every path into the Settings screen goes through this; see its definition. */
static void celebrity_show_settings(CelebrityApp* app);

/* Begin a game from the title screen or the game-over screen: draw a fresh
 * sample with the current settings, reset the scoreboard and the pool, and show
 * the game view. Replaying is the same game again, settings untouched. */
static void celebrity_start_game(CelebrityApp* app) {
    srand(furi_get_tick());

    /* Draw a fresh sample every round, so replaying doesn't repeat the
     * same people. */
    uint32_t rows = 0;
    uint32_t matched = celebrity_sample(app, app->num_celebrities, &rows);
    if(matched == 0) {
        if(rows == 0) {
            /* No CSV, or nothing usable in it: the built-in list is all
             * there is. */
            celebrity_sample_defaults(app->num_celebrities);
        } else {
            /* The database is there, so matching nothing is the filter's
             * doing. Falling back would silently ignore the choice that was
             * just made, which reads as a broken filter — say so instead. */
            snprintf(
                app->error_message,
                sizeof(app->error_message),
                "No people match. Change the filter in Settings.");
            app->state = StateError;
            view_dispatcher_switch_to_view(app->view_dispatcher, 4);
            return;
        }
    }

    app->state = StateGameActive;
    app->word_index = 0;
    app->current_team = 0;
    app->round = 1;
    for(uint8_t i = 0; i < TEAM_MAX; i++) app->team_score[i] = 0;
    app->timer_remaining = app->game_timer_seconds;
    app->last_tick = furi_get_tick();

    /* The sampler already picked exactly the people we want, so the whole
     * reservoir is the pool. */
    for(uint8_t i = 0; i < MAX_WORDS; i++) {
        app->in_pool[i] = (i < num_words);
        app->used[i] = false;
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, 4);
}

static void title_menu_callback(void* context, uint32_t index) {
    CelebrityApp* app = context;

    if(index == 0) { /* Start */
        celebrity_start_game(app);
    } else if(index == 1) { /* Settings */
        celebrity_show_settings(app);
    }
}

/* Reflect the current filter on the Settings row.
 *
 * One filter is worth spelling out — the attribute and its values. Several are
 * not: the row is about 22 characters wide, and a list of attributes cut
 * off part-way would read as if it were all of them. So several become their
 * names if they fit and a count if they do not. */
static void celebrity_update_people_label(CelebrityApp* app) {
    /* Room for "People: ", a full attribute name, "=" and the value list. */
    char buf[96];

    if(app->filter_count == 0) {
        snprintf(buf, sizeof(buf), "People: All");
    } else if(app->filter_count == 1) {
        const CelebrityFilter* filter = &app->filters[0];

        /* Anything longer than this list falls to the count below rather than
         * being cut off mid-value. */
        char list[48];
        size_t n = 0;
        for(uint8_t i = 0; i < filter->value_count && n < sizeof(list); i++) {
            n += (size_t)snprintf(
                list + n,
                sizeof(list) - n,
                "%s%s",
                i ? "," : "",
                filter->values[i][0] ? filter->values[i] : "(none)");
        }
        list[sizeof(list) - 1] = '\0';

        if(n < sizeof(list)) {
            snprintf(buf, sizeof(buf), "People: %s=%s", filter->attr, list);
        } else {
            snprintf(
                buf,
                sizeof(buf),
                "People: %s (%u)",
                filter->attr,
                (unsigned)filter->value_count);
        }
    } else {
        char list[48];
        size_t n = 0;
        for(uint8_t i = 0; i < app->filter_count && n < sizeof(list); i++) {
            n += (size_t)snprintf(list + n, sizeof(list) - n, "%s%s", i ? "," : "", app->filters[i].attr);
        }
        list[sizeof(list) - 1] = '\0';

        if(n < sizeof(list)) {
            snprintf(buf, sizeof(buf), "People: %s", list);
        } else {
            snprintf(buf, sizeof(buf), "People: %u attributes", (unsigned)app->filter_count);
        }
    }

    submenu_change_item_label(app->settings_menu, 4, buf);
}

/* The Count row. When the filter accepts fewer people than the count asks for,
 * that number cannot be honoured and the round comes up short — so the row says
 * how many there are instead of leaving the setting looking satisfied. The count
 * is only shown when it bites; otherwise the row is just the setting. */
static void celebrity_update_count_label(CelebrityApp* app) {
    char buf[48];

    if(app->filter_count > 0) {
        if(!app->names_available_valid) celebrity_refresh_available(app);
        /* Zero is not reported: with no database at all the game falls back to
         * the built-in list and plays a full round, so "0 avail" would be a lie.
         * A filter that matches nobody is caught when the round starts. */
        if(app->names_available > 0 &&
           app->names_available < (uint32_t)app->num_celebrities) {
            snprintf(
                buf,
                sizeof(buf),
                "Count: %d (%u available)",
                app->num_celebrities,
                (unsigned)app->names_available);
            submenu_change_item_label(app->settings_menu, 2, buf);
            return;
        }
    }

    snprintf(buf, sizeof(buf), "Count: %d", app->num_celebrities);
    submenu_change_item_label(app->settings_menu, 2, buf);
}

/* Enter Settings, with the rows that report on the filter refreshed on the way
 * in. Every path into the screen goes through here: the filter can be changed
 * from the people screens and from the All row, and a path that switched views
 * without these refreshes would leave a row describing a filter that is no
 * longer there. */
static void celebrity_show_settings(CelebrityApp* app) {
    celebrity_update_people_label(app);
    celebrity_update_count_label(app);
    app->state = StateSettings;
    view_dispatcher_switch_to_view(app->view_dispatcher, 1);
}

/* Every Settings row is created with a default label, so all of them have to be
 * refreshed once the saved settings have been loaded — otherwise the rows keep
 * showing the defaults while the real values differ. */
static void celebrity_update_settings_labels(CelebrityApp* app) {
    char buf[32];

    submenu_change_item_label(
        app->settings_menu, 0, app->sounds_enabled ? "Sounds: ON" : "Sounds: OFF");

    snprintf(buf, sizeof(buf), "Timer: %lus", (unsigned long)app->game_timer_seconds);
    submenu_change_item_label(app->settings_menu, 1, buf);

    celebrity_update_count_label(app);

    snprintf(buf, sizeof(buf), "Teams: %u", (unsigned)app->team_count);
    submenu_change_item_label(app->settings_menu, 3, buf);

    celebrity_update_people_label(app);
}

static void value_menu_callback(void* context, uint32_t index);

/* What one value row shows. The tick is the entire state display: a submenu item
 * is a label and a callback and nothing else — no icon field, no runtime icon
 * setter — so a checkbox has to be spelled out in the text. */
static void
    celebrity_value_row_label(const CelebrityApp* app, const char* value, char* out, size_t out_size) {
    const bool ticked =
        celebrity_filter_group_has(celebrity_filter_find(app, app->filter_attr), value);
    snprintf(out, out_size, "[%c] %s", ticked ? 'x' : ' ', value[0] ? value : "(none)");
}

/* The header says what the list is a list of: a screen of ticks otherwise says
 * nothing about which column is being ticked. */
static void celebrity_set_value_menu_header(CelebrityApp* app) {
    submenu_set_header(app->people_menu, app->filter_attr[0] ? app->filter_attr : "People");
}

/* Level 2: the values used by the attribute already chosen. */
static void celebrity_build_value_menu(CelebrityApp* app) {
    char label[VALUE_LEN + 5];

    submenu_reset(app->people_menu);
    celebrity_set_value_menu_header(app);
    for(uint8_t i = 0; i < attr_value_count; i++) {
        celebrity_value_row_label(app, attr_values[i], label, sizeof(label));
        submenu_add_item(app->people_menu, label, i, value_menu_callback, app);
    }
}

/* OK ticks the highlighted value, or unticks it, and stays put — the selection is
 * built up rather than committed in one press. Back is what returns to the
 * attribute list, and the settings are written on the way out of the app. */
static void value_menu_callback(void* context, uint32_t index) {
    CelebrityApp* app = context;
    if(index >= attr_value_count) return;

    const char* value = attr_values[index];

    if(celebrity_filter_group_has(celebrity_filter_find(app, app->filter_attr), value)) {
        celebrity_filter_remove(app, app->filter_attr, value);
    } else if(!celebrity_filter_add(app, app->filter_attr, value)) {
        /* The list is full. Say so where this widget has room, rather than
         * letting the press quietly do nothing. */
        char notice[32];
        snprintf(notice, sizeof(notice), "Limit: %u values", (unsigned)FILTER_VALUES_MAX);
        submenu_set_header(app->people_menu, notice);
        return;
    }

    char label[VALUE_LEN + 5];
    celebrity_value_row_label(app, value, label, sizeof(label));
    submenu_change_item_label(app->people_menu, index, label);

    /* A tick landed, so any notice the branch above left behind is stale, and
     * the number of people the filter accepts has changed. */
    app->names_available_valid = false;
    celebrity_set_value_menu_header(app);
    celebrity_update_people_label(app);
}

/* Level 1: which attribute to filter on, or All for no filter. */
static void attr_menu_callback(void* context, uint32_t index) {
    CelebrityApp* app = context;

    if(index == 0) { /* All: drop every filter */
        celebrity_filters_clear(app);
        app->names_available_valid = false;
        /* Both rows report on the filter, and this screen is where the change
         * lands — the Count row would otherwise keep the number it showed for
         * the filter that just went away. */
        celebrity_update_people_label(app);
        celebrity_update_count_label(app);
        celebrity_show_settings(app);
        return;
    }

    /* Opening an attribute edits that attribute's filter and leaves the others
     * alone, so filters accumulate instead of replacing one another. Reopening
     * one keeps its values: going back in to look at what is ticked must not
     * wipe it. */
    strncpy(app->filter_attr, attr_name[index - 1], ATTR_NAME_LEN - 1);
    app->filter_attr[ATTR_NAME_LEN - 1] = '\0';
    /* Read the file for this attribute's values only. */
    celebrity_scan_values(app->filter_attr);
    celebrity_build_value_menu(app);
    app->state = StatePeopleValue;
    view_dispatcher_switch_to_view(app->view_dispatcher, 5);
}

/* (Re)build level 1 from the attribute vocabulary. Callers must have run
 * celebrity_scan_attributes() first; this does no I/O so Back can rebuild the
 * list without re-reading the file. */
static void celebrity_build_attr_menu(CelebrityApp* app) {
    /* The widget draws every row alike — one font, and colour used only to fill
     * the cursor's box (submenu.c:96-146) — so "this attribute has values
     * selected" has to be said in the label itself. */
    char label[ATTR_NAME_LEN + 8];

    /* "All" is the state, not just an action: it is ticked exactly when nothing
     * is being filtered. An attribute is ticked when a filter for it exists, and
     * shows no mark at all when it does not — a row of "[ ]" marks would read as
     * a set of choices you had declined, rather than as attributes you have not
     * used. */
    const bool none_active = app->filter_count == 0;

    submenu_reset(app->people_menu);
    submenu_add_item(
        app->people_menu, none_active ? "[x] All" : "All", 0, attr_menu_callback, app);
    for(uint8_t i = 0; i < attr_count; i++) {
        if(celebrity_filter_find(app, attr_name[i])) {
            snprintf(label, sizeof(label), "[x] %s", attr_name[i]);
        } else {
            snprintf(label, sizeof(label), "%s", attr_name[i]);
        }
        submenu_add_item(app->people_menu, label, (uint32_t)i + 1, attr_menu_callback, app);
    }
}

static void settings_menu_callback(void* context, uint32_t index) {
    CelebrityApp* app = context;

    if(app->state == StateSettings) {
        switch(index) {
            case 0: /* Sounds */
                app->sounds_enabled = !app->sounds_enabled;
                submenu_change_item_label(app->settings_menu, 0,
                    app->sounds_enabled ? "Sounds: ON" : "Sounds: OFF");
                break;
            case 1: /* Timer */
                if(app->game_timer_seconds == 30) app->game_timer_seconds = 60;
                else if(app->game_timer_seconds == 60) app->game_timer_seconds = 90;
                else app->game_timer_seconds = 30;
                {
                    char buf[32];
                    snprintf(buf, sizeof(buf), "Timer: %lus", app->game_timer_seconds);
                    submenu_change_item_label(app->settings_menu, 1, buf);
                }
                break;
            case 2: /* Count */
                if(app->num_celebrities == 40) app->num_celebrities = 20;
                else if(app->num_celebrities == 20) app->num_celebrities = 60;
                else app->num_celebrities = 40;
                celebrity_update_count_label(app);
                break;
            case 3: /* Teams */
                if(app->team_count >= TEAM_MAX) app->team_count = 1;
                else app->team_count++;
                {
                    char buf[32];
                    snprintf(buf, sizeof(buf), "Teams: %u", (unsigned)app->team_count);
                    submenu_change_item_label(app->settings_menu, 3, buf);
                }
                break;
            case 4: /* People (attribute filter) */
                celebrity_scan_attributes();
                celebrity_build_attr_menu(app);
                app->state = StatePeopleAttr;
                view_dispatcher_switch_to_view(app->view_dispatcher, 5);
                break;
            case 5: /* How to play */
                app->state = StateHowToPlay;
                /* The strings file is the only source for this text, so a
                 * missing file or key is reported rather than masked by a
                 * built-in copy that would silently drift out of date. */
                if(!celebrity_load_string("HowToPlay", page_text, sizeof(page_text))) {
                    snprintf(page_text, sizeof(page_text), STRINGS_FAILED);
                }
                app->page_scroll = 0;
                app->page_lines = 0;
                view_dispatcher_switch_to_view(app->view_dispatcher, 4);
                break;
            case 6: /* About */
                app->state = StateAbout;
                if(!celebrity_load_string("About", page_text, sizeof(page_text))) {
                    snprintf(page_text, sizeof(page_text), STRINGS_FAILED);
                }
                app->page_scroll = 0;
                app->page_lines = 0;
                view_dispatcher_switch_to_view(app->view_dispatcher, 4);
                break;
            default:
                break;
        }
    }
}

static void celebrity_pick_unused(CelebrityApp* game);
static void celebrity_sound_pass(CelebrityApp* game);
static void celebrity_sound_gotit(CelebrityApp* game);
static void celebrity_sound_pause(CelebrityApp* game);
static void celebrity_sound_timer_done(CelebrityApp* game);
static void celebrity_sound_game_over(CelebrityApp* game);

static bool celebrity_app_navigation_event_callback(void* context) {
    CelebrityApp* app = context;
    if(app->state == StateTitle) {
        return false;
    } else if(app->state == StateSettings) {
        app->state = StateTitle;
        view_dispatcher_switch_to_view(app->view_dispatcher, 0);
    } else if(app->state == StatePausedDesc) {
        /* Back from the cheat returns to the pause screen, still frozen. */
        app->state = StateGamePaused;
        view_dispatcher_switch_to_view(app->view_dispatcher, 4);
    } else if(app->state == StatePeopleValue) {
        /* Back up one level, to the attribute list. No re-read needed. */
        celebrity_build_attr_menu(app);
        app->state = StatePeopleAttr;
        view_dispatcher_switch_to_view(app->view_dispatcher, 5);
    } else if(
        app->state == StateHowToPlay || app->state == StateAbout ||
        app->state == StatePeopleAttr) {
        /* These are all reached from Settings, so Back returns there. */
        if(app->state == StatePeopleAttr) {
            /* The filter may have changed, and the Count row reports what it
             * accepts — this is where that becomes visible. */
            celebrity_update_count_label(app);
        }
        celebrity_show_settings(app);
    } else {
        app->state = StateTitle;
        view_dispatcher_switch_to_view(app->view_dispatcher, 0);
    }
    return true;
}

/* Word-wrap: copy the next display line from `p` into `out`, breaking at
 * spaces so the line measures no wider than `max_width`. Returns the start of
 * the following line. A single word wider than the screen is left intact
 * rather than split, so this can never loop forever.
 *
 * This lives here rather than using text_box because text_box breaks lines by
 * pixel width alone (text_box.c:112), which splits mid-word. */
static int32_t celebrity_measure_canvas(void* ctx, const char* text) {
    return (int32_t)canvas_string_width((Canvas*)ctx, text);
}

/* Wraps `p` to `max_width`, measuring with the canvas. The wrapping itself is in
 * text_wrap.h so the previewer wraps exactly the same way. */
static const char* celebrity_take_line(
    Canvas* canvas,
    const char* p,
    char* out,
    size_t out_size,
    int32_t max_width) {
    return text_wrap_next_line(p, out, out_size, max_width, celebrity_measure_canvas, canvas);
}

/* Move the current page up or down one line, clamped to its length. */
static void celebrity_page_scroll(CelebrityApp* app, int direction) {
    if(direction < 0) {
        if(app->page_scroll > 0) app->page_scroll--;
    } else {
        if(app->page_scroll < app->page_lines - PAGE_VISIBLE_LINES) app->page_scroll++;
    }
}

/* Draw `page_text` word-wrapped, scrolled by app->page_scroll. Shared by the
 * pause cheat and the How to play / About screens, which is why it lives on the
 * game view rather than using text_box — text_box breaks lines mid-word. */
/* A button legend along the bottom of the screen.
 *
 * Entries are spread across the width: the first against the left margin, the
 * last against the right, and anything between them taking an even share of the
 * space left over. A single entry is centred. Each entry's width is measured
 * from its icon and its label, so nothing is positioned by hand — the offsets
 * this replaces were why one screen's legend could sit three pixels off from
 * every other's.
 *
 * This draws the controls; it does not own them. What a key does is still the
 * input callback's business, so there is one place that decides that. */
#define LEGEND_X0 2
#define LEGEND_X1 124
#define LEGEND_Y 54
#define LEGEND_LABEL_GAP 2
#define LEGEND_MAX 4

/* Screens with a notice above two detail lines (game, pause, hand-over) share
 * this split. The legend owns y=54..63; the 54 px above it are halved into a
 * notice (0..26) and details (27..53), and each block is vertically centred in
 * its half. Text is positioned by its centre, which is what AlignCenter does.
 * A two-line notice is one line step either side of the notice centre. */
#define NOTICE_CENTER_Y 13
#define NOTICE_LINE_STEP 12
#define DETAILS_LINE1_Y 35
#define DETAILS_LINE2_Y 47

/* The details half, for a block that is not two fixed lines (a short error, a
 * single score row): its centre. */
#define SCREEN_HALF_Y (LEGEND_Y / 2)
#define DETAILS_CENTER_Y (SCREEN_HALF_Y + (LEGEND_Y - SCREEN_HALF_Y) / 2)

typedef struct {
    const Icon* icon;
    const char* label;
} LegendEntry;

static void celebrity_draw_legend(Canvas* canvas, const LegendEntry* entries, size_t count) {
    if(count == 0) return;
    if(count > LEGEND_MAX) count = LEGEND_MAX;

    int16_t width[LEGEND_MAX];
    int16_t total = 0;
    for(size_t i = 0; i < count; i++) {
        width[i] = (int16_t)(icon_get_width(entries[i].icon) + LEGEND_LABEL_GAP +
                             canvas_string_width(canvas, entries[i].label));
        total += width[i];
    }

    const int16_t slack = (int16_t)(LEGEND_X1 - LEGEND_X0 - total);
    int16_t consumed = 0;
    for(size_t i = 0; i < count; i++) {
        int16_t x;
        if(count == 1) {
            /* Centred the same way AlignCenter does it, so a lone legend entry
             * sits where a lone centred label would. */
            x = (int16_t)(XCENTER - width[0] / 2);
        } else {
            /* The i-th item takes i/(count-1) of the slack before it, rounded
             * down, so the last one lands exactly on the right margin however
             * the slack divides. */
            x = (int16_t)(LEGEND_X0 + consumed + (slack * (int16_t)i) / (int16_t)(count - 1));
        }

        canvas_draw_icon(canvas, x, LEGEND_Y, entries[i].icon);
        canvas_draw_str_aligned(
            canvas,
            (int16_t)(x + icon_get_width(entries[i].icon) + LEGEND_LABEL_GAP),
            LEGEND_Y,
            AlignLeft,
            AlignTop,
            entries[i].label);

        consumed += width[i];
    }
}

static void celebrity_draw_text_page(Canvas* canvas, CelebrityApp* app) {
    /* Every page drawn here can contain text the app does not control: the pause
     * cheat comes from the CSV, and How to play and About from strings.txt, which
     * can be edited. All of them therefore use the regular-weight accented font:
     * FontSecondary has no glyphs beyond ASCII. The legend below goes back to the
     * compact UI font. */
    canvas_set_custom_u8g2_font(canvas, celebrity_font_accented_regular);

    char line[128];
    const char* p = page_text;

    /* Measure the whole text so the input handler can clamp scrolling. */
    {
        char tmp[128];
        const char* q = page_text;
        int16_t total = 0;
        while(*q && total < 120) {
            q = celebrity_take_line(canvas, q, tmp, sizeof(tmp), 124);
            total++;
        }
        app->page_lines = (int8_t)total;
    }

    for(int8_t i = 0; i < app->page_scroll && *p; i++) {
        p = celebrity_take_line(canvas, p, line, sizeof(line), 124);
    }

    /* canvas_draw_str() positions by baseline, and FontSecondary rises 7px
     * above it, so the first baseline has to clear that or the top line is
     * clipped. */
    int32_t y = PAGE_FIRST_BASELINE;
    while(*p && y <= PAGE_LAST_BASELINE) {
        p = celebrity_take_line(canvas, p, line, sizeof(line), 124);
        canvas_draw_str(canvas, 2, y, line);
        y += PAGE_LINE_STEP;
    }

    const LegendEntry legend[] = {
        /* Both arrows rather than one button: scrolling is Up or Down, so this
         * is the one legend glyph that shows an action rather than a button. */
        {&I_updown, "Scroll"},
        {&I_back_button, "Back"},
    };
    /* The legend's labels are UI text, so they go back to the UI font even when
     * the page above them was drawn with the accented one. */
    canvas_set_font(canvas, FontSecondary);
    celebrity_draw_legend(canvas, legend, COUNT_OF(legend));
}

/* Draw callback receives the view model (not view->context), so the model
 * holds a pointer to the app context. */
static void celebrity_game_view_draw_callback(Canvas* canvas, void* model) {
    CelebrityApp* app = *(CelebrityApp**)model;

    canvas_clear(canvas);

    switch(app->state) {
        case StateTitle:
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, XCENTER+(2*4), 8, AlignCenter, AlignTop, "Celebrity");
            canvas_draw_icon(canvas, 32, 8, &I_celebrity_icon);
            canvas_draw_line(canvas, 10, 20, 118, 20);
            break;

        case StateSettings:
            /* Drawn by the settings submenu; the game view is never current. */
            break;

        /* The hand-over screen, like the game and pause screens: a notice in the
         * top half, two details in the bottom, legend along the bottom. */
        case StateTeamHandover: {
            canvas_set_custom_u8g2_font(canvas, celebrity_font_accented);
            canvas_draw_str_aligned(
                canvas, XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, "Time's up!");

            canvas_set_font(canvas, FontSecondary);
            char text_str[64];
            snprintf(
                text_str,
                sizeof(text_str),
                "Team %u scored %d",
                (unsigned)app->current_team + 1,
                app->team_score[app->current_team]);
            canvas_draw_str_aligned(
                canvas, XCENTER, DETAILS_LINE1_Y, AlignCenter, AlignCenter, text_str);

            snprintf(
                text_str,
                sizeof(text_str),
                "Next: Team %u",
                (unsigned)((app->current_team + 1) % app->team_count) + 1);
            canvas_draw_str_aligned(
                canvas, XCENTER, DETAILS_LINE2_Y, AlignCenter, AlignCenter, text_str);

            const LegendEntry legend[] = {
                {&I_select, "Go"},
                {&I_back_button, "Stop"},
            };
            celebrity_draw_legend(canvas, legend, COUNT_OF(legend));
            break;
        }

        case StatePausedDesc:
        case StateHowToPlay:
        case StateAbout:
            celebrity_draw_text_page(canvas, app);
            break;

        case StatePeopleAttr:
        case StatePeopleValue:
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 64, 8, AlignCenter, AlignTop, "Settings");
            canvas_draw_line(canvas, 10, 20, 118, 20);
            break;

        case StateGameActive: {
            /* The name is the notice, in the top half; the clock and the turn
             * are the details below. The notice uses the embedded extended
             * font: the stock FontPrimary (helvB08_tr) has no accented glyphs,
             * so "Beyoncé" would lose the accented letter. Same face and size,
             * wider coverage. */
            canvas_set_custom_u8g2_font(canvas, celebrity_font_accented);
            char text_str[64];

            /* A long name on one line would run off both edges — the longest in
             * the database is 29 characters against a 128px screen — so wrap
             * it. Two lines fit in the notice half, centred as a block. */
            {
                char line[NAME_MAX];
                const char* p =
                    celebrity_take_line(canvas, celebrities[app->word_index], line, sizeof(line), 124);
                if(*p) {
                    canvas_draw_str_aligned(
                        canvas,
                        XCENTER,
                        NOTICE_CENTER_Y - NOTICE_LINE_STEP / 2,
                        AlignCenter,
                        AlignCenter,
                        line);
                    celebrity_take_line(canvas, p, line, sizeof(line), 124);
                    canvas_draw_str_aligned(
                        canvas,
                        XCENTER,
                        NOTICE_CENTER_Y + NOTICE_LINE_STEP / 2,
                        AlignCenter,
                        AlignCenter,
                        line);
                } else {
                    canvas_draw_str_aligned(
                        canvas, XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, line);
                }
            }

            canvas_set_font(canvas, FontSecondary);
            snprintf(text_str, sizeof(text_str), "Time: %lus", (unsigned long)app->timer_remaining);
            canvas_draw_str_aligned(
                canvas, XCENTER, DETAILS_LINE1_Y, AlignCenter, AlignCenter, text_str);

            snprintf(
                text_str,
                sizeof(text_str),
                "Team %u, Round %u, Score %d",
                (unsigned)app->current_team + 1,
                (unsigned)app->round,
                app->team_score[app->current_team]);
            canvas_draw_str_aligned(
                canvas, XCENTER, DETAILS_LINE2_Y, AlignCenter, AlignCenter, text_str);

            const LegendEntry legend[] = {
                {&I_ButtonRight_4x7, "Got it!"},
                {&I_ButtonLeft_4x7, "Skip"},
                {&I_select, "Pause"},
                {&I_back_button, "Stop"},
            };
            celebrity_draw_legend(canvas, legend, COUNT_OF(legend));
            break;
        }

        case StateGamePaused: {
            /* Paused is the notice; whose turn it is, the clock and every
             * team's score are the two detail lines. */
            canvas_set_custom_u8g2_font(canvas, celebrity_font_accented);
            canvas_draw_str_aligned(
                canvas, XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, "Paused");

            canvas_set_font(canvas, FontSecondary);
            char text_str[80];
            snprintf(
                text_str,
                sizeof(text_str),
                "Team %u, Round %u, Time: %lus",
                (unsigned)app->current_team + 1,
                (unsigned)app->round,
                (unsigned long)app->timer_remaining);
            canvas_draw_str_aligned(
                canvas, XCENTER, DETAILS_LINE1_Y, AlignCenter, AlignCenter, text_str);

            /* Scores in team order. Four teams of three digits each would run
             * off both edges, so in that case the label goes rather than the
             * line being clipped. */
            size_t used = (size_t)snprintf(text_str, sizeof(text_str), "Scores");
            for(uint8_t i = 0; i < app->team_count && i < TEAM_MAX && used < sizeof(text_str); i++) {
                used += (size_t)snprintf(
                    text_str + used,
                    sizeof(text_str) - used,
                    " %u:%d",
                    (unsigned)i + 1,
                    app->team_score[i]);
            }
            if(canvas_string_width(canvas, text_str) > 124) {
                used = 0;
                text_str[0] = '\0';
                for(uint8_t i = 0; i < app->team_count && i < TEAM_MAX && used < sizeof(text_str); i++) {
                    used += (size_t)snprintf(
                        text_str + used,
                        sizeof(text_str) - used,
                        "%s%u:%d",
                        i ? " " : "",
                        (unsigned)i + 1,
                        app->team_score[i]);
                }
            }
            canvas_draw_str_aligned(
                canvas, XCENTER, DETAILS_LINE2_Y, AlignCenter, AlignCenter, text_str);

            const LegendEntry legend[] = {
                {&I_select, "Resume"},
                {&I_ButtonUp_7x4, "Who?"},
                {&I_back_button, "Stop"},
            };
            celebrity_draw_legend(canvas, legend, COUNT_OF(legend));
            break;
        }

        case StateError: {
            canvas_set_custom_u8g2_font(canvas, celebrity_font_accented);
            canvas_draw_str_aligned(
                canvas, XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, "Error");

            /* The message says what setting to change, so it usually wraps to
             * the two detail lines; a short one is centred in the half. */
            canvas_set_font(canvas, FontSecondary);
            char line[NAME_MAX];
            const char* p = celebrity_take_line(canvas, app->error_message, line, sizeof(line), 120);
            if(*p) {
                canvas_draw_str_aligned(
                    canvas, XCENTER, DETAILS_LINE1_Y, AlignCenter, AlignCenter, line);
                celebrity_take_line(canvas, p, line, sizeof(line), 120);
                canvas_draw_str_aligned(
                    canvas, XCENTER, DETAILS_LINE2_Y, AlignCenter, AlignCenter, line);
            } else {
                canvas_draw_str_aligned(
                    canvas, XCENTER, DETAILS_CENTER_Y, AlignCenter, AlignCenter, line);
            }

            const LegendEntry legend[] = {
                {&I_back_button, "Exit"},
            };
            celebrity_draw_legend(canvas, legend, COUNT_OF(legend));
            break;
        }

        case StateGameOver: {
            /* The highest score wins; level on top is a tie, however many
             * teams are level, and the score rows below say who they are. */
            uint8_t best = app->team_score[0];
            uint8_t winners = 0;
            uint8_t first = 0;
            for(uint8_t i = 0; i < app->team_count; i++) {
                if(app->team_score[i] > best) best = app->team_score[i];
            }
            for(uint8_t i = 0; i < app->team_count; i++) {
                if(app->team_score[i] != best) continue;
                if(winners == 0) first = i;
                winners++;
            }

            char winner[32];
            if(winners == 1) {
                snprintf(winner, sizeof(winner), "Team %u wins!", (unsigned)first + 1);
            } else {
                snprintf(winner, sizeof(winner), "It's a tie!");
            }

            canvas_set_custom_u8g2_font(canvas, celebrity_font_accented);
            canvas_draw_str_aligned(
                canvas, XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, winner);

            /* Up to two rows, two teams each, so four teams still fit the details
             * half; a lone team is centred in it. */
            canvas_set_font(canvas, FontSecondary);
            char text_str[64];
            const uint8_t per_row = (uint8_t)((app->team_count + 1) / 2);
            const uint8_t rows = (uint8_t)((app->team_count + per_row - 1) / per_row);
            for(uint8_t row = 0; row < rows; row++) {
                size_t used = 0;
                text_str[0] = '\0';
                for(uint8_t col = 0; col < per_row; col++) {
                    const uint8_t team = (uint8_t)(row * per_row + col);
                    if(team >= app->team_count) break;
                    used += (size_t)snprintf(
                        text_str + used,
                        sizeof(text_str) - used,
                        "%sTeam %u: %d",
                        col ? "   " : "",
                        (unsigned)team + 1,
                        app->team_score[team]);
                }
                if(used == 0) continue;
                const int16_t y = (rows == 1) ? DETAILS_CENTER_Y
                                              : (row == 0 ? DETAILS_LINE1_Y : DETAILS_LINE2_Y);
                canvas_draw_str_aligned(canvas, XCENTER, y, AlignCenter, AlignCenter, text_str);
            }
            const LegendEntry legend[] = {
                {&I_select, "Play again"},
                {&I_back_button, "Stop"},
            };
            celebrity_draw_legend(canvas, legend, COUNT_OF(legend));
            break;
        }
    }
}

/* Ask the GUI to redraw the game screen.
 *
 * The GUI thread only redraws when a view port requests it (see gui_srv():
 * it blocks on furi_thread_flags_wait, and only GUI_THREAD_FLAG_DRAW calls
 * gui_redraw). view_dispatcher_add_view() installed view_dispatcher_update as
 * this view's update callback, so view_commit_model(view, true) reaches
 * view_port_update() -> gui_update(). Without this, the screen is painted once
 * on entry and then never changes again. */
static void celebrity_game_redraw(CelebrityApp* app) {
    view_commit_model(app->game_view, true);
}

static bool celebrity_game_view_input_callback(InputEvent* event, void* ctx) {
    CelebrityApp* app = ctx;

    if(event->type != InputTypeShort) return false;

    if(app->state == StateGameActive) {
        if(event->key == InputKeyLeft) {
            celebrity_sound_pass(app);
            celebrity_pick_unused(app);
        } else if(event->key == InputKeyRight) {
            celebrity_sound_gotit(app);
            app->used[app->word_index] = true;
            app->team_score[app->current_team]++;
            celebrity_pick_unused(app);
        } else if(event->key == InputKeyOk) {
            /* The timer thread only counts down in StateGameActive,
             * so switching state is all it takes to freeze the clock. */
            app->state = StateGamePaused;
            celebrity_sound_pause(app);
        } else if(event->key == InputKeyBack) {
            app->state = StateTitle;
            view_dispatcher_switch_to_view(app->view_dispatcher, 0);
        }
        celebrity_game_redraw(app);
        return true;
    } else if(app->state == StateTeamHandover) {
        if(event->key == InputKeyOk) {
            /* Draw a fresh person for the new team rather than leaving the one
             * the clock ran out on. The draw excludes whatever is on screen and
             * comes from the unguessed names, so it can land anywhere except
             * that person; if that person is the only name left unguessed there
             * is nothing to draw, and the screen keeps them. */
            celebrity_pick_unused(app);

            if(app->state != StateGameOver) {
                /* Next team, fresh clock; the unguessed names stay in the pool. */
                app->current_team = (uint8_t)((app->current_team + 1) % app->team_count);
                /* Wrapping back to the first team completes a round: every team
                 * has had its turn. Nothing else follows from it. */
                if(app->current_team == 0) app->round++;
                app->timer_remaining = app->game_timer_seconds;
                app->last_tick = furi_get_tick();
                app->state = StateGameActive;
            }
        } else if(event->key == InputKeyBack) {
            app->state = StateTitle;
            view_dispatcher_switch_to_view(app->view_dispatcher, 0);
        }
        celebrity_game_redraw(app);
        return true;
    } else if(app->state == StatePausedDesc) {
        /* The legend says Scroll and Back, and those are the only controls:
         * OK does nothing here. */
        if(event->key == InputKeyUp) {
            celebrity_page_scroll(app, -1);
        } else if(event->key == InputKeyDown) {
            celebrity_page_scroll(app, 1);
        } else if(event->key == InputKeyBack) {
            app->state = StateGamePaused;
        }
        celebrity_game_redraw(app);
        return true;
    } else if(app->state == StateHowToPlay || app->state == StateAbout) {
        /* Only scroll here; Back falls through to the navigation callback,
         * which returns to Settings. */
        if(event->key == InputKeyUp) {
            celebrity_page_scroll(app, -1);
            celebrity_game_redraw(app);
            return true;
        } else if(event->key == InputKeyDown) {
            celebrity_page_scroll(app, 1);
            celebrity_game_redraw(app);
            return true;
        }
        return false;
    } else if(app->state == StateGamePaused) {
        if(event->key == InputKeyOk) {
            /* Reset the tick so the time spent paused doesn't fire an
             * immediate countdown step on resume. */
            app->last_tick = furi_get_tick();
            app->state = StateGameActive;
        } else if(event->key == InputKeyUp) {
            /* Cheat: reveal who is on screen. Drawn on this same view, so the
             * text can be word-wrapped using a real canvas. */
            snprintf(page_text, sizeof(page_text), "%s\n\n", celebrities[app->word_index]);
            if(!celebrity_lookup_person(
                   celebrities[app->word_index], page_text, sizeof(page_text))) {
                strncpy(page_text, "No description found.", sizeof(page_text) - 1);
                page_text[sizeof(page_text) - 1] = '\0';
            }
            app->page_scroll = 0;
            app->page_lines = 0;
            app->state = StatePausedDesc;
            celebrity_game_redraw(app);
            return true;
        } else if(event->key == InputKeyBack) {
            app->state = StateTitle;
            view_dispatcher_switch_to_view(app->view_dispatcher, 0);
        }
        celebrity_game_redraw(app);
        return true;
    } else if(app->state == StateGameOver) {
        /* OK starts another game with the same settings; Back falls through to
         * the navigation callback, which returns to the title. */
        if(event->key == InputKeyOk) {
            celebrity_start_game(app);
            celebrity_game_redraw(app);
            return true;
        }
    }

    return false;
}

static int32_t __attribute__((used)) celebrity_timer_thread_callback(void* ctx) {
    CelebrityApp* game = ctx;

    for(;;) {
        if(!game->running) break;

        if(game->state == StateGameActive) {
            uint32_t now = furi_get_tick();
            if(now - game->last_tick >= 1000) {
                if(game->timer_remaining > 0) {
                    game->timer_remaining--;
                    game->last_tick = now;
                }
                /* Hand over as soon as the clock reaches zero rather than a
                 * tick later. Otherwise the last second is played with
                 * "Time: 0s" on screen, a 30 s turn lasts 31, and the "time's
                 * up" sound arrives a second late. The turn is over, not the
                 * game — the unguessed names carry over to the next team. */
                if(game->timer_remaining == 0) {
                    game->state = StateTeamHandover;
                    celebrity_sound_timer_done(game);
                }
                celebrity_game_redraw(game);
            }
        }

        /* The game can also end on the hand-over screen, and the player may
         * already have left by the time this wakes; only celebrate a game over
         * that is still on screen. */
        if(game->game_over_sound_pending) {
            game->game_over_sound_pending = false;
            if(game->state == StateGameOver) celebrity_sound_game_over(game);
        }

        furi_delay_ms(100);
    }

    return 0;
}

static void __attribute__((used)) celebrity_sound_timer_done(CelebrityApp* game) {
    if(!game->sounds_enabled) return;
    if(furi_hal_speaker_is_mine() || furi_hal_speaker_acquire(30)) {
        for(int i = 0; i < 3; i++) {
            furi_hal_speaker_start(1760.00f, 1.0f);
            furi_delay_ms(70);
            furi_hal_speaker_start(2637.02f, 1.0f);
            furi_delay_ms(100);
            furi_hal_speaker_stop();
            furi_delay_ms(50);
        }
        if(furi_hal_speaker_is_mine()) {
            furi_hal_speaker_release();
        }
    }
}

/* "Ta-da!": a C-major arpeggio up to a held top note. The timer thread plays
 * it, so the game-over screen has already been drawn when the fanfare starts. */
static void __attribute__((used)) celebrity_sound_game_over(CelebrityApp* game) {
    if(!game->sounds_enabled) return;
    if(furi_hal_speaker_is_mine() || furi_hal_speaker_acquire(30)) {
        furi_hal_speaker_start(523.25f, 0.5f); /* C5 */
        furi_delay_ms(80);
        furi_hal_speaker_stop();
        furi_delay_ms(25);
        furi_hal_speaker_start(659.25f, 0.5f); /* E5 */
        furi_delay_ms(80);
        furi_hal_speaker_stop();
        furi_delay_ms(25);
        furi_hal_speaker_start(783.99f, 0.5f); /* G5 */
        furi_delay_ms(80);
        furi_hal_speaker_stop();
        furi_delay_ms(25);
        furi_hal_speaker_start(1046.50f, 0.5f); /* C6, held */
        furi_delay_ms(420);
        furi_hal_speaker_stop();
        if(furi_hal_speaker_is_mine()) {
            furi_hal_speaker_release();
        }
    }
}

static void __attribute__((used)) celebrity_sound_pass(CelebrityApp* game) {
    if(!game->sounds_enabled) return;
    if(furi_hal_speaker_is_mine() || furi_hal_speaker_acquire(30)) {
        furi_hal_speaker_start(400.0f, 0.5f);
        furi_delay_ms(50);
        furi_hal_speaker_stop();
        furi_delay_ms(30);
        furi_hal_speaker_start(300.0f, 0.5f);
        furi_delay_ms(50);
        furi_hal_speaker_stop();
        furi_delay_ms(30);
        furi_hal_speaker_start(200.0f, 0.5f);
        furi_delay_ms(70);
        furi_hal_speaker_stop();
        if(furi_hal_speaker_is_mine()) {
            furi_hal_speaker_release();
        }
    }
}

static void __attribute__((used)) celebrity_sound_gotit(CelebrityApp* game) {
    if(!game->sounds_enabled) return;
    if(furi_hal_speaker_is_mine() || furi_hal_speaker_acquire(30)) {
        furi_hal_speaker_start(200.0f, 0.5f);
        furi_delay_ms(50);
        furi_hal_speaker_stop();
        furi_delay_ms(30);
        furi_hal_speaker_start(300.0f, 0.5f);
        furi_delay_ms(50);
        furi_hal_speaker_stop();
        furi_delay_ms(30);
        furi_hal_speaker_start(400.0f, 0.5f);
        furi_delay_ms(50);
        furi_hal_speaker_stop();
        if(furi_hal_speaker_is_mine()) {
            furi_hal_speaker_release();
        }
    }
}

/* Three flat beeps, so a pause is audible without looking at the screen. */
static void __attribute__((used)) celebrity_sound_pause(CelebrityApp* game) {
    if(!game->sounds_enabled) return;
    if(furi_hal_speaker_is_mine() || furi_hal_speaker_acquire(30)) {
        for(int i = 0; i < 3; i++) {
            furi_hal_speaker_start(880.0f, 0.5f);
            furi_delay_ms(60);
            furi_hal_speaker_stop();
            furi_delay_ms(60);
        }
        if(furi_hal_speaker_is_mine()) {
            furi_hal_speaker_release();
        }
    }
}

/* Put a different name on screen, drawn uniformly at random from the names that
 * are still unguessed. This does not step through anything: the pool is a set,
 * not an ordered list, so the name shown next bears no relation to the one shown
 * before, beyond never repeating a guessed name within a round. That is what
 * makes every turn a fresh sequence from wherever it happens to begin.
 *
 * `word_index` is the slot currently on screen, so this replaces it with the
 * drawn slot. Candidates are counted directly rather than tracked, which is what
 * avoids the old off-by-one that skipped a candidate and never reached the last
 * name. */
static void __attribute__((used)) celebrity_pick_unused(CelebrityApp* game) {
    uint8_t candidates = 0;
    for(uint8_t i = 0; i < num_words; i++) {
        if(game->in_pool[i] && !game->used[i] && i != game->word_index) candidates++;
    }

    if(candidates == 0) {
        /* Nothing left to draw. If the name on screen has been guessed the game
         * is over; otherwise it is the last unguessed one, so stay on it. */
        if(game->used[game->word_index]) {
            game->state = StateGameOver;
            game->game_over_sound_pending = true;
        }
        return;
    }

    uint8_t target = rand() % candidates;
    uint8_t found = 0;
    for(uint8_t i = 0; i < num_words; i++) {
        if(game->in_pool[i] && !game->used[i] && i != game->word_index) {
            if(found == target) {
                game->word_index = i;
                break;
            }
            found++;
        }
    }
}

static CelebrityApp* celebrity_context_alloc(void) {
    CelebrityApp* app = malloc(sizeof(CelebrityApp));
    furi_assert(app != NULL);

    app->gui = furi_record_open(RECORD_GUI);

    app->view_dispatcher = view_dispatcher_alloc();

    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, celebrity_app_navigation_event_callback);

    app->game_view = view_alloc();
    /* Draw callback gets the model; input callback gets the context. */
    view_allocate_model(app->game_view, ViewModelTypeLockFree, sizeof(CelebrityApp*));
    *(CelebrityApp**)view_get_model(app->game_view) = app;
    view_set_draw_callback(app->game_view, celebrity_game_view_draw_callback);
    view_set_input_callback(app->game_view, celebrity_game_view_input_callback);
    view_set_context(app->game_view, app);

    app->title_menu = submenu_alloc();
    /* The header is the app's title, so it comes from the strings file like the
     * other UI text rather than being compiled in. As with How to play and About,
     * a missing key reports itself instead of falling back to a built-in copy
     * that would quietly drift from the file. submenu_set_header copies the
     * string, so loading it into a local buffer is enough. */
    {
        char title[TITLE_MAX];
        if(!celebrity_load_string("Title", title, sizeof(title))) {
            snprintf(title, sizeof(title), STRINGS_FAILED);
        }
        submenu_set_header(app->title_menu, title);
    }
    submenu_add_item(app->title_menu, "Start", 0, title_menu_callback, app);
    submenu_add_item(app->title_menu, "Settings", 1, title_menu_callback, app);

    app->settings_menu = submenu_alloc();
    submenu_add_item(app->settings_menu, "Sounds: ON", 0, settings_menu_callback, app);
    submenu_add_item(app->settings_menu, "Timer: 30s", 1, settings_menu_callback, app);
    submenu_add_item(app->settings_menu, "Count: 40", 2, settings_menu_callback, app);
    submenu_add_item(app->settings_menu, "Teams: 2", 3, settings_menu_callback, app);
    submenu_add_item(app->settings_menu, "People: All", 4, settings_menu_callback, app);
    submenu_add_item(app->settings_menu, "How to play", 5, settings_menu_callback, app);
    submenu_add_item(app->settings_menu, "About", 6, settings_menu_callback, app);

    app->people_menu = submenu_alloc();

    /* View ids are not required to be contiguous. 2 and 3 were the text_box,
     * which the wrapped-page renderer replaced. */
    view_dispatcher_add_view(
        app->view_dispatcher, 0, submenu_get_view(app->title_menu));
    view_dispatcher_add_view(
        app->view_dispatcher, 1, submenu_get_view(app->settings_menu));
    view_dispatcher_add_view(
        app->view_dispatcher, 4, app->game_view);
    view_dispatcher_add_view(
        app->view_dispatcher, 5, submenu_get_view(app->people_menu));

    app->sounds_enabled = true;
    app->num_celebrities = DEFAULT_NUM_CELEBRITIES;
    app->team_count = DEFAULT_TEAM_COUNT;
    app->game_timer_seconds = TIMER_SECONDS;
    app->running = true;
    app->state = StateTitle;
    app->word_index = 0;
    app->current_team = 0;
    for(uint8_t i = 0; i < TEAM_MAX; i++) app->team_score[i] = 0;

    /* Not known yet. Without this the startup Count row could read whatever the
     * heap happened to hold when a filter was saved. */
    app->names_available = 0;
    app->names_available_valid = false;

    celebrity_settings_load(app);
    /* Rows were created with default labels; show the values we just loaded. */
    celebrity_update_settings_labels(app);

    /* Start the countdown thread only after the fields it reads are initialized.
     * context_free() joins it, so it must always be allocated once we get here. */
    app->game_thread = furi_thread_alloc_ex(
        "CelebrityTimer", 1024, celebrity_timer_thread_callback, app);
    furi_thread_start(app->game_thread);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    view_dispatcher_switch_to_view(app->view_dispatcher, 0);

    return app;
}

static void celebrity_context_free(CelebrityApp* app) {
    furi_assert(app != NULL);

    celebrity_settings_save(app);

    app->running = false;
    furi_thread_join(app->game_thread);
    furi_thread_free(app->game_thread);

    view_dispatcher_stop(app->view_dispatcher);

    /* view_dispatcher_free() asserts that no views remain registered,
     * so they must all be removed before freeing the dispatcher. */
    view_dispatcher_remove_view(app->view_dispatcher, 0);
    view_dispatcher_remove_view(app->view_dispatcher, 1);
    view_dispatcher_remove_view(app->view_dispatcher, 4);
    view_dispatcher_remove_view(app->view_dispatcher, 5);
    view_dispatcher_free(app->view_dispatcher);

    submenu_free(app->title_menu);
    submenu_free(app->settings_menu);
    submenu_free(app->people_menu);

    /* view_free() frees the model too */
    view_free(app->game_view);

    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t celebrity_app(void* p) {
    UNUSED(p);

    /* Before anything can read it: the only run that does any work here is the
     * first one after the .fap is installed. */
    celebrity_install_database();

    /* The roster is drawn per round (see title_menu_callback), not here, so
     * each game gets a fresh sample rather than the same set every time. */
    CelebrityApp* app = celebrity_context_alloc();

    view_dispatcher_run(app->view_dispatcher);

    celebrity_context_free(app);

    return 0;
}