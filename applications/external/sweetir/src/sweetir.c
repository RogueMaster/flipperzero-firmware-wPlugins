#include <furi.h>
#include <gui/gui.h>
#include <infrared_worker.h>
#include <notification/notification_messages.h>
#include <input/input.h>
#include <stdlib.h>
#include <string.h>

#include "app_config.h"
#include "ir_storage.h"
#include "sweetir.h"
#include "screen_about.h"
#include "screen_learn.h"
#include "screen_main.h"
#include "screen_menu.h"
#include "screen_nav.h"
#include "ui_helpers.h"

typedef enum {
    AppEventTypeInput,
    AppEventTypeIrCaptured,
} AppEventType;

typedef struct {
    AppEventType type;
    InputEvent input;
} AppEvent;

typedef struct {
    SweetIrState* state;
    FuriMessageQueue* event_queue;
} IrCallbackContext;

static void sweetir_draw_callback(Canvas* canvas, void* ctx) {
    SweetIrState* state = ctx;
    furi_mutex_acquire(state->mutex, FuriWaitForever);

    canvas_clear(canvas);
    if(state->screen == ScreenMain) {
        screen_main_draw(canvas, state);
    } else if(state->screen == ScreenNav) {
        screen_nav_draw(canvas, state);
    } else if(state->screen == ScreenMenu) {
        screen_menu_draw(canvas, state);
    } else if(state->screen == ScreenAbout) {
        screen_about_draw(canvas, state);
    } else {
        screen_learn_draw(canvas, state);
    }

    furi_mutex_release(state->mutex);
}

static void sweetir_input_callback(InputEvent* input_event, void* ctx) {
    FuriMessageQueue* event_queue = ctx;
    /* Sending can be slower than key repeat: drop repeats so none are left over after release. */
    if(input_event->type == InputTypeRepeat && furi_message_queue_get_count(event_queue) > 0) {
        return;
    }
    AppEvent event = {
        .type = AppEventTypeInput,
        .input = *input_event,
    };
    furi_message_queue_put(event_queue, &event, FuriWaitForever);
}

static void sweetir_ir_received_callback(void* ctx, InfraredWorkerSignal* received_signal) {
    IrCallbackContext* cb_ctx = ctx;
    SweetIrState* state = cb_ctx->state;

    furi_mutex_acquire(state->mutex, FuriWaitForever);

    if(state->screen == ScreenLearn && !state->capture_ready) {
        if(infrared_worker_signal_is_decoded(received_signal)) {
            const InfraredMessage* msg = infrared_worker_get_decoded_signal(received_signal);
            state->capture_is_decoded = true;
            state->capture_message = *msg;
            state->capture_message.repeat = false;
            state->capture_ready = true;
        } else {
            const uint32_t* timings = NULL;
            size_t cnt = 0;
            infrared_worker_get_raw_signal(received_signal, &timings, &cnt);
            if(timings && cnt > 0) {
                uint32_t* copy = malloc(cnt * sizeof(uint32_t));
                if(copy) {
                    memcpy(copy, timings, cnt * sizeof(uint32_t));
                    state->capture_is_decoded = false;
                    state->capture_raw_timings = copy;
                    state->capture_raw_cnt = cnt;
                    state->capture_ready = true;
                }
            }
        }

        if(state->capture_ready) {
            AppEvent event = {.type = AppEventTypeIrCaptured};
            furi_message_queue_put(cb_ctx->event_queue, &event, 0);
        }
    }

    furi_mutex_release(state->mutex);
}

static void clear_capture_buffer(SweetIrState* state) {
    if(state->capture_raw_timings) {
        free(state->capture_raw_timings);
        state->capture_raw_timings = NULL;
    }
    state->capture_raw_cnt = 0;
    state->capture_ready = false;
    state->learn_button_name = NULL;
}

static bool sweetir_uses_signal(const char* name) {
    return screen_main_uses_signal(name) || screen_nav_uses_signal(name);
}

