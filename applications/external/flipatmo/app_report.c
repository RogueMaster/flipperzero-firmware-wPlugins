/* The history report. */
#include "app.h"

const ReportPeriod report_periods[REPORT_PERIODS] = {
    {"3 h", 3},
    {"6 h", 6},
    {"24 h", 24},
    {"7 days", 7 * 24},
    {"1 year", 0},
};

void report_open(App* app) {
    history_stop(app);
    NetatmoReport* report = malloc(sizeof(NetatmoReport));
    memset(report, 0, sizeof(NetatmoReport));
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->report = report;
    app->report_ready = false;
    app->report_files = 0;
    app->report_files_done = 0;
    app->report_module = 0;
    app->report_page = 0;
    furi_mutex_release(app->mutex);
    history_start(app);
    view_dispatcher_switch_to_view(app->dispatcher, ViewIdReport);
}

void report_close(App* app) {
    history_stop(app);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    NetatmoReport* report = app->report;
    app->report = NULL;
    furi_mutex_release(app->mutex);
    free(report);
}

/* The pages of a module: a summary, one for each kind of value it has, how well it and its
 * base heard each other, and the calibration of a CO2 module. */
typedef enum {
    ReportPageSummary,
    ReportPageMetric, /* + NetatmoMetric */
    ReportPageLink = ReportPageMetric + NetatmoMetricCount,
    ReportPageCalibration,
    ReportPageCount,
} ReportPage;

static bool report_has_page(const NetatmoReportModule* module, uint8_t page) {
    if(page == ReportPageSummary) return true;
    if(page == ReportPageLink) return module->to_base.total || module->to_module.total;
    if(page == ReportPageCalibration) return module->kind == NetatmoKindIndoor;
    return module->stats[page - ReportPageMetric].count > 0;
}

/* Nothing if they are not known */
static void draw_report_freqs(Canvas* canvas, uint8_t freqs, uint8_t y) {
    if(!freqs) return;
    char names[48];
    char line[56];
    netatmo_freqs_format(freqs, names, sizeof(names));
    snprintf(line, sizeof(line), "At %s MHz", names);
    /* All four of the US leave no room for the unit. */
    if(canvas_string_width(canvas, line) > 124) snprintf(line, sizeof(line), "At %s", names);
    canvas_draw_str(canvas, 2, y, line);
}

static void draw_report_overview(Canvas* canvas, const App* app) {
    const NetatmoOverview* all = &app->report_overview;
    char line[40];
    char time[24];
    uint16_t days = app->report_files;
    if(report_periods[app->report_period].hours) {
        snprintf(line, sizeof(line), "Last %s", report_periods[app->report_period].name);
    } else {
        snprintf(line, sizeof(line), "%u day%s", days, days == 1 ? "" : "s");
    }
    draw_bar(canvas, "History", line, false);

    canvas_draw_str(canvas, 2, 18, "From");
    netatmo_time_pretty(all->first, true, time, sizeof(time));
    canvas_draw_str(canvas, 30, 18, time);
    canvas_draw_str(canvas, 2, 27, "To");
    netatmo_time_pretty(all->last, true, time, sizeof(time));
    canvas_draw_str(canvas, 30, 27, time);
    int length =
        snprintf(line, sizeof(line), "%u module%s", all->modules, all->modules == 1 ? "" : "s");
    if(all->bases) {
        length += snprintf(
            line + length,
            sizeof(line) - length,
            ", %u base%s",
            all->bases,
            all->bases == 1 ? "" : "s");
    }
    if(all->unknown) {
        snprintf(line + length, sizeof(line) - length, ", %u other", all->unknown);
    }
    canvas_draw_str(canvas, 2, 36, line);
    uint8_t blocked = 0;
    for(uint8_t i = 0; i < BLOCK_MAX; ++i) {
        if(app->blocked[i]) blocked++;
    }
    if(app->only) {
        char only[NETATMO_NAME_SIZE];
        format_target(app, app->only, only, sizeof(only));
        const int size = snprintf(line, sizeof(line), "Only %s", only);
        if(blocked) snprintf(line + size, sizeof(line) - size, ", %u blocked", blocked);
    } else {
        snprintf(line, sizeof(line), "Blocked devices: %u", blocked);
    }
    draw_fitted(canvas, 2, 45, 124, line);
    snprintf(line, sizeof(line), "%lu records", (unsigned long)all->records);
    canvas_draw_str(canvas, 2, 54, line);
    draw_report_freqs(canvas, app->report->freqs, 63);
    /* More below */
    for(uint8_t i = 0; i < 4; ++i)
        canvas_draw_line(canvas, 120 - i, 53 - i, 120 + i, 53 - i);
}

