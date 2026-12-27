#include "layout_reader.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "layout_vocabulary.h"

struct LayoutReader {
    Layout layout;
    bool named[ButtonMAX][LayoutGestureMAX];

    TransportKey* keys;
    size_t key_count;

    char* texts;
    size_t text_count;
};

static const char* const layout_reader_type = "Claude Remote Layout";
static const char* const layout_reader_version = "1";

static const size_t layout_reader_size_max = 4096;

/* A key's name is a byte at least, with a space before the next. */
static const size_t layout_reader_key_size_min = 2;

static const Button layout_reader_no_button = ButtonMAX;

static const LayoutGesture layout_reader_no_gesture = LayoutGestureMAX;

static size_t layout_reader_key_count_max(void) {
    return layout_reader_size_max / layout_reader_key_size_min;
}

/* The keys go past the last cell written, and stay only if their block's cell is whole. */
static bool
    layout_reader_take_keys(LayoutReader* layout_reader, const char* value, KeySequence* keys) {
    size_t room = layout_reader_key_count_max() - layout_reader->key_count;
    TransportKey* run = &layout_reader->keys[layout_reader->key_count];
    size_t count = 0;

    if(!layout_vocabulary_keys(value, run, room, &count)) {
        return false;
    }

    keys->keys = run;
    keys->count = count;

    return true;
}

/* Like the keys, a text goes past the last one kept: a cell's stays only with a whole cell, the
 * name at once. */
static bool
    layout_reader_take_text(LayoutReader* layout_reader, const char* value, const char** text) {
    size_t size = strlen(value) + 1;

    if(!layout_vocabulary_text(value) ||
       size > layout_reader_size_max - layout_reader->text_count) {
        return false;
    }

    *text = memcpy(&layout_reader->texts[layout_reader->text_count], value, size);

    return true;
}

static LayoutRejectionReason layout_reader_take_action(
    LayoutReader* layout_reader,
    const char* value,
    LayoutGesture gesture,
    LayoutCell* cell) {
    if(layout_vocabulary_voice(value)) {
        cell->action = ActionVoiceStart;

        return gesture == LayoutGestureHold ? LayoutRejectionReasonNone :
                                              LayoutRejectionReasonVoice;
    }

    if(layout_vocabulary_next_layout(value)) {
        cell->action = ActionNextLayout;

        return LayoutRejectionReasonNone;
    }

    cell->action = ActionSend;

    return layout_reader_take_keys(layout_reader, value, &cell->keys) ? LayoutRejectionReasonNone :
                                                                        LayoutRejectionReasonKey;
}

static void layout_reader_keep_text(LayoutReader* layout_reader, const char* text) {
    layout_reader->text_count += strlen(text) + 1;
}

static void layout_reader_keep_cell(
    LayoutReader* layout_reader,
    Button button,
    LayoutGesture gesture,
    const LayoutCell* cell) {
    layout_reader->layout.cells[button][gesture] = *cell;
    layout_reader->key_count += cell->keys.count;

    if(cell->label.text != NULL) {
        layout_reader_keep_text(layout_reader, cell->label.text);
    }
}

static void layout_reader_reject(
    const LayoutSource* source,
    LayoutRejectionReason reason,
    LayoutRejection* rejection) {
    rejection->reason = reason;
    rejection->line = layout_source_line(source);
}

/* Only the first block not loaded is told of: a reason held already stays. */
static void layout_reader_reject_block(
    const LayoutSource* source,
    LayoutRejectionReason reason,
    LayoutRejection* rejection) {
    if(rejection->reason == LayoutRejectionReasonNone) {
        layout_reader_reject(source, reason, rejection);
    }
}

/* False for a cell not whole. A mistake does not end the reading: a field left unread would stand
 * where the next block's button is read. */
static bool layout_reader_read_cell(
    LayoutReader* layout_reader,
    LayoutSource* source,
    LayoutGesture gesture,
    LayoutCell* cell,
    LayoutRejection* rejection) {
    const char* value = NULL;
    LayoutRejectionReason reason = LayoutRejectionReasonAction;

    if(layout_source_read(source, "action", &value) == LayoutSourceReadValue) {
        reason = layout_reader_take_action(layout_reader, value, gesture, cell);
    }

    bool whole = reason == LayoutRejectionReasonNone;

    if(!whole) {
        layout_reader_reject_block(source, reason, rejection);
    }

    if(layout_source_read(source, "mark", &value) == LayoutSourceReadValue &&
       !layout_vocabulary_mark(value, &cell->label.mark)) {
        layout_reader_reject_block(source, LayoutRejectionReasonMark, rejection);
        whole = false;
    }

    if(layout_source_read(source, "text", &value) == LayoutSourceReadValue &&
       !layout_reader_take_text(layout_reader, value, &cell->label.text)) {
        layout_reader_reject_block(source, LayoutRejectionReasonText, rejection);
        whole = false;
    }

    return whole;
}

