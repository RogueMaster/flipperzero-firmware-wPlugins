#include "option_choice.h"

#include <stdlib.h>

struct OptionChoice {
    const OptionList* option_list;
    size_t values[OptionMAX];
    size_t cursor;
    size_t first_shown_row;
};

typedef size_t (*OptionChoiceStep)(size_t index, size_t count);

typedef Action (*OptionChoiceRowTap)(OptionChoice* option_choice, KeymapKey key, Option option);

static const Action option_choice_layout_steps[KeymapKeyMAX] = {
    [KeymapKeyLeft] = ActionPreviousLayout,
    [KeymapKeyRight] = ActionNextLayout,
};

static size_t option_choice_next(size_t index, size_t count) {
    return (index + 1) % count;
}

static size_t option_choice_previous(size_t index, size_t count) {
    return (index + count - 1) % count;
}

static const OptionChoiceStep option_choice_steps[KeymapKeyMAX] = {
    [KeymapKeyUp] = option_choice_previous,
    [KeymapKeyDown] = option_choice_next,
    [KeymapKeyLeft] = option_choice_previous,
    [KeymapKeyRight] = option_choice_next,
};

static Action option_choice_tap_option(OptionChoice* option_choice, KeymapKey key, Option option) {
    size_t value_count = option_choice->option_list->options[option].value_count;
    option_choice->values[option] =
        option_choice_steps[key](option_choice->values[option], value_count);

    return ActionNone;
}

static Action option_choice_tap_layout(OptionChoice* option_choice, KeymapKey key, Option option) {
    (void)option_choice;
    (void)option;

    return option_choice_layout_steps[key];
}

static const OptionChoiceRowTap option_choice_row_taps[OptionListRowKindMAX] = {
    [OptionListRowKindOption] = option_choice_tap_option,
    [OptionListRowKindLayout] = option_choice_tap_layout,
};

static void option_choice_move_cursor(OptionChoice* option_choice, size_t row) {
    size_t shown_row_count = option_choice->option_list->shown_row_count;

    option_choice->cursor = row;

    if(row < option_choice->first_shown_row) {
        option_choice->first_shown_row = row;
    } else if(row >= option_choice->first_shown_row + shown_row_count) {
        option_choice->first_shown_row = row + 1 - shown_row_count;
    }
}

OptionChoice* option_choice_alloc(const OptionList* option_list) {
    OptionChoice* option_choice = malloc(sizeof(OptionChoice));
    option_choice->option_list = option_list;

    for(Option option = 0; option < OptionMAX; option++) {
        option_choice->values[option] = option_list->options[option].opening_value;
    }

    option_choice->cursor = 0;
    option_choice->first_shown_row = 0;

    return option_choice;
}

void option_choice_free(OptionChoice* option_choice) {
    free(option_choice);
}

Action option_choice_tap(OptionChoice* option_choice, KeymapKey key) {
    const OptionList* option_list = option_choice->option_list;

    if(key == KeymapKeyUp || key == KeymapKeyDown) {
        option_choice_move_cursor(
            option_choice,
            option_choice_steps[key](option_choice->cursor, option_list->row_count));
    } else if(key == KeymapKeyLeft || key == KeymapKeyRight) {
        const OptionListRow* row = &option_list->rows[option_choice->cursor];

        return option_choice_row_taps[row->kind](option_choice, key, row->option);
    }

    return ActionNone;
}

void option_choice_set_value(OptionChoice* option_choice, Option option, size_t value) {
    option_choice->values[option] = value;
}

const OptionList* option_choice_list(const OptionChoice* option_choice) {
    return option_choice->option_list;
}

size_t option_choice_value(const OptionChoice* option_choice, Option option) {
    return option_choice->values[option];
}

size_t option_choice_cursor(const OptionChoice* option_choice) {
    return option_choice->cursor;
}

size_t option_choice_first_shown_row(const OptionChoice* option_choice) {
    return option_choice->first_shown_row;
}
