#include <furi.h>
#include <furi_hal_random.h>
#include <gui/view_dispatcher.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <toolbox/saved_struct.h>

#include "ui.h"

typedef struct {
    ViewDispatcher* dispatcher;
    View* view;
    NotificationApp* notifications;
    UcScreen help_from;
    bool animating;
    bool settings_changed;
} UnderclockApp;

static const char* const slots[] = {APP_DATA_PATH("record0.bin"), APP_DATA_PATH("record1.bin")};
enum {
    ProfileMagic = 0xC9,
    ProfileVersion = 1
};

static void load_profile(UcUi* ui) {
    ui->profile = (UcProfile){.sound = 1, .vibration = 1};
    for(int i = 0; i < 2; ++i) {
        UcProfile saved;
        if(saved_struct_load(slots[i], &saved, sizeof(saved), ProfileMagic, ProfileVersion) &&
           saved.sound <= 1 && saved.vibration <= 1 && saved.generation > ui->profile.generation) {
            ui->profile = saved;
        }
    }
    // Returning players already know the controls, including on older saves.
    for(int i = 0; i < UcDifficultyCount; ++i) {
        if(ui->profile.best[i]) ui->profile.briefed = 1;
    }
}

static void save_profile(UcUi* ui) {
    // Keep the last valid slot intact until the new write succeeds.
    UcProfile next = ui->profile;
    ++next.generation;
    ui->save_failed = !saved_struct_save(
        slots[next.generation % 2], &next, sizeof(next), ProfileMagic, ProfileVersion);
    if(!ui->save_failed) ui->profile.generation = next.generation;
}

static void record_score(UcUi* ui) {
    uint32_t* best = &ui->profile.best[ui->game.difficulty];
    if(ui->game.score > *best) {
        *best = ui->game.score;
        ui->new_best = true;
        save_profile(ui);
    } else if(ui->save_failed) {
        save_profile(ui);
    }
}

static const NotificationSequence tap =
    {&message_note_e4, &message_delay_10, &message_sound_off, NULL};
static const NotificationSequence crack = {
    &message_note_c4,
    &message_delay_10,
    &message_note_g3,
    &message_delay_10,
    &message_sound_off,
    NULL};
static const NotificationSequence scrap = {
    &message_note_c5,
    &message_delay_10,
    &message_note_g5,
    &message_delay_25,
    &message_sound_off,
    NULL};
static const NotificationSequence hurt =
    {&message_note_g3, &message_delay_50, &message_sound_off, NULL};
static const NotificationSequence core = {
    &message_note_c5,
    &message_delay_25,
    &message_note_e5,
    &message_delay_25,
    &message_note_g5,
    &message_delay_50,
    &message_sound_off,
    NULL};
static const NotificationSequence victory = {
    &message_note_c5,
    &message_delay_50,
    &message_note_e5,
    &message_delay_50,
    &message_note_g5,
    &message_delay_50,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    NULL};
static const NotificationSequence buzz =
    {&message_vibro_on, &message_delay_25, &message_vibro_off, NULL};
static const NotificationSequence thump =
    {&message_vibro_on, &message_delay_50, &message_vibro_off, NULL};
static const NotificationSequence drain = {NULL};

static void feedback(UnderclockApp* app, const UcUi* ui) {
    const UcEffects* fx = &ui->game.effects;
    bool won = ui->screen == UcVictory;
    if(ui->profile.vibration) {
        if(fx->hurt || fx->core_down)
            notification_message(app->notifications, &thump);
        else if(fx->kills)
            notification_message(app->notifications, &buzz);
    }
    if(!ui->profile.sound) return;
    const NotificationSequence* cue = NULL;
    if(won)
        cue = &victory;
    else if(fx->hurt)
        cue = &hurt;
    else if(fx->core_down || fx->kills > 1)
        cue = &core;
    else if(fx->kills)
        cue = &scrap;
    else if(fx->count && fx->particles[0].kind == UcImpact)
        cue = &tap;
    else if(fx->count)
        cue = &crack;
    if(cue) notification_message(app->notifications, cue);
}

