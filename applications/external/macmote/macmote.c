/* Macmote: a remote for the Mac. The Flipper pairs as a Bluetooth keyboard and
 * presses the shortcuts macOS already has, so the Mac needs no helper. */
#include "macmote_icons.h"

#include <bt/bt_service/bt.h>
#include <extra_profiles/hid_profile.h>
#include <furi.h>
#include <furi_hal_bt.h>
#include <furi_hal_usb_hid.h>
#include <furi_hal_version.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>

#define KEYS_FILE    APP_DATA_PATH("bt.keys") /* own pairing, apart from the phone app's */
#define CHOICES_FILE APP_DATA_PATH("choices")
#define COLUMNS      3
#define TAP_MS       30
#define SPOTLIGHT_MS 600 /* until Spotlight is open */
#define RESULTS_MS   700 /* until Spotlight has found the app */
#define SENT_MS      1000

typedef enum {
    PageMenu,
    PageMedia,
    PagePower,
    PageSettings,
    PageKeyboard, /* the only one with the Flipper held sideways */
} Page;

typedef enum {
    ActionPage, /* opens a page of this app */
    ActionKey, /* keyboard shortcut */
    ActionChoice, /* the app chosen in the settings, opened through Spotlight */
    ActionApp,
} ActionType;

typedef struct {
    const char* name;
    const Icon* icon;
    ActionType type;
    uint16_t key; /* or the page, or the setting with the choice */
    const char* app;
} Action;

typedef struct {
    const char* name;
    const char* typed; /* lowercase, without y and z: those two move on QWERTZ keyboards */
} Choice;

typedef enum {
    SettingBrowser,
    SettingMusic,
    SettingCount,
} Setting;

/* The choices file holds positions in these lists, so add new apps at the end. */
static const Choice browsers[] = {
    {"Safari", "safari"},
    {"Chrome", "google chrome"},
    {"Firefox", "firefox"},
    {"Brave", "brave browser"},
    {"Edge", "microsoft edge"},
    {"Opera", "opera"},
    {"Vivaldi", "vivaldi"},
    {"Arc", "arc"},
};

static const Choice music_apps[] = {
    {"Music", "music"},
    {"Spotify", "spotif"},
    {"Tidal", "tidal"},
    {"VLC", "vlc"},
};

static const struct {
    const char* name;
    const Choice* choices;
    uint8_t count;
} settings[SettingCount] = {
    [SettingBrowser] = {"Browser", browsers, COUNT_OF(browsers)},
    [SettingMusic] = {"Music app", music_apps, COUNT_OF(music_apps)},
};

static const Action actions[] = {
    {"Media", &I_media_14x14, ActionPage, PageMedia, NULL},
    {"Spotlight", &I_search_14x14, ActionKey, KEY_MOD_LEFT_GUI | HID_KEYBOARD_SPACEBAR, NULL},
    {"Keyboard", &I_keyboard_14x14, ActionPage, PageKeyboard, NULL},
    {"Browser", &I_safari_14x14, ActionChoice, SettingBrowser, NULL},
    {"Music", &I_music_14x14, ActionChoice, SettingMusic, NULL},
    {"Terminal", &I_terminal_14x14, ActionApp, 0, "terminal"},
    {"Screenshot",
     &I_screenshot_14x14,
     ActionKey,
     KEY_MOD_LEFT_GUI | KEY_MOD_LEFT_SHIFT | HID_KEYBOARD_3,
     NULL},
    {"Power", &I_power_14x14, ActionPage, PagePower, NULL},
    {"Settings", &I_settings_14x14, ActionPage, PageSettings, NULL},
};

static const struct {
    const char* name;
    const Icon* icon;
    uint16_t key;
    bool eject; /* pressed together with the Eject key */
} power_options[] = {
    /* With Eject, macOS closes all apps and asks about unsaved work first. */
    {"Shut down", &I_power_14x14, KEY_MOD_LEFT_CTRL | KEY_MOD_LEFT_ALT | KEY_MOD_LEFT_GUI, true},
    {"Restart", &I_restart_14x14, KEY_MOD_LEFT_CTRL | KEY_MOD_LEFT_GUI, true},
    {"Lock", &I_lock_14x14, KEY_MOD_LEFT_CTRL | KEY_MOD_LEFT_GUI | HID_KEYBOARD_Q, false},
};

typedef struct {
    const char* label; /* a character, which is also the key, or a name */
    const Icon* icon; /* instead of a label */
    uint8_t width; /* in columns */
    uint16_t key;
} Key;

