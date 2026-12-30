#include "keyboard.h"
#include "channels.h"

#include <gui/modules/text_input.h>
#include <gui/view_holder.h>

typedef enum {
    KeyboardIdle,
    KeyboardSaved,
    KeyboardCancelled
} KeyboardResult;

struct Keyboard {
    const App* app;
    TextInput* input;
    ViewHolder* holder;
    volatile KeyboardResult result; /* set by the GUI thread */
    char name[MESH_CHANNEL_MAX - 1]; /* the '#' is added later */
};

/* The callbacks run on the GUI thread. The channel list does not change while typing. */

static bool validate(const char* text, FuriString* error, void* context) {
    Keyboard* keyboard = context;
    char name[sizeof(keyboard->name)];
    strlcpy(name, text, sizeof(name));
    channels_clean_typed(name);
    if(!channels_has(keyboard->app, name)) return true;
    furi_string_set_str(error, "Already in\nyour list");
    return false;
}

static void saved(void* context) {
    Keyboard* keyboard = context;
    keyboard->result = KeyboardSaved;
}

static void cancelled(void* context) {
    Keyboard* keyboard = context;
    if(keyboard->result == KeyboardIdle) keyboard->result = KeyboardCancelled;
}

Keyboard* keyboard_alloc(const App* app, Gui* gui) {
    Keyboard* keyboard = malloc(sizeof(Keyboard));
    memset(keyboard, 0, sizeof(Keyboard));
    keyboard->app = app;
    keyboard->input = text_input_alloc();
    keyboard->holder = view_holder_alloc();
    view_holder_set_back_callback(keyboard->holder, cancelled, keyboard);
    view_holder_attach_to_gui(keyboard->holder, gui);
    return keyboard;
}

void keyboard_free(Keyboard* keyboard) {
    view_holder_set_view(keyboard->holder, NULL);
    view_holder_free(keyboard->holder);
    text_input_free(keyboard->input);
    free(keyboard);
}

void keyboard_open(Keyboard* keyboard) {
    keyboard->result = KeyboardIdle;
    keyboard->name[0] = 0;
    text_input_reset(keyboard->input);
    text_input_set_header_text(keyboard->input, "Channel name (_ gives -)");
    text_input_set_validator(keyboard->input, validate, keyboard);
    text_input_set_result_callback(
        keyboard->input, saved, keyboard, keyboard->name, sizeof(keyboard->name), false);
    view_holder_set_view(keyboard->holder, text_input_get_view(keyboard->input));
    view_holder_send_to_front(keyboard->holder);
}

bool keyboard_finished(const Keyboard* keyboard) {
    return keyboard->result != KeyboardIdle;
}

const char* keyboard_close(Keyboard* keyboard) {
    bool ok = keyboard->result == KeyboardSaved;
    view_holder_set_view(keyboard->holder, NULL); /* the GUI thread no longer writes the name */
    keyboard->result = KeyboardIdle;
    channels_clean_typed(keyboard->name);
    return ok ? keyboard->name : NULL;
}
