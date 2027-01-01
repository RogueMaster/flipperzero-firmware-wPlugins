/* Config: how long the saved data (CSV files and CO2 calibrations) is kept, and deleting it. */
#include "app.h"

static bool must_go(const NetatmoCo2Cal* cal, uint8_t days) {
    return days == DATA_ALL || is_older(cal->date, days);
}

/* Delete what is older than this many days, or DATA_ALL.  The settings stay. */
static bool data_delete(App* app, uint8_t days) {
    scan_stop(app); /* a file being read cannot be deleted */
    /* Nor one being written.  That can take long, so do not wait forever. */
    if(furi_mutex_acquire(app->sd_mutex, furi_ms_to_ticks(1000)) != FuriStatusOk) return false;
    const uint32_t failed = csv_old_files(days, true);
    furi_mutex_release(app->sd_mutex);

    uint8_t kept = 0;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    const uint8_t count = app->co2_cal_count;
    for(uint8_t i = 0; i < count; ++i) {
        if(!must_go(&app->co2_cal[i], days)) app->co2_cal[kept++] = app->co2_cal[i];
    }
    app->co2_cal_count = kept;
    update_all_co2(app);
    if(days == DATA_ALL && !failed) {
        app->csv_rows = 0;
        app->csv_settings_hour = 0;
    }
    furi_mutex_release(app->mutex);
    const bool saved = kept == count || co2_cal_save(app);
    FURI_LOG_I(
        TAG, "data deleted, %lu files left, %u calibrations", (unsigned long)failed, count - kept);
    return saved && !failed;
}

/* Called regularly: deletes old data at the start of the app and on each new day.  An old
 * calibration first gets the chance to be repeated: with 7 days it would otherwise be deleted
 * before that is due. */
void data_delete_daily(App* app) {
    /* A file being read cannot be deleted. */
    if(!app->keep_days || app->scan_thread || app->history_busy) return;
    const uint32_t today = date_today();
    if(app->data_checked == today) return;
    for(uint8_t i = 0; i < app->co2_cal_count; ++i) {
        if(!is_older(app->co2_cal[i].date, app->keep_days)) continue;
        calibrate_auto(app, app->co2_cal[i].id);
        if(app->scan_thread) return; /* goes on after this search */
    }
    app->data_checked = today;
    if(!data_delete(app, app->keep_days)) show_result(app, false);
}

/* --- Keep data: Left/Right chooses, OK sets it --- */

/* The longest is next to the default, so that a slip deletes little. */
static const uint8_t keep_choices[] = {7, 30, 90, 180, 0};

static uint8_t keep_choice(const App* app) {
    return keep_choices[variable_item_get_current_value_index(app->config_keep)];
}

/* The label has a question mark while the shown value is not set yet. */
static void keep_show(App* app) {
    const uint8_t days = keep_choice(app);
    char text[12] = "Forever";
    if(days) snprintf(text, sizeof(text), "%u days", days);
    variable_item_set_current_value_text(app->config_keep, text);
    variable_item_set_item_label(
        app->config_keep, days == app->keep_days ? "Keep data" : "Keep data?");
}

static void keep_changed(VariableItem* item) {
    keep_show(variable_item_get_context(item));
}

void config_keep_reset(App* app) {
    for(uint8_t i = 0; i < COUNT_OF(keep_choices); ++i) {
        if(keep_choices[i] == app->keep_days)
            variable_item_set_current_value_index(app->config_keep, i);
    }
    keep_show(app);
}

void config_keep_add(App* app, VariableItemList* list) {
    app->config_keep =
        variable_item_list_add(list, "Keep data", COUNT_OF(keep_choices), keep_changed, app);
    config_keep_reset(app);
}

/* False for anything that is no choice, such as a damaged setting */
bool keep_days_valid(uint32_t days) {
    for(uint8_t i = 0; i < COUNT_OF(keep_choices); ++i) {
        if(keep_choices[i] == days) return true;
    }
    return false;
}

/* --- The question before deleting --- */

static void data_result(DialogExResult result, void* context) {
    App* app = context;
    if(result == DialogExResultCenter) return;
    if(result == DialogExResultRight) {
        bool ok = true;
        if(app->data_days != DATA_ALL) {
            app->keep_days = app->data_days;
            ok = config_save(app);
        }
        if(!data_delete(app, app->data_days)) ok = false;
        show_result(app, ok);
        config_modules_reset(app, 0); /* there can be fewer calibrated ones now */
    }
    config_keep_reset(app);
    view_dispatcher_switch_to_view(app->dispatcher, ViewIdConfig);
}

static void data_ask(App* app, uint8_t days) {
    const uint32_t files = csv_old_files(days, false); /* one for each day */
    uint8_t cals = 0;
    for(uint8_t i = 0; i < app->co2_cal_count; ++i) {
        if(must_go(&app->co2_cal[i], days)) cals++;
    }
    const bool all = days == DATA_ALL;
    const bool any = files || cals;
    if(all) {
        snprintf(app->question_header, sizeof(app->question_header), "Delete all data?");
    } else {
        snprintf(app->question_header, sizeof(app->question_header), "Keep only %u days?", days);
    }
    if(any) {
        snprintf(
            app->question_text,
            sizeof(app->question_text),
            "%s%lu day%s of readings,\n%u CO2 calibration%s.%s",
            all ? "" : "Older data is deleted daily.\nNow: ",
            (unsigned long)files,
            files == 1 ? "" : "s",
            cals,
            cals == 1 ? "" : "s",
            all ? "\nThis cannot be undone." : "");
    } else {
        snprintf(
            app->question_text,
            sizeof(app->question_text),
            "%s",
            all ? "There is no saved data." : "Older data is deleted daily.\nNow there is none.");
    }
    app->data_days = days;
    question_set(
        app,
        any || !all ? "Cancel" : "Back",
        any ? "Delete" :
        all ? NULL :
              "Set",
        data_result,
        back_to_config);
    question_open(app);
}

void config_keep_set(App* app) {
    const uint8_t days = keep_choice(app);
    if(days == app->keep_days) return;
    if(days) {
        data_ask(app, days);
        return;
    }
    app->keep_days = 0; /* deletes nothing, so there is no question */
    const bool ok = config_save(app);
    show_result(app, ok);
    keep_show(app);
}

void config_delete_all(App* app) {
    data_ask(app, DATA_ALL);
}
