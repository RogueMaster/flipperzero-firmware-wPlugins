/* The four list screens. */
#include "app.h"

static void format_temp_hum(const NetatmoReading* data, bool fahrenheit, char* out, size_t size) {
    char temp[10] = "--.-";
    char hum[8] = "--%";
    if(data->fields & NetatmoFieldTemp) {
        format_temp(temp, sizeof(temp), data->temp_c, fahrenheit);
    }
    if(data->fields & NetatmoFieldHumidity) {
        snprintf(hum, sizeof(hum), "%u%%", data->humidity);
    }
    snprintf(out, size, "%s%c %s", temp, fahrenheit ? 'F' : 'C', hum);
}

static void
    format_list_value(const Sensor* sensor, uint8_t mode, bool fahrenheit, char* out, size_t size) {
    const NetatmoReading* data = &sensor->data;

    switch(mode) {
    case ListReadingCo2:
        if(sensor->co2_ppm) {
            snprintf(out, size, "%uppm", sensor->co2_ppm);
        } else if(data->fields & NetatmoFieldCo2) {
            snprintf(out, size, "raw %lu", (unsigned long)data->co2_raw);
        } else {
            snprintf(out, size, "--");
        }
        break;
    case ListReadingModule:
        /* Icons instead, see draw_module_state() */
        snprintf(out, size, data->fields & (NetatmoFieldBattery | NetatmoFieldLink) ? "" : "--");
        break;
    case ListReadingSignal:
        /* dBm, see draw_main() */
        snprintf(out, size, "--");
        if(in_reach(NULL, sensor)) snprintf(out, size, "%d", sensor->rssi);
        break;
    default:
        if(data->kind == NetatmoKindOutdoor || data->kind == NetatmoKindIndoor) {
            format_temp_hum(data, fahrenheit, out, size);
        } else if(data->fields & NetatmoFieldWind) {
            snprintf(
                out,
                size,
                "%.0fkm/h %s",
                (double)data->wind_kmh,
                wind_dir_cardinal(data->wind_dir_deg));
        } else if(data->kind == NetatmoKindValve || data->kind == NetatmoKindThermostat) {
            /* the target is added in draw_sensor_row() */
            char temp[10];
            format_temp(temp, sizeof(temp), data->temp_c, fahrenheit);
            snprintf(out, size, "%s%c", temp, fahrenheit ? 'F' : 'C');
        } else if(data->kind == NetatmoKindBase && sensor->system == NetatmoSystemHeating) {
            snprintf(out, size, "%u heating", data->link_count);
        } else if(data->kind == NetatmoKindBase) {
            snprintf(out, size, "%u module%s", data->link_count, data->link_count == 1 ? "" : "s");
        } else if(data->kind == NetatmoKindRain) {
            snprintf(out, size, "count %u", data->rain_count);
        } else if(data->kind == NetatmoKindOther) {
            snprintf(out, size, "%u bytes", data->raw[0]);
        } else {
            snprintf(out, size, "waiting");
        }
        break;
    }
}

/* Text in FontKeyboard on a box in the current colour, for a high CO2 level. */
static void draw_inverse(Canvas* canvas, uint8_t x, uint8_t y, const char* text, Color box) {
    canvas_set_color(canvas, box);
    canvas_draw_box(canvas, x - 1, y - 8, strlen(text) * 6 + 1, 10);
    canvas_set_color(canvas, box == ColorBlack ? ColorWhite : ColorBlack);
    canvas_draw_str(canvas, x, y, text);
    canvas_set_color(canvas, box);
}

static const uint8_t envelope[] = {0x7F, 0x63, 0x55, 0x49, 0x41, 0x7F}; /* 7x6 */
static const uint8_t heartbeat[] = {0x04, 0x04, 0x4B, 0x28, 0x10}; /* 7x5 */
static const uint8_t heartbeat_peak[] = {0x02, 0x02, 0x05}; /* 3x3 */
/* 7x7: a module and its base do not always hear each other */
static const uint8_t warning_sign[] = {0x08, 0x1c, 0x14, 0x36, 0x3e, 0x77, 0x7f};
static const uint8_t small_percent[] = {0x05, 0x04, 0x02, 0x01, 0x05}; /* 3x5 */

