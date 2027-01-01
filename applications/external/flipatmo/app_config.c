/* Config screen */
#include "app.h"

static void config_store(App* app) {
    app->settings_tick = furi_get_tick();
    if(!config_save(app)) show_result(app, false);
}

/* An item with two values: the first one is false. */
static bool config_show_switch(VariableItem* item, bool on, const char* no, const char* yes) {
    variable_item_set_current_value_index(item, on ? 1 : 0);
    variable_item_set_current_value_text(item, on ? yes : no);
    return on;
}

/* After a change by the user; returns the new value. */
static bool config_switched(VariableItem* item, const char* no, const char* yes) {
    return config_show_switch(item, variable_item_get_current_value_index(item) == 1, no, yes);
}

static void config_temp_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->fahrenheit = config_switched(item, "C", "F");
    config_store(app);
}

static void config_show_alert(VariableItem* item, uint16_t ppm) {
    char text[8];
    snprintf(text, sizeof(text), "%u", ppm);
    variable_item_set_current_value_text(item, text);
}

static void config_alert_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->co2_alert = CO2_ALERT_MIN + variable_item_get_current_value_index(item) * CO2_ALERT_STEP;
    config_show_alert(item, app->co2_alert);
    config_store(app);
}

static void config_beep_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->co2_beep = config_switched(item, "Off", "On");
    config_store(app);
}

static void config_show_saver(VariableItem* item, uint8_t index) {
    static const char* const names[SAVER_COUNT] = {"Off", "30 s", "1 min", "2 min"};
    variable_item_set_current_value_text(item, names[index]);
}

static void config_saver_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->saver_index = variable_item_get_current_value_index(item);
    config_show_saver(item, app->saver_index);
    config_store(app);
}

static void config_bases_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->hide_bases = config_switched(item, "Off", "On");
    /* Only this thread changes the list. */
    for(uint8_t i = app->sensor_count; app->hide_bases && i > 0; --i) {
        const NetatmoReading* data = &app->sensors[i - 1]->data;
        if(data->kind == NetatmoKindBase) remove_device(app, data->id);
    }
    config_store(app);
}

/* --- Devices: all, one home or one device --- */

/* The label asks for OK while the shown value is not set yet. */
static void config_show_devices(App* app) {
    const uint32_t id = app->targets[variable_item_get_current_value_index(app->config_devices)];
    char name[NETATMO_NAME_SIZE];
    char text[8];
    if(id == netatmo_home(id)) {
        format_target(app, id, name, sizeof(name)); /* also "All" */
    } else {
        format_device_short(app, id, name, sizeof(name));
    }
    snprintf(text, sizeof(text), "%.7s", name);
    variable_item_set_item_label(
        app->config_devices, id == app->only ? "Devices" : "Set devices?");
    variable_item_set_current_value_text(app->config_devices, text);
}

static void config_devices_changed(VariableItem* item) {
    config_show_devices(variable_item_get_context(item));
}

/* Returns the index of a target, which is added if it is new. */
static uint8_t target_add(App* app, uint32_t id) {
    uint8_t i = 0;
    while(i < app->target_count && app->targets[i] != id)
        i++;
    if(i == app->target_count) app->targets[app->target_count++] = id;
    return i;
}

/* Offers all, then each home followed by its modules, as in the list. */
static void config_devices_reset(App* app) {
    app->target_count = 0;
    target_add(app, 0);
    if(app->only) {
        if(netatmo_home(app->only)) target_add(app, netatmo_home(app->only));
        target_add(app, app->only);
    }
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        const uint32_t id = app->sensors[i]->data.id;
        if(netatmo_home(id)) target_add(app, netatmo_home(id));
        target_add(app, id);
    }
    variable_item_set_values_count(app->config_devices, app->target_count);
    variable_item_set_current_value_index(app->config_devices, target_add(app, app->only));
    config_show_devices(app);
}

static void config_band_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->band = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, bands[app->band].name);
    app->retune = true;
    config_store(app);
}

static void config_show_module(App* app) {
    char text[8] = "none";
    if(app->indoor_count) {
        uint8_t index = variable_item_get_current_value_index(app->config_module);
        format_device_short(app, app->indoor_ids[index], text, sizeof(text));
    }
    variable_item_set_current_value_text(app->config_module, text);
}

static void config_report_changed(VariableItem* item) {
    App* app = variable_item_get_context(item);
    app->report_period = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, report_periods[app->report_period].name);
}

static void config_module_changed(VariableItem* item) {
    config_show_module(variable_item_get_context(item));
}

/* Offers the indoor modules in the list, starting at the selected one, and other
 * calibrated ones, so that their calibration can be deleted.  With an ID it starts at
 * that one. */
