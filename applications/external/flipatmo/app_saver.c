/* Screensaver: shows the main value of the current list screen, or the device of the detail
 * page, in large digits or icons when no key was pressed for a while. */
#include "app.h"

/* A CO2 level above this comes with the name of its module. */
#define SAVER_NAME_PPM 800

/* A high CO2 level takes turns with the other screens. */
#define SAVER_ALERT_MS 4000

/* --- What to show ------------------------------------------------------- */

/* Whether a device is a module of this base station; without one, all devices pass. */
static bool belongs_to(const NetatmoReading* base, const NetatmoReading* data) {
    if(!base) return true;
    for(uint8_t i = 0; i < base->link_count; ++i) {
        if(is_linked(base, data, i)) return true;
    }
    return false;
}

/* CO2 level in ppm, 0 if the module is not calibrated or the value is old */
static uint16_t recent_co2(const Sensor* sensor) {
    return co2_is_recent(sensor) ? sensor->co2_ppm : 0;
}

/* The module with the highest level, NULL if no level is known.  With a base station, only
 * its modules count.  The caller holds the mutex. */
static const Sensor* highest_co2(const App* app, const NetatmoReading* base) {
    const Sensor* highest = NULL;
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        const Sensor* sensor = app->sensors[i];
        if(!belongs_to(base, &sensor->data)) continue;
        if(recent_co2(sensor) > (highest ? highest->co2_ppm : 0)) highest = sensor;
    }
    return highest;
}

/* The device of the open detail page, NULL if there is none.  The caller holds the mutex. */
static const Sensor* detail_sensor(const App* app) {
    if(!app->detail_shown || app->selected >= app->sensor_count) return NULL;
    return app->sensors[app->selected];
}

/* The detail page has the same screensaver as the list it was opened from, but only for its
 * device.  If that has no such value, it is the one with all values, as of the list to locate
 * a module.  The caller holds the mutex. */
static ListReading saver_screen(const App* app) {
    if(!app->detail_shown) return app->list_reading;
    const Sensor* sensor = detail_sensor(app);
    if(!sensor) return ListReadingSignal;
    const bool base = sensor->data.kind == NetatmoKindBase;
    const bool recent = is_recent(base ? sensor->last_seen : sensor->last_reading);
    bool known = false;
    if(app->list_reading == ListReadingValue) {
        known = recent && (sensor->data.fields & NetatmoFieldTemp);
    } else if(app->list_reading == ListReadingCo2) {
        known = base ? highest_co2(app, &sensor->data) != NULL : recent_co2(sensor) != 0;
    } else if(app->list_reading == ListReadingModule) {
        known = recent && (base || (sensor->data.fields & NetatmoFieldBattery));
    }
    return known ? app->list_reading : ListReadingSignal;
}

/* Whether a device has something recent to show on the screens for a single one */
static bool can_show(const App* app, const Sensor* sensor) {
    if(sensor->data.kind == NetatmoKindBase) return is_recent(sensor->last_seen);
    if(!is_recent(sensor->last_reading)) return false;
    if(saver_screen(app) == ListReadingModule) return sensor->data.fields & NetatmoFieldBattery;
    return sensor->data.fields & (NetatmoFieldTemp | NetatmoFieldWind);
}

/* The nearest device to show, NULL if there is none with a recent value.  While the usual
 * one is silent, another one takes its place, but only until it is heard again.  The caller
 * holds the mutex. */
static const Sensor* nearest(App* app) {
    const Sensor* usual = sensor_find(app, app->saver_usual_id);
    bool usual_silent = usual && !(can_show(app, usual) && in_reach(app, usual));
    uint32_t preferred = usual_silent ? app->saver_id : app->saver_usual_id;
    const Sensor* best = nearest_sensor(app, can_show, preferred);
    app->saver_id = best ? best->data.id : 0;
    if(!usual_silent) app->saver_usual_id = app->saver_id;
    return best;
}

/* The device to show: that of the open detail page, or else the nearest one.  NULL if there
 * is nothing recent.  The caller holds the mutex. */
static const Sensor* shown_sensor(App* app) {
    if(!app->detail_shown) return nearest(app);
    const Sensor* sensor = detail_sensor(app);
    /* For the other screens saver_screen() has checked it. */
    bool known = sensor && (saver_screen(app) != ListReadingSignal || can_show(app, sensor));
    return known ? sensor : NULL;
}

/* How many modules of each type a base station polls.  One not received yet counts as
 * unknown, as the types come from their own frames.  The caller holds the mutex. */