static void draw_module_state(Canvas* canvas, const Sensor* sensor, uint8_t text_y) {
    const NetatmoReading* data = &sensor->data;
    if((data->fields & NetatmoFieldBattery) && netatmo_kind_info(data->kind)->percent_known) {
        draw_battery(canvas, 106, text_y - 7, netatmo_battery_level(data));
    } else if(data->fields & NetatmoFieldBattery) {
        char text[8];
        snprintf(text, sizeof(text), "%.1fV", (double)(data->battery_mv * 0.001f));
        draw_tiny(canvas, 105, text_y - 1, AlignLeft, text);
    }
    /* Which direction has a problem: base to module, module to base, or both */
    bool to_module = module_missed_polls(sensor);
    bool to_base = missed_percent(sensor);
    if(to_module || to_base) {
        canvas_draw_xbm(canvas, 67, text_y - 7, 7, 7, warning_sign);
        if(to_module) draw_direction(canvas, 76, text_y, false);
        if(to_base) draw_direction(canvas, 83, text_y, true);
    }
    const uint8_t link = link_state(sensor);
    if(link != LINK_UNKNOWN) draw_link(canvas, 92, text_y - 7, link, false);
}

/* The longer, the nearer: from -100 dBm, hardly received, to -30 dBm.  Right next to a
 * device, -24 to -36 dBm were measured.  Empty for a device that is out of reach. */
static void draw_signal_bar(Canvas* canvas, uint8_t x, uint8_t text_y, const Sensor* sensor) {
    const int width = 31;
    int length = (sensor->rssi + 100) * width / 70;
    if(length < 1) length = 1;
    if(length > width) length = width;
    canvas_draw_frame(canvas, x, text_y - 7, width + 2, 7);
    if(in_reach(NULL, sensor)) canvas_draw_box(canvas, x + 1, text_y - 6, length, 5);
}

/* 7x7 crosshair for the nearest device, a small one of that on the screensavers */
static const uint8_t small_crosshair[] = {0x08, 0x1c, 0x22, 0x6b, 0x22, 0x1c, 0x08};

