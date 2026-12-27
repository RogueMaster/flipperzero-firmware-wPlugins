#include <stdbool.h>
#include <stdio.h>

#include "layout_vocabulary.h"
#include "test.h"

/* Room for the longest chord a test hands, an array's length. */
#define LAYOUT_VOCABULARY_TEST_ROOM 2

typedef struct {
    const char* name;
    TransportKey key;
} LayoutVocabularyTestKey;

typedef struct {
    const char* name;
    LayoutMark mark;
} LayoutVocabularyTestMark;

static const LayoutVocabularyTestKey layout_vocabulary_test_keys[] = {
    {"down", TransportKeyArrowDown},
    {"left", TransportKeyArrowLeft},
    {"right", TransportKeyArrowRight},
    {"up", TransportKeyArrowUp},
    {"backspace", TransportKeyBackspace},
    {"ctrl+e", TransportKeyControlE},
    {"ctrl+f", TransportKeyControlF},
    {"ctrl+g", TransportKeyControlG},
    {"ctrl+j", TransportKeyControlJ},
    {"ctrl+k", TransportKeyControlK},
    {"ctrl+l", TransportKeyControlL},
    {"ctrl+n", TransportKeyControlN},
    {"ctrl+o", TransportKeyControlO},
    {"ctrl+p", TransportKeyControlP},
    {"ctrl+q", TransportKeyControlQ},
    {"ctrl+r", TransportKeyControlR},
    {"ctrl+s", TransportKeyControlS},
    {"ctrl+t", TransportKeyControlT},
    {"ctrl+u", TransportKeyControlU},
    {"ctrl+v", TransportKeyControlV},
    {"ctrl+w", TransportKeyControlW},
    {"ctrl+x", TransportKeyControlX},
    {"ctrl+y", TransportKeyControlY},
    {"delete", TransportKeyDelete},
    {"end", TransportKeyEnd},
    {"enter", TransportKeyEnter},
    {"esc", TransportKeyEsc},
    {"home", TransportKeyHome},
    {"pagedown", TransportKeyPageDown},
    {"pageup", TransportKeyPageUp},
    {"space", TransportKeySpace},
    {"tab", TransportKeyTab},
};

static const char* const layout_vocabulary_test_reserved[] =
    {"ctrl+a", "ctrl+b", "ctrl+c", "ctrl+d", "ctrl+h", "ctrl+i", "ctrl+m", "ctrl+z"};

static const TransportKey layout_vocabulary_test_reserved_keys[] = {
    TransportKeyControlA,
    TransportKeyControlB,
    TransportKeyControlC,
    TransportKeyControlD,
    TransportKeyControlH,
    TransportKeyControlI,
    TransportKeyControlM,
    TransportKeyControlZ,
};

static const LayoutVocabularyTestMark layout_vocabulary_test_marks[] = {
    {"Up", LayoutMarkArrowUp},
    {"Down", LayoutMarkArrowDown},
    {"Left", LayoutMarkArrowLeft},
    {"Right", LayoutMarkArrowRight},
    {"PageUp", LayoutMarkPageUp},
    {"PageDown", LayoutMarkPageDown},
    {"Enter", LayoutMarkEnter},
    {"Command", LayoutMarkCommand},
    {"Voice", LayoutMarkVoice},
    {"command", LayoutMarkCommand},
    {"VOICE", LayoutMarkVoice},
    {"pageup", LayoutMarkPageUp},
};

static bool layout_vocabulary_test_takes_keys(const char* value) {
    TransportKey keys[LAYOUT_VOCABULARY_TEST_ROOM];
    size_t count = 0;

    return layout_vocabulary_keys(value, keys, LAYOUT_VOCABULARY_TEST_ROOM, &count);
}

