#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/text_input.h>
#include <notification/notification_messages.h>
#include <stdio.h>
#include <string.h>

#include "src/signalmon_types.h"
#include "src/signalmon_species.h"
#include "src/signalmon_game.h"
#include "src/signalmon_save.h"
#include "src/signalmon_scanner.h"
#include "src/signalmon_ui.h"

typedef enum {
    SignalmonTextTargetNone = 0,
    SignalmonTextTargetTrainer,
    SignalmonTextTargetNickname,
} SignalmonTextTarget;

typedef struct {
    SignalmonState* state;
    SignalmonScanner* scanner;
    NotificationApp* notifications;
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* event_queue;
    FuriMutex* mutex;

    /* Optional TextInput overlay via ViewDispatcher */
    ViewDispatcher* text_vd;
    TextInput* text_input;
    SignalmonTextTarget text_target;
    SignalmonScreen text_return_screen;
    char text_buf[SIGNALMON_NICK_MAX_LEN + 1];
    volatile bool text_done;
    bool running;
} SignalmonApp;

typedef enum {
    AppEventInput = 0,
    AppEventTick = 1,
} AppEventType;

typedef struct {
    AppEventType type;
    InputEvent input;
} AppEvent;

static void app_save_auto(SignalmonApp* app) {
    app->state->last_save_status = signalmon_save_write(&app->state->save);
}

static void app_notify_found(SignalmonApp* app, SignalmonRarity rarity) {
    if(!app->state->save.settings.sound_enabled || !app->notifications) return;
    if(rarity >= SignalmonRarityEpic) {
        notification_message(app->notifications, &sequence_success);
    } else if(rarity >= SignalmonRarityRare) {
        notification_message(app->notifications, &sequence_blink_blue_100);
    } else {
        notification_message(app->notifications, &sequence_blink_cyan_100);
    }
}

static void show_message(
    SignalmonState* st,
    SignalmonScreen return_to,
    const char* title,
    const char* l1,
    const char* l2) {
    st->message_return_screen = return_to;
    snprintf(st->message_title, sizeof(st->message_title), "%s", title ? title : "NOTICE");
    snprintf(st->message_line1, sizeof(st->message_line1), "%s", l1 ? l1 : "");
    snprintf(st->message_line2, sizeof(st->message_line2), "%s", l2 ? l2 : "");
    st->screen = SignalmonScreenMessage;
}

static void show_confirm(
    SignalmonState* st,
    SignalmonConfirmKind kind,
    SignalmonScreen return_to,
    const char* l1,
    const char* l2) {
    st->confirm_kind = kind;
    st->confirm_return_screen = return_to;
    st->confirm_cursor = 0; /* Default to Cancel for safety */
    snprintf(st->confirm_line1, sizeof(st->confirm_line1), "%s", l1 ? l1 : "");
    snprintf(st->confirm_line2, sizeof(st->confirm_line2), "%s", l2 ? l2 : "");
    st->screen = SignalmonScreenConfirm;
}

static void draw_callback(Canvas* canvas, void* ctx) {
    SignalmonApp* app = (SignalmonApp*)ctx;
    if(!app || furi_mutex_acquire(app->mutex, 50) != FuriStatusOk) return;
    signalmon_ui_render(canvas, app->state, furi_get_tick());
    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* input_event, void* ctx) {
    SignalmonApp* app = (SignalmonApp*)ctx;
    AppEvent ev = {.type = AppEventInput, .input = *input_event};
    furi_message_queue_put(app->event_queue, &ev, 0);
}

static void text_input_done_cb(void* ctx) {
    SignalmonApp* app = (SignalmonApp*)ctx;
    app->text_done = true;
    view_dispatcher_stop(app->text_vd);
}

