#include "astro.h"
#include "nfc_tag.h"
#include "passes.h"
#include "tle.h"

#include <furi.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NG_DIR              "/ext/apps_data/nightglass"
#define NG_TLE_PATH         "/ext/apps_data/nightglass/tles.txt"
#define NG_SETTINGS_PATH    "/ext/apps_data/nightglass/settings.txt"
#define NG_STALE_SEC        (((double)7.0L) * ((double)86400.0L))
#define NG_SEARCH_HOURS     ((double)48.0L)
#define NG_ISS_CATALOG      25544
#define NG_TIANGONG_CATALOG 48274

static const char* const ng_bundled_tles =
    "ISS (ZARYA)\n"
    "1 25544U 98067A   26357.63940718  .00004349  00000+0  84233-4 0  9994\n"
    "2 25544  51.6328  82.4039 0006743 159.3593 200.7669 15.49966089601125\n"
    "CSS (TIANHE)\n"
    "1 48274U 21035A   26357.16855506  .00007630  00000+0  97873-4 0  9998\n"
    "2 48274  41.4694 253.5119 0005375 111.1292 249.0121 15.59395813322687\n";

typedef enum {
    NightglassViewMenu = 0,
    NightglassViewTonight,
    NightglassViewPasses,
    NightglassViewTrack,
    NightglassViewLocation,
    NightglassViewTag,
} NightglassView;

typedef enum {
    NightglassMenuTonight = 0,
    NightglassMenuPasses,
    NightglassMenuTrack,
    NightglassMenuLocation,
    NightglassMenuTag,
} NightglassMenu;

typedef enum {
    NightglassEventTick = 1,
    NightglassEventTagDetected,
    NightglassEventTagReadOk,
    NightglassEventTagReadFail,
} NightglassEvent;

typedef enum {
    NightglassTagScan = 0,
    NightglassTagReading,
    NightglassTagConfirm,
    NightglassTagError,
    NightglassTagSaved,
} NightglassTagState;

typedef struct {
    double lat_deg;
    double lon_deg;
    double alt_m;
    int utc_offset_hours;
} NightglassSettings;

typedef struct {
    char lines[6][22];
    bool stale;
} TonightModel;

typedef struct {
    char header[22];
    char rows[4][22];
    int selected;
    int count;
    bool stale;
} PassesModel;

typedef struct {
    char name[22];
    char azel[22];
    char status[22];
    char countdown[22];
    double azimuth_deg;
    double elevation_deg;
    bool above;
} TrackModel;

typedef struct {
    int field;
    double lat_deg;
    double lon_deg;
    double alt_m;
    int utc_offset_hours;
} LocationModel;

typedef struct {
    NightglassTagState state;
    char line0[22];
    char line1[22];
    char line2[22];
    char line3[22];
} TagModel;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    Submenu* submenu;
    View* tonight_view;
    View* passes_view;
    View* track_view;
    View* location_view;
    View* tag_view;
    NotificationApp* notifications;
    Storage* storage;
    NfcTagReader* nfc;

    NightglassSettings settings;
    NightglassSettings draft;
    TleSet tles;
    PassList passes;
    Observer observer;
    char tle_error[48];
    bool tle_ok;
    bool stale;
    int selected_pass;
    int location_field;
    NightglassTagState tag_state;
    char tag_message[48];
    char file_buf[TLE_TEXT_MAX];
    TleSet pending_set;
    double alerted_rise;
    int alerted_sat;
    bool nfc_active;
} NightglassApp;

static double ng_local_unix_now(void) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    return tle_unix_from_civil(dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
}

static double ng_utc_now(const NightglassApp* app) {
    return ng_local_unix_now() - (double)app->settings.utc_offset_hours * ((double)3600.0L);
}

static void ng_format_hm(double utc, int offset_hours, char* out, size_t out_len) {
    int year, month, day, hour, minute, second;
    tle_civil_from_unix(
        utc + (double)offset_hours * ((double)3600.0L),
        &year,
        &month,
        &day,
        &hour,
        &minute,
        &second);
    snprintf(out, out_len, "%02d:%02d", hour, minute);
}

static void ng_format_age(double age_sec, char* out, size_t out_len) {
    if(age_sec < 0) age_sec = 0;
    int hours = (int)(age_sec / ((double)3600.0L));
    if(hours < 0) hours = 0;
    if(hours > 9999) hours = 9999;
    if(hours < 48) {
        snprintf(out, out_len, "%dh", hours);
    } else {
        snprintf(out, out_len, "%dd", hours / 24);
    }
}

static const char* ng_sky_words(double sun_el) {
    if(sun_el >= ((double)0.0L)) return "Daylight";
    if(sun_el >= -((double)6.0L)) return "Twilight";
    return "Sky dark";
}

