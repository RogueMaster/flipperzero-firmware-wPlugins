/* Settings view. Frequency is implied by mode: T1/C1/CT use 868.95 MHz,
 * S1 uses 868.30 MHz — there is no separate frequency picker. */

#include "../app/history_log.h"
#include "../app/logger.h"
#include "../app/wmbus_app_i.h"
#include <stdio.h>
#include <string.h>

static const char* k_mode_names[] = {"T1", "C1", "T+C", "S1"};
static const char* k_filter_names[] = {"All", "Top 10", "Top 5", "Top 3", "Mine"};
static const char* k_type_names[] = {"All", "Water", "Heat", "HCA", "Electric", "Gas", "Other"};
static const char* k_sort_names[] = {"Signal", "Recent", "ID", "Packets"};
static const char* k_module_names[] = {"Auto", "Internal", "External"};

/* "Reset to default" is an action, not a value: it follows the settings
 * rows and reacts to OK. */
#define SETTINGS_RESET_INDEX 10
#define SETTINGS_EVENT_RESET 1

/* What the list takes: its rows and two strings for each. Measured: 1040
 * bytes the first time, the rest comes out of the margin of wmbus_heap_has. */
#define SETTINGS_HEAP 1024

/* Settings as they were on entry: saved to SD on exit only if changed. */
static WmbusSettings s_on_enter;

static void on_mode_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    if(i >= WmbusMode_Count) i = 0;
    app->settings.mode = (WmbusMode)i;
    app->settings.freq_hz = wmbus_settings_freq_for_mode((WmbusMode)i);
    variable_item_set_current_value_text(it, k_mode_names[i]);
}

static void on_filter_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    if(i >= WmbusFilter_Count) i = 0;
    app->settings.filter = (WmbusFilter)i;
    variable_item_set_current_value_text(it, k_filter_names[i]);
}

static void on_type_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    if(i >= WmbusType_Count) i = 0;
    app->settings.type = (WmbusTypeFilter)i;
    variable_item_set_current_value_text(it, k_type_names[i]);
}

static void on_sort_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    if(i >= WmbusSort_Count) i = 0;
    app->settings.sort = (WmbusSort)i;
    variable_item_set_current_value_text(it, k_sort_names[i]);
}

/* While the log is on, why it is not written takes the place of "On". */
static const char* log_text(WmbusApp* app) {
    app->shown_log_problem = wmbus_log_problem();
    if(!app->settings.logging) return "Off";
    return app->shown_log_problem ? app->shown_log_problem : "On";
}

static void on_log_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    app->settings.logging = variable_item_get_current_value_index(it) ? true : false;
    wmbus_log_set(app->storage, app->settings.logging);
    variable_item_set_current_value_text(it, log_text(app));
}

static void on_module_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    uint8_t i = variable_item_get_current_value_index(it);
    if(i >= WmbusModule_Count) i = 0;
    app->settings.module = (WmbusModuleSetting)i;
    variable_item_set_current_value_text(it, k_module_names[i]);
}

static void on_sound_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    app->settings.sound = variable_item_get_current_value_index(it) != 0;
    variable_item_set_current_value_text(it, app->settings.sound ? "On" : "Off");
}

static void on_vibration_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    app->settings.vibration = variable_item_get_current_value_index(it) != 0;
    variable_item_set_current_value_text(it, app->settings.vibration ? "On" : "Off");
}

static void on_led_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    app->settings.scan_led = variable_item_get_current_value_index(it) != 0;
    variable_item_set_current_value_text(it, app->settings.scan_led ? "On" : "Off");
}

static void on_history_change(VariableItem* it) {
    WmbusApp* app = variable_item_get_context(it);
    app->settings.history = variable_item_get_current_value_index(it) != 0;
    history_log_reset(app);
    variable_item_set_current_value_text(it, app->settings.history ? "On" : "Off");
}

/* The list calls this from inside its own input handler, so leaving the
 * scene, which empties the list, is left to the scene event. */
static void on_enter_press(void* ctx, uint32_t index) {
    WmbusApp* app = ctx;
    if(index == SETTINGS_RESET_INDEX)
        view_dispatcher_send_custom_event(app->view_dispatcher, SETTINGS_EVENT_RESET);
}

/* Add a row that shows value `index`. Its text is set under the list's lock,
 * as the list may be on the screen (wmbus_view_settings_log_changed). */
