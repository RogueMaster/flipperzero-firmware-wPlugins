#include "keymap.h"
#include "option_choice.h"
#include "option_list_fake.h"
#include "test.h"

static const Layout keymap_test_layout = {
    .cells =
        {
            [ButtonUp] =
                {[LayoutGestureTap] = {.action = ActionSend},
                 [LayoutGestureHold] = {.action = ActionSend}},
            [ButtonDown] =
                {[LayoutGestureTap] = {.action = ActionSend},
                 [LayoutGestureHold] = {.action = ActionSend}},
            [ButtonLeft] =
                {[LayoutGestureTap] = {.action = ActionSend},
                 [LayoutGestureHold] = {.action = ActionSend}},
            [ButtonRight] =
                {[LayoutGestureTap] = {.action = ActionSend},
                 [LayoutGestureHold] = {.action = ActionSend}},
            [ButtonOk] =
                {[LayoutGestureTap] = {.action = ActionSend},
                 [LayoutGestureHold] = {.action = ActionVoiceStart}},
        },
};

static const Layout keymap_test_other_layout = {
    .cells =
        {
            [ButtonUp] =
                {[LayoutGestureTap] =
                     {.action = ActionSend, .keys = KEY_SEQUENCE(TransportKeyControlL)},
                 [LayoutGestureHold] =
                     {.action = ActionSend,
                      .keys = KEY_SEQUENCE(
                          TransportKeyControlX,
                          TransportKeyControlO,
                          TransportKeyControlP)}},
            [ButtonBack] =
                {[LayoutGestureTap] =
                     {.action = ActionSend, .keys = KEY_SEQUENCE(TransportKeyEnter)},
                 [LayoutGestureHold] =
                     {.action = ActionSend,
                      .keys = KEY_SEQUENCE(TransportKeyControlX, TransportKeyControlL)}},
        },
};

static const Layout keymap_test_voice_layout = {
    .cells =
        {
            [ButtonUp] = {[LayoutGestureHold] = {.action = ActionVoiceStart}},
            [ButtonDown] = {[LayoutGestureHold] = {.action = ActionVoiceStart}},
        },
};

static Keymap* keymap_test_alloc(OptionChoice* option_choice) {
    return keymap_alloc(&keymap_test_layout, false, option_choice);
}

static Keymap* keymap_test_alloc_connected(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_set_connected(keymap, true);

    return keymap;
}

static Keymap* keymap_test_alloc_voice(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    keymap_handle(keymap, ButtonOk, KeymapEventHold);

    return keymap;
}

static Keymap* keymap_test_alloc_voice_cut(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc_voice(option_choice);
    keymap_set_connected(keymap, false);

    return keymap;
}

static Keymap* keymap_test_alloc_stopped(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_time_out(keymap);

    return keymap;
}

static Keymap* keymap_test_alloc_on_usb(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_handle(keymap, ButtonRight, KeymapEventPress);
    keymap_handle(keymap, ButtonRight, KeymapEventHold);
    keymap_handle(keymap, ButtonRight, KeymapEventRelease);

    return keymap;
}

static Action keymap_test_tap(Keymap* keymap, Button button) {
    keymap_handle(keymap, button, KeymapEventPress);

    Action action = keymap_handle(keymap, button, KeymapEventTap);

    keymap_handle(keymap, button, KeymapEventRelease);

    return action;
}

static Action keymap_test_hold(Keymap* keymap, Button button) {
    keymap_handle(keymap, button, KeymapEventPress);

    Action action = keymap_handle(keymap, button, KeymapEventHold);

    keymap_handle(keymap, button, KeymapEventRelease);

    return action;
}

static Keymap* keymap_test_alloc_other_layout(OptionChoice* option_choice) {
    Keymap* keymap = keymap_alloc(&keymap_test_other_layout, false, option_choice);
    keymap_set_connected(keymap, true);

    return keymap;
}

static Keymap* keymap_test_alloc_voice_layout(OptionChoice* option_choice) {
    Keymap* keymap = keymap_alloc(&keymap_test_voice_layout, false, option_choice);
    keymap_set_connected(keymap, true);

    return keymap;
}

static Keymap* keymap_test_alloc_options(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_test_tap(keymap, ButtonBack);

    return keymap;
}

static Keymap* keymap_test_alloc_options_no_link(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc_options(option_choice);
    keymap_set_connected(keymap, false);

    return keymap;
}

static Keymap* keymap_test_alloc_notice(OptionChoice* option_choice) {
    return keymap_alloc(&keymap_test_layout, true, option_choice);
}

static Keymap* keymap_test_alloc_notice_connected(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc_notice(option_choice);
    keymap_set_connected(keymap, true);

    return keymap;
}

static Action keymap_test_fresh(Button button, KeymapEvent event) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);

    if(event == KeymapEventTap || event == KeymapEventHold) {
        keymap_handle(keymap, button, KeymapEventPress);
    }

    Action action = keymap_handle(keymap, button, event);

    keymap_free(keymap);
    option_choice_free(option_choice);

    return action;
}

static void test_tap_acts(void) {
    assert(keymap_test_fresh(ButtonUp, KeymapEventTap) == ActionSend);
    assert(keymap_test_fresh(ButtonDown, KeymapEventTap) == ActionSend);
    assert(keymap_test_fresh(ButtonLeft, KeymapEventTap) == ActionSend);
    assert(keymap_test_fresh(ButtonRight, KeymapEventTap) == ActionSend);
    assert(keymap_test_fresh(ButtonOk, KeymapEventTap) == ActionSend);
}

static void test_tap_on_back_opens_the_options(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventPress) == ActionNone);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventTap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventRelease) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_hold_acts(void) {
    assert(keymap_test_fresh(ButtonUp, KeymapEventHold) == ActionSend);
    assert(keymap_test_fresh(ButtonDown, KeymapEventHold) == ActionSend);
    assert(keymap_test_fresh(ButtonLeft, KeymapEventHold) == ActionSend);
    assert(keymap_test_fresh(ButtonRight, KeymapEventHold) == ActionSend);
    assert(keymap_test_fresh(ButtonOk, KeymapEventHold) == ActionVoiceStart);
    assert(keymap_test_fresh(ButtonBack, KeymapEventHold) == ActionExit);
}

