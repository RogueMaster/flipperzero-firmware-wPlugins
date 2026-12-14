#pragma once
#include <stdbool.h>

/* Reference is the normalized gravity vector measured face-up on a level table. */
bool tilt_reference_valid(const float reference[3]);
void tilt_rotate(const float reference[3], const float input[3], float output[3]);
float tilt_pitch(const float gravity[3]);
float tilt_roll(const float gravity[3]);
float tilt_edge_angle(const float gravity[3], bool along_x);
/* Physical screen frame on Board 1.0: sensor Y follows the beam; sensor X is screen normal. */
void tilt_screen_frame(const float sensor[3], float screen[3]);
void tilt_qmi_screen_frame(const float sensor[3], float screen[3]);
float tilt_between(const float baseline[3], const float current[3]);
bool tilt_is_flat(const float screen[3], bool previously_flat);
float tilt_relative_signed(const float baseline[3], const float current[3], bool flat);
