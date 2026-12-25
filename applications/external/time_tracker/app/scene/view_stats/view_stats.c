#include "view_stats.h"
#include "../../../ink/ink.h"
#include "../../app.h"
#include "../../datetime/datetime.h"
#include "../../draw/draw.h"
#include "../../tasks/task.h"
#include <furi.h>

#define TAG       "tracker_app"
#define DATE_SIZE sizeof("YYYY-MM-DD HH:MM") // cuts the seconds off

// The rows point into this struct and into current_task: don't copy it
typedef struct {
    const char* state;
    char total[32];
    char price[16];
    char created[DATE_SIZE];
    char started[DATE_SIZE];
    char stopped[DATE_SIZE];
    DetailsRow rows[8];
    uint16_t count;
    uint16_t offset;
} ViewStatsModel;

static void view_stats_draw_callback(Canvas* canvas, void* _model) {
    const ViewStatsModel* model = _model;
    draw_details(canvas, model->state, model->rows, model->count, model->offset);
}

static bool view_stats_input_callback(InputEvent* event, void* context) {
    App* app = context;

    if((event->key != InputKeyUp && event->key != InputKeyDown) ||
       (event->type != InputTypeShort && event->type != InputTypeRepeat)) {
        return false; // Back leaves through the scene manager
    }

    with_view_model(
        app->view,
        ViewStatsModel * model,
        {
            if(event->key == InputKeyUp) {
                if(model->offset > 0) model->offset--;
            } else if(model->offset + INK_ROWS < model->count) {
                model->offset++;
            }
        },
        true);
    return true;
}

void view_stats_view_init(App* app) {
    app->view = view_alloc();
    view_allocate_model(app->view, ViewModelTypeLocking, sizeof(ViewStatsModel));
    view_set_context(app->view, app);
    view_set_draw_callback(app->view, view_stats_draw_callback);
    view_set_input_callback(app->view, view_stats_input_callback);
}

static void format_date(char* text, size_t size, const DateTime* date) {
    if(date->year == 0) {
        snprintf(text, size, "-");
        return;
    }
    datetime_to_string(text, size, date);
}

static void add_row(ViewStatsModel* model, const char* label, const char* value) {
    furi_check(model->count < COUNT_OF(model->rows));
    model->rows[model->count++] = (DetailsRow){label, value};
}

void scene_on_enter_view_stats(void* context) {
    FURI_LOG_T(TAG, "scene_on_enter_view_stats");
    App* app = context;

    with_view_model(
        app->view,
        ViewStatsModel * model,
        {
            const Task* task = app->current_task;
            model->state = task_state_label(task->status == TaskStatus_Running, task->completed);
            format_time_string(
                model->total,
                sizeof(model->total),
                task->total_time_minutes + task_session_seconds(task) / 60);
            snprintf(model->price, sizeof(model->price), "%.2f", (double)task->price_per_hour);
            format_date(model->created, sizeof(model->created), &task->start_time);
            format_date(model->started, sizeof(model->started), &task->last_start_time);
            format_date(model->stopped, sizeof(model->stopped), &task->end_time);

            model->count = 0;
            model->offset = 0;
            add_row(model, NULL, task->name);
            if(task->description[0]) {
                add_row(model, NULL, task->description);
            }
            add_row(model, "Total", model->total);
            add_row(model, "Price per hour", model->price);
            add_row(model, "Created", model->created);
            add_row(model, "Started", model->started);
            add_row(model, "Stopped", model->stopped);
            add_row(model, "ID", task->id);
        },
        true);
    view_dispatcher_switch_to_view(app->view_dispatcher, AppView_ViewStats);
}

bool scene_on_event_view_stats(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void scene_on_exit_view_stats(void* context) {
    UNUSED(context);
}
