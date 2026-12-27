#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "layout_reader.h"
#include "layout_source_fake.h"
#include "test.h"

/* 4047 characters fill a file of 4096 bytes after its Filetype and Version. */
static const size_t layout_reader_test_long_name_length = 4047;

/* 1338 times `up` fill a file of 4096 bytes whose name is one letter. */
static const size_t layout_reader_test_long_action_keys = 1338;

/* 4004 characters fill a file of 4096 bytes whose name is one letter, after Up's tap of `up`. */
static const size_t layout_reader_test_long_text_length = 4004;

static const LayoutSourceFakeField layout_reader_test_opening[] = {
    {"Filetype", "Claude Remote Layout"},
    {"Version", "1"},
    {"Name", "My layout"},
};

static LayoutSource*
    layout_reader_test_source_alloc(const LayoutSourceFakeField* blocks, size_t count) {
    size_t opening = test_count(layout_reader_test_opening);
    LayoutSourceFakeField* fields = malloc((opening + count) * sizeof(LayoutSourceFakeField));
    assert(fields);
    memcpy(fields, layout_reader_test_opening, sizeof(layout_reader_test_opening));
    memcpy(fields + opening, blocks, count * sizeof(LayoutSourceFakeField));

    LayoutSource* source = layout_source_fake_alloc(fields, opening + count);

    free(fields);

    return source;
}

static const Layout* layout_reader_test_read(
    LayoutReader* layout_reader,
    const LayoutSourceFakeField* fields,
    size_t count) {
    LayoutSource* source = layout_source_fake_alloc(fields, count);
    LayoutRejection rejection;
    const Layout* layout = layout_reader_read(layout_reader, source, &rejection);
    layout_source_fake_free(source);

    return layout;
}

static bool layout_reader_test_rejects(const LayoutSourceFakeField* fields, size_t count) {
    LayoutReader* layout_reader = layout_reader_alloc();
    bool rejected = layout_reader_test_read(layout_reader, fields, count) == NULL;
    layout_reader_free(layout_reader);

    return rejected;
}

static const Layout* layout_reader_test_read_blocks(
    LayoutReader* layout_reader,
    const LayoutSourceFakeField* blocks,
    size_t count) {
    LayoutSource* source = layout_reader_test_source_alloc(blocks, count);
    LayoutRejection rejection;
    const Layout* layout = layout_reader_read(layout_reader, source, &rejection);
    layout_source_fake_free(source);

    return layout;
}

static bool layout_reader_test_rejects_blocks(const LayoutSourceFakeField* blocks, size_t count) {
    LayoutReader* layout_reader = layout_reader_alloc();
    bool rejected = layout_reader_test_read_blocks(layout_reader, blocks, count) == NULL;
    layout_reader_free(layout_reader);

    return rejected;
}

/* The rejection starts as one no scenario answers, so a reader that writes none fails. */
static void assert_rejected(LayoutSource* source, LayoutRejectionReason reason, size_t line) {
    LayoutReader* layout_reader = layout_reader_alloc();
    LayoutRejection rejection = {LayoutRejectionReasonRepeat, SIZE_MAX};
    assert(layout_reader_read(layout_reader, source, &rejection) == NULL);
    assert(rejection.reason == reason);
    assert(rejection.line == line);
    layout_source_fake_free(source);
    layout_reader_free(layout_reader);
}

static void
    assert_block_rejected(LayoutSource* source, LayoutRejectionReason reason, size_t line) {
    LayoutReader* layout_reader = layout_reader_alloc();
    LayoutRejection rejection = {LayoutRejectionReasonRepeat, SIZE_MAX};
    assert(layout_reader_read(layout_reader, source, &rejection) != NULL);
    assert(rejection.reason == reason);
    assert(rejection.line == line);
    layout_source_fake_free(source);
    layout_reader_free(layout_reader);
}

static void assert_keys(
    const Layout* layout,
    Button button,
    LayoutGesture gesture,
    const TransportKey* keys,
    size_t count) {
    const LayoutCell* cell = &layout->cells[button][gesture];
    assert(cell->action == ActionSend);
    assert(cell->keys.count == count);

    for(size_t i = 0; i < count; i++) {
        assert(cell->keys.keys[i] == keys[i]);
    }
}