void config_modules_reset(App* app, uint32_t id) {
    uint8_t current = 0;
    app->indoor_count = 0;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    for(uint8_t i = 0; i < app->sensor_count; ++i) {
        if(app->sensors[i]->data.kind != NetatmoKindIndoor) continue;
        if(i == app->selected) current = app->indoor_count;
        app->indoor_ids[app->indoor_count++] = app->sensors[i]->data.id;
    }
    for(uint8_t i = 0; i < app->co2_cal_count; ++i) {
        if(!is_shown(app, app->co2_cal[i].id)) continue;
        uint8_t j = 0;
        while(j < app->indoor_count && app->indoor_ids[j] != app->co2_cal[i].id)
            j++;
        if(j == app->indoor_count) app->indoor_ids[app->indoor_count++] = app->co2_cal[i].id;
    }
    furi_mutex_release(app->mutex);
    for(uint8_t i = 0; i < app->indoor_count; ++i) {
        if(app->indoor_ids[i] == id) current = i;
    }
    variable_item_set_values_count(app->config_module, app->indoor_count ? app->indoor_count : 1);
    variable_item_set_current_value_index(app->config_module, current);
    config_show_module(app);
}

static void config_devices_set(App* app) {
    const uint32_t id = app->targets[variable_item_get_current_value_index(app->config_devices)];
    if(id == app->only) return;
    const bool ok = only_set(app, id);
    show_result(app, ok);
    config_show_devices(app);
    config_modules_reset(app, 0);
}

void config_open(App* app, uint32_t id) {
    config_modules_reset(app, id);
    config_devices_reset(app);
    config_show_blocked(app, true);
    config_keep_reset(app);
    view_dispatcher_switch_to_view(app->dispatcher, ViewIdConfig);
}

static void config_enter(void* context, uint32_t index) {
    App* app = context;
    if(index == ConfigItemDevices) config_devices_set(app);
    if(index == ConfigItemBlocked) config_ask_unblock(app);
    if(index == ConfigItemReport) report_open(app);
    if(index == ConfigItemKeep) config_keep_set(app);
    if(index == ConfigItemDeleteAll) config_delete_all(app);
    if(index == ConfigItemAbout) view_dispatcher_switch_to_view(app->dispatcher, ViewIdAbout);
    if(index != ConfigItemCalibrate) return;
    if(app->indoor_count) {
        calibrate_open(
            app,
            app->indoor_ids[variable_item_get_current_value_index(app->config_module)],
            false);
    } else {
        show_result(app, false);
    }
}

VariableItemList* config_list_alloc(App* app) {
    VariableItemList* list = variable_item_list_alloc();
    VariableItem* item = variable_item_list_add(list, "Temperature", 2, config_temp_changed, app);
    config_show_switch(item, app->fahrenheit, "C", "F");
    item = variable_item_list_add(list, "Frequency", BAND_COUNT, config_band_changed, app);
    variable_item_set_current_value_index(item, app->band);
    variable_item_set_current_value_text(item, bands[app->band].name);
    app->config_devices = variable_item_list_add(list, "Devices", 1, config_devices_changed, app);
    item = variable_item_list_add(list, "Hide bases", 2, config_bases_changed, app);
    config_show_switch(item, app->hide_bases, "Off", "On");
    app->config_blocked = variable_item_list_add(list, "Blocked", 1, config_blocked_changed, app);
    app->config_module = variable_item_list_add(list, "CO2 calib.", 1, config_module_changed, app);
    item = variable_item_list_add(
        list,
        "CO2 alert ppm",
        (CO2_ALERT_MAX - CO2_ALERT_MIN) / CO2_ALERT_STEP + 1,
        config_alert_changed,
        app);
    variable_item_set_current_value_index(item, (app->co2_alert - CO2_ALERT_MIN) / CO2_ALERT_STEP);
    config_show_alert(item, app->co2_alert);
    item = variable_item_list_add(list, "CO2 beep", 2, config_beep_changed, app);
    config_show_switch(item, app->co2_beep, "Off", "On");
    item = variable_item_list_add(list, "Screensaver", SAVER_COUNT, config_saver_changed, app);
    variable_item_set_current_value_index(item, app->saver_index);
    config_show_saver(item, app->saver_index);
    item = variable_item_list_add(list, "Open report", REPORT_PERIODS, config_report_changed, app);
    app->report_period = REPORT_PERIODS - 1; /* the longest */
    variable_item_set_current_value_index(item, app->report_period);
    config_report_changed(item);
    config_keep_add(app, list);
    item = variable_item_list_add(list, "Delete all data", 1, NULL, app);
    variable_item_set_current_value_text(item, "OK");
    item = variable_item_list_add(list, "About", 1, NULL, app);
    variable_item_set_current_value_text(item, FAP_VERSION);
    variable_item_list_set_enter_callback(list, config_enter, app);
    view_set_previous_callback(variable_item_list_get_view(list), back_to_main);
    return list;
}