static void test_tap_and_hold_answer_the_layout_handed(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_other_layout(option_choice);
    assert(keymap_test_tap(keymap, ButtonUp) == ActionSend);
    assert(keymap_test_hold(keymap, ButtonUp) == ActionSend);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_tap_and_hold_given_nothing_answer_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_other_layout(option_choice);
    assert(keymap_test_tap(keymap, ButtonDown) == ActionNone);
    assert(keymap_test_hold(keymap, ButtonDown) == ActionNone);
    assert(keymap_test_tap(keymap, ButtonOk) == ActionNone);
    assert(keymap_test_hold(keymap, ButtonOk) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_back_stays_the_keymaps_in_any_layout(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_other_layout(option_choice);
    assert(keymap_test_hold(keymap, ButtonBack) == ActionExit);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(keymap_test_tap(keymap, ButtonBack) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_layout_is_the_one_handed(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    OptionChoice* other_option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* other = keymap_test_alloc_other_layout(other_option_choice);
    assert(keymap_layout(keymap) == &keymap_test_layout);
    assert(keymap_layout(other) == &keymap_test_other_layout);
    keymap_free(other);
    option_choice_free(other_option_choice);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_layout_set_is_the_one_answered(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_other_layout(option_choice);
    keymap_test_tap(keymap, ButtonUp);
    option_choice_set_value(option_choice, OptionBacklight, false);

    keymap_set_layout(keymap, &keymap_test_layout);

    assert(keymap_layout(keymap) == &keymap_test_layout);
    assert(keymap_action_cell(keymap)->keys.count == 0);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_link(keymap) == LinkBluetooth);
    assert(!keymap_legend(keymap));
    assert(option_choice_value(option_choice, OptionVibration));
    assert(!option_choice_value(option_choice, OptionBacklight));
    assert(option_choice_cursor(option_choice) == 0);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_handle(keymap, ButtonUp, KeymapEventTap);
    assert(keymap_action_cell(keymap) == &keymap_test_layout.cells[ButtonUp][LayoutGestureTap]);
    keymap_handle(keymap, ButtonUp, KeymapEventRelease);

    keymap_set_connected(keymap, false);
    keymap_set_connected(keymap, true);
    keymap_set_layout(keymap, &keymap_test_other_layout);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_press_before_a_layout_set_never_acts(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);

    keymap_set_layout(keymap, &keymap_test_other_layout);

    assert(keymap_handle(keymap, ButtonUp, KeymapEventHold) == ActionNone);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventRelease) == ActionNone);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventTap) == ActionSend);
    assert(
        keymap_action_cell(keymap) == &keymap_test_other_layout.cells[ButtonUp][LayoutGestureTap]);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_tap_and_hold_answer_their_own_cell(void) {
    for(Button button = 0; button < ButtonMAX; button++) {
        if(button == ButtonBack) {
            continue;
        }

        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = keymap_test_alloc_connected(option_choice);
        keymap_handle(keymap, button, KeymapEventPress);
        keymap_handle(keymap, button, KeymapEventTap);
        assert(keymap_action_cell(keymap) == &keymap_test_layout.cells[button][LayoutGestureTap]);
        keymap_handle(keymap, button, KeymapEventRelease);
        keymap_handle(keymap, button, KeymapEventPress);
        keymap_handle(keymap, button, KeymapEventHold);
        assert(keymap_action_cell(keymap) == &keymap_test_layout.cells[button][LayoutGestureHold]);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }

    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_other_layout(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_handle(keymap, ButtonUp, KeymapEventTap);
    assert(
        keymap_action_cell(keymap) == &keymap_test_other_layout.cells[ButtonUp][LayoutGestureTap]);
    keymap_handle(keymap, ButtonUp, KeymapEventRelease);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_handle(keymap, ButtonUp, KeymapEventHold);
    assert(
        keymap_action_cell(keymap) ==
        &keymap_test_other_layout.cells[ButtonUp][LayoutGestureHold]);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void assert_no_keys(const Keymap* keymap) {
    assert(keymap_action_cell(keymap)->keys.count == 0);
}

static void assert_one_key(const Keymap* keymap, TransportKey first) {
    const KeySequence* sequence = &keymap_action_cell(keymap)->keys;
    assert(sequence->count == 1);
    assert(sequence->keys[0] == first);
}

static void assert_three_keys(
    const Keymap* keymap,
    TransportKey first,
    TransportKey second,
    TransportKey third) {
    const KeySequence* sequence = &keymap_action_cell(keymap)->keys;
    assert(sequence->count == 3);
    assert(sequence->keys[0] == first);
    assert(sequence->keys[1] == second);
    assert(sequence->keys[2] == third);
}

static void test_tap_and_hold_answer_their_cells_keys(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_other_layout(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventTap) == ActionSend);
    assert_one_key(keymap, TransportKeyControlL);
    keymap_handle(keymap, ButtonUp, KeymapEventRelease);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventHold) == ActionSend);
    assert_three_keys(keymap, TransportKeyControlX, TransportKeyControlO, TransportKeyControlP);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static Keymap* keymap_test_alloc_answered(OptionChoice* option_choice) {
    Keymap* keymap = keymap_test_alloc_other_layout(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_handle(keymap, ButtonUp, KeymapEventHold);
    assert_three_keys(keymap, TransportKeyControlX, TransportKeyControlO, TransportKeyControlP);

    return keymap;
}

static void test_keys_last_until_the_next_event(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_answered(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventRelease);
    assert_no_keys(keymap);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_answered(option_choice);
    keymap_set_connected(keymap, true);
    assert_no_keys(keymap);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_answered(option_choice);
    keymap_time_out(keymap);
    assert_no_keys(keymap);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_nothing_else_answers_keys(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_alloc(&keymap_test_other_layout, false, option_choice);
    assert_no_keys(keymap);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_set_connected(keymap, true);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventTap) == ActionNone);
    assert_no_keys(keymap);
    keymap_handle(keymap, ButtonUp, KeymapEventRelease);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventHold) == ActionExit);
    assert_no_keys(keymap);
    keymap_handle(keymap, ButtonBack, KeymapEventRelease);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventTap) == ActionNone);
    assert_no_keys(keymap);
    keymap_handle(keymap, ButtonBack, KeymapEventRelease);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventTap) == ActionNone);
    assert_no_keys(keymap);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_press_never_acts(void) {
    for(Button button = 0; button < ButtonMAX; button++) {
        assert(keymap_test_fresh(button, KeymapEventPress) == ActionNone);
    }
}

static void test_repeat_never_acts(void) {
    for(Button button = 0; button < ButtonMAX; button++) {
        assert(keymap_test_fresh(button, KeymapEventRepeat) == ActionNone);
    }
}

static void test_release_without_voice_does_nothing(void) {
    for(Button button = 0; button < ButtonMAX; button++) {
        assert(keymap_test_fresh(button, KeymapEventRelease) == ActionNone);
    }
}

