/* The detail page of a device. */
#include "app.h"

/* 8x8: listens to the device */
/* 5x7 */
static const uint8_t small_drop[] = {0x04, 0x04, 0x0e, 0x0a, 0x11, 0x11, 0x0e};

static void draw_raw(Canvas* canvas, const NetatmoReading* data) {
    /* 10 bytes per line, first 30 bytes: enough to compare frames by eye. */
    for(uint8_t row = 0; row < 3; ++row) {
        char line[24] = "";
        for(uint8_t col = 0; col < 10; ++col) {
            uint8_t index = row * 10 + col;
            if(index >= data->raw_size) break;
            snprintf(line + col * 2, sizeof(line) - col * 2, "%02X", data->raw[index]);
        }
        canvas_draw_str(canvas, 2, 19 + row * 10, line);
    }
}

/* The detail page has one height of text: bold for the main values, plain for all others.
 * Both return where the text ends. */
static uint8_t draw_bold(Canvas* canvas, uint8_t x, uint8_t y, const char* text) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, x, y, text);
    x += canvas_string_width(canvas, text);
    canvas_set_font(canvas, FontSecondary);
    return x;
}

static uint8_t draw_plain(Canvas* canvas, uint8_t x, uint8_t y, const char* text) {
    canvas_draw_str(canvas, x, y, text);
    return x + canvas_string_width(canvas, text);
}

/* At the right edge; returns where it starts */
static uint8_t draw_right(Canvas* canvas, uint8_t y, const char* text) {
    uint8_t x = 127 - canvas_string_width(canvas, text);
    canvas_draw_str(canvas, x, y, text);
    return x;
}

/* Lines of the detail page */
#define LINE_STATUS 20
#define LINE_VALUE  34
#define LINE_MORE   48
#define LINE_BOTTOM 62

#define TEMP_SIZE 10
static void format_with_unit(char* out, float celsius, bool fahrenheit) {
    char temp[TEMP_SIZE - 1];
    format_temp(temp, sizeof(temp), celsius, fahrenheit);
    snprintf(out, TEMP_SIZE, "%s%c", temp, fahrenheit ? 'F' : 'C');
}

