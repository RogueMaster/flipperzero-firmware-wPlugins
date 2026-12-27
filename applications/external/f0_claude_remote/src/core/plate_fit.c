#include "plate_fit.h"

static size_t plate_fit_taken(const PlateFitLabel* label) {
    return label->before + label->width + label->after;
}

static size_t plate_fit_need(const PlateFitLabel* label, size_t least) {
    size_t need = plate_fit_taken(label);

    return need > least ? need : least;
}

static size_t plate_fit_half(
    const PlateFitPlate* plate,
    const PlateFitLabel labels[LayoutGestureMAX],
    LayoutGesture gesture,
    size_t other) {
    size_t need = plate_fit_need(&labels[gesture], plate->least[gesture]);
    size_t unassigned = plate->unassigned[gesture];

    if(labels[gesture].unassigned && unassigned + other <= plate_fit_most(plate)) {
        return unassigned;
    }

    return need;
}

static size_t plate_fit_total(const PlateFitPlate* plate, size_t wanted) {
    for(size_t i = 0; i < plate->width_count; i++) {
        if(plate->widths[i].most >= wanted) {
            return plate->widths[i].least > wanted ? plate->widths[i].least : wanted;
        }
    }

    return plate_fit_most(plate);
}

size_t plate_fit_most(const PlateFitPlate* plate) {
    return plate->widths[plate->width_count - 1].most;
}

void plate_fit(
    const PlateFitPlate* plate,
    const PlateFitLabel labels[LayoutGestureMAX],
    size_t widths[LayoutGestureMAX]) {
    size_t hold_need = plate_fit_need(&labels[LayoutGestureHold], plate->least[LayoutGestureHold]);
    size_t tap = plate_fit_half(plate, labels, LayoutGestureTap, hold_need);
    size_t hold = plate_fit_half(plate, labels, LayoutGestureHold, tap);
    size_t most = plate_fit_most(plate);

    if(tap + hold <= most) {
        widths[LayoutGestureTap] = tap;
        widths[LayoutGestureHold] = plate_fit_total(plate, tap + hold) - tap;
    } else if(tap <= hold && tap + plate->least[LayoutGestureHold] <= most) {
        widths[LayoutGestureTap] = tap;
        widths[LayoutGestureHold] = most - tap;
    } else if(hold < tap && hold + plate->least[LayoutGestureTap] <= most) {
        widths[LayoutGestureTap] = most - hold;
        widths[LayoutGestureHold] = hold;
    } else {
        widths[LayoutGestureTap] = most / 2;
        widths[LayoutGestureHold] = most - most / 2;
    }
}

/* A label past its margins is centered on the half: a text cut with `...` may end a pixel past
 * its room, and a mark whose text was cut away may be wider than its margins allow. */
size_t plate_fit_offset(size_t width, const PlateFitLabel* label) {
    size_t taken = plate_fit_taken(label);

    if(width >= taken) {
        return label->before + (width - taken) / 2;
    }

    return width > label->width ? (width - label->width) / 2 : 0;
}
