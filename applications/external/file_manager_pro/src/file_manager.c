/* File Manager Pro - application glue: view dispatcher, text input, entry point. */
#include "fmp.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------------- */
/* View callbacks                                                            */
/* ------------------------------------------------------------------------- */

static void fmp_draw_cb(Canvas* canvas, void* model) {
    FmpApp* app = model ? *(FmpApp**)model : NULL;
    if(app) fmp_ui_draw(app, canvas);
}

static bool fmp_input_cb(InputEvent* event, void* context) {
    FmpApp* app = context;
    return fmp_ui_input(app, event);
}

static bool fmp_nav_cb(void* context) {
    FmpApp* app = context;
    if(app->input_active) {
        /* Short Back while the keyboard is open cancels the text input. */
        app->input_active = 0;
        app->input_action = FmpInputNone;
        view_dispatcher_switch_to_view(app->dispatcher, FMP_VIEW_MAIN);
        fmp_redraw(app);
        return true;
    }
    return false; /* stop the dispatcher */
}

static bool fmp_custom_cb(void* context, uint32_t event) {
    FmpApp* app = context;
    if(event == FMP_EVT_STOP) {
        fmp_stop(app);
        return true;
    }
    return fmp_ui_custom(app, event);
}

static void fmp_tick_cb(void* context) {
    FmpApp* app = context;
    fmp_ui_tick(app);
}

void fmp_redraw(FmpApp* app) {
    if(!app || !app->view) return;
    view_commit_model(app->view, true);
}

void fmp_stop(FmpApp* app) {
    if(app && app->dispatcher) view_dispatcher_stop(app->dispatcher);
}

/* ------------------------------------------------------------------------- */
/* Text input                                                                */
/* ------------------------------------------------------------------------- */

static void fmp_text_input_cb(void* context) {
    FmpApp* app = context;
    fmp_ui_input_done(app);
    /* Some prompts chain straight into another prompt (Quick Access path ->
     * label). fmp_ui_input_done re-arms input_active in that case and the new
     * keyboard must stay on screen instead of being swapped for the main view
     * underneath it. */
    if(!app->input_active) view_dispatcher_switch_to_view(app->dispatcher, FMP_VIEW_MAIN);
    fmp_redraw(app);
}

void fmp_text_input_begin(FmpApp* app, const char* header, const char* initial, bool clear_default) {
    if(!app || !app->text_input) return;
    size_t len = initial ? strlen(initial) : 0;
    if(len >= sizeof(app->input_buf)) len = sizeof(app->input_buf) - 1;
    if(len && initial != app->input_buf) memmove(app->input_buf, initial, len);
    app->input_buf[len] = 0;

    TextInput* ti = app->text_input;
    text_input_reset(ti);
    text_input_set_header_text(ti, (header && *header) ? header : "Enter text");
    size_t min_len = 1;
    if(app->input_action == FmpInputSearchQuery || app->input_action == FmpInputEditLine)
        min_len = 0;
    text_input_set_minimum_length(ti, min_len);
    text_input_set_result_callback(
        ti, fmp_text_input_cb, app, app->input_buf, sizeof(app->input_buf), clear_default);
    view_dispatcher_switch_to_view(app->dispatcher, FMP_VIEW_TEXT_INPUT);
}

/* ------------------------------------------------------------------------- */
/* Lifecycle                                                                 */
/* ------------------------------------------------------------------------- */

static FmpApp* fmp_app_alloc(void) {
    FmpApp* app = fmp_zalloc(sizeof(FmpApp));
    if(!app) return NULL;

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->view = view_alloc();
    view_set_draw_callback(app->view, fmp_draw_cb);
    view_set_input_callback(app->view, fmp_input_cb);
    view_set_context(app->view, app);
    view_allocate_model(app->view, ViewModelTypeLockFree, sizeof(FmpApp*));
    FmpApp** model = view_get_model(app->view);
    *model = app;
    view_commit_model(app->view, false);

    app->text_input = text_input_alloc();

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, fmp_nav_cb);
    view_dispatcher_set_custom_event_callback(app->dispatcher, fmp_custom_cb);
    view_dispatcher_add_view(app->dispatcher, FMP_VIEW_MAIN, app->view);
    view_dispatcher_add_view(
        app->dispatcher, FMP_VIEW_TEXT_INPUT, text_input_get_view(app->text_input));
    view_dispatcher_set_tick_event_callback(app->dispatcher, fmp_tick_cb, 33);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    /* Persistent state. */
    fmp_settings_defaults(&app->settings);
    fmp_settings_load(app);

    fmp_list_init(&app->clip, FMP_JOB_ROOTS_MAX);
    fmp_list_init(&app->selected, FMP_SELECT_MAX);
    fmp_list_init(&app->pending_paths, FMP_JOB_ROOTS_MAX);
    fmp_search_reset(&app->search);
    app->search.recursive = 1;
    /* Quick Access, Favorites, Recent and History are loaded when their
     * screen is first opened: their lists live on the heap and none of them
     * is needed to show the main menu. */
    fmp_ui_screen_enter(app, FmpScreenMenu);

    view_dispatcher_switch_to_view(app->dispatcher, FMP_VIEW_MAIN);
    return app;
}

static void fmp_app_free(FmpApp* app) {
    if(!app) return;
    fmp_share_link_stop(app);
    fmp_share_free(app);
    fmp_job_free(app);
    fmp_search_free(&app->search);
    fmp_storage_free(app);
    fmp_dup_free(app);
    fmp_recycle_free(app);
    fmp_editor_unload(app);
    fmp_dir_cache_clear(&app->browse.cache);
    fmp_list_free(&app->clip);
    fmp_list_free(&app->selected);
    fmp_list_free(&app->pending_paths);
    free(app->quick);
    free(app->favs);
    free(app->recent);

    if(app->dispatcher) {
        view_dispatcher_remove_view(app->dispatcher, FMP_VIEW_MAIN);
        view_dispatcher_remove_view(app->dispatcher, FMP_VIEW_TEXT_INPUT);
        view_dispatcher_free(app->dispatcher);
    }
    if(app->text_input) text_input_free(app->text_input);
    if(app->view) view_free(app->view);
    if(app->notifications) furi_record_close(RECORD_NOTIFICATION);
    if(app->storage) furi_record_close(RECORD_STORAGE);
    if(app->gui) furi_record_close(RECORD_GUI);
    free(app);
}

int32_t file_manager_app(void* p) {
    UNUSED(p);
    FmpApp* app = fmp_app_alloc();
    if(!app) return -1;
    view_dispatcher_run(app->dispatcher);
    fmp_app_free(app);
    return 0;
}

#ifdef FMP_HOST_TEST
/* Host test harness hooks (not compiled into the firmware FAP). */
FmpApp* fmp_host_alloc(void) {
    return fmp_app_alloc();
}

void fmp_host_free(FmpApp* app) {
    fmp_app_free(app);
}
#endif
