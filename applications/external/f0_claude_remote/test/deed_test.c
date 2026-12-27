#include "action_list.h"
#include "deed.h"
#include "test.h"

static void test_voice_start_earns_a_dictation(void) {
    assert(deed_earned(ActionVoiceStart, true) == DeedDictation);
    assert(deed_earned(ActionVoiceStart, false) == DeedDictation);
}

static void test_a_sent_action_that_clears_earns_a_clear(void) {
    assert(deed_earned(ActionSend, true) == DeedClear);
}

static void test_a_sent_action_that_does_not_clear_earns_nothing(void) {
    assert(deed_earned(ActionSend, false) == DeedNone);
}

static void test_the_rest_earn_nothing(void) {
    for(size_t i = 0; i < test_count(action_list); i++) {
        Action action = action_list[i];

        if(action == ActionVoiceStart || action == ActionSend) {
            continue;
        }

        assert(deed_earned(action, true) == DeedNone);
        assert(deed_earned(action, false) == DeedNone);
    }
}

int main(void) {
    test_run(test_voice_start_earns_a_dictation);
    test_run(test_a_sent_action_that_clears_earns_a_clear);
    test_run(test_a_sent_action_that_does_not_clear_earns_nothing);
    test_run(test_the_rest_earn_nothing);

    return 0;
}
