/* Which devices are shown and saved: all, one home or one device, without the blocked ones.
 * Also the names, and the menu of a device. */
#include "app.h"

#include <notification/notification_messages.h>

bool is_blocked(const App* app, uint32_t id) {
    return netatmo_is_blocked(app->blocked, BLOCK_MAX, id);
}

/* Everything else is neither shown nor saved. */
bool is_shown(const App* app, uint32_t id) {
    return netatmo_is_chosen(app->only, id) && !is_blocked(app, id);
}

/* Show and save only this home or device, 0 = all.  False if saving the setting failed. */
bool only_set(App* app, uint32_t id) {
    app->only = id;
    for(uint8_t i = app->sensor_count; i > 0; --i) {
        const uint32_t other = app->sensors[i - 1]->data.id;
        if(!is_shown(app, other)) remove_device(app, other);
    }
    refresh_view(app->view_main);
    return config_save(app);
}

/* Replaces one entry and saves the list: (0, id) blocks a device, (id, 0) unblocks it. */
static bool blocklist_replace(App* app, uint32_t from, uint32_t to) {
    for(uint8_t i = 0; i < BLOCK_MAX; ++i) {
        if(app->blocked[i] != from) continue;
        app->blocked[i] = to;
        return blocklist_save(app);
    }
    return false; /* full */
}

/* --- Names --- */

/* NULL without one.  Other threads than that of the app must hold app->mutex. */
const char* device_name(const App* app, uint32_t id) {
    for(uint8_t i = 0; i < NAME_MAX_COUNT; ++i) {
        if(id && app->names[i].id == id) return app->names[i].name;
    }
    return NULL;
}

/* Name of a device, or its ID.  The same rule for the mutex. */
void format_device(const App* app, uint32_t id, char* out, size_t size) {
    const char* name = device_name(app, id);
    if(name) {
        snprintf(out, size, "%s", name);
    } else {
        snprintf(out, size, "%08lX", (unsigned long)id);
    }
}

/* Name of what app->only can be, with the same rule for the mutex: "All", "Home 5A" with the
 * station's byte of the IDs, or a device */
void format_target(const App* app, uint32_t id, char* out, size_t size) {
    if(!id) {
        snprintf(out, size, "All");
    } else if(id == netatmo_home(id) && !device_name(app, id)) {
        snprintf(out, size, "Home %02X", (unsigned)(id >> 16 & 0xFF));
    } else {
        format_device(app, id, out, size);
    }
}

/* For Config: the start of the name or the last six digits, as no more fits between the
 * arrows. */
void format_device_short(const App* app, uint32_t id, char* out, size_t size) {
    const char* name = device_name(app, id);
    if(name) {
        snprintf(out, size, "%.7s", name);
    } else {
        snprintf(out, size, "%06lX", (unsigned long)(id & 0xFFFFFF));
    }
}

/* An empty name deletes it.  False if there are too many names or saving failed. */
static bool name_store(App* app, uint32_t id, const char* name) {
    NetatmoName* entry = NULL;
    for(uint8_t i = 0; i < NAME_MAX_COUNT; ++i) {
        if(app->names[i].id == id) {
            entry = &app->names[i];
            break;
        }
        if(!entry && !app->names[i].id) entry = &app->names[i]; /* free */
    }
    if(!entry) return false;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    netatmo_name_copy(name, entry->name);
    entry->id = entry->name[0] ? id : 0;
    furi_mutex_release(app->mutex);
    return names_save(app);
}

static void name_entered(void* context) {
    App* app = context;
    bool ok = name_store(app, app->device_id, app->name_text);
    show_result(app, ok);
    refresh_view(app->view_detail);
    view_dispatcher_switch_to_view(app->dispatcher, ViewIdDetail);
}

static void name_open(App* app) {
    const char* name = device_name(app, app->device_id);
    snprintf(app->name_text, sizeof(app->name_text), "%s", name ? name : "");
    snprintf(
        app->name_header, sizeof(app->name_header), "Name of %08lX", (unsigned long)app->device_id);
    text_input_reset(app->name_input);
    text_input_set_header_text(app->name_input, app->name_header);
    text_input_set_result_callback(
        app->name_input, name_entered, app, app->name_text, sizeof(app->name_text), false);
    view_dispatcher_switch_to_view(app->dispatcher, ViewIdName);
}

