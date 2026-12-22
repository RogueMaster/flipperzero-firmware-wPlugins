// Ring My Phone: find YOUR OWN phone, already paired, by playing its music at full volume.
// The Flipper acts as a Bluetooth media remote, like the stock "Remote" app.
#include <furi.h>
#include <furi_hal_bt.h>
#include <furi_hal_usb_hid.h>
#include <extra_profiles/hid_profile.h>
#include <bt/bt_service/bt.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#define KEYS_PATH      APP_DATA_PATH(".ring_my_phone.keys")
#define LANG_PATH      APP_DATA_PATH("french")
#define VOLUME_STEPS   16 // from silent to maximum on an iPhone
#define VOLUME_RESTORE 8 // steps down when stopped
#define KEY_HOLD_MS    60
#define KEY_GAP_MS     60

typedef struct {
    const char* title;
    const char* searching;
    const char* in_range;
    const char* sending;
    const char* listen;
    const char* forget_question;
    const char* ring;
    const char* stop;
    const char* forget;
    const char* other_language;
} Strings;

static const Strings strings_en = {
    .title = "Ring My Phone",
    .searching =
        "Looking for your phone...\nFirst time: pair \"Ring ...\"\nin its Bluetooth settings",
    .in_range = "Phone in range",
    .sending = "Sending...",
    .listen = "Listen!\nUp / Down: volume",
    .forget_question = "Forget the paired phone?\nBack: no",
    .ring = "Ring",
    .stop = "Stop",
    .forget = "Forget",
    .other_language = "FR",
};

static const Strings strings_fr = {
    .title = "Ring My Phone",
    .searching =
        "Recherche du telephone...\n1re fois : jumeler \"Ring ...\"\ndans ses reglages Bluetooth",
    .in_range = "Telephone a portee",
    .sending = "Envoi en cours...",
    .listen = "Ecoutez bien !\nHaut / Bas : volume",
    .forget_question = "Oublier le telephone ?\nRetour : non",
    .ring = "Sonner",
    .stop = "Stop",
    .forget = "Oublier",
    .other_language = "EN",
};

typedef enum {
    EventInput,
    EventBt,
} EventType;

typedef struct {
    EventType type;
    InputEvent input;
} Event;

typedef struct {
    FuriMessageQueue* queue;
    ViewPort* view_port;
    NotificationApp* notifications;
    Bt* bt;
    FuriHalBleProfileBase* profile;
    volatile bool link; // written by the Bluetooth service
    bool connected;
    volatile bool ringing;
    volatile bool busy;
    volatile bool confirm_forget;
    volatile bool french;
} App;

static void draw_callback(Canvas* canvas, void* context) {
    App* app = context;
    const Strings* str = app->french ? &strings_fr : &strings_en;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, str->title);
    canvas_set_font(canvas, FontSecondary);

    if(app->confirm_forget) {
        elements_multiline_text_aligned(
            canvas, 64, 32, AlignCenter, AlignCenter, str->forget_question);
        elements_button_center(canvas, str->forget);
    } else if(!app->connected) {
        elements_multiline_text_aligned(canvas, 64, 31, AlignCenter, AlignCenter, str->searching);
        elements_button_right(canvas, str->other_language);
    } else if(app->busy) {
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, str->sending);
    } else if(app->ringing) {
        elements_multiline_text_aligned(canvas, 64, 32, AlignCenter, AlignCenter, str->listen);
        elements_button_center(canvas, str->stop);
    } else {
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, str->in_range);
        elements_button_center(canvas, str->ring);
        elements_button_right(canvas, str->other_language);
    }
}

static void input_callback(InputEvent* input, void* context) {
    App* app = context;
    Event event = {.type = EventInput, .input = *input};
    furi_message_queue_put(app->queue, &event, 0);
}

static void bt_callback(BtStatus status, void* context) {
    App* app = context;
    // Never block the Bluetooth service: the state is read from app->link
    app->link = (status == BtStatusConnected);
    Event event = {.type = EventBt};
    furi_message_queue_put(app->queue, &event, 0);
}

static void press(App* app, uint16_t key) {
    ble_profile_hid_consumer_key_press(app->profile, key);
    furi_delay_ms(KEY_HOLD_MS);
    ble_profile_hid_consumer_key_release(app->profile, key);
    furi_delay_ms(KEY_GAP_MS);
}