static bool ng_write_file(Storage* storage, const char* path, const char* text) {
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        size_t len = strlen(text);
        ok = storage_file_write(file, text, len) == len;
        storage_file_close(file);
    }
    storage_file_free(file);
    return ok;
}

static const char* ng_pass_mark(const SatPass* pass) {
    return pass->visible ? "vis" : "no";
}

static bool ng_read_file(Storage* storage, const char* path, char* buf, size_t buf_len) {
    File* file = storage_file_alloc(storage);
    bool ok = false;
    buf[0] = 0;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t n = storage_file_read(file, buf, buf_len - 1);
        buf[n] = 0;
        ok = true;
        storage_file_close(file);
    }
    storage_file_free(file);
    return ok;
}

static void ng_settings_defaults(NightglassSettings* settings) {
    settings->lat_deg = ((double)36.1685L);
    settings->lon_deg = -((double)115.3608L);
    settings->alt_m = ((double)1017.0L);
    settings->utc_offset_hours = -8;
}

static void ng_settings_save(NightglassApp* app) {
    char text[128];
    snprintf(
        text,
        sizeof(text),
        "lat=%.4f\nlon=%.4f\nalt=%.0f\nutc_offset=%d\n",
        app->settings.lat_deg,
        app->settings.lon_deg,
        app->settings.alt_m,
        app->settings.utc_offset_hours);
    ng_write_file(app->storage, NG_SETTINGS_PATH, text);
}

static void ng_settings_load(NightglassApp* app) {
    ng_settings_defaults(&app->settings);
    char text[160];
    if(!ng_read_file(app->storage, NG_SETTINGS_PATH, text, sizeof(text))) {
        ng_settings_save(app);
        return;
    }
    char* line = text;
    while(line && *line) {
        char* next = strchr(line, '\n');
        if(next) {
            *next = 0;
            next++;
        }
        if(strncmp(line, "lat=", 4) == 0)
            app->settings.lat_deg = strtod(line + 4, NULL);
        else if(strncmp(line, "lon=", 4) == 0)
            app->settings.lon_deg = strtod(line + 4, NULL);
        else if(strncmp(line, "alt=", 4) == 0)
            app->settings.alt_m = strtod(line + 4, NULL);
        else if(strncmp(line, "utc_offset=", 11) == 0)
            app->settings.utc_offset_hours = atoi(line + 11);
        line = next;
    }
}

static void ng_apply_observer(NightglassApp* app) {
    app->observer.lat_deg = app->settings.lat_deg;
    app->observer.lon_deg = app->settings.lon_deg;
    app->observer.alt_m = app->settings.alt_m;
}

static double ng_oldest_epoch(const TleSet* set) {
    double oldest = 0;
    for(int i = 0; i < set->count; i++) {
        if(i == 0 || set->sats[i].epoch_unix < oldest) oldest = set->sats[i].epoch_unix;
    }
    return oldest;
}

static bool ng_load_tles_from_text(NightglassApp* app, const char* text) {
    char error[48];
    if(!tle_parse_set(text, &app->tles, error, sizeof(error))) {
        snprintf(app->tle_error, sizeof(app->tle_error), "%s", error);
        app->tle_ok = false;
        app->tles.count = 0;
        return false;
    }
    app->tle_ok = true;
    app->tle_error[0] = 0;
    return true;
}

static void ng_ensure_tles(NightglassApp* app) {
    storage_common_mkdir(app->storage, NG_DIR);
    if(!ng_read_file(app->storage, NG_TLE_PATH, app->file_buf, sizeof(app->file_buf))) {
        ng_write_file(app->storage, NG_TLE_PATH, ng_bundled_tles);
        snprintf(app->file_buf, sizeof(app->file_buf), "%s", ng_bundled_tles);
    }
    ng_load_tles_from_text(app, app->file_buf);
}

static void ng_refresh_passes(NightglassApp* app) {
    memset(&app->passes, 0, sizeof(app->passes));
    if(!app->tle_ok) {
        app->stale = true;
        return;
    }
    double now = ng_utc_now(app);
    double oldest = ng_oldest_epoch(&app->tles);
    app->stale = (now - oldest) > NG_STALE_SEC;
    passes_find(&app->tles, now, NG_SEARCH_HOURS, &app->observer, &app->passes);
    if(app->selected_pass >= app->passes.count) app->selected_pass = 0;
}

static int ng_next_visible_index(const NightglassApp* app, double now) {
    for(int i = 0; i < app->passes.count; i++) {
        if(app->passes.items[i].visible && app->passes.items[i].set_unix >= now) return i;
    }
    return -1;
}

static int ng_current_or_next_index(const NightglassApp* app, double now) {
    for(int i = 0; i < app->passes.count; i++) {
        if(now >= app->passes.items[i].rise_unix && now <= app->passes.items[i].set_unix) return i;
    }
    if(app->passes.count > 0) return 0;
    return -1;
}

