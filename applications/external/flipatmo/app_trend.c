/* The trends: graphs of the last hours. */
#include "app.h"

static const uint8_t trend_hours[] = {1, 3, 6, 12, 24};

/* (Re)load the selected module if it or the time span changed, soon after a new
 * reading of it was saved, or if the graph can move on by a column. */
void trend_update(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    uint32_t id = app->sensor_count ? app->sensors[app->selected]->data.id : 0;
    furi_mutex_release(app->mutex);
    uint32_t span = trend_hours[app->trend_hours_index] * 3600;
    if(id == app->trend_id && span == app->trend_span) {
        uint32_t interval = span / NETATMO_TREND_COLUMNS;
        if(interval < 30) interval = 30;
        if(app->trend_dirty) interval = 10;
        if(app->history_busy || furi_get_tick() - app->trend_started < interval * 1000) return;
    }
    history_stop(app);
    app->trend_id = id;
    app->trend_span = span;
    app->trend_started = furi_get_tick();
    app->trend_dirty = false;
    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    uint32_t time = netatmo_time(now.year, now.month, now.day, now.hour, now.minute, now.second);
    netatmo_trend_init(app->trend_new, id, time + 1 - span, span);
    history_start(app);
}

void trend_open(App* app) {
    NetatmoTrend* trends[2];
    for(uint8_t i = 0; i < 2; ++i) {
        trends[i] = malloc(sizeof(NetatmoTrend));
        netatmo_trend_init(trends[i], 0, 0, 1);
    }
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->trend = trends[0];
    app->trend_new = trends[1];
    furi_mutex_release(app->mutex);
    app->trend_span = 0; /* loads at once */
    app->trend_page = 0;
    trend_update(app);
    view_dispatcher_switch_to_view(app->dispatcher, ViewIdTrend);
}

void trend_close(App* app) {
    history_stop(app);
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    NetatmoTrend* trends[] = {app->trend, app->trend_new};
    app->trend = NULL;
    app->trend_new = NULL;
    furi_mutex_release(app->mutex);
    free(trends[0]);
    free(trends[1]);
}

static bool trend_graph(const NetatmoTrend* trend, uint8_t metric) {
    /* The target is a line in the graph of the temperature, if there is one. */
    if(metric == NetatmoMetricTarget && trend->metrics[NetatmoMetricTemp].stats.count)
        return false;
    return trend->metrics[metric].stats.count;
}

/* The end of a line so far; x < 0 at the start */
typedef struct {
    int16_t x;
    int16_t y;
} TrendLine;

/* Dots for a time in which nothing was received */
static void draw_trend_line(Canvas* canvas, TrendLine* line, int16_t x, int16_t y, bool dots) {
    if(line->x < 0) {
        canvas_draw_dot(canvas, x, y);
    } else if(!dots) {
        canvas_draw_line(canvas, line->x, line->y, x, y);
    } else {
        int16_t dx = x - line->x;
        int16_t dy = y - line->y;
        int16_t length = MAX(dx, abs(dy));
        for(int16_t i = 3; i < length; i += 3) {
            canvas_draw_dot(canvas, line->x + dx * i / length, line->y + dy * i / length);
        }
        canvas_draw_dot(canvas, x, y);
    }
    line->x = x;
    line->y = y;
}

