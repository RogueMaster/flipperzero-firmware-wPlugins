#include "actions.h"
#include "test.h"
#include "transport_fake.h"

static const KeySequence actions_test_one_key = KEY_SEQUENCE(TransportKeyControlL);

static const KeySequence actions_test_two_keys =
    KEY_SEQUENCE(TransportKeyControlX, TransportKeyControlF);

static const KeySequence actions_test_three_keys =
    KEY_SEQUENCE(TransportKeyControlX, TransportKeyControlO, TransportKeyControlP);

static const KeySequence actions_test_no_key = {0};

static void assert_event(const Transport* transport, size_t index, TransportKey key, bool down) {
    TransportFakeEvent event = transport_fake_event(transport, index);
    assert(event.key == key);
    assert(event.down == down);
}

static void test_a_sent_action_sends_one_keystroke_handed(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionSend, &actions_test_one_key);

    assert(transport_fake_count(transport) == 2);
    assert_event(transport, 0, TransportKeyControlL, true);
    assert_event(transport, 1, TransportKeyControlL, false);
    transport_fake_free(transport);
}

static void test_a_sent_action_sends_two_keystrokes_in_order(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionSend, &actions_test_two_keys);

    assert(transport_fake_count(transport) == 4);
    assert_event(transport, 0, TransportKeyControlX, true);
    assert_event(transport, 1, TransportKeyControlX, false);
    assert_event(transport, 2, TransportKeyControlF, true);
    assert_event(transport, 3, TransportKeyControlF, false);
    transport_fake_free(transport);
}

static void test_a_sent_action_sends_three_keystrokes_in_order(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionSend, &actions_test_three_keys);

    assert(transport_fake_count(transport) == 6);
    assert_event(transport, 0, TransportKeyControlX, true);
    assert_event(transport, 1, TransportKeyControlX, false);
    assert_event(transport, 2, TransportKeyControlO, true);
    assert_event(transport, 3, TransportKeyControlO, false);
    assert_event(transport, 4, TransportKeyControlP, true);
    assert_event(transport, 5, TransportKeyControlP, false);
    transport_fake_free(transport);
}

static void test_a_sent_action_handed_no_key_sends_nothing(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionSend, &actions_test_no_key);

    assert(transport_fake_count(transport) == 0);
    transport_fake_free(transport);
}

static void test_voice_start_leaves_ctrl_q_down(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionVoiceStart, &actions_test_two_keys);

    assert(transport_fake_count(transport) == 1);
    assert_event(transport, 0, TransportKeyControlQ, true);
    transport_fake_free(transport);
}

static void test_voice_stop_sends_ctrl_q_up(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionVoiceStop, &actions_test_two_keys);

    assert(transport_fake_count(transport) == 1);
    assert_event(transport, 0, TransportKeyControlQ, false);
    transport_fake_free(transport);
}

static void test_none_and_exit_send_nothing(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionNone, &actions_test_two_keys);
    actions_perform(transport, ActionExit, &actions_test_two_keys);

    assert(transport_fake_count(transport) == 0);
    transport_fake_free(transport);
}

static void test_a_move_of_the_layout_sends_nothing(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionNextLayout, &actions_test_two_keys);
    actions_perform(transport, ActionPreviousLayout, &actions_test_two_keys);

    assert(transport_fake_count(transport) == 0);
    assert(transport_fake_offered(transport));
    transport_fake_free(transport);
}

static void test_give_up_withdraws_sending_nothing(void) {
    Transport* transport = transport_fake_alloc();
    assert(transport_fake_offered(transport));

    actions_perform(transport, ActionGiveUp, &actions_test_two_keys);

    assert(!transport_fake_offered(transport));
    assert(transport_fake_count(transport) == 0);
    transport_fake_free(transport);
}

static void test_start_over_offers_sending_nothing(void) {
    Transport* transport = transport_fake_alloc();
    actions_perform(transport, ActionGiveUp, &actions_test_two_keys);

    actions_perform(transport, ActionStartOver, &actions_test_two_keys);

    assert(transport_fake_offered(transport));
    assert(transport_fake_count(transport) == 0);
    transport_fake_free(transport);
}

int main(void) {
    test_run(test_a_sent_action_sends_one_keystroke_handed);
    test_run(test_a_sent_action_sends_two_keystrokes_in_order);
    test_run(test_a_sent_action_sends_three_keystrokes_in_order);
    test_run(test_a_sent_action_handed_no_key_sends_nothing);
    test_run(test_voice_start_leaves_ctrl_q_down);
    test_run(test_voice_stop_sends_ctrl_q_up);
    test_run(test_none_and_exit_send_nothing);
    test_run(test_a_move_of_the_layout_sends_nothing);
    test_run(test_give_up_withdraws_sending_nothing);
    test_run(test_start_over_offers_sending_nothing);

    return 0;
}