static void linked_types(const App* app, const NetatmoReading* base, uint8_t* counts) {
    memset(counts, 0, NETATMO_KIND_COUNT);
    for(uint8_t i = 0; i < base->link_count; ++i) {
        const Sensor* module = linked_sensor(app, base, i);
        NetatmoKind kind = module ? module->data.kind : NetatmoKindOther;
        counts[kind == NetatmoKindModule ? NetatmoKindOther : kind]++;
    }
}

/* Averages of the recent values */
typedef struct {
    uint8_t outdoor; /* number of values, 0 = none */
    uint8_t indoor;
    uint8_t levels;
    float outdoor_c;
    float indoor_c;
    uint16_t co2_ppm; /* of the calibrated modules, 0 = none */
    uint8_t demands; /* devices that sent one */
    uint8_t demand; /* of the valves and thermostats for heat, % */
} Averages;

/* Whole tenths, so that it is never printed as "-0.0" */
static float average_temp(int32_t tenths, uint8_t count) {
    return count ? netatmo_tenths_round(tenths * 10 / count) * 0.1f : 0;
}

/* Of the modules of a base station, or of all devices without one.  The caller holds the
 * mutex. */
static Averages averages(const App* app, const NetatmoReading* base) {
    int32_t outdoor_tenths = 0;
    int32_t indoor_tenths = 0;
    uint32_t ppm = 0;
    uint8_t outdoor = 0;
    uint8_t indoor = 0;
    uint8_t levels = 0;
    uint16_t demand = 0;
    uint8_t demands = 0;
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        const Sensor* sensor = app->sensors[i];
        const NetatmoReading* data = &sensor->data;
        if(!belongs_to(base, data)) continue;
        uint16_t level = recent_co2(sensor);
        if(level) {
            ppm += level;
            levels++;
        }
        if(!(data->fields & NetatmoFieldTemp) || !is_recent(sensor->last_reading)) continue;
        if(data->kind == NetatmoKindValve || data->kind == NetatmoKindThermostat) {
            demand += data->valve.demand;
            demands++;
        }
        int32_t tenths = (int32_t)(data->temp_c * 10 + (data->temp_c < 0 ? -0.5f : 0.5f));
        if(data->kind == NetatmoKindOutdoor) {
            outdoor_tenths += tenths;
            outdoor++;
        } else {
            /* also a valve or thermostat, which has the temperature of its room */
            indoor_tenths += tenths;
            indoor++;
        }
    }
    return (Averages){
        .outdoor = outdoor,
        .indoor = indoor,
        .levels = levels,
        .outdoor_c = average_temp(outdoor_tenths, outdoor),
        .indoor_c = average_temp(indoor_tenths, indoor),
        .co2_ppm = levels ? (ppm + levels / 2) / levels : 0,
        .demands = demands,
        .demand = demands ? (demand + demands / 2) / demands : 0,
    };
}

/* Shares in percent, NOT_KNOWN if there is nothing recent */
#define NOT_KNOWN 255
typedef struct {
    uint8_t battery;
    uint8_t to_module; /* polls of the base that the module heard */
    uint8_t to_base; /* answers of the module that the base heard */
} Status;

static Status module_status(const Sensor* sensor) {
    const NetatmoReading* data = &sensor->data;
    Status status = {NOT_KNOWN, NOT_KNOWN, NOT_KNOWN};
    if((data->fields & NetatmoFieldBattery) && is_recent(sensor->last_reading) &&
       netatmo_kind_info(data->kind)->percent_known) {
        status.battery = netatmo_battery_percent(data);
    }
    if(is_recent(sensor->last_seen) && sensor->polls.polls >= NETATMO_ANSWERS_MIN) {
        status.to_module = 100 - netatmo_missed_percent(&sensor->polls);
    }
    if(base_hears_known(sensor)) status.to_base = 100 - missed_percent(sensor);
    return status;
}

/* --- Large digits ------------------------------------------------------- */

typedef struct {
    uint8_t top;
    uint8_t height;
    uint8_t width; /* of a digit */
    uint8_t line;
    uint8_t gap;
} Digits;

