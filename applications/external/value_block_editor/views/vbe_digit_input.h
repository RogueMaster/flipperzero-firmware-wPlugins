#pragma once

#include <gui/view.h>

/** Digit editor: <> picks a digit, ^v changes it, OK saves, Back cancels (handled by the
 *  view dispatcher). Works on a sign + 64-bit magnitude so it covers u64 and i64 ranges. */

typedef struct VbeDigitInput VbeDigitInput;

typedef void (*VbeDigitInputCallback)(void* context, bool negative, uint64_t magnitude);

VbeDigitInput* vbe_digit_input_alloc(void);
void vbe_digit_input_free(VbeDigitInput* digit_input);
View* vbe_digit_input_get_view(VbeDigitInput* digit_input);

void vbe_digit_input_set_callback(
    VbeDigitInput* digit_input,
    VbeDigitInputCallback callback,
    void* context);

/**
 * @param title           header text (truncated to 23 chars)
 * @param negative        initial sign (ignored when !allow_negative)
 * @param magnitude       initial absolute value
 * @param allow_negative  show a sign position; range is [-max_neg, max_pos]
 * @param min_pos         smallest accepted value when !allow_negative (e.g. 1 for a step)
 * @param max_pos         largest accepted positive value
 * @param max_neg         largest accepted magnitude of a negative value
 */
void vbe_digit_input_setup(
    VbeDigitInput* digit_input,
    const char* title,
    bool negative,
    uint64_t magnitude,
    bool allow_negative,
    uint64_t min_pos,
    uint64_t max_pos,
    uint64_t max_neg);