static void tick(void* context) {
    UnderclockApp* app = context;
    if(!app->animating) return;
    UcUi* ui = view_get_model(app->view);
    int last = ui->game.effects.core_down ? UC_BOSS_FRAMES : UC_HIT_FRAMES;
    if(++ui->fx_frame > last) {
        ui->fx_frame = 0;
        app->animating = false;
    }
    view_commit_model(app->view, true);
}

static void draw_game(Canvas* canvas, void* model) {
    uc_draw(canvas, model);
}

static void open_loadout(UcUi* ui) {
    ui->cursor = ui->game.tool;
    ui->screen = UcLoadout;
}

static void select_mode(UcUi* ui) {
    ui->cursor = ui->difficulty;
    ui->screen = UcModeSelect;
}

static void start_run(UcUi* ui) {
    uc_new_run_mode(&ui->game, furi_hal_random_get(), (UcTool)ui->cursor, ui->difficulty);
    ui->new_best = false;
    ui->screen = UcBoard;
}

static int guide_for_room(const UcGame* g) {
    if(g->phase != UcPlaying) return UcGuideWorkshop;
    if(g->floor == uc_floor_count(g->difficulty) && uc_lift_locked(g)) {
        switch(uc_cycle_boss(g->cycle)) {
        case UcFurnace:
            return UcGuideFurnace;
        case UcSwitchboard:
            return UcGuideSwitchboard;
        case UcBreaker:
            return UcGuideBreaker;
        default:
            break;
        }
    }
    if(uc_enemy_threat_eta(g, g->player)) return UcGuideWarnings;
    if(uc_threat_eta(g, g->player)) return UcGuideLasers;
    if(g->alarm_live) return UcGuideCourier;
    return UcGuideBasics;
}

static void open_help(UnderclockApp* app, UcUi* ui) {
    app->help_from = ui->screen;
    ui->help_page = ui->screen == UcPause ? guide_for_room(&ui->game) : UcGuideBasics;
    ui->screen = UcHelp;
}

static void show_game(UcUi* ui) {
    switch(ui->game.phase) {
    case UcPlaying:
        ui->screen = UcBoard;
        break;
    case UcShop:
        ui->screen = UcLift;
        ui->cursor = UcItemCount;
        break;
    case UcWon:
        ui->screen = UcReward;
        ui->cursor = uc_can_take_core(&ui->game, UcDrive)   ? UcDrive :
                     uc_can_take_core(&ui->game, UcPlating) ? UcPlating :
                                                              UcCounter;
        break;
    case UcDead:
        ui->screen = UcResult;
        break;
    }
}

static void open_pause(UcUi* ui) {
    ui->paused_cursor = ui->cursor;
    ui->screen = UcPause;
    ui->cursor = 0;
}

static void resume_run(UcUi* ui) {
    show_game(ui);
    ui->cursor = ui->paused_cursor;
}

static void board_key(UcUi* ui, InputKey key) {
    int dx = 0;
    int dy = 0;
    switch(key) {
    case InputKeyUp:
        dy = -1;
        break;
    case InputKeyDown:
        dy = 1;
        break;
    case InputKeyLeft:
        dx = -1;
        break;
    case InputKeyRight:
        dx = 1;
        break;
    case InputKeyOk:
        break;
    case InputKeyBack:
        if(ui->screen == UcAim) {
            ui->screen = UcBoard;
        } else {
            open_pause(ui);
        }
        return;
    default:
        return;
    }
    if(ui->screen == UcAim) {
        if(ui->game.tool == UcBlast) {
            if(key != InputKeyOk) return;
        } else if(key == InputKeyOk) {
            ui->screen = UcBoard;
            return;
        }
        if(!uc_use_power(&ui->game, dx, dy)) return;
    } else {
        uc_act(&ui->game, dx, dy);
    }
    if(ui->game.phase == UcWon && ui->game.cycle == UC_WIN_CYCLE) {
        ui->screen = UcVictory;
    } else {
        show_game(ui);
    }
}