#define KEY_ROWS    5
#define KEY_COLUMNS 14 /* the widths in every row add up to this */
#define CHAR(c)     {c, NULL, 1, 0}

/* The places of the keys on a US keyboard. The Mac's layout decides what they type. */
static const Key keys[KEY_ROWS][KEY_COLUMNS] = {
    {CHAR("1"),
     CHAR("2"),
     CHAR("3"),
     CHAR("4"),
     CHAR("5"),
     CHAR("6"),
     CHAR("7"),
     CHAR("8"),
     CHAR("9"),
     CHAR("0"),
     CHAR("-"),
     CHAR("="),
     {NULL, &I_delete_7x7, 2, HID_KEYBOARD_DELETE}},
    {{NULL, &I_tab_7x7, 2, HID_KEYBOARD_TAB},
     CHAR("q"),
     CHAR("w"),
     CHAR("e"),
     CHAR("r"),
     CHAR("t"),
     CHAR("y"),
     CHAR("u"),
     CHAR("i"),
     CHAR("o"),
     CHAR("p"),
     CHAR("["),
     CHAR("]")},
    {CHAR("a"),
     CHAR("s"),
     CHAR("d"),
     CHAR("f"),
     CHAR("g"),
     CHAR("h"),
     CHAR("j"),
     CHAR("k"),
     CHAR("l"),
     CHAR(";"),
     CHAR("'"),
     CHAR("\\"),
     {NULL, &I_return_7x7, 2, HID_KEYBOARD_RETURN}},
    {{NULL, &I_shift_7x7, 2, KEY_MOD_LEFT_SHIFT},
     CHAR("z"),
     CHAR("x"),
     CHAR("c"),
     CHAR("v"),
     CHAR("b"),
     CHAR("n"),
     CHAR("m"),
     CHAR(","),
     CHAR("."),
     CHAR("/"),
     {"esc", NULL, 2, HID_KEYBOARD_ESCAPE}},
    {{NULL, &I_control_7x7, 1, KEY_MOD_LEFT_CTRL},
     {NULL, &I_option_7x7, 1, KEY_MOD_LEFT_ALT},
     {NULL, &I_command_7x7, 1, KEY_MOD_LEFT_GUI},
     CHAR("!"),
     CHAR("?"),
     {"space", NULL, 3, HID_KEYBOARD_SPACEBAR},
     CHAR("("),
     CHAR(")"),
     {NULL, &I_left_7x7, 1, HID_KEYBOARD_LEFT_ARROW},
     {NULL, &I_up_7x7, 1, HID_KEYBOARD_UP_ARROW},
     {NULL, &I_down_7x7, 1, HID_KEYBOARD_DOWN_ARROW},
     {NULL, &I_right_7x7, 1, HID_KEYBOARD_RIGHT_ARROW}},
};

/* Finds the key that covers a column, and the column it starts at. */
static const Key* key_at(uint8_t row, uint8_t column, uint8_t* start) {
    const Key* key = keys[row];
    *start = 0;
    while(*start + key->width <= column) {
        *start += key->width;
        key++;
    }
    return key;
}

static bool is_modifier(const Key* key) {
    return key->key > 0xFF; /* modifiers have only high bits */
}

typedef struct {
    FuriMessageQueue* queue;
    FuriHalBleProfileBase* profile;
    volatile bool connected; /* set by the Bluetooth service */
    /* Written by the app thread only. The screen may lag one frame behind. */
    volatile Page page;
    volatile uint8_t selected;
    volatile uint8_t power; /* selected line of the power page */
    volatile uint8_t setting; /* selected line of the settings page */
    volatile uint8_t choice[SettingCount];
    volatile uint8_t row, column; /* place on the keyboard page */
    volatile uint16_t modifiers; /* they wait for the next key */
    volatile InputKey held; /* button drawn as pressed, or InputKeyMAX */
    const char* volatile message; /* replaces the bottom line */
} App;

static void draw_centered(Canvas* canvas, int y, const char* text) {
    canvas_draw_str_aligned(canvas, 32, y, AlignCenter, AlignBottom, text);
}