int32_t sweetir_app(void* p) {
    UNUSED(p);

    ir_storage_init(sweetir_uses_signal);

    FuriString* remote_path = furi_string_alloc();
    bool created = false;
    bool ready = app_config_load_or_setup(remote_path, &created);
    if(!ready) {
        furi_string_free(remote_path);
        ir_storage_free();
        return 0;
    }

    ir_storage_set_path(furi_string_get_cstr(remote_path));
    ir_storage_ensure_file();
    furi_string_free(remote_path);

    SweetIrState state = {
        .mutex = furi_mutex_alloc(FuriMutexTypeNormal),
        .screen = ScreenMain,
        .return_screen = ScreenMain,
        .main_selected = MainBtnPower,
        .nav_selected = NavBtnUp,
        .menu_selected = MenuBtnNew,
        .ok_pressed = false,
        .edit_mode = created, /* A new remote has no buttons yet */
        .pending_ir_button = NULL,
        .pending_ir_force_learn = false,
        .pending_menu_action = MenuActionNone,
        .learn_button_name = NULL,
        .capture_ready = false,
        .capture_is_decoded = false,
        .capture_raw_timings = NULL,
        .capture_raw_cnt = 0,
    };

    FuriMessageQueue* event_queue = furi_message_queue_alloc(8, sizeof(AppEvent));

    InfraredWorker* ir_worker = infrared_worker_alloc();
    infrared_worker_rx_enable_signal_decoding(ir_worker, true);

    IrCallbackContext ir_cb_ctx = {
        .state = &state,
        .event_queue = event_queue,
    };
    infrared_worker_rx_set_received_signal_callback(
        ir_worker, sweetir_ir_received_callback, &ir_cb_ctx);

    ViewPort* view_port = view_port_alloc();
    view_port_set_orientation(view_port, ViewPortOrientationVertical);
    view_port_draw_callback_set(view_port, sweetir_draw_callback, &state);
    view_port_input_callback_set(view_port, sweetir_input_callback, event_queue);

    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    NotificationApp* notifications = furi_record_open(RECORD_NOTIFICATION);

    AppEvent event;
    bool running = true;
    bool ir_rx_active = false;

    while(running) {
        bool jiggling = UI_JIGGLE_AMOUNT > 0 && state.edit_mode &&
                        (state.screen == ScreenMain || state.screen == ScreenNav);
        uint32_t timeout = jiggling ? furi_ms_to_ticks(UI_JIGGLE_PERIOD_MS) : FuriWaitForever;
        if(furi_message_queue_get(event_queue, &event, timeout) != FuriStatusOk) {
            if(jiggling) view_port_update(view_port);
            continue;
        }

        if(event.type == AppEventTypeIrCaptured) {
            if(ir_rx_active) {
                infrared_worker_rx_stop(ir_worker);
                ir_rx_active = false;
            }

            furi_mutex_acquire(state.mutex, FuriWaitForever);
            if(state.screen == ScreenLearn && state.capture_ready && state.learn_button_name) {
                const char* btn_name = state.learn_button_name;
                bool is_decoded = state.capture_is_decoded;
                InfraredMessage msg = state.capture_message;
                uint32_t* raw = state.capture_raw_timings;
                size_t raw_cnt = state.capture_raw_cnt;

                state.capture_raw_timings = NULL;
                state.capture_raw_cnt = 0;
                state.capture_ready = false;
                state.learn_button_name = NULL;
                state.screen = state.return_screen;
                furi_mutex_release(state.mutex);

                bool saved = false;
                if(is_decoded) {
                    saved = ir_storage_save_parsed(btn_name, &msg);
                } else if(raw && raw_cnt > 0) {
                    saved = ir_storage_save_raw(btn_name, raw, raw_cnt);
                    free(raw);
                }
                notification_message(notifications, saved ? &sequence_success : &sequence_error);
            } else {
                clear_capture_buffer(&state);
                furi_mutex_release(state.mutex);
            }

            /* Stop after the result sequence: an active blink avoids its extra 100ms delay. */
            notification_message(notifications, &sequence_blink_stop);
            view_port_update(view_port);
            continue;
        }

        if(event.input.key == InputKeyOk &&
           (event.input.type == InputTypePress || event.input.type == InputTypeRelease)) {
            furi_mutex_acquire(state.mutex, FuriWaitForever);
            state.ok_pressed = (event.input.type == InputTypePress);
            furi_mutex_release(state.mutex);
            view_port_update(view_port);
            continue;
        }

        if(event.input.type != InputTypeShort && event.input.type != InputTypeRepeat &&
           event.input.type != InputTypeLong) {
            continue;
        }

        const char* ir_btn_to_handle = NULL;
        bool force_learn = false;
        MenuAction menu_action = MenuActionNone;
        bool stop_learn = false;

        furi_mutex_acquire(state.mutex, FuriWaitForever);

        if(state.screen == ScreenMain) {
            running = screen_main_input(&state, event.input.key, event.input.type);
        } else if(state.screen == ScreenNav) {
            screen_nav_input(&state, event.input.key, event.input.type);
        } else if(state.screen == ScreenMenu) {
            screen_menu_input(&state, event.input.key, event.input.type);
        } else if(state.screen == ScreenAbout) {
            screen_about_input(&state, event.input.key, event.input.type);
        } else if(state.screen == ScreenLearn) {
            if(event.input.key == InputKeyBack && event.input.type == InputTypeShort) {
                stop_learn = true;
                clear_capture_buffer(&state);
                state.screen = state.return_screen;
            }
        }

        if(state.pending_ir_button) {
            ir_btn_to_handle = state.pending_ir_button;
            force_learn = state.pending_ir_force_learn;
            state.pending_ir_button = NULL;
            state.pending_ir_force_learn = false;
        }

        if(state.pending_menu_action != MenuActionNone) {
            menu_action = state.pending_menu_action;
            state.pending_menu_action = MenuActionNone;
        }

        furi_mutex_release(state.mutex);

        if(stop_learn && ir_rx_active) {
            infrared_worker_rx_stop(ir_worker);
            notification_message(notifications, &sequence_blink_stop);
            ir_rx_active = false;
        }

        if(menu_action == MenuActionExit) {
            running = false;
            continue;
        } else if(menu_action == MenuActionNew || menu_action == MenuActionLoad) {
            view_port_enabled_set(view_port, false);

            FuriString* chosen_path = furi_string_alloc();
            bool ok = (menu_action == MenuActionNew) ? app_config_prompt_new_remote(chosen_path) :
                                                       app_config_prompt_open_remote(chosen_path);
            furi_string_free(chosen_path);

            if(ok) {
                furi_mutex_acquire(state.mutex, FuriWaitForever);
                state.screen = ScreenMain;
                state.ok_pressed = false;
                if(menu_action == MenuActionNew) {
                    state.main_selected = MainBtnPower;
                    state.edit_mode = true;
                }
                furi_mutex_release(state.mutex);
            }

            view_port_enabled_set(view_port, true);
            view_port_update(view_port);
            continue;
        }

        if(ir_btn_to_handle) {
            if(!force_learn) {
                /* Unassigned buttons do nothing: learning is only available in edit mode. */
                if(ir_storage_send_button(ir_btn_to_handle)) {
                    notification_message(notifications, &sequence_blink_red_100);
                }
            } else {
                furi_mutex_acquire(state.mutex, FuriWaitForever);
                clear_capture_buffer(&state);
                state.ok_pressed = false;
                state.return_screen = state.screen;
                state.learn_button_name = ir_btn_to_handle;
                state.screen = ScreenLearn;
                furi_mutex_release(state.mutex);

                view_port_update(view_port);

                infrared_worker_rx_start(ir_worker);
                notification_message(notifications, &sequence_blink_start_cyan);
                ir_rx_active = true;
                continue;
            }
        }

        view_port_update(view_port);
    }

    if(ir_rx_active) {
        infrared_worker_rx_stop(ir_worker);
        notification_message(notifications, &sequence_blink_stop);
    }

    furi_mutex_acquire(state.mutex, FuriWaitForever);
    clear_capture_buffer(&state);
    furi_mutex_release(state.mutex);

    furi_record_close(RECORD_NOTIFICATION);
    view_port_enabled_set(view_port, false);
    gui_remove_view_port(gui, view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(view_port);
    infrared_worker_free(ir_worker);
    furi_message_queue_free(event_queue);
    furi_mutex_free(state.mutex);
    ir_storage_free();

    return 0;
}