static void draw_sensor_row(
    Canvas* canvas,
    const Sensor* sensor,
    const char* name, /* NULL without one */
    uint8_t text_y,
    bool selected,
    uint8_t reading_mode,
    bool fahrenheit,
    bool inverse,
    bool nearest,
    bool scrollbar) {
    const uint8_t right = scrollbar ? 126 : 128; /* where the row ends */
    char value[24];
    char id[10];

    format_list_value(sensor, reading_mode, fahrenheit, value, sizeof(value));
    int pad = 11 - (int)strlen(value); /* free character cells before the value */
    if(pad < 0) pad = 0;
    snprintf(
        id,
        sizeof(id),
        "%c%08lX",
        netatmo_kind_info(sensor->data.kind)->letter,
        (unsigned long)sensor->data.id);

    if(selected) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_rbox(canvas, 0, text_y - 8, right, 9, 2);
        canvas_set_color(canvas, ColorWhite);
    }

    if(name) {
        canvas_set_font(canvas, FontSecondary); /* narrower */
        draw_fitted(canvas, 2, text_y, 53, name);
        canvas_set_font(canvas, FontKeyboard);
    } else {
        canvas_draw_str(canvas, 2, text_y, id);
    }

    bool old = sensor_age(sensor) > RECENT_MS;
    if(reading_mode == ListReadingCo2 && (sensor->data.fields & NetatmoFieldCo2)) {
        old = !co2_is_recent(sensor);
    } else if(reading_mode == ListReadingSignal) {
        old = !is_recent(sensor->last_seen);
    }

    /* The value ends at the right edge, 6 pixels per character.  A smaller
     * percent sign than the font's leaves 3 more pixels on the left. */
    uint8_t value_x = 56 + pad * 6;
    uint8_t clock_gap = old && pad ? 129 - right : 0;
    value_x -= clock_gap;
    const NetatmoKind kind = sensor->data.kind;
    if(reading_mode == ListReadingValue &&
       (kind == NetatmoKindValve || kind == NetatmoKindThermostat)) {
        /* The room in the column of the other temperatures, then the target in small digits */
        char target[12] = ">";
        format_temp(target + 1, sizeof(target) - 1, sensor->data.valve.target * 0.1f, fahrenheit);
        value_x = 101 - strlen(value) * 6 - clock_gap;
        draw_tiny(canvas, 103 - clock_gap, text_y - 1, AlignLeft, target);
        canvas_set_font(canvas, FontKeyboard);
    }
    if(reading_mode == ListReadingSignal) {
        /* Smaller, and leaves room for the bar and the crosshair */
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, scrollbar ? 118 : 119, text_y, AlignRight, AlignBottom, value);
        canvas_set_font(canvas, FontKeyboard);
        value[0] = '\0';
    }
    size_t length = strlen(value);
    bool percent = length && value[length - 1] == '%';
    if(percent) {
        value[length - 1] = '\0';
        value_x += 3;
        canvas_draw_xbm(canvas, 119 - clock_gap, text_y - 5, 3, 5, small_percent);
    }
    /* If the symbols below still need room, move the first part of the value
     * into the space before the second one. */
    char* space = (pad == 0 || (pad == 1 && !percent)) ? strrchr(value, ' ') : NULL;
    if(space) {
        canvas_draw_str(canvas, value_x + (space + 1 - value) * 6, text_y, space + 1);
        *space = '\0';
        value_x += pad ? 2 : (percent ? 5 : 4);
    }
    if(inverse && reading_mode == ListReadingValue) {
        /* Only the humidity, at the end */
        const uint8_t end = 123 - clock_gap;
        const uint8_t width = sensor->data.humidity < 10  ? 11 :
                              sensor->data.humidity < 100 ? 17 :
                                                            23;
        canvas_draw_str(canvas, value_x, text_y, value);
        canvas_set_color(canvas, ColorXOR);
        canvas_draw_box(canvas, end - width, text_y - 8, width, 9);
        canvas_set_color(canvas, selected ? ColorWhite : ColorBlack);
    } else if(inverse) {
        draw_inverse(canvas, value_x, text_y, value, selected ? ColorWhite : ColorBlack);
    } else {
        canvas_draw_str(canvas, value_x, text_y, value);
    }
    if(reading_mode == ListReadingModule) draw_module_state(canvas, sensor, text_y);

    /* Just received: an envelope after a long frame, a heartbeat after any
     * other, right after the ID and centred on the text height.  Next to a wind
     * value of 11 characters, such as "100km/h NNE", only a peak fits. */
    uint32_t now = furi_get_tick();
    bool heard_long = sensor->last_reading && now - sensor->last_reading < HEARD_LONG_MS;
    bool room = pad || percent;
    if(heard_long && room) {
        canvas_draw_xbm(canvas, 56, text_y - 7, 7, 6, envelope);
    } else if(heard_long || now - sensor->last_seen < HEARD_MS) {
        if(room) {
            canvas_draw_xbm(canvas, 56, text_y - 6, 7, 5, heartbeat);
        } else {
            canvas_draw_xbm(canvas, 56, text_y - 5, 3, 3, heartbeat_peak);
        }
    }

    if(reading_mode == ListReadingSignal && !old) {
        draw_signal_bar(canvas, 64, text_y, sensor);
    }
    if(old) {
        draw_clock(canvas, right - 6, text_y - 6);
    } else if(nearest) {
        canvas_draw_xbm(canvas, right - 7, text_y - 7, 7, 7, small_crosshair);
    }

    if(selected) {
        canvas_set_color(canvas, ColorBlack);
    }
}

#define LIST_ROWS     5
#define LIST_ROW_STEP 9