/* --- Questions --- */

static void ask_result(DialogExResult result, void* context) {
    App* app = context;
    if(result == DialogExResultCenter) return;
    bool yes = result == DialogExResultRight;
    uint32_t view = ViewIdMain;
    switch(app->ask) {
    case AskQuit:
        if(yes) view_dispatcher_stop(app->dispatcher);
        break;
    case AskClearList:
        if(yes) clear_sensors(app);
        break;
    case AskBlock:
        if(yes) {
            bool ok = blocklist_replace(app, 0, app->device_id);
            if(is_blocked(app, app->device_id)) remove_device(app, app->device_id);
            show_result(app, ok);
        } else {
            view = ViewIdDevice;
        }
        break;
    case AskUnblock:
        if(yes) {
            bool ok = blocklist_replace(app, app->device_id, 0);
            show_result(app, ok);
            config_open(app, 0);
            return;
        }
        view = ViewIdConfig;
        break;
    }
    refresh_view(app->view_main);
    view_dispatcher_switch_to_view(app->dispatcher, view);
}

void ask_open(App* app, Ask ask) {
    static const struct {
        const char* header;
        const char* text;
        const char* no;
        const char* yes;
        ViewNavigationCallback back;
    } asks[] = {
        [AskQuit] =
            {"Close the app?",
             "It only records readings\nwhile it is open.",
             "Stay",
             "Close",
             back_to_main},
        [AskClearList] =
            {"Clear the list?",
             "It fills again with the next\nsignals. Saved data stays.",
             "Cancel",
             "Clear",
             back_to_main},
        [AskBlock] =
            {"Block %s?",
             "Never shown or saved again,\nuntil unblocked in Config.",
             "Cancel",
             "Block",
             back_to_device},
        [AskUnblock] =
            {"Unblock %s?",
             "It returns with its next\nsignals.",
             "Cancel",
             "Unblock",
             back_to_config},
    };
    app->ask = ask;
    char device[NETATMO_NAME_SIZE];
    format_device(app, app->device_id, device, sizeof(device));
    snprintf(app->question_header, sizeof(app->question_header), asks[ask].header, device);
    const bool hidden = ask == AskUnblock && !netatmo_is_chosen(app->only, app->device_id);
    snprintf(
        app->question_text,
        sizeof(app->question_text),
        "%s",
        hidden ? "Still hidden by \"Devices\"\nin Config." : asks[ask].text);
    question_set(app, asks[ask].no, asks[ask].yes, ask_result, asks[ask].back);
    question_open(app);
}

/* --- Menu of the device of the detail page --- */

TextInput* name_input_alloc(void) {
    TextInput* input = text_input_alloc();
    view_set_previous_callback(text_input_get_view(input), back_to_device);
    return input;
}

typedef enum {
    DeviceKeep, /* first: holding OK a little too long is easy */
    DeviceOnlyModule,
    DeviceOnlyHome,
    DeviceShowAll,
    DeviceSetName,
    DeviceDeleteName,
    DeviceRemove,
    DeviceBlock,
    DeviceOptionCount,
} DeviceOption;

/* What makes sense for this device now.  Returns the number of options. */
static uint8_t device_options(const App* app, bool named, DeviceOption* options) {
    const uint32_t id = app->device_id;
    const uint32_t home = netatmo_home(id);
    uint8_t count = 0;
    options[count++] = DeviceKeep;
    if(id != home && app->only != id) options[count++] = DeviceOnlyModule;
    if(home && app->only != home) options[count++] = DeviceOnlyHome;
    if(app->only) options[count++] = DeviceShowAll;
    options[count++] = DeviceSetName;
    if(named) options[count++] = DeviceDeleteName;
    options[count++] = DeviceRemove;
    /* Blocking the only device would leave nothing to show. */
    if(app->only != id || id == home) options[count++] = DeviceBlock;
    return count;
}

void device_open(App* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->device_id = app->selected < app->sensor_count ? app->sensors[app->selected]->data.id : 0;
    furi_mutex_release(app->mutex);
    if(!app->device_id) return;
    app->device_option = 0;
    view_dispatcher_switch_to_view(app->dispatcher, ViewIdDevice);
}

