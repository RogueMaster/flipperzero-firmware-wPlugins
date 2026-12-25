#include "task_continue.h"
#include "../../app.h"
#include "../../csv/csv.h"
#include "../../draw/draw.h"
#include "../../tasks/task.h"
#include <furi.h>
#include <furi_hal.h>

#define TAG "tracker_app"

static void timer_draw_callback(Canvas* canvas, void* model) {
    draw_timer(canvas, model);
}

static bool timer_input_callback(InputEvent* event, void* context) {
    App* app = context;
    if(event->type != InputTypeShort) {
        return false;
    }
    if(event->key == InputKeyOk) {
        view_dispatcher_send_custom_event(app->view_dispatcher, AppEvent_TimerToggle);
        return true;
    }
    if(event->key == InputKeyLeft) {
        view_dispatcher_send_custom_event(app->view_dispatcher, AppEvent_TimerBack);
        return true;
    }
    return false; // Back leaves through the scene manager
}

void task_continue_view_init(App* app) {
    app->timer_view = view_alloc();
    view_allocate_model(app->timer_view, ViewModelTypeLocking, sizeof(TimerScreen));
    view_set_context(app->timer_view, app);
    view_set_draw_callback(app->timer_view, timer_draw_callback);
    view_set_input_callback(app->timer_view, timer_input_callback);
}

static void task_continue_update(App* app) {
    const Task* task = app->current_task;
    with_view_model(
        app->timer_view,
        TimerScreen * model,
        {
            strlcpy(model->name, task->name, sizeof(model->name));
            model->running = task->status == TaskStatus_Running;
            model->completed = task->completed;
            model->total_minutes = task->total_time_minutes;
            model->session_seconds = task_session_seconds(task);
        },
        true);
}

static void task_continue_toggle(App* app) {
    Task* task = app->current_task;

    if(task->status == TaskStatus_Running) {
        task_stop(task);
    } else if(!task->completed) {
        furi_hal_rtc_get_datetime(&task->last_start_time);
        task->status = TaskStatus_Running;
    } else {
        return;
    }

    if(tasks_update(app, task)) {
        find_and_replace_task_in_csv(app, task);
    }
}

// Runs in the timer thread: only asks the app to redraw
void task_continue_timer_callback(void* context) {
    App* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, AppEvent_TimerTick);
}

void scene_on_enter_task_continue(void* context) {
    FURI_LOG_T(TAG, "scene_on_enter_task_continue");
    App* app = context;

    task_continue_update(app);
    furi_timer_start(app->timer, furi_ms_to_ticks(1000));
    view_dispatcher_switch_to_view(app->view_dispatcher, AppView_Timer);
}

bool scene_on_event_task_continue(void* context, SceneManagerEvent event) {
    App* app = context;

    if(event.type != SceneManagerEventTypeCustom) {
        return false;
    }

    switch(event.event) {
    case AppEvent_TimerToggle:
        task_continue_toggle(app);
        task_continue_update(app);
        break;
    case AppEvent_TimerTick:
        if(app->current_task->status == TaskStatus_Running) {
            task_continue_update(app);
        }
        break;
    case AppEvent_TimerBack:
        scene_manager_previous_scene(app->scene_manager);
        break;
    }
    return true;
}

void scene_on_exit_task_continue(void* context) {
    FURI_LOG_T(TAG, "scene_on_exit_task_continue");
    App* app = context;
    furi_timer_stop(app->timer);
}