static void menu_move(int* cursor, InputKey key, int count) {
    if(key == InputKeyUp) *cursor = (*cursor + count - 1) % count;
    if(key == InputKeyDown) *cursor = (*cursor + 1) % count;
}

static void lift_key(UcUi* ui, InputKey key) {
    if(key == InputKeyBack) {
        open_pause(ui);
    } else if(key == InputKeyOk) {
        if(ui->cursor == UcItemCount) {
            uc_descend(&ui->game);
            show_game(ui);
        } else {
            uc_buy(&ui->game, (UcItem)ui->cursor);
        }
    } else {
        menu_move(&ui->cursor, key, UcItemCount + 1);
    }
}

static void open_records(UnderclockApp* app, UcUi* ui) {
    app->help_from = ui->screen;
    ui->screen = UcRecords;
    ui->cursor = 0;
}

static void records_key(UnderclockApp* app, UcUi* ui, InputKey key) {
    if(key == InputKeyBack) {
        ui->screen = app->help_from;
        ui->cursor = 2;
        if(app->settings_changed || ui->save_failed) save_profile(ui);
        app->settings_changed = false;
    } else if(key == InputKeyLeft || key == InputKeyRight) {
        ui->cursor ^= 1;
    } else if(key == InputKeyOk) {
        app->settings_changed = true;
        if(ui->cursor == 0) {
            ui->profile.sound ^= 1;
            if(ui->profile.sound) notification_message(app->notifications, &scrap);
        } else {
            ui->profile.vibration ^= 1;
            if(ui->profile.vibration) notification_message(app->notifications, &buzz);
        }
    }
}

static void pause_key(UnderclockApp* app, UcUi* ui, InputKey key) {
    if(key == InputKeyBack || (key == InputKeyOk && ui->cursor == 0)) {
        resume_run(ui);
    } else if(key == InputKeyOk) {
        if(ui->cursor == 1) {
            open_help(app, ui);
        } else if(ui->cursor == 2) {
            open_records(app, ui);
        } else {
            ui->screen = UcConfirmEnd;
        }
    } else {
        menu_move(&ui->cursor, key, 4);
    }
}

