#include "math_pythagoras.h"

#include <math.h>

#define MATH_DEG_TO_RAD 0.017453292519943295f

bool math_pythagoras_project(
    float distance_mm,
    float pitch_deg,
    MathPythagorasProjection* projection) {
    if(!projection || !isfinite(distance_mm) || !isfinite(pitch_deg) || distance_mm < 0.0f ||
       pitch_deg < -90.0f || pitch_deg > 90.0f) {
        return false;
    }

    /* 显式处理竖直边界，避免浮点 cos(π/2) 产生微小负水平距离。 */
    const float radians = pitch_deg * MATH_DEG_TO_RAD;
    const MathPythagorasProjection result = {
        .horizontal_mm = fabsf(pitch_deg) == 90.0f ? 0.0f : distance_mm * cosf(radians),
        .vertical_mm = distance_mm * sinf(radians),
    };
    if(!isfinite(result.horizontal_mm) || !isfinite(result.vertical_mm)) return false;
    *projection = result;
    return true;
}

bool math_pythagoras_height_difference(
    float first_distance_mm,
    float first_pitch_deg,
    float second_distance_mm,
    float second_pitch_deg,
    float* height_difference_mm) {
    if(!height_difference_mm) return false;
    MathPythagorasProjection first;
    MathPythagorasProjection second;
    if(!math_pythagoras_project(first_distance_mm, first_pitch_deg, &first) ||
       !math_pythagoras_project(second_distance_mm, second_pitch_deg, &second)) {
        return false;
    }
    const float difference = second.vertical_mm - first.vertical_mm;
    if(!isfinite(difference)) return false;
    *height_difference_mm = difference;
    return true;
}

bool math_pythagoras_apply_baseline(
    float distance_mm,
    float baseline_offset_mm,
    float* corrected_distance_mm) {
    if(!corrected_distance_mm || !isfinite(distance_mm) || distance_mm < 0.0f ||
       !isfinite(baseline_offset_mm)) {
        return false;
    }
    const float corrected = distance_mm + baseline_offset_mm;
    if(!isfinite(corrected) || corrected < 0.0f) return false;
    *corrected_distance_mm = corrected;
    return true;
}