static void
    assert_one_key(const Layout* layout, Button button, LayoutGesture gesture, TransportKey first) {
    assert_keys(layout, button, gesture, &first, 1);
}

static void assert_voice(const Layout* layout, Button button) {
    const LayoutCell* cell = &layout->cells[button][LayoutGestureHold];
    assert(cell->action == ActionVoiceStart);
    assert(cell->keys.count == 0);
}

static void assert_empty_cell(const Layout* layout, Button button, LayoutGesture gesture) {
    const LayoutCell* cell = &layout->cells[button][gesture];
    assert(cell->action == ActionNone);
    assert(cell->keys.count == 0);
    assert(cell->label.mark == LayoutMarkNone);
    assert(cell->label.text == NULL);
    assert(!cell->clears);
}

static void assert_label(
    const Layout* layout,
    Button button,
    LayoutGesture gesture,
    LayoutMark mark,
    const char* text) {
    const LayoutLabel* label = &layout->cells[button][gesture].label;
    assert(label->mark == mark);

    if(text == NULL) {
        assert(label->text == NULL);
    } else {
        assert(label->text != NULL && strcmp(label->text, text) == 0);
    }
}

/* Up's tap takes the fields after its gesture, beside Down's tap, a whole block. */
static void assert_dropped(const LayoutSourceFakeField* fields, size_t count) {
    const LayoutSourceFakeField up[] = {{"button", "Up"}, {"gesture", "tap"}};
    const LayoutSourceFakeField down[] = {
        {"button", "Down"}, {"gesture", "tap"}, {"action", "down"}};
    size_t total = test_count(up) + count + test_count(down);
    LayoutSourceFakeField* blocks = malloc(total * sizeof(LayoutSourceFakeField));
    assert(blocks);
    memcpy(blocks, up, sizeof(up));
    memcpy(blocks + test_count(up), fields, count * sizeof(LayoutSourceFakeField));
    memcpy(blocks + test_count(up) + count, down, sizeof(down));

    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout = layout_reader_test_read_blocks(layout_reader, blocks, total);

    free(blocks);
    assert(layout != NULL);
    assert_empty_cell(layout, ButtonUp, LayoutGestureTap);
    assert_one_key(layout, ButtonDown, LayoutGestureTap, TransportKeyArrowDown);
    layout_reader_free(layout_reader);
}

static void assert_dropped_action(const char* action) {
    const LayoutSourceFakeField fields[] = {{"action", action}};
    assert_dropped(fields, test_count(fields));
}

static void test_the_opening_alone(void) {
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout = layout_reader_test_read(
        layout_reader, layout_reader_test_opening, test_count(layout_reader_test_opening));
    assert(layout != NULL);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(LayoutGesture gesture = 0; gesture < LayoutGestureMAX; gesture++) {
            assert_empty_cell(layout, button, gesture);
        }
    }

    layout_reader_free(layout_reader);
}

static void test_another_type_or_version(void) {
    const LayoutSourceFakeField options[] = {
        {"Filetype", "Claude Remote Options"}, {"Version", "1"}, {"Name", "My layout"}};
    const LayoutSourceFakeField lower[] = {
        {"Filetype", "claude remote layout"}, {"Version", "1"}, {"Name", "My layout"}};
    const LayoutSourceFakeField second[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "2"}, {"Name", "My layout"}};
    assert(layout_reader_test_rejects(options, test_count(options)));
    assert(layout_reader_test_rejects(lower, test_count(lower)));
    assert(layout_reader_test_rejects(second, test_count(second)));
}

static void test_no_name(void) {
    const LayoutSourceFakeField ended[] = {{"Filetype", "Claude Remote Layout"}, {"Version", "1"}};
    const LayoutSourceFakeField button[] = {
        {"Filetype", "Claude Remote Layout"},
        {"Version", "1"},
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"}};
    const LayoutSourceFakeField lower[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "1"}, {"name", "My layout"}};
    assert(layout_reader_test_rejects(ended, test_count(ended)));
    assert(layout_reader_test_rejects(button, test_count(button)));
    assert(layout_reader_test_rejects(lower, test_count(lower)));
}