static void ng_maybe_vibrate(NightglassApp* app) {
    if(app->nfc_active || !app->tle_ok) return;
    double now = ng_utc_now(app);
    for(int i = 0; i < app->passes.count; i++) {
        const SatPass* pass = &app->passes.items[i];
        if(!pass->visible) continue;
        double start = pass->visible_start_unix > 0 ? pass->visible_start_unix : pass->rise_unix;
        if(now >= start && now <= pass->set_unix) {
            if(app->alerted_sat != pass->sat_index ||
               fabs(app->alerted_rise - pass->rise_unix) > ((double)1.0L)) {
                notification_message(app->notifications, &sequence_single_vibro);
                app->alerted_sat = pass->sat_index;
                app->alerted_rise = pass->rise_unix;
            }
            return;
        }
    }
}

static void ng_fill_tonight(NightglassApp* app) {
    TonightModel* model = view_get_model(app->tonight_view);
    double utc = ng_utc_now(app);
    double sun = astro_sun_elevation_deg(utc, &app->observer);
    double moon = astro_moon_phase(utc);
    char hm[8];
    ng_format_hm(utc, app->settings.utc_offset_hours, hm, sizeof(hm));
    snprintf(model->lines[0], sizeof(model->lines[0]), "Tonight  %s", hm);
    snprintf(model->lines[1], sizeof(model->lines[1]), "Sun %+.0f  %s", sun, ng_sky_words(sun));
    snprintf(model->lines[2], sizeof(model->lines[2]), "Moon %s", astro_moon_phase_name(moon));

    if(!app->tle_ok) {
        snprintf(model->lines[3], sizeof(model->lines[3]), "TLE error");
        snprintf(
            model->lines[4],
            sizeof(model->lines[4]),
            "%.*s",
            (int)sizeof(model->lines[4]) - 1,
            app->tle_error);
        snprintf(model->lines[5], sizeof(model->lines[5]), "Update from tag");
        model->stale = true;
        view_commit_model(app->tonight_view, true);
        return;
    }

    int vis = ng_next_visible_index(app, utc);
    if(vis >= 0) {
        const SatPass* pass = &app->passes.items[vis];
        const TleSat* sat = &app->tles.sats[pass->sat_index];
        char rise[8];
        ng_format_hm(
            pass->visible_start_unix > 0 ? pass->visible_start_unix : pass->rise_unix,
            app->settings.utc_offset_hours,
            rise,
            sizeof(rise));
        snprintf(model->lines[3], sizeof(model->lines[3]), "%.*s %s", 12, sat->name, rise);
        snprintf(
            model->lines[4],
            sizeof(model->lines[4]),
            "max %.0f %s vis",
            pass->max_elevation_deg,
            astro_compass(pass->max_azimuth_deg));
    } else if(app->passes.count > 0) {
        const SatPass* pass = &app->passes.items[0];
        const TleSat* sat = &app->tles.sats[pass->sat_index];
        char rise[8];
        ng_format_hm(pass->rise_unix, app->settings.utc_offset_hours, rise, sizeof(rise));
        snprintf(model->lines[3], sizeof(model->lines[3]), "%.*s %s", 12, sat->name, rise);
        snprintf(model->lines[4], sizeof(model->lines[4]), "above, not visible");
    } else {
        snprintf(model->lines[3], sizeof(model->lines[3]), "No pass in 48h");
        model->lines[4][0] = 0;
    }

    char age[12];
    ng_format_age(utc - ng_oldest_epoch(&app->tles), age, sizeof(age));
    if(app->stale) {
        snprintf(model->lines[5], sizeof(model->lines[5]), "TLE STALE %.5s old", age);
    } else {
        snprintf(model->lines[5], sizeof(model->lines[5]), "TLE age %s", age);
    }
    model->stale = app->stale;
    view_commit_model(app->tonight_view, true);
}