/* False for a pair named before, whole or not, which rejects the file. It is told at its gesture,
 * where the pair is whole and the last read is the mistake's own. */
static bool layout_reader_read_block(
    LayoutReader* layout_reader,
    LayoutSource* source,
    const char* value,
    LayoutRejection* rejection) {
    Button button = layout_reader_no_button;

    if(!layout_vocabulary_button(value, &button)) {
        layout_reader_reject_block(source, LayoutRejectionReasonButton, rejection);
    }

    LayoutGesture gesture = layout_reader_no_gesture;

    if(layout_source_read(source, "gesture", &value) != LayoutSourceReadValue ||
       !layout_vocabulary_gesture(value, &gesture)) {
        layout_reader_reject_block(source, LayoutRejectionReasonGesture, rejection);
    }

    bool paired = button != layout_reader_no_button && gesture != layout_reader_no_gesture;

    if(paired && layout_reader->named[button][gesture]) {
        layout_reader_reject(source, LayoutRejectionReasonRepeat, rejection);

        return false;
    }

    LayoutCell cell = {.action = ActionNone};
    bool whole = layout_reader_read_cell(layout_reader, source, gesture, &cell, rejection);

    if(paired) {
        layout_reader->named[button][gesture] = true;

        if(whole) {
            layout_reader_keep_cell(layout_reader, button, gesture, &cell);
        }
    }

    return true;
}

static bool layout_reader_read_opening(
    LayoutReader* layout_reader,
    LayoutSource* source,
    LayoutRejection* rejection) {
    const char* value = NULL;

    if(layout_source_read(source, "Filetype", &value) != LayoutSourceReadValue ||
       strcmp(value, layout_reader_type) != 0) {
        layout_reader_reject(source, LayoutRejectionReasonType, rejection);

        return false;
    }

    if(layout_source_read(source, "Version", &value) != LayoutSourceReadValue ||
       strcmp(value, layout_reader_version) != 0) {
        layout_reader_reject(source, LayoutRejectionReasonVersion, rejection);

        return false;
    }

    if(layout_source_read(source, "Name", &value) != LayoutSourceReadValue ||
       !layout_reader_take_text(layout_reader, value, &layout_reader->layout.name)) {
        layout_reader_reject(source, LayoutRejectionReasonName, rejection);

        return false;
    }

    layout_reader_keep_text(layout_reader, layout_reader->layout.name);

    return true;
}

LayoutReader* layout_reader_alloc(void) {
    LayoutReader* layout_reader = malloc(sizeof(LayoutReader));
    layout_reader->keys = malloc(layout_reader_key_count_max() * sizeof(TransportKey));
    layout_reader->texts = malloc(layout_reader_size_max);

    return layout_reader;
}

void layout_reader_free(LayoutReader* layout_reader) {
    free(layout_reader->keys);
    free(layout_reader->texts);
    free(layout_reader);
}

const Layout* layout_reader_read(
    LayoutReader* layout_reader,
    LayoutSource* source,
    LayoutRejection* rejection) {
    layout_reader->layout = (Layout){0};
    memset(layout_reader->named, 0, sizeof(layout_reader->named));
    layout_reader->key_count = 0;
    layout_reader->text_count = 0;
    *rejection = (LayoutRejection){LayoutRejectionReasonNone, 0};

    if(layout_source_size(source) > layout_reader_size_max) {
        layout_reader_reject(source, LayoutRejectionReasonSize, rejection);

        return NULL;
    }

    if(!layout_reader_read_opening(layout_reader, source, rejection)) {
        return NULL;
    }

    const char* value = NULL;
    LayoutSourceRead read = layout_source_read(source, "button", &value);

    while(read == LayoutSourceReadValue) {
        if(!layout_reader_read_block(layout_reader, source, value, rejection)) {
            return NULL;
        }

        read = layout_source_read(source, "button", &value);
    }

    if(read != LayoutSourceReadEnd) {
        layout_reader_reject(source, LayoutRejectionReasonField, rejection);

        return NULL;
    }

    return &layout_reader->layout;
}