/* One value: the graph on the left, the numbers on the right */
static void draw_trend_metric(
    Canvas* canvas,
    const NetatmoTrend* trend,
    NetatmoMetric metric,
    uint8_t top,
    uint8_t height,
    bool inverse,
    bool fahrenheit) {
    const int32_t min_range = metric_infos[metric].min_range;
    const NetatmoTrendMetric* data = &trend->metrics[metric];

    canvas_set_color(canvas, ColorBlack);
    if(inverse) {
        canvas_draw_box(canvas, 0, top, 128, height);
        canvas_set_color(canvas, ColorWhite);
    }

    int32_t edge;
    bool gap = false;
    bool has_edge = netatmo_trend_edge(trend, data, &edge, &gap);
    int32_t low = data->stats.min;
    int32_t high = data->stats.max;
    if(has_edge) {
        low = MIN(low, edge);
        high = MAX(high, edge);
    }
    int32_t target = 0;
    const bool targets = metric == NetatmoMetricTemp &&
                         netatmo_trend_target(trend, NETATMO_TREND_COLUMNS - 1, &target);
    if(targets) {
        for(uint8_t x = 0; x < NETATMO_TREND_COLUMNS; ++x) {
            if(!netatmo_trend_target(trend, x, &target)) continue;
            low = MIN(low, target);
            high = MAX(high, target);
        }
    }
    if(metric == NetatmoMetricOpen) {
        low = 0; /* always the whole scale */
        high = 1000;
    }
    int32_t range = high - low;
    if(range < min_range) {
        low -= (min_range - range) / 2;
        range = min_range;
    }
    uint8_t graph_height = height - 4;
    uint8_t max_gap = netatmo_trend_max_gap(trend);
    TrendLine line = {.x = -1};
    for(uint8_t x = 0; x < NETATMO_TREND_COLUMNS; ++x) {
        int32_t value;
        if(x == 0 && has_edge) {
            value = edge;
        } else if(!netatmo_trend_column(data, x, &value)) {
            continue;
        }
        int16_t y = top + 2 + graph_height - 1 - (value - low) * (graph_height - 1) / range;
        draw_trend_line(canvas, &line, x, y, gap || x - line.x > max_gap);
        if(x) gap = false; /* only about the line from the edge */
    }

    for(uint8_t x = 0; targets && x < NETATMO_TREND_COLUMNS; ++x) {
        if(x % 5 > 2 || !netatmo_trend_target(trend, x, &target)) continue;
        canvas_draw_dot(
            canvas, x, top + 2 + graph_height - 1 - (target - low) * (graph_height - 1) / range);
    }

    char lowest[16];
    char highest[16];
    char text[36];
    /* Too wide, e.g. -12.3/-10.1: without decimals */
    for(uint8_t whole = 0; whole < 2; ++whole) {
        format_metric(metric, data->stats.min, fahrenheit, whole, lowest, sizeof(lowest));
        format_metric(metric, data->stats.max, fahrenheit, whole, highest, sizeof(highest));
        if(strlen(lowest) + strlen(highest) <= 8) break;
    }
    snprintf(text, sizeof(text), "%s/%s", lowest, highest);
    draw_tiny(canvas, 127, top + 6, AlignRight, text);

    /* The latest value with a small unit; the low humidity graph is just high
     * enough for both lines. */
    const char* unit = metric_unit(metric, fahrenheit);
    uint8_t y = top + MIN(height, 15);
    canvas_draw_str_aligned(canvas, 127, y, AlignRight, AlignBottom, unit);
    uint8_t unit_width = canvas_string_width(canvas, unit);
    format_metric(metric, data->last, fahrenheit, false, text, sizeof(text));
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126 - unit_width, y, AlignRight, AlignBottom, text);
    if(targets && height >= 24) { /* the current target */
        netatmo_trend_target(trend, NETATMO_TREND_COLUMNS - 1, &target);
        format_metric(metric, target, fahrenheit, false, lowest, sizeof(lowest));
        snprintf(text, sizeof(text), "to %s", lowest);
        draw_tiny(canvas, 127, y + 8, AlignRight, text);
    }
    canvas_set_color(canvas, ColorBlack);
}

/* Tenths of a percent; without decimals from 10 % on */
static void format_share(int32_t tenths, char* out, size_t size) {
    if(tenths >= 100) {
        snprintf(out, size, "%ld", (long)netatmo_tenths_round(tenths));
    } else {
        snprintf(out, size, "%ld.%ld", (long)(tenths / 10), (long)(tenths % 10));
    }
}

/* What one module of a base missed: its name and the line, at the right the average and below
 * it the highest value.  The scale is the same for all modules. */