static void test_a_name_outside_ascii(void) {
    const char* const names[] = {"", "Раскладка", "My\tlayout", "My layout\x7f"};

    for(size_t i = 0; i < test_count(names); i++) {
        const LayoutSourceFakeField fields[] = {
            {"Filetype", "Claude Remote Layout"}, {"Version", "1"}, {"Name", names[i]}};
        assert(layout_reader_test_rejects(fields, test_count(fields)));
    }

    const LayoutSourceFakeField edges[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "1"}, {"Name", " ~"}};
    assert(!layout_reader_test_rejects(edges, test_count(edges)));
}

static void test_blocks(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "ctrl+x ctrl+p ctrl+g"},
        {"button", "OK"},
        {"gesture", "tap"},
        {"action", "enter"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);

    for(Button button = 0; button < ButtonMAX; button++) {
        for(LayoutGesture gesture = 0; gesture < LayoutGestureMAX; gesture++) {
            if(button == ButtonRight && gesture == LayoutGestureHold) {
                const TransportKey keys[] = {
                    TransportKeyControlX, TransportKeyControlP, TransportKeyControlG};
                assert_keys(layout, button, gesture, keys, test_count(keys));
            } else if(button == ButtonOk && gesture == LayoutGestureTap) {
                assert_one_key(layout, button, gesture, TransportKeyEnter);
            } else {
                assert_empty_cell(layout, button, gesture);
            }
        }
    }

    layout_reader_free(layout_reader);
}

static void test_skipped(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"},
        {"button", "Back"},
        {"gesture", "tap"},
        {"action", "esc"},
        {"button", "Top"},
        {"gesture", "tap"},
        {"action", "esc"},
        {"button", "Down"},
        {"gesture", "press"},
        {"action", "esc"},
        {"button", "Left"},
        {"action", "esc"},
        {"button", "Right"},
        {"gesture", "tap"},
        {"action", "right"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);
    assert_one_key(layout, ButtonUp, LayoutGestureTap, TransportKeyArrowUp);
    assert_one_key(layout, ButtonRight, LayoutGestureTap, TransportKeyArrowRight);

    for(LayoutGesture gesture = 0; gesture < LayoutGestureMAX; gesture++) {
        assert_empty_cell(layout, ButtonBack, gesture);
        assert_empty_cell(layout, ButtonDown, gesture);
        assert_empty_cell(layout, ButtonLeft, gesture);
    }

    layout_reader_free(layout_reader);
}

static void test_keys(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "ctrl+x ctrl+p ctrl+g"},
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);

    const TransportKey keys[] = {TransportKeyControlX, TransportKeyControlP, TransportKeyControlG};
    assert_keys(layout, ButtonRight, LayoutGestureHold, keys, test_count(keys));
    assert_one_key(layout, ButtonUp, LayoutGestureTap, TransportKeyArrowUp);
    layout_reader_free(layout_reader);
}

static void test_voice(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Down"},
        {"gesture", "hold"},
        {"action", "voice"},
        {"button", "Up"},
        {"gesture", "hold"},
        {"action", "Voice"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);
    assert_voice(layout, ButtonDown);
    assert_voice(layout, ButtonUp);
    layout_reader_free(layout_reader);
}

static void test_no_action(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"},
        {"gesture", "tap"},
        {"button", "Down"},
        {"gesture", "tap"},
        {"mark", "Command"},
        {"text", "effort high"},
        {"button", "Left"},
        {"gesture", "tap"},
        {"action", "left"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);
    assert_empty_cell(layout, ButtonUp, LayoutGestureTap);
    assert_empty_cell(layout, ButtonDown, LayoutGestureTap);
    assert_one_key(layout, ButtonLeft, LayoutGestureTap, TransportKeyArrowLeft);
    layout_reader_free(layout_reader);
}

static void test_voice_on_a_tap(void) {
    assert_dropped_action("voice");
}

static void test_the_rest_stands(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"},
        {"button", "Down"},
        {"gesture", "tap"},
        {"action", "escape"},
        {"button", "Left"},
        {"gesture", "tap"},
        {"action", "left"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);
    assert_one_key(layout, ButtonUp, LayoutGestureTap, TransportKeyArrowUp);
    assert_empty_cell(layout, ButtonDown, LayoutGestureTap);
    assert_one_key(layout, ButtonLeft, LayoutGestureTap, TransportKeyArrowLeft);
    layout_reader_free(layout_reader);
}