static void draw_header(Canvas* canvas, const char* title) {
    canvas_draw_box(canvas, 0, 0, 64, 14);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    draw_centered(canvas, 11, title);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_footer(Canvas* canvas, const char* text) {
    canvas_draw_line(canvas, 0, 113, 63, 113);
    canvas_set_font(canvas, FontPrimary);
    draw_centered(canvas, 125, text);
}

static void draw_connect(Canvas* canvas) {
    draw_header(canvas, "Macmote");
    canvas_set_font(canvas, FontSecondary);
    draw_centered(canvas, 30, "Waiting for");
    draw_centered(canvas, 40, "your Mac...");
    canvas_draw_line(canvas, 8, 47, 55, 47);
    draw_centered(canvas, 60, "First time?");
    draw_centered(canvas, 72, "On the Mac:");
    draw_centered(canvas, 82, "Settings >");
    draw_centered(canvas, 92, "Bluetooth >");
    canvas_set_font(canvas, FontPrimary);
    draw_centered(canvas, 107, "Macmote");
    const char* name = furi_hal_version_get_name_ptr();
    if(name) draw_centered(canvas, 119, name);
}

static const Choice* chosen(const App* app, uint8_t setting) {
    return &settings[setting].choices[app->choice[setting]];
}

/* Draws the shape of a button. What is drawn on it next gets the right color. */
static void draw_button(Canvas* canvas, int x, int y, int width, int height, bool filled) {
    if(filled) {
        canvas_draw_rbox(canvas, x, y, width, height, 4);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, x, y, width, height, 4);
    }
}

static void draw_menu(Canvas* canvas, const App* app) {
    const uint8_t selected = app->selected;
    const char* message = app->message;
    draw_header(canvas, "Macmote");
    for(size_t i = 0; i < COUNT_OF(actions); i++) {
        const int x = 1 + 21 * (i % COLUMNS);
        const int y = 20 + 31 * (i / COLUMNS);
        draw_button(canvas, x, y, 20, 26, i == selected);
        canvas_draw_icon(canvas, x + 3, y + 6, actions[i].icon);
        canvas_set_color(canvas, ColorBlack);
    }
    const Action* action = &actions[selected];
    const char* name = action->type == ActionChoice ? chosen(app, action->key)->name :
                                                      action->name;
    draw_footer(canvas, message ? message : name);
}

/* A triangle pointing right (step 1) or left (step -1). */
static void draw_arrow(Canvas* canvas, int x, int y, int step) {
    for(int i = 0; i < 5; i++)
        canvas_draw_line(canvas, x + step * i, y - 4 + i, x + step * i, y + 4 - i);
}

