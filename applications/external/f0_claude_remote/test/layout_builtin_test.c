#include <string.h>

#include "layout_builtin.h"
#include "test.h"

static void assert_no_keys(Button button, LayoutGesture gesture) {
    assert(layout_builtin.cells[button][gesture].keys.count == 0);
}

static void assert_one_key(Button button, LayoutGesture gesture, TransportKey first) {
    const KeySequence* sequence = &layout_builtin.cells[button][gesture].keys;
    assert(sequence->count == 1);
    assert(sequence->keys[0] == first);
}

static void
    assert_two_keys(Button button, LayoutGesture gesture, TransportKey first, TransportKey second) {
    const KeySequence* sequence = &layout_builtin.cells[button][gesture].keys;
    assert(sequence->count == 2);
    assert(sequence->keys[0] == first);
    assert(sequence->keys[1] == second);
}

static void assert_label(Button button, LayoutGesture gesture, LayoutMark mark, const char* text) {
    const LayoutLabel* label = &layout_builtin.cells[button][gesture].label;
    assert(label->mark == mark);

    if(text == NULL) {
        assert(label->text == NULL);
    } else {
        assert(label->text != NULL && strcmp(label->text, text) == 0);
    }
}

static void test_taps_are_sent_actions(void) {
    assert(layout_builtin.cells[ButtonUp][LayoutGestureTap].action == ActionSend);
    assert(layout_builtin.cells[ButtonDown][LayoutGestureTap].action == ActionSend);
    assert(layout_builtin.cells[ButtonLeft][LayoutGestureTap].action == ActionSend);
    assert(layout_builtin.cells[ButtonRight][LayoutGestureTap].action == ActionSend);
    assert(layout_builtin.cells[ButtonOk][LayoutGestureTap].action == ActionSend);
}

static void test_holds_are_sent_actions_and_voice(void) {
    assert(layout_builtin.cells[ButtonUp][LayoutGestureHold].action == ActionSend);
    assert(layout_builtin.cells[ButtonDown][LayoutGestureHold].action == ActionSend);
    assert(layout_builtin.cells[ButtonLeft][LayoutGestureHold].action == ActionSend);
    assert(layout_builtin.cells[ButtonRight][LayoutGestureHold].action == ActionSend);
    assert(layout_builtin.cells[ButtonOk][LayoutGestureHold].action == ActionVoiceStart);
}

static void test_taps_send_one_key(void) {
    assert_one_key(ButtonUp, LayoutGestureTap, TransportKeyArrowUp);
    assert_one_key(ButtonDown, LayoutGestureTap, TransportKeyArrowDown);
    assert_one_key(ButtonLeft, LayoutGestureTap, TransportKeyArrowLeft);
    assert_one_key(ButtonRight, LayoutGestureTap, TransportKeyArrowRight);
    assert_one_key(ButtonOk, LayoutGestureTap, TransportKeyEnter);
}

static void test_holds_send_their_keys(void) {
    assert_two_keys(ButtonUp, LayoutGestureHold, TransportKeyControlX, TransportKeyControlF);
    assert_two_keys(ButtonDown, LayoutGestureHold, TransportKeyControlX, TransportKeyControlX);
    assert_two_keys(ButtonLeft, LayoutGestureHold, TransportKeyControlX, TransportKeyControlL);
    assert_one_key(ButtonRight, LayoutGestureHold, TransportKeyEsc);
    assert_no_keys(ButtonOk, LayoutGestureHold);
}

static void test_taps_show_a_mark_alone(void) {
    assert_label(ButtonUp, LayoutGestureTap, LayoutMarkArrowUp, NULL);
    assert_label(ButtonDown, LayoutGestureTap, LayoutMarkArrowDown, NULL);
    assert_label(ButtonLeft, LayoutGestureTap, LayoutMarkArrowLeft, NULL);
    assert_label(ButtonRight, LayoutGestureTap, LayoutMarkArrowRight, NULL);
    assert_label(ButtonOk, LayoutGestureTap, LayoutMarkEnter, NULL);
}

static void test_holds_show_their_labels(void) {
    assert_label(ButtonUp, LayoutGestureHold, LayoutMarkCommand, "effort high");
    assert_label(ButtonDown, LayoutGestureHold, LayoutMarkCommand, "effort max");
    assert_label(ButtonLeft, LayoutGestureHold, LayoutMarkCommand, "clear");
    assert_label(ButtonRight, LayoutGestureHold, LayoutMarkNone, "Esc");
    assert_label(ButtonOk, LayoutGestureHold, LayoutMarkVoice, NULL);
}

static void test_back_gets_nothing(void) {
    assert(layout_builtin.cells[ButtonBack][LayoutGestureTap].action == ActionNone);
    assert(layout_builtin.cells[ButtonBack][LayoutGestureHold].action == ActionNone);
    assert_no_keys(ButtonBack, LayoutGestureTap);
    assert_no_keys(ButtonBack, LayoutGestureHold);
    assert_label(ButtonBack, LayoutGestureTap, LayoutMarkNone, NULL);
    assert_label(ButtonBack, LayoutGestureHold, LayoutMarkNone, NULL);
}

static void test_left_hold_alone_clears(void) {
    for(Button button = 0; button < ButtonMAX; button++) {
        for(LayoutGesture gesture = 0; gesture < LayoutGestureMAX; gesture++) {
            assert(
                layout_builtin.cells[button][gesture].clears ==
                (button == ButtonLeft && gesture == LayoutGestureHold));
        }
    }
}

static void test_the_built_in_name(void) {
    assert(strcmp(layout_builtin.name, "Built-in") == 0);
}

int main(void) {
    test_run(test_taps_are_sent_actions);
    test_run(test_holds_are_sent_actions_and_voice);
    test_run(test_taps_send_one_key);
    test_run(test_holds_send_their_keys);
    test_run(test_taps_show_a_mark_alone);
    test_run(test_holds_show_their_labels);
    test_run(test_back_gets_nothing);
    test_run(test_left_hold_alone_clears);
    test_run(test_the_built_in_name);

    return 0;
}
