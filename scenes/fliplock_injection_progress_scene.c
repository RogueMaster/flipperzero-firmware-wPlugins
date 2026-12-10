#include "fliplock_injection_progress_scene.h"

void hid_type_string(const char* str) {
    for(size_t i = 0; str[i] != '\0'; i++) {
        uint16_t keycode = HID_ASCII_TO_KEY(str[i]);

        // Unsupported characters are skipped rather than emitted as an unmapped HID key.
        if(keycode != HID_KEYBOARD_NONE) {
            furi_hal_hid_kb_press(keycode);
            furi_delay_ms(
                FLIPLOCK_CHARACTER_ENTRY_DELAY_MS); // Short delay to ensure the key press is registered
            furi_hal_hid_kb_release(keycode);
            furi_delay_ms(
                FLIPLOCK_CHARACTER_ENTRY_DELAY_MS); // Short delay to ensure the key release is registered
        }
    }
}

void fliplock_injection_progress_on_enter(void* context) {
    App* app = context;

    view_dispatcher_switch_to_view(
        app->view_dispatcher, FlipLockModules_Loading);

    FURI_LOG_D(
        FLIPLOCK_INJECTION_PROGRESS_FLAG, "Entered Injection progress");

    app->usb_prev_mode = furi_hal_usb_get_config();
    // Switching to HID while injection is active requires the previous interface to be restored on exit.
    furi_hal_usb_unlock();
    furi_check(furi_hal_usb_set_config(&usb_hid, NULL) == true);

    notification_message(app->notifier, &sequence_blink_start_green);

    while(!furi_hal_hid_is_connected()) {
        furi_delay_ms(1000);
    }

    FURI_LOG_D(
        FLIPLOCK_INJECTION_PROGRESS_FLAG, "USB injection mode connected");

    if(app->inject_buffer_size == 2) {
        hid_type_string(app->inject_buffer[0]);
        // Two-field injection follows a username/TAB/password/ENTER sequence.
        furi_hal_hid_kb_press(HID_KEYBOARD_TAB);
        furi_delay_ms(FLIPLOCK_CHARACTER_ENTRY_DELAY_MS);
        furi_hal_hid_kb_release(HID_KEYBOARD_TAB);
        furi_delay_ms(FLIPLOCK_CHARACTER_ENTRY_DELAY_MS);
        hid_type_string(app->inject_buffer[1]);
        furi_hal_hid_kb_press(HID_KEYBOARD_RETURN);
        furi_delay_ms(FLIPLOCK_CHARACTER_ENTRY_DELAY_MS);
        furi_hal_hid_kb_release(HID_KEYBOARD_RETURN);
        furi_delay_ms(FLIPLOCK_CHARACTER_ENTRY_DELAY_MS);
    } else if(app->inject_buffer_size == 1) {
        hid_type_string(app->inject_buffer[0]);
    }

    scene_manager_handle_custom_event(
        app->scene_manager,
        FlipLockInjectionProgressEventInjectionComplete);
}

bool fliplock_injection_progress_on_event(
    void* context,
    SceneManagerEvent event) {
    App* app = context;
    bool consumed = true;

    switch(event.type) {
    case SceneManagerEventTypeBack:
        consumed = true;
        break;
    case SceneManagerEventTypeCustom:
        switch(event.event) {
        case FlipLockInjectionProgressEventInjectionComplete:
            scene_manager_next_scene(
                app->scene_manager, FlipLockScene_InjectionComplete);
            consumed = true;
            break;
        default:
            break;
        }
        break;
    default:
        break;
    }

    return consumed;
}

void fliplock_injection_progress_on_exit(void* context) {
    App* app = context;

    if(!app->inject_buffer) {
        app->inject_buffer_size = 0;
        return;
    }

    for(size_t i = 0; i < app->inject_buffer_size; i++) {
        free(app->inject_buffer[i]);
    }

    free(app->inject_buffer);
    app->inject_buffer = NULL;

    app->inject_buffer_size = 0;
    if(app->current_password_label) {
        free(app->current_password_label);
        app->current_password_label = NULL;
    }

    furi_hal_usb_set_config(app->usb_prev_mode, NULL);
    notification_message(app->notifier, &sequence_blink_stop);
}
