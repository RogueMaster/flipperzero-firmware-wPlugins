#include "rapid_batch.h"
#include "rapid_file.h"
#include "rapid_rx.h"
#include "rapid_ui.h"
#include "ir_rapid_clone_icons.h"
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include <gui/modules/widget.h>
#include <notification/notification_messages.h>
#include <stdio.h>
#include <stdlib.h>

typedef enum {
    ViewMenu,
    ViewCapture,
    ViewPanel,
    ViewName,
} RapidView;

typedef enum {
    StateMenu,
    StateCapture,
    StateName,
    StateRetry,
    StateFull,
    StateSaveError,
    StateSaved,
} RapidState;

typedef enum {
    EventPrev,
    EventSkip,
    EventConfirm,
    EventWrite,
    EventPresetBase,
} RapidEvent;

typedef struct {
    Gui* gui;
    Storage* storage;
    NotificationApp* notifications;
    ViewDispatcher* dispatcher;
    View* menu;
    View* capture;
    Widget* panel;
    TextInput* input;
    RapidState state;
    RapidBatch batch;
    RapidRx* rx;
    bool cooling;
    char name[RAPID_NAME_SIZE];
    char header[32];
} RapidApp;

static const NotificationSequence capture_feedback = {
    &message_vibro_on,
    &message_note_c6,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

static bool menu_input(InputEvent* input, void* context) {
    RapidApp* app = context;
    if(input->type != InputTypeShort && input->type != InputTypeRepeat) return false;
    if(input->key == InputKeyUp || input->key == InputKeyDown) {
        size_t delta = input->key == InputKeyUp ? rapid_preset_count - 1 : 1;
        RapidMenuModel* menu = view_get_model(app->menu);
        menu->selected = (menu->selected + delta) % rapid_preset_count;
        view_commit_model(app->menu, true);
    } else if(input->key == InputKeyOk && input->type == InputTypeShort) {
        const RapidMenuModel* menu = view_get_model(app->menu);
        size_t selected = menu->selected;
        view_commit_model(app->menu, false);
        view_dispatcher_send_custom_event(app->dispatcher, EventPresetBase + selected);
    } else {
        return false;
    }
    return true;
}

static bool capture_input(InputEvent* input, void* context) {
    if(input->type != InputTypeShort) return false;
    RapidApp* app = context;
    RapidEvent event;
    switch(input->key) {
    case InputKeyLeft:
        event = EventPrev;
        break;
    case InputKeyRight:
        event = EventSkip;
        break;
    case InputKeyOk:
        event = EventConfirm;
        break;
    default:
        return false;
    }
    view_dispatcher_send_custom_event(app->dispatcher, event);
    return true;
}

// The widget holds its model lock in input callbacks. Defer view changes.
static void button_callback(GuiButtonType button, InputType type, void* context) {
    if(type != InputTypeShort || button != GuiButtonTypeCenter) return;
    RapidApp* app = context;
    view_dispatcher_send_custom_event(app->dispatcher, EventConfirm);
}

static void name_callback(void* context) {
    RapidApp* app = context;
    view_dispatcher_send_custom_event(app->dispatcher, EventWrite);
}

static bool name_validator(const char* text, FuriString* error, void* context) {
    UNUSED(context);
    if(rapid_file_valid_name(text)) return true;
    furi_string_set(error, "Use letters, digits,\n- or _ only");
    return false;
}

static void show_menu(RapidApp* app) {
    rapid_rx_stop(app->rx);
    app->rx = NULL;
    rapid_batch_clear(&app->batch);
    app->state = StateMenu;
    view_dispatcher_switch_to_view(app->dispatcher, ViewMenu);
}

static void show_message(
    RapidApp* app,
    RapidState state,
    const char* title,
    const char* detail,
    const char* action) {
    app->state = state;
    Widget* panel = app->panel;
    widget_reset(panel);
    widget_add_icon_element(panel, 12, 9, &I_Skull_10x10);
    widget_add_string_element(panel, 29, 14, AlignLeft, AlignCenter, FontPrimary, title);
    widget_add_text_box_element(panel, 1, 26, 126, 20, AlignCenter, AlignCenter, detail, true);
    if(action) {
        widget_add_button_element(panel, GuiButtonTypeCenter, action, button_callback, app);
    }
    view_dispatcher_switch_to_view(app->dispatcher, ViewPanel);
}

static void draw_capture(RapidApp* app, const char* status) {
    const RapidBatch* batch = &app->batch;
    if(!status) {
        if(app->cooling) {
            status = "Release remote key";
        } else if(batch->slots[batch->step].type != RapidEmpty) {
            status = "Press key to replace";
        } else {
            status = "Waiting for IR...";
        }
    }
    RapidCaptureModel* capture = view_get_model(app->capture);
    capture->preset = batch->preset;
    capture->step = batch->step;
    capture->learned = rapid_batch_count(batch);
    capture->status = status;
    for(size_t i = 0; i < batch->preset->count; ++i) {
        capture->recorded[i] = batch->slots[i].type != RapidEmpty;
    }
    view_commit_model(app->capture, true);
}

static void start_capture(RapidApp* app) {
    app->rx = rapid_rx_start();
    if(!app->rx) {
        show_message(app, StateRetry, "IR is busy", "Stop other IR use", "Retry");
        return;
    }
    app->state = StateCapture;
    app->cooling = false;
    draw_capture(app, NULL);
    view_dispatcher_switch_to_view(app->dispatcher, ViewCapture);
}

static void show_name(RapidApp* app) {
    app->state = StateName;
    snprintf(
        app->header,
        sizeof(app->header),
        "Save %u keys as .ir",
        (unsigned)rapid_batch_count(&app->batch));
    text_input_reset(app->input);
    text_input_set_header_text(app->input, app->header);
    text_input_set_validator(app->input, name_validator, NULL);
    text_input_set_result_callback(
        app->input, name_callback, app, app->name, sizeof(app->name), true);
    view_dispatcher_switch_to_view(app->dispatcher, ViewName);
}

static void finish_capture(RapidApp* app) {
    if(rapid_batch_count(&app->batch) == 0) {
        draw_capture(app, "No signals to save");
        return;
    }
    rapid_rx_stop(app->rx);
    app->rx = NULL;
    rapid_file_suggest(app->storage, app->batch.preset, app->name);
    show_name(app);
}

static void advance(RapidApp* app) {
    if(app->batch.step + 1 < app->batch.preset->count) {
        ++app->batch.step;
        draw_capture(app, NULL);
    } else {
        // Keep the last index valid if Back returns from the filename screen.
        if(!rapid_batch_count(&app->batch)) app->batch.step = 0;
        finish_capture(app);
    }
}

static void capture_tick(void* context) {
    RapidApp* app = context;
    if(app->state != StateCapture) return;
    RapidSignal* slot = &app->batch.slots[app->batch.step];
    RapidRxStatus status = rapid_rx_poll(app->rx, slot);
    if(status == RapidRxCaptured) {
        notification_message(app->notifications, &capture_feedback);
        notification_message(app->notifications, &sequence_blink_green_10);
        app->cooling = true;
        advance(app);
    } else if(status == RapidRxLowMemory) {
        notification_message(app->notifications, &sequence_error);
        rapid_rx_stop(app->rx);
        app->rx = NULL;
        if(rapid_batch_count(&app->batch)) {
            show_message(app, StateFull, "Low memory", "Save learned keys", "Save");
        } else {
            show_message(app, StateRetry, "Low memory", "RAW signal too large", "Retry");
        }
    } else if(app->cooling != (status == RapidRxCooldown)) {
        app->cooling = status == RapidRxCooldown;
        draw_capture(app, NULL);
    }
}

static void save_batch(RapidApp* app) {
    show_message(app, StateName, "Saving...", "Writing to microSD", NULL);
    RapidFileResult result = rapid_file_save(app->storage, &app->batch, app->name);
    if(result == RapidFileSaved) {
        char filename[RAPID_NAME_SIZE + 3];
        snprintf(filename, sizeof(filename), "%s.ir", app->name);
        notification_message(app->notifications, &sequence_success);
        show_message(app, StateSaved, "Remote saved", filename, "Menu");
        rapid_batch_clear(&app->batch);
    } else {
        notification_message(app->notifications, &sequence_error);
        if(result == RapidFileExists) {
            show_message(app, StateSaveError, "File exists", "Choose another name", "Rename");
        } else {
            show_message(app, StateSaveError, "Save failed", "Check microSD card", "Retry");
        }
    }
}

static bool handle_event(void* context, uint32_t event) {
    RapidApp* app = context;
    RapidBatch* batch = &app->batch;
    switch(app->state) {
    case StateMenu:
        if(event >= EventPresetBase && event - EventPresetBase < rapid_preset_count) {
            batch->preset = &rapid_presets[event - EventPresetBase];
            start_capture(app);
        }
        break;
    case StateCapture:
        if(event == EventPrev && batch->step > 0) {
            rapid_rx_discard_pending(app->rx);
            --batch->step;
            draw_capture(app, NULL);
        } else if(event == EventSkip) {
            rapid_rx_discard_pending(app->rx);
            rapid_signal_clear(&batch->slots[batch->step]);
            advance(app);
        } else if(event == EventConfirm) {
            // Include a frame already delivered between the last tick and OK.
            capture_tick(app);
            if(app->state == StateCapture) finish_capture(app);
        }
        break;
    case StateName:
        if(event == EventWrite) save_batch(app);
        break;
    case StateSaveError:
        if(event == EventConfirm) show_name(app);
        break;
    case StateRetry:
        if(event == EventConfirm) start_capture(app);
        break;
    case StateFull:
        if(event == EventConfirm) finish_capture(app);
        break;
    case StateSaved:
        if(event == EventConfirm) show_menu(app);
        break;
    }
    return true;
}

static bool handle_back(void* context) {
    RapidApp* app = context;
    if(app->state == StateMenu) return false;
    if(app->state == StateName || app->state == StateSaveError || app->state == StateFull) {
        start_capture(app);
    } else {
        show_menu(app);
    }
    return true;
}

int32_t ir_rapid_clone_app(void* context) {
    UNUSED(context);
    RapidApp* app = calloc(1, sizeof(RapidApp));
    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->dispatcher = view_dispatcher_alloc();
    app->menu = view_alloc();
    view_allocate_model(app->menu, ViewModelTypeLocking, sizeof(RapidMenuModel));
    view_set_context(app->menu, app);
    view_set_draw_callback(app->menu, rapid_menu_draw);
    view_set_input_callback(app->menu, menu_input);
    app->capture = view_alloc();
    view_allocate_model(app->capture, ViewModelTypeLocking, sizeof(RapidCaptureModel));
    view_set_context(app->capture, app);
    view_set_draw_callback(app->capture, rapid_capture_draw);
    view_set_input_callback(app->capture, capture_input);
    app->panel = widget_alloc();
    app->input = text_input_alloc();

    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, handle_event);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, handle_back);
    view_dispatcher_set_tick_event_callback(app->dispatcher, capture_tick, furi_ms_to_ticks(40));
    view_dispatcher_add_view(app->dispatcher, ViewMenu, app->menu);
    view_dispatcher_add_view(app->dispatcher, ViewCapture, app->capture);
    view_dispatcher_add_view(app->dispatcher, ViewPanel, widget_get_view(app->panel));
    view_dispatcher_add_view(app->dispatcher, ViewName, text_input_get_view(app->input));
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    show_menu(app);
    view_dispatcher_run(app->dispatcher);

    rapid_rx_stop(app->rx);
    rapid_batch_clear(&app->batch);
    view_dispatcher_remove_view(app->dispatcher, ViewMenu);
    view_dispatcher_remove_view(app->dispatcher, ViewCapture);
    view_dispatcher_remove_view(app->dispatcher, ViewPanel);
    view_dispatcher_remove_view(app->dispatcher, ViewName);
    text_input_free(app->input);
    widget_free(app->panel);
    view_free(app->capture);
    view_free(app->menu);
    view_dispatcher_free(app->dispatcher);
    // Drain pending notifications before the loader unloads capture_feedback.
    notification_message_block(app->notifications, &sequence_empty);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