static void run_text_input(
    SignalmonApp* app,
    const char* header,
    const char* initial,
    SignalmonTextTarget target,
    SignalmonScreen return_screen) {
    app->text_target = target;
    app->text_return_screen = return_screen;
    app->text_done = false;
    snprintf(app->text_buf, sizeof(app->text_buf), "%s", initial ? initial : "");

    view_port_enabled_set(app->view_port, false);

    app->text_vd = view_dispatcher_alloc();
    app->text_input = text_input_alloc();
    text_input_set_header_text(app->text_input, header);
    text_input_set_result_callback(
        app->text_input, text_input_done_cb, app, app->text_buf, SIGNALMON_NICK_MAX_LEN, false);
    view_dispatcher_add_view(app->text_vd, 0, text_input_get_view(app->text_input));
    view_dispatcher_attach_to_gui(app->text_vd, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(app->text_vd, 0);
    view_dispatcher_run(app->text_vd);

    view_dispatcher_remove_view(app->text_vd, 0);
    text_input_free(app->text_input);
    view_dispatcher_free(app->text_vd);
    app->text_input = NULL;
    app->text_vd = NULL;

    view_port_enabled_set(app->view_port, true);

    if(app->text_done) {
        if(target == SignalmonTextTargetTrainer) {
            signalmon_set_trainer_name(app->state, app->text_buf);
            app_save_auto(app);
        } else if(target == SignalmonTextTargetNickname) {
            signalmon_rename_creature(app->state, app->state->detail_idx, app->text_buf);
            app_save_auto(app);
        }
    }
    app->state->screen = return_screen;
}

static void start_category_scan(SignalmonApp* app, SignalmonCategory cat) {
    SignalmonState* st = app->state;
    uint32_t now = furi_get_tick();
    st->scan_category = cat;
    st->scan_is_demo = st->save.settings.demo_mode;
    st->scan_error_detail = NULL;

    if(signalmon_is_on_cooldown(st, cat, now)) {
        st->scan_state = SignalmonScanStateCooldown;
        st->screen = SignalmonScreenScan;
        return;
    }

    if(cat == SignalmonCatSubGHz && !st->scan_is_demo) {
        st->scan_state = SignalmonScanStateFreqSelect;
        st->screen = SignalmonScreenScan;
        return;
    }

    st->scan_start_ms = now;
    if(st->scan_is_demo) {
        st->scan_state = SignalmonScanStateScanning;
        st->screen = SignalmonScreenScan;
        return;
    }

    const char* err = NULL;
    if(signalmon_scanner_start(
           app->scanner, cat, signalmon_subghz_freq(st->subghz_freq_idx), &err)) {
        st->scan_state = SignalmonScanStateScanning;
    } else {
        st->scan_state = SignalmonScanStateUnavailable;
        st->scan_error_detail = err;
    }
    st->screen = SignalmonScreenScan;
}

static void open_detail_for_idx(SignalmonState* st, uint16_t idx, SignalmonScreen return_to) {
    st->detail_idx = idx;
    st->detail_tab = SignalmonDetailTabInfo;
    st->detail_action_cursor = 0;
    st->detail_form_cursor = st->save.creatures[idx].active_form;
    st->return_screen = return_to;
    st->screen = SignalmonScreenDetail;
}

static void handle_confirm_action(SignalmonApp* app) {
    SignalmonState* st = app->state;
    const char* reason = NULL;

    if(st->confirm_cursor == 0) {
        st->screen = st->confirm_return_screen;
        return;
    }

    switch(st->confirm_kind) {
    case SignalmonConfirmRelease:
        if(signalmon_release_creature(st, st->detail_idx, &reason)) {
            app_save_auto(app);
            show_message(
                st, SignalmonScreenCollection, "RELEASED", "Creature released.", "Pedia kept.");
        } else {
            show_message(
                st, SignalmonScreenDetail, "PROTECTED", reason ? reason : "Cannot release.", "");
        }
        break;

    case SignalmonConfirmConvertDetail: {
        uint16_t sp_id = st->save.creatures[st->detail_idx].species_id;
        uint32_t bits = signalmon_duplicate_bits(signalmon_species_get(sp_id)->rarity);
        if(signalmon_convert_owned_to_bits(st, st->detail_idx, &reason)) {
            app_save_auto(app);
            char bbuf[28];
            snprintf(bbuf, sizeof(bbuf), "Gained +%u Bits!", (unsigned)bits);
            show_message(st, SignalmonScreenCollection, "CONVERTED", bbuf, "Original kept.");
        } else {
            show_message(
                st, SignalmonScreenDetail, "CANNOT CONVERT", reason ? reason : "Not eligible.", "");
        }
        break;
    }

    case SignalmonConfirmConvertDuplicate: {
        uint32_t bits =
            signalmon_duplicate_bits(signalmon_species_get(st->pending.species_id)->rarity);
        signalmon_convert_pending_to_bits(st);
        app_save_auto(app);
        char bbuf[28];
        snprintf(bbuf, sizeof(bbuf), "Gained +%u Bits!", (unsigned)bits);
        show_message(st, SignalmonScreenExplore, "CONVERTED", bbuf, "Original kept.");
        break;
    }

    case SignalmonConfirmBuyItem: {
        SignalmonItemId item = (SignalmonItemId)st->shop_cursor;
        const SignalmonItemDef* def = signalmon_item_get(item);
        if(signalmon_buy_item(st, item, &reason)) {
            app_save_auto(app);
            char bbuf[28];
            snprintf(bbuf, sizeof(bbuf), "Bought 1 %s!", def->short_name);
            char l2[28];
            snprintf(l2, sizeof(l2), "Now own x%u.", (unsigned)st->save.item_counts[item]);
            show_message(st, SignalmonScreenShop, "PURCHASED", bbuf, l2);
        } else {
            show_message(
                st,
                SignalmonScreenShop,
                "CANNOT BUY",
                reason ? reason : "Not enough Bits.",
                "Dupe/Goals earn Bits.");
        }
        break;
    }

    case SignalmonConfirmUseItem: {
        SignalmonItemId item = (SignalmonItemId)st->upgrade_cursor;
        if(signalmon_apply_upgrade(st, st->detail_idx, item, furi_get_tick(), &reason)) {
            app_save_auto(app);
            st->screen = SignalmonScreenUpgrade;
        } else {
            show_message(
                st, SignalmonScreenUpgrade, "UPGRADE", reason ? reason : "Cannot use.", "");
        }
        break;
    }

    case SignalmonConfirmResetSave:
        signalmon_save_delete();
        signalmon_game_init(st);
        st->screen = SignalmonScreenTitle;
        break;

    default:
        st->screen = st->confirm_return_screen;
        break;
    }
}

static void handle_input(SignalmonApp* app, const InputEvent* ev) {
    SignalmonState* st = app->state;
    InputKey key = ev->key;
    uint32_t now = furi_get_tick();

    /* Collection: Long-press Right/Left cycles Sort order cleanly. */
    if(ev->type == InputTypeLong && st->screen == SignalmonScreenCollection) {
        if(key == InputKeyRight) {
            st->col_sort = (SignalmonSort)((st->col_sort + 1) % SignalmonSortCount);
            st->col_cursor = 0;
            st->col_scroll = 0;
            signalmon_rebuild_collection_view(st);
            return;
        } else if(key == InputKeyLeft) {
            st->col_sort =
                (SignalmonSort)((st->col_sort + SignalmonSortCount - 1) % SignalmonSortCount);
            st->col_cursor = 0;
            st->col_scroll = 0;
            signalmon_rebuild_collection_view(st);
            return;
        }
    }

    /* Signalpedia: Long-press OK toggles between List and Grid view cleanly. */
    if(ev->type == InputTypeLong && st->screen == SignalmonScreenSignalpedia &&
       !st->pedia_show_detail) {
        if(key == InputKeyOk) {
            st->pedia_grid_mode ^= 1;
            st->pedia_scroll = (st->pedia_grid_mode) ? (uint16_t)((st->pedia_cursor / 12U) * 12U) :
                                                       st->pedia_cursor;
            if(!st->pedia_grid_mode && st->pedia_scroll + 3 > st->pedia_view_count &&
               st->pedia_view_count > 3) {
                st->pedia_scroll = (uint16_t)(st->pedia_view_count - 3);
            }
            return;
        }
    }

    if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) return;

    switch(st->screen) {
    case SignalmonScreenTitle:
        if(key == InputKeyOk) {
            if(st->save.starter_chosen) {
                st->menu_cursor = 0;
                st->screen = SignalmonScreenMainMenu;
            } else {
                st->starter_step = 0;
                st->starter_cursor = 0;
                st->screen = SignalmonScreenStarter;
            }
        } else if(key == InputKeyBack) {
            app->running = false;
        }
        break;

    case SignalmonScreenStarter:
        if(st->starter_step == 0) {
            if(key == InputKeyLeft || key == InputKeyRight) {
                run_text_input(
                    app,
                    "Trainer Name",
                    st->save.trainer_name,
                    SignalmonTextTargetTrainer,
                    SignalmonScreenStarter);
            } else if(key == InputKeyOk) {
                st->starter_step = 1;
            } else if(key == InputKeyBack) {
                st->screen = SignalmonScreenTitle;
            }
        } else if(st->starter_step == 1) {
            if(key == InputKeyLeft) {
                st->starter_cursor = (st->starter_cursor + 3) % 4;
            } else if(key == InputKeyRight) {
                st->starter_cursor = (st->starter_cursor + 1) % 4;
            } else if(key == InputKeyOk) {
                signalmon_choose_starter(st, (SignalmonCategory)st->starter_cursor);
                app_save_auto(app);
                st->tutorial_prompt_cursor = 0;
                st->starter_step = 2;
            } else if(key == InputKeyBack) {
                st->starter_step = 0;
            }
        } else {
            if(key == InputKeyUp || key == InputKeyDown) {
                st->tutorial_prompt_cursor ^= 1;
            } else if(key == InputKeyOk) {
                if(st->tutorial_prompt_cursor == 0) {
                    st->tutorial_page = 0;
                    st->screen = SignalmonScreenTutorial;
                } else {
                    st->menu_cursor = 0;
                    st->screen = SignalmonScreenMainMenu;
                }
            } else if(key == InputKeyBack) {
                st->menu_cursor = 0;
                st->screen = SignalmonScreenMainMenu;
            }
        }
        break;

    case SignalmonScreenTutorial:
        if(key == InputKeyOk || key == InputKeyRight) {
            if(st->tutorial_page < 2) {
                st->tutorial_page++;
            } else {
                st->menu_cursor = 0;
                st->screen = SignalmonScreenMainMenu;
            }
        } else if(key == InputKeyLeft && st->tutorial_page > 0) {
            st->tutorial_page--;
        } else if(key == InputKeyBack) {
            st->menu_cursor = 0;
            st->screen = SignalmonScreenMainMenu;
        }
        break;

    case SignalmonScreenMainMenu:
        if(key == InputKeyUp) {
            st->menu_cursor = (st->menu_cursor + 6) % 7;
            if(st->menu_cursor < st->menu_scroll) st->menu_scroll = st->menu_cursor;
            if(st->menu_cursor >= st->menu_scroll + 5) st->menu_scroll = st->menu_cursor - 4;
        } else if(key == InputKeyDown) {
            st->menu_cursor = (st->menu_cursor + 1) % 7;
            if(st->menu_cursor < st->menu_scroll) st->menu_scroll = st->menu_cursor;
            if(st->menu_cursor >= st->menu_scroll + 5) st->menu_scroll = st->menu_cursor - 4;
        } else if(key == InputKeyOk) {
            switch(st->menu_cursor) {
            case 0:
                st->menu_cursor = 0;
                st->screen = SignalmonScreenExplore;
                break;
            case 1:
                st->col_selecting_for_team = 0;
                signalmon_rebuild_collection_view(st);
                st->screen = SignalmonScreenCollection;
                break;
            case 2:
                st->team_mode = 0;
                st->team_cursor = 0;
                st->screen = SignalmonScreenTeam;
                break;
            case 3:
                st->pedia_show_detail = 0;
                signalmon_rebuild_pedia_view(st);
                st->screen = SignalmonScreenSignalpedia;
                break;
            case 4:
                st->shop_cursor = 0;
                st->screen = SignalmonScreenShop;
                break;
            case 5:
                st->goals_cursor = 0;
                st->goals_scroll = 0;
                st->screen = SignalmonScreenGoals;
                break;
            case 6:
                st->settings_cursor = 0;
                st->screen = SignalmonScreenSettings;
                break;
            }
        } else if(key == InputKeyBack) {
            st->screen = SignalmonScreenTitle;
        }
        break;

    case SignalmonScreenExplore:
        if(key == InputKeyUp) {
            st->menu_cursor = (st->menu_cursor + 3) % 4;
        } else if(key == InputKeyDown) {
            st->menu_cursor = (st->menu_cursor + 1) % 4;
        } else if(key == InputKeyOk) {
            start_category_scan(app, (SignalmonCategory)st->menu_cursor);
        } else if(key == InputKeyBack) {
            st->menu_cursor = 0;
            st->screen = SignalmonScreenMainMenu;
        }
        break;

    case SignalmonScreenScan:
        if(key == InputKeyBack) {
            signalmon_scanner_stop(app->scanner);
            st->screen = SignalmonScreenExplore;
            break;
        }
        if(st->scan_state == SignalmonScanStateFreqSelect) {
            if(key == InputKeyLeft) {
                st->subghz_freq_idx = (st->subghz_freq_idx + SIGNALMON_SUBGHZ_FREQ_COUNT - 1) %
                                      SIGNALMON_SUBGHZ_FREQ_COUNT;
            } else if(key == InputKeyRight) {
                st->subghz_freq_idx = (st->subghz_freq_idx + 1) % SIGNALMON_SUBGHZ_FREQ_COUNT;
            } else if(key == InputKeyOk) {
                const char* err = NULL;
                st->scan_start_ms = now;
                if(signalmon_scanner_start(
                       app->scanner,
                       SignalmonCatSubGHz,
                       signalmon_subghz_freq(st->subghz_freq_idx),
                       &err)) {
                    st->scan_state = SignalmonScanStateScanning;
                } else {
                    st->scan_state = SignalmonScanStateUnavailable;
                    st->scan_error_detail = err;
                }
            }
        } else if(
            st->scan_state == SignalmonScanStateScanning && st->scan_is_demo &&
            key == InputKeyOk) {
            signalmon_trigger_encounter(st, st->scan_category, true, now);
            app_notify_found(app, signalmon_species_get(st->pending.species_id)->rarity);
        } else if(
            (st->scan_state == SignalmonScanStateTimeout ||
             st->scan_state == SignalmonScanStateUnsupported ||
             st->scan_state == SignalmonScanStateUnidentified) &&
            key == InputKeyOk) {
            start_category_scan(app, st->scan_category);
        }
        break;

    case SignalmonScreenDiscovery:
        if(st->disc_stage != SignalmonDiscStageReveal) {
            if(key == InputKeyOk) {
                st->disc_stage = SignalmonDiscStageReveal;
            } else if(key == InputKeyBack) {
                st->screen = SignalmonScreenExplore;
            }
            break;
        }
        if(key == InputKeyLeft && !st->pending_is_duplicate && !st->pending_storage_full) {
            if(signalmon_keep_pending(st)) {
                app_save_auto(app);
                open_detail_for_idx(st, st->last_revealed_idx, SignalmonScreenExplore);
            }
        } else if(key == InputKeyOk) {
            if(st->pending_is_duplicate || st->pending_storage_full) {
                st->dup_cursor = 0;
                st->screen = SignalmonScreenDuplicate;
            } else {
                signalmon_keep_pending(st);
                app_save_auto(app);
                st->screen = SignalmonScreenExplore;
            }
        } else if(key == InputKeyBack) {
            if(!st->pending_storage_full && !st->pending_is_duplicate) {
                signalmon_keep_pending(st);
                app_save_auto(app);
            }
            st->screen = SignalmonScreenExplore;
        }
        break;

    case SignalmonScreenDuplicate:
        if(key == InputKeyUp || key == InputKeyDown) {
            st->dup_cursor ^= 1;
        } else if(key == InputKeyOk) {
            if(st->dup_cursor == 0) {
                if(st->pending_storage_full) {
                    show_message(
                        st,
                        SignalmonScreenDuplicate,
                        "STORAGE FULL",
                        "Box is at 200/200.",
                        "Convert or cancel.");
                } else {
                    signalmon_keep_pending(st);
                    app_save_auto(app);
                    show_message(
                        st,
                        SignalmonScreenExplore,
                        "KEPT!",
                        "Added duplicate to",
                        "your collection.");
                }
            } else {
                uint32_t bits = signalmon_duplicate_bits(
                    signalmon_species_get(st->pending.species_id)->rarity);
                char l2[28];
                snprintf(l2, sizeof(l2), "Convert for +%u Bits?", (unsigned)bits);
                show_confirm(
                    st,
                    SignalmonConfirmConvertDuplicate,
                    SignalmonScreenDuplicate,
                    "Original stays safe.",
                    l2);
            }
        } else if(key == InputKeyBack) {
            st->screen = SignalmonScreenExplore;
        }
        break;

    case SignalmonScreenCollection:
        if(key == InputKeyUp && st->col_view_count > 0) {
            if(st->col_cursor > 0) {
                st->col_cursor--;
                if(st->col_cursor < st->col_scroll) st->col_scroll = st->col_cursor;
            }
        } else if(key == InputKeyDown && st->col_view_count > 0) {
            if(st->col_cursor + 1 < st->col_view_count) {
                st->col_cursor++;
                if(st->col_cursor >= st->col_scroll + 3) st->col_scroll = st->col_cursor - 2;
            }
        } else if(key == InputKeyLeft) {
            st->col_filter = (SignalmonFilter)((st->col_filter + SignalmonFilterCount - 1) %
                                               SignalmonFilterCount);
            st->col_cursor = 0;
            st->col_scroll = 0;
            signalmon_rebuild_collection_view(st);
        } else if(key == InputKeyRight) {
            st->col_filter = (SignalmonFilter)((st->col_filter + 1) % SignalmonFilterCount);
            st->col_cursor = 0;
            st->col_scroll = 0;
            signalmon_rebuild_collection_view(st);
        } else if(key == InputKeyOk && st->col_view_count > 0) {
            uint16_t idx = st->col_view_indices[st->col_cursor];
            if(st->col_selecting_for_team) {
                if(signalmon_team_assign(st, st->col_team_target_slot, idx)) {
                    app_save_auto(app);
                    st->col_selecting_for_team = 0;
                    st->screen = SignalmonScreenTeam;
                } else {
                    show_message(
                        st,
                        SignalmonScreenCollection,
                        "ALREADY ON TEAM",
                        "Pick another creature.",
                        "");
                }
            } else {
                open_detail_for_idx(st, idx, SignalmonScreenCollection);
            }
        } else if(key == InputKeyBack) {
            if(st->col_selecting_for_team) {
                st->col_selecting_for_team = 0;
                st->screen = SignalmonScreenTeam;
            } else {
                /* Cycle sort briefly via Up/Back? No — keep Back cleanly returning to Menu. */
                st->menu_cursor = 1;
                st->screen = SignalmonScreenMainMenu;
            }
        }
        break;

    case SignalmonScreenDetail:
        if(key == InputKeyLeft) {
            st->detail_tab = (SignalmonDetailTab)((st->detail_tab + SignalmonDetailTabCount - 1) %
                                                  SignalmonDetailTabCount);
        } else if(key == InputKeyRight) {
            st->detail_tab = (SignalmonDetailTab)((st->detail_tab + 1) % SignalmonDetailTabCount);
        } else if(key == InputKeyBack) {
            st->screen = st->return_screen;
        } else if(st->detail_tab == SignalmonDetailTabForms) {
            if(key == InputKeyUp) {
                st->detail_form_cursor =
                    (st->detail_form_cursor + SIGNALMON_FORM_COUNT - 1) % SIGNALMON_FORM_COUNT;
            } else if(key == InputKeyDown) {
                st->detail_form_cursor = (st->detail_form_cursor + 1) % SIGNALMON_FORM_COUNT;
            } else if(key == InputKeyOk) {
                const char* reason = NULL;
                if(signalmon_set_creature_form(
                       st, st->detail_idx, st->detail_form_cursor, &reason)) {
                    app_save_auto(app);
                    show_message(
                        st,
                        SignalmonScreenDetail,
                        "FORM SET",
                        signalmon_form_name(st->detail_form_cursor),
                        "Form equipped!");
                } else {
                    char req[28];
                    snprintf(
                        req,
                        sizeof(req),
                        "Reach Lv %u to unlock.",
                        (unsigned)signalmon_form_unlock_level(st->detail_form_cursor));
                    show_message(
                        st, SignalmonScreenDetail, "FORM LOCKED", reason ? reason : "Locked.", req);
                }
            }
        } else if(st->detail_tab == SignalmonDetailTabActions) {
            if(key == InputKeyUp) {
                st->detail_action_cursor = (st->detail_action_cursor + 5) % 6;
            } else if(key == InputKeyDown) {
                st->detail_action_cursor = (st->detail_action_cursor + 1) % 6;
            } else if(key == InputKeyOk) {
                const char* reason = NULL;
                if(st->detail_action_cursor == 0) {
                    st->upgrade_cursor = 0;
                    st->upgrade_stage = SignalmonUpgradeStageSelect;
                    st->screen = SignalmonScreenUpgrade;
                } else if(st->detail_action_cursor == 1) {
                    uint8_t ts = signalmon_find_team_slot(st, st->detail_idx);
                    if(ts != SIGNALMON_NO_SLOT) {
                        signalmon_team_remove_slot(st, ts);
                        app_save_auto(app);
                    } else {
                        bool placed = false;
                        for(uint8_t s = 0; s < SIGNALMON_TEAM_SIZE; s++) {
                            if(st->save.team_indices[s] == SIGNALMON_NO_SLOT) {
                                signalmon_team_assign(st, s, st->detail_idx);
                                placed = true;
                                break;
                            }
                        }
                        if(placed) {
                            app_save_auto(app);
                            show_message(
                                st,
                                SignalmonScreenDetail,
                                "TEAM UPDATED",
                                "Added to active team!",
                                "");
                        } else {
                            show_message(
                                st,
                                SignalmonScreenDetail,
                                "TEAM FULL",
                                "Remove a slot first",
                                "in Team screen.");
                        }
                    }
                } else if(st->detail_action_cursor == 2) {
                    signalmon_toggle_favorite(st, st->detail_idx);
                    app_save_auto(app);
                } else if(st->detail_action_cursor == 3) {
                    const char* cur =
                        signalmon_instance_display_name(&st->save.creatures[st->detail_idx]);
                    run_text_input(
                        app, "Nickname", cur, SignalmonTextTargetNickname, SignalmonScreenDetail);
                } else if(st->detail_action_cursor == 4) {
                    if(signalmon_can_convert_owned(st, st->detail_idx, &reason)) {
                        uint16_t sp_id = st->save.creatures[st->detail_idx].species_id;
                        uint32_t bits =
                            signalmon_duplicate_bits(signalmon_species_get(sp_id)->rarity);
                        char l2[28];
                        snprintf(l2, sizeof(l2), "Convert for +%u Bits?", (unsigned)bits);
                        show_confirm(
                            st,
                            SignalmonConfirmConvertDetail,
                            SignalmonScreenDetail,
                            "Duplicate copy only.",
                            l2);
                    } else {
                        show_message(
                            st,
                            SignalmonScreenDetail,
                            "CANNOT CONVERT",
                            reason ? reason : "Protected.",
                            "");
                    }
                } else if(st->detail_action_cursor == 5) {
                    if(signalmon_can_release(st, st->detail_idx, &reason)) {
                        show_confirm(
                            st,
                            SignalmonConfirmRelease,
                            SignalmonScreenDetail,
                            signalmon_instance_display_name(&st->save.creatures[st->detail_idx]),
                            "Release permanently?");
                    } else {
                        show_message(
                            st,
                            SignalmonScreenDetail,
                            "PROTECTED",
                            reason ? reason : "Cannot release.",
                            "");
                    }
                }
            }
        }
        break;

    case SignalmonScreenUpgrade:
        if(st->upgrade_stage == SignalmonUpgradeStageAnim) {
            if(key == InputKeyOk) {
                st->upgrade_stage = SignalmonUpgradeStageResult;
            }
            break;
        }
        if(st->upgrade_stage == SignalmonUpgradeStageResult) {
            if(key == InputKeyOk || key == InputKeyBack) {
                st->upgrade_stage = SignalmonUpgradeStageSelect;
                st->screen = SignalmonScreenDetail;
            }
            break;
        }
        if(key == InputKeyBack) {
            st->screen = SignalmonScreenDetail;
            break;
        }
        if(st->detail_idx < st->save.creature_count &&
           st->save.creatures[st->detail_idx].level >= SIGNALMON_MAX_LEVEL) {
            if(key == InputKeyOk) {
                st->screen = SignalmonScreenDetail;
            }
            break;
        }
        if(!signalmon_has_any_upgrade_item(st)) {
            if(key == InputKeyOk) {
                st->shop_cursor = 0;
                st->screen = SignalmonScreenShop;
            }
            break;
        }
        if(key == InputKeyUp) {
            st->upgrade_cursor =
                (st->upgrade_cursor + SignalmonItemCount - 1) % SignalmonItemCount;
        } else if(key == InputKeyDown) {
            st->upgrade_cursor = (st->upgrade_cursor + 1) % SignalmonItemCount;
        } else if(key == InputKeyOk) {
            SignalmonItemId item = (SignalmonItemId)st->upgrade_cursor;
            if(st->save.item_counts[item] == 0) {
                show_message(
                    st,
                    SignalmonScreenUpgrade,
                    "OUT OF ITEM",
                    "None in your bag.",
                    "Visit Shop for more.");
            } else {
                const SignalmonItemDef* def = signalmon_item_get(item);
                const SignalmonInstance* inst = &st->save.creatures[st->detail_idx];
                char l1[28], l2[28];
                snprintf(l1, sizeof(l1), "Use %s?", def->short_name);
                snprintf(
                    l2,
                    sizeof(l2),
                    "%s +%u XP",
                    signalmon_instance_display_name(inst),
                    (unsigned)def->xp);
                show_confirm(st, SignalmonConfirmUseItem, SignalmonScreenUpgrade, l1, l2);
            }
        }
        break;

    case SignalmonScreenShop:
        if(key == InputKeyUp) {
            st->shop_cursor = (st->shop_cursor + SignalmonItemCount - 1) % SignalmonItemCount;
        } else if(key == InputKeyDown) {
            st->shop_cursor = (st->shop_cursor + 1) % SignalmonItemCount;
        } else if(key == InputKeyOk) {
            SignalmonItemId item = (SignalmonItemId)st->shop_cursor;
            const SignalmonItemDef* def = signalmon_item_get(item);
            if(st->save.signal_bits < def->price) {
                show_message(
                    st,
                    SignalmonScreenShop,
                    "NEED BITS",
                    "Not enough Bits.",
                    "Dupe/Goals earn Bits.");
            } else {
                char l1[28], l2[28];
                snprintf(l1, sizeof(l1), "Buy %s?", def->short_name);
                snprintf(
                    l2, sizeof(l2), "Cost %uB (+%u XP)", (unsigned)def->price, (unsigned)def->xp);
                show_confirm(st, SignalmonConfirmBuyItem, SignalmonScreenShop, l1, l2);
            }
        } else if(key == InputKeyBack) {
            st->menu_cursor = 4;
            st->screen = SignalmonScreenMainMenu;
        }
        break;

    case SignalmonScreenGoals:
        if(key == InputKeyUp && st->goals_cursor > 0) {
            st->goals_cursor--;
            if(st->goals_cursor < st->goals_scroll) st->goals_scroll = st->goals_cursor;
        } else if(key == InputKeyDown && st->goals_cursor + 1 < SignalmonGoalCount) {
            st->goals_cursor++;
            if(st->goals_cursor >= st->goals_scroll + 4) st->goals_scroll = st->goals_cursor - 3;
        } else if(key == InputKeyOk) {
            SignalmonGoalId g = (SignalmonGoalId)st->goals_cursor;
            const char* reason = NULL;
            if(signalmon_claim_goal(st, g, &reason)) {
                app_save_auto(app);
                char l2[28];
                snprintf(l2, sizeof(l2), "Reward: %s", signalmon_goal_reward_text(g));
                show_message(
                    st, SignalmonScreenGoals, "GOAL CLAIMED!", signalmon_goal_title(g), l2);
            } else if(signalmon_goal_status(st, g) == SignalmonGoalClaimed) {
                show_message(st, SignalmonScreenGoals, "CLAIMED", "Already claimed once.", "");
            } else {
                uint16_t cur = 0, target = 1;
                signalmon_goal_progress(st, g, &cur, &target);
                char pbuf[28];
                snprintf(pbuf, sizeof(pbuf), "Progress: %u/%u", (unsigned)cur, (unsigned)target);
                show_message(
                    st, SignalmonScreenGoals, "IN PROGRESS", signalmon_goal_title(g), pbuf);
            }
        } else if(key == InputKeyBack) {
            st->menu_cursor = 5;
            st->screen = SignalmonScreenMainMenu;
        }
        break;

    case SignalmonScreenTeam:
        if(st->team_mode == 0) {
            if(key == InputKeyUp) {
                st->team_cursor =
                    (st->team_cursor + SIGNALMON_TEAM_SIZE - 1) % SIGNALMON_TEAM_SIZE;
            } else if(key == InputKeyDown) {
                st->team_cursor = (st->team_cursor + 1) % SIGNALMON_TEAM_SIZE;
            } else if(key == InputKeyOk) {
                if(st->save.team_indices[st->team_cursor] == SIGNALMON_NO_SLOT) {
                    st->col_selecting_for_team = 1;
                    st->col_team_target_slot = st->team_cursor;
                    signalmon_rebuild_collection_view(st);
                    st->screen = SignalmonScreenCollection;
                } else {
                    st->team_mode = 1;
                    st->team_action_cursor = 0;
                }
            } else if(key == InputKeyBack) {
                st->menu_cursor = 2;
                st->screen = SignalmonScreenMainMenu;
            }
        } else {
            if(key == InputKeyUp) {
                st->team_action_cursor = (st->team_action_cursor + 4) % 5;
            } else if(key == InputKeyDown) {
                st->team_action_cursor = (st->team_action_cursor + 1) % 5;
            } else if(key == InputKeyOk) {
                uint8_t s = st->team_cursor;
                if(st->team_action_cursor == 0) {
                    open_detail_for_idx(st, st->save.team_indices[s], SignalmonScreenTeam);
                    st->team_mode = 0;
                } else if(st->team_action_cursor == 1) {
                    st->col_selecting_for_team = 1;
                    st->col_team_target_slot = s;
                    st->team_mode = 0;
                    signalmon_rebuild_collection_view(st);
                    st->screen = SignalmonScreenCollection;
                } else if(st->team_action_cursor == 2 && s > 0) {
                    signalmon_team_swap(st, s, s - 1);
                    st->team_cursor = s - 1;
                    app_save_auto(app);
                    st->team_mode = 0;
                } else if(st->team_action_cursor == 3 && (uint32_t)(s + 1) < SIGNALMON_TEAM_SIZE) {
                    signalmon_team_swap(st, s, s + 1);
                    st->team_cursor = s + 1;
                    app_save_auto(app);
                    st->team_mode = 0;
                } else if(st->team_action_cursor == 4) {
                    signalmon_team_remove_slot(st, s);
                    app_save_auto(app);
                    st->team_mode = 0;
                }
            } else if(key == InputKeyBack) {
                st->team_mode = 0;
            }
        }
        break;

    case SignalmonScreenSignalpedia:
        if(st->pedia_show_detail) {
            if(key == InputKeyBack || key == InputKeyOk) {
                st->pedia_show_detail = 0;
            }
            break;
        }
        if(st->pedia_grid_mode) {
            /* 6x2 grid view navigation */
            if(key == InputKeyLeft && st->pedia_cursor > 0) {
                st->pedia_cursor--;
            } else if(key == InputKeyRight && st->pedia_cursor + 1 < st->pedia_view_count) {
                st->pedia_cursor++;
            } else if(key == InputKeyUp && st->pedia_cursor >= 6) {
                st->pedia_cursor -= 6;
            } else if(key == InputKeyDown && st->pedia_cursor + 6 < st->pedia_view_count) {
                st->pedia_cursor += 6;
            } else if(key == InputKeyOk && st->pedia_view_count > 0) {
                st->pedia_show_detail = 1;
            } else if(key == InputKeyBack) {
                st->pedia_grid_mode = 0;
                st->pedia_scroll = (st->pedia_cursor >= 2) ? (uint16_t)(st->pedia_cursor - 2) : 0;
            }
            st->pedia_scroll = (uint16_t)((st->pedia_cursor / 12U) * 12U);
            break;
        }
        if(key == InputKeyUp && st->pedia_cursor > 0) {
            st->pedia_cursor--;
            if(st->pedia_cursor < st->pedia_scroll) st->pedia_scroll = st->pedia_cursor;
        } else if(key == InputKeyDown && st->pedia_cursor + 1 < st->pedia_view_count) {
            st->pedia_cursor++;
            if(st->pedia_cursor >= st->pedia_scroll + 3) st->pedia_scroll = st->pedia_cursor - 2;
        } else if(key == InputKeyLeft) {
            /* Cycle All, NFC, RFID, IR, SubGHz (skip Favorites filter in Pedia) */
            if(st->pedia_filter == SignalmonFilterAll)
                st->pedia_filter = SignalmonFilterSubGHz;
            else
                st->pedia_filter = (SignalmonFilter)(st->pedia_filter - 1);
            st->pedia_cursor = 0;
            st->pedia_scroll = 0;
            signalmon_rebuild_pedia_view(st);
        } else if(key == InputKeyRight) {
            if(st->pedia_filter >= SignalmonFilterSubGHz)
                st->pedia_filter = SignalmonFilterAll;
            else
                st->pedia_filter = (SignalmonFilter)(st->pedia_filter + 1);
            st->pedia_cursor = 0;
            st->pedia_scroll = 0;
            signalmon_rebuild_pedia_view(st);
        } else if(key == InputKeyOk && st->pedia_view_count > 0) {
            st->pedia_show_detail = 1;
        } else if(key == InputKeyBack) {
            st->menu_cursor = 3;
            st->screen = SignalmonScreenMainMenu;
        }
        break;

    case SignalmonScreenSettings:
        if(key == InputKeyUp) {
            st->settings_cursor = (st->settings_cursor + 5) % 6;
        } else if(key == InputKeyDown) {
            st->settings_cursor = (st->settings_cursor + 1) % 6;
        } else if(key == InputKeyOk) {
            if(st->settings_cursor == 0) {
                st->save.settings.animations_enabled ^= 1;
                app_save_auto(app);
            } else if(st->settings_cursor == 1) {
                st->save.settings.sound_enabled ^= 1;
                app_save_auto(app);
            } else if(st->settings_cursor == 2) {
                st->save.settings.demo_mode ^= 1;
                app_save_auto(app);
            } else if(st->settings_cursor == 3) {
                run_text_input(
                    app,
                    "Trainer Name",
                    st->save.trainer_name,
                    SignalmonTextTargetTrainer,
                    SignalmonScreenSettings);
            } else if(st->settings_cursor == 4) {
                st->tutorial_page = 0;
                st->screen = SignalmonScreenTutorial;
            } else if(st->settings_cursor == 5) {
                show_confirm(
                    st,
                    SignalmonConfirmResetSave,
                    SignalmonScreenSettings,
                    "Erase ALL progress?",
                    "Cannot be undone!");
            }
        } else if(key == InputKeyBack) {
            st->menu_cursor = 6;
            st->screen = SignalmonScreenMainMenu;
        }
        break;

    case SignalmonScreenConfirm:
        if(key == InputKeyLeft || key == InputKeyRight) {
            st->confirm_cursor ^= 1;
        } else if(key == InputKeyOk) {
            handle_confirm_action(app);
        } else if(key == InputKeyBack) {
            st->screen = st->confirm_return_screen;
        }
        break;

    case SignalmonScreenMessage:
        if(key == InputKeyOk || key == InputKeyBack) {
            st->screen = st->message_return_screen;
        }
        break;

    default:
        break;
    }
}