/* One pixel wide at the right edge, while the list is scrolled down */
static void draw_scrollbar(Canvas* canvas, uint8_t first, uint8_t count) {
    const uint8_t top = 11;
    const uint8_t height = LIST_ROWS * LIST_ROW_STEP;
    const uint8_t length = height * LIST_ROWS / count;
    const uint8_t y = top + (height - length) * first / (count - LIST_ROWS);
    for(uint8_t i = 0; i < height; i += 3)
        canvas_draw_dot(canvas, 127, top + i);
    canvas_draw_line(canvas, 127, y, 127, y + length - 1);
}

/* 999, 1.2k, 12k */
static void format_count(uint32_t count, char* out, size_t size) {
    const unsigned long tenths = count / 100;
    if(count < 1000) {
        snprintf(out, size, "%lu", (unsigned long)count);
    } else if(count < 10000) {
        snprintf(out, size, "%lu.%luk", tenths / 10, tenths % 10);
    } else {
        snprintf(out, size, "%luk", tenths / 10);
    }
}

/* The bottom of all list screens: frequency, frames received by the radio, rows saved in the
 * CSV file, and after a plus those still to be saved if that takes long.  The caller holds
 * the mutex. */
static void draw_status_bar(Canvas* canvas, const App* app, bool more) {
    static const uint8_t waves[] = {0x3e, 0x41, 0x1c, 0x00, 0x08}; /* 7x5 */
    char text[32];
    canvas_draw_line(canvas, 0, 57, 127, 57);
    draw_tiny(canvas, 2, 64, AlignLeft, bands[app->channel].name);
    canvas_draw_xbm(canvas, 38, 59, 7, 5, waves);
    char count[12];
    format_count(app->frames_total, count, sizeof(count));
    draw_tiny(canvas, 47, 64, AlignLeft, count);
    format_count(app->csv_rows, count, sizeof(count));
    snprintf(text, sizeof(text), "CSV %s", count);
    if(app->csv_waiting_count && furi_get_tick() - app->csv_waiting[0].tick > CSV_LATE_MS) {
        const size_t length = strlen(text);
        snprintf(text + length, sizeof(text) - length, "+%u", (unsigned)app->csv_waiting_count);
    }
    draw_tiny(canvas, 77, 64, AlignLeft, text);
    /* There are more rows below. */
    for(uint8_t i = 0; more && i < 3; ++i)
        canvas_draw_line(canvas, 118 - i, 62 - i, 118 + i, 62 - i);
    if(app->blink_on) canvas_draw_disc(canvas, 125, 61, 2);
}

