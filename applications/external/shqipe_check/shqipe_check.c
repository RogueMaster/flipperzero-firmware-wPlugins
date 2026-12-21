#include "shqipe_check.h"

#include <notification/notification_messages.h>

#define BUTTONS_DONE_TICKS   8 // how long "All six buttons work" stays up
#define VIBRO_PERIOD_TICKS   (1 * TICKS_PER_SECOND)
#define LIGHT_PERIOD_TICKS   7
#define SOUND_PERIOD_TICKS   (3 * TICKS_PER_SECOND)
#define BATTERY_PERIOD_TICKS (1 * TICKS_PER_SECOND)

const char* const check_step_names[StepCount] = {
    [StepButtons] = "Buttons",
    [StepScreen] = "Screen",
    [StepVibro] = "Vibration",
    [StepLight] = "Light",
    [StepSound] = "Sound",
    [StepBattery] = "Battery",
    [StepCard] = "Card",
};

const char* const check_key_names[InputKeyMAX] = {
    [InputKeyUp] = "Up",
    [InputKeyDown] = "Down",
    [InputKeyRight] = "Right",
    [InputKeyLeft] = "Left",
    [InputKeyOk] = "OK",
    [InputKeyBack] = "Back",
};

// Forced on: this tests the motor, also when vibration is switched off in Settings
static const NotificationSequence sequence_vibro_pulse = {
    &message_force_vibro_setting_on,
    &message_vibro_on,
    &message_delay_250,
    &message_vibro_off,
    NULL,
};

// Not forced: the volume setting and silent mode are respected
static const NotificationSequence sequence_three_tones = {
    &message_note_c5,
    &message_delay_250,
    &message_sound_off,
    &message_delay_100,
    &message_note_e5,
    &message_delay_250,
    &message_sound_off,
    &message_delay_100,
    &message_note_g5,
    &message_delay_250,
    &message_sound_off,
    NULL,
};

static const NotificationSequence* const light_sequences[] = {
    &sequence_set_only_red_255,
    &sequence_set_only_green_255,
    &sequence_set_only_blue_255,
};

// What the app thread does after the mutex is released
typedef enum {
    ActionNone,
    ActionStart,
    ActionNext,
    ActionPrevious,
    ActionShowIntro,
    ActionExit,
} Action;

/* ------------------------------------------------------------ shared helpers */

const char* check_result_name(StepResult result) {
    switch(result) {
    case ResultOk:
        return "OK";
    case ResultProblem:
        return "PROBLEM";
    case ResultSkipped:
        return "SKIPPED";
    default:
        return "-";
    }
}

const char* check_card_error_text(CardError error) {
    switch(error) {
    case CardErrorNone:
        return "Card is fine";
    case CardErrorNoCard:
        return "No card found";
    case CardErrorFull:
        return "Card is full";
    case CardErrorWrite:
        return "Writing failed";
    case CardErrorRead:
        return "Reading failed";
    case CardErrorMismatch:
        return "Data came back wrong";
    default:
        return "Stopped";
    }
}

StepResult check_battery_verdict(const BatteryReading* battery) {
    bool fine = battery->gauge_ok && battery->health >= BATTERY_MIN_HEALTH &&
                battery->temp_tenths >= BATTERY_MIN_TEMP_TENTHS &&
                battery->temp_tenths <= BATTERY_MAX_TEMP_TENTHS;
    return fine ? ResultOk : ResultProblem;
}

uint8_t check_count_results(const StepResult* results, StepResult wanted) {
    uint8_t count = 0;
    for(size_t i = 0; i < StepCount; i++) {
        if(results[i] == wanted) count++;
    }
    return count;
}

static void check_lock(CheckApp* app) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
}

static void check_unlock(CheckApp* app) {
    furi_mutex_release(app->mutex);
}

/* ------------------------------------------------------------ battery */

static int16_t round_to_int16(float value) {
    return (int16_t)(value < 0 ? value - 0.5f : value + 0.5f);
}

// Asks the power service, so it runs without the mutex
static void battery_refresh(CheckApp* app) {
    PowerInfo info;
    power_get_info(app->power, &info);
    BatteryReading reading = {
        .gauge_ok = info.gauge_is_ok,
        .charge = info.charge,
        .health = info.health,
        .millivolts = (uint16_t)round_to_int16(info.voltage_gauge * 1000.0f),
        .temp_tenths = round_to_int16(info.temperature_gauge * 10.0f),
    };
    check_lock(app);
    app->s.battery = reading;
    check_unlock(app);
}

/* ------------------------------------------------------------ moving between screens */