static size_t layout_vocabulary_test_names(TransportKey key) {
    size_t names = 0;

    for(size_t i = 0; i < test_count(layout_vocabulary_test_keys); i++) {
        names += layout_vocabulary_test_keys[i].key == key;
    }

    for(size_t i = 0; i < test_count(layout_vocabulary_test_reserved_keys); i++) {
        names += layout_vocabulary_test_reserved_keys[i] == key;
    }

    return names;
}

static void test_named_in_either_case(void) {
    Button button = ButtonMAX;
    LayoutGesture gesture = LayoutGestureMAX;
    assert(layout_vocabulary_button("right", &button));
    assert(button == ButtonRight);
    assert(layout_vocabulary_gesture("HOLD", &gesture));
    assert(gesture == LayoutGestureHold);
    assert(layout_vocabulary_button("Ok", &button));
    assert(button == ButtonOk);
    assert(layout_vocabulary_gesture("Tap", &gesture));
    assert(gesture == LayoutGestureTap);
}

static void test_every_key_by_its_name(void) {
    for(TransportKey key = 0; key < TransportKeyMAX; key++) {
        assert(layout_vocabulary_test_names(key) == 1);
    }

    assert(test_count(layout_vocabulary_test_keys) == 32);

    for(size_t i = 0; i < test_count(layout_vocabulary_test_keys); i++) {
        TransportKey keys[1] = {TransportKeyMAX};
        size_t count = 0;
        assert(layout_vocabulary_keys(layout_vocabulary_test_keys[i].name, keys, 1, &count));
        assert(count == 1);
        assert(keys[0] == layout_vocabulary_test_keys[i].key);
    }
}

static void test_keys_in_either_case(void) {
    TransportKey keys[LAYOUT_VOCABULARY_TEST_ROOM];
    size_t count = 0;
    assert(layout_vocabulary_keys("CTRL+X Esc", keys, LAYOUT_VOCABULARY_TEST_ROOM, &count));
    assert(count == 2);
    assert(keys[0] == TransportKeyControlX);
    assert(keys[1] == TransportKeyEsc);
}

static void test_another_name(void) {
    const char* const actions[] = {
        "escape",
        "return",
        "control+x",
        "shift+tab",
        "ctrl+1",
        "ctrl+xy",
        "ctrl+tab",
        "pgup",
        "up  down"};

    for(size_t i = 0; i < test_count(actions); i++) {
        assert(!layout_vocabulary_test_takes_keys(actions[i]));
    }
}

static void test_a_reserved_letter(void) {
    char action[32];

    for(size_t i = 0; i < test_count(layout_vocabulary_test_reserved); i++) {
        assert(!layout_vocabulary_test_takes_keys(layout_vocabulary_test_reserved[i]));
        snprintf(action, sizeof(action), "ctrl+x %s", layout_vocabulary_test_reserved[i]);
        assert(!layout_vocabulary_test_takes_keys(action));
    }

    assert(!layout_vocabulary_test_takes_keys("CTRL+C"));
}

static void test_every_mark_by_its_name(void) {
    for(size_t i = 0; i < test_count(layout_vocabulary_test_marks); i++) {
        LayoutMark mark = LayoutMarkNone;
        assert(layout_vocabulary_mark(layout_vocabulary_test_marks[i].name, &mark));
        assert(mark == layout_vocabulary_test_marks[i].mark);
    }
}

static void test_a_bad_label(void) {
    LayoutMark mark = LayoutMarkNone;
    assert(!layout_vocabulary_mark("Slash", &mark));
    assert(!layout_vocabulary_mark("PgUp", &mark));
    assert(!layout_vocabulary_text(""));
    assert(!layout_vocabulary_text("вверх"));
    assert(!layout_vocabulary_text("go\tup"));
}

int main(void) {
    test_run(test_named_in_either_case);
    test_run(test_every_key_by_its_name);
    test_run(test_keys_in_either_case);
    test_run(test_another_name);
    test_run(test_a_reserved_letter);
    test_run(test_every_mark_by_its_name);
    test_run(test_a_bad_label);

    return 0;
}
