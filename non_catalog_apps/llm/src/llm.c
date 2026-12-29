/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

/* Asks questions to small language models, which run on the Flipper. */

#include "answer_view.h"
#include "answerer.h"
#include "question_view.h"
#include "text.h"

#include <furi.h>
#include <gui/gui.h>
#include <gui/modules/submenu.h>
#include <gui/view_dispatcher.h>
#include <storage/storage.h>

#define EXTENSION  ".tlm"
#define MAX_MODELS 32
#define NAME_SIZE  32

/*
 * The models of the application, and the ones that the user adds. The storage
 * does not open a directory whose path ends with a slash.
 */
static const char* const directories[] = {
    STORAGE_APP_DATA_PATH_PREFIX,
    STORAGE_APP_ASSETS_PATH_PREFIX,
};

enum app_view {
    VIEW_MODELS,
    VIEW_QUESTION,
    VIEW_ANSWER,
};

enum app_event {
    EVENT_ASK,
    EVENT_TEXT_CHANGED,
    /* Followed by the ones of the other models. */
    EVENT_MODEL,
};

struct model {
    /* Without the extension. */
    char name[NAME_SIZE];
    const char* directory;
};

struct app {
    Gui* gui;
    ViewDispatcher* dispatcher;
    Submenu* menu;
    struct question_view* question;
    struct answer_view* answer;
    struct answerer* answerer;
    struct model models[MAX_MODELS];
    size_t models_count;
    size_t model;
    enum app_view view;
    /* An EVENT_TEXT_CHANGED was sent and is not handled yet. */
    volatile bool text_pending;
};

static void show(struct app* app, enum app_view view) {
    app->view = view;
    view_dispatcher_switch_to_view(app->dispatcher, view);
}

/* Adds a model in the order of the names. The first one of a name is kept. */
static void add_model(struct app* app, const char* name, const char* directory) {
    size_t place = 0;

    while(place < app->models_count) {
        int order = strcasecmp(app->models[place].name, name);

        if(order == 0) return;
        if(order > 0) break;
        place++;
    }
    if(app->models_count == MAX_MODELS) return;
    memmove(
        &app->models[place + 1],
        &app->models[place],
        (app->models_count - place) * sizeof(app->models[0]));
    strlcpy(app->models[place].name, name, NAME_SIZE);
    app->models[place].directory = directory;
    app->models_count++;
}

static void find_models(struct app* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    size_t extension = strlen(EXTENSION);

    for(size_t i = 0; i < COUNT_OF(directories); i++) {
        File* directory = storage_file_alloc(storage);
        char name[NAME_SIZE + sizeof(EXTENSION)];
        FileInfo info;

        if(storage_dir_open(directory, directories[i])) {
            while(storage_dir_read(directory, &info, name, sizeof(name))) {
                size_t length = strlen(name);

                if(file_info_is_dir(&info) || name[0] == '.' || length <= extension ||
                   length - extension >= NAME_SIZE ||
                   strcmp(&name[length - extension], EXTENSION) != 0)
                    continue;
                name[length - extension] = '\0';
                add_model(app, name, directories[i]);
            }
        }
        storage_dir_close(directory);
        storage_file_free(directory);
    }
    furi_record_close(RECORD_STORAGE);
}

static void send_event(void* context, uint32_t event) {
    struct app* app = context;

    view_dispatcher_send_custom_event(app->dispatcher, event);
}

static void send_ask(void* context) {
    send_event(context, EVENT_ASK);
}

/* One event at a time: a full queue would block the answerer. */
static void send_text_changed(void* context) {
    struct app* app = context;

    if(app->text_pending) return;
    app->text_pending = true;
    send_event(app, EVENT_TEXT_CHANGED);
}

static void ask(struct app* app) {
    const struct model* model = &app->models[app->model];
    FuriString* path = furi_string_alloc_printf("%s/%s" EXTENSION, model->directory, model->name);
    char question[TEXT_QUESTION_SIZE];

    question_view_read(app->question, question);
    answerer_start(app->answerer, furi_string_get_cstr(path), question);
    furi_string_free(path);
    answer_view_set_text(app->answer, answerer_get_text(app->answerer));
    show(app, VIEW_ANSWER);
}

static void open_model(struct app* app, size_t model) {
    char title[NAME_SIZE + 4];

    app->model = model;
    snprintf(title, sizeof(title), "Ask %s", app->models[model].name);
    question_view_reset(app->question, title);
    show(app, VIEW_QUESTION);
}

static bool handle_event(void* context, uint32_t event) {
    struct app* app = context;

    if(event == EVENT_ASK) {
        ask(app);
    } else if(event == EVENT_TEXT_CHANGED) {
        app->text_pending = false;
        answer_view_update(app->answer);
    } else {
        open_model(app, event - EVENT_MODEL);
    }
    return true;
}

static bool handle_back(void* context) {
    struct app* app = context;

    switch(app->view) {
    case VIEW_ANSWER:
        answerer_stop(app->answerer);
        question_view_edit(app->question);
        show(app, VIEW_QUESTION);
        return true;
    case VIEW_QUESTION:
        show(app, VIEW_MODELS);
        return true;
    default:
        /* Leaves the application. */
        return false;
    }
}

static struct app* app_alloc(void) {
    struct app* app = malloc(sizeof(*app));

    find_models(app);
    app->gui = furi_record_open(RECORD_GUI);
    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, handle_event);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, handle_back);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->menu = submenu_alloc();
    submenu_set_header(app->menu, app->models_count ? "Ask a model" : "No model");
    for(size_t i = 0; i < app->models_count; i++)
        submenu_add_item(app->menu, app->models[i].name, EVENT_MODEL + i, send_event, app);
    view_dispatcher_add_view(app->dispatcher, VIEW_MODELS, submenu_get_view(app->menu));
    app->question = question_view_alloc(send_ask, app);
    view_dispatcher_add_view(
        app->dispatcher, VIEW_QUESTION, question_view_get_view(app->question));
    app->answer = answer_view_alloc();
    view_dispatcher_add_view(app->dispatcher, VIEW_ANSWER, answer_view_get_view(app->answer));
    app->answerer = answerer_alloc(send_text_changed, app);
    return app;
}

static void app_free(struct app* app) {
    /* The screen of the answer reads its text. */
    view_dispatcher_remove_view(app->dispatcher, VIEW_ANSWER);
    answer_view_free(app->answer);
    view_dispatcher_remove_view(app->dispatcher, VIEW_QUESTION);
    question_view_free(app->question);
    view_dispatcher_remove_view(app->dispatcher, VIEW_MODELS);
    submenu_free(app->menu);
    answerer_free(app->answerer);
    view_dispatcher_free(app->dispatcher);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t llm_app(void* context) {
    UNUSED(context);

    struct app* app = app_alloc();

    show(app, VIEW_MODELS);
    view_dispatcher_run(app->dispatcher);
    app_free(app);
    return 0;
}