static void ng_fill_passes(NightglassApp* app) {
    PassesModel* model = view_get_model(app->passes_view);
    model->count = app->passes.count;
    model->selected = app->selected_pass;
    model->stale = app->stale;
    if(!app->tle_ok) {
        snprintf(model->header, sizeof(model->header), "Passes");
        snprintf(model->rows[0], sizeof(model->rows[0]), "TLE error");
        snprintf(
            model->rows[1],
            sizeof(model->rows[1]),
            "%.*s",
            (int)sizeof(model->rows[1]) - 1,
            app->tle_error);
        model->rows[2][0] = 0;
        model->rows[3][0] = 0;
        view_commit_model(app->passes_view, true);
        return;
    }
    if(app->stale)
        snprintf(model->header, sizeof(model->header), "Passes  TLE stale");
    else
        snprintf(model->header, sizeof(model->header), "Passes  next 48h");

    int start = app->selected_pass;
    if(start > app->passes.count - 4) start = app->passes.count - 4;
    if(start < 0) start = 0;
    for(int row = 0; row < 4; row++) {
        int idx = start + row;
        if(idx >= app->passes.count) {
            if(row == 0)
                snprintf(model->rows[row], sizeof(model->rows[row]), "No passes found");
            else
                model->rows[row][0] = 0;
            continue;
        }
        const SatPass* pass = &app->passes.items[idx];
        const TleSat* sat = &app->tles.sats[pass->sat_index];
        char rise[8];
        ng_format_hm(pass->rise_unix, app->settings.utc_offset_hours, rise, sizeof(rise));
        snprintf(
            model->rows[row],
            sizeof(model->rows[row]),
            "%c%s %s %.0f%s %s",
            idx == app->selected_pass ? '>' : ' ',
            sat->catalog == NG_ISS_CATALOG ? "ISS" :
                                             (sat->catalog == NG_TIANGONG_CATALOG ? "TG" : "SAT"),
            rise,
            pass->max_elevation_deg,
            astro_compass(pass->max_azimuth_deg),
            ng_pass_mark(pass));
    }
    view_commit_model(app->passes_view, true);
}

static void ng_fill_track(NightglassApp* app) {
    TrackModel* model = view_get_model(app->track_view);
    double utc = ng_utc_now(app);
    int idx = app->selected_pass;
    if(idx < 0 || idx >= app->passes.count) idx = ng_current_or_next_index(app, utc);

    if(!app->tle_ok || idx < 0) {
        snprintf(model->name, sizeof(model->name), "Track");
        snprintf(model->azel, sizeof(model->azel), app->tle_ok ? "No pass soon" : "TLE error");
        snprintf(
            model->status,
            sizeof(model->status),
            "%.*s",
            (int)sizeof(model->status) - 1,
            app->tle_ok ? "Wait for a rise" : app->tle_error);
        model->countdown[0] = 0;
        model->above = false;
        model->elevation_deg = -90;
        view_commit_model(app->track_view, true);
        return;
    }

    const SatPass* pass = &app->passes.items[idx];
    TleSat* sat = &app->tles.sats[pass->sat_index];
    LookAngle look;
    bool sunlit = false;
    bool ok = passes_look_now(sat, utc, &app->observer, &look, &sunlit);
    snprintf(model->name, sizeof(model->name), "%.*s", (int)sizeof(model->name) - 1, sat->name);
    if(!ok) {
        snprintf(model->azel, sizeof(model->azel), "Propagate failed");
        model->status[0] = 0;
        model->countdown[0] = 0;
        model->above = false;
        view_commit_model(app->track_view, true);
        return;
    }

    model->azimuth_deg = look.azimuth_deg;
    model->elevation_deg = look.elevation_deg;
    model->above = look.elevation_deg >= ((double)0.0L);
    snprintf(
        model->azel,
        sizeof(model->azel),
        "Az %.0f %s El %.0f",
        look.azimuth_deg,
        astro_compass(look.azimuth_deg),
        look.elevation_deg);

    double sun = astro_sun_elevation_deg(utc, &app->observer);
    bool dark = sun < -((double)6.0L);
    if(look.elevation_deg < ((double)0.0L))
        snprintf(model->status, sizeof(model->status), "Below horizon");
    else if(sunlit && dark && look.elevation_deg >= ((double)10.0L))
        snprintf(model->status, sizeof(model->status), "Visible now");
    else if(!sunlit)
        snprintf(model->status, sizeof(model->status), "In Earth shadow");
    else if(!dark)
        snprintf(model->status, sizeof(model->status), "Sky too bright");
    else
        snprintf(model->status, sizeof(model->status), "Low, not visible");

    if(utc < pass->rise_unix) {
        int sec = (int)(pass->rise_unix - utc);
        snprintf(
            model->countdown, sizeof(model->countdown), "Rise in %d:%02d", sec / 60, sec % 60);
    } else if(utc <= pass->set_unix) {
        int sec = (int)(pass->set_unix - utc);
        snprintf(model->countdown, sizeof(model->countdown), "Set in %d:%02d", sec / 60, sec % 60);
    } else {
        snprintf(model->countdown, sizeof(model->countdown), "Pass ended");
    }
    view_commit_model(app->track_view, true);
}

static void ng_fill_location(NightglassApp* app) {
    LocationModel* model = view_get_model(app->location_view);
    model->field = app->location_field;
    model->lat_deg = app->draft.lat_deg;
    model->lon_deg = app->draft.lon_deg;
    model->alt_m = app->draft.alt_m;
    model->utc_offset_hours = app->draft.utc_offset_hours;
    view_commit_model(app->location_view, true);
}