static void draw_report_summary(Canvas* canvas, const NetatmoReportModule* module) {
    char line[40];
    char time[24];
    canvas_draw_str(canvas, 2, 18, "First");
    netatmo_time_pretty(module->first, true, time, sizeof(time));
    canvas_draw_str(canvas, 30, 18, time);
    canvas_draw_str(canvas, 2, 27, "Last");
    netatmo_time_pretty(module->last, true, time, sizeof(time));
    canvas_draw_str(canvas, 30, 27, time);
    snprintf(line, sizeof(line), "%lu records", (unsigned long)module->records);
    canvas_draw_str(canvas, 2, 36, line);
    draw_report_freqs(canvas, module->freqs, 45);
    const uint8_t free_width = 120 - canvas_string_width(canvas, line);
    for(uint8_t i = 0; i < NetatmoMetricCount; ++i) {
        if(!module->stats[i].count) continue;
        canvas_draw_str_aligned(canvas, 126, 36, AlignRight, AlignBottom, "Values >");
        break;
    }
    if(module->cycle_ms) {
        const NetatmoSystem system = netatmo_cycle_system(module->cycle_ms);
        const char* name = system == NetatmoSystemHeating ? "Heating " :
                           system == NetatmoSystemWeather ? "Weather " :
                                                            "Cycle ";
        snprintf(
            line,
            sizeof(line),
            "%s%lu.%03lu s%s",
            name,
            (unsigned long)(module->cycle_ms / 1000),
            (unsigned long)(module->cycle_ms % 1000),
            report_has_page(module, ReportPageLink) ? " >" : "");
        const char* text = line;
        if(canvas_string_width(canvas, text) > free_width) text += strlen(name);
        canvas_draw_str_aligned(canvas, 126, 36, AlignRight, AlignBottom, text);
    }
    if(module->clock_time) { /* the strongest signal then needs to fit in one line */
        char offset[12];
        netatmo_offset_format(module->clock_offset, offset, sizeof(offset));
        snprintf(line, sizeof(line), "Clock offset: %s", offset);
        canvas_draw_str(canvas, 2, 63, line);
        if(!module->strongest) return;
        netatmo_time_pretty(module->strongest_time, false, time, sizeof(time));
        snprintf(line, sizeof(line), "%d dBm", module->strongest);
        draw_wireless(canvas, 2, 47);
        canvas_draw_str(canvas, 29, 54, line);
        canvas_draw_str_aligned(canvas, 126, 54, AlignRight, AlignBottom, time);
        draw_tiny(canvas, 15, 54, AlignLeft, "max");
        return;
    }
    if(!module->strongest) return;
    canvas_draw_str(canvas, 2, 54, "Strongest signal (closest):");
    netatmo_time_pretty(module->strongest_time, false, time, sizeof(time));
    snprintf(line, sizeof(line), "%d dBm,  %s", module->strongest, time);
    draw_wireless(canvas, 2, 56);
    canvas_draw_str(canvas, 16, 63, line);
}