static const Digits full_digits = {.top = 7, .height = 50, .width = 25, .line = 7, .gap = 4};
/* Below a name or a title */
static const Digits named_digits = {.top = 15, .height = 48, .width = 25, .line = 7, .gap = 4};
static const Digits large_digits = {.top = 2, .height = 42, .width = 21, .line = 6, .gap = 4};
/* Beside the types of the modules */
static const Digits rooms_digits = {.top = 11, .height = 42, .width = 18, .line = 6, .gap = 4};
/* In the corners at the right: humidity and CO2 */
static const Digits corner_digits = {.top = 0, .height = 21, .width = 12, .line = 4, .gap = 3};
static const Digits co2_digits = {.top = 37, .height = 18, .width = 10, .line = 3, .gap = 3};
/* Two rows */
static const Digits upper_digits = {.top = 0, .height = 35, .width = 18, .line = 5, .gap = 4};
static const Digits lower_digits = {.top = 42, .height = 21, .width = 12, .line = 4, .gap = 3};
/* Between a name and a line of small details */
static const Digits status_digits = {.top = 35, .height = 18, .width = 11, .line = 3, .gap = 3};
/* Beside those, for a less important number */
static const Digits small_digits = {.top = 46, .height = 17, .width = 10, .line = 3, .gap = 3};

/* Symbol for an average, 5x5: a circle with a stroke.  Not for a single value. */
static const uint8_t small_average[] = {0x1e, 0x19, 0x15, 0x13, 0x0f};
/* The same in a number, before the digits.  If there is another icon, it goes above that. */
#define AVERAGE '~'

static uint8_t average_size(const Digits* digits) {
    return digits->line < 5 ? 5 : 7;
}

static uint8_t char_width(char c, const Digits* digits) {
    if(c == AVERAGE) return average_size(digits);
    if(c == '.' || c == '1') return digits->line;
    if(c == '-') return digits->width / 2 + 1;
    return digits->width;
}

static uint8_t text_width(const char* text, const Digits* digits) {
    uint8_t width = 0;
    for(const char* c = text; *c; ++c)
        width += char_width(*c, digits) + digits->gap;
    return width;
}

/* A digit of seven segments; also '-', '.' and AVERAGE */
static void draw_char(Canvas* canvas, uint8_t x, char c, const Digits* digits) {
    /* Bits: top, upper right, lower right, bottom, lower left, upper left, middle */
    static const uint8_t segments[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    const uint8_t line = digits->line;
    /* The system draws a box thinner than its corners all over the screen. */
    const uint8_t radius = line < 4 ? 1 : 2;
    const uint8_t top = digits->top;
    const uint8_t width = char_width(c, digits);
    const uint8_t middle = top + (digits->height - line) / 2;
    const uint8_t bottom = top + digits->height - line;
    const uint8_t upper = middle + line - top;
    const uint8_t lower = bottom + line - middle;
    if(c == AVERAGE) { /* a circle with a stroke */
        static const uint8_t normal[] = {0x40, 0x3c, 0x32, 0x2a, 0x26, 0x1e, 0x01};
        const uint8_t size = average_size(digits);
        canvas_draw_xbm(
            canvas, x, top + digits->height - size, size, size, size == 5 ? small_average : normal);
        return;
    }
    if(c == '.') {
        canvas_draw_rbox(canvas, x, bottom, line, line, radius);
        return;
    }
    uint8_t on = c == '-' ? 0x40 : c >= '0' && c <= '9' ? segments[c - '0'] : 0;
    uint8_t right = x + width - line;
    if(on & 0x01) canvas_draw_rbox(canvas, x, top, width, line, radius);
    if(on & 0x40) canvas_draw_rbox(canvas, x, middle, width, line, radius);
    if(on & 0x08) canvas_draw_rbox(canvas, x, bottom, width, line, radius);
    if(on & 0x20) canvas_draw_rbox(canvas, x, top, line, upper, radius);
    if(on & 0x02) canvas_draw_rbox(canvas, right, top, line, upper, radius);
    if(on & 0x10) canvas_draw_rbox(canvas, x, middle, line, lower, radius);
    if(on & 0x04) canvas_draw_rbox(canvas, right, middle, line, lower, radius);
}

/* In the middle of the space from x on, with free space for a unit at its right.  The digits
 * get narrower if needed.  Returns where the unit goes. */
static uint8_t draw_number(
    Canvas* canvas,
    uint8_t x,
    uint8_t space,
    uint8_t unit_width,
    const char* text,
    Digits digits) {
    while(text_width(text, &digits) + unit_width > space)
        digits.width--;
    x += (space - text_width(text, &digits) - unit_width) / 2;
    for(const char* c = text; *c; ++c) {
        draw_char(canvas, x, *c, &digits);
        x += char_width(*c, &digits) + digits.gap;
    }
    return x;
}

/* --- The screens -------------------------------------------------------- */

/* Only the numbers are large; units and names are as small as possible, with draw_tiny().
 * For names: in that font, N and W look like M. */
static void draw_small(Canvas* canvas, uint8_t x, uint8_t y, Align align, const char* text) {
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, x, y, align, AlignBottom, text);
}

