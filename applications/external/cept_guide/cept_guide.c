#include "band_sections.h"
#include "cept_font.h"
#include "database.h"
#include "display_text.h"

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/text_input.h>
#include <gui/view_dispatcher.h>
#include <storage/storage.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DATA_DIR      EXT_PATH("apps_data/cept_guide")
#define DATA_FILE     DATA_DIR "/cept.dat"
#define KODE_FILE     EXT_PATH("Apps/cept_guide/data/cept.dat")
#define SETTINGS_FILE DATA_DIR "/settings.bin"
#define SETTINGS_TEMP DATA_DIR "/settings.tmp"

enum {
    Rows = 5,
    Favorites = 8,
    SavedName = 96,
    PrefixChoices = 32,
    NoClass = 255,
    QueryBytes = 33,
    OldCallsignBytes = 17,
};
enum {
    GuideView,
    KeyboardView
};

typedef enum {
    Loading,
    Error,
    Home,
    Countries,
    Class,
    Country,
    CountryInfo,
    Section,
    Notes,
    Details,
    Prefixes,
    PrefixText,
    Settings,
    BandFilter,
    ScreenCount
} Screen;

typedef struct {
    char magic[8];
    uint64_t hidden;
    char last[SavedName];
    char favorites[Favorites][SavedName];
    char callsign[CEPT_CALLSIGN_MAX + 1];
    char query[QueryBytes];
    uint8_t licence;
    uint8_t english;
} Preferences;

typedef struct {
    CeptHeader header;
    char rows[Rows][CEPT_LINE_BYTES];
    char footer[CEPT_LINE_BYTES];
    int active;
} Frame;

typedef struct {
    ViewDispatcher* dispatcher;
    View* view;
    TextInput* keyboard;
    Storage* storage;
    File* file;
    CeptDatabase db;
    Preferences prefs;
    char* names[CEPT_COUNTRIES];
    char* keys[CEPT_COUNTRIES];
    unsigned matches[CEPT_COUNTRIES];
    unsigned match_count;
    unsigned country;
    unsigned pending;
    Screen screen;
    Screen country_return;
    Screen class_return;
    Screen detail_return;
    Screen notes_return;
    Screen prefix_return;
    unsigned position[ScreenCount];
    char* bands;
    char* details;
    CeptText band_heading;
    CeptText section_body;
    CeptText section_notes;
    CeptText common_notes;
    unsigned section;
    unsigned sections;
    CeptPrefixChoice prefixes[PrefixChoices];
    size_t prefix_count;
    char prefix[CEPT_PREFIX_MAX + 1];
    FuriString* section_text;
    FuriString* note_text;
    FuriString* prefix_text;
    char input[QueryBytes];
    bool editing_callsign;
    bool reading_error;
    bool save_error;
    bool more_text;
    bool database_error;
} Guide;

static const char settings_magic[8] = {'C', 'E', 'P', 'T', 'S', '0', '2', 0};
static const char old_settings_magic[8] = {'C', 'E', 'P', 'T', 'S', '0', '1', 0};
static const uint64_t band_mask = (UINT64_C(1) << CEPT_BAND_COUNT) - 1;

static const char* tr(const Guide* app, const char* german, const char* english) {
    return app->prefs.english ? english : german;
}

static const char* class_name(const Guide* app, unsigned licence) {
    static const char* const german[] = {"A", "E", "N"};
    static const char* const english[] = {"Full", "Novice", "Entry"};
    return tr(app, german[licence], english[licence]);
}

static CeptText span(const char* text) {
    return (CeptText){text, text ? strlen(text) : 0};
}

static void label(char output[CEPT_LINE_BYTES], const char* text) {
    CeptText source = span(text);
    cept_display_line(&source, CEPT_COLUMNS, output);
}

static bool read_at(void* source, uint32_t offset, void* buffer, size_t size) {
    File* file = source;
    return (storage_file_tell(file) == offset || storage_file_seek(file, offset, true)) &&
           storage_file_read(file, buffer, size) == size;
}

static char* read_field(Guide* app, unsigned country, unsigned column) {
    size_t size = cept_field_size(&app->db, country, column);
    if(!size) return NULL;
    char* result = malloc(size);
    if(result && !cept_field(&app->db, country, column, result, size)) {
        free(result);
        result = NULL;
    }
    return result;
}

static bool load_settings(Guide* app, const char* path) {
    File* file = storage_file_alloc(app->storage);
    Preferences* prefs = &app->prefs;
    bool ok = false;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t size = storage_file_size(file);
        if(size == sizeof(*prefs)) {
            ok = storage_file_read(file, prefs, sizeof(*prefs)) == sizeof(*prefs) &&
                 !memcmp(prefs->magic, settings_magic, sizeof(settings_magic));
        } else {
            const size_t common = offsetof(Preferences, callsign);
            const size_t alignment = _Alignof(Preferences);
            struct {
                char callsign[OldCallsignBytes];
                char query[QueryBytes];
                uint8_t licence;
                uint8_t english;
            } old;
            size_t old_size = (common + sizeof(old) + alignment - 1) / alignment * alignment;
            if(size == old_size && storage_file_read(file, prefs, common) == common &&
               !memcmp(prefs->magic, old_settings_magic, sizeof(old_settings_magic)) &&
               storage_file_read(file, &old, sizeof(old)) == sizeof(old)) {
                memset(prefs->callsign, 0, sizeof(prefs->callsign));
                memcpy(prefs->callsign, old.callsign, sizeof(old.callsign) - 1);
                memcpy(prefs->query, old.query, sizeof(old.query));
                prefs->licence = old.licence;
                prefs->english = old.english;
                memcpy(prefs->magic, settings_magic, sizeof(settings_magic));
                ok = true;
            }
        }
    }
    storage_file_free(file);
    if(!ok) return false;
    prefs->hidden &= band_mask;
    prefs->english = !!prefs->english;
    if(prefs->licence >= CEPT_CLASSES) prefs->licence = NoClass;
    prefs->last[sizeof(prefs->last) - 1] = '\0';
    prefs->callsign[sizeof(prefs->callsign) - 1] = '\0';
    prefs->query[sizeof(prefs->query) - 1] = '\0';
    for(unsigned i = 0; i < Favorites; ++i)
        prefs->favorites[i][SavedName - 1] = '\0';
    return true;
}