static void test_hold_ok_turns_voice_on(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    assert(keymap_mode(keymap) == ModeMain);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    keymap_handle(keymap, ButtonOk, KeymapEventHold);
    assert(keymap_mode(keymap) == ModeVoice);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_release_ok_stops_voice_once(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice(option_choice);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventRelease) == ActionVoiceStop);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventRelease) == ActionNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_voice_ends_on_its_buttons_release(void) {
    Button buttons[] = {ButtonUp, ButtonDown};

    for(size_t i = 0; i < test_count(buttons); i++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = keymap_test_alloc_voice_layout(option_choice);
        keymap_handle(keymap, buttons[i], KeymapEventPress);
        assert(keymap_handle(keymap, buttons[i], KeymapEventHold) == ActionVoiceStart);
        assert(keymap_mode(keymap) == ModeVoice);
        assert(keymap_handle(keymap, buttons[i], KeymapEventRelease) == ActionVoiceStop);
        assert(keymap_mode(keymap) == ModeMain);
        assert(keymap_handle(keymap, buttons[i], KeymapEventRelease) == ActionNone);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_voice_answers_its_button(void) {
    Button buttons[] = {ButtonUp, ButtonDown};

    for(size_t i = 0; i < test_count(buttons); i++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = keymap_test_alloc_voice_layout(option_choice);
        keymap_handle(keymap, buttons[i], KeymapEventPress);
        keymap_handle(keymap, buttons[i], KeymapEventHold);
        assert(keymap_mode(keymap) == ModeVoice);
        assert(keymap_voice_button(keymap) == buttons[i]);
        keymap_set_connected(keymap, false);
        assert(keymap_mode(keymap) == ModeVoiceCut);
        assert(keymap_voice_button(keymap) == buttons[i]);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }

    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice(option_choice);
    assert(keymap_mode(keymap) == ModeVoice);
    assert(keymap_voice_button(keymap) == ButtonOk);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeVoiceCut);
    assert(keymap_voice_button(keymap) == ButtonOk);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_tap_ok_leaves_voice_off(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    keymap_handle(keymap, ButtonOk, KeymapEventTap);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventRelease) == ActionNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_voice_ignores_every_other_event(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice(option_choice);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
            if(button != ButtonOk || event != KeymapEventRelease) {
                assert(keymap_handle(keymap, button, event) == ActionNone);
                assert(keymap_mode(keymap) == ModeVoice);
            }
        }
    }

    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_voice_ignores_every_event_but_its_buttons_release(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_layout(option_choice);
    keymap_handle(keymap, ButtonDown, KeymapEventPress);
    keymap_handle(keymap, ButtonDown, KeymapEventHold);
    keymap_set_connected(keymap, false);
    keymap_set_connected(keymap, true);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_handle(keymap, ButtonUp, KeymapEventHold);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
            if(button != ButtonUp || event != KeymapEventRelease) {
                assert(keymap_handle(keymap, button, event) == ActionNone);
                assert(keymap_mode(keymap) == ModeVoice);
            }
        }
    }

    assert(keymap_handle(keymap, ButtonUp, KeymapEventRelease) == ActionVoiceStop);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_buttons_act_again_after_voice(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice(option_choice);
    keymap_handle(keymap, ButtonOk, KeymapEventRelease);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventHold) == ActionExit);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_fresh_keymap_has_no_link(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_mode(keymap) == ModeNoLink);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_fresh_keymap_is_on_bluetooth(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_link(keymap) == LinkBluetooth);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_up_ends_no_link(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_set_connected(keymap, true);
    assert(keymap_mode(keymap) == ModeMain);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_down_ends_main(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeNoLink);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_down_cuts_voice(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice(option_choice);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeVoiceCut);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_up_ends_voice_cut(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);
    keymap_set_connected(keymap, true);
    assert(keymap_mode(keymap) == ModeMain);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_repeated_link_up_changes_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_set_connected(keymap, true);
    assert(keymap_mode(keymap) == ModeMain);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice(option_choice);
    keymap_set_connected(keymap, true);
    assert(keymap_mode(keymap) == ModeVoice);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_repeated_link_down_changes_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeNoLink);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice_cut(option_choice);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeVoiceCut);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_no_link_acts_only_on_held_back_or_right(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
            bool right_held = button == ButtonRight && event == KeymapEventHold;
            Action expected = button == ButtonBack && event == KeymapEventHold ? ActionExit :
                                                                                 ActionNone;
            Link link = keymap_link(keymap);

            assert(keymap_handle(keymap, button, event) == expected);
            assert(keymap_mode(keymap) == ModeNoLink);
            assert((keymap_link(keymap) != link) == right_held);
        }
    }

    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_held_on_no_link_takes_usb_once(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionNone);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_link(keymap) == LinkUsb);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_held_again_switches_back_and_forth(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_handle(keymap, ButtonRight, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_handle(keymap, ButtonRight, KeymapEventRelease);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionNone);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_link(keymap) == LinkBluetooth);
    keymap_handle(keymap, ButtonRight, KeymapEventRelease);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionNone);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_held_takes_the_other_link(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);

    assert(keymap_other_link(keymap) == LinkUsb);

    for(size_t hold = 0; hold < LinkMAX; hold++) {
        Link other_link = keymap_other_link(keymap);

        assert(other_link != keymap_link(keymap));

        keymap_handle(keymap, ButtonRight, KeymapEventPress);
        keymap_handle(keymap, ButtonRight, KeymapEventHold);
        keymap_handle(keymap, ButtonRight, KeymapEventRelease);
        assert(keymap_link(keymap) == other_link);
    }

    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_stays_through_every_mode(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_on_usb(option_choice);
    keymap_set_connected(keymap, true);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    keymap_handle(keymap, ButtonOk, KeymapEventHold);
    assert(keymap_mode(keymap) == ModeVoice);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeVoiceCut);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_time_out(keymap);
    assert(keymap_mode(keymap) == ModeStopped);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_pressed_on_usb_stopped_returns_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_on_usb(option_choice);
    keymap_time_out(keymap);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionStartOver);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_pressed_on_usb_main_returns_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_on_usb(option_choice);
    keymap_set_connected(keymap, true);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionNone);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_held_elsewhere_on_usb_keeps_usb(void) {
    OptionChoice* main_screen_option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* main_screen = keymap_test_alloc_on_usb(main_screen_option_choice);
    keymap_set_connected(main_screen, true);
    keymap_handle(main_screen, ButtonRight, KeymapEventPress);
    assert(keymap_handle(main_screen, ButtonRight, KeymapEventHold) == ActionSend);
    assert(keymap_link(main_screen) == LinkUsb);
    keymap_free(main_screen);
    option_choice_free(main_screen_option_choice);

    OptionChoice* voice_option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* voice = keymap_test_alloc_on_usb(voice_option_choice);
    keymap_set_connected(voice, true);
    keymap_handle(voice, ButtonOk, KeymapEventPress);
    keymap_handle(voice, ButtonOk, KeymapEventHold);
    keymap_handle(voice, ButtonRight, KeymapEventPress);
    assert(keymap_handle(voice, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(voice) == LinkUsb);
    keymap_set_connected(voice, false);
    assert(keymap_mode(voice) == ModeVoiceCut);
    keymap_handle(voice, ButtonRight, KeymapEventPress);
    assert(keymap_handle(voice, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(voice) == LinkUsb);
    keymap_free(voice);
    option_choice_free(voice_option_choice);
}

static void test_right_tapped_on_usb_no_link_does_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_on_usb(option_choice);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionNone);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventTap) == ActionNone);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventRelease) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_link(keymap) == LinkUsb);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_tapped_on_no_link_does_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionNone);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventTap) == ActionNone);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventRelease) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_link(keymap) == LinkBluetooth);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_held_with_no_press_does_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(keymap) == LinkBluetooth);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_pressed_on_stopped_takes_no_usb(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionStartOver);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(keymap) == LinkBluetooth);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_pressed_on_main_takes_no_usb(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventPress) == ActionNone);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventHold) == ActionNone);
    assert(keymap_link(keymap) == LinkBluetooth);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_right_held_elsewhere_takes_no_usb(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_connected,
        keymap_test_alloc_voice,
        keymap_test_alloc_voice_cut,
    };

    for(size_t i = 0; i < test_count(allocs); i++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = allocs[i](option_choice);
        keymap_handle(keymap, ButtonRight, KeymapEventPress);
        keymap_handle(keymap, ButtonRight, KeymapEventHold);
        assert(keymap_link(keymap) == LinkBluetooth);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_wait_goes_on_after_usb_is_taken(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_handle(keymap, ButtonRight, KeymapEventPress);
    keymap_handle(keymap, ButtonRight, KeymapEventHold);
    assert(keymap_wait_ms(keymap) == 60000);
    assert(keymap_time_out(keymap) == ActionGiveUp);
    assert(keymap_mode(keymap) == ModeStopped);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_voice_cut_acts_only_on_held_back(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
            if(button != ButtonOk || event != KeymapEventRelease) {
                Action expected = button == ButtonBack && event == KeymapEventHold ? ActionExit :
                                                                                     ActionNone;

                assert(keymap_handle(keymap, button, event) == expected);
                assert(keymap_mode(keymap) == ModeVoiceCut);
            }
        }
    }

    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_voice_cut_ends_on_its_buttons_release(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_layout(option_choice);
    keymap_handle(keymap, ButtonDown, KeymapEventPress);
    keymap_handle(keymap, ButtonDown, KeymapEventHold);
    keymap_set_connected(keymap, false);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
            if(button != ButtonDown || event != KeymapEventRelease) {
                Action expected = button == ButtonBack && event == KeymapEventHold ? ActionExit :
                                                                                     ActionNone;

                assert(keymap_handle(keymap, button, event) == expected);
                assert(keymap_mode(keymap) == ModeVoiceCut);
            }
        }
    }

    assert(keymap_handle(keymap, ButtonDown, KeymapEventRelease) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_release_ok_after_cut_stops_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventRelease) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_release_ok_after_link_returned_stops_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);
    keymap_set_connected(keymap, true);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventRelease) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_hold_ok_after_cut_starts_voice_again(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);
    keymap_handle(keymap, ButtonOk, KeymapEventRelease);
    keymap_set_connected(keymap, true);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventHold) == ActionVoiceStart);
    assert(keymap_mode(keymap) == ModeVoice);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_buttons_act_after_link_returns(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_handle(keymap, ButtonUp, KeymapEventTap);
    keymap_set_connected(keymap, true);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventTap) == ActionSend);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_cut_answers_voice_stop_once(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice(option_choice);
    assert(keymap_set_connected(keymap, false) == ActionVoiceStop);
    assert(keymap_set_connected(keymap, false) == ActionNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_changes_without_voice_answer_none(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_set_connected(keymap, false) == ActionNone);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    assert(keymap_set_connected(keymap, false) == ActionNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_up_during_voice_answers_none(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice(option_choice);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_up_after_cut_answers_none(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_wait_ends_no_link_with_give_up(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_time_out(keymap) == ActionGiveUp);
    assert(keymap_mode(keymap) == ModeStopped);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_wait_ends_voice_cut_with_give_up(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);
    assert(keymap_time_out(keymap) == ActionGiveUp);
    assert(keymap_mode(keymap) == ModeStopped);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_wait_end_with_a_link_does_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    assert(keymap_time_out(keymap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice(option_choice);
    assert(keymap_time_out(keymap) == ActionNone);
    assert(keymap_mode(keymap) == ModeVoice);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_wait_end_on_stopped_does_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    assert(keymap_time_out(keymap) == ActionNone);
    assert(keymap_mode(keymap) == ModeStopped);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_stopped_back_press_exits(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventPress) == ActionExit);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_stopped_back_hold_exits(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventHold) == ActionExit);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_stopped_any_other_press_starts_over(void) {
    for(Button button = 0; button < ButtonMAX; button++) {
        if(button != ButtonBack) {
            OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
            Keymap* keymap = keymap_test_alloc_stopped(option_choice);
            assert(keymap_handle(keymap, button, KeymapEventPress) == ActionStartOver);
            assert(keymap_mode(keymap) == ModeNoLink);
            keymap_free(keymap);
            option_choice_free(option_choice);
        }
    }
}

static void test_stopped_ignores_every_other_event(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
            bool back_held = button == ButtonBack && event == KeymapEventHold;

            if(event != KeymapEventPress && !back_held) {
                assert(keymap_handle(keymap, button, event) == ActionNone);
                assert(keymap_mode(keymap) == ModeStopped);
            }
        }
    }

    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_stopped_ignores_link_reports(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    assert(keymap_mode(keymap) == ModeStopped);
    assert(keymap_set_connected(keymap, false) == ActionNone);
    assert(keymap_mode(keymap) == ModeStopped);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_ok_released_after_stopping_stays_stopped(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);
    keymap_time_out(keymap);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventRelease) == ActionNone);
    assert(keymap_mode(keymap) == ModeStopped);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_ok_held_on_stopped_starts_no_voice(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventHold) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_starting_over_waits_again(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_wait_ms(keymap) == 60000);
    assert(keymap_time_out(keymap) == ActionGiveUp);
    assert(keymap_mode(keymap) == ModeStopped);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_wait_runs_only_while_offering_with_no_link(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_wait_ms(keymap) == 60000);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_connected(option_choice);
    assert(keymap_wait_ms(keymap) == 0);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice(option_choice);
    assert(keymap_wait_ms(keymap) == 0);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice_cut(option_choice);
    assert(keymap_wait_ms(keymap) == 60000);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_stopped(option_choice);
    assert(keymap_wait_ms(keymap) == 0);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_press_during_wait_changes_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventPress) == ActionNone);
    assert(keymap_wait_ms(keymap) == 60000);
    assert(keymap_time_out(keymap) == ActionGiveUp);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_opening_starts_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_drop_starts_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_set_connected(keymap, false);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_set_connected(keymap, false);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_starting_over_starts_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_each_switch_starts_the_wait_afresh(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_handle(keymap, ButtonRight, KeymapEventPress);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_handle(keymap, ButtonRight, KeymapEventHold);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_handle(keymap, ButtonRight, KeymapEventRelease);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_handle(keymap, ButtonRight, KeymapEventPress);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_handle(keymap, ButtonRight, KeymapEventHold);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_up_stops_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_set_connected(keymap, true);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice_cut(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_set_connected(keymap, true);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_wait_end_stops_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_time_out(keymap);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_presses_with_no_link_keep_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStart);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
            if(button != ButtonRight || event != KeymapEventHold) {
                keymap_handle(keymap, button, event);
                assert(keymap_wait(keymap) == KeymapWaitKeep);
            }
        }
    }

    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_ok_released_after_cut_keeps_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_voice_cut(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_handle(keymap, ButtonOk, KeymapEventRelease);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_repeated_link_down_keeps_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_set_connected(keymap, false);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice_cut(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_set_connected(keymap, false);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_events_with_a_link_keep_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_time_out(keymap);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_set_connected(keymap, true);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    keymap_handle(keymap, ButtonOk, KeymapEventHold);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_handle(keymap, ButtonOk, KeymapEventRelease);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_events_once_stopped_keep_the_wait(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_stopped(option_choice);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_set_connected(keymap, true);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_set_connected(keymap, false);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_time_out(keymap);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_started_over_on_a_cable_sends_nothing(void) {
    static const struct {
        Button button;
        KeymapEvent event;
    } gestures[] = {
        {ButtonUp, KeymapEventTap},
        {ButtonOk, KeymapEventHold},
        {ButtonUp, KeymapEventHold},
        {ButtonDown, KeymapEventHold},
        {ButtonLeft, KeymapEventHold},
    };

    for(size_t i = 0; i < test_count(gestures); i++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = keymap_test_alloc_on_usb(option_choice);
        keymap_time_out(keymap);
        assert(keymap_handle(keymap, gestures[i].button, KeymapEventPress) == ActionStartOver);
        keymap_set_connected(keymap, true);
        assert(keymap_handle(keymap, gestures[i].button, gestures[i].event) == ActionNone);
        assert(keymap_mode(keymap) == ModeMain);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_tap_through_link_return_does_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_set_connected(keymap, true);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventTap) == ActionNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_back_held_through_drop_exits(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    keymap_set_connected(keymap, false);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventHold) == ActionExit);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_tap_on_back_closes_the_options(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_options(option_choice);
    assert(keymap_test_tap(keymap, ButtonBack) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_options_no_link(option_choice);
    assert(keymap_test_tap(keymap, ButtonBack) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_tap_on_back_opens_nothing_elsewhere(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_voice,
        keymap_test_alloc,
        keymap_test_alloc_voice_cut,
    };

    for(size_t i = 0; i < test_count(allocs); i++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = allocs[i](option_choice);
        Mode mode = keymap_mode(keymap);
        Overlay overlay = keymap_overlay(keymap);

        assert(keymap_test_tap(keymap, ButtonBack) == ActionNone);
        assert(keymap_mode(keymap) == mode);
        assert(keymap_overlay(keymap) == overlay);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_back_tap_begun_elsewhere_opens_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc(option_choice);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    keymap_set_connected(keymap, true);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventTap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_voice(option_choice);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    keymap_handle(keymap, ButtonOk, KeymapEventRelease);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventTap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_press_never_crosses_an_overlay(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_test_tap(keymap, ButtonBack);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventTap) == ActionNone);
    assert(option_choice_cursor(option_choice) == 0);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_notice_connected(option_choice);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_test_tap(keymap, ButtonOk);
    assert(keymap_handle(keymap, ButtonUp, KeymapEventTap) == ActionNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_options_act_only_on_held_back(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_options,
        keymap_test_alloc_options_no_link,
    };

    for(size_t i = 0; i < test_count(allocs); i++) {
        for(Button button = 0; button < ButtonMAX; button++) {
            for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
                OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
                Keymap* keymap = allocs[i](option_choice);
                Mode mode = keymap_mode(keymap);
                Overlay overlay = keymap_overlay(keymap);
                bool back_tapped = button == ButtonBack && event == KeymapEventTap;
                Action expected = button == ButtonBack && event == KeymapEventHold ? ActionExit :
                                                                                     ActionNone;

                if(event == KeymapEventTap || event == KeymapEventHold) {
                    keymap_handle(keymap, button, KeymapEventPress);
                }

                assert(keymap_handle(keymap, button, event) == expected);
                assert(keymap_mode(keymap) == mode);
                assert((keymap_overlay(keymap) != overlay) == back_tapped);
                keymap_free(keymap);
                option_choice_free(option_choice);
            }
        }
    }
}

static void test_side_tap_on_the_options_switches_the_option_under_the_cursor(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_options,
        keymap_test_alloc_options_no_link,
    };

    const Button buttons[] = {ButtonRight, ButtonLeft, ButtonLeft, ButtonRight};

    const OptionList* option_list = option_list_fake_short();

    for(size_t i = 0; i < test_count(allocs); i++) {
        for(size_t row = 0; row < option_list->row_count; row++) {
            Option option = option_list->rows[row].option;
            OptionChoice* option_choice = option_choice_alloc(option_list);
            Keymap* keymap = allocs[i](option_choice);
            Mode mode = keymap_mode(keymap);
            Overlay overlay = keymap_overlay(keymap);

            while(option_choice_cursor(option_choice) != row) {
                keymap_test_tap(keymap, ButtonDown);
            }

            for(size_t k = 0; k < test_count(buttons); k++) {
                assert(keymap_test_tap(keymap, buttons[k]) == ActionNone);

                for(Option other = 0; other < OptionMAX; other++) {
                    assert(
                        option_choice_value(option_choice, other) ==
                        (other != option || k % 2 == 1));
                }

                assert(option_choice_cursor(option_choice) == row);
            }

            assert(keymap_mode(keymap) == mode);
            assert(keymap_overlay(keymap) == overlay);
            keymap_free(keymap);
            option_choice_free(option_choice);
        }
    }
}

static void assert_side_tap_on_the_layout_row_answers(Button button, Action action) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_options,
        keymap_test_alloc_options_no_link,
    };

    for(size_t i = 0; i < test_count(allocs); i++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_layout());
        Keymap* keymap = allocs[i](option_choice);
        Mode mode = keymap_mode(keymap);
        Overlay overlay = keymap_overlay(keymap);
        assert(keymap_test_tap(keymap, button) == action);
        assert(option_choice_value(option_choice, OptionVibration));
        assert(option_choice_value(option_choice, OptionBacklight));
        assert(option_choice_cursor(option_choice) == 0);
        assert(keymap_mode(keymap) == mode);
        assert(keymap_overlay(keymap) == overlay);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_right_tap_on_the_layout_row_asks_for_the_next_layout(void) {
    assert_side_tap_on_the_layout_row_answers(ButtonRight, ActionNextLayout);
}

static void test_left_tap_on_the_layout_row_asks_for_the_layout_before(void) {
    assert_side_tap_on_the_layout_row_answers(ButtonLeft, ActionPreviousLayout);
}

static void test_up_or_down_tap_on_the_options_moves_the_cursor(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_options,
        keymap_test_alloc_options_no_link,
    };

    const Button buttons[] = {ButtonDown, ButtonDown, ButtonUp, ButtonUp};

    for(size_t i = 0; i < test_count(allocs); i++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = allocs[i](option_choice);
        Mode mode = keymap_mode(keymap);
        Overlay overlay = keymap_overlay(keymap);
        keymap_test_tap(keymap, ButtonRight);

        for(size_t k = 0; k < test_count(buttons); k++) {
            assert(keymap_test_tap(keymap, buttons[k]) == ActionNone);
            assert(option_choice_cursor(option_choice) == (k % 2 == 0 ? 1 : 0));
            assert(!option_choice_value(option_choice, OptionVibration));
            assert(option_choice_value(option_choice, OptionBacklight));
        }

        assert(keymap_mode(keymap) == mode);
        assert(keymap_overlay(keymap) == overlay);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_the_rows_shown_outlast_the_options(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_long());
    Keymap* keymap = keymap_test_alloc_options(option_choice);
    keymap_test_tap(keymap, ButtonDown);
    keymap_test_tap(keymap, ButtonDown);
    keymap_test_tap(keymap, ButtonDown);
    assert(option_choice_first_shown_row(option_choice) == 1);
    keymap_test_tap(keymap, ButtonBack);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(option_choice_first_shown_row(option_choice) == 1);
    keymap_test_tap(keymap, ButtonBack);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    assert(option_choice_first_shown_row(option_choice) == 1);
    keymap_test_tap(keymap, ButtonLeft);
    assert(option_choice_first_shown_row(option_choice) == 1);
    keymap_test_tap(keymap, ButtonRight);
    assert(option_choice_first_shown_row(option_choice) == 1);
    keymap_set_connected(keymap, false);
    assert(option_choice_first_shown_row(option_choice) == 1);
    keymap_set_connected(keymap, true);
    assert(option_choice_first_shown_row(option_choice) == 1);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_nothing_else_switches_an_option(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_connected,
        keymap_test_alloc_voice,
        keymap_test_alloc,
        keymap_test_alloc_voice_cut,
        keymap_test_alloc_stopped,
        keymap_test_alloc_options,
        keymap_test_alloc_options_no_link,
    };

    for(size_t i = 0; i < test_count(allocs); i++) {
        for(Button button = 0; button < ButtonMAX; button++) {
            for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
                OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
                Keymap* keymap = allocs[i](option_choice);
                bool on_the_options = keymap_overlay(keymap) == OverlayOptions;
                bool side = button == ButtonLeft || button == ButtonRight;

                if(!on_the_options || !side || event != KeymapEventTap) {
                    if(event == KeymapEventTap || event == KeymapEventHold) {
                        keymap_handle(keymap, button, KeymapEventPress);
                    }

                    keymap_handle(keymap, button, event);

                    for(Option option = 0; option < OptionMAX; option++) {
                        assert(option_choice_value(option_choice, option));
                    }
                }

                keymap_free(keymap);
                option_choice_free(option_choice);
            }
        }

        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = allocs[i](option_choice);
        keymap_set_connected(keymap, false);
        keymap_set_connected(keymap, true);
        keymap_time_out(keymap);

        for(Option option = 0; option < OptionMAX; option++) {
            assert(option_choice_value(option_choice, option));
        }

        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_nothing_else_moves_the_cursor(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_connected,
        keymap_test_alloc_voice,
        keymap_test_alloc,
        keymap_test_alloc_voice_cut,
        keymap_test_alloc_stopped,
        keymap_test_alloc_options,
        keymap_test_alloc_options_no_link,
    };

    for(size_t i = 0; i < test_count(allocs); i++) {
        for(Button button = 0; button < ButtonMAX; button++) {
            for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
                OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
                Keymap* keymap = allocs[i](option_choice);
                bool on_the_options = keymap_overlay(keymap) == OverlayOptions;
                bool vertical = button == ButtonUp || button == ButtonDown;

                if(!on_the_options || !vertical || event != KeymapEventTap) {
                    if(event == KeymapEventTap || event == KeymapEventHold) {
                        keymap_handle(keymap, button, KeymapEventPress);
                    }

                    keymap_handle(keymap, button, event);
                    assert(option_choice_cursor(option_choice) == 0);
                }

                keymap_free(keymap);
                option_choice_free(option_choice);
            }
        }

        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = allocs[i](option_choice);
        keymap_set_connected(keymap, false);
        assert(option_choice_cursor(option_choice) == 0);
        keymap_set_connected(keymap, true);
        assert(option_choice_cursor(option_choice) == 0);
        keymap_time_out(keymap);
        assert(option_choice_cursor(option_choice) == 0);
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_every_option_outlasts_the_options(void) {
    const OptionList* option_list = option_list_fake_short();
    OptionChoice* option_choice = option_choice_alloc(option_list);
    Keymap* keymap = keymap_test_alloc_options(option_choice);
    keymap_test_tap(keymap, ButtonRight);
    keymap_test_tap(keymap, ButtonDown);
    keymap_test_tap(keymap, ButtonRight);
    keymap_test_tap(keymap, ButtonBack);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(keymap_test_tap(keymap, ButtonUp) == ActionSend);
    keymap_set_connected(keymap, false);
    keymap_time_out(keymap);
    assert(keymap_mode(keymap) == ModeStopped);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_set_connected(keymap, true);
    keymap_test_tap(keymap, ButtonBack);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);

    for(size_t row = 0; row < option_list->row_count; row++) {
        assert(!option_choice_value(option_choice, option_list->rows[row].option));
    }

    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_cursor_outlasts_the_options(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_options(option_choice);
    keymap_test_tap(keymap, ButtonDown);
    keymap_test_tap(keymap, ButtonBack);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(option_choice_cursor(option_choice) == 1);
    assert(keymap_test_tap(keymap, ButtonDown) == ActionSend);
    assert(option_choice_cursor(option_choice) == 1);
    keymap_set_connected(keymap, false);
    assert(option_choice_cursor(option_choice) == 1);
    keymap_time_out(keymap);
    assert(keymap_mode(keymap) == ModeStopped);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(option_choice_cursor(option_choice) == 1);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_set_connected(keymap, true);
    assert(option_choice_cursor(option_choice) == 1);
    keymap_test_tap(keymap, ButtonBack);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    assert(option_choice_cursor(option_choice) == 1);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_moves_the_mode_under_the_options(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_options(option_choice);
    assert(keymap_set_connected(keymap, false) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayOptions);
    assert(keymap_set_connected(keymap, false) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayOptions);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_tap_through_a_drop_on_the_options_does_nothing(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_options(option_choice);
    keymap_handle(keymap, ButtonRight, KeymapEventPress);
    keymap_handle(keymap, ButtonDown, KeymapEventPress);
    keymap_set_connected(keymap, false);
    assert(keymap_handle(keymap, ButtonRight, KeymapEventTap) == ActionNone);
    assert(option_choice_value(option_choice, OptionVibration));
    assert(keymap_handle(keymap, ButtonDown, KeymapEventTap) == ActionNone);
    assert(option_choice_cursor(option_choice) == 0);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    keymap_set_connected(keymap, true);
    assert(keymap_handle(keymap, ButtonBack, KeymapEventTap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_wait_ends_the_options_with_give_up(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_options(option_choice);
    assert(keymap_wait_ms(keymap) == 0);
    assert(keymap_time_out(keymap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayOptions);
    keymap_set_connected(keymap, false);
    assert(keymap_wait_ms(keymap) == 60000);
    assert(keymap_time_out(keymap) == ActionGiveUp);
    assert(keymap_mode(keymap) == ModeStopped);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_options_keep_the_wait_but_for_the_link(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    keymap_handle(keymap, ButtonBack, KeymapEventTap);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_test_tap(keymap, ButtonRight);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_set_connected(keymap, false);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_test_tap(keymap, ButtonLeft);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_set_connected(keymap, true);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    keymap_set_connected(keymap, false);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    keymap_handle(keymap, ButtonBack, KeymapEventTap);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_options(option_choice);
    keymap_handle(keymap, ButtonBack, KeymapEventPress);
    keymap_handle(keymap, ButtonBack, KeymapEventTap);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_fresh_keymap_shows_the_legend(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {keymap_test_alloc, keymap_test_alloc_on_usb};

    for(size_t i = 0; i < test_count(allocs); i++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = allocs[i](option_choice);
        assert(keymap_legend(keymap));
        keymap_set_connected(keymap, true);
        assert(keymap_mode(keymap) == ModeMain);
        assert(keymap_legend(keymap));
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_press_on_the_main_screen_ends_the_legend(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {keymap_test_alloc, keymap_test_alloc_on_usb};

    for(size_t i = 0; i < test_count(allocs); i++) {
        for(Button button = 0; button < ButtonMAX; button++) {
            OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
            Keymap* keymap = allocs[i](option_choice);
            keymap_set_connected(keymap, true);
            keymap_handle(keymap, button, KeymapEventPress);
            assert(!keymap_legend(keymap));
            keymap_free(keymap);
            option_choice_free(option_choice);
        }
    }
}

static void test_nothing_else_ends_the_legend(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc,
        keymap_test_alloc_on_usb,
        keymap_test_alloc_stopped,
    };

    for(size_t i = 0; i < test_count(allocs); i++) {
        for(Button button = 0; button < ButtonMAX; button++) {
            for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
                OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
                Keymap* keymap = allocs[i](option_choice);
                keymap_handle(keymap, button, KeymapEventPress);
                keymap_handle(keymap, button, event);
                assert(keymap_legend(keymap));
                keymap_free(keymap);
                option_choice_free(option_choice);
            }
        }

        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = allocs[i](option_choice);
        keymap_set_connected(keymap, false);
        keymap_time_out(keymap);
        assert(keymap_legend(keymap));
        keymap_free(keymap);
        option_choice_free(option_choice);
    }

    for(Button button = 0; button < ButtonMAX; button++) {
        OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
        Keymap* keymap = keymap_test_alloc(option_choice);
        keymap_handle(keymap, button, KeymapEventPress);
        keymap_set_connected(keymap, true);
        keymap_handle(keymap, button, KeymapEventTap);
        keymap_handle(keymap, button, KeymapEventRelease);
        keymap_set_connected(keymap, true);
        keymap_time_out(keymap);
        assert(keymap_mode(keymap) == ModeMain);
        assert(keymap_legend(keymap));
        keymap_free(keymap);
        option_choice_free(option_choice);
    }
}

static void test_legend_stays_away(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_connected(option_choice);
    keymap_test_tap(keymap, ButtonUp);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    keymap_handle(keymap, ButtonOk, KeymapEventHold);
    keymap_handle(keymap, ButtonOk, KeymapEventRelease);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(!keymap_legend(keymap));
    keymap_test_tap(keymap, ButtonBack);
    keymap_test_tap(keymap, ButtonBack);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(!keymap_legend(keymap));
    keymap_set_connected(keymap, false);
    keymap_time_out(keymap);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    keymap_set_connected(keymap, true);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(!keymap_legend(keymap));
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_fresh_keymap_with_a_notice_opens_on_it(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_notice(option_choice);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNotice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc(option_choice);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_tap_ok_ends_the_notice(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_notice_connected(option_choice);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventTap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_handle(keymap, ButtonOk, KeymapEventRelease);
    assert(keymap_test_tap(keymap, ButtonUp) == ActionSend);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_set_connected(keymap, false);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_set_connected(keymap, true);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_notice(option_choice);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventTap) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNone);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_handle(keymap, ButtonOk, KeymapEventRelease);
    keymap_time_out(keymap);
    keymap_handle(keymap, ButtonUp, KeymapEventPress);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_notice_acts_only_on_held_back(void) {
    Keymap* (*const allocs[])(OptionChoice*) = {
        keymap_test_alloc_notice,
        keymap_test_alloc_notice_connected,
    };

    for(size_t i = 0; i < test_count(allocs); i++) {
        for(Button button = 0; button < ButtonMAX; button++) {
            for(KeymapEvent event = 0; event < KeymapEventMAX; event++) {
                if(button == ButtonOk && event == KeymapEventTap) {
                    continue;
                }

                OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
                Keymap* keymap = allocs[i](option_choice);
                Mode mode = keymap_mode(keymap);
                Overlay overlay = keymap_overlay(keymap);
                Link link = keymap_link(keymap);
                Action expected = button == ButtonBack && event == KeymapEventHold ? ActionExit :
                                                                                     ActionNone;

                if(event == KeymapEventTap || event == KeymapEventHold) {
                    keymap_handle(keymap, button, KeymapEventPress);
                }

                assert(keymap_handle(keymap, button, event) == expected);
                assert(keymap_mode(keymap) == mode);
                assert(keymap_overlay(keymap) == overlay);
                assert(keymap_link(keymap) == link);
                keymap_free(keymap);
                option_choice_free(option_choice);
            }
        }
    }

    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_notice(option_choice);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    keymap_set_connected(keymap, true);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventTap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNotice);
    keymap_handle(keymap, ButtonOk, KeymapEventPress);
    keymap_set_connected(keymap, false);
    assert(keymap_handle(keymap, ButtonOk, KeymapEventTap) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNotice);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_link_moves_the_mode_under_the_notice(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_notice(option_choice);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNotice);
    assert(keymap_wait(keymap) == KeymapWaitStop);
    assert(keymap_set_connected(keymap, true) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNotice);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    assert(keymap_set_connected(keymap, false) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNotice);
    assert(keymap_wait(keymap) == KeymapWaitStart);
    assert(keymap_set_connected(keymap, false) == ActionNone);
    assert(keymap_mode(keymap) == ModeNoLink);
    assert(keymap_overlay(keymap) == OverlayNotice);
    assert(keymap_wait(keymap) == KeymapWaitKeep);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

static void test_wait_ends_the_notice_with_give_up(void) {
    OptionChoice* option_choice = option_choice_alloc(option_list_fake_short());
    Keymap* keymap = keymap_test_alloc_notice(option_choice);
    assert(keymap_time_out(keymap) == ActionGiveUp);
    assert(keymap_mode(keymap) == ModeStopped);
    assert(keymap_overlay(keymap) == OverlayNone);
    keymap_free(keymap);
    option_choice_free(option_choice);

    option_choice = option_choice_alloc(option_list_fake_short());
    keymap = keymap_test_alloc_notice_connected(option_choice);
    assert(keymap_time_out(keymap) == ActionNone);
    assert(keymap_mode(keymap) == ModeMain);
    assert(keymap_overlay(keymap) == OverlayNotice);
    keymap_free(keymap);
    option_choice_free(option_choice);
}

int main(void) {
    test_run(test_tap_acts);
    test_run(test_tap_on_back_opens_the_options);
    test_run(test_hold_acts);
    test_run(test_tap_and_hold_answer_the_layout_handed);
    test_run(test_tap_and_hold_given_nothing_answer_nothing);
    test_run(test_back_stays_the_keymaps_in_any_layout);
    test_run(test_layout_is_the_one_handed);
    test_run(test_layout_set_is_the_one_answered);
    test_run(test_press_before_a_layout_set_never_acts);
    test_run(test_tap_and_hold_answer_their_own_cell);
    test_run(test_tap_and_hold_answer_their_cells_keys);
    test_run(test_keys_last_until_the_next_event);
    test_run(test_nothing_else_answers_keys);
    test_run(test_press_never_acts);
    test_run(test_repeat_never_acts);
    test_run(test_release_without_voice_does_nothing);
    test_run(test_hold_ok_turns_voice_on);
    test_run(test_release_ok_stops_voice_once);
    test_run(test_voice_ends_on_its_buttons_release);
    test_run(test_voice_answers_its_button);
    test_run(test_tap_ok_leaves_voice_off);
    test_run(test_voice_ignores_every_other_event);
    test_run(test_voice_ignores_every_event_but_its_buttons_release);
    test_run(test_buttons_act_again_after_voice);
    test_run(test_fresh_keymap_has_no_link);
    test_run(test_fresh_keymap_is_on_bluetooth);
    test_run(test_link_up_ends_no_link);
    test_run(test_link_down_ends_main);
    test_run(test_link_down_cuts_voice);
    test_run(test_link_up_ends_voice_cut);
    test_run(test_repeated_link_up_changes_nothing);
    test_run(test_repeated_link_down_changes_nothing);
    test_run(test_no_link_acts_only_on_held_back_or_right);
    test_run(test_right_held_on_no_link_takes_usb_once);
    test_run(test_right_held_again_switches_back_and_forth);
    test_run(test_right_held_takes_the_other_link);
    test_run(test_link_stays_through_every_mode);
    test_run(test_right_pressed_on_usb_stopped_returns_nothing);
    test_run(test_right_pressed_on_usb_main_returns_nothing);
    test_run(test_right_held_elsewhere_on_usb_keeps_usb);
    test_run(test_right_tapped_on_usb_no_link_does_nothing);
    test_run(test_right_tapped_on_no_link_does_nothing);
    test_run(test_right_held_with_no_press_does_nothing);
    test_run(test_right_pressed_on_stopped_takes_no_usb);
    test_run(test_right_pressed_on_main_takes_no_usb);
    test_run(test_right_held_elsewhere_takes_no_usb);
    test_run(test_wait_goes_on_after_usb_is_taken);
    test_run(test_voice_cut_acts_only_on_held_back);
    test_run(test_voice_cut_ends_on_its_buttons_release);
    test_run(test_release_ok_after_cut_stops_nothing);
    test_run(test_release_ok_after_link_returned_stops_nothing);
    test_run(test_hold_ok_after_cut_starts_voice_again);
    test_run(test_buttons_act_after_link_returns);
    test_run(test_cut_answers_voice_stop_once);
    test_run(test_link_changes_without_voice_answer_none);
    test_run(test_link_up_during_voice_answers_none);
    test_run(test_link_up_after_cut_answers_none);
    test_run(test_wait_ends_no_link_with_give_up);
    test_run(test_wait_ends_voice_cut_with_give_up);
    test_run(test_wait_end_with_a_link_does_nothing);
    test_run(test_wait_end_on_stopped_does_nothing);
    test_run(test_stopped_back_press_exits);
    test_run(test_stopped_back_hold_exits);
    test_run(test_stopped_any_other_press_starts_over);
    test_run(test_stopped_ignores_every_other_event);
    test_run(test_stopped_ignores_link_reports);
    test_run(test_ok_released_after_stopping_stays_stopped);
    test_run(test_ok_held_on_stopped_starts_no_voice);
    test_run(test_starting_over_waits_again);
    test_run(test_wait_runs_only_while_offering_with_no_link);
    test_run(test_press_during_wait_changes_nothing);
    test_run(test_opening_starts_the_wait);
    test_run(test_drop_starts_the_wait);
    test_run(test_starting_over_starts_the_wait);
    test_run(test_each_switch_starts_the_wait_afresh);
    test_run(test_link_up_stops_the_wait);
    test_run(test_wait_end_stops_the_wait);
    test_run(test_presses_with_no_link_keep_the_wait);
    test_run(test_ok_released_after_cut_keeps_the_wait);
    test_run(test_repeated_link_down_keeps_the_wait);
    test_run(test_events_with_a_link_keep_the_wait);
    test_run(test_events_once_stopped_keep_the_wait);
    test_run(test_started_over_on_a_cable_sends_nothing);
    test_run(test_tap_through_link_return_does_nothing);
    test_run(test_back_held_through_drop_exits);
    test_run(test_tap_on_back_closes_the_options);
    test_run(test_tap_on_back_opens_nothing_elsewhere);
    test_run(test_back_tap_begun_elsewhere_opens_nothing);
    test_run(test_press_never_crosses_an_overlay);
    test_run(test_options_act_only_on_held_back);
    test_run(test_side_tap_on_the_options_switches_the_option_under_the_cursor);
    test_run(test_right_tap_on_the_layout_row_asks_for_the_next_layout);
    test_run(test_left_tap_on_the_layout_row_asks_for_the_layout_before);
    test_run(test_up_or_down_tap_on_the_options_moves_the_cursor);
    test_run(test_the_rows_shown_outlast_the_options);
    test_run(test_nothing_else_switches_an_option);
    test_run(test_nothing_else_moves_the_cursor);
    test_run(test_every_option_outlasts_the_options);
    test_run(test_cursor_outlasts_the_options);
    test_run(test_link_moves_the_mode_under_the_options);
    test_run(test_tap_through_a_drop_on_the_options_does_nothing);
    test_run(test_wait_ends_the_options_with_give_up);
    test_run(test_options_keep_the_wait_but_for_the_link);
    test_run(test_fresh_keymap_shows_the_legend);
    test_run(test_press_on_the_main_screen_ends_the_legend);
    test_run(test_nothing_else_ends_the_legend);
    test_run(test_legend_stays_away);
    test_run(test_fresh_keymap_with_a_notice_opens_on_it);
    test_run(test_tap_ok_ends_the_notice);
    test_run(test_notice_acts_only_on_held_back);
    test_run(test_link_moves_the_mode_under_the_notice);
    test_run(test_wait_ends_the_notice_with_give_up);

    return 0;
}