static void test_a_chord(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "ctrl+x ctrl+p ctrl+g"},
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "esc"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);

    const TransportKey keys[] = {TransportKeyControlX, TransportKeyControlP, TransportKeyControlG};
    assert_keys(layout, ButtonRight, LayoutGestureHold, keys, test_count(keys));
    assert_one_key(layout, ButtonUp, LayoutGestureTap, TransportKeyEsc);
    layout_reader_free(layout_reader);
}

static char* layout_reader_test_repeat(const char* word, size_t times) {
    size_t length = strlen(word);
    char* repeated = malloc(times * length + 1);
    assert(repeated);

    for(size_t i = 0; i < times; i++) {
        memcpy(repeated + i * length, word, length);
    }

    repeated[times * length] = '\0';

    return repeated;
}

static void test_the_name_kept(void) {
    const LayoutSourceFakeField edges[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "1"}, {"Name", " ~"}};
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout = layout_reader_test_read(
        layout_reader, layout_reader_test_opening, test_count(layout_reader_test_opening));
    assert(layout != NULL);
    assert(strcmp(layout->name, "My layout") == 0);
    layout = layout_reader_test_read(layout_reader, edges, test_count(edges));
    assert(layout != NULL);
    assert(strcmp(layout->name, " ~") == 0);
    layout_reader_free(layout_reader);
}

static void test_the_longest_name(void) {
    char* name = layout_reader_test_repeat("a", layout_reader_test_long_name_length);
    const LayoutSourceFakeField fields[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "1"}, {"Name", name}};
    LayoutSource* source = layout_source_fake_alloc(fields, test_count(fields));
    assert(layout_source_size(source) == 4096);

    LayoutReader* layout_reader = layout_reader_alloc();
    LayoutRejection rejection;
    const Layout* layout = layout_reader_read(layout_reader, source, &rejection);

    layout_source_fake_free(source);
    assert(layout != NULL);
    assert(strcmp(layout->name, name) == 0);
    free(name);
    layout_reader_free(layout_reader);
}

static void test_a_name_past_the_room(void) {
    char* name = layout_reader_test_repeat("a", 4096);
    const LayoutSourceFakeField fields[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "1"}, {"Name", name}};
    LayoutSource* source = layout_source_fake_alloc(fields, test_count(fields));
    layout_source_fake_set_size(source, 4096);

    LayoutReader* layout_reader = layout_reader_alloc();
    LayoutRejection rejection;
    assert(layout_reader_read(layout_reader, source, &rejection) == NULL);
    layout_source_fake_free(source);
    free(name);
    layout_reader_free(layout_reader);
}

static void test_a_long_action(void) {
    char* action = layout_reader_test_repeat("up ", layout_reader_test_long_action_keys);
    action[strlen(action) - 1] = '\0';

    const LayoutSourceFakeField fields[] = {
        {"Filetype", "Claude Remote Layout"},
        {"Version", "1"},
        {"Name", "a"},
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", action},
    };
    LayoutSource* source = layout_source_fake_alloc(fields, test_count(fields));
    assert(layout_source_size(source) == 4096);

    LayoutReader* layout_reader = layout_reader_alloc();
    LayoutRejection rejection;
    const Layout* layout = layout_reader_read(layout_reader, source, &rejection);

    layout_source_fake_free(source);
    free(action);
    assert(layout != NULL);

    const LayoutCell* cell = &layout->cells[ButtonUp][LayoutGestureTap];
    assert(cell->action == ActionSend);
    assert(cell->keys.count == layout_reader_test_long_action_keys);

    for(size_t i = 0; i < cell->keys.count; i++) {
        assert(cell->keys.keys[i] == TransportKeyArrowUp);
    }

    layout_reader_free(layout_reader);
}

static void test_the_clear_chord(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Left"}, {"gesture", "hold"}, {"action", "ctrl+x ctrl+l"}};
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);

    const TransportKey keys[] = {TransportKeyControlX, TransportKeyControlL};
    assert_keys(layout, ButtonLeft, LayoutGestureHold, keys, test_count(keys));
    assert(!layout->cells[ButtonLeft][LayoutGestureHold].clears);
    layout_reader_free(layout_reader);
}

