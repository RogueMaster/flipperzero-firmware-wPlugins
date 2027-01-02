// Control a computer with any TV remote: IR in, USB media keys out.
// Requested in https://github.com/flipperdevices/flipperzero-firmware/discussions/4408

#include <furi.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_hid.h>
#include <gui/gui.h>
#include <infrared.h>
#include <infrared_worker.h>
#include <input/input.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>

#include "hold.h"
#include "raw_hash.h"

#define SAVE_PATH    APP_DATA_PATH("buttons.bin")
#define SAVE_MAGIC   0x54
#define SAVE_VERSION 1
#define VISIBLE_ROWS 4

// Button.protocol for remotes the firmware cannot decode, command then holds the raw_hash
#define PROTOCOL_RAW (-2)

typedef struct {
    const char* name;
    uint16_t code;
    bool consumer; // media key, otherwise a normal keyboard key
    bool repeatable;
} Action;

// The save file stores one entry per row: bump SAVE_VERSION when this table changes
static const Action actions[] = {
    {"Play / Pause", HID_CONSUMER_PLAY_PAUSE, true, false},
    {"Stop", HID_CONSUMER_STOP, true, false},
    {"Next track", HID_CONSUMER_SCAN_NEXT_TRACK, true, false},
    {"Previous track", HID_CONSUMER_SCAN_PREVIOUS_TRACK, true, false},
    {"Volume +", HID_CONSUMER_VOLUME_INCREMENT, true, true},
    {"Volume -", HID_CONSUMER_VOLUME_DECREMENT, true, true},
    {"Mute", HID_CONSUMER_MUTE, true, false},
    {"Left arrow", HID_KEYBOARD_LEFT_ARROW, false, true},
    {"Right arrow", HID_KEYBOARD_RIGHT_ARROW, false, true},
    {"Space", HID_KEYBOARD_SPACEBAR, false, false},
    {"Fullscreen (F)", HID_KEYBOARD_F, false, false},
};
#define ACTION_COUNT ((int)COUNT_OF(actions))

typedef struct {
    int32_t protocol; // InfraredProtocolUnknown = not assigned, or PROTOCOL_RAW
    uint32_t address;
    uint32_t command;
} Button;

typedef struct {
    Button buttons[COUNT_OF(actions)];
    int selected;
    bool learning;
    uint32_t raw_candidate; // unknown signal waiting for a second, identical press
    const char* message; // shown instead of the USB status
} App;

typedef struct {
    bool is_ir;
    InputEvent input;
    Button button; // a raw button with command 0 is too short to use
    bool repeat;
} Event;

static void draw_callback(Canvas* canvas, void* ctx) {
    const App* app = ctx;
    int selected = app->selected;

    canvas_set_font(canvas, FontPrimary);
    if(app->learning) {
        canvas_draw_str_aligned(canvas, 64, 10, AlignCenter, AlignCenter, actions[selected].name);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, 64, 30, AlignCenter, AlignCenter, "Point remote at Flipper");
        canvas_draw_str_aligned(canvas, 64, 41, AlignCenter, AlignCenter, "and press a button");
        canvas_draw_str_aligned(
            canvas,
            64,
            57,
            AlignCenter,
            AlignCenter,
            app->message ? app->message : "Back = cancel");
        return;
    }

    canvas_draw_str(canvas, 2, 10, "TV Remote");
    canvas_set_font(canvas, FontSecondary);
    const char* status = app->message                ? app->message :
                         furi_hal_hid_is_connected() ? "USB OK" :
                                                       "No USB";
    canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, status);

    int top = CLAMP(selected - 1, ACTION_COUNT - VISIBLE_ROWS, 0);
    for(int row = 0; row < VISIBLE_ROWS; row++) {
        int i = top + row;
        int y = 13 + row * 10;
        if(i == selected) {
            canvas_draw_box(canvas, 0, y, 128, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 3, y + 8, actions[i].name);
        canvas_draw_str_aligned(
            canvas,
            125,
            y + 8,
            AlignRight,
            AlignBottom,
            app->buttons[i].protocol == InfraredProtocolUnknown ? "-" : "set");
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "OK = learn   Left = clear");
}

static void input_callback(InputEvent* input, void* ctx) {
    Event event = {.is_ir = false, .input = *input};
    furi_message_queue_put(ctx, &event, FuriWaitForever);
}

static void ir_callback(void* ctx, InfraredWorkerSignal* signal) {
    Event event = {.is_ir = true};
    if(infrared_worker_signal_is_decoded(signal)) {
        const InfraredMessage* ir = infrared_worker_get_decoded_signal(signal);
        event.button = (Button){ir->protocol, ir->address, ir->command};
        event.repeat = ir->repeat;
    } else {
        // shortcut: raw signals arrive on release, so holding volume gives one step per press
        const uint32_t* timings;
        size_t count;
        infrared_worker_get_raw_signal(signal, &timings, &count);
        event.button = (Button){PROTOCOL_RAW, 0, raw_hash(timings, count)};
    }
    furi_message_queue_put(ctx, &event, 0); // a full queue only loses a repeat
}