static void ng_fill_tag(NightglassApp* app) {
    TagModel* model = view_get_model(app->tag_view);
    model->state = app->tag_state;
    switch(app->tag_state) {
    case NightglassTagScan:
        snprintf(model->line0, sizeof(model->line0), "Update from tag");
        snprintf(model->line1, sizeof(model->line1), "Hold NTAG to back");
        snprintf(model->line2, sizeof(model->line2), "Need ISS + Tiangong");
        snprintf(model->line3, sizeof(model->line3), "Back keeps old file");
        break;
    case NightglassTagReading:
        snprintf(model->line0, sizeof(model->line0), "Reading tag...");
        snprintf(model->line1, sizeof(model->line1), "Keep the tag still");
        model->line2[0] = 0;
        model->line3[0] = 0;
        break;
    case NightglassTagConfirm:
        snprintf(model->line0, sizeof(model->line0), "Replace tles.txt?");
        snprintf(
            model->line1,
            sizeof(model->line1),
            "%.*s",
            (int)sizeof(model->line1) - 1,
            app->pending_set.sats[0].name);
        snprintf(
            model->line2,
            sizeof(model->line2),
            "%.*s",
            (int)sizeof(model->line2) - 1,
            app->pending_set.count > 1 ? app->pending_set.sats[1].name : "");
        snprintf(model->line3, sizeof(model->line3), "OK save  Back keep");
        break;
    case NightglassTagSaved:
        snprintf(model->line0, sizeof(model->line0), "TLE file updated");
        snprintf(model->line1, sizeof(model->line1), "ISS and Tiangong");
        snprintf(model->line2, sizeof(model->line2), "Checksums matched");
        snprintf(model->line3, sizeof(model->line3), "Back for menu");
        break;
    case NightglassTagError:
    default:
        snprintf(model->line0, sizeof(model->line0), "Tag not saved");
        snprintf(
            model->line1,
            sizeof(model->line1),
            "%.*s",
            (int)sizeof(model->line1) - 1,
            app->tag_message);
        snprintf(model->line2, sizeof(model->line2), "Old file kept");
        snprintf(model->line3, sizeof(model->line3), "OK retry");
        break;
    }
    view_commit_model(app->tag_view, true);
}

static void ng_refresh_visible(NightglassApp* app) {
    ng_fill_tonight(app);
    ng_fill_passes(app);
    ng_fill_track(app);
    ng_fill_location(app);
    ng_fill_tag(app);
}

static bool ng_pending_has_both(const TleSet* set) {
    bool iss = false;
    bool tiangong = false;
    for(int i = 0; i < set->count; i++) {
        if(set->sats[i].catalog == NG_ISS_CATALOG) iss = true;
        if(set->sats[i].catalog == NG_TIANGONG_CATALOG) tiangong = true;
    }
    return iss && tiangong;
}

static void ng_write_pending_tles(NightglassApp* app) {
    size_t used = 0;
    app->file_buf[0] = 0;
    for(int i = 0; i < app->pending_set.count; i++) {
        int n = snprintf(
            app->file_buf + used,
            sizeof(app->file_buf) - used,
            "%s\n%s\n%s\n",
            app->pending_set.sats[i].name,
            app->pending_set.sats[i].line1,
            app->pending_set.sats[i].line2);
        if(n < 0 || (size_t)n >= sizeof(app->file_buf) - used) return;
        used += (size_t)n;
    }
    if(!ng_write_file(app->storage, NG_TLE_PATH, app->file_buf)) {
        app->tag_state = NightglassTagError;
        snprintf(app->tag_message, sizeof(app->tag_message), "SD write failed");
        return;
    }
    ng_load_tles_from_text(app, app->file_buf);
    ng_refresh_passes(app);
    app->tag_state = NightglassTagSaved;
}

static void tonight_draw(Canvas* canvas, void* model_ptr) {
    TonightModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, model->lines[0]);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 22, model->lines[1]);
    canvas_draw_str(canvas, 2, 32, model->lines[2]);
    canvas_draw_str(canvas, 2, 42, model->lines[3]);
    canvas_draw_str(canvas, 2, 52, model->lines[4]);
    canvas_draw_str(canvas, 2, 62, model->lines[5]);
}

static bool tonight_input(InputEvent* event, void* context) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void passes_draw(Canvas* canvas, void* model_ptr) {
    PassesModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, model->header);
    canvas_set_font(canvas, FontSecondary);
    for(int i = 0; i < 4; i++) {
        canvas_draw_str(canvas, 2, 22 + i * 10, model->rows[i]);
    }
}