// The app thread is the only writer of screen and step, so it may read them unlocked
static void step_leave(CheckApp* app) {
    if(app->s.screen != ScreenStep) return;
    switch(app->s.step) {
    case StepVibro:
        notification_message(app->notification, &sequence_reset_vibro);
        break;
    case StepLight:
        notification_message(app->notification, &sequence_reset_rgb);
        break;
    case StepSound:
        notification_message(app->notification, &sequence_reset_sound);
        break;
    case StepCard:
        check_card_stop(app);
        break;
    default:
        break;
    }
}

static void step_enter(CheckApp* app, Step step) {
    step_leave(app);
    notification_message(app->notification, &sequence_display_backlight_on);
    if(step == StepBattery) battery_refresh(app);
    if(step == StepCard) check_card_start(app);

    check_lock(app);
    CheckState* s = &app->s;
    s->screen = ScreenStep;
    s->step = step;
    s->phase = 0;
    s->phase_ticks = 0;
    s->results[step] = ResultNone;
    if(step == StepButtons) s->keys_seen = 0;
    check_unlock(app);
}

static void show_intro(CheckApp* app) {
    step_leave(app);
    check_lock(app);
    app->s.screen = ScreenIntro;
    check_unlock(app);
}

static void show_summary(CheckApp* app) {
    step_leave(app);
    LastCheck saved;
    bool report_saved = check_report_save(app, &saved);
    check_lock(app);
    if(report_saved) app->s.last = saved;
    app->s.report_saved = report_saved;
    app->s.summary_top = 0;
    app->s.screen = ScreenSummary;
    check_unlock(app);
}

static void start_check(CheckApp* app) {
    check_lock(app);
    memset(app->s.results, 0, sizeof(app->s.results));
    check_unlock(app);
    step_enter(app, StepButtons);
}