static void test_labels(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"},
        {"gesture", "hold"},
        {"action", "ctrl+x ctrl+f"},
        {"mark", "Command"},
        {"text", "effort high"},
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "esc"},
        {"text", "Esc"},
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"},
        {"mark", "Up"},
        {"button", "Left"},
        {"gesture", "tap"},
        {"action", "left"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);
    assert_label(layout, ButtonUp, LayoutGestureHold, LayoutMarkCommand, "effort high");
    assert_label(layout, ButtonRight, LayoutGestureHold, LayoutMarkNone, "Esc");
    assert_label(layout, ButtonUp, LayoutGestureTap, LayoutMarkArrowUp, NULL);
    assert_label(layout, ButtonLeft, LayoutGestureTap, LayoutMarkNone, NULL);
    layout_reader_free(layout_reader);
}

static void test_next_layout(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "OK"},
        {"gesture", "tap"},
        {"action", "Next Layout"},
        {"text", "next"},
        {"button", "OK"},
        {"gesture", "hold"},
        {"action", "next layout"},
    };
    LayoutReader* layout_reader = layout_reader_alloc();
    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, blocks, test_count(blocks));
    assert(layout != NULL);
    assert(layout->cells[ButtonOk][LayoutGestureTap].action == ActionNextLayout);
    assert(layout->cells[ButtonOk][LayoutGestureTap].keys.count == 0);
    assert_label(layout, ButtonOk, LayoutGestureTap, LayoutMarkNone, "next");
    assert(layout->cells[ButtonOk][LayoutGestureHold].action == ActionNextLayout);
    assert(layout->cells[ButtonOk][LayoutGestureHold].keys.count == 0);
    layout_reader_free(layout_reader);
}

static void test_a_long_label(void) {
    char* text = layout_reader_test_repeat("a", layout_reader_test_long_text_length);
    const LayoutSourceFakeField fields[] = {
        {"Filetype", "Claude Remote Layout"},
        {"Version", "1"},
        {"Name", "a"},
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"},
        {"text", text},
    };
    LayoutSource* source = layout_source_fake_alloc(fields, test_count(fields));
    assert(layout_source_size(source) == 4096);

    LayoutReader* layout_reader = layout_reader_alloc();
    LayoutRejection rejection;
    const Layout* layout = layout_reader_read(layout_reader, source, &rejection);

    layout_source_fake_free(source);
    assert(layout != NULL);
    assert_label(layout, ButtonUp, LayoutGestureTap, LayoutMarkNone, text);
    free(text);
    layout_reader_free(layout_reader);
}

static void test_past_the_room(void) {
    char* action = layout_reader_test_repeat("up ", 4097);
    action[strlen(action) - 1] = '\0';

    char* text = layout_reader_test_repeat("a", 4097);
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"},
        {"button", "Down"},
        {"gesture", "tap"},
        {"action", action},
        {"button", "Down"},
        {"gesture", "hold"},
        {"action", "voice"},
        {"text", text},
    };
    LayoutSource* source = layout_reader_test_source_alloc(blocks, test_count(blocks));
    layout_source_fake_set_size(source, 4096);

    LayoutReader* layout_reader = layout_reader_alloc();
    LayoutRejection rejection;
    const Layout* layout = layout_reader_read(layout_reader, source, &rejection);

    layout_source_fake_free(source);
    free(action);
    free(text);
    assert(layout != NULL);
    assert_one_key(layout, ButtonUp, LayoutGestureTap, TransportKeyArrowUp);
    assert_empty_cell(layout, ButtonDown, LayoutGestureTap);
    assert_empty_cell(layout, ButtonDown, LayoutGestureHold);
    layout_reader_free(layout_reader);
}

static void test_out_of_order(void) {
    const LayoutSourceFakeField gesture[] = {
        {"gesture", "tap"}, {"button", "Up"}, {"action", "up"}};
    const LayoutSourceFakeField text[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "up"}, {"text", "up"}, {"mark", "Up"}};
    assert(layout_reader_test_rejects_blocks(gesture, test_count(gesture)));
    assert(layout_reader_test_rejects_blocks(text, test_count(text)));
}