static void set_busy(App* app, bool busy) {
    app->busy = busy;
    view_port_update(app->view_port);
}

static void ring_start(App* app) {
    set_busy(app, true);
    for(size_t i = 0; i < VOLUME_STEPS; i++) {
        press(app, HID_CONSUMER_VOLUME_INCREMENT);
    }
    press(app, HID_CONSUMER_PLAY_PAUSE);
    app->ringing = true;
    set_busy(app, false);
    notification_message(app->notifications, &sequence_single_vibro);
}

static void ring_stop(App* app) {
    set_busy(app, true);
    press(app, HID_CONSUMER_PLAY_PAUSE);
    for(size_t i = 0; i < VOLUME_RESTORE; i++) {
        press(app, HID_CONSUMER_VOLUME_DECREMENT);
    }
    app->ringing = false;
    set_busy(app, false);
}

// The language choice is an empty marker file in the app's own data folder
static bool language_load(void) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool french = storage_file_exists(storage, LANG_PATH);
    furi_record_close(RECORD_STORAGE);
    return french;
}

static void language_toggle(App* app) {
    app->french = !app->french;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    if(app->french) {
        File* file = storage_file_alloc(storage);
        storage_file_open(file, LANG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
        storage_file_close(file);
        storage_file_free(file);
    } else {
        storage_simply_remove(storage, LANG_PATH);
    }
    furi_record_close(RECORD_STORAGE);
}

static void forget(App* app) {
    bt_disconnect(app->bt);
    furi_delay_ms(200);
    furi_hal_bt_stop_advertising();
    bt_forget_bonded_devices(app->bt);
    furi_hal_bt_start_advertising();
}

// Returns false to quit
static bool handle_input(App* app, const InputEvent* input) {
    if(input->type == InputTypeLong && input->key == InputKeyLeft && !app->ringing) {
        app->confirm_forget = true;
        return true;
    }
    if(input->type != InputTypeShort) return true;

    if(app->confirm_forget) {
        if(input->key == InputKeyOk) {
            forget(app);
            app->confirm_forget = false;
        } else if(input->key == InputKeyBack) {
            app->confirm_forget = false;
        }
        return true;
    }

    if(input->key == InputKeyBack) {
        if(app->connected && app->ringing) ring_stop(app);
        return false;
    }
    if(input->key == InputKeyRight && !app->ringing) {
        language_toggle(app);
        return true;
    }
    if(!app->connected) return true;

    if(input->key == InputKeyOk) {
        if(app->ringing) {
            ring_stop(app);
        } else {
            ring_start(app);
        }
    } else if(input->key == InputKeyUp) {
        press(app, HID_CONSUMER_VOLUME_INCREMENT);
    } else if(input->key == InputKeyDown) {
        press(app, HID_CONSUMER_VOLUME_DECREMENT);
    }
    return true;
}

int32_t ring_my_phone_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    app->queue = furi_message_queue_alloc(16, sizeof(Event));
    app->french = language_load();
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->bt = furi_record_open(RECORD_BT);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, app->view_port, GuiLayerFullscreen);

    // Media remote profile with its own name, address and keys, separate from the "Remote" app
    bt_disconnect(app->bt);
    furi_delay_ms(200);
    bt_keys_storage_set_storage_path(app->bt, KEYS_PATH);
    BleProfileHidParams params = {
        .device_name_prefix = "Ring",
        .mac_xor = 0x0152,
    };
    app->profile = bt_profile_start(app->bt, ble_profile_hid, &params);
    furi_check(app->profile);
    bt_set_status_changed_callback(app->bt, bt_callback, app);
    furi_hal_bt_start_advertising();

    Event event;
    bool running = true;
    while(running) {
        if(furi_message_queue_get(app->queue, &event, FuriWaitForever) != FuriStatusOk) continue;
        app->connected = app->link;
        if(!app->connected) app->ringing = false;
        if(event.type == EventInput) running = handle_input(app, &event.input);
        view_port_update(app->view_port);
    }

    // Restore normal Bluetooth for the Flipper mobile app
    bt_set_status_changed_callback(app->bt, NULL, NULL);
    bt_disconnect(app->bt);
    furi_delay_ms(200);
    bt_keys_storage_set_default_path(app->bt);
    furi_check(bt_profile_restore_default(app->bt));

    gui_remove_view_port(gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_BT);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