static void draw_report_share(
    Canvas* canvas,
    uint8_t y,
    bool to_base,
    const char* title,
    NetatmoShare share) {
    char line[40];
    canvas_set_font(canvas, FontSecondary);
    draw_direction(canvas, 2, y, to_base);
    canvas_draw_str(canvas, 10, y, title);
    if(!share.total) {
        canvas_draw_str(canvas, 2, y + 11, "not known");
        return;
    }
    snprintf(
        line, sizeof(line), "%lu of %lu", (unsigned long)share.missed, (unsigned long)share.total);
    canvas_draw_str_aligned(canvas, 126, y + 11, AlignRight, AlignBottom, line);
    uint32_t tenths = (uint32_t)(((uint64_t)share.missed * 1000 + share.total / 2) / share.total);
    if(share.missed && !tenths) tenths = 1;
    canvas_set_font(canvas, FontPrimary);
    snprintf(
        line,
        sizeof(line),
        "%lu.%lu%%",
        (unsigned long)(tenths / 10),
        (unsigned long)(tenths % 10));
    canvas_draw_str(canvas, 2, y + 11, line);
}

/* How often a module and its base did not hear each other; for a base with all modules */
static void draw_report_link(Canvas* canvas, const NetatmoReportModule* module) {
    const bool base = module->kind == NetatmoKindBase;
    draw_report_share(canvas, 20, true, "Missed by the base", module->to_base);
    draw_report_share(
        canvas,
        48,
        false,
        base ? "Missed by its modules" : "Missed by the module",
        module->to_module);
}

/* CO2 calibration of a module */
static void
    draw_report_calibration(Canvas* canvas, const App* app, const NetatmoReportModule* module) {
    char line[40];
    const NetatmoCo2Cal* cal =
        netatmo_co2_cal_find(app->history_cal, app->history_cal_count, module->id);
    if(!cal) {
        canvas_draw_str(canvas, 2, 23, "CO2 is not calibrated.");
        canvas_draw_str(canvas, 2, 36, "There are no ppm values yet.");
        canvas_draw_str(canvas, 2, 49, "See CO2 calib. in Config.");
        return;
    }
    char date[20];
    format_date(cal->date, date, sizeof(date));
    snprintf(line, sizeof(line), "CO2 calibrated: %s", date);
    canvas_draw_str(canvas, 2, 20, line);
    snprintf(
        line,
        sizeof(line),
        "Reference: %u ppm%s",
        cal->ppm,
        cal->ppm <= NETATMO_FRESH_AIR_PPM ? " (fresh air)" : "");
    canvas_draw_str(canvas, 2, 31, line);
    snprintf(line, sizeof(line), "at raw value: %lu", (unsigned long)cal->raw);
    canvas_draw_str(canvas, 2, 42, line);
    /* calibrate_auto() waits until it is more than CO2_CAL_DAYS days old. */
    uint32_t due = netatmo_time(
        cal->date / 10000, cal->date / 100 % 100, cal->date % 100 + CO2_CAL_DAYS + 1, 0, 0, 0);
    netatmo_time_format(due, date, sizeof(date));
    snprintf(line, sizeof(line), "Automatic from: %.10s", date);
    canvas_draw_str(canvas, 2, 53, line);
    if(cal->checked) {
        format_date(cal->checked, date, sizeof(date));
    } else {
        snprintf(date, sizeof(date), "none");
    }
    snprintf(line, sizeof(line), "Last failed try: %s", date);
    canvas_draw_str(canvas, 2, 63, line);
}

/* Highest, average and lowest value, and when */
static void draw_report_metric(
    Canvas* canvas,
    const App* app,
    const NetatmoReportModule* module,
    NetatmoMetric metric) {
    static const char* const names[] = {"max", "avg", "min"};
    const NetatmoStats* stats = &module->stats[metric];
    const int32_t values[] = {stats->max, netatmo_stats_average(stats), stats->min};
    const uint32_t times[] = {stats->max_time, 0, stats->min_time};
    char line[40];
    snprintf(
        line,
        sizeof(line),
        "%s, %s",
        metric_infos[metric].title,
        metric_unit(metric, app->fahrenheit));
    canvas_draw_str(canvas, 2, 20, line);
    for(uint8_t i = 0; i < 3; ++i) {
        uint8_t y = 34 + i * 14;
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, y, names[i]);
        if(times[i]) {
            netatmo_time_pretty(times[i], false, line, sizeof(line));
            canvas_draw_str_aligned(canvas, 126, y, AlignRight, AlignBottom, line);
        }
        canvas_set_font(canvas, FontPrimary);
        format_metric(metric, values[i], app->fahrenheit, false, line, sizeof(line));
        canvas_draw_str(canvas, 26, y, line);
    }
}