/* White on black, from x to end in a line of text */
static void invert(Canvas* canvas, uint8_t x, uint8_t end, uint8_t y) {
    canvas_set_color(canvas, ColorXOR);
    canvas_draw_box(canvas, x, y - 9, end - x, 12);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_climate(Canvas* canvas, const NetatmoReading* data, bool fahrenheit) {
    char text[TEMP_SIZE] = "--";
    if(data->fields & NetatmoFieldTemp) format_with_unit(text, data->temp_c, fahrenheit);
    draw_bold(canvas, 2, LINE_VALUE, text);
    snprintf(text, sizeof(text), "--");
    if(data->fields & NetatmoFieldHumidity) snprintf(text, sizeof(text), "%u%%", data->humidity);
    canvas_draw_xbm(canvas, 48, LINE_VALUE - 7, 5, 7, small_drop);
    const uint8_t end = draw_bold(canvas, 56, LINE_VALUE, text);
    if(humidity_is_bad(data)) invert(canvas, 46, end + 2, LINE_VALUE);
}

static void draw_co2(Canvas* canvas, const Sensor* sensor, bool high) {
    char text[12];
    bool raw = !sensor->co2_ppm;
    if(raw && !(sensor->data.fields & NetatmoFieldCo2)) {
        draw_plain(canvas, 2, LINE_MORE, "CO2 --");
        return;
    }
    uint8_t x = draw_plain(canvas, 2, LINE_MORE, raw ? "CO2 raw" : "CO2") + 4;
    snprintf(
        text, sizeof(text), "%lu", (unsigned long)(raw ? sensor->data.co2_raw : sensor->co2_ppm));
    x = draw_bold(canvas, x, LINE_MORE, text);
    if(!raw) x = draw_plain(canvas, x + 3, LINE_MORE, "ppm");
    if(high) invert(canvas, 0, x + 2, LINE_MORE);
    format_age(furi_get_tick() - sensor->last_co2, text, sizeof(text));
    x = draw_right(canvas, LINE_MORE, text);
    if(!co2_is_recent(sensor)) draw_clock(canvas, x - 8, LINE_MORE - 6);
}

static void draw_wind(Canvas* canvas, const Sensor* sensor) {
    const NetatmoReading* data = &sensor->data;
    char text[24];
    if(!(data->fields & NetatmoFieldWind)) {
        draw_plain(canvas, 2, LINE_VALUE, "--");
        return;
    }
    snprintf(text, sizeof(text), "%.1f", (double)data->wind_kmh);
    draw_plain(canvas, draw_bold(canvas, 2, LINE_VALUE, text) + 3, LINE_VALUE, "km/h");
    /* The arrow points where the wind blows to, while the text says where it comes from. */
    draw_wind_rose(canvas, 78, 33, 8, (int32_t)data->wind_dir_deg + 180);
    snprintf(text, sizeof(text), "max %.1f", (double)sensor->wind_max_kmh);
    draw_plain(canvas, 2, LINE_MORE, text);
    snprintf(
        text, sizeof(text), "%s %u", wind_dir_cardinal(data->wind_dir_deg), data->wind_dir_deg);
    draw_right(canvas, LINE_MORE, text);
}

/* Room and target temperature, and below them the demand for heat.  A valve also has its own
 * temperature, and how far it is open. */
static void draw_heating(Canvas* canvas, const NetatmoReading* data, bool fahrenheit) {
    const bool is_valve = data->kind == NetatmoKindValve;
    const NetatmoValve* valve = &data->valve;
    char text[20], temp[TEMP_SIZE];
    format_with_unit(temp, data->temp_c, fahrenheit);
    uint8_t x = draw_bold(canvas, 2, LINE_VALUE, temp);
    format_with_unit(temp, valve->target * 0.1f, fahrenheit);
    snprintf(text, sizeof(text), "to %s", temp);
    draw_plain(canvas, x + 5, LINE_VALUE, text);
    x = is_valve ? 48 : 2;
    draw_system(canvas, x, LINE_MORE - 8, NetatmoSystemHeating, false);
    snprintf(text, sizeof(text), "%u%%", valve->demand);
    draw_plain(canvas, x + 10, LINE_MORE, text);
    if(!is_valve) return;
    format_with_unit(temp, valve->at_valve * 0.1f, fahrenheit);
    draw_kind(canvas, 2, LINE_MORE - 8, NetatmoKindValve, false);
    draw_plain(canvas, 14, LINE_MORE, temp);
    snprintf(text, sizeof(text), "open --");
    if(valve->open != NETATMO_OPEN_UNKNOWN) {
        snprintf(text, sizeof(text), "open %u%%", valve->open);
    }
    draw_right(canvas, LINE_MORE, text);
}

/* Base to module: how well the module hears its base */
static void draw_link_db(Canvas* canvas, uint8_t y, const Sensor* sensor) {
    const int8_t link_db = sensor->data.link_db;
    char text[12] = "none";
    if(link_db > NETATMO_NO_SIGNAL) snprintf(text, sizeof(text), "%d dB", link_db);
    draw_link(canvas, 2, y - 7, link_state(sensor), false);
    draw_plain(canvas, 16, y, text);
}

/* Like the top line of a phone: how well module and base hear each other, and the battery */
static void draw_status(Canvas* canvas, const Sensor* sensor) {
    const NetatmoReading* data = &sensor->data;
    char text[12] = "--";
    if(data->fields & NetatmoFieldLink) draw_link_db(canvas, LINE_STATUS, sensor);
    /* Module to base: the share of answers it heard */
    draw_direction(canvas, 53, LINE_STATUS, true);
    if(base_hears_known(sensor)) {
        snprintf(text, sizeof(text), "%u%%", 100 - missed_percent(sensor));
    }
    draw_plain(canvas, 61, LINE_STATUS, text);
    if(!(data->fields & NetatmoFieldBattery)) return;
    bool known = netatmo_kind_info(data->kind)->percent_known;
    if(known) {
        snprintf(text, sizeof(text), "%u%%", netatmo_battery_percent(data));
        canvas_draw_str_aligned(canvas, 111, LINE_STATUS, AlignRight, AlignBottom, text);
        draw_battery(canvas, 113, LINE_STATUS - 7, netatmo_battery_level(data));
    }
    snprintf(
        text, sizeof(text), "%u.%02uV", data->battery_mv / 1000, data->battery_mv % 1000 / 10);
    draw_right(canvas, known ? LINE_VALUE : LINE_STATUS, text);
}

/* The modules of a base station.  The caller holds the mutex. */
void find_modules(const App* app, const NetatmoReading* base, BaseModules* modules) {
    for(uint8_t link = 0; link < base->link_count; ++link) {
        const Sensor* module = linked_sensor(app, base, link);
        const bool missed = base->links[link].value == NETATMO_POLL_MISSED;
        modules->kinds[link] = module ? module->data.kind : NetatmoKindModule;
        /* Also from an old reading: it may be why the module is silent. */
        modules->low[link] = module && (module->data.fields & NetatmoFieldBattery) &&
                             netatmo_kind_info(module->data.kind)->percent_known &&
                             netatmo_battery_level(&module->data) == 0;
        if(module && is_recent(module->last_seen)) {
            modules->links[link] = link_state(module);
            modules->lossy[link] = missed_percent(module) || module_missed_polls(module);
        } else {
            /* The Flipper does not receive it: only the last poll tells something. */
            modules->links[link] = missed ? LINK_OFF : LINK_UNKNOWN;
            modules->lossy[link] = false;
        }
    }
}

/* Their types, beside them low batteries, and below them the links to the base, with an
 * exclamation mark if frames get lost.  The screensaver has more room: with up to four modules
 * they are twice as large. */
void draw_modules(
    Canvas* canvas,
    const NetatmoReading* base,
    const BaseModules* modules,
    bool saver) {
    const uint8_t count = base->link_count;
    const bool narrow = count > 10;
    const bool large = saver && count <= 4;
    const uint8_t scale = large ? 2 : 1;
    const uint8_t columns = narrow ? 10 : 5;
    const uint8_t width = narrow ? 12 : count <= 4 ? 32 : 25;
    const uint8_t left = (128 - MIN(count, columns) * width) / 2;
    const uint8_t size = 9 * scale;
    const uint8_t link_width = 11 * scale;
    const uint8_t height = large ? 34 : count <= columns ? 18 : 38;
    const uint8_t top = (saver ? 39 : 32) - height / 2;
    for(uint8_t i = 0; i < count; ++i) {
        const uint8_t x = left + i % columns * width;
        const uint8_t y = top + i / columns * 20;
        const uint8_t link_x = x + (width - link_width) / 2;
        const uint8_t link_y = y + size + 2;
        const bool low = modules->low[i];
        const bool beside = low && !narrow;
        const uint8_t type_x = x + (width - size - (beside ? 2 + 5 * scale : 0)) / 2;
        draw_kind(canvas, type_x, y, modules->kinds[i], large);
        if(beside) draw_low_battery(canvas, type_x + size + 2, y, large);
        if(low && narrow && modules->links[i] != LINK_OFF) {
            draw_low_battery(canvas, x + 3, link_y - 1, false); /* no room for both */
        } else if(modules->links[i] != LINK_UNKNOWN) {
            draw_link(canvas, link_x, link_y, modules->links[i], large);
        }
        if(!modules->lossy[i] || modules->links[i] == LINK_OFF) continue;
        /* At the right of the link, or in the narrow layout of the type */
        const uint8_t mark_x = narrow ? x + 11 : link_x + link_width + 2;
        const uint8_t mark_y = narrow ? y + 1 : link_y;
        const uint8_t mark_width = narrow ? 1 : 2;
        canvas_draw_box(canvas, mark_x, mark_y, mark_width, 4 * scale);
        canvas_draw_box(canvas, mark_x, mark_y + 5 * scale, mark_width, 2 * scale);
    }
}

/* The Flipper's signal and the number of frames; at the left the offset of a
 * clock or else the sync word, then the firmware, or the system of a base */
static void draw_bottom(Canvas* canvas, const Sensor* sensor) {
    const NetatmoReading* data = &sensor->data;
    char text[24];
    snprintf(text, sizeof(text), "#%lu", (unsigned long)sensor->frames);
    uint8_t right = draw_right(canvas, LINE_BOTTOM, text) - 15;
    draw_wireless(canvas, right, LINE_BOTTOM - 7);
    snprintf(text, sizeof(text), "%d dBm", sensor->rssi);
    right -= canvas_string_width(canvas, text) + 3;
    canvas_draw_str(canvas, right, LINE_BOTTOM, text);

    char part[12]; /* the more important one, if there is no room for both */
    if(data->clock) {
        netatmo_offset_format(sensor->clock_offset, part, sizeof(part));
        snprintf(text, sizeof(text), "offset %s", part);
    } else {
        snprintf(part, sizeof(part), "%04X", data->sync);
        snprintf(text, sizeof(text), "%s", part);
        if(data->fields & NetatmoFieldFirmware) {
            snprintf(text, sizeof(text), "%s fw%u", part, data->firmware);
        }
    }
    const uint8_t icon_width = sensor->system ? 16 : 0;
    bool fits = 2 + canvas_string_width(canvas, text) + icon_width + 3 <= right;
    uint8_t x = draw_plain(canvas, 2, LINE_BOTTOM, fits ? text : part) + 3;
    draw_system(canvas, x, LINE_BOTTOM - 8, sensor->system, false);
}

void draw_detail(Canvas* canvas, void* context) {
    App* app = app_from_model(context);
    Sensor sensor = {0};
    bool valid = false;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    if(app->sensor_count > 0 && app->selected < app->sensor_count) {
        sensor = *app->sensors[app->selected];
        valid = true;
    }
    BaseModules modules;
    if(sensor.data.kind == NetatmoKindBase) find_modules(app, &sensor.data, &modules);
    char device[NETATMO_NAME_SIZE];
    format_device(app, sensor.data.id, device, sizeof(device));
    furi_mutex_release(app->mutex);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);

    if(!valid) {
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignBottom, "No sensor selected");
        return;
    }

    const NetatmoReading* data = &sensor.data;
    char line[40];

    /* The age takes the same room up to 59 minutes, so that the kind does not move. */
    char age[8];
    format_age(sensor_age(&sensor), age, sizeof(age));
    snprintf(line, sizeof(line), "%s %3s", netatmo_kind_info(data->kind)->name, age);
    draw_bar(canvas, device, line, sensor_age(&sensor) > RECENT_MS);

    switch(data->kind) {
    case NetatmoKindIndoor:
    case NetatmoKindOutdoor:
        draw_climate(canvas, data, app->fahrenheit);
        if(data->kind == NetatmoKindIndoor) draw_co2(canvas, &sensor, co2_is_high(app, &sensor));
        break;
    case NetatmoKindWind:
        draw_wind(canvas, &sensor);
        break;
    case NetatmoKindRain:
        snprintf(line, sizeof(line), "Count %u", data->rain_count);
        draw_plain(canvas, 2, LINE_VALUE, line);
        draw_plain(canvas, 2, LINE_MORE, "Rain ? mm");
        break;
    case NetatmoKindValve:
    case NetatmoKindThermostat:
        draw_heating(canvas, data, app->fahrenheit);
        break;
    case NetatmoKindBase:
        draw_modules(canvas, data, &modules, false);
        break;
    case NetatmoKindOther:
        /* The bytes fill the lines above; equal widths make them easy to compare. */
        canvas_set_font(canvas, FontKeyboard);
        draw_raw(canvas, data);
        canvas_set_font(canvas, FontSecondary);
        if(data->fields & NetatmoFieldLink) draw_link_db(canvas, 50, &sensor);
        break;
    default:
        draw_plain(canvas, 2, LINE_VALUE, "Waiting for a full");
        draw_plain(canvas, 2, LINE_MORE, "reading (minutes)");
        break;
    }

    if(data->kind != NetatmoKindOther && data->kind != NetatmoKindBase) {
        draw_status(canvas, &sensor);
    }
    draw_bottom(canvas, &sensor);
}