static bool passes_input(InputEvent* event, void* context) {
    NightglassApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key == InputKeyUp && app->selected_pass > 0) {
        app->selected_pass--;
        ng_fill_passes(app);
        return true;
    }
    if(event->key == InputKeyDown && app->selected_pass + 1 < app->passes.count) {
        app->selected_pass++;
        ng_fill_passes(app);
        return true;
    }
    if(event->key == InputKeyOk && app->passes.count > 0 && event->type == InputTypeShort) {
        ng_fill_track(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, NightglassViewTrack);
        return true;
    }
    return false;
}

static void track_draw(Canvas* canvas, void* model_ptr) {
    TrackModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, model->name);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 22, model->azel);
    canvas_draw_str(canvas, 2, 32, model->status);
    canvas_draw_str(canvas, 2, 42, model->countdown);
    canvas_draw_str(canvas, 2, 62, "L/R pass  Back");

    const int cx = 98;
    const int cy = 34;
    const int radius = 24;
    canvas_draw_circle(canvas, cx, cy, radius);
    canvas_draw_str(canvas, cx - 2, cy - radius + 8, "N");
    canvas_draw_dot(canvas, cx, cy);

    double el = model->elevation_deg;
    if(el > ((double)90.0L)) el = ((double)90.0L);
    double r =
        ((((double)90.0L) - (el < ((double)0.0L) ? ((double)0.0L) : el)) / ((double)90.0L)) *
        (double)radius;
    double az = model->azimuth_deg * ((double)3.14159265358979323846L) / ((double)180.0L);
    int x = cx + (int)(r * sin(az) + ((double)0.5L));
    int y = cy - (int)(r * cos(az) + ((double)0.5L));
    if(model->above)
        canvas_draw_disc(canvas, x, y, 2);
    else
        canvas_draw_circle(canvas, x, y, 2);
}

static bool track_input(InputEvent* event, void* context) {
    NightglassApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key == InputKeyLeft && app->selected_pass > 0) {
        app->selected_pass--;
        ng_fill_track(app);
        return true;
    }
    if(event->key == InputKeyRight && app->selected_pass + 1 < app->passes.count) {
        app->selected_pass++;
        ng_fill_track(app);
        return true;
    }
    return false;
}

static void location_draw(Canvas* canvas, void* model_ptr) {
    LocationModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 10, "Location");
    canvas_set_font(canvas, FontSecondary);
    char line[22];
    snprintf(line, sizeof(line), "%cLat  %.4f", model->field == 0 ? '>' : ' ', model->lat_deg);
    canvas_draw_str(canvas, 2, 22, line);
    snprintf(line, sizeof(line), "%cLon  %.4f", model->field == 1 ? '>' : ' ', model->lon_deg);
    canvas_draw_str(canvas, 2, 32, line);
    snprintf(line, sizeof(line), "%cAlt  %.0f m", model->field == 2 ? '>' : ' ', model->alt_m);
    canvas_draw_str(canvas, 2, 42, line);
    snprintf(
        line, sizeof(line), "%cUTC  %+d", model->field == 3 ? '>' : ' ', model->utc_offset_hours);
    canvas_draw_str(canvas, 2, 52, line);
    canvas_draw_str(canvas, 2, 62, "OK save  Back cancel");
}

static void ng_adjust_location(NightglassApp* app, int dir, bool fast) {
    double step_ll = fast ? ((double)1.0L) : ((double)0.1L);
    double step_alt = fast ? ((double)100.0L) : ((double)10.0L);
    switch(app->location_field) {
    case 0:
        app->draft.lat_deg += dir * step_ll;
        if(app->draft.lat_deg > ((double)90.0L)) app->draft.lat_deg = ((double)90.0L);
        if(app->draft.lat_deg < -((double)90.0L)) app->draft.lat_deg = -((double)90.0L);
        break;
    case 1:
        app->draft.lon_deg += dir * step_ll;
        if(app->draft.lon_deg > ((double)180.0L)) app->draft.lon_deg -= ((double)360.0L);
        if(app->draft.lon_deg < -((double)180.0L)) app->draft.lon_deg += ((double)360.0L);
        break;
    case 2:
        app->draft.alt_m += dir * step_alt;
        if(app->draft.alt_m < ((double)0.0L)) app->draft.alt_m = ((double)0.0L);
        if(app->draft.alt_m > ((double)9000.0L)) app->draft.alt_m = ((double)9000.0L);
        break;
    default:
        app->draft.utc_offset_hours += dir;
        if(app->draft.utc_offset_hours > 14) app->draft.utc_offset_hours = 14;
        if(app->draft.utc_offset_hours < -12) app->draft.utc_offset_hours = -12;
        break;
    }
}