static void perform(CheckApp* app, Action action) {
    Step step = app->s.step;
    switch(action) {
    case ActionStart:
        start_check(app);
        break;
    case ActionNext:
        if(step + 1 < StepCount) {
            step_enter(app, step + 1);
        } else {
            show_summary(app);
        }
        break;
    case ActionPrevious:
        if(step > 0) {
            step_enter(app, step - 1);
        } else {
            show_intro(app);
        }
        break;
    case ActionShowIntro:
        show_intro(app);
        break;
    case ActionExit:
        app->running = false;
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------ input (mutex held) */

static Action finish_step(CheckState* s, StepResult result) {
    s->results[s->step] = result;
    return ActionNext;
}

static Action intro_input(const InputEvent* event) {
    if(event->type != InputTypeShort) return ActionNone;
    if(event->key == InputKeyOk) return ActionStart;
    if(event->key == InputKeyBack) return ActionExit;
    return ActionNone;
}

// A short Back is one of the six buttons here, so it does not leave the screen
static Action buttons_input(CheckState* s, const InputEvent* event) {
    if(s->phase != ButtonsCollecting || event->key >= InputKeyMAX) return ActionNone;
    bool pressed = event->type == InputTypeShort || event->type == InputTypeLong;
    if(!pressed) return ActionNone;
    uint8_t bit = 1u << event->key;
    if(!(s->keys_seen & bit)) {
        s->keys_seen |= bit;
        s->phase_ticks = 0;
    }
    if((s->keys_seen & KEYS_ALL) == KEYS_ALL) {
        s->phase = ButtonsAllSeen;
        s->phase_ticks = 0;
    }
    return ActionNone;
}

// A question only a person can answer: OK = works, Left = problem, Right = skip
static Action question_input(CheckState* s, const InputEvent* event) {
    if(event->type != InputTypeShort) return ActionNone;
    switch(event->key) {
    case InputKeyOk:
        return finish_step(s, ResultOk);
    case InputKeyLeft:
        return finish_step(s, ResultProblem);
    case InputKeyRight:
        return finish_step(s, ResultSkipped);
    case InputKeyBack:
        return ActionPrevious;
    default:
        return ActionNone;
    }
}

static Action screen_input(CheckState* s, const InputEvent* event) {
    if(event->type != InputTypeShort) return ActionNone;
    if(event->key == InputKeyBack) {
        if(s->phase == ScreenPhaseInfo) return ActionPrevious;
        s->phase--;
        return ActionNone;
    }
    if(s->phase == ScreenPhaseAsk) return question_input(s, event);
    if(event->key == InputKeyOk) {
        s->phase++;
    } else if(event->key == InputKeyRight && s->phase == ScreenPhaseInfo) {
        return finish_step(s, ResultSkipped);
    }
    return ActionNone;
}

static Action battery_input(CheckState* s, const InputEvent* event) {
    if(event->type != InputTypeShort) return ActionNone;
    if(event->key == InputKeyOk) return finish_step(s, check_battery_verdict(&s->battery));
    if(event->key == InputKeyBack) return ActionPrevious;
    return ActionNone;
}

static Action card_input(CheckState* s, const InputEvent* event) {
    if(event->type != InputTypeShort) return ActionNone;
    if(event->key == InputKeyBack) return ActionPrevious;
    if(event->key == InputKeyOk && s->card.state == CardDone) {
        return finish_step(s, s->card.error == CardErrorNone ? ResultOk : ResultProblem);
    }
    return ActionNone;
}

static Action step_input(CheckState* s, const InputEvent* event) {
    if(event->key == InputKeyBack && event->type == InputTypeLong) return ActionShowIntro;
    switch(s->step) {
    case StepButtons:
        return buttons_input(s, event);
    case StepScreen:
        return screen_input(s, event);
    case StepBattery:
        return battery_input(s, event);
    case StepCard:
        return card_input(s, event);
    default:
        return question_input(s, event);
    }
}

static Action summary_input(CheckState* s, const InputEvent* event) {
    bool step_or_repeat = event->type == InputTypeShort || event->type == InputTypeRepeat;
    if(step_or_repeat && event->key == InputKeyUp && s->summary_top > 0) {
        s->summary_top--;
    } else if(
        step_or_repeat && event->key == InputKeyDown &&
        s->summary_top + SUMMARY_ROWS < StepCount) {
        s->summary_top++;
    } else if(
        event->type == InputTypeShort &&
        (event->key == InputKeyOk || event->key == InputKeyBack)) {
        return ActionShowIntro;
    }
    return ActionNone;
}

static Action handle_input(CheckApp* app, const InputEvent* event) {
    CheckState* s = &app->s;
    switch(s->screen) {
    case ScreenIntro:
        return intro_input(event);
    case ScreenStep:
        return step_input(s, event);
    default:
        return summary_input(s, event);
    }
}

/* ------------------------------------------------------------ ticks (mutex held) */

static Action buttons_tick(CheckState* s, uint32_t ticks) {
    if(s->phase == ButtonsAllSeen && ticks >= BUTTONS_DONE_TICKS) {
        return finish_step(s, ResultOk);
    }
    if(s->phase == ButtonsCollecting && ticks >= BUTTONS_TIMEOUT_TICKS) {
        return finish_step(s, ResultProblem);
    }
    return ActionNone;
}

// notification_message only queues the sequence, so it is safe under the mutex
static Action handle_tick(CheckApp* app) {
    CheckState* s = &app->s;
    if(s->screen != ScreenStep) return ActionNone;
    uint32_t ticks = s->phase_ticks++;
    switch(s->step) {
    case StepButtons:
        return buttons_tick(s, ticks);
    case StepVibro:
        if(ticks % VIBRO_PERIOD_TICKS == 0) {
            notification_message(app->notification, &sequence_vibro_pulse);
        }
        break;
    case StepLight:
        if(ticks % LIGHT_PERIOD_TICKS == 0) {
            s->light_colour = (ticks / LIGHT_PERIOD_TICKS) % COUNT_OF(light_sequences);
            notification_message(app->notification, light_sequences[s->light_colour]);
        }
        break;
    case StepSound:
        if(ticks % SOUND_PERIOD_TICKS == 0) {
            notification_message(app->notification, &sequence_three_tones);
        }
        break;
    default:
        break;
    }
    return ActionNone;
}

static bool battery_reading_is_due(const CheckApp* app) {
    const CheckState* s = &app->s;
    return s->screen == ScreenStep && s->step == StepBattery &&
           s->phase_ticks % BATTERY_PERIOD_TICKS == 0;
}

/* ------------------------------------------------------------ entry */

static void input_callback(InputEvent* event, void* context) {
    CheckApp* app = context;
    furi_message_queue_put(app->input_queue, event, 0);
}

static CheckApp* check_alloc(void) {
    CheckApp* app = malloc(sizeof(CheckApp));
    memset(app, 0, sizeof(CheckApp));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input_queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->power = furi_record_open(RECORD_POWER);
    app->running = true;
    check_report_load_last(app->storage, &app->s.last);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, check_draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);
    return app;
}

static void check_free(CheckApp* app) {
    step_leave(app);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_POWER);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_message_queue_free(app->input_queue);
    furi_mutex_free(app->mutex);
    free(app);
}

int32_t shqipe_check_app(void* p) {
    UNUSED(p);
    CheckApp* app = check_alloc();

    while(app->running) {
        InputEvent event;
        bool got_input = furi_message_queue_get(app->input_queue, &event, TICK_MS) == FuriStatusOk;
        if(!got_input && battery_reading_is_due(app)) battery_refresh(app);

        check_lock(app);
        Action action = got_input ? handle_input(app, &event) : handle_tick(app);
        check_unlock(app);

        perform(app, action);
        view_port_update(app->view_port);
    }

    check_free(app);
    return 0;
}
