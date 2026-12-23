#include "option_list_builtin.h"

#include "option_toggle.h"
#include "unassigned_look.h"

static const OptionListEntry option_list_builtin_options[OptionMAX] = {
    [OptionVibration] = {.value_count = OptionToggleMAX, .opening_value = OptionToggleOn},
    [OptionBacklight] = {.value_count = OptionToggleMAX, .opening_value = OptionToggleOn},
    [OptionUnassigned] = {.value_count = UnassignedLookMAX, .opening_value = UnassignedLookDots},
};

static const OptionList option_list_builtin_layout = {
    .options = option_list_builtin_options,
    OPTION_LIST_ROWS({.option = OptionVibration}, {.option = OptionBacklight}),
    .shown_row_count = 3,
};

static const OptionList option_list_builtin_file = {
    .options = option_list_builtin_options,
    OPTION_LIST_ROWS(
        {.kind = OptionListRowKindLayout},
        {.option = OptionUnassigned},
        {.option = OptionVibration},
        {.option = OptionBacklight}),
    .shown_row_count = 3,
};

const OptionList* option_list_builtin_for(const char* layout_file) {
    return layout_file[0] == '\0' ? &option_list_builtin_layout : &option_list_builtin_file;
}
