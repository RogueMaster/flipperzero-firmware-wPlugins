/* The thread that reads the CSV files for the report and the trends, and what both screens
 * draw. */
#include "app.h"

#define REPORT_DAYS 366 /* including today */

static void report_line(const char* line, void* context) {
    App* app = context;
    NetatmoRecord record;
    if(!netatmo_record_parse(line, &record)) {
        const uint8_t freqs = netatmo_record_listened(line, &record.time);
        if(record.time >= app->report_start) app->report->freqs |= freqs;
        return;
    }
    if(!is_shown(app, record.id) || record.time < app->report_start) return;
    netatmo_record_calibrate(&record, app->history_cal, app->history_cal_count);
    netatmo_report_add(app->report, &record);
}

/* day: since 2000-01-01, as in netatmo_time() */
static void csv_path_of_day(uint32_t day, char* out, size_t size) {
    char date[20];
    netatmo_time_format(day * SECONDS_PER_DAY, date, sizeof(date));
    snprintf(out, size, APP_DATA_PATH("%.10s.csv"), date);
}

static void history_report(App* app) {
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    uint32_t time = netatmo_time(now.year, now.month, now.day, now.hour, now.minute, now.second);
    uint32_t today = time / SECONDS_PER_DAY;
    const uint32_t span = report_periods[app->report_period].hours * 3600u;
    app->report_start = span && time > span ? time - span : 0;
    const uint32_t max_age = app->report_start ? today - app->report_start / SECONDS_PER_DAY :
                                                 REPORT_DAYS - 1;
    /* One bit for each day with a file, by its age: takes little memory. */
    uint8_t days[(REPORT_DAYS + 7) / 8] = {0};
    uint16_t count = 0;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* dir = storage_file_alloc(storage);
    if(storage_dir_open(dir, STORAGE_APP_DATA_PATH_PREFIX)) {
        FileInfo info;
        char name[32];
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            uint32_t date = netatmo_csv_date(name);
            if(!date || file_info_is_dir(&info)) continue;
            uint32_t day = netatmo_time(date / 10000, date / 100 % 100, date % 100, 0, 0, 0) /
                           SECONDS_PER_DAY;
            uint32_t age = today - day; /* huge for a day in the future */
            if(age > max_age || (days[age / 8] & (1 << age % 8))) continue;
            days[age / 8] |= 1 << age % 8;
            count++;
        }
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    furi_record_close(RECORD_STORAGE);

    app->report_files = count;
    for(uint16_t age = REPORT_DAYS; age-- > 0 && !app->history_cancel;) {
        if(!(days[age / 8] & (1 << age % 8))) continue;
        char path[48];
        csv_path_of_day(today - age, path, sizeof(path));
        csv_feed(app, path, app->report_start, 0, &app->history_cancel, report_line, app);
        app->report_files_done++;
    }
    netatmo_report_finish(app->report);
    netatmo_report_overview(app->report, &app->report_overview);
    if(app->history_cancel) return;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->report_ready = true;
    furi_mutex_release(app->mutex);
    refresh_view(app->view_report);
}

static void trend_line(const char* line, void* context) {
    App* app = context;
    NetatmoRecord record;
    if(!netatmo_record_parse(line, &record) || !is_shown(app, record.id)) return;
    /* csv_feed() goes a bit too far, and parts must not overlap: rows would count twice. */
    if(record.time < app->trend_from || record.time >= app->trend_to) return;
    if(record.id == app->trend_new->id)
        netatmo_record_calibrate(&record, app->history_cal, app->history_cal_count);
    netatmo_trend_add(app->trend_new, &record);
}

/* start <= time < end */
static void trend_read(App* app, uint32_t start, uint32_t end) {
    app->trend_from = start;
    app->trend_to = end;
    for(uint32_t day = start / SECONDS_PER_DAY; day <= (end - 1) / SECONDS_PER_DAY; ++day) {
        char path[48];
        csv_path_of_day(day, path, sizeof(path));
        csv_feed(app, path, start, end, &app->history_cancel, trend_line, app);
    }
}

/* Hidden modules do not show up anywhere. */
static void trend_drop_hidden(const App* app, NetatmoTrend* trend) {
    uint8_t kept = 0;
    for(uint8_t i = 0; i < trend->link_count; ++i) {
        if(!is_shown(app, netatmo_module_id(trend->id, trend->links[i].number))) continue;
        if(kept != i) trend->links[kept] = trend->links[i];
        kept++;
    }
    trend->link_count = kept;
}