/* One dot for each page, the current one larger.  This place is free on all pages. */
static void draw_report_dots(Canvas* canvas, const NetatmoReportModule* module, uint8_t current) {
    uint8_t x = 124;
    for(uint8_t page = ReportPageCount; page > 0; --page) {
        if(!report_has_page(module, page - 1)) continue;
        if(page - 1 == current) {
            canvas_draw_box(canvas, x, 40, 3, 3);
        } else {
            canvas_draw_dot(canvas, x + 1, 41);
        }
        x -= 5;
    }
}

void draw_report(Canvas* canvas, void* context) {
    App* app = app_from_model(context);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const NetatmoReport* report = app->report;
    char line[24];
    if(!report) {
        /* just closed */
    } else if(!app->report_ready) {
        uint16_t files = app->report_files;
        uint16_t done = app->report_files_done;
        canvas_draw_str_aligned(canvas, 64, 24, AlignCenter, AlignBottom, "Reading history...");
        canvas_set_font(canvas, FontSecondary);
        snprintf(line, sizeof(line), "%u of %u days", done, files);
        canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignBottom, line);
        canvas_draw_frame(canvas, 14, 43, 100, 7);
        if(files) canvas_draw_box(canvas, 14, 43, 100 * done / files, 7);
    } else if(!report->count) {
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignBottom, "No saved readings");
        if(report_periods[app->report_period].hours) {
            canvas_set_font(canvas, FontSecondary);
            snprintf(
                line, sizeof(line), "in the last %s", report_periods[app->report_period].name);
            canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, line);
        }
    } else if(!app->report_module) {
        draw_report_overview(canvas, app);
    } else {
        const NetatmoReportModule* module = &report->modules[app->report_module - 1];
        uint8_t page = app->report_page;
        snprintf(
            line,
            sizeof(line),
            "%u/%u%s",
            app->report_module,
            report->count,
            report->full ? "+" : "");
        draw_header(canvas, app, module->id, module->kind, line);
        if(page != ReportPageSummary) draw_report_dots(canvas, module, page);
        if(page == ReportPageSummary) {
            draw_report_summary(canvas, module);
        } else if(page == ReportPageLink) {
            draw_report_link(canvas, module);
        } else if(page == ReportPageCalibration) {
            draw_report_calibration(canvas, app, module);
        } else {
            draw_report_metric(canvas, app, module, page - ReportPageMetric);
        }
    }
    furi_mutex_release(app->mutex);
}

bool report_input_callback(InputEvent* event, void* context) {
    App* app = context;
    if(event->key == InputKeyBack) {
        if(event->type != InputTypeShort && event->type != InputTypeLong) return false;
        view_dispatcher_switch_to_view(app->dispatcher, ViewIdConfig);
        report_close(app);
        return true;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    uint8_t count = app->report && app->report_ready ? app->report->count : 0;
    if(count) {
        /* The overview comes first. */
        uint8_t screens = count + 1;
        uint8_t module = app->report_module;
        uint8_t page = app->report_page;
        if(event->key == InputKeyUp) module = (module + screens - 1) % screens;
        if(event->key == InputKeyDown) module = (module + 1) % screens;
        if(module) {
            const NetatmoReportModule* shown = &app->report->modules[module - 1];
            if(event->key == InputKeyRight) {
                do {
                    page++;
                } while(page < ReportPageCount && !report_has_page(shown, page));
                if(page == ReportPageCount) page = app->report_page;
            }
            if(event->key == InputKeyLeft && page) {
                do {
                    page--;
                } while(!report_has_page(shown, page));
            }
            /* The same page of another module, if it has that */
            if(!report_has_page(shown, page)) page = ReportPageSummary;
        } else {
            page = ReportPageSummary;
        }
        app->report_module = module;
        app->report_page = page;
    }
    furi_mutex_release(app->mutex);
    refresh_view(app->view_report);
    return true;
}
