#include "include/domain/hyperfocal.h"
#include "include/domain/sensor_data.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_coc_non_positive_side_counts_as_one_mm(void) {
    assert(sensor_compute_coc_mm(0.0f, 24.0f) == 0.0160138831f);
    assert(sensor_compute_coc_mm(-5.0f, 24.0f) == 0.0160138831f);
    assert(sensor_compute_coc_mm(36.0f, 0.0f) == 0.0240092576f);
    assert(sensor_compute_coc_mm(36.0f, -5.0f) == 0.0240092576f);
}

static void test_defaults_are_full_frame(void) {
    SensorData s;
    memset(&s, 0xAB, sizeof(s));
    sensor_data_set_defaults(&s);
    assert(strcmp(s.name, "Default") == 0);
    assert(s.w == 36.0f);
    assert(s.h == 24.0f);
    assert(s.coc == 0.0288444106f);
    assert(sensor_data_valid(&s));
}

static SensorData sensor_with(float w, float h, float coc) {
    SensorData s;
    memset(&s, 0, sizeof(s));
    s.w = w;
    s.h = h;
    s.coc = coc;
    return s;
}

static void test_sensor_valid_limits(void) {
    SensorData s = sensor_with(0.01f, 24.0f, 0.03f);
    assert(sensor_data_valid(&s));
    s = sensor_with(0.0099f, 24.0f, 0.03f);
    assert(!sensor_data_valid(&s));
    s = sensor_with(36.0f, 0.01f, 0.03f);
    assert(sensor_data_valid(&s));
    s = sensor_with(36.0f, 0.0099f, 0.03f);
    assert(!sensor_data_valid(&s));
    s = sensor_with(36.0f, 24.0f, 0.0001f);
    assert(sensor_data_valid(&s));
    s = sensor_with(36.0f, 24.0f, 0.00009f);
    assert(!sensor_data_valid(&s));
    s = sensor_with(36.0f, 24.0f, 1.0f);
    assert(sensor_data_valid(&s));
    s = sensor_with(36.0f, 24.0f, 1.01f);
    assert(!sensor_data_valid(&s));
}

static void test_hyperfocal_known(void) {
    assert(hyperfocal_distance_mm(50.0f, 4.0f, 0.25f) == 2550.0f);
    assert(hyperfocal_distance_m(50.0f, 4.0f, 0.25f) == 2.55f);
    assert(hyperfocal_distance_mm(50.0f, 8.0f, 0.03f) == 10466.667f);
}

static void test_hyperfocal_rejects_non_positive_inputs(void) {
    assert(hyperfocal_distance_mm(50.0f, 0.0f, 0.03f) == 0.0f);
    assert(hyperfocal_distance_mm(50.0f, -2.0f, 0.03f) == 0.0f);
    assert(hyperfocal_distance_mm(50.0f, 8.0f, 0.0f) == 0.0f);
    assert(hyperfocal_distance_mm(50.0f, 8.0f, -0.03f) == 0.0f);
}

static void test_fstop_step_clamps_at_both_ends(void) {
    size_t i = 0;
    hyperfocal_fstop_step(&i, -1);
    assert(i == 0);
    i = 3;
    hyperfocal_fstop_step(&i, -10);
    assert(i == 0);
    i = 8;
    hyperfocal_fstop_step(&i, 1);
    assert(i == 8);
    i = 3;
    hyperfocal_fstop_step(&i, 6);
    assert(i == 8);
    hyperfocal_fstop_step(NULL, 1);
}

static void test_fstop_at_index_clamps(void) {
    assert(hyperfocal_fstop_at_index(8) == 22.0f);
    assert(hyperfocal_fstop_at_index(9) == 22.0f);
    assert(hyperfocal_fstop_at_index(1000) == 22.0f);
}

static void test_fstop_index_of(void) {
    assert(hyperfocal_fstop_index_of(1.4f) == 0);
    assert(hyperfocal_fstop_index_of(5.6f) == 4);
    assert(hyperfocal_fstop_index_of(22.0f) == 8);
    assert(hyperfocal_fstop_index_of(9.0f) == 5);
    assert(hyperfocal_fstop_index_of(100.0f) == 8);
}

static void test_fstop_index_of_tie_keeps_lower_stop(void) {
    assert(hyperfocal_fstop_index_of(9.5f) == 5);
}

static void test_fstop_index_of_never_leaves_table(void) {
    const float probes[] = {0.0f, -1.0f, 1e-3f, 1e3f, 1e6f, 1e30f};
    for (size_t k = 0; k < sizeof(probes) / sizeof(probes[0]); k++) {
        assert(hyperfocal_fstop_index_of(probes[k]) < HFC_FSTOP_COUNT);
    }
}

int main(void) {
    test_coc_non_positive_side_counts_as_one_mm();
    test_defaults_are_full_frame();
    test_sensor_valid_limits();
    test_hyperfocal_known();
    test_hyperfocal_rejects_non_positive_inputs();
    test_fstop_step_clamps_at_both_ends();
    test_fstop_at_index_clamps();
    test_fstop_index_of();
    test_fstop_index_of_tie_keeps_lower_stop();
    test_fstop_index_of_never_leaves_table();
    puts("test_hyperfocal: ok");
    return 0;
}
