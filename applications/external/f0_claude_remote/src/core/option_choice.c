#include "option_choice.h"

#include <stdlib.h>

struct OptionChoice {
    const OptionList* option_list;
    size_t values[OptionMAX];
    size_t cursor;
    size_t first_shown_row;
};

typedef size_t (*OptionChoiceStep)(size_t index, size_t count);

typedef Action (*OptionChoiceRowTap)(OptionChoice* option_choice, Button button, Option option);

static const Action option_choice_layout_steps[ButtonMAX] = {
    [ButtonLeft] = ActionPreviousLayout,
    [ButtonRight] = ActionNextLayout,
};

static size_t option_choice_next(size_t index, size_t count) {
    return (index + 1) % count;
}

static size_t option_choice_previous(size_t index, size_t count) {
    return (index + count - 1) % count;
}

static const OptionChoiceStep option_choice_steps[ButtonMAX] = {
    [ButtonUp] = option_choice_previous,
    [ButtonDown] = option_choice_next,
    [ButtonLeft] = option_choice_previous,
    [ButtonRight] = option_choice_next,
};

static Action option_choice_tap_option(OptionChoice* option_choice, Button button, Option option) {
    size_t value_count = option_choice->option_list->options[option].value_count;
    option_choice->values[option] =
        option_choice_steps[button](option_choice->values[option], value_count);

    return ActionNone;
}

static Action option_choice_tap_layout(OptionChoice* option_choice, Button button, Option option) {
    (void)option_choice;
    (void)option;

    return option_choice_layout_steps[button];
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

Action option_choice_tap(OptionChoice* option_choice, Button button) {
    const OptionList* option_list = option_choice->option_list;

    if(button == ButtonUp || button == ButtonDown) {
        option_choice_move_cursor(
            option_choice,
            option_choice_steps[button](option_choice->cursor, option_list->row_count));
    } else if(button == ButtonLeft || button == ButtonRight) {
        const OptionListRow* row = &option_list->rows[option_choice->cursor];

        return option_choice_row_taps[row->kind](option_choice, button, row->option);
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
