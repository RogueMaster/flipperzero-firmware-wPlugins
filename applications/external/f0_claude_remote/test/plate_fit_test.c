#include "plate_fit.h"
#include "test.h"

static const PlateFitRange up_widths[] = {
    {.least = 22, .most = 62},
};

static const PlateFitRange left_widths[] = {
    {.least = 17, .most = 37},
};

static const PlateFitRange right_widths[] = {
    {.least = 17, .most = 17},
    {.least = 25, .most = 25},
    {.least = 27, .most = 27},
    {.least = 29, .most = 29},
    {.least = 31, .most = 31},
    {.least = 33, .most = 33},
    {.least = 35, .most = 35},
};

static const PlateFitPlate up_plate = {
    .widths = up_widths,
    .width_count = test_count(up_widths),
    .least = {[LayoutGestureTap] = 11, [LayoutGestureHold] = 11},
    .unassigned = {[LayoutGestureTap] = 11, [LayoutGestureHold] = 11},
};

static const PlateFitPlate left_plate = {
    .widths = left_widths,
    .width_count = test_count(left_widths),
    .least = {[LayoutGestureTap] = 8, [LayoutGestureHold] = 9},
    .unassigned = {[LayoutGestureTap] = 11, [LayoutGestureHold] = 11},
};

static const PlateFitPlate right_plate = {
    .widths = right_widths,
    .width_count = test_count(right_widths),
    .least = {[LayoutGestureTap] = 8, [LayoutGestureHold] = 9},
    .unassigned = {[LayoutGestureTap] = 11, [LayoutGestureHold] = 9},
};

static PlateFitLabel mark(size_t width) {
    return (PlateFitLabel){.before = 2, .width = width, .after = 2};
}

static PlateFitLabel text(size_t width) {
    return (PlateFitLabel){.before = 2, .width = width, .after = 3};
}

static PlateFitLabel unassigned(void) {
    return (PlateFitLabel){.unassigned = true};
}

static void test_the_widest_is_the_last_width(void) {
    assert(plate_fit_most(&up_plate) == 62);
    assert(plate_fit_most(&right_plate) == 35);
}

static void test_labels_filling_the_widest_fit_exactly(void) {
    PlateFitLabel labels[LayoutGestureMAX] = {
        [LayoutGestureTap] = mark(7),
        [LayoutGestureHold] = text(46),
    };
    size_t widths[LayoutGestureMAX];
    plate_fit(&up_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 11);
    assert(widths[LayoutGestureHold] == 51);
    assert(plate_fit_offset(11, &labels[LayoutGestureTap]) == 2);
    assert(plate_fit_offset(51, &labels[LayoutGestureHold]) == 2);
}

static void test_empty_labels_are_raised_to_the_least(void) {
    PlateFitLabel labels[LayoutGestureMAX] = {
        [LayoutGestureTap] = text(0),
        [LayoutGestureHold] = text(0),
    };
    size_t widths[LayoutGestureMAX];
    plate_fit(&up_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 11);
    assert(widths[LayoutGestureHold] == 11);
    assert(plate_fit_offset(11, &labels[LayoutGestureTap]) == 5);
    assert(plate_fit_offset(11, &labels[LayoutGestureHold]) == 5);
}

static void test_labels_between_widths_take_the_next(void) {
    PlateFitLabel labels[LayoutGestureMAX] = {
        [LayoutGestureTap] = mark(4),
        [LayoutGestureHold] = text(9),
    };
    size_t widths[LayoutGestureMAX];
    plate_fit(&right_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 8);
    assert(widths[LayoutGestureHold] == 17);
    assert(plate_fit_offset(17, &labels[LayoutGestureHold]) == 3);

    labels[LayoutGestureHold] = text(14);
    plate_fit(&right_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 8);
    assert(widths[LayoutGestureHold] == 19);
    assert(plate_fit_offset(19, &labels[LayoutGestureHold]) == 2);
}

static void test_the_narrower_label_past_every_width_stays_whole(void) {
    PlateFitLabel labels[LayoutGestureMAX] = {
        [LayoutGestureTap] = mark(4),
        [LayoutGestureHold] = text(40),
    };
    size_t widths[LayoutGestureMAX];
    plate_fit(&right_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 8);
    assert(widths[LayoutGestureHold] == 27);

    labels[LayoutGestureTap] = text(40);
    labels[LayoutGestureHold] = mark(4);
    plate_fit(&right_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 26);
    assert(widths[LayoutGestureHold] == 9);
}

static void test_an_unassigned_half_takes_its_own_width(void) {
    PlateFitLabel labels[LayoutGestureMAX] = {
        [LayoutGestureTap] = unassigned(),
        [LayoutGestureHold] = text(14),
    };
    size_t widths[LayoutGestureMAX];
    plate_fit(&left_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 11);
    assert(widths[LayoutGestureHold] == 19);

    labels[LayoutGestureHold] = text(21);
    plate_fit(&left_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 11);
    assert(widths[LayoutGestureHold] == 26);

    labels[LayoutGestureTap] = mark(4);
    labels[LayoutGestureHold] = unassigned();
    plate_fit(&left_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 8);
    assert(widths[LayoutGestureHold] == 11);
}

static void test_an_unassigned_half_gives_a_long_label_its_room(void) {
    PlateFitLabel labels[LayoutGestureMAX] = {
        [LayoutGestureTap] = unassigned(),
        [LayoutGestureHold] = text(22),
    };
    size_t widths[LayoutGestureMAX];
    plate_fit(&left_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 8);
    assert(widths[LayoutGestureHold] == 27);
}

static void test_two_unassigned_halves_take_the_next_width(void) {
    PlateFitLabel labels[LayoutGestureMAX] = {
        [LayoutGestureTap] = unassigned(),
        [LayoutGestureHold] = unassigned(),
    };
    size_t widths[LayoutGestureMAX];
    plate_fit(&right_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 11);
    assert(widths[LayoutGestureHold] == 14);
}

static void test_labels_too_wide_together_halve_the_plate(void) {
    PlateFitLabel labels[LayoutGestureMAX] = {
        [LayoutGestureTap] = text(30),
        [LayoutGestureHold] = text(30),
    };
    size_t widths[LayoutGestureMAX];
    plate_fit(&right_plate, labels, widths);
    assert(widths[LayoutGestureTap] == 17);
    assert(widths[LayoutGestureHold] == 18);
}

static void test_a_label_overflowing_its_margins_centers_on_its_half(void) {
    PlateFitLabel label = text(48);
    assert(plate_fit_offset(52, &label) == 2);

    label = mark(7);
    assert(plate_fit_offset(9, &label) == 1);

    label = mark(9);
    assert(plate_fit_offset(8, &label) == 0);
}

int main(void) {
    test_run(test_the_widest_is_the_last_width);
    test_run(test_labels_filling_the_widest_fit_exactly);
    test_run(test_empty_labels_are_raised_to_the_least);
    test_run(test_labels_between_widths_take_the_next);
    test_run(test_the_narrower_label_past_every_width_stays_whole);
    test_run(test_an_unassigned_half_takes_its_own_width);
    test_run(test_an_unassigned_half_gives_a_long_label_its_room);
    test_run(test_two_unassigned_halves_take_the_next_width);
    test_run(test_labels_too_wide_together_halve_the_plate);
    test_run(test_a_label_overflowing_its_margins_centers_on_its_half);

    return 0;
}