void draw_device(Canvas* canvas, void* context) {
    App* app = app_from_model(context);
    char device[NETATMO_NAME_SIZE];
    char id[10] = "";
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    bool named = device_name(app, app->device_id) != NULL;
    format_device(app, app->device_id, device, sizeof(device));
    furi_mutex_release(app->mutex);
    if(named) snprintf(id, sizeof(id), "%08lX", (unsigned long)app->device_id);

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    draw_bar(canvas, device, id, false);

    const char* const texts[DeviceOptionCount] = {
        [DeviceKeep] = "Keep it",
        [DeviceOnlyModule] = "Show only this device",
        [DeviceOnlyHome] = "Show only this home",
        [DeviceShowAll] = "Show all devices",
        [DeviceSetName] = named ? "Change name" : "Set name",
        [DeviceDeleteName] = "Delete name",
        [DeviceRemove] = "Remove until its next signal",
        [DeviceBlock] = "Block permanently",
    };
    DeviceOption options[DeviceOptionCount];
    const char* lines[DeviceOptionCount];
    const uint8_t count = device_options(app, named, options);
    for(uint8_t i = 0; i < count; ++i)
        lines[i] = texts[options[i]];
    draw_options(canvas, lines, count, app->device_option);
}

bool device_input_callback(InputEvent* event, void* context) {
    App* app = context;
    bool back = event->key == InputKeyBack;
    if(event->type != InputTypeShort && !(back && event->type == InputTypeLong)) return false;

    bool named = device_name(app, app->device_id) != NULL;
    DeviceOption options[DeviceOptionCount];
    const uint8_t count = device_options(app, named, options);
    if(event->key == InputKeyUp) app->device_option = (app->device_option + count - 1) % count;
    if(event->key == InputKeyDown) app->device_option = (app->device_option + 1) % count;
    const DeviceOption option = options[app->device_option];
    refresh_view(app->view_device);
    if(back || (event->key == InputKeyOk && option == DeviceKeep)) {
        refresh_view(app->view_detail);
        view_dispatcher_switch_to_view(app->dispatcher, ViewIdDetail);
        return true;
    }
    if(event->key != InputKeyOk) return true;
    if(option == DeviceOnlyModule || option == DeviceOnlyHome || option == DeviceShowAll) {
        const uint32_t only = option == DeviceOnlyModule ? app->device_id :
                              option == DeviceOnlyHome   ? netatmo_home(app->device_id) :
                                                           0;
        const bool ok = only_set(app, only);
        show_result(app, ok);
        view_dispatcher_switch_to_view(app->dispatcher, ViewIdMain);
    } else if(option == DeviceSetName) {
        name_open(app);
    } else if(option == DeviceDeleteName) {
        bool ok = name_store(app, app->device_id, "");
        show_result(app, ok);
        app->device_option--; /* there is nothing to delete now */
        refresh_view(app->view_device);
    } else if(option == DeviceRemove) {
        remove_device(app, app->device_id);
        refresh_view(app->view_main);
        view_dispatcher_switch_to_view(app->dispatcher, ViewIdMain);
    } else {
        ask_open(app, AskBlock);
    }
    return true;
}

/* --- Config: choose a blocked device, OK unblocks it --- */

static uint32_t config_blocked_id(const App* app, uint8_t index) {
    for(uint8_t i = 0; i < BLOCK_MAX; ++i) {
        if(app->blocked[i] && !index--) return app->blocked[i];
    }
    return 0;
}

void config_show_blocked(App* app, bool reset) {
    if(reset) {
        uint8_t count = 0;
        while(count < BLOCK_MAX && config_blocked_id(app, count))
            count++;
        variable_item_set_values_count(app->config_blocked, count ? count : 1);
        variable_item_set_current_value_index(app->config_blocked, 0);
    }
    uint32_t id =
        config_blocked_id(app, variable_item_get_current_value_index(app->config_blocked));
    char text[8] = "none";
    if(id) format_device_short(app, id, text, sizeof(text));
    variable_item_set_current_value_text(app->config_blocked, text);
}

void config_blocked_changed(VariableItem* item) {
    config_show_blocked(variable_item_get_context(item), false);
}

void config_ask_unblock(App* app) {
    uint32_t id =
        config_blocked_id(app, variable_item_get_current_value_index(app->config_blocked));
    if(!id) return;
    app->device_id = id;
    ask_open(app, AskUnblock);
}