static bool input_game(InputEvent* event, void* context) {
    // Classify OK before acting, even in menus. A press used to start a run
    // must not also become a wait when the button is released on the board.
    if(event->key == InputKeyOk) {
        if(event->type != InputTypeShort && event->type != InputTypeLong) return true;
    } else if(event->type != InputTypePress) {
        return true;
    }

    UnderclockApp* app = context;
    UcUi* ui = view_get_model(app->view);
    InputKey key = event->key;
    bool exit = false;
    ui->fx_frame = 0;
    app->animating = false;
    if(event->type == InputTypeLong) {
        if(ui->screen == UcBoard) {
            if(ui->game.cooldown == 0) {
                ui->screen = UcAim;
            } else {
                ui->game.event = UcCooling;
            }
        }
        view_commit_model(app->view, true);
        return true;
    }
    switch(ui->screen) {
    case UcTitle:
        if(key == InputKeyOk) select_mode(ui);
        if(key == InputKeyLeft) open_records(app, ui);
        if(key == InputKeyRight) open_help(app, ui);
        if(key == InputKeyBack) exit = true;
        break;
    case UcRecords:
        records_key(app, ui, key);
        break;
    case UcModeSelect:
        if(key == InputKeyOk) {
            ui->difficulty = (UcDifficulty)ui->cursor;
            open_loadout(ui);
        } else if(key == InputKeyBack) {
            ui->screen = UcTitle;
        } else {
            menu_move(&ui->cursor, key, UcDifficultyCount);
        }
        break;
    case UcLoadout:
        if(key == InputKeyOk) {
            if(ui->profile.briefed)
                start_run(ui);
            else
                ui->screen = UcBriefing;
        } else if(key == InputKeyBack) {
            select_mode(ui);
        } else {
            menu_move(&ui->cursor, key, UcToolCount);
        }
        break;
    case UcBriefing:
        if(key == InputKeyOk) {
            ui->profile.briefed = 1;
            save_profile(ui);
            start_run(ui);
        } else if(key == InputKeyBack) {
            ui->screen = UcLoadout;
        }
        break;
    case UcHelp:
        if(key == InputKeyUp)
            ui->help_page = (ui->help_page + UC_GUIDE_PAGES - 6) % UC_GUIDE_PAGES;
        if(key == InputKeyDown) ui->help_page = (ui->help_page + 6) % UC_GUIDE_PAGES;
        if(key == InputKeyRight) ui->help_page = (ui->help_page + 1) % UC_GUIDE_PAGES;
        if(key == InputKeyLeft)
            ui->help_page = (ui->help_page + UC_GUIDE_PAGES - 1) % UC_GUIDE_PAGES;
        if(key == InputKeyBack || key == InputKeyOk) ui->screen = app->help_from;
        break;
    case UcBoard:
    case UcAim: {
        int previous = ui->game.turn;
        board_key(ui, key);
        if(ui->game.turn != previous) {
            feedback(app, ui);
            if(ui->game.phase != UcPlaying) record_score(ui);
            if(ui->screen == UcBoard && (ui->game.effects.count || ui->game.effects.hurt)) {
                ui->fx_frame = 1;
                app->animating = true;
            }
        }
        break;
    }
    case UcLift:
        lift_key(ui, key);
        break;
    case UcPause:
        pause_key(app, ui, key);
        break;
    case UcConfirmEnd:
        if(key == InputKeyBack) {
            resume_run(ui);
        } else if(key == InputKeyOk) {
            record_score(ui);
            ui->screen = UcTitle;
        }
        break;
    case UcVictory:
        if(key == InputKeyOk) show_game(ui);
        if(key == InputKeyBack) ui->screen = UcTitle;
        break;
    case UcReward:
        if(key == InputKeyOk) {
            UcCore core = (UcCore)ui->cursor;
            if(uc_can_take_core(&ui->game, core)) {
                uc_take_core(&ui->game, core);
                show_game(ui);
            }
        } else if(key == InputKeyBack) {
            open_pause(ui);
        } else {
            menu_move(&ui->cursor, key, UcCoreCount);
        }
        break;
    case UcResult:
        if(key == InputKeyOk) select_mode(ui);
        if(key == InputKeyBack) ui->screen = UcTitle;
        break;
    }
    view_commit_model(app->view, !exit);
    if(exit) view_dispatcher_stop(app->dispatcher);
    return true;
}

int32_t underclock_app(void* arg) {
    UNUSED(arg);
    UnderclockApp app = {.dispatcher = view_dispatcher_alloc(), .view = view_alloc()};
    app.notifications = furi_record_open(RECORD_NOTIFICATION);
    view_allocate_model(app.view, ViewModelTypeLocking, sizeof(UcUi));
    UcUi* ui = view_get_model(app.view);
    *ui = (UcUi){.screen = UcTitle};
    load_profile(ui);
    view_commit_model(app.view, false);
    view_set_context(app.view, &app);
    view_set_draw_callback(app.view, draw_game);
    view_set_input_callback(app.view, input_game);
    view_dispatcher_set_event_callback_context(app.dispatcher, &app);
    view_dispatcher_set_tick_event_callback(app.dispatcher, tick, furi_ms_to_ticks(45));

    Gui* gui = furi_record_open(RECORD_GUI);
    view_dispatcher_add_view(app.dispatcher, 0, app.view);
    view_dispatcher_attach_to_gui(app.dispatcher, gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(app.dispatcher, 0);
    view_dispatcher_run(app.dispatcher);

    view_dispatcher_remove_view(app.dispatcher, 0);
    view_free(app.view);
    view_dispatcher_free(app.dispatcher);
    furi_record_close(RECORD_GUI);
    // Queued cues point into this FAP. Drain them before unloading its code.
    notification_message_block(app.notifications, &drain);
    furi_record_close(RECORD_NOTIFICATION);
    return 0;
}