static void save_settings(Guide* app) {
    File* file = storage_file_alloc(app->storage);
    bool ok = storage_file_open(file, SETTINGS_TEMP, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(file, &app->prefs, sizeof(app->prefs)) == sizeof(app->prefs) &&
              storage_file_sync(file);
    storage_file_free(file);
    if(ok) ok = storage_common_rename(app->storage, SETTINGS_TEMP, SETTINGS_FILE) == FSE_OK;
    app->save_error = !ok;
}

static void clear_country(Guide* app) {
    free(app->bands);
    free(app->details);
    app->bands = NULL;
    app->details = NULL;
    app->prefix_count = 0;
    app->prefix[0] = '\0';
    app->common_notes = (CeptText){0};
}

static void clear_database(Guide* app) {
    clear_country(app);
    for(unsigned i = 0; i < CEPT_COUNTRIES; ++i) {
        free(app->names[i]);
        free(app->keys[i]);
        app->names[i] = NULL;
        app->keys[i] = NULL;
    }
    storage_file_close(app->file);
    app->db.countries = 0;
}

static bool load_database(Guide* app) {
    clear_database(app);
    app->database_error = false;
    if(!storage_file_open(app->file, DATA_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_get_error(app->file) != FSE_NOT_EXIST) return false;
        if(!storage_file_open(app->file, KODE_FILE, FSAM_READ, FSOM_OPEN_EXISTING)) return false;
    }
    uint64_t size = storage_file_size(app->file);
    app->database_error = true;
    if(size <= CEPT_MAX_FILE && cept_open(&app->db, read_at, app->file, (uint32_t)size)) {
        for(unsigned i = 0; i < app->db.countries; ++i) {
            app->names[i] = read_field(app, i, CeptName);
            app->keys[i] = read_field(app, i, CeptSearchKey);
            if(!app->names[i] || !app->keys[i]) {
                clear_database(app);
                return false;
            }
        }
        return true;
    }
    clear_database(app);
    return false;
}

static void country_label(char output[CEPT_LINE_BYTES], const char* name) {
    const char* suffix = strstr(name, " - ITU Region ");
    if(!suffix) {
        label(output, name);
        return;
    }
    CeptText short_name = {name, (size_t)(suffix - name)};
    cept_display_line(&short_name, CEPT_COLUMNS - 8, output);
    size_t used = strlen(output);
    snprintf(output + used, CEPT_LINE_BYTES - used, " / ITU %.1s", suffix + 14);
}

static unsigned find_name(const Guide* app, const char* name) {
    for(unsigned i = 0; i < app->db.countries; ++i) {
        if(!strcmp(app->names[i], name)) return i;
    }
    return app->db.countries;
}

static int favorite(const Guide* app) {
    const char* name = app->names[app->country];
    for(unsigned i = 0; i < Favorites; ++i) {
        if(!strcmp(app->prefs.favorites[i], name)) return (int)i;
    }
    return -1;
}

static void toggle_favorite(Guide* app) {
    const char* name = app->names[app->country];
    int selected = favorite(app);
    if(selected >= 0) {
        for(unsigned i = (unsigned)selected; i + 1 < Favorites; ++i) {
            memcpy(app->prefs.favorites[i], app->prefs.favorites[i + 1], SavedName);
        }
        app->prefs.favorites[Favorites - 1][0] = '\0';
    } else if(strlen(name) < SavedName) {
        memmove(app->prefs.favorites[1], app->prefs.favorites[0], (Favorites - 1) * SavedName);
        strcpy(app->prefs.favorites[0], name);
    }
    save_settings(app);
}

static void prefix_path(const Guide* app, char path[80]) {
    uint64_t hash = UINT64_C(14695981039346656037) ^ app->prefs.licence;
    for(const unsigned char* s = (const unsigned char*)app->names[app->country]; *s; ++s) {
        hash = (hash ^ *s) * UINT64_C(1099511628211);
    }
    snprintf(
        path,
        80,
        DATA_DIR "/p%08lx%08lx.txt",
        (unsigned long)(hash >> 32),
        (unsigned long)(hash & UINT32_MAX));
}

static void load_prefix(Guide* app) {
    app->prefix[0] = '\0';
    if(app->prefix_count == 1) strcpy(app->prefix, app->prefixes[0].code);
    if(app->prefix_count < 2) return;
    char path[80], code[CEPT_PREFIX_MAX + 1] = {0};
    prefix_path(app, path);
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(file);
        if(size == 0 || size >= sizeof(code) ||
           storage_file_read(file, code, (size_t)size) != (size_t)size)
            code[0] = '\0';
    }
    storage_file_free(file);
    for(size_t i = 0; i < app->prefix_count; ++i) {
        if(!strcmp(app->prefixes[i].code, code)) strcpy(app->prefix, code);
    }
}

