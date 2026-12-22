#include "ui.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "cities.h"
#include "cyrillic_font.h"

#define UI_PI 3.14159265358979323846L

static void set_font(Canvas* canvas, const SolarCompassUi* ui, Font font) {
    if(ui->config.language == SolarCompassLanguageRussian) {
        canvas_set_custom_u8g2_font(canvas, solar_compass_cyrillic_font);
    } else {
        canvas_set_font(canvas, font);
    }
}

static void draw_menu(Canvas* canvas, const SolarCompassUi* ui) {
    const SolarCompassStrings* strings = solar_compass_strings(ui->config.language);
    const char* items[] = {strings->start, strings->settings, strings->info};

    set_font(canvas, ui, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 1, AlignCenter, AlignTop, "SOLAR COMPASS");

    set_font(canvas, ui, FontSecondary);
    for(uint8_t i = 0; i < 3; i++) {
        uint8_t y = 15 + i * 13;
        if(ui->menu_cursor == i) {
            canvas_draw_box(canvas, 20, y - 2, 88, 11);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str_aligned(canvas, 64, y, AlignCenter, AlignTop, items[i]);
        canvas_set_color(canvas, ColorBlack);
    }

    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, strings->ok_select);
}

static void format_coordinate(char* buffer, size_t size, int value) {
    int magnitude = abs(value);
    snprintf(buffer, size, "%s%d.%d", value < 0 ? "-" : "", magnitude / 10, magnitude % 10);
}

static void draw_setting_row(
    Canvas* canvas,
    const SolarCompassUi* ui,
    uint8_t row,
    uint8_t y,
    const char* label,
    const char* value) {
    if(ui->settings_cursor == row) {
        canvas_draw_box(canvas, 0, y - 1, 128, 9);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str_aligned(canvas, 4, y, AlignLeft, AlignTop, label);
    canvas_draw_str_aligned(canvas, 124, y, AlignRight, AlignTop, value);
    canvas_set_color(canvas, ColorBlack);
}

uint8_t solar_compass_settings_row_count(SolarCompassAccuracy accuracy) {
    if(accuracy == SolarCompassAccuracyMaximum) {
        return 5;
    }
    return accuracy == SolarCompassAccuracyMedium ? 4 : 3;
}

SolarCompassSetting solar_compass_setting_at(SolarCompassAccuracy accuracy, uint8_t row) {
    static const SolarCompassSetting maximum_settings[] = {
        SolarCompassSettingAccuracy,
        SolarCompassSettingLatitude,
        SolarCompassSettingLongitude,
        SolarCompassSettingUtc,
        SolarCompassSettingLanguage,
    };
    static const SolarCompassSetting medium_settings[] = {
        SolarCompassSettingAccuracy,
        SolarCompassSettingContinent,
        SolarCompassSettingCity,
        SolarCompassSettingLanguage,
    };
    static const SolarCompassSetting low_settings[] = {
        SolarCompassSettingAccuracy,
        SolarCompassSettingHemisphere,
        SolarCompassSettingLanguage,
    };

    if(accuracy == SolarCompassAccuracyMaximum && row < 5) {
        return maximum_settings[row];
    }
    if(accuracy == SolarCompassAccuracyMedium && row < 4) {
        return medium_settings[row];
    }
    if(accuracy == SolarCompassAccuracyLow && row < 3) {
        return low_settings[row];
    }
    return SolarCompassSettingAccuracy;
}

static void draw_globe(Canvas* canvas, const SolarCompassUi* ui, int center_x, int center_y) {
    const int radius = 9;
    canvas_draw_circle(canvas, center_x, center_y, radius);
    canvas_draw_line(
        canvas, center_x, center_y - radius, center_x, center_y + radius);
    canvas_draw_line(
        canvas, center_x - radius, center_y, center_x + radius, center_y);

    int previous_x = center_x;
    int previous_y = center_y - radius;
    for(uint8_t i = 1; i <= 12; i++) {
        double angle = i * UI_PI / 12.0L;
        int x = center_x + (int)lround(sin(angle) * 3.0L);
        int y = center_y - (int)lround(cos(angle) * radius);
        canvas_draw_line(canvas, previous_x, previous_y, x, y);
        previous_x = x;
        previous_y = y;
    }

    int offset = ui->config.hemisphere == SolarCompassHemisphereNorthern ? -3 : 3;
    canvas_draw_line(
        canvas, center_x - 6, center_y + offset, center_x + 6, center_y + offset);
    canvas_draw_line(
        canvas, center_x - 6, center_y + offset + 1, center_x + 6, center_y + offset + 1);
}

static void draw_settings(Canvas* canvas, const SolarCompassUi* ui) {
    const SolarCompassStrings* strings = solar_compass_strings(ui->config.language);
    char coordinate[16];
    char utc_offset[8];

    set_font(canvas, ui, FontPrimary);
    canvas_draw_str_aligned(
        canvas,
        64,
        0,
        AlignCenter,
        AlignTop,
        ui->return_to_start && ui->config.accuracy == SolarCompassAccuracyMaximum ?
            strings->setup_required :
            strings->settings);
    set_font(canvas, ui, FontSecondary);

    uint8_t row_count = solar_compass_settings_row_count(ui->config.accuracy);
    for(uint8_t row = 0; row < row_count; row++) {
        SolarCompassSetting setting = solar_compass_setting_at(ui->config.accuracy, row);
        const char* label = "";
        const char* value = "";

        switch(setting) {
        case SolarCompassSettingAccuracy:
            label = strings->accuracy;
            value = strings->accuracy_names[ui->config.accuracy];
            break;
        case SolarCompassSettingLatitude:
            label = strings->latitude;
            format_coordinate(coordinate, sizeof(coordinate), ui->config.latitude_x10);
            value = coordinate;
            break;
        case SolarCompassSettingLongitude:
            label = strings->longitude;
            format_coordinate(coordinate, sizeof(coordinate), ui->config.longitude_x10);
            value = coordinate;
            break;
        case SolarCompassSettingUtc:
            label = "UTC";
            snprintf(utc_offset, sizeof(utc_offset), "%+d", ui->config.utc_offset);
            value = utc_offset;
            break;
        case SolarCompassSettingContinent:
            label = strings->continent;
            value = strings->continent_names[ui->config.continent_index];
            break;
        case SolarCompassSettingCity: {
            const SolarCompassCity* city =
                solar_compass_city(ui->config.continent_index, ui->config.city_index);
            label = strings->city;
            value = city ? city->name : "-";
            break;
        }
        case SolarCompassSettingHemisphere:
            label = strings->hemisphere;
            value = strings->hemisphere_names[ui->config.hemisphere];
            break;
        case SolarCompassSettingLanguage:
            label = strings->language;
            value = strings->language_name;
            break;
        }

        uint8_t y = ui->config.accuracy == SolarCompassAccuracyLow && row == 2 ?
                        45 :
                        9 + row * 9;
        draw_setting_row(canvas, ui, row, y, label, value);
    }

    if(ui->config.accuracy == SolarCompassAccuracyLow) {
        draw_globe(canvas, ui, 101, 34);
    }
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, strings->settings_hint);
}