/* A temperature, as an average of more than one value with the symbol before it */
static void format_average(char* out, size_t size, float celsius, uint8_t count, bool fahrenheit) {
    if(count > 1) *out++ = AVERAGE;
    format_temp(out, count > 1 ? size - 1 : size, celsius, fahrenheit);
}

/* NULL = not known; count = number of values in it */
static void draw_temp(
    Canvas* canvas,
    uint8_t x,
    uint8_t space,
    const float* celsius,
    uint8_t count,
    bool fahrenheit,
    const Digits* digits) {
    char text[12] = "--";
    if(celsius) format_average(text, sizeof(text), *celsius, count, fahrenheit);
    if((text[0] == '-' || text[0] == AVERAGE) && celsius) { /* fit below the crosshair */
        space += x;
        x = 0;
    }
    x = draw_number(canvas, x, space, 10, text, *digits);
    canvas_draw_circle(canvas, x + 2, digits->top + 2, 2);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, x, digits->top + 17, fahrenheit ? "F" : "C");
}

/* White on black for a high level */
static void draw_co2(Canvas* canvas, const App* app, const Sensor* sensor) {
    char text[NETATMO_NAME_SIZE];
    const Digits* digits = &full_digits;
    if(co2_is_high(app, sensor)) {
        canvas_draw_box(canvas, 0, 0, 128, 64);
        canvas_set_color(canvas, ColorWhite);
    }
    if(sensor->co2_ppm > SAVER_NAME_PPM) {
        digits = &named_digits;
        format_device(app, sensor->data.id, text, sizeof(text));
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignBottom, text);
    }
    snprintf(text, sizeof(text), "%u", sensor->co2_ppm);
    uint8_t x = draw_number(canvas, 2, 126, 20, text, *digits);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, x, digits->top + 7, "CO2");
    canvas_draw_str(canvas, x, digits->top + 17, "ppm");
}

/* 7x9 water drop for the humidity; XBM: the leftmost pixel is in the lowest bit */
static const uint8_t water_drop[] = {0x08, 0x08, 0x1c, 0x1c, 0x3e, 0x7f, 0x7d, 0x3a, 0x1c};