static void draw_trend_link(
    Canvas* canvas,
    const App* app,
    const NetatmoTrend* trend,
    const NetatmoTrendLink* link,
    int32_t scale,
    uint8_t top,
    uint8_t height,
    bool inverse) {
    canvas_set_color(canvas, ColorBlack);
    if(inverse) {
        canvas_draw_box(canvas, 0, top, 128, height);
        canvas_set_color(canvas, ColorWhite);
    }
    const uint8_t bottom = top + height - 2;
    const uint8_t max_gap = netatmo_trend_max_gap(trend);
    int32_t edge = 0;
    bool gap = false;
    const bool has_edge = netatmo_trend_link_edge(trend, link, &edge, &gap);
    TrendLine line = {.x = -1};
    int32_t left = 0; /* the highest values where the name could be */
    int32_t right = 0;
    for(uint8_t x = 0; x < NETATMO_TREND_COLUMNS; ++x) {
        int32_t value = netatmo_share_tenths(link->missed[x], link->total[x]);
        if(x == 0 && has_edge) {
            value = edge;
        } else if(!link->total[x]) {
            continue;
        }
        if(x < 40) left = MAX(left, value);
        if(x >= NETATMO_TREND_COLUMNS - 40) right = MAX(right, value);
        int16_t y = bottom - value * (height - 4) / scale;
        draw_trend_line(canvas, &line, x, y, gap || x - line.x > max_gap);
        if(x) gap = false; /* only about the line from the edge */
    }

    char text[36];
    char share[28];
    format_device(app, netatmo_module_id(trend->id, link->number), text, sizeof(text));
    /* Where the line leaves more room */
    if(left > right) {
        draw_tiny(canvas, 88, top + 7, AlignRight, text);
    } else {
        draw_tiny(canvas, 1, top + 7, AlignLeft, text);
    }

    char highest[28];
    format_share(netatmo_trend_link_max(link), highest, sizeof(highest));
    format_share(netatmo_share_tenths(link->all.missed, link->all.total), share, sizeof(share));
    if(height < 16) { /* average/max% in one line */
        snprintf(text, sizeof(text), "/%s%%", highest);
        canvas_draw_str_aligned(canvas, 127, top + 8, AlignRight, AlignBottom, text);
        const uint8_t x = 126 - canvas_string_width(canvas, text);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, x, top + 8, AlignRight, AlignBottom, share);
    } else {
        const uint8_t y = top + (height - 16) / 2;
        canvas_draw_str_aligned(canvas, 127, y + 9, AlignRight, AlignBottom, "%");
        snprintf(text, sizeof(text), "max %s", highest);
        canvas_draw_str_aligned(canvas, 127, y + 15, AlignRight, AlignBottom, text);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 123, y + 9, AlignRight, AlignBottom, share);
    }
    canvas_set_color(canvas, ColorBlack);
}

/* Average demand for heat of the modules; at the right the latest value and the average */
static void
    draw_trend_heat(Canvas* canvas, const NetatmoTrend* trend, uint8_t top, uint8_t height) {
    uint8_t average = 0;
    uint8_t last = 0;
    if(!netatmo_trend_heat(trend, &average, &last)) return;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, top, 128, height);
    canvas_set_color(canvas, ColorWhite);
    /* The title has its own line. */
    draw_tiny(canvas, 1, top + 7, AlignLeft, "heat demand");
    const uint8_t bottom = top + height - 2;
    TrendLine line = {.x = -1};
    for(uint8_t x = 0; x < NETATMO_TREND_COLUMNS; ++x) {
        const uint8_t value = trend->heat.columns[x];
        if(value == NETATMO_DEMAND_UNKNOWN) continue;
        draw_trend_line(canvas, &line, x, bottom - value * (height - 11) / 100, x - line.x > 1);
    }
    char text[12];
    canvas_draw_str_aligned(canvas, 127, top + 17, AlignRight, AlignBottom, "%");
    snprintf(text, sizeof(text), "avg %u", average);
    canvas_draw_str_aligned(canvas, 127, top + height - 2, AlignRight, AlignBottom, text);
    snprintf(text, sizeof(text), "%u", last);
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_str_aligned(canvas, 123, top + 17, AlignRight, AlignBottom, text);
    canvas_set_color(canvas, ColorBlack);
}

/* The heat demand gets most of the first page; the lines of the modules are low, as they
 * only have to show when the reception was bad. */
#define TREND_HEAT_HEIGHT 33
#define TREND_TOP         9 /* below the bar */
#define TREND_HEIGHT      (64 - TREND_TOP)
#define TREND_LINK_HEIGHT 11
#define TREND_LINKS       5 /* on a page */
#define TREND_HEAT_LINKS  2 /* on the page with the heat demand */

static bool trend_has_heat(const NetatmoTrend* trend) {
    uint8_t average, last;
    return netatmo_trend_heat(trend, &average, &last);
}

static uint8_t trend_pages(const NetatmoTrend* trend) {
    uint8_t places = trend->link_count;
    if(trend_has_heat(trend)) places += TREND_LINKS - TREND_HEAT_LINKS;
    return MAX(1, (places + TREND_LINKS - 1) / TREND_LINKS);
}

