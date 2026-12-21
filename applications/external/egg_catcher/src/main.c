#include "draw.h"
#include <furi.h>
#include <furi_hal.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>

#define SETTINGS_PATH APP_DATA_PATH("height.bin")
enum {
    Magic = 0x45,
    SettingsVersion = 1
};

typedef struct {
    Game game;
    FuriMutex* lock;
} AppState;

static void draw(Canvas* canvas, void* context) {
    AppState* app = context;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    Game snapshot = app->game;
    furi_mutex_release(app->lock);
    game_draw(canvas, &snapshot);
}

static void input(InputEvent* event, void* context) {
    if(event->type != InputTypePress && event->type != InputTypeRelease) return;
    Button button;
    switch(event->key) {
    case InputKeyLeft:
        button = Left;
        break;
    case InputKeyRight:
        button = Right;
        break;
    case InputKeyUp:
        button = Up;
        break;
    case InputKeyDown:
        button = Down;
        break;
    case InputKeyOk:
        button = Ok;
        break;
    case InputKeyBack:
        button = Back;
        break;
    default:
        return;
    }
    AppState* app = context;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    game_input(&app->game, button, event->type == InputTypePress, furi_get_tick());
    furi_mutex_release(app->lock);
}

static const NotificationSequence caught = {&message_note_c6, &message_delay_25, NULL};
static const NotificationSequence hatched = {&message_note_g4, &message_delay_50, NULL};

int32_t egg_catcher_app(void* context) {
    UNUSED(context);
    AppState app = {.lock = furi_mutex_alloc(FuriMutexTypeNormal)};
    uint8_t manual = 0;
    if(!saved_struct_load(SETTINGS_PATH, &manual, sizeof(manual), Magic, SettingsVersion) ||
       manual > 1)
        manual = 0;
    game_init(&app.game, furi_hal_random_get(), manual);
    ViewPort* viewport = view_port_alloc();
    view_port_draw_callback_set(viewport, draw, &app);
    view_port_input_callback_set(viewport, input, &app);
    NotificationApp* sound = furi_record_open(RECORD_NOTIFICATION);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, viewport, GuiLayerFullscreen);
    while(true) {
        furi_delay_ms(TickMs);
        furi_mutex_acquire(app.lock, FuriWaitForever);
        bool quit = app.game.quit;
        Result result = game_tick(&app.game, furi_get_tick());
        uint8_t selected = app.game.manual;
        furi_mutex_release(app.lock);
        if(selected != manual) {
            manual = selected;
            if(!saved_struct_save(SETTINGS_PATH, &manual, sizeof(manual), Magic, SettingsVersion))
                FURI_LOG_W("EggCatcher", "Height setting could not be saved");
        }
        if(quit) break;
        if(result != Quiet) notification_message(sound, result == Catch ? &caught : &hatched);
        view_port_update(viewport);
    }
    gui_remove_view_port(gui, viewport);
    view_port_free(viewport);
    notification_message_block(sound, &sequence_reset_sound);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(app.lock);
    return 0;
}