/* Top right corner, from x on; white on black if it is bad for a room */
static void draw_humidity(Canvas* canvas, uint8_t x, const NetatmoReading* data) {
    const bool bad = humidity_is_bad(data);
    Digits digits = corner_digits;
    if(bad) digits.top += 2; /* some black above them */
    char text[8];
    snprintf(text, sizeof(text), "%u", data->humidity);
    const uint8_t width = MIN(text_width(text, &digits) + 4, 128 - x - 9);
    x = 128 - width;
    if(bad) {
        canvas_draw_box(canvas, x - 11, 0, 128, digits.top + digits.height + 2);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_xbm(canvas, x - 9, digits.top + 6, 7, 9, water_drop);
    x = draw_number(canvas, x, width, 4, text, digits);
    draw_tiny(canvas, x, digits.top + digits.height, AlignLeft, "%");
    canvas_set_color(canvas, ColorBlack);
}

static void draw_small_co2(
    Canvas* canvas,
    uint8_t x,
    uint8_t space,
    const char* text,
    const Digits* digits) {
    x = draw_number(canvas, x, space, 12, text, *digits);
    draw_tiny(canvas, x, digits->top + 7, AlignLeft, "CO2");
    draw_tiny(canvas, x, 63, AlignLeft, "ppm");
}

/* Sun behind a cloud, 31 x 25: an outdoor module */
static void draw_weather(Canvas* canvas, uint8_t x, uint8_t y) {
    const uint8_t sun_x = x + 21;
    const uint8_t sun_y = y + 9;
    canvas_draw_disc(canvas, sun_x, sun_y, 5);
    canvas_draw_line(canvas, sun_x, y, sun_x, y + 1);
    canvas_draw_line(canvas, sun_x + 8, sun_y, sun_x + 9, sun_y);
    canvas_draw_line(canvas, sun_x + 6, sun_y - 6, sun_x + 7, sun_y - 7);
    canvas_draw_line(canvas, sun_x - 6, sun_y - 6, sun_x - 7, sun_y - 7);
    canvas_draw_line(canvas, sun_x + 6, sun_y + 6, sun_x + 7, sun_y + 7);
    /* The cloud: first its outline together with a gap to the sun, then its inside */
    for(uint8_t edge = 0; edge < 3; ++edge) {
        canvas_set_color(canvas, edge == 1 ? ColorBlack : ColorWhite);
        canvas_draw_disc(canvas, x + 6, y + 18, 7 - edge);
        canvas_draw_disc(canvas, x + 13, y + 14, 8 - edge);
        canvas_draw_disc(canvas, x + 20, y + 19, 6 - edge);
        canvas_draw_box(canvas, x + 6, y + 17 + edge, 15, 9 - 2 * edge);
    }
    canvas_set_color(canvas, ColorBlack);
}

/* Large temperature, and at its right humidity and CO2.  Only indoor modules measure CO2;
 * a symbol marks an outdoor one. */
static void draw_climate(Canvas* canvas, const Sensor* sensor, bool fahrenheit) {
    const uint8_t left = 82;
    draw_temp(canvas, 0, left, &sensor->data.temp_c, 1, fahrenheit, &rooms_digits);
    if(sensor->data.fields & NetatmoFieldHumidity) {
        draw_humidity(canvas, left, &sensor->data);
    }
    if(sensor->data.kind == NetatmoKindOutdoor) draw_weather(canvas, 94, 38);
    if(sensor->data.kind != NetatmoKindIndoor) return;
    char text[8] = "--";
    uint16_t ppm = recent_co2(sensor);
    if(ppm) snprintf(text, sizeof(text), "%u", ppm);
    draw_number(canvas, left, 128 + co2_digits.gap - left, 0, text, co2_digits);
    draw_tiny(canvas, 106, 63, AlignCenter, "CO2 ppm");
}

/* Temperature of the room, and below it the target */
static void draw_heating(Canvas* canvas, const NetatmoReading* data, bool fahrenheit) {
    char text[12];
    draw_temp(canvas, 0, 128, &data->temp_c, 1, fahrenheit, &upper_digits);
    format_temp(text, sizeof(text), data->valve.target * 0.1f, fahrenheit);
    draw_small(canvas, 6, 61, AlignLeft, "target");
    uint8_t x = draw_number(canvas, 38, 88, 5, text, lower_digits);
    canvas_draw_circle(canvas, x + 1, lower_digits.top + 1, 1);
}

static void draw_wind(Canvas* canvas, uint8_t left, const NetatmoReading* data) {
    char text[12];
    snprintf(text, sizeof(text), "%.1f", (double)data->wind_kmh);
    draw_number(canvas, left, 88 - left, 0, text, large_digits);
    draw_tiny(canvas, 42 + left / 2, 57, AlignCenter, "km/h");
    /* As on the detail page: the arrow points where the wind blows to, the text says
     * where it comes from. */
    draw_wind_rose(canvas, 107, 23, 19, (int32_t)data->wind_dir_deg + 180);
    draw_small(canvas, 107, 57, AlignCenter, wind_dir_cardinal(data->wind_dir_deg));
}

/* How many modules of each type, with its symbol: at the right edge, in the middle of the
 * given height.  Returns where they start. */
static uint8_t draw_types(Canvas* canvas, const uint8_t* counts, uint8_t height) {
    uint8_t used = 0;
    uint8_t width = 18; /* symbol and number */
    for(uint8_t i = 0; i < NETATMO_KIND_COUNT; ++i) {
        if(counts[i]) used++;
        if(counts[i] > 9) width = 25;
    }
    const uint8_t step = 12;
    const uint8_t columns = used > 3 ? 2 : 1;
    const uint8_t rows = (used + columns - 1) / columns;
    const uint8_t left = 128 - columns * width - (columns - 1) * 5;
    const uint8_t top = (height + 3 - rows * step) / 2;
    char text[8];
    canvas_set_font(canvas, FontPrimary);
    for(uint8_t i = 0, place = 0; i < NETATMO_KIND_COUNT; ++i) {
        if(!counts[i]) continue;
        uint8_t x = left + place % columns * (width + 5);
        uint8_t y = top + place / columns * step;
        draw_kind(canvas, x, y, (NetatmoKind)i, false);
        snprintf(text, sizeof(text), "%u", counts[i]);
        canvas_draw_str(canvas, x + 12, y + 8, text);
        place++;
    }
    return left;
}

/* 9x10, for the average of the rooms */
static const uint8_t house[] = {0x10, 0x00, 0x28, 0x00, 0x44, 0x00, 0x82, 0x00, 0x01, 0x01,
                                0x82, 0x00, 0x82, 0x00, 0x82, 0x00, 0x82, 0x00, 0xfe, 0x00};

/* A heating system: the average of its rooms, and below it their demand for heat */
static void draw_heating_base(
    Canvas* canvas,
    uint8_t left,
    const Averages* values,
    const uint8_t* types,
    bool fahrenheit) {
    if(!values->demands) {
        uint8_t space = draw_types(canvas, types, 64) - 4;
        draw_temp(canvas, 0, space, &values->indoor_c, values->indoor, fahrenheit, &rooms_digits);
        return;
    }
    uint8_t space = draw_types(canvas, types, 35) - 4 - left;
    draw_temp(canvas, left, space, &values->indoor_c, values->indoor, fahrenheit, &upper_digits);
    char text[8];
    snprintf(text, sizeof(text), "%u", values->demand);
    const uint8_t width = text_width(text, &lower_digits) + 5;
    uint8_t x = (128 - 15 - width) / 2;
    const bool several = values->demands > 1;
    if(several) canvas_draw_xbm(canvas, x + 3, lower_digits.top, 5, 5, small_average);
    draw_flame(canvas, x, several ? 49 : 46);
    x = draw_number(canvas, x + 15, width, 5, text, lower_digits);
    draw_tiny(canvas, x, 49, AlignLeft, "%");
}

/* Average outdoor temperature beside the list of modules, and below them the averages of the
 * indoor ones.  False without any value. */
static bool
    draw_base_values(Canvas* canvas, uint8_t left, const App* app, const NetatmoReading* base) {
    const Averages values = averages(app, base);
    if(!values.outdoor && !values.indoor) return false;
    uint8_t types[NETATMO_KIND_COUNT];
    linked_types(app, base, types);
    if((types[NetatmoKindValve] || types[NetatmoKindThermostat]) && !types[NetatmoKindOutdoor]) {
        draw_heating_base(canvas, left, &values, types, app->fahrenheit);
        return true;
    }
    const float* outdoor = values.outdoor ? &values.outdoor_c : NULL;
    uint8_t space = draw_types(canvas, types, 35) - 4 - left;
    draw_temp(canvas, left, space, outdoor, values.outdoor, app->fahrenheit, &upper_digits);
    if(!values.indoor) return true;

    char text[12];
    space = 128;
    if(values.co2_ppm) {
        /* No more than it needs, which leaves the temperature the rest */
        snprintf(text, sizeof(text), "%s%u", values.levels > 1 ? "~" : "", values.co2_ppm);
        uint8_t co2_width = text_width(text, &small_digits) + 12;
        space -= co2_width;
        draw_small_co2(canvas, 128 - co2_width, co2_width, text, &small_digits);
        space -= 2;
    }
    format_temp(text, sizeof(text), values.indoor_c, app->fahrenheit);
    uint8_t width = MIN(text_width(text, &lower_digits) + 5, space - 11);
    uint8_t x = (space - 11 - width) / 2;
    /* At the bottom: in the middle it could be taken for a minus sign. */
    canvas_draw_xbm(canvas, x, 53, 9, 10, house);
    if(values.indoor > 1) {
        canvas_draw_xbm(canvas, x + 2, lower_digits.top + 2, 5, 5, small_average);
    }
    x = draw_number(canvas, x + 11, width, 5, text, lower_digits);
    canvas_draw_circle(canvas, x + 1, lower_digits.top + 1, 1);
    return true;
}

/* Name or ID at the top, x = its middle */
static void draw_name(Canvas* canvas, uint8_t x, const App* app, uint32_t id) {
    char text[NETATMO_NAME_SIZE];
    format_device(app, id, text, sizeof(text));
    draw_small(canvas, x, 8, AlignCenter, text);
}

/* 7x9: a base station runs on mains */
static const uint8_t plug[] = {0x22, 0x22, 0x7f, 0x7f, 0x3e, 0x1c, 0x08, 0x08, 0x08};

/* The modules, with their links and warnings */
static void draw_base_state(Canvas* canvas, const App* app, const Sensor* sensor) {
    const NetatmoReading* base = &sensor->data;
    BaseModules modules;
    canvas_draw_xbm(canvas, 121, 0, 7, 9, plug);
    draw_name(canvas, 78, app, base->id); /* between the symbols */
    draw_system(canvas, 11, 0, sensor->system, true);
    find_modules(app, base, &modules);
    draw_modules(canvas, base, &modules, true);
}

/* Battery with four bars, and the link to the base station with three.  Below them the
 * voltage, and how much module and base hear of each other. */
static void draw_module(Canvas* canvas, const App* app, const Sensor* sensor) {
    const NetatmoReading* data = &sensor->data;
    const Status status = module_status(sensor);
    const uint8_t unit_y = status_digits.top + status_digits.height;
    char volts[12];
    char text[16];
    draw_name(canvas, 64, app, data->id);

    bool percent = netatmo_kind_info(data->kind)->percent_known;
    uint8_t level = percent ? netatmo_battery_level(data) : 0;
    canvas_draw_rframe(canvas, 5, 11, 46, 21, 2);
    canvas_draw_rframe(canvas, 6, 12, 44, 19, 1);
    canvas_draw_box(canvas, 51, 17, 3, 9);
    for(uint8_t i = 0; i < level; ++i)
        canvas_draw_box(canvas, 8 + i * 10, 14, 9, 15);
    snprintf(
        volts, sizeof(volts), "%u.%02u", data->battery_mv / 1000, data->battery_mv % 1000 / 10);
    if(percent) {
        snprintf(text, sizeof(text), "%u", netatmo_battery_percent(data));
        uint8_t x = draw_number(canvas, 0, 60, 5, text, status_digits);
        draw_tiny(canvas, x, unit_y, AlignLeft, "%");
        snprintf(text, sizeof(text), "%sV", volts);
        draw_tiny(canvas, 28, 63, AlignCenter, text);
    } else {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 28, 25, AlignCenter, AlignBottom, "?");
        uint8_t x = draw_number(canvas, 0, 60, 4, volts, status_digits);
        draw_tiny(canvas, x, unit_y, AlignLeft, "V");
    }

    const uint8_t state = link_state(sensor);
    bool known = (data->fields & NetatmoFieldLink) && data->link_db > NETATMO_NO_SIGNAL;
    uint8_t link = known ? netatmo_link_level(data->link_db) : 0;
    if(state == LINK_OFF) draw_link(canvas, 87, 15, state, true);
    for(uint8_t i = 0; state != LINK_OFF && i < NETATMO_LINK_FULL; ++i) {
        uint8_t height = 7 + i * 7;
        uint8_t x = 78 + i * 14;
        if(i < link) {
            canvas_draw_box(canvas, x, 32 - height, 10, height);
        } else {
            canvas_draw_frame(canvas, x, 32 - height, 10, height);
        }
    }
    snprintf(text, sizeof(text), "--");
    if(known) snprintf(text, sizeof(text), "%d", data->link_db);
    uint8_t x = draw_number(canvas, 68, 60, 8, text, status_digits);
    draw_tiny(canvas, x, unit_y, AlignLeft, "dB");

    const uint8_t shares[] = {status.to_module, status.to_base};
    x = 70;
    for(uint8_t i = 0; i < COUNT_OF(shares); ++i, x += 32) {
        if(shares[i] == NOT_KNOWN) continue;
        snprintf(text, sizeof(text), "%u%%", shares[i]);
        draw_direction(canvas, x, 63, i == 1);
        draw_tiny(canvas, x + 7, 63, AlignLeft, text);
    }
}