static void draw_trend_base(Canvas* canvas, const App* app, const NetatmoTrend* trend) {
    int32_t scale = 100; /* at least 10 % */
    for(uint8_t i = 0; i < trend->link_count; ++i) {
        scale = MAX(scale, netatmo_trend_link_max(&trend->links[i]));
    }
    const bool heat = trend_has_heat(trend);
    const uint8_t page = app->trend_page % trend_pages(trend);
    uint8_t height = TREND_LINK_HEIGHT;
    if(!heat && trend->link_count && trend->link_count < TREND_LINKS) {
        height = MIN(TREND_HEIGHT / trend->link_count, 18);
    }
    uint8_t first = page * TREND_LINKS;
    uint8_t count = TREND_LINKS;
    uint8_t top = TREND_TOP;
    bool inverse = true;
    if(heat && page == 0) {
        draw_trend_heat(canvas, trend, top, TREND_HEAT_HEIGHT);
        top += TREND_HEAT_HEIGHT;
        inverse = false;
        count = TREND_HEAT_LINKS;
    } else if(heat) {
        first -= TREND_LINKS - TREND_HEAT_LINKS;
    }
    for(uint8_t i = first; i < first + count && i < trend->link_count; ++i) {
        draw_trend_link(canvas, app, trend, &trend->links[i], scale, top, height, inverse);
        top += height;
        inverse = !inverse;
    }
}

void draw_trend(Canvas* canvas, void* context) {
    App* app = app_from_model(context);
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const NetatmoTrend* trend = app->trend;
    if(trend && !app->sensor_count) {
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignBottom, "No sensor selected");
    } else if(trend) {
        const NetatmoReading* data = &app->sensors[app->selected]->data;
        uint8_t hours = trend_hours[app->trend_hours_index];
        char line[24];
        snprintf(line, sizeof(line), "%uh", hours);
        const bool loaded = trend->id == data->id && trend->span == hours * 3600u;
        if(data->kind == NetatmoKindBase) {
            const uint8_t pages = loaded ? trend_pages(trend) : 1;
            const uint8_t page = app->trend_page % pages;
            const char* title = loaded && trend_has_heat(trend) && !page ? "" : "missed ";
            snprintf(line, sizeof(line), "%s%uh", title, hours);
            if(pages > 1) {
                snprintf(line, sizeof(line), "%s%uh %u/%u", title, hours, page + 1, pages);
            }
            char device[NETATMO_NAME_SIZE];
            format_device(app, data->id, device, sizeof(device));
            draw_bar(canvas, device, line, false);
        } else {
            draw_header(canvas, app, data->id, data->kind, line);
        }

        uint8_t count = 0;
        for(uint8_t i = 0; !netatmo_trend_is_base(trend) && i < NetatmoMetricCount; ++i) {
            if(trend_graph(trend, i)) count++;
        }
        if(!loaded) {
            canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignBottom, "Reading...");
        } else if(trend->link_count || trend_has_heat(trend)) {
            draw_trend_base(canvas, app, trend);
        } else if(!count) {
            snprintf(line, sizeof(line), "No values in %u h", hours);
            canvas_draw_str_aligned(canvas, 64, 40, AlignCenter, AlignBottom, line);
        } else {
            /* Every other graph is inverse, which separates them.  Humidity and the
             * opening of a valve get a low one if there are others. */
            uint8_t total = TREND_HEIGHT;
            uint8_t low_height = total;
            if(count > 1 && (trend_graph(trend, NetatmoMetricHumidity) ||
                             trend_graph(trend, NetatmoMetricOpen))) {
                low_height = 17; /* no device has both */
                total -= low_height;
                count--;
            }
            uint8_t top = TREND_TOP;
            bool inverse = true;
            for(uint8_t i = 0; i < NetatmoMetricCount; ++i) {
                if(!trend_graph(trend, i)) continue;
                bool is_low = i == NetatmoMetricHumidity || i == NetatmoMetricOpen;
                uint8_t height = is_low ? low_height : total / count;
                draw_trend_metric(canvas, trend, i, top, height, inverse, app->fahrenheit);
                top += height;
                inverse = !inverse;
            }
        }
    }
    furi_mutex_release(app->mutex);
}

bool trend_input_callback(InputEvent* event, void* context) {
    App* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    switch(event->key) {
    case InputKeyLeft:
    case InputKeyBack:
        /* Only a new press: a held key would go on in the next screen. */
        if(event->type == InputTypeShort) {
            refresh_view(app->view_detail);
            view_dispatcher_switch_to_view(app->dispatcher, ViewIdDetail);
            trend_close(app);
        }
        return true;
    case InputKeyUp:
        select_previous(app);
        app->trend_page = 0;
        break;
    case InputKeyDown:
        select_next(app);
        app->trend_page = 0;
        break;
    case InputKeyRight: /* more modules of a base */
        if(event->type == InputTypeShort) app->trend_page++;
        refresh_view(app->view_trend);
        return true;
    case InputKeyOk:
        if(event->type != InputTypeShort) return true;
        app->trend_hours_index = (app->trend_hours_index + 1) % sizeof(trend_hours);
        break;
    default:
        return true;
    }
    trend_update(app);
    refresh_view(app->view_trend);
    return true;
}