static void test_another_field(void) {
    const LayoutSourceFakeField acton[] = {{"button", "Up"}, {"gesture", "tap"}, {"acton", "up"}};
    const LayoutSourceFakeField capital[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"Action", "up"}};
    const LayoutSourceFakeField color[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "up"}, {"color", "black"}};
    assert(layout_reader_test_rejects_blocks(acton, test_count(acton)));
    assert(layout_reader_test_rejects_blocks(capital, test_count(capital)));
    assert(layout_reader_test_rejects_blocks(color, test_count(color)));
}

static void test_named_twice(void) {
    const LayoutSourceFakeField whole[] = {
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "esc"},
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "enter"},
    };
    const LayoutSourceFakeField broken[] = {
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "escape"},
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "enter"},
    };
    assert(layout_reader_test_rejects_blocks(whole, test_count(whole)));
    assert(layout_reader_test_rejects_blocks(broken, test_count(broken)));
}

static void test_at_the_cap(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "up"}};
    LayoutReader* layout_reader = layout_reader_alloc();
    LayoutSource* source = layout_reader_test_source_alloc(blocks, test_count(blocks));
    layout_source_fake_set_size(source, 4096);

    LayoutRejection rejection;
    const Layout* layout = layout_reader_read(layout_reader, source, &rejection);

    layout_source_fake_free(source);
    assert(layout != NULL);
    assert_one_key(layout, ButtonUp, LayoutGestureTap, TransportKeyArrowUp);
    source = layout_reader_test_source_alloc(blocks, test_count(blocks));
    layout_source_fake_set_size(source, 4097);
    assert(layout_reader_read(layout_reader, source, &rejection) == NULL);
    layout_source_fake_free(source);
    layout_reader_free(layout_reader);
}

static void test_read_again(void) {
    const LayoutSourceFakeField rejected[] = {
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"},
        {"text", "first"},
        {"button", "Down"},
        {"gesture", "tap"},
        {"action", "down"},
        {"color", "black"},
    };
    const LayoutSourceFakeField second[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "esc"}};
    LayoutReader* layout_reader = layout_reader_alloc();
    assert(layout_reader_test_read_blocks(layout_reader, rejected, test_count(rejected)) == NULL);

    const Layout* layout =
        layout_reader_test_read_blocks(layout_reader, second, test_count(second));
    assert(layout != NULL);
    assert_one_key(layout, ButtonUp, LayoutGestureTap, TransportKeyEsc);
    assert_label(layout, ButtonUp, LayoutGestureTap, LayoutMarkNone, NULL);
    assert_empty_cell(layout, ButtonDown, LayoutGestureTap);
    layout_reader_free(layout_reader);
}

static void test_too_large(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "up"}};
    LayoutSource* source = layout_reader_test_source_alloc(blocks, test_count(blocks));
    layout_source_fake_set_size(source, 4097);
    assert_rejected(source, LayoutRejectionReasonSize, 0);
}

static void test_not_a_layout_file(void) {
    const LayoutSourceFakeField version[] = {{"Version", "1"}, {"Name", "My layout"}};
    const LayoutSourceFakeField options[] = {
        {"Filetype", "Claude Remote Options"}, {"Version", "1"}, {"Name", "My layout"}};
    assert_rejected(
        layout_source_fake_alloc(version, test_count(version)), LayoutRejectionReasonType, 1);
    assert_rejected(
        layout_source_fake_alloc(options, test_count(options)), LayoutRejectionReasonType, 1);
    assert_rejected(layout_source_fake_alloc(options, 0), LayoutRejectionReasonType, 0);
}

static void test_another_version(void) {
    const LayoutSourceFakeField name[] = {
        {"Filetype", "Claude Remote Layout"}, {"Name", "My layout"}};
    const LayoutSourceFakeField second[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "2"}, {"Name", "My layout"}};
    assert_rejected(
        layout_source_fake_alloc(name, test_count(name)), LayoutRejectionReasonVersion, 2);
    assert_rejected(
        layout_source_fake_alloc(second, test_count(second)), LayoutRejectionReasonVersion, 2);
    assert_rejected(layout_source_fake_alloc(second, 1), LayoutRejectionReasonVersion, 0);
}