static void row_add(
    WmbusApp* app,
    const char* label,
    uint8_t count,
    VariableItemChangeCallback on_change,
    uint8_t index,
    const char* text) {
    VariableItem* it = variable_item_list_add(app->var_list, label, count, on_change, app);
    View* view = variable_item_list_get_view(app->var_list);
    view_get_model(view);
    variable_item_set_current_value_index(it, index);
    variable_item_set_current_value_text(it, text);
    view_commit_model(view, true);
}

static const char* on_off(bool on) {
    return on ? "On" : "Off";
}

/* Fill the list from app->settings. */
static void settings_build(WmbusApp* app) {
    const WmbusSettings* s = &app->settings;
    variable_item_list_reset(app->var_list);

    row_add(app, "Mode", WmbusMode_Count, on_mode_change, s->mode, k_mode_names[s->mode]);
    /* Top-N filters are useful when 100+ neighbour meters dominate;
     * Mine shows only the meters pinned on the detail Info page. */
    row_add(
        app, "Filter", WmbusFilter_Count, on_filter_change, s->filter, k_filter_names[s->filter]);
    row_add(app, "Type", WmbusType_Count, on_type_change, s->type, k_type_names[s->type]);
    row_add(app, "Sort by", WmbusSort_Count, on_sort_change, s->sort, k_sort_names[s->sort]);
    /* Off by default: which water is used when is about the people there. */
    row_add(app, "History", 2, on_history_change, s->history, on_off(s->history));
    row_add(app, "Log to SD", 2, on_log_change, s->logging, log_text(app));
    row_add(
        app, "Module", WmbusModule_Count, on_module_change, s->module, k_module_names[s->module]);
    /* No effect while this screen is open: the radio is stopped, and Scan
     * applies them when it starts again. */
    row_add(app, "Sound", 2, on_sound_change, s->sound, on_off(s->sound));
    row_add(app, "Vibration", 2, on_vibration_change, s->vibration, on_off(s->vibration));
    row_add(app, "Scan LED", 2, on_led_change, s->scan_led, on_off(s->scan_led));

    variable_item_list_add(app->var_list, "Reset to default", 1, NULL, NULL);
    variable_item_list_set_enter_callback(app->var_list, on_enter_press, app);
}

/* The SDK gives no access to a row once the next one is added, so the list is
 * filled again. Not under one lock: adding a row asks for a redraw, which the
 * firmware forbids while the lock that drawing takes is held. */
void wmbus_view_settings_log_changed(WmbusApp* app) {
    uint8_t row = variable_item_list_get_selected_item_index(app->var_list);
    settings_build(app);
    variable_item_list_set_selected_item(app->var_list, row);
}

void wmbus_view_settings_enter(void* ctx) {
    WmbusApp* app = ctx;
    /* Stop the radio so mode changes apply on next start. */
    wmbus_scanning_stop(app);
    s_on_enter = app->settings;
    if(!wmbus_heap_has(WMBUS_RARE_VIEW_HEAP + SETTINGS_HEAP)) {
        wmbus_no_memory_show(app);
        return;
    }
    wmbus_rare_view_open(app, WmbusViewSettings);
    settings_build(app);
    variable_item_list_set_selected_item(app->var_list, 0);
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewSettings);
}

bool wmbus_view_settings_event(void* ctx, SceneManagerEvent ev) {
    WmbusApp* app = ctx;
    if(wmbus_no_memory_event(app, ev)) return true;
    if(ev.type != SceneManagerEventTypeCustom) return false;
    if(ev.event == SETTINGS_EVENT_RESET) {
        wmbus_settings_defaults(&app->settings);
        wmbus_log_set(app->storage, app->settings.logging);
        history_log_reset(app);
        /* Settings open only from Scan, so this goes back there with the new
         * values; the scene exit saves them. */
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }
    return false;
}

void wmbus_view_settings_exit(void* ctx) {
    WmbusApp* app = ctx;
    wmbus_no_memory_hide(app);
    /* Its rows go now: Scan needs the memory before the list is freed. */
    if(app->rare_view == WmbusViewSettings) variable_item_list_reset(app->var_list);
    const WmbusSettings* s = &app->settings;
    if(s->mode != s_on_enter.mode || s->filter != s_on_enter.filter ||
       s->type != s_on_enter.type || s->sort != s_on_enter.sort ||
       s->module != s_on_enter.module || s->show_brand != s_on_enter.show_brand ||
       s->sound != s_on_enter.sound || s->vibration != s_on_enter.vibration ||
       s->scan_led != s_on_enter.scan_led || s->history != s_on_enter.history)
        app->settings_unsaved = !wmbus_settings_save(app->storage, s);
}