/* 9x9 crosshair: the values are those of the nearest device */
static const uint8_t crosshair[] = {
    0x10,
    0x00,
    0x7c,
    0x00,
    0x92,
    0x00,
    0x82,
    0x00,
    0xd7,
    0x01,
    0x82,
    0x00,
    0x92,
    0x00,
    0x7c,
    0x00,
    0x10,
    0x00};

static void saver_draw(Canvas* canvas, void* context) {
    App* app = context;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const ListReading screen = saver_screen(app);
    /* Without a device, saver_update() is about to hide the screensaver. */
    const bool single = app->detail_shown || screen == ListReadingSignal ||
                        screen == ListReadingModule;
    const Sensor* sensor = single ? shown_sensor(app) : NULL;
    const NetatmoReading* base = sensor && sensor->data.kind == NetatmoKindBase ? &sensor->data :
                                                                                  NULL;
    const Sensor* highest = NULL;
    if(app->detail_shown && !base) {
        /* No alert of another module here */
        if(sensor && recent_co2(sensor)) highest = sensor;
    } else {
        const bool only_its_own = app->detail_shown || screen == ListReadingSignal;
        highest = highest_co2(app, only_its_own ? base : NULL);
    }
    bool high = highest && co2_is_high(app, highest);
    const uint8_t left = app->detail_shown ? 0 : 11; /* room for the crosshair */
    bool alert = high && furi_get_tick() / SAVER_ALERT_MS % 2;
    if(screen == ListReadingCo2 || alert) {
        if(highest) draw_co2(canvas, app, highest);
    } else if(screen == ListReadingValue && sensor) {
        draw_temp(canvas, 0, 128, &sensor->data.temp_c, 1, app->fahrenheit, &full_digits);
    } else if(screen == ListReadingValue) {
        const Averages values = averages(app, NULL);
        const float* temp = values.outdoor ? &values.outdoor_c :
                            values.indoor  ? &values.indoor_c :
                                             NULL;
        uint8_t count = values.outdoor ? values.outdoor : values.indoor;
        if(temp) draw_temp(canvas, 0, 128, temp, count, app->fahrenheit, &full_digits);
    } else if(!sensor) {
    } else if(screen == ListReadingModule) {
        if(base) {
            draw_base_state(canvas, app, sensor);
        } else {
            draw_module(canvas, app, sensor);
        }
    } else if(base) {
        if(!draw_base_values(canvas, left, app, base)) draw_base_state(canvas, app, sensor);
    } else if(sensor->data.kind == NetatmoKindWind) {
        draw_wind(canvas, left, &sensor->data);
    } else if(sensor->data.kind == NetatmoKindValve || sensor->data.kind == NetatmoKindThermostat) {
        draw_heating(canvas, &sensor->data, app->fahrenheit);
    } else {
        draw_climate(canvas, sensor, app->fahrenheit);
    }
    /* Not on the alert, which is white on black */
    if(sensor && !alert && !app->detail_shown) canvas_draw_xbm(canvas, 0, 0, 9, 9, crosshair);
    furi_mutex_release(app->mutex);
}