bool detail_input_callback(InputEvent* event, void* context) {
    App* app = context;

    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort || event->type == InputTypeLong) {
            refresh_view(app->view_main);
            view_dispatcher_switch_to_view(app->dispatcher, ViewIdMain);
            return true;
        }
        return false;
    }

    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        switch(event->key) {
        case InputKeyUp:
            select_previous(app);
            refresh_view(app->view_detail);
            return true;
        case InputKeyDown:
            select_next(app);
            refresh_view(app->view_detail);
            return true;
        case InputKeyRight:
            if(event->type == InputTypeShort) trend_open(app);
            return true;
        case InputKeyLeft: {
            if(event->type != InputTypeShort) return true;
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            uint32_t id = 0;
            if(app->selected < app->sensor_count) {
                const NetatmoReading* data = &app->sensors[app->selected]->data;
                /* A calibrated one is indoor, even before its first full reading. */
                if(data->kind == NetatmoKindIndoor || calibration_find(app, data->id)) {
                    id = data->id;
                }
            }
            furi_mutex_release(app->mutex);
            if(id) calibrate_open(app, id, true);
            return true;
        }
        default:
            break;
        }
    } else if(event->type == InputTypeLong && event->key == InputKeyOk) {
        device_open(app);
        return true;
    }

    return false;
}