static void history_trend(App* app) {
    uint32_t start = app->trend_new->start;
    uint32_t span = app->trend_new->span;
    const bool base = netatmo_trend_is_base(app->trend_new);
    /* What the valves asked for at the start of the period */
    if(base && start > 15 * 60) trend_read(app, start - 15 * 60, start);
    trend_read(app, start, start + span);
    netatmo_trend_join(app->trend_new);
    trend_drop_hidden(app, app->trend_new);
    /* For the left edge of the graphs.  Mostly the last minutes before are enough. */
    const uint32_t earlier[] = {MIN(30u * 60, span), span};
    for(uint8_t i = 0; i < COUNT_OF(earlier) && !app->history_cancel; ++i) {
        if(i && base) break; /* of a base only the last half hour */
        if(start <= earlier[i] || !netatmo_trend_needs_earlier(app->trend_new)) break;
        trend_read(app, start - earlier[i], start);
    }
    if(app->history_cancel) return;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    NetatmoTrend* shown = app->trend;
    app->trend = app->trend_new;
    app->trend_new = shown;
    furi_mutex_release(app->mutex);
    refresh_view(app->view_trend);
}

static int32_t history_thread_callback(void* context) {
    App* app = context;
    uint32_t start = furi_get_tick();
    if(app->report) {
        history_report(app);
    } else {
        history_trend(app);
    }
    FURI_LOG_I(
        TAG,
        "history %s in %lu ms%s",
        app->report ? "report" : "trend",
        (unsigned long)(furi_get_tick() - start),
        app->history_cancel ? ", cancelled" : "");
    app->history_busy = false;
    return 0;
}

/* Waits for the piece being read at most. */
void history_stop(App* app) {
    if(!app->history_thread) return;
    app->history_cancel = true;
    furi_thread_join(app->history_thread);
    furi_thread_free(app->history_thread);
    app->history_thread = NULL;
    app->history_cancel = false;
}

/* Called regularly: a finished thread would keep its memory. */
void history_finish(App* app) {
    if(!app->history_busy) history_stop(app);
}

/* Builds app->report if there is one, otherwise app->trend_new. */
void history_start(App* app) {
    memcpy(app->history_cal, app->co2_cal, sizeof(app->history_cal));
    app->history_cal_count = app->co2_cal_count;
    app->history_busy = true;
    app->history_thread =
        furi_thread_alloc_ex("NetatmoHistory", 2048, history_thread_callback, app);
    furi_thread_set_priority(app->history_thread, FuriThreadPriorityLow);
    furi_thread_start(app->history_thread);
}

const MetricInfo metric_infos[NetatmoMetricCount] = {
    [NetatmoMetricTemp] = {"Temperature", "C", false, 10},
    [NetatmoMetricCo2] = {"CO2", "ppm", true, 1000},
    [NetatmoMetricHumidity] = {"Humidity", "%", true, 40},
    [NetatmoMetricWind] = {"Wind speed", "km/h", false, 50},
    [NetatmoMetricTarget] = {"Target temp.", "C", false, 10},
    [NetatmoMetricOpen] = {"Valve open", "%", true, 1000},
};

static bool is_temp(NetatmoMetric metric) {
    return metric == NetatmoMetricTemp || metric == NetatmoMetricTarget;
}

const char* metric_unit(NetatmoMetric metric, bool fahrenheit) {
    return is_temp(metric) && fahrenheit ? "F" : metric_infos[metric].unit;
}

void format_metric(
    NetatmoMetric metric,
    int32_t tenths,
    bool fahrenheit,
    bool whole,
    char* out,
    size_t size) {
    if(is_temp(metric) && fahrenheit) tenths = netatmo_tenths_fahrenheit(tenths);
    if(whole || metric_infos[metric].whole) {
        snprintf(out, size, "%ld", (long)netatmo_tenths_round(tenths));
        return;
    }
    uint32_t value = tenths < 0 ? -tenths : tenths;
    snprintf(
        out,
        size,
        "%s%lu.%lu",
        tenths < 0 ? "-" : "",
        (unsigned long)(value / 10),
        (unsigned long)(value % 10));
}

/* The bar with a device, its kind and more.  The caller holds the mutex. */
void draw_header(Canvas* canvas, const App* app, uint32_t id, NetatmoKind kind, const char* info) {
    char device[NETATMO_NAME_SIZE];
    char text[32];
    format_device(app, id, device, sizeof(device));
    snprintf(text, sizeof(text), "%s %s", netatmo_kind_info(kind)->name, info);
    draw_bar(canvas, device, text, false);
}