static void draw_info(Canvas* canvas, const SolarCompassUi* ui) {
    const SolarCompassStrings* strings = solar_compass_strings(ui->config.language);

    set_font(canvas, ui, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 1, AlignCenter, AlignTop, strings->info);
    set_font(canvas, ui, FontSecondary);

    for(uint8_t i = 0; i < SOLAR_COMPASS_INFO_VISIBLE_LINES; i++) {
        uint8_t line_index = ui->info_scroll + i;
        if(line_index >= strings->info_line_count) {
            break;
        }
        canvas_draw_str_aligned(
            canvas, 64, 11 + i * 9, AlignCenter, AlignTop, strings->info_lines[line_index]);
    }

    if(ui->info_scroll > 0) {
        canvas_draw_line(canvas, 121, 4, 124, 1);
        canvas_draw_line(canvas, 124, 1, 127, 4);
    }
    if(ui->info_scroll + SOLAR_COMPASS_INFO_VISIBLE_LINES < strings->info_line_count) {
        canvas_draw_line(canvas, 121, 60, 124, 63);
        canvas_draw_line(canvas, 124, 63, 127, 60);
    }
}

static int polar_x(int center_x, double angle, double radius) {
    return center_x + (int)lround(sin(angle * UI_PI / 180.0L) * radius);
}

static int polar_y(int center_y, double angle, double radius) {
    return center_y - (int)lround(cos(angle * UI_PI / 180.0L) * radius);
}

static void draw_scale(Canvas* canvas, int center_x, int center_y, int radius) {
    canvas_draw_circle(canvas, center_x, center_y, radius);
    for(uint16_t angle = 0; angle < 360; angle += 30) {
        canvas_draw_line(
            canvas,
            polar_x(center_x, angle, radius - 3),
            polar_y(center_y, angle, radius - 3),
            polar_x(center_x, angle, radius),
            polar_y(center_y, angle, radius));
    }
}

static void draw_back_ok_hints(Canvas* canvas, const SolarCompassUi* ui) {
    const SolarCompassStrings* strings = solar_compass_strings(ui->config.language);
    canvas_draw_str_aligned(canvas, 2, 63, AlignLeft, AlignBottom, strings->back);
    canvas_draw_str_aligned(canvas, 115, 63, AlignRight, AlignBottom, "OK:");

    int back_width = (int)canvas_string_width(canvas, strings->back);
    int arrow_x = 2 + back_width + 3;
    canvas_draw_line(canvas, arrow_x + 6, 57, arrow_x + 6, 60);
    canvas_draw_line(canvas, arrow_x + 6, 60, arrow_x, 60);
    canvas_draw_line(canvas, arrow_x, 60, arrow_x + 3, 57);
    canvas_draw_line(canvas, arrow_x, 60, arrow_x + 3, 63);

    canvas_draw_circle(canvas, 122, 60, 3);
    canvas_draw_disc(canvas, 122, 60, 1);
}

