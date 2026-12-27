#include "layout_cell.h"
#include "test.h"

static void test_a_cell_of_nothing_is_unassigned(void) {
    LayoutCell cell = {.action = ActionNone};
    assert(layout_cell_assigned(&cell) == false);
}

static void test_a_cell_with_an_action_is_assigned(void) {
    LayoutCell sends = {.action = ActionSend, .keys = KEY_SEQUENCE(TransportKeyEnter)};
    LayoutCell voice = {.action = ActionVoiceStart};
    LayoutCell next = {.action = ActionNextLayout};
    assert(layout_cell_assigned(&sends) == true);
    assert(layout_cell_assigned(&voice) == true);
    assert(layout_cell_assigned(&next) == true);
}

static void test_a_cell_with_a_label_alone_is_assigned(void) {
    LayoutCell marked = {.action = ActionNone, .label = {.mark = LayoutMarkEnter}};
    LayoutCell texted = {.action = ActionNone, .label = {.text = "next"}};
    assert(layout_cell_assigned(&marked) == true);
    assert(layout_cell_assigned(&texted) == true);
}

int main(void) {
    test_run(test_a_cell_of_nothing_is_unassigned);
    test_run(test_a_cell_with_an_action_is_assigned);
    test_run(test_a_cell_with_a_label_alone_is_assigned);

    return 0;
}