static bool save_prefix(Guide* app, unsigned index) {
    char path[80], temporary[sizeof(path) + sizeof(".tmp")];
    prefix_path(app, path);
    snprintf(temporary, sizeof(temporary), "%s.tmp", path);
    const char* code = app->prefixes[index].code;
    size_t size = strlen(code);
    File* file = storage_file_alloc(app->storage);
    bool ok = storage_file_open(file, temporary, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(file, code, size) == size && storage_file_sync(file);
    storage_file_free(file);
    if(ok) ok = storage_common_rename(app->storage, temporary, path) == FSE_OK;
    if(ok) strcpy(app->prefix, code);
    app->save_error = !ok;
    return ok;
}

static bool common_band(CeptBand band) {
    static const char name[] = "Notes for all bands";
    return band.heading.length == sizeof(name) - 1 &&
           !memcmp(band.heading.text, name, sizeof(name) - 1);
}

static bool next_visible_band(const Guide* app, CeptText* source, CeptBand* out, uint64_t* seen) {
    while(source->length) {
        CeptBand band = cept_take_band(source);
        if(common_band(band) || !band.heading.length) continue;
        if(band.known >= 0) {
            uint64_t bit = UINT64_C(1) << band.known;
            if((*seen | app->prefs.hidden) & bit) continue;
            *seen |= bit;
        } else if(app->prefs.hidden == band_mask) {
            continue;
        }
        *out = band;
        return true;
    }
    return false;
}

static bool band_at(const Guide* app, unsigned index, CeptBand* out) {
    CeptText source = span(app->bands);
    uint64_t seen = 0;
    while(next_visible_band(app, &source, out, &seen)) {
        if(!index--) return true;
    }
    return false;
}

static unsigned band_count(const Guide* app) {
    CeptText source = span(app->bands);
    uint64_t seen = 0;
    CeptBand band;
    unsigned count = 0;
    while(next_visible_band(app, &source, &band, &seen))
        ++count;
    return count;
}

static void display_section(Guide* app, const CeptSection* section) {
    app->band_heading = section->heading;
    app->section_body = section->body;
    app->section_notes = section->notes;
    if(!section->combined) return;

    CeptText lower_unit = section->lower.unit;
    CeptText upper_unit = section->upper.unit;
    furi_string_printf(
        app->section_text, "%.*s", (int)section->lower.number.length, section->lower.number.text);
    if(lower_unit.length != upper_unit.length ||
       memcmp(lower_unit.text, upper_unit.text, lower_unit.length)) {
        furi_string_cat_printf(
            app->section_text, " %.*s", (int)lower_unit.length, lower_unit.text);
    }
    furi_string_cat_printf(
        app->section_text,
        " - %.*s %.*s%.*s\n%.*s",
        (int)section->upper.number.length,
        section->upper.number.text,
        (int)upper_unit.length,
        upper_unit.text,
        (int)section->range_suffix.length,
        section->range_suffix.text,
        (int)section->privileges.length,
        section->privileges.text);
    app->section_body = span(furi_string_get_cstr(app->section_text));
}

static void select_section(Guide* app) {
    CeptBand selected;
    app->sections = 0;
    app->section_body = app->section_notes = (CeptText){0};
    if(!band_at(app, app->position[Country], &selected)) return;
    CeptSections sections = {.bands = span(app->bands), .selected = selected};
    CeptSection section;
    while(cept_next_section(&sections, &section)) {
        if(app->sections++ == app->section) display_section(app, &section);
    }
}

static void filter_countries(Guide* app, const char* query) {
    char folded[sizeof(app->prefs.query)];
    size_t used = 0;
    for(size_t i = 0; query[i] && used < sizeof(folded) - 1; ++i) {
        char ch = query[i];
        if(ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if(ch == ' ' && (!used || folded[used - 1] == ' ')) continue;
        folded[used++] = ch;
    }
    if(used && folded[used - 1] == ' ') --used;
    folded[used] = '\0';
    app->match_count = 0;
    for(unsigned i = 0; i < app->db.countries; ++i) {
        if(strstr(app->keys[i], folded)) app->matches[app->match_count++] = i;
    }
    app->position[Countries] = 0;
}

static void visit(Guide* app, unsigned country) {
    if(country >= app->db.countries) return;
    if(app->prefs.licence == NoClass) {
        app->pending = country;
        app->class_return = app->screen;
        app->position[Class] = 0;
        app->screen = Class;
        return;
    }
    clear_country(app);
    app->country = country;
    app->bands = read_field(app, country, CeptBands + app->prefs.licence);
    app->details = read_field(app, country, CeptDetails + app->prefs.licence);
    app->reading_error = !app->bands || !app->details;
    if(!app->reading_error) {
        app->prefix_count = cept_prefix_choices(app->details, app->prefixes, PrefixChoices);
        load_prefix(app);
        CeptText source = span(app->bands);
        if(source.length) {
            CeptBand first = cept_take_band(&source);
            if(common_band(first)) app->common_notes = first.body;
        }
        const char* name = app->names[country];
        if(strcmp(name, app->prefs.last) && strlen(name) < sizeof(app->prefs.last)) {
            strcpy(app->prefs.last, name);
            save_settings(app);
        }
    }
    app->position[Country] = 0;
    app->screen = Country;
}

typedef enum {
    OpenCountry,
    OpenAll,
    FindCountry,
    OpenSettings
} HomeAction;
typedef struct {
    HomeAction action;
    unsigned country;
} HomeItem;

static unsigned home_items(const Guide* app, HomeItem items[Favorites + 4]) {
    unsigned count = 0;
    unsigned last = find_name(app, app->prefs.last);
    if(last < app->db.countries) items[count++] = (HomeItem){OpenCountry, last};
    for(unsigned i = 0; i < Favorites; ++i) {
        unsigned country = find_name(app, app->prefs.favorites[i]);
        if(country < app->db.countries && country != last) {
            items[count++] = (HomeItem){OpenCountry, country};
        }
    }
    items[count++] = (HomeItem){OpenAll, 0};
    items[count++] = (HomeItem){FindCountry, 0};
    items[count++] = (HomeItem){OpenSettings, 0};
    return count;
}

static unsigned menu_count(const Guide* app) {
    switch(app->screen) {
    case Home: {
        HomeItem items[Favorites + 4];
        return home_items(app, items);
    }
    case Countries:
        return app->match_count;
    case Class:
        return CEPT_CLASSES;
    case Country:
        return app->reading_error ? 0 : band_count(app) + 1;
    case CountryInfo:
        return app->common_notes.length ? 4 : 3;
    case Prefixes:
        return app->prefix_count + 1;
    case Settings:
        return 5;
    case BandFilter:
        return CEPT_BAND_COUNT + 1;
    default:
        return 0;
    }
}

static void menu_label(Guide* app, unsigned item, char out[CEPT_LINE_BYTES]) {
    const char* text = "";
    char buffer[96];
    switch(app->screen) {
    case Home: {
        HomeItem items[Favorites + 4];
        home_items(app, items);
        switch(items[item].action) {
        case OpenCountry:
            country_label(out, app->names[items[item].country]);
            return;
        case OpenAll:
            text = tr(app, "Alle Länder", "All countries");
            break;
        case FindCountry:
            text = tr(app, "Land suchen", "Find country");
            break;
        case OpenSettings:
            text = tr(app, "Einstellungen", "Settings");
            break;
        }
        break;
    }
    case Countries:
        country_label(out, app->names[app->matches[item]]);
        return;
    case Class:
        text = class_name(app, item);
        break;
    case Country: {
        CeptBand band;
        if(band_at(app, item, &band)) {
            if(band.known >= 0)
                label(out, cept_band_names[band.known]);
            else
                cept_display_line(&band.heading, CEPT_COLUMNS, out);
            return;
        }
        text = tr(app, "Landinfo", "Country info");
        break;
    }
    case CountryInfo:
        if(item == 0)
            text = tr(app, "Gastbetrieb / Details", "Guest operation / Details");
        else if(item == 1) {
            text = tr(app, "Rufzeichenpräfixe", "Call sign prefixes");
        } else if(item == 2) {
            text = favorite(app) >= 0 ? tr(app, "Favorit entfernen", "Remove favorite") :
                                        tr(app, "Als Favorit merken", "Add to favorites");
        } else {
            text = tr(app, "Auflagen für alle Bänder", "Notes for all bands");
        }
        break;
    case Prefixes:
        if(item < app->prefix_count) {
            size_t used = strlen(app->prefixes[item].code) + 1;
            snprintf(out, CEPT_LINE_BYTES, "%s/", app->prefixes[item].code);
            CeptText annotation = cept_prefix_annotation(app->prefixes, app->prefix_count, item);
            if(annotation.length) {
                char region[CEPT_LINE_BYTES];
                cept_display_line(&annotation, CEPT_COLUMNS - used - 1, region);
                out[used] = ' ';
                strcpy(out + used + 1, region);
            }
            return;
        } else {
            text = tr(app, "Angaben aus der Quelle", "Source paragraphs");
        }
        break;
    case Settings:
        if(item == 0) {
            snprintf(
                buffer,
                sizeof(buffer),
                "%s %s",
                tr(app, "Klasse", "Licence"),
                app->prefs.licence == NoClass ? "?" : class_name(app, app->prefs.licence));
            text = buffer;
        } else if(item == 1) {
            text = tr(app, "Bandauswahl", "Visible bands");
        } else if(item == 2) {
            text = tr(app, "Eigenes Rufzeichen", "Home call sign");
        } else if(item == 3) {
            text = tr(app, "Sprache: Deutsch", "Language: English");
        } else {
            text = tr(app, "SD-Daten neu lesen", "Reload SD data");
        }
        break;
    case BandFilter:
        if(!item)
            text = tr(app, "Alle aktivieren", "Show all bands");
        else {
            bool hidden = app->prefs.hidden & (UINT64_C(1) << (item - 1));
            snprintf(
                buffer, sizeof(buffer), "[%c] %s", hidden ? ' ' : 'x', cept_band_names[item - 1]);
            text = buffer;
        }
        break;
    default:
        break;
    }
    label(out, text);
}

static unsigned body_rows(const Frame* frame) {
    return Rows - (frame->header.second[0] != '\0');
}

static void text_frame(Guide* app, Frame* frame, CeptText text, unsigned rows) {
    char discarded[CEPT_LINE_BYTES];
    for(unsigned i = 0; text.length && i < app->position[app->screen] * rows; ++i) {
        cept_display_line(&text, CEPT_COLUMNS, discarded);
    }
    for(unsigned i = 0; i < rows && text.length; ++i) {
        cept_display_line(&text, CEPT_COLUMNS, frame->rows[i]);
    }
    app->more_text = text.length != 0;
}

static bool country_screen(Screen screen) {
    return screen == Country || screen == CountryInfo || screen == Section || screen == Notes ||
           screen == Details;
}

static void render(Guide* app) {
    Frame frame = {.active = -1};
    const char* title = "CEPT Guide";
    const char* footer = "OK";
    char header[CEPT_LINE_BYTES];
    CeptText body = {0};
    app->more_text = false;
    switch(app->screen) {
    case Loading:
        label(frame.rows[1], tr(app, "Prüfe cept.dat ...", "Checking cept.dat ..."));
        footer = "";
        break;
    case Error:
        if(app->database_error) {
            label(frame.rows[0], tr(app, "cept.dat ungültig", "Invalid cept.dat"));
            label(frame.rows[2], tr(app, "SD-Datei prüfen", "Check the SD file"));
        } else {
            label(frame.rows[0], tr(app, "cept.dat nicht lesbar", "Cannot read cept.dat"));
            label(frame.rows[2], "SD:/apps_data/");
            label(frame.rows[3], "cept_guide/cept.dat");
        }
        footer = tr(app, "OK Neu laden", "OK Retry");
        break;
    case Home:
        footer = app->db.edition;
        break;
    case Countries:
        title = tr(app, "Länder", "Countries");
        footer = tr(app, "< > A-Z   OK Öffnen", "< > A-Z   OK Open");
        if(!app->match_count) {
            label(frame.rows[1], tr(app, "Keine Treffer", "No matches"));
            footer = tr(app, "OK Suchen", "OK Search");
        }
        break;
    case Class:
        title = tr(app, "Lizenzklasse", "Licence class");
        break;
    case Country:
    case CountryInfo:
        country_label(header, app->names[app->country]);
        title = header;
        if(app->screen == Country) {
            footer = app->prefix_count > 1 ?
                         tr(app, "OK Band  OK lang Präfix", "OK Band  Hold OK: Prefix") :
                         tr(app, "OK Band   > Landinfo", "OK Band   > Country info");
            if(app->reading_error) {
                label(frame.rows[0], tr(app, "Lesefehler", "Read error"));
                label(frame.rows[1], tr(app, "OK Erneut versuchen", "OK Retry"));
            } else if(!band_count(app)) {
                label(
                    frame.rows[1],
                    *app->bands ? tr(app, "Bänder ausgeblendet", "Bands hidden") :
                                  tr(app, "Keine Bandangaben", "No bands in source"));
                footer = tr(app, "OK Landinfo", "OK Country info");
            }
        }
        break;
    case Section: {
        int known = cept_band_index(app->band_heading);
        bool notes = app->section_notes.length || app->common_notes.length;
        snprintf(
            header,
            sizeof(header),
            "%s %u/%u %s%s",
            known >= 0 ? cept_band_names[known] : tr(app, "Band", "Band"),
            app->section + 1,
            app->sections,
            class_name(app, app->prefs.licence),
            notes ? " *" : "");
        title = header;
        body = app->section_body;
        if(!body.length && known < 0) body = app->band_heading;
        if(!body.length) body = span(tr(app, "Siehe Anmerkungen", "See notes"));
        break;
    }
    case Notes:
        title = tr(app, "Anmerkungen", "Notes");
        body = span(furi_string_get_cstr(app->note_text));
        footer = tr(app, "^v Text  OK Details", "^v Text  OK Details");
        break;
    case Details:
        title = tr(app, "Gastbetrieb / Details", "Guest operation");
        body = span(furi_string_get_cstr(app->prefix_text));
        footer = tr(app, "^v Seiten", "^v Pages");
        break;
    case Prefixes:
        title = tr(app, "Präfix wählen", "Select prefix");
        footer = tr(app, "OK Wählen   > Text", "OK Select   > Text");
        break;
    case PrefixText:
        title = tr(app, "Rufzeichenpräfixe", "Call sign prefixes");
        body = span(furi_string_get_cstr(app->prefix_text));
        footer = tr(app, "^v Seiten", "^v Pages");
        break;
    case Settings:
        title = tr(app, "Einstellungen", "Settings");
        break;
    case BandFilter:
        title = tr(app, "Sichtbare Bänder", "Visible bands");
        footer = tr(app, "OK Umschalten", "OK Toggle");
        break;
    default:
        break;
    }
    bool show_callsign = country_screen(app->screen) || app->screen == Prefixes;
    const char* callsign = show_callsign ? app->prefs.callsign : "";
    cept_header(&frame.header, title, app->prefix, callsign);
    if(app->screen == Prefixes && !*callsign && *app->prefix) {
        snprintf(frame.header.right, sizeof(frame.header.right), "%s/", app->prefix);
    }
    unsigned rows = body_rows(&frame);
    bool scroll_hint = app->screen == Section && app->position[Section];
    text_frame(app, &frame, body, rows - scroll_hint);
    if(app->screen == Section && app->more_text && !scroll_hint) {
        scroll_hint = true;
        text_frame(app, &frame, body, rows - 1);
    }
    if(scroll_hint) label(frame.rows[rows - 1], tr(app, "^v lang: Text", "Hold ^v: Text"));
    if(app->save_error) {
        label(frame.footer, tr(app, "SD: Speichern fehlgeschl.", "SD: save failed"));
    } else if(app->screen == Section) {
        CeptBand another_band;
        cept_section_footer(
            frame.footer,
            app->prefs.english,
            app->sections > 1,
            band_at(app, 1, &another_band),
            app->section_notes.length || app->common_notes.length,
            app->prefix_count > 1);
    } else {
        label(frame.footer, footer);
    }
    unsigned count = menu_count(app);
    unsigned* selected = &app->position[app->screen];
    if(count) {
        if(*selected >= count) *selected = count - 1;
        unsigned start = *selected / rows * rows;
        for(unsigned i = 0; i < rows && start + i < count; ++i) {
            menu_label(app, start + i, frame.rows[i]);
        }
        frame.active = (int)(*selected - start);
    }
    with_view_model(app->view, Frame * model, { *model = frame; }, true);
}

static void draw(Canvas* canvas, void* model) {
    const Frame* frame = model;
    canvas_clear(canvas);
    canvas_set_custom_u8g2_font(canvas, cept_font);
    canvas_draw_str(canvas, 1, 8, frame->header.title);
    canvas_draw_str_aligned(canvas, 127, 8, AlignRight, AlignBottom, frame->header.right);
    if(frame->header.second[0]) {
        if(frame->header.second_right) {
            canvas_draw_str_aligned(
                canvas, 127, 16, AlignRight, AlignBottom, frame->header.second);
        } else {
            canvas_draw_str(canvas, 1, 16, frame->header.second);
        }
    }
    unsigned rows = body_rows(frame);
    int start = 12 + (Rows - rows) * 8;
    canvas_draw_line(canvas, 0, start - 2, 127, start - 2);
    for(unsigned i = 0; i < rows; ++i) {
        int y = start + i * 8;
        if((int)i == frame->active) {
            canvas_draw_box(canvas, 0, y, 128, 8);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 1, y + 6, frame->rows[i]);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_line(canvas, 0, 53, 127, 53);
    canvas_draw_str(canvas, 1, 62, frame->footer);
}

static void open_screen(Guide* app, Screen screen) {
    app->position[screen] = 0;
    app->screen = screen;
}

static void reload_database(Guide* app) {
    open_screen(app, Loading);
    render(app);
    open_screen(app, load_database(app) ? Home : Error);
}

static void fill_details(Guide* app) {
    furi_string_printf(
        app->prefix_text,
        "%s\n%s %s\n%s\n\n%s",
        app->names[app->country],
        tr(app, "PDF-Ausgabe", "PDF edition"),
        app->db.edition,
        class_name(app, app->prefs.licence),
        app->details);
}

static void open_details(Guide* app) {
    app->detail_return = app->screen;
    fill_details(app);
    open_screen(app, Details);
}

static void open_notes(Guide* app, bool section) {
    app->notes_return = app->screen;
    furi_string_reset(app->note_text);
    if(section && app->section_notes.length) {
        furi_string_cat_printf(
            app->note_text, "%.*s", (int)app->section_notes.length, app->section_notes.text);
    }
    if(app->common_notes.length) {
        furi_string_cat_printf(
            app->note_text,
            "%s%s\n%.*s",
            furi_string_empty(app->note_text) ? "" : "\n\n",
            tr(app, "Für alle Bänder", "For all bands"),
            (int)app->common_notes.length,
            app->common_notes.text);
    }
    open_screen(app, Notes);
}

static void open_prefix_text(Guide* app, unsigned item) {
    furi_string_reset(app->prefix_text);
    if(item < app->prefix_count) {
        CeptText paragraph = app->prefixes[item].paragraph;
        furi_string_printf(app->prefix_text, "%.*s", (int)paragraph.length, paragraph.text);
    } else {
        for(unsigned i = 0; i < 3; ++i) {
            CeptText section = cept_prefix_sections(app->details, i);
            if(!section.length) continue;
            furi_string_cat_printf(
                app->prefix_text,
                "%s%.*s",
                furi_string_empty(app->prefix_text) ? "" : "\n\n",
                (int)section.length,
                section.text);
        }
    }
    if(furi_string_empty(app->prefix_text)) {
        furi_string_set(
            app->prefix_text, tr(app, "Keine Präfixe angegeben", "No prefixes listed"));
    }
    open_screen(app, PrefixText);
}

static void open_prefixes(Guide* app) {
    app->prefix_return = app->screen;
    open_screen(app, Prefixes);
    for(unsigned i = 0; i < app->prefix_count; ++i) {
        if(!strcmp(app->prefix, app->prefixes[i].code)) app->position[Prefixes] = i;
    }
}

static void return_from_prefixes(Guide* app) {
    app->screen = app->prefix_return;
    if(app->screen == Details) fill_details(app);
}

static void keyboard_done(void* context) {
    Guide* app = context;
    if(app->editing_callsign) {
        for(char* ch = app->input; *ch; ++ch) {
            if(*ch >= 'a' && *ch <= 'z') *ch -= 'a' - 'A';
        }
        strcpy(app->prefs.callsign, app->input);
    } else {
        strcpy(app->prefs.query, app->input);
        filter_countries(app, app->prefs.query);
        open_screen(app, Countries);
    }
    save_settings(app);
    view_dispatcher_switch_to_view(app->dispatcher, GuideView);
    render(app);
}

static bool callsign_valid(const char* text, FuriString* error, void* context) {
    Guide* app = context;
    for(; *text; ++text) {
        if((*text >= 'A' && *text <= 'Z') || (*text >= 'a' && *text <= 'z') ||
           (*text >= '0' && *text <= '9') || *text == '/')
            continue;
        furi_string_set(error, tr(app, "A-Z, 0-9 und /", "A-Z, 0-9 and /"));
        return false;
    }
    return true;
}

static void open_keyboard(Guide* app, bool callsign) {
    app->editing_callsign = callsign;
    strcpy(app->input, callsign ? app->prefs.callsign : app->prefs.query);
    text_input_reset(app->keyboard);
    text_input_set_minimum_length(app->keyboard, 0);
    text_input_set_header_text(
        app->keyboard,
        callsign ? tr(app, "Rufzeichen", "Home call sign") :
                   tr(app, "Land (englischer Name)", "Country name"));
    if(callsign) text_input_set_validator(app->keyboard, callsign_valid, app);
    text_input_set_result_callback(
        app->keyboard,
        keyboard_done,
        app,
        app->input,
        callsign ? sizeof(app->prefs.callsign) : sizeof(app->input),
        false);
    view_dispatcher_switch_to_view(app->dispatcher, KeyboardView);
}

static void open_selected(Guide* app) {
    unsigned item = app->position[app->screen];
    switch(app->screen) {
    case Error:
        reload_database(app);
        break;
    case Home: {
        HomeItem items[Favorites + 4];
        home_items(app, items);
        switch(items[item].action) {
        case OpenCountry:
            app->country_return = Home;
            visit(app, items[item].country);
            break;
        case OpenAll:
            filter_countries(app, "");
            open_screen(app, Countries);
            break;
        case FindCountry:
            open_keyboard(app, false);
            break;
        case OpenSettings:
            open_screen(app, Settings);
            break;
        }
        break;
    }
    case Countries:
        if(app->match_count) {
            app->country_return = Countries;
            visit(app, app->matches[item]);
        } else {
            open_keyboard(app, false);
        }
        break;
    case Class:
        app->prefs.licence = item;
        save_settings(app);
        if(app->class_return == Settings)
            app->screen = Settings;
        else
            visit(app, app->pending);
        break;
    case Country: {
        if(app->reading_error) {
            visit(app, app->country);
            break;
        }
        CeptBand band;
        if(band_at(app, item, &band)) {
            app->section = 0;
            select_section(app);
            open_screen(app, Section);
        } else {
            open_screen(app, CountryInfo);
        }
        break;
    }
    case CountryInfo:
        if(item == 0)
            open_details(app);
        else if(item == 1)
            open_prefixes(app);
        else if(item == 2)
            toggle_favorite(app);
        else
            open_notes(app, false);
        break;
    case Section:
        if(app->section_notes.length || app->common_notes.length) open_notes(app, true);
        break;
    case Notes:
        open_details(app);
        break;
    case Prefixes:
        if(item >= app->prefix_count) {
            open_prefix_text(app, item);
        } else if(!strcmp(app->prefix, app->prefixes[item].code) || save_prefix(app, item)) {
            return_from_prefixes(app);
        }
        break;
    case Settings:
        if(item == 0) {
            app->class_return = Settings;
            open_screen(app, Class);
            if(app->prefs.licence < CEPT_CLASSES) app->position[Class] = app->prefs.licence;
        } else if(item == 1) {
            open_screen(app, BandFilter);
        } else if(item == 2) {
            open_keyboard(app, true);
        } else if(item == 3) {
            app->prefs.english = !app->prefs.english;
            save_settings(app);
        } else {
            reload_database(app);
        }
        break;
    case BandFilter:
        if(item)
            app->prefs.hidden ^= UINT64_C(1) << (item - 1);
        else
            app->prefs.hidden = 0;
        save_settings(app);
        break;
    default:
        break;
    }
}

static void go_back(Guide* app) {
    switch(app->screen) {
    case Home:
    case Error:
        view_dispatcher_stop(app->dispatcher);
        break;
    case Class:
        app->screen = app->class_return;
        break;
    case Country:
        app->screen = app->country_return;
        break;
    case CountryInfo:
    case Section:
        app->screen = Country;
        break;
    case Notes:
        app->screen = app->notes_return;
        break;
    case Details:
        app->screen = app->detail_return;
        break;
    case Prefixes:
        return_from_prefixes(app);
        break;
    case PrefixText:
        app->screen = Prefixes;
        break;
    case BandFilter:
        app->screen = Settings;
        break;
    default:
        app->screen = Home;
        break;
    }
}

static char initial_at(const Guide* app, unsigned index) {
    return app->keys[app->matches[index]][0];
}

static void jump_country(Guide* app, bool forward) {
    unsigned* index = &app->position[Countries];
    unsigned count = app->match_count;
    if(!count) return;
    char initial = initial_at(app, *index);
    if(forward) {
        while(++*index < count && initial_at(app, *index) == initial) {
        }
        if(*index == count) *index = 0;
    } else {
        while(*index && initial_at(app, *index - 1) == initial)
            --*index;
        *index = *index ? *index - 1 : count - 1;
        initial = initial_at(app, *index);
        while(*index && initial_at(app, *index - 1) == initial)
            --*index;
    }
}

static void horizontal(Guide* app, bool forward) {
    switch(app->screen) {
    case Countries:
        jump_country(app, forward);
        break;
    case Country:
        if(forward && !app->reading_error) open_screen(app, CountryInfo);
        break;
    case Section:
        if(forward && app->section + 1 < app->sections)
            ++app->section;
        else if(!forward && app->section)
            --app->section;
        else
            break;
        app->position[Section] = 0;
        select_section(app);
        break;
    case Prefixes:
        if(forward) open_prefix_text(app, app->position[Prefixes]);
        break;
    default:
        break;
    }
}

static void change_band(Guide* app, bool forward) {
    unsigned* band = &app->position[Country];
    if(forward) {
        CeptBand next;
        if(!band_at(app, *band + 1, &next)) return;
        ++*band;
    } else {
        if(!*band) return;
        --*band;
    }
    app->section = 0;
    app->position[Section] = 0;
    select_section(app);
}

static void vertical(Guide* app, bool forward, InputType type) {
    if(app->screen == Section && type == InputTypeShort) {
        change_band(app, forward);
        return;
    }
    unsigned* position = &app->position[app->screen];
    unsigned count = menu_count(app);
    if(count) {
        if(forward)
            *position = (*position + 1) % count;
        else
            *position = *position ? *position - 1 : count - 1;
    } else if(forward && app->more_text) {
        ++*position;
    } else if(!forward && *position) {
        --*position;
    }
}

static bool input(InputEvent* event, void* context) {
    Guide* app = context;
    if(event->key == InputKeyOk && event->type == InputTypeLong && country_screen(app->screen) &&
       !app->reading_error) {
        open_prefixes(app);
        render(app);
        return true;
    }
    if(event->key == InputKeyBack && event->type == InputTypeLong) {
        go_back(app);
        render(app);
        return true;
    }
    bool scroll_section = app->screen == Section && event->type == InputTypeLong &&
                          (event->key == InputKeyUp || event->key == InputKeyDown);
    if(event->type != InputTypeShort && event->type != InputTypeRepeat && !scroll_section) {
        return false;
    }
    switch(event->key) {
    case InputKeyBack:
        if(event->type == InputTypeShort) {
            if(app->screen == Home || app->screen == Error) {
                view_dispatcher_stop(app->dispatcher);
                return true;
            }
            go_back(app);
        }
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort) open_selected(app);
        break;
    case InputKeyLeft:
        horizontal(app, false);
        break;
    case InputKeyRight:
        horizontal(app, true);
        break;
    case InputKeyUp:
        vertical(app, false, event->type);
        break;
    case InputKeyDown:
        vertical(app, true, event->type);
        break;
    default:
        return false;
    }
    render(app);
    return true;
}

static bool keyboard_back(void* context) {
    Guide* app = context;
    view_dispatcher_switch_to_view(app->dispatcher, GuideView);
    return true;
}

int32_t cept_guide_main(void* argument) {
    UNUSED(argument);
    Guide* app = malloc(sizeof(Guide));
    if(!app) return 1;
    memset(app, 0, sizeof(*app));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->file = storage_file_alloc(app->storage);
    storage_simply_mkdir(app->storage, DATA_DIR);
    if(!load_settings(app, SETTINGS_FILE) && !load_settings(app, SETTINGS_TEMP)) {
        memset(&app->prefs, 0, sizeof(app->prefs));
        memcpy(app->prefs.magic, settings_magic, sizeof(settings_magic));
        app->prefs.licence = NoClass;
    }
    app->section_text = furi_string_alloc();
    app->note_text = furi_string_alloc();
    app->prefix_text = furi_string_alloc();
    app->view = view_alloc();
    view_allocate_model(app->view, ViewModelTypeLocking, sizeof(Frame));
    view_set_context(app->view, app);
    view_set_draw_callback(app->view, draw);
    view_set_input_callback(app->view, input);
    app->keyboard = text_input_alloc();
    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, keyboard_back);
    view_dispatcher_add_view(app->dispatcher, GuideView, app->view);
    view_dispatcher_add_view(app->dispatcher, KeyboardView, text_input_get_view(app->keyboard));
    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(app->dispatcher, gui, ViewDispatcherTypeFullscreen);
    app->screen = Loading;
    render(app);
    view_dispatcher_switch_to_view(app->dispatcher, GuideView);
    reload_database(app);
    render(app);
    view_dispatcher_run(app->dispatcher);

    view_dispatcher_remove_view(app->dispatcher, KeyboardView);
    view_dispatcher_remove_view(app->dispatcher, GuideView);
    text_input_free(app->keyboard);
    view_free(app->view);
    view_dispatcher_free(app->dispatcher);
    furi_record_close(RECORD_GUI);
    clear_database(app);
    storage_file_free(app->file);
    furi_record_close(RECORD_STORAGE);
    furi_string_free(app->section_text);
    furi_string_free(app->note_text);
    furi_string_free(app->prefix_text);
    free(app);
    return 0;
}