/* --- When to show it ---------------------------------------------------- */

/* Any key only ends the screensaver.  The rest of this key press comes here as well, as
 * the system sends it to where it began, so the screen below does not react. */
static void saver_input(InputEvent* event, void* context) {
    App* app = context;
    if(event->type != InputTypePress) return;
    app->last_input = furi_get_tick();
    view_dispatcher_send_custom_event(app->dispatcher, EVENT_WAKE);
}

/* Sees the keys of all screens. */
static void input_seen(const void* message, void* context) {
    UNUSED(message);
    ((App*)context)->last_input = furi_get_tick();
}

/* Called regularly: shows the screensaver when it is time, and hides it.  It only starts
 * from the list or the detail page, and only while there is something to show. */
void saver_update(App* app) {
    uint32_t last = app->last_input; /* first: it can change meanwhile */
    uint32_t idle = furi_get_tick() - last;
    uint32_t after = furi_ms_to_ticks(saver_seconds[app->saver_index] * 1000);
    bool show = (app->list_shown || app->detail_shown) && after && idle >= after;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const ListReading screen = saver_screen(app);
    if(!show) {
        app->saver_id = 0; /* the next time it starts with the nearest device */
        app->saver_usual_id = 0;
    } else if(screen == ListReadingCo2 && !app->detail_shown) {
        show = highest_co2(app, NULL) != NULL;
    } else if(screen == ListReadingValue && !app->detail_shown) {
        const Averages values = averages(app, NULL);
        show = values.outdoor || values.indoor;
    } else {
        const Sensor* sensor = shown_sensor(app);
        show = sensor != NULL;
        /* Between two devices about as near, the list helps more to locate one. */
        if(show && !app->saver_shown && app->list_shown && screen == ListReadingSignal) {
            show = nearest_is_clear(app, sensor);
        }
    }
    furi_mutex_release(app->mutex);
    if(show == app->saver_shown) return;
    app->saver_shown = show;
    view_port_enabled_set(app->saver, show);
}

/* It lies above the list, which stays as it is. */
void saver_start(App* app) {
    app->last_input = furi_get_tick();
    app->saver = view_port_alloc();
    view_port_draw_callback_set(app->saver, saver_draw, app);
    view_port_input_callback_set(app->saver, saver_input, app);
    view_port_enabled_set(app->saver, false);
    gui_add_view_port(app->gui, app->saver, GuiLayerFullscreen);
    app->input_events = furi_record_open(RECORD_INPUT_EVENTS);
    app->input_subscription = furi_pubsub_subscribe(app->input_events, input_seen, app);
}

void saver_stop(App* app) {
    furi_pubsub_unsubscribe(app->input_events, app->input_subscription);
    furi_record_close(RECORD_INPUT_EVENTS);
    gui_remove_view_port(app->gui, app->saver);
    view_port_free(app->saver);
}
