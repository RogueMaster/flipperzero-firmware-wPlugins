#include <furi.h>
#include <furi_hal.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <stdlib.h>

#include "cities.h"
#include "config.h"
#include "sun.h"
#include "ui.h"

typedef struct {
    SolarCompassUi ui;
    ViewPort* view_port;
    FuriMessageQueue* event_queue;
    NotificationApp* notifications;
    uint8_t brightness_level;
} SolarCompassApp;

static void draw_callback(Canvas* canvas, void* context) {
    SolarCompassApp* app = context;
    solar_compass_ui_draw(canvas, &app->ui);
}

static void input_callback(InputEvent* event, void* context) {
    FuriMessageQueue* event_queue = context;
    furi_message_queue_put(event_queue, event, 0);
}

static int clamp_int(int value, int minimum, int maximum) {
    if(value < minimum) {
        return minimum;
    }
    if(value > maximum) {
        return maximum;
    }
    return value;
}

static void update_brightness(SolarCompassApp* app) {
    static const uint8_t brightness_values[] = {51, 102, 153, 204, 255};
    furi_hal_light_set(LightBacklight, brightness_values[app->brightness_level]);
}

static void calculate_compass(SolarCompassApp* app) {
    int64_t local_timestamp = (int64_t)furi_hal_rtc_get_timestamp();
    SunDateTime local_time;
    sun_datetime_from_unix(local_timestamp, &local_time);

    SunPosition sun;
    if(app->ui.config.accuracy == SolarCompassAccuracyMaximum) {
        sun = sun_calculate(
            &local_time,
            app->ui.config.utc_offset,
            app->ui.config.latitude_x10 / 10.0L,
            app->ui.config.longitude_x10 / 10.0L);
    } else if(app->ui.config.accuracy == SolarCompassAccuracyMedium) {
        const SolarCompassCity* city =
            solar_compass_city(app->ui.config.continent_index, app->ui.config.city_index);
        furi_check(city);
        sun = sun_calculate(
            &local_time, city->utc_offset, city->latitude_x10 / 10.0L, city->longitude_x10 / 10.0L);
    } else {
        sun = sun_approximate_position(
            &local_time, app->ui.config.hemisphere == SolarCompassHemisphereNorthern);
    }
    app->ui.sun_below_horizon = sun.elevation < 0.0L;
    app->ui.north_angle = sun_north_angle_on_screen(sun.azimuth, app->ui.screen_angle);
    app->ui.compass_visible = true;
}

static bool handle_menu_input(SolarCompassApp* app, const InputEvent* event) {
    switch(event->key) {
    case InputKeyUp:
        app->ui.menu_cursor = (app->ui.menu_cursor + 2) % 3;
        break;
    case InputKeyDown:
        app->ui.menu_cursor = (app->ui.menu_cursor + 1) % 3;
        break;
    case InputKeyOk:
        if(event->type != InputTypePress) {
            break;
        }
        if(app->ui.menu_cursor == 0) {
            if(app->ui.config.configured) {
                app->ui.screen = SolarCompassScreenStart;
                app->ui.screen_angle = 0;
                app->ui.compass_visible = false;
            } else {
                app->ui.screen = SolarCompassScreenSettings;
                app->ui.settings_cursor = 0;
                app->ui.return_to_start = true;
            }
        } else if(app->ui.menu_cursor == 1) {
            app->ui.screen = SolarCompassScreenSettings;
            app->ui.settings_cursor = 0;
            app->ui.return_to_start = false;
        } else {
            app->ui.screen = SolarCompassScreenInfo;
            app->ui.info_scroll = 0;
        }
        break;
    case InputKeyBack:
        if(event->type == InputTypePress) {
            return false;
        }
        break;
    default:
        break;
    }
    return true;
}