void draw_main(Canvas* canvas, void* context) {
    App* app = app_from_model(context);
    uint8_t count;
    uint8_t selected;
    uint8_t list_reading;
    bool radio_ok;

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    count = app->sensor_count;
    selected = app->selected;
    list_reading = app->list_reading;
    radio_ok = app->radio_ok;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    const char* title = "Flipatmo";
    char only[NETATMO_NAME_SIZE];
    if(app->only) {
        format_target(app, app->only, only, sizeof(only));
        title = only;
    }
    char status[24];
    if(!radio_ok) {
        snprintf(status, sizeof(status), "radio error");
    } else {
        /* The base station is not a module.  It sends every 6.4 s, so it is
         * only named while its signal is really there. */
        uint8_t modules = 0;
        uint8_t bases = 0;
        for(uint8_t i = 0; i < count; ++i) {
            const Sensor* sensor = app->sensors[i];
            if(sensor->data.kind != NetatmoKindBase) {
                modules++;
            } else if(furi_get_tick() - sensor->last_seen < BASE_LOST_MS) {
                bases++;
            }
        }
        if(bases > 1) {
            snprintf(status, sizeof(status), "%u bases + %u", bases, modules);
        } else if(bases == 1) {
            snprintf(status, sizeof(status), "base + %u", modules);
        } else {
            snprintf(status, sizeof(status), "%u module%s", modules, modules == 1 ? "" : "s");
        }
    }
    if(radio_ok && count && list_reading == ListReadingCo2) title = "CO2 overview";
    if(radio_ok && count && list_reading == ListReadingModule) title = "Module status";
    bool finding = radio_ok && count && list_reading == ListReadingSignal;
    if(finding) {
        title = "Locate module";
        snprintf(status, sizeof(status), "dBm");
    }
    draw_bar(canvas, title, status, false);
    if(finding) draw_wireless(canvas, 101, 0);

    uint8_t first = 0; /* row */
    if(count == 0) {
        canvas_set_font(canvas, FontPrimary);
        if(radio_ok) {
            canvas_draw_str_aligned(canvas, 64, 24, AlignCenter, AlignBottom, "Listening...");
            canvas_set_font(canvas, FontSecondary);
            char rssi_line[16];
            snprintf(rssi_line, sizeof(rssi_line), "%ld dBm", (long)app->last_rssi_dbm);
            canvas_draw_str_aligned(canvas, 71, 35, AlignCenter, AlignBottom, rssi_line);
            draw_wireless(canvas, 57 - canvas_string_width(canvas, rssi_line) / 2, 28);
            canvas_draw_str_aligned(
                canvas,
                64,
                46,
                AlignCenter,
                AlignBottom,
                app->only             ? "Other devices are hidden" :
                bands[app->band].hint ? bands[app->band].hint :
                                        "Weather and heating");
        } else {
            canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignBottom, "Radio init failed");
        }
    } else {
        if(selected >= LIST_ROWS) first = selected - LIST_ROWS + 1;
        const Sensor* nearest = finding ? nearest_sensor(app, in_reach, 0) : NULL;
        for(uint8_t row = 0; row < LIST_ROWS; ++row) {
            uint8_t index = first + row;
            if(index >= count) break;
            const Sensor* sensor = app->sensors[index];
            canvas_set_font(canvas, FontKeyboard);
            draw_sensor_row(
                canvas,
                sensor,
                device_name(app, sensor->data.id),
                19 + row * LIST_ROW_STEP,
                index == selected,
                list_reading,
                app->fahrenheit,
                (list_reading == ListReadingCo2 && co2_is_high(app, sensor)) ||
                    (list_reading == ListReadingValue && humidity_is_bad(&sensor->data)),
                sensor == nearest,
                first > 0);
        }
        if(first > 0) draw_scrollbar(canvas, first, count);
    }

    canvas_set_color(canvas, ColorBlack);
    draw_status_bar(canvas, app, first == 0 && count > LIST_ROWS);

    furi_mutex_release(app->mutex);
}

bool main_input_callback(InputEvent* event, void* context) {
    App* app = context;

    if(event->key == InputKeyBack) {
        if(event->type == InputTypeShort || event->type == InputTypeLong) {
            /* Not at once: that ends the recording. */
            ask_open(app, AskQuit);
            return true;
        }
        return false;
    }

    if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
        switch(event->key) {
        case InputKeyUp:
            select_previous(app);
            refresh_view(app->view_main);
            return true;
        case InputKeyDown:
            select_next(app);
            refresh_view(app->view_main);
            return true;
        case InputKeyLeft:
            if(previous_list_reading(app)) {
                refresh_view(app->view_main);
            } else if(event->type == InputTypeShort) {
                /* Only a new press: the same key also changes values in there. */
                config_open(app, 0);
            }
            return true;
        case InputKeyRight:
            cycle_list_reading(app);
            refresh_view(app->view_main);
            return true;
        case InputKeyOk: {
            /* Still held after clearing the list: do not open a new sensor. */
            if(event->type != InputTypeShort) return true;
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            bool has_sensors = app->sensor_count > 0;
            furi_mutex_release(app->mutex);
            if(has_sensors) {
                refresh_view(app->view_detail);
                view_dispatcher_switch_to_view(app->dispatcher, ViewIdDetail);
            }
            return true;
        }
        default:
            break;
        }
    } else if(event->type == InputTypeLong && event->key == InputKeyOk) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        bool has_sensors = app->sensor_count > 0;
        furi_mutex_release(app->mutex);
        if(has_sensors) ask_open(app, AskClearList);
        return true;
    }

    return false;
}