static void test_a_name_not_taken(void) {
    const LayoutSourceFakeField button[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "1"}, {"button", "Up"}};
    const LayoutSourceFakeField tab[] = {
        {"Filetype", "Claude Remote Layout"}, {"Version", "1"}, {"Name", "My\tlayout"}};
    assert_rejected(
        layout_source_fake_alloc(button, test_count(button)), LayoutRejectionReasonName, 3);
    assert_rejected(layout_source_fake_alloc(tab, test_count(tab)), LayoutRejectionReasonName, 3);
    assert_rejected(layout_source_fake_alloc(tab, 2), LayoutRejectionReasonName, 0);
}

static void test_a_field_out_of_place(void) {
    const LayoutSourceFakeField acton[] = {{"button", "Up"}, {"gesture", "tap"}, {"acton", "up"}};
    const LayoutSourceFakeField color[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "up"}, {"color", "black"}};
    assert_rejected(
        layout_reader_test_source_alloc(acton, test_count(acton)), LayoutRejectionReasonField, 6);
    assert_rejected(
        layout_reader_test_source_alloc(color, test_count(color)), LayoutRejectionReasonField, 7);
}

static void test_a_pair_named_again(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "esc"},
        {"button", "Right"},
        {"gesture", "hold"},
        {"action", "enter"},
    };
    assert_rejected(
        layout_reader_test_source_alloc(blocks, test_count(blocks)),
        LayoutRejectionReasonRepeat,
        8);
}

static void test_the_first_mistake(void) {
    const LayoutSourceFakeField options[] = {
        {"Filetype", "Claude Remote Options"}, {"Version", "1"}, {"Name", "My layout"}};
    const LayoutSourceFakeField twice[] = {
        {"Filetype", "Claude Remote Layout"},
        {"Version", "2"},
        {"Name", "My layout"},
        {"button", "Up"},
        {"gesture", "tap"},
        {"button", "Up"},
        {"gesture", "tap"},
    };
    LayoutSource* source = layout_source_fake_alloc(options, test_count(options));
    layout_source_fake_set_size(source, 4097);
    assert_rejected(source, LayoutRejectionReasonSize, 0);
    assert_rejected(
        layout_source_fake_alloc(twice, test_count(twice)), LayoutRejectionReasonVersion, 2);
}

static void test_no_reason(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "up"},
        {"button", "Down"},
        {"gesture", "hold"},
        {"action", "voice"},
    };
    assert_block_rejected(
        layout_reader_test_source_alloc(blocks, test_count(blocks)), LayoutRejectionReasonNone, 0);
}

static void test_an_unknown_button(void) {
    const char* const buttons[] = {"Back", "Top"};

    for(size_t i = 0; i < test_count(buttons); i++) {
        const LayoutSourceFakeField blocks[] = {
            {"button", buttons[i]}, {"gesture", "tap"}, {"action", "up"}};
        assert_block_rejected(
            layout_reader_test_source_alloc(blocks, test_count(blocks)),
            LayoutRejectionReasonButton,
            4);
    }
}

static void test_no_gesture(void) {
    const LayoutSourceFakeField action[] = {{"button", "Up"}, {"action", "up"}};
    const LayoutSourceFakeField press[] = {
        {"button", "Up"}, {"gesture", "press"}, {"action", "up"}};
    assert_block_rejected(
        layout_reader_test_source_alloc(action, test_count(action)),
        LayoutRejectionReasonGesture,
        5);
    assert_block_rejected(
        layout_reader_test_source_alloc(press, test_count(press)),
        LayoutRejectionReasonGesture,
        5);
    assert_block_rejected(
        layout_reader_test_source_alloc(action, 1), LayoutRejectionReasonGesture, 0);
}

static void test_an_action_left_out(void) {
    const LayoutSourceFakeField mark[] = {{"button", "Up"}, {"gesture", "tap"}, {"mark", "Up"}};
    const LayoutSourceFakeField button[] = {
        {"button", "Up"},
        {"gesture", "tap"},
        {"button", "Down"},
        {"gesture", "tap"},
        {"action", "down"},
    };
    assert_block_rejected(
        layout_reader_test_source_alloc(mark, test_count(mark)), LayoutRejectionReasonAction, 6);
    assert_block_rejected(
        layout_reader_test_source_alloc(button, test_count(button)),
        LayoutRejectionReasonAction,
        6);
    assert_block_rejected(
        layout_reader_test_source_alloc(mark, 2), LayoutRejectionReasonAction, 0);
}