static void draw_media(Canvas* canvas, InputKey held, const char* message) {
    static const struct {
        InputKey key;
        int x, y;
    } buttons[] = {
        {InputKeyUp, 22, 30},
        {InputKeyDown, 22, 74},
        {InputKeyLeft, 0, 52},
        {InputKeyRight, 44, 52},
        {InputKeyOk, 22, 52},
    };
    draw_header(canvas, "Media");
    for(size_t i = 0; i < COUNT_OF(buttons); i++) {
        const int x = buttons[i].x, y = buttons[i].y;
        draw_button(canvas, x, y, 20, 20, buttons[i].key == held);
        switch(buttons[i].key) {
        case InputKeyUp:
            canvas_draw_box(canvas, x + 9, y + 5, 2, 10);
            /* fall through */
        case InputKeyDown:
            canvas_draw_box(canvas, x + 5, y + 9, 10, 2);
            break;
        case InputKeyLeft:
            canvas_draw_box(canvas, x + 4, y + 6, 2, 9);
            draw_arrow(canvas, x + 10, y + 10, -1);
            draw_arrow(canvas, x + 15, y + 10, -1);
            break;
        case InputKeyRight:
            draw_arrow(canvas, x + 4, y + 10, 1);
            draw_arrow(canvas, x + 9, y + 10, 1);
            canvas_draw_box(canvas, x + 14, y + 6, 2, 9);
            break;
        default:
            draw_arrow(canvas, x + 4, y + 10, 1);
            canvas_draw_box(canvas, x + 11, y + 6, 2, 9);
            canvas_draw_box(canvas, x + 15, y + 6, 2, 9);
        }
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_set_font(canvas, FontSecondary);
    draw_centered(canvas, 26, "Volume");
    draw_centered(canvas, 107, "Hold OK: mute");
    draw_footer(canvas, message ? message : "Ready");
}

static void draw_power(Canvas* canvas, uint8_t selected) {
    draw_header(canvas, "Power");
    canvas_set_font(canvas, FontSecondary);
    for(size_t i = 0; i < COUNT_OF(power_options); i++) {
        const int y = 18 + 31 * i;
        draw_button(canvas, 1, y, 62, 29, i == selected);
        canvas_draw_icon(canvas, 25, y + 3, power_options[i].icon);
        draw_centered(canvas, y + 26, power_options[i].name);
        canvas_set_color(canvas, ColorBlack);
    }
    draw_footer(canvas, "Back: exit");
}

static void draw_settings(Canvas* canvas, const App* app) {
    draw_header(canvas, "Settings");
    for(uint8_t i = 0; i < SettingCount; i++) {
        const int y = 28 + 40 * i;
        canvas_set_font(canvas, FontSecondary);
        draw_centered(canvas, y, settings[i].name);
        draw_button(canvas, 1, y + 4, 62, 19, i == app->setting);
        draw_arrow(canvas, 9, y + 13, -1);
        draw_arrow(canvas, 54, y + 13, 1);
        canvas_set_font(canvas, FontPrimary);
        draw_centered(canvas, y + 17, chosen(app, i)->name);
        canvas_set_color(canvas, ColorBlack);
    }
    draw_footer(canvas, "Back: done");
}

/* What a key types with Shift, on a US keyboard. */
static char shifted(char c) {
    static const char plain[] = "1234567890-=[]\\;',./";
    static const char with_shift[] = "!@#$%^&*()_+{}|:\"<>?";
    if(c >= 'a' && c <= 'z') return c - 'a' + 'A';
    const char* found = strchr(plain, c);
    return found ? with_shift[found - plain] : c;
}

static void draw_keyboard(Canvas* canvas, const App* app) {
    uint8_t start;
    const Key* selected = key_at(app->row, app->column, &start);
    for(uint8_t row = 0; row < KEY_ROWS; row++) {
        for(uint8_t column = 0; column < KEY_COLUMNS;) {
            const Key* key = key_at(row, column, &start);
            const int x = 1 + 9 * column, y = 1 + 12 * row, width = 9 * key->width + 1;
            canvas_draw_frame(canvas, x, y, width, 13);
            if(key == selected) {
                canvas_draw_box(canvas, x, y, width, 13);
                canvas_set_color(canvas, ColorWhite);
            }
            if(key->icon) {
                canvas_draw_icon(canvas, x + width / 2 - 3, y + 3, key->icon);
            } else {
                char label[8];
                strlcpy(label, key->label, sizeof(label));
                if(app->modifiers & KEY_MOD_LEFT_SHIFT && !key->key) label[0] = shifted(label[0]);
                /* The thin font makes these two hard to see. */
                const bool small = label[0] == '.' || label[0] == ',';
                canvas_set_font(canvas, small ? FontPrimary : FontSecondary);
                canvas_draw_str_aligned(
                    canvas, x + width / 2, y + 10, AlignCenter, AlignBottom, label);
            }
            if(is_modifier(key) && app->modifiers & key->key)
                canvas_draw_line(canvas, x + 2, y + 11, x + width - 3, y + 11);
            canvas_set_color(canvas, ColorBlack);
            column += key->width;
        }
    }
}

static void draw_callback(Canvas* canvas, void* context) {
    const App* app = context;
    if(!app->connected)
        draw_connect(canvas);
    else if(app->page == PageMedia)
        draw_media(canvas, app->held, app->message);
    else if(app->page == PagePower)
        draw_power(canvas, app->power);
    else if(app->page == PageSettings)
        draw_settings(canvas, app);
    else if(app->page == PageKeyboard)
        draw_keyboard(canvas, app);
    else
        draw_menu(canvas, app);
}

static void input_callback(InputEvent* input, void* context) {
    App* app = context;
    furi_message_queue_put(app->queue, input, 0);
}

static void status_callback(BtStatus status, void* context) {
    App* app = context;
    app->connected = status == BtStatusConnected;
}

static void tap_key(App* app, uint16_t key) {
    ble_profile_hid_kb_press(app->profile, key);
    furi_delay_ms(TAP_MS);
    ble_profile_hid_kb_release_all(app->profile);
    furi_delay_ms(TAP_MS);
}

static void tap_media(App* app, uint16_t key) {
    ble_profile_hid_consumer_key_press(app->profile, key);
    furi_delay_ms(TAP_MS);
    ble_profile_hid_consumer_key_release_all(app->profile);
}

static void open_app(App* app, const char* name) {
    tap_key(app, KEY_MOD_LEFT_GUI | HID_KEYBOARD_SPACEBAR);
    furi_delay_ms(SPOTLIGHT_MS);
    for(; *name; name++)
        tap_key(app, HID_ASCII_TO_KEY(*name));
    furi_delay_ms(RESULTS_MS);
    if(app->connected) tap_key(app, HID_KEYBOARD_RETURN);
}

static void menu_input(App* app, ViewPort* view_port, const InputEvent* input) {
    const uint8_t count = COUNT_OF(actions);
    if(input->type != InputTypeShort && input->type != InputTypeRepeat) return;
    app->message = NULL;
    if(input->key == InputKeyUp) {
        app->selected = (app->selected + count - COLUMNS) % count;
    } else if(input->key == InputKeyDown) {
        app->selected = (app->selected + COLUMNS) % count;
    } else if(input->key == InputKeyLeft) {
        app->selected = (app->selected + count - 1) % count;
    } else if(input->key == InputKeyRight) {
        app->selected = (app->selected + 1) % count;
    } else if(input->key == InputKeyOk && input->type == InputTypeShort) {
        const Action* action = &actions[app->selected];
        if(action->type == ActionPage) {
            app->page = action->key;
            /* Start on Lock, so pressing OK twice by accident does no harm. */
            app->power = COUNT_OF(power_options) - 1;
        } else {
            app->message = "Sending...";
            view_port_update(view_port);
            if(action->type == ActionChoice)
                open_app(app, chosen(app, action->key)->typed);
            else if(action->type == ActionApp)
                open_app(app, action->app);
            else
                tap_key(app, action->key);
            app->message = "Sent";
            furi_message_queue_reset(app->queue); /* buttons pressed while it was busy */
        }
    }
}

static void media_input(App* app, const InputEvent* input) {
    if(input->type == InputTypePress) app->held = input->key;
    if(input->type == InputTypeRelease) app->held = InputKeyMAX;

    const bool tap = input->type == InputTypeShort;
    if(input->key == InputKeyUp && (tap || input->type == InputTypeRepeat)) {
        tap_media(app, HID_CONSUMER_VOLUME_INCREMENT);
        app->message = "Louder";
    } else if(input->key == InputKeyDown && (tap || input->type == InputTypeRepeat)) {
        tap_media(app, HID_CONSUMER_VOLUME_DECREMENT);
        app->message = "Quieter";
    } else if(input->key == InputKeyLeft && tap) {
        tap_media(app, HID_CONSUMER_SCAN_PREVIOUS_TRACK);
        app->message = "Previous";
    } else if(input->key == InputKeyRight && tap) {
        tap_media(app, HID_CONSUMER_SCAN_NEXT_TRACK);
        app->message = "Next";
    } else if(input->key == InputKeyOk && tap) {
        tap_media(app, HID_CONSUMER_PLAY_PAUSE);
        app->message = "Play/pause";
    } else if(input->key == InputKeyOk && input->type == InputTypeLong) {
        tap_media(app, HID_CONSUMER_MUTE);
        app->message = "Mute";
    }
}

static void power_input(App* app, const InputEvent* input) {
    if(input->type != InputTypeShort) return;
    const uint8_t count = COUNT_OF(power_options);
    if(input->key == InputKeyUp) {
        app->power = (app->power + count - 1) % count;
    } else if(input->key == InputKeyDown) {
        app->power = (app->power + 1) % count;
    } else if(input->key == InputKeyOk) {
        ble_profile_hid_kb_press(app->profile, power_options[app->power].key);
        furi_delay_ms(TAP_MS);
        if(power_options[app->power].eject) tap_media(app, HID_CONSUMER_EJECT);
        furi_delay_ms(TAP_MS);
        ble_profile_hid_kb_release_all(app->profile);
        app->page = PageMenu;
        app->message = "Sent";
    }
}

static void load_choices(App* app) {
    uint8_t saved[SettingCount] = {0};
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, CHOICES_FILE, FSAM_READ, FSOM_OPEN_EXISTING))
        storage_file_read(file, saved, sizeof(saved));
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    for(uint8_t i = 0; i < SettingCount; i++)
        app->choice[i] = saved[i] < settings[i].count ? saved[i] : 0;
}