static int find_button(const App* app, const Button* wanted) {
    for(int i = 0; i < ACTION_COUNT; i++) {
        const Button* b = &app->buttons[i];
        if(b->protocol == wanted->protocol && b->address == wanted->address &&
           b->command == wanted->command)
            return i;
    }
    return -1;
}

static void save(App* app) {
    bool ok =
        saved_struct_save(SAVE_PATH, app->buttons, sizeof(app->buttons), SAVE_MAGIC, SAVE_VERSION);
    app->message = ok ? "Saved" : "Save failed";
}

static void send_key(const Action* action) {
    if(action->consumer) {
        furi_hal_hid_consumer_key_press(action->code);
        furi_delay_ms(10);
        furi_hal_hid_consumer_key_release(action->code);
    } else {
        furi_hal_hid_kb_press(action->code);
        furi_delay_ms(10);
        furi_hal_hid_kb_release(action->code);
    }
}

static void handle_ir(App* app, Hold* hold, const Event* event) {
    bool raw = event->button.protocol == PROTOCOL_RAW;
    if(raw && event->button.command == 0) {
        if(app->learning) app->message = "Too weak, move closer";
        return;
    }

    int key = find_button(app, &event->button);
    if(app->learning) {
        if(raw && event->button.command != app->raw_candidate) {
            app->raw_candidate = event->button.command;
            app->message = "Press the same button again";
            return;
        }
        if(key >= 0) app->buttons[key].protocol = InfraredProtocolUnknown; // one action per button
        app->buttons[app->selected] = event->button;
        app->learning = false;
        save(app);
        // The rest of this press must not trigger the new action
        *hold = (Hold){.key = app->selected, .first = furi_get_tick(), .last = furi_get_tick()};
        return;
    }

    if(key < 0) return;
    if(hold_should_send(hold, key, event->repeat, actions[key].repeatable, furi_get_tick())) {
        app->selected = key;
        app->message = NULL;
        send_key(&actions[key]);
    }
}

// Returns false when the app should close
static bool handle_input(App* app, const InputEvent* input) {
    if(input->type != InputTypeShort && input->type != InputTypeRepeat) return true;

    if(input->key == InputKeyBack) {
        if(!app->learning) return false;
        app->learning = false;
        app->message = NULL;
        return true;
    }
    if(app->learning) return true;

    app->message = NULL;
    if(input->key == InputKeyUp) {
        app->selected = (app->selected + ACTION_COUNT - 1) % ACTION_COUNT;
    } else if(input->key == InputKeyDown) {
        app->selected = (app->selected + 1) % ACTION_COUNT;
    } else if(input->key == InputKeyOk) {
        app->learning = true;
        app->raw_candidate = 0;
    } else if(
        input->key == InputKeyLeft &&
        app->buttons[app->selected].protocol != InfraredProtocolUnknown) {
        app->buttons[app->selected].protocol = InfraredProtocolUnknown;
        save(app);
    }
    return true;
}

int32_t tv_remote_pc_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    if(!saved_struct_load(
           SAVE_PATH, app->buttons, sizeof(app->buttons), SAVE_MAGIC, SAVE_VERSION)) {
        for(int i = 0; i < ACTION_COUNT; i++)
            app->buttons[i].protocol = InfraredProtocolUnknown;
    }

    FuriMessageQueue* queue = furi_message_queue_alloc(16, sizeof(Event));
    Gui* gui = furi_record_open(RECORD_GUI);
    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, draw_callback, app);
    view_port_input_callback_set(view_port, input_callback, queue);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    FuriHalUsbInterface* previous_usb = furi_hal_usb_get_config();
    furi_hal_usb_unlock();
    furi_check(furi_hal_usb_set_config(&usb_hid, NULL));

    InfraredWorker* worker = infrared_worker_alloc();
    infrared_worker_rx_enable_blink_on_receiving(worker, true);
    infrared_worker_rx_set_received_signal_callback(worker, ir_callback, queue);
    infrared_worker_rx_start(worker);

    Hold hold = {.key = -1};
    Event event;
    bool running = true;
    while(running) {
        // The timeout keeps the USB status on screen current
        if(furi_message_queue_get(queue, &event, furi_ms_to_ticks(500)) == FuriStatusOk) {
            if(event.is_ir) {
                handle_ir(app, &hold, &event);
            } else {
                running = handle_input(app, &event.input);
            }
        }
        view_port_update(view_port);
    }

    infrared_worker_rx_stop(worker);
    infrared_worker_free(worker);
    furi_hal_hid_kb_release_all();
    furi_hal_hid_consumer_key_release_all();
    furi_hal_usb_set_config(previous_usb, NULL);

    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(queue);
    free(app);
    return 0;
}
