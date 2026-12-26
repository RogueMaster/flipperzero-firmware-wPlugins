/* Elementle for Flipper Zero, by smplesco. */
#include "ui.h"

#include <furi.h>
#include <furi_hal_random.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <stdlib.h>

#define SAVE_PATH APP_DATA_PATH("elementle.save")
#define TEMP_PATH APP_DATA_PATH("elementle.tmp")

static NotificationApp* notifications;

/* ---- sound and vibration ---- */

static const NotificationSequence tone_guess =
    {&message_note_c5, &message_delay_25, &message_sound_off, NULL};
static const NotificationSequence tone_clue =
    {&message_note_c4, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence tone_close =
    {&message_note_a4, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence tone_exact =
    {&message_note_e5, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence tone_hint =
    {&message_note_e5, &message_delay_100, &message_sound_off, NULL};
static const NotificationSequence tone_no =
    {&message_note_c4, &message_delay_100, &message_sound_off, NULL};
static const NotificationSequence tone_lose = {
    &message_note_e4,
    &message_delay_100,
    &message_note_c4,
    &message_delay_250,
    &message_sound_off,
    NULL};
static const NotificationSequence tone_win = {
    &message_note_c5,
    &message_delay_50,
    &message_delay_25,
    &message_note_e5,
    &message_delay_50,
    &message_delay_25,
    &message_note_g5,
    &message_delay_50,
    &message_delay_25,
    &message_note_c6,
    &message_delay_250,
    &message_sound_off,
    NULL};

static const NotificationSequence buzz_short =
    {&message_vibro_on, &message_delay_50, &message_vibro_off, NULL};
static const NotificationSequence buzz_win = {
    &message_vibro_on,
    &message_delay_100,
    &message_vibro_off,
    &message_delay_100,
    &message_vibro_on,
    &message_delay_100,
    &message_vibro_off,
    NULL};

void platform_sound(const App* app, Sound sound) {
    static const NotificationSequence* const tones[] = {
        [SoundGuess] = &tone_guess,
        [SoundClue] = &tone_clue,
        [SoundClose] = &tone_close,
        [SoundExact] = &tone_exact,
        [SoundWin] = &tone_win,
        [SoundLose] = &tone_lose,
        [SoundHint] = &tone_hint,
        [SoundNo] = &tone_no,
    };
    if(app->save.vibration) {
        if(sound == SoundWin) notification_message(notifications, &buzz_win);
        if(sound == SoundLose || sound == SoundNo) {
            notification_message(notifications, &buzz_short);
        }
    }
    if(app->save.sound) notification_message(notifications, tones[sound]);
}

/* ---- clock, randomness, SD card ---- */

uint32_t platform_random(void) {
    return furi_hal_random_get();
}

uint32_t platform_local_time(void) {
    return furi_hal_rtc_get_timestamp();
}

void platform_save(SaveData* save) {
    save_seal(save);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    /* write next to the old save and swap, so pulling the card can't ruin it */
    bool written = storage_file_open(file, TEMP_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                   storage_file_write(file, save, sizeof(SaveData)) == sizeof(SaveData);
    storage_file_close(file);
    storage_file_free(file);
    if(written) storage_common_rename(storage, TEMP_PATH, SAVE_PATH);
    furi_record_close(RECORD_STORAGE);
}

static void load(SaveData* save) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(!storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING) ||
       storage_file_read(file, save, sizeof(SaveData)) != sizeof(SaveData)) {
        save->magic = 0; /* app_init starts fresh */
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

/* ---- the app itself ---- */

typedef struct {
    App app;
    FuriMutex* mutex; /* drawing happens on the GUI's thread */
    FuriMessageQueue* queue;
} Game;

static void on_draw(Canvas* canvas, void* context) {
    Game* game = context;
    furi_mutex_acquire(game->mutex, FuriWaitForever);
    ui_draw(canvas, &game->app);
    furi_mutex_release(game->mutex);
}

static void on_input(InputEvent* event, void* context) {
    Game* game = context;
    furi_message_queue_put(game->queue, event, FuriWaitForever);
}

static void handle_input(App* app, const InputEvent* event) {
    static const Key keys[] = {
        [InputKeyUp] = KeyUp,
        [InputKeyDown] = KeyDown,
        [InputKeyLeft] = KeyLeft,
        [InputKeyRight] = KeyRight,
        [InputKeyOk] = KeyOk,
        [InputKeyBack] = KeyBack,
    };
    if(event->key >= COUNT_OF(keys)) return;
    if(event->type == InputTypeShort) app_key(app, keys[event->key], PressShort);
    if(event->type == InputTypeLong) app_key(app, keys[event->key], PressLong);
    if(event->type == InputTypeRepeat) app_key(app, keys[event->key], PressRepeat);
}

int32_t elementle_app(void* p) {
    UNUSED(p);
    Game* game = malloc(sizeof(Game));
    game->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    game->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    notifications = furi_record_open(RECORD_NOTIFICATION);
    load(&game->app.save);
    app_init(&game->app);

    ViewPort* view_port = view_port_alloc();
    view_port_draw_callback_set(view_port, on_draw, game);
    view_port_input_callback_set(view_port, on_input, game);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, view_port, GuiLayerFullscreen);

    bool moving = false;
    uint32_t last_tick = furi_get_tick();
    while(game->app.running) {
        /* sleep until a key is pressed, unless something is animating */
        uint32_t timeout = FuriWaitForever;
        if(moving) {
            uint32_t passed = furi_get_tick() - last_tick;
            timeout = passed < furi_ms_to_ticks(TICK_MS) ? furi_ms_to_ticks(TICK_MS) - passed : 0;
        }
        InputEvent event;
        bool pressed = furi_message_queue_get(game->queue, &event, timeout) == FuriStatusOk;

        furi_mutex_acquire(game->mutex, FuriWaitForever);
        if(pressed) handle_input(&game->app, &event);
        if(!moving || furi_get_tick() - last_tick >= furi_ms_to_ticks(TICK_MS)) {
            moving = app_tick(&game->app);
            last_tick = furi_get_tick();
        }
        furi_mutex_release(game->mutex);
        view_port_update(view_port);
    }

    view_port_enabled_set(view_port, false);
    gui_remove_view_port(gui, view_port);
    view_port_free(view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(game->queue);
    furi_mutex_free(game->mutex);
    free(game);
    return 0;
}