static void save_choices(const App* app) {
    uint8_t saved[SettingCount];
    for(uint8_t i = 0; i < SettingCount; i++)
        saved[i] = app->choice[i];
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, CHOICES_FILE, FSAM_WRITE, FSOM_CREATE_ALWAYS) ||
       storage_file_write(file, saved, sizeof(saved)) != sizeof(saved))
        FURI_LOG_E("Macmote", "Cannot save the settings");
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static void settings_input(App* app, const InputEvent* input) {
    if(input->type != InputTypeShort) return;
    const uint8_t count = settings[app->setting].count;
    if(input->key == InputKeyUp || input->key == InputKeyDown) {
        app->setting = !app->setting; /* there are two */
    } else if(input->key == InputKeyLeft || input->key == InputKeyRight) {
        const uint8_t step = input->key == InputKeyRight ? 1 : count - 1;
        app->choice[app->setting] = (app->choice[app->setting] + step) % count;
        save_choices(app);
    }
}

static void keyboard_input(App* app, const InputEvent* input) {
    if(input->type != InputTypeShort && input->type != InputTypeRepeat) return;
    uint8_t start;
    const Key* key = key_at(app->row, app->column, &start);
    if(input->key == InputKeyUp) {
        app->row = (app->row + KEY_ROWS - 1) % KEY_ROWS;
    } else if(input->key == InputKeyDown) {
        app->row = (app->row + 1) % KEY_ROWS;
    } else if(input->key == InputKeyLeft) {
        app->column = (start + KEY_COLUMNS - 1) % KEY_COLUMNS;
    } else if(input->key == InputKeyRight) {
        app->column = (start + key->width) % KEY_COLUMNS;
    } else if(input->key == InputKeyOk && is_modifier(key)) {
        if(input->type == InputTypeShort) app->modifiers ^= key->key;
    } else if(input->key == InputKeyOk) {
        tap_key(app, app->modifiers | (key->key ? key->key : HID_ASCII_TO_KEY(key->label[0])));
        app->modifiers = 0;
    }
}

