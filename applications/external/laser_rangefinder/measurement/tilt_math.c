#include "tilt_math.h"
#include <math.h>

#define DEG 57.29577951308232f
bool tilt_reference_valid(const float r[3]) {
    float norm = hypotf(hypotf(r[0], r[1]), r[2]);
    return isfinite(norm) && fabsf(norm - 1.0f) < 0.02f && fabsf(r[2]) > 0.7f;
}

void tilt_rotate(const float r[3], const float in[3], float out[3]) {
    /* Project board +X onto the calibrated horizontal plane, preserving yaw. */
    float n = sqrtf(1.0f - r[0] * r[0]);
    float x[3] = {n, -r[0] * r[1] / n, -r[0] * r[2] / n};
    float y[3] = {0, r[2] / n, -r[1] / n};
    for(unsigned i = 0; i < 3; ++i)
        out[i] = 0;
    for(unsigned i = 0; i < 3; ++i) {
        out[0] += x[i] * in[i];
        out[1] += y[i] * in[i];
        out[2] += r[i] * in[i];
    }
}
float tilt_pitch(const float g[3]) {
    return atan2f(-g[0], hypotf(g[1], g[2])) * DEG;
}
float tilt_roll(const float g[3]) {
    return atan2f(g[1], g[2]) * DEG;
}
float tilt_edge_angle(const float g[3], bool along_x) {
    return along_x ? atan2f(g[1], fabsf(g[0])) * DEG : atan2f(g[0], fabsf(g[1])) * DEG;
}
void tilt_screen_frame(const float sensor[3], float screen[3]) {
    /* Mounted-device observations: flat sensor=(.959,-.098,.617),
     * upright=(-.112,-.104,1.565). These two horizontal beam poses
     * estimate zero offsets, not a six-face sensitivity calibration.
     * Application +X follows the laser from right to left, +Z faces out
     * of the screen. Left-end-up decreases sensor Y in BOTH poses. */
    screen[0] = sensor[1] + 0.10125f;
    screen[1] = sensor[2] - 0.6172f;
    screen[2] = sensor[0] + 0.1117f;
}
void tilt_qmi_screen_frame(const float sensor[3], float screen[3]) {
    /* Board 1.1 U2, pin 1 at upper left. Keep U1's measured offsets local to U1. */
    screen[0] = sensor[0];
    screen[1] = sensor[2];
    screen[2] = -sensor[1];
}
float tilt_between(const float a[3], const float b[3]) {
    float na = hypotf(hypotf(a[0], a[1]), a[2]);
    float nb = hypotf(hypotf(b[0], b[1]), b[2]);
    if(na < 0.1f || nb < 0.1f) return NAN;
    float dot = (a[0] * b[0] + a[1] * b[1] + a[2] * b[2]) / (na * nb);
    return acosf(fmaxf(-1, fminf(1, dot))) * DEG;
}
bool tilt_is_flat(const float g[3], bool flat) {
    float norm = hypotf(hypotf(g[0], g[1]), g[2]);
    if(norm < 0.1f) return flat;
    float normal = fabsf(g[2]) / norm;
    return flat ? normal >= 0.60f : normal > 0.80f;
}
float tilt_relative_signed(const float a[3], const float b[3], bool flat) {
    /* Flat: pitch about screen Y. Upright: rotation in the screen XY plane. */
    unsigned axis = flat ? 1 : 2;
    float aa = 0, bb = 0, dot = 0;
    for(unsigned i = 0; i < 3; ++i) {
        if(i == axis) continue;
        aa += a[i] * a[i];
        bb += b[i] * b[i];
        dot += a[i] * b[i];
    }
    if(aa < 0.01f || bb < 0.01f) return NAN;
    float cross = flat ? a[0] * b[2] - a[2] * b[0] : a[0] * b[1] - a[1] * b[0];
    return atan2f(cross, dot) * DEG;
}