static void handle_tick(SignalmonApp* app) {
    SignalmonState* st = app->state;
    uint32_t now = furi_get_tick();
    st->anim_tick++;

    if(st->screen == SignalmonScreenScan) {
        if(st->scan_state == SignalmonScanStateCooldown) {
            if(!signalmon_is_on_cooldown(st, st->scan_category, now)) {
                start_category_scan(app, st->scan_category);
            }
        } else if(st->scan_state == SignalmonScanStateScanning && !st->scan_is_demo) {
            SignalmonScannerEvent ev = signalmon_scanner_poll(app->scanner);
            if(ev == SignalmonScannerEventDetected) {
                uint32_t sig_hash = signalmon_scanner_take_hash(app->scanner);
                signalmon_scanner_stop(app->scanner);
                if(sig_hash != 0) {
                    signalmon_trigger_deterministic_encounter(
                        st, st->scan_category, sig_hash, now);
                    app_notify_found(app, signalmon_species_get(st->pending.species_id)->rarity);
                } else {
                    st->scan_state = SignalmonScanStateUnidentified;
                }
            } else if(ev == SignalmonScannerEventUnidentified) {
                signalmon_scanner_stop(app->scanner);
                st->scan_state = SignalmonScanStateUnidentified;
            } else if(ev == SignalmonScannerEventUnsupported) {
                signalmon_scanner_stop(app->scanner);
                st->scan_state = SignalmonScanStateUnsupported;
            } else if(ev == SignalmonScannerEventUnavailable) {
                signalmon_scanner_stop(app->scanner);
                st->scan_state = SignalmonScanStateUnavailable;
            } else if((now - st->scan_start_ms) >= SIGNALMON_SCAN_TIMEOUT_MS) {
                signalmon_scanner_stop(app->scanner);
                st->scan_state = SignalmonScanStateTimeout;
            }
        }
    } else if(st->screen == SignalmonScreenDiscovery && st->save.settings.animations_enabled) {
        uint32_t elapsed = now - st->disc_stage_ms;
        if(st->disc_stage == SignalmonDiscStageDetected && elapsed >= 650) {
            st->disc_stage = SignalmonDiscStageAnimate;
            st->disc_stage_ms = now;
        } else if(st->disc_stage == SignalmonDiscStageAnimate && elapsed >= 750) {
            st->disc_stage = SignalmonDiscStageSilhouette;
            st->disc_stage_ms = now;
        } else if(st->disc_stage == SignalmonDiscStageSilhouette && elapsed >= 750) {
            st->disc_stage = SignalmonDiscStageReveal;
            st->disc_stage_ms = now;
        }
    } else if(st->screen == SignalmonScreenUpgrade && st->upgrade_stage == SignalmonUpgradeStageAnim) {
        if((now - st->upgrade_anim_ms) >= 750) {
            st->upgrade_stage = SignalmonUpgradeStageResult;
        }
    }
}

