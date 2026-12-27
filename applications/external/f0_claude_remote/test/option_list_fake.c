#include "option_list_fake.h"

#include "option_toggle.h"
#include "unassigned_look.h"

static const OptionList option_list_fake_short_list = {
    .options =
        (const OptionListEntry[OptionMAX]){
            [OptionVibration] = {.value_count = 2, .opening_value = OptionToggleOn},
            [OptionBacklight] = {.value_count = 2, .opening_value = OptionToggleOn},
            [OptionUnassigned] = {.value_count = 2, .opening_value = UnassignedLookTread},
        },
    OPTION_LIST_ROWS({.option = OptionVibration}, {.option = OptionBacklight}),
    .shown_row_count = 3,
};

static const OptionList option_list_fake_long_list = {
    .options =
        (const OptionListEntry[OptionMAX]){
            [OptionVibration] = {.value_count = 3, .opening_value = 0},
            [OptionBacklight] = {.value_count = 4, .opening_value = 2},
        },
    OPTION_LIST_ROWS(
        {.option = OptionVibration},
        {.option = OptionVibration},
        {.option = OptionBacklight},
        {.option = OptionBacklight}),
    .shown_row_count = 3,
};

static const OptionList option_list_fake_layout_list = {
    .options =
        (const OptionListEntry[OptionMAX]){
            [OptionVibration] = {.value_count = 2, .opening_value = OptionToggleOn},
            [OptionBacklight] = {.value_count = 2, .opening_value = OptionToggleOn},
        },
    OPTION_LIST_ROWS(
        {.kind = OptionListRowKindLayout},
        {.option = OptionVibration},
        {.option = OptionBacklight}),
    .shown_row_count = 3,
};

const OptionList* option_list_fake_short(void) {
    return &option_list_fake_short_list;
}

const OptionList* option_list_fake_long(void) {
    return &option_list_fake_long_list;
}

const OptionList* option_list_fake_layout(void) {
    return &option_list_fake_layout_list;
}