static bool location_input(InputEvent* event, void* context) {
    NightglassApp* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat &&
       event->type != InputTypeLong) {
        return false;
    }
    bool fast = event->type == InputTypeLong || event->type == InputTypeRepeat;
    if(event->key == InputKeyUp) {
        ng_adjust_location(app, 1, fast);
        ng_fill_location(app);
        return true;
    }
    if(event->key == InputKeyDown) {
        ng_adjust_location(app, -1, fast);
        ng_fill_location(app);
        return true;
    }
    if(event->key == InputKeyRight && event->type == InputTypeShort) {
        app->location_field = (app->location_field + 1) % 4;
        ng_fill_location(app);
        return true;
    }
    if(event->key == InputKeyLeft && event->type == InputTypeShort) {
        app->location_field = (app->location_field + 3) % 4;
        ng_fill_location(app);
        return true;
    }
    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        app->settings = app->draft;
        ng_settings_save(app);
        ng_apply_observer(app);
        ng_refresh_passes(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, NightglassViewMenu);
        return true;
    }
    return false;
}

static void tag_draw(Canvas* canvas, void* model_ptr) {
    TagModel* model = model_ptr;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 12, model->line0);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 2, 26, model->line1);
    canvas_draw_str(canvas, 2, 38, model->line2);
    canvas_draw_str(canvas, 2, 50, model->line3);
}

static bool tag_input(InputEvent* event, void* context) {
    NightglassApp* app = context;
    if(event->type != InputTypeShort) return false;
    if(event->key == InputKeyOk) {
        if(app->tag_state == NightglassTagConfirm) {
            ng_write_pending_tles(app);
            ng_fill_tag(app);
            return true;
        }
        if(app->tag_state == NightglassTagError) {
            app->tag_state = NightglassTagScan;
            nfc_tag_reader_start_scan(app->nfc);
            ng_fill_tag(app);
            return true;
        }
    }
    return false;
}

static uint32_t nightglass_exit(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static uint32_t nightglass_back_to_menu(void* context) {
    NightglassApp* app = context;
    if(app->nfc_active) {
        nfc_tag_reader_stop(app->nfc);
        app->nfc_active = false;
    }
    return NightglassViewMenu;
}

static void nightglass_menu_callback(void* context, uint32_t index) {
    NightglassApp* app = context;
    /* Passes are already computed at launch. Re-running the 48 h search here
     * kept the app thread busy long enough for firmware furi_check to fail. */
    if(app->tle_ok && app->passes.count == 0) ng_refresh_passes(app);
    switch(index) {
    case NightglassMenuTonight:
        ng_fill_tonight(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, NightglassViewTonight);
        break;
    case NightglassMenuPasses:
        ng_fill_passes(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, NightglassViewPasses);
        break;
    case NightglassMenuTrack: {
        double now = ng_utc_now(app);
        int idx = ng_current_or_next_index(app, now);
        if(idx >= 0) app->selected_pass = idx;
        ng_fill_track(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, NightglassViewTrack);
        break;
    }
    case NightglassMenuLocation:
        app->draft = app->settings;
        app->location_field = 0;
        ng_fill_location(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, NightglassViewLocation);
        break;
    case NightglassMenuTag:
        app->tag_state = NightglassTagScan;
        app->nfc_active = true;
        nfc_tag_reader_start_scan(app->nfc);
        ng_fill_tag(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, NightglassViewTag);
        break;
    default:
        break;
    }
}

static void nightglass_nfc_callback(NfcTagEvent event, void* context) {
    NightglassApp* app = context;
    uint32_t custom = NightglassEventTagReadFail;
    if(event == NfcTagEventDetected)
        custom = NightglassEventTagDetected;
    else if(event == NfcTagEventReadOk)
        custom = NightglassEventTagReadOk;
    view_dispatcher_send_custom_event(app->view_dispatcher, custom);
}

static bool nightglass_custom_event(void* context, uint32_t event) {
    NightglassApp* app = context;
    if(event == NightglassEventTick) {
        if(app->tle_ok) {
            double now = ng_utc_now(app);
            if(app->passes.count == 0 ||
               now > app->passes.items[app->passes.count - 1].set_unix + ((double)60.0L)) {
                ng_refresh_passes(app);
            }
        }
        ng_maybe_vibrate(app);
        ng_refresh_visible(app);
        return true;
    }
    if(event == NightglassEventTagDetected) {
        app->tag_state = NightglassTagReading;
        nfc_tag_reader_start_read(app->nfc);
        ng_fill_tag(app);
        return true;
    }
    if(event == NightglassEventTagReadOk) {
        nfc_tag_reader_stop(app->nfc);
        if(!nfc_tag_reader_copy_text(app->nfc, app->file_buf, sizeof(app->file_buf))) {
            app->tag_state = NightglassTagError;
            snprintf(app->tag_message, sizeof(app->tag_message), "No TLE text on tag");
            ng_fill_tag(app);
            return true;
        }
        char error[48];
        if(!tle_parse_set(app->file_buf, &app->pending_set, error, sizeof(error))) {
            app->tag_state = NightglassTagError;
            snprintf(app->tag_message, sizeof(app->tag_message), "%s", error);
            ng_fill_tag(app);
            return true;
        }
        if(!ng_pending_has_both(&app->pending_set)) {
            app->tag_state = NightglassTagError;
            snprintf(app->tag_message, sizeof(app->tag_message), "Need both satellites");
            ng_fill_tag(app);
            return true;
        }
        app->tag_state = NightglassTagConfirm;
        ng_fill_tag(app);
        return true;
    }
    if(event == NightglassEventTagReadFail) {
        nfc_tag_reader_stop(app->nfc);
        app->tag_state = NightglassTagError;
        snprintf(app->tag_message, sizeof(app->tag_message), "Read failed");
        ng_fill_tag(app);
        return true;
    }
    return false;
}

static void nightglass_tick(void* context) {
    NightglassApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, NightglassEventTick);
}