static void test_a_tap_that_reads_voice(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "voice"}};
    assert_block_rejected(
        layout_reader_test_source_alloc(blocks, test_count(blocks)),
        LayoutRejectionReasonVoice,
        6);
}

static void test_a_key_not_allowed(void) {
    const char* const actions[] = {"pgup", "ctrl+c", "ctrl+x ctrl+c"};

    for(size_t i = 0; i < test_count(actions); i++) {
        const LayoutSourceFakeField blocks[] = {
            {"button", "Up"}, {"gesture", "tap"}, {"action", actions[i]}};
        assert_block_rejected(
            layout_reader_test_source_alloc(blocks, test_count(blocks)),
            LayoutRejectionReasonKey,
            6);
    }
}

static void test_a_label_not_allowed(void) {
    const LayoutSourceFakeField mark[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "up"}, {"mark", "Slash"}};
    const LayoutSourceFakeField text[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "up"}, {"text", ""}};
    assert_block_rejected(
        layout_reader_test_source_alloc(mark, test_count(mark)), LayoutRejectionReasonMark, 7);
    assert_block_rejected(
        layout_reader_test_source_alloc(text, test_count(text)), LayoutRejectionReasonText, 7);
}

static void test_the_first_block(void) {
    const LayoutSourceFakeField two[] = {
        {"button", "Up"},
        {"gesture", "tap"},
        {"action", "ctrl+c"},
        {"button", "Back"},
        {"gesture", "tap"},
        {"action", "up"},
    };
    const LayoutSourceFakeField one[] = {
        {"button", "Back"}, {"gesture", "tap"}, {"action", "ctrl+c"}};
    assert_block_rejected(
        layout_reader_test_source_alloc(two, test_count(two)), LayoutRejectionReasonKey, 6);
    assert_block_rejected(
        layout_reader_test_source_alloc(one, test_count(one)), LayoutRejectionReasonButton, 4);
}

static void test_a_rejection_after_it(void) {
    const LayoutSourceFakeField blocks[] = {
        {"button", "Up"}, {"gesture", "tap"}, {"action", "ctrl+c"}, {"color", "black"}};
    assert_rejected(
        layout_reader_test_source_alloc(blocks, test_count(blocks)),
        LayoutRejectionReasonField,
        7);
}

int main(void) {
    test_run(test_the_opening_alone);
    test_run(test_another_type_or_version);
    test_run(test_no_name);
    test_run(test_a_name_outside_ascii);
    test_run(test_the_name_kept);
    test_run(test_the_longest_name);
    test_run(test_a_name_past_the_room);
    test_run(test_blocks);
    test_run(test_skipped);
    test_run(test_keys);
    test_run(test_voice);
    test_run(test_no_action);
    test_run(test_voice_on_a_tap);
    test_run(test_the_rest_stands);
    test_run(test_a_chord);
    test_run(test_a_long_action);
    test_run(test_the_clear_chord);
    test_run(test_labels);
    test_run(test_next_layout);
    test_run(test_a_long_label);
    test_run(test_past_the_room);
    test_run(test_out_of_order);
    test_run(test_another_field);
    test_run(test_named_twice);
    test_run(test_at_the_cap);
    test_run(test_read_again);
    test_run(test_too_large);
    test_run(test_not_a_layout_file);
    test_run(test_another_version);
    test_run(test_a_name_not_taken);
    test_run(test_a_field_out_of_place);
    test_run(test_a_pair_named_again);
    test_run(test_the_first_mistake);
    test_run(test_no_reason);
    test_run(test_an_unknown_button);
    test_run(test_no_gesture);
    test_run(test_an_action_left_out);
    test_run(test_a_tap_that_reads_voice);
    test_run(test_a_key_not_allowed);
    test_run(test_a_label_not_allowed);
    test_run(test_the_first_block);
    test_run(test_a_rejection_after_it);

    return 0;
}