static void handle_settings_input(SolarCompassApp* app, const InputEvent* event) {
    uint8_t row_count = solar_compass_settings_row_count(app->ui.config.accuracy);
    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        if(event->key == InputKeyUp) {
            app->ui.settings_cursor = (app->ui.settings_cursor + row_count - 1) % row_count;
        } else {
            app->ui.settings_cursor = (app->ui.settings_cursor + 1) % row_count;
        }
        return;
    }

    if(event->key == InputKeyLeft || event->key == InputKeyRight) {
        int direction = event->key == InputKeyLeft ? -1 : 1;
        SolarCompassSetting setting =
            solar_compass_setting_at(app->ui.config.accuracy, app->ui.settings_cursor);

        switch(setting) {
        case SolarCompassSettingAccuracy:
            app->ui.config.accuracy = (app->ui.config.accuracy + direction + 3) % 3;
            break;
        case SolarCompassSettingLatitude: {
            int step = event->type == InputTypeRepeat ? 10 : 1;
            app->ui.config.latitude_x10 =
                clamp_int(app->ui.config.latitude_x10 + direction * step, -900, 900);
            break;
        }
        case SolarCompassSettingLongitude: {
            int step = event->type == InputTypeRepeat ? 10 : 1;
            app->ui.config.longitude_x10 =
                clamp_int(app->ui.config.longitude_x10 + direction * step, -1800, 1800);
            break;
        }
        case SolarCompassSettingUtc:
            app->ui.config.utc_offset = clamp_int(app->ui.config.utc_offset + direction, -12, 14);
            break;
        case SolarCompassSettingContinent:
            app->ui.config.continent_index =
                (app->ui.config.continent_index + direction + SOLAR_COMPASS_CONTINENT_COUNT) %
                SOLAR_COMPASS_CONTINENT_COUNT;
            app->ui.config.city_index = 0;
            break;
        case SolarCompassSettingCity: {
            uint8_t city_count = solar_compass_city_count(app->ui.config.continent_index);
            app->ui.config.city_index =
                (app->ui.config.city_index + direction + city_count) % city_count;
            break;
        }
        case SolarCompassSettingHemisphere:
            app->ui.config.hemisphere = (app->ui.config.hemisphere + direction + 2) % 2;
            break;
        case SolarCompassSettingLanguage:
            if(event->type == InputTypePress) {
                app->ui.config.language = app->ui.config.language == SolarCompassLanguageEnglish ?
                                              SolarCompassLanguageRussian :
                                              SolarCompassLanguageEnglish;
            }
            break;
        }
        return;
    }

    if(event->key == InputKeyBack && event->type == InputTypePress) {
        app->ui.config.configured = true;
        solar_compass_config_save(&app->ui.config);
        app->ui.screen = app->ui.return_to_start ? SolarCompassScreenStart :
                                                   SolarCompassScreenMenu;
        app->ui.return_to_start = false;
        app->ui.screen_angle = 0;
        app->ui.compass_visible = false;
    }
}

static void handle_info_input(SolarCompassApp* app, const InputEvent* event) {
    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        const SolarCompassStrings* strings = solar_compass_strings(app->ui.config.language);
        if(event->key == InputKeyUp && app->ui.info_scroll > 0) {
            app->ui.info_scroll--;
        } else if(
            event->key == InputKeyDown &&
            app->ui.info_scroll + SOLAR_COMPASS_INFO_VISIBLE_LINES < strings->info_line_count) {
            app->ui.info_scroll++;
        }
    } else if(event->key == InputKeyBack && event->type == InputTypePress) {
        app->ui.screen = SolarCompassScreenMenu;
    }
}

static void handle_start_input(SolarCompassApp* app, const InputEvent* event) {
    if(event->key == InputKeyBack && event->type == InputTypePress) {
        app->ui.screen = SolarCompassScreenMenu;
        app->ui.compass_visible = false;
        return;
    }

    if(event->key == InputKeyOk && event->type == InputTypePress) {
        if(app->ui.compass_visible) {
            app->ui.compass_visible = false;
        } else {
            calculate_compass(app);
        }
        return;
    }

    if(!app->ui.compass_visible && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        int step = event->type == InputTypeRepeat ? 15 : 5;
        if(event->key == InputKeyLeft) {
            app->ui.screen_angle = (app->ui.screen_angle + 360 - step) % 360;
        } else {
            app->ui.screen_angle = (app->ui.screen_angle + step) % 360;
        }
    } else if(event->key == InputKeyUp || event->key == InputKeyDown) {
        if(event->key == InputKeyUp && app->brightness_level < 4) {
            app->brightness_level++;
        } else if(event->key == InputKeyDown && app->brightness_level > 0) {
            app->brightness_level--;
        }
    }
}

static bool handle_input(SolarCompassApp* app, const InputEvent* event) {
    if(event->type != InputTypePress && event->type != InputTypeRepeat) {
        return true;
    }

    switch(app->ui.screen) {
    case SolarCompassScreenMenu:
        return handle_menu_input(app, event);
    case SolarCompassScreenStart:
        handle_start_input(app, event);
        if(app->ui.screen == SolarCompassScreenStart) {
            update_brightness(app);
        }
        break;
    case SolarCompassScreenSettings:
        handle_settings_input(app, event);
        break;
    case SolarCompassScreenInfo:
        handle_info_input(app, event);
        break;
    }
    return true;
}

int32_t solar_compass_app(void* argument) {
    UNUSED(argument);

    SolarCompassApp* app = malloc(sizeof(SolarCompassApp));
    app->ui.screen = SolarCompassScreenMenu;
    app->ui.menu_cursor = 0;
    app->ui.settings_cursor = 0;
    app->ui.info_scroll = 0;
    app->ui.screen_angle = 0;
    app->ui.return_to_start = false;
    app->ui.compass_visible = false;
    app->ui.sun_below_horizon = false;
    app->ui.north_angle = 0.0;
    app->brightness_level = 4;
    solar_compass_config_load(&app->ui.config);

    app->event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->view_port = view_port_alloc();
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app->event_queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    bool running = true;
    while(running) {
        if(furi_message_queue_get(app->event_queue, &event, FuriWaitForever) == FuriStatusOk) {
            running = handle_input(app, &event);
            view_port_update(app->view_port);
        }
    }

    gui_remove_view_port(gui, app->view_port);
    furi_record_close(RECORD_GUI);
    notification_message_block(app->notifications, &sequence_display_backlight_on);
    furi_record_close(RECORD_NOTIFICATION);
    view_port_free(app->view_port);
    furi_message_queue_free(app->event_queue);
    free(app);

    return 0;
}