static View* ng_make_view(
    NightglassApp* app,
    uint32_t model_size,
    ViewDrawCallback draw,
    ViewInputCallback input) {
    View* view = view_alloc();
    view_allocate_model(view, ViewModelTypeLocking, model_size);
    view_set_context(view, app);
    view_set_draw_callback(view, draw);
    view_set_input_callback(view, input);
    view_set_previous_callback(view, nightglass_back_to_menu);
    return view;
}

static NightglassApp* nightglass_app_alloc(void) {
    NightglassApp* app = malloc(sizeof(NightglassApp));
    memset(app, 0, sizeof(NightglassApp));
    app->alerted_sat = -1;
    app->selected_pass = 0;

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, nightglass_custom_event);
    view_dispatcher_set_tick_event_callback(app->view_dispatcher, nightglass_tick, 1000);

    app->submenu = submenu_alloc();
    submenu_add_item(
        app->submenu, "Tonight", NightglassMenuTonight, nightglass_menu_callback, app);
    submenu_add_item(app->submenu, "Passes", NightglassMenuPasses, nightglass_menu_callback, app);
    submenu_add_item(app->submenu, "Track", NightglassMenuTrack, nightglass_menu_callback, app);
    submenu_add_item(
        app->submenu, "Location", NightglassMenuLocation, nightglass_menu_callback, app);
    submenu_add_item(
        app->submenu, "Update from tag", NightglassMenuTag, nightglass_menu_callback, app);
    view_set_previous_callback(submenu_get_view(app->submenu), nightglass_exit);

    app->tonight_view = ng_make_view(app, sizeof(TonightModel), tonight_draw, tonight_input);
    app->passes_view = ng_make_view(app, sizeof(PassesModel), passes_draw, passes_input);
    app->track_view = ng_make_view(app, sizeof(TrackModel), track_draw, track_input);
    app->location_view = ng_make_view(app, sizeof(LocationModel), location_draw, location_input);
    app->tag_view = ng_make_view(app, sizeof(TagModel), tag_draw, tag_input);

    view_dispatcher_add_view(
        app->view_dispatcher, NightglassViewMenu, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->view_dispatcher, NightglassViewTonight, app->tonight_view);
    view_dispatcher_add_view(app->view_dispatcher, NightglassViewPasses, app->passes_view);
    view_dispatcher_add_view(app->view_dispatcher, NightglassViewTrack, app->track_view);
    view_dispatcher_add_view(app->view_dispatcher, NightglassViewLocation, app->location_view);
    view_dispatcher_add_view(app->view_dispatcher, NightglassViewTag, app->tag_view);

    storage_common_mkdir(app->storage, NG_DIR);
    ng_settings_load(app);
    ng_apply_observer(app);
    ng_ensure_tles(app);
    ng_refresh_passes(app);

    app->nfc = nfc_tag_reader_alloc(nightglass_nfc_callback, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, NightglassViewMenu);
    return app;
}

static void nightglass_app_free(NightglassApp* app) {
    nfc_tag_reader_free(app->nfc);
    view_dispatcher_remove_view(app->view_dispatcher, NightglassViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, NightglassViewTonight);
    view_dispatcher_remove_view(app->view_dispatcher, NightglassViewPasses);
    view_dispatcher_remove_view(app->view_dispatcher, NightglassViewTrack);
    view_dispatcher_remove_view(app->view_dispatcher, NightglassViewLocation);
    view_dispatcher_remove_view(app->view_dispatcher, NightglassViewTag);
    submenu_free(app->submenu);
    view_free(app->tonight_view);
    view_free(app->passes_view);
    view_free(app->track_view);
    view_free(app->location_view);
    view_free(app->tag_view);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t nightglass_app(void* p) {
    UNUSED(p);
    NightglassApp* app = nightglass_app_alloc();
    view_dispatcher_run(app->view_dispatcher);
    nightglass_app_free(app);
    return 0;
}
