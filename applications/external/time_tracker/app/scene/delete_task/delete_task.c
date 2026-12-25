#include "delete_task.h"
#include "../../app.h"
#include "../../csv/csv.h"
#include "../../datetime/datetime.h"
#include "../../structs.h"
#include "../../tasks/task.h"
#include <furi.h>
#include <gui/modules/dialog_ex.h>

#define TAG "tracker_app_delete_task"

static void delete_task_dialog_callback(DialogExResult result, void* context) {
    App* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, result);
}

void scene_on_enter_delete_task(void* context) {
    FURI_LOG_T(TAG, "scene_on_enter_delete_task");
    App* app = context;
    DialogEx* dialog_ex = app->dialog;
    char total_time[32];
    char text[96];

    format_time_string(
        total_time,
        sizeof(total_time),
        app->current_task->total_time_minutes + task_session_seconds(app->current_task) / 60);
    snprintf(text, sizeof(text), "%s\n%s tracked", app->current_task->name, total_time);

    dialog_ex_reset(dialog_ex);
    dialog_ex_set_header(dialog_ex, "Delete this task?", 64, 2, AlignCenter, AlignTop);
    dialog_ex_set_text(dialog_ex, text, 64, 31, AlignCenter, AlignCenter);
    dialog_ex_set_left_button_text(dialog_ex, "Cancel");
    dialog_ex_set_right_button_text(dialog_ex, "Delete");
    dialog_ex_set_result_callback(dialog_ex, delete_task_dialog_callback);
    dialog_ex_set_context(dialog_ex, app);

    view_dispatcher_switch_to_view(app->view_dispatcher, AppView_Dialog);
}

bool scene_on_event_delete_task(void* context, SceneManagerEvent event) {
    App* app = context;

    if(event.type != SceneManagerEventTypeCustom) {
        return false;
    }

    if(event.event == DialogExResultLeft) {
        scene_manager_previous_scene(app->scene_manager);
    } else if(event.event == DialogExResultRight) {
        if(tasks_remove(app, app->current_task)) {
            delete_task_from_csv(app, app->current_task->id);
        }
        // The task's menu may have been opened from the list or the main menu
        if(!scene_manager_search_and_switch_to_previous_scene(app->scene_manager, ViewTasks)) {
            scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MainMenu);
        }
    }
    return true;
}

void scene_on_exit_delete_task(void* context) {
    FURI_LOG_T(TAG, "scene_on_exit_delete_task");
    App* app = context;
    dialog_ex_reset(app->dialog);
}