int32_t signalmon_app(void* p) {
    UNUSED(p);

    SignalmonApp* app = malloc(sizeof(SignalmonApp));
    if(!app) return -1;
    memset(app, 0, sizeof(SignalmonApp));

    app->state = malloc(sizeof(SignalmonState));
    if(!app->state) {
        free(app);
        return -1;
    }

    signalmon_rng_seed(furi_get_tick() ^ (uint32_t)(uintptr_t)app);
    signalmon_game_init(app->state);
    app->state->last_save_status = signalmon_save_load(&app->state->save);
    if(app->state->last_save_status == SignalmonSaveStatusMigratedV1 ||
       app->state->last_save_status == SignalmonSaveStatusMigratedV2) {
        signalmon_rebuild_collection_view(app->state);
        signalmon_rebuild_pedia_view(app->state);
        app_save_auto(app);
    } else if(
        app->state->last_save_status == SignalmonSaveStatusOk ||
        app->state->last_save_status == SignalmonSaveStatusRecoveredBackup) {
        signalmon_rebuild_collection_view(app->state);
        signalmon_rebuild_pedia_view(app->state);
    }

    app->scanner = signalmon_scanner_alloc();
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->event_queue = furi_message_queue_alloc(16, sizeof(AppEvent));
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);

    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    app->running = true;
    AppEvent ev;

    if(app->state->last_save_status == SignalmonSaveStatusCorrupt) {
        show_message(
            app->state,
            SignalmonScreenTitle,
            "SAVE CORRUPT",
            "Starting fresh game.",
            "Old file unreadable.");
    } else if(app->state->last_save_status == SignalmonSaveStatusRecoveredBackup) {
        show_message(
            app->state,
            SignalmonScreenTitle,
            "BACKUP LOADED",
            "Primary save damaged.",
            "Restored backup save.");
    } else if(app->state->last_save_status == SignalmonSaveStatusNoSD) {
        show_message(
            app->state,
            SignalmonScreenTitle,
            "NO SD CARD",
            "Playing in memory.",
            "Insert SD to save.");
    }

    while(app->running) {
        FuriStatus st = furi_message_queue_get(app->event_queue, &ev, 250);
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(st == FuriStatusOk && ev.type == AppEventInput) {
            handle_input(app, &ev.input);
        } else {
            handle_tick(app);
        }
        furi_mutex_release(app->mutex);
        view_port_update(app->view_port);
    }

    signalmon_scanner_stop(app->scanner);
    signalmon_scanner_free(app->scanner);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->event_queue);
    furi_mutex_free(app->mutex);
    free(app->state);
    free(app);
    return 0;
}
