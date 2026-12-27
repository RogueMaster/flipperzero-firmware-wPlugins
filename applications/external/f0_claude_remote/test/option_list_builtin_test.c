#include "option_list_builtin.h"
#include "option_toggle.h"
#include "test.h"
#include "unassigned_look.h"

static void assert_each_option_holds_its_values_and_opening(const OptionList* option_list) {
    assert(option_list->options[OptionVibration].value_count == 2);
    assert(option_list->options[OptionVibration].opening_value == OptionToggleOn);
    assert(option_list->options[OptionBacklight].value_count == 2);
    assert(option_list->options[OptionBacklight].opening_value == OptionToggleOn);
    assert(option_list->options[OptionUnassigned].value_count == 3);
    assert(option_list->options[OptionUnassigned].opening_value == UnassignedLookDots);
}

static void test_each_option_holds_its_values_and_opening(void) {
    assert_each_option_holds_its_values_and_opening(option_list_builtin_for(""));
    assert_each_option_holds_its_values_and_opening(option_list_builtin_for("10-read"));
}

static void test_both_lists_share_one_table_of_options(void) {
    const OptionList* layout_list = option_list_builtin_for("");
    const OptionList* file_list = option_list_builtin_for("10-read");
    assert(&layout_list->options[OptionVibration] == &file_list->options[OptionVibration]);
}

static void test_the_builtin_layout_rows_are_vibration_then_backlight(void) {
    const OptionList* option_list = option_list_builtin_for("");
    assert(option_list->row_count == 2);
    assert(option_list->shown_row_count == 3);
    assert(option_list->rows[0].kind == OptionListRowKindOption);
    assert(option_list->rows[0].option == OptionVibration);
    assert(option_list->rows[1].kind == OptionListRowKindOption);
    assert(option_list->rows[1].option == OptionBacklight);
}

static void test_a_file_rows_are_layout_unassigned_vibration_then_backlight(void) {
    const OptionList* option_list = option_list_builtin_for("10-read");
    assert(option_list->row_count == 4);
    assert(option_list->shown_row_count == 3);
    assert(option_list->rows[0].kind == OptionListRowKindLayout);
    assert(option_list->rows[1].kind == OptionListRowKindOption);
    assert(option_list->rows[1].option == OptionUnassigned);
    assert(option_list->rows[2].kind == OptionListRowKindOption);
    assert(option_list->rows[2].option == OptionVibration);
    assert(option_list->rows[3].kind == OptionListRowKindOption);
    assert(option_list->rows[3].option == OptionBacklight);
}

int main(void) {
    test_run(test_each_option_holds_its_values_and_opening);
    test_run(test_both_lists_share_one_table_of_options);
    test_run(test_the_builtin_layout_rows_are_vibration_then_backlight);
    test_run(test_a_file_rows_are_layout_unassigned_vibration_then_backlight);

    return 0;
}