static void draw_aiming(Canvas* canvas, const SolarCompassUi* ui) {
    const SolarCompassStrings* strings = solar_compass_strings(ui->config.language);
    char angle_text[16];
    snprintf(angle_text, sizeof(angle_text), "%u", ui->screen_angle);

    set_font(canvas, ui, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 0, AlignCenter, AlignTop, strings->point_at_sun);
    set_font(canvas, ui, FontSecondary);
    draw_scale(canvas, 64, 30, 15);

    int sun_x = polar_x(64, ui->screen_angle, 11);
    int sun_y = polar_y(30, ui->screen_angle, 11);
    canvas_draw_line(canvas, 64, 30, sun_x, sun_y);
    canvas_draw_circle(canvas, sun_x, sun_y, 3);
    canvas_draw_disc(canvas, sun_x, sun_y, 1);

    canvas_draw_str_aligned(
        canvas, 2, 54, AlignLeft, AlignBottom, strings->aiming_rotate);
    canvas_draw_str_aligned(
        canvas, 126, 54, AlignRight, AlignBottom, strings->aiming_brightness);
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, angle_text);
    draw_back_ok_hints(canvas, ui);
}

static void draw_brightness_hint(Canvas* canvas) {
    canvas_draw_circle(canvas, 121, 4, 2);
    canvas_draw_line(canvas, 121, 0, 121, 1);
    canvas_draw_line(canvas, 121, 7, 121, 8);
    canvas_draw_line(canvas, 116, 4, 117, 4);
    canvas_draw_line(canvas, 125, 4, 126, 4);
    canvas_draw_line(canvas, 117, 0, 118, 1);
    canvas_draw_line(canvas, 125, 0, 124, 1);
    canvas_draw_line(canvas, 117, 8, 118, 7);
    canvas_draw_line(canvas, 125, 8, 124, 7);

    canvas_draw_line(canvas, 117, 14, 121, 10);
    canvas_draw_line(canvas, 121, 10, 125, 14);
    canvas_draw_line(canvas, 117, 17, 121, 21);
    canvas_draw_line(canvas, 121, 21, 125, 17);
}

static void draw_rose(Canvas* canvas, const SolarCompassUi* ui) {
    static const char* cardinal_names[] = {"N", "E", "S", "W"};
    const SolarCompassStrings* strings = solar_compass_strings(ui->config.language);
    char heading_text[16];
    snprintf(
        heading_text,
        sizeof(heading_text),
        "H: %03u",
        (unsigned)lround(360.0L - ui->north_angle) % 360);

    set_font(canvas, ui, FontPrimary);
    if(ui->config.accuracy == SolarCompassAccuracyLow) {
        canvas_draw_str_aligned(
            canvas, 64, 0, AlignCenter, AlignTop, strings->approximate);
    } else {
        canvas_draw_str_aligned(canvas, 2, 0, AlignLeft, AlignTop, heading_text);
    }
    set_font(canvas, ui, FontSecondary);

    int star_x[8];
    int star_y[8];
    for(uint8_t i = 0; i < 8; i++) {
        double angle = ui->north_angle + i * 45.0L;
        double radius = i % 2 == 0 ? 18.0L : 5.0L;
        star_x[i] = polar_x(64, angle, radius);
        star_y[i] = polar_y(33, angle, radius);
    }
    for(uint8_t i = 0; i < 8; i++) {
        uint8_t next = (i + 1) % 8;
        canvas_draw_line(canvas, star_x[i], star_y[i], star_x[next], star_y[next]);
    }

    for(uint8_t i = 0; i < 4; i++) {
        double angle = ui->north_angle + i * 90.0L;
        canvas_draw_str_aligned(
            canvas,
            polar_x(64, angle, 22),
            polar_y(33, angle, 22),
            AlignCenter,
            AlignCenter,
            cardinal_names[i]);
    }

    canvas_draw_line(
        canvas,
        64,
        33,
        polar_x(64, ui->north_angle, 18),
        polar_y(33, ui->north_angle, 18));
    canvas_draw_disc(canvas, 64, 33, 1);

    draw_brightness_hint(canvas);
    draw_back_ok_hints(canvas, ui);
}

static void draw_compass(Canvas* canvas, const SolarCompassUi* ui) {
    const SolarCompassStrings* strings = solar_compass_strings(ui->config.language);
    if(!ui->sun_below_horizon) {
        draw_rose(canvas, ui);
        return;
    }

    set_font(canvas, ui, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 4, AlignCenter, AlignTop, strings->compass);
    set_font(canvas, ui, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignTop, strings->sun_below_horizon);
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, strings->ok_adjust);
}

void solar_compass_ui_draw(Canvas* canvas, const SolarCompassUi* ui) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    switch(ui->screen) {
    case SolarCompassScreenMenu:
        draw_menu(canvas, ui);
        break;
    case SolarCompassScreenStart:
        if(ui->compass_visible) {
            draw_compass(canvas, ui);
        } else {
            draw_aiming(canvas, ui);
        }
        break;
    case SolarCompassScreenSettings:
        draw_settings(canvas, ui);
        break;
    case SolarCompassScreenInfo:
        draw_info(canvas, ui);
        break;
    }
}