static void run(App* app, ViewPort* view_port) {
    uint32_t since = 0; /* tick when the message was set */
    while(true) {
        InputEvent input;
        const bool pressed = furi_message_queue_get(app->queue, &input, 100) == FuriStatusOk;
        if(!app->connected) {
            app->page = PageMenu;
            app->held = InputKeyMAX;
            app->message = NULL;
        }
        if(pressed && input.key == InputKeyBack) {
            if(input.type == InputTypeShort) {
                if(app->page == PageMenu) return;
                app->page = PageMenu;
                app->message = NULL;
            }
        } else if(pressed && app->connected) {
            if(app->page == PageMedia) {
                media_input(app, &input);
            } else if(app->page == PageMenu) {
                menu_input(app, view_port, &input);
            } else if(app->page == PageSettings) {
                settings_input(app, &input);
            } else if(app->page == PageKeyboard) {
                keyboard_input(app, &input);
            } else {
                power_input(app, &input);
            }
            since = furi_get_tick();
        }
        if(app->message && furi_get_tick() - since >= SENT_MS) app->message = NULL;
        const ViewPortOrientation orientation = app->page == PageKeyboard ?
                                                    ViewPortOrientationHorizontal :
                                                    ViewPortOrientationVertical;
        if(orientation != view_port_get_orientation(view_port)) {
            app->modifiers = 0;
            view_port_set_orientation(view_port, orientation);
        }
        view_port_update(view_port);
    }
}

int32_t macmote_app(void* arg) {
    UNUSED(arg);
    App* app = malloc(sizeof(App));
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->held = InputKeyMAX;
    load_choices(app);

    /* Own name, address and keys, so the pairings of the Flipper and Remote stay as they are. */
    Bt* bt = furi_record_open(RECORD_BT);
    BleProfileHidParams params = {.device_name_prefix = "Macmote", .mac_xor = 0x4D4D};
    bt_disconnect(bt);
    furi_delay_ms(200); /* the radio core saves its keys */
    bt_keys_storage_set_storage_path(bt, KEYS_FILE);
    app->profile = bt_profile_start(bt, ble_profile_hid, &params);

    if(app->profile) {
        bt_set_status_changed_callback(bt, status_callback, app);
        furi_hal_bt_start_advertising();

        ViewPort* view_port = view_port_alloc();
        view_port_set_orientation(view_port, ViewPortOrientationVertical);
        view_port_draw_callback_set(view_port, draw_callback, app);
        view_port_input_callback_set(view_port, input_callback, app);
        Gui* gui = furi_record_open(RECORD_GUI);
        gui_add_view_port(gui, view_port, GuiLayerFullscreen);

        run(app, view_port);

        gui_remove_view_port(gui, view_port);
        view_port_free(view_port);
        furi_record_close(RECORD_GUI);
        bt_set_status_changed_callback(bt, NULL, NULL);
        bt_disconnect(bt);
        furi_delay_ms(200);
    }

    bt_keys_storage_set_default_path(bt);
    furi_check(bt_profile_restore_default(bt));
    furi_record_close(RECORD_BT);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
