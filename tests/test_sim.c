#include "include/domain/shapes.h"
#include "include/domain/sim.h"
#include "include/domain/speed_ramp.h"
#include "include/domain/terrain.h"
#include "include/domain/terrain_kind.h"

#include <assert.h>
#include <stdio.h>

#define SEED_A 12345u

// Fixed timestep used throughout: a plausible per-frame tick.
#define TICK_MS 15u

// Builds a state positioned at game-x `x`, as if the run had already travelled there, so tests
// can exercise a terrain zone that isn't at the very start of the course.
static SimState state_at(int32_t x, int16_t vehicle_y) {
    SimState state;
    state.distance_fp = x << SIM_FP_SHIFT;
    state.speed_fp = 0;
    state.vehicle_y = vehicle_y;
    return state;
}

static void test_sim_init_resets_a_used_state(void) {
    SimState state = state_at(300, 5);
    state.speed_fp = 77;
    sim_init(&state);
    assert(state.distance_fp == 0);
    assert(state.speed_fp == 0);
    assert(state.vehicle_y == 20);
}

static void test_opening_ticks_match_golden_values(void) {
    static const int32_t speeds[] = {512, 896, 1184, 1400};
    static const int32_t distances[] = {7, 20, 37, 58};
    SimState state;
    sim_init(&state);
    for (int i = 0; i < 4; i++) {
        sim_step(&state, ShapeCircle, SEED_A, TICK_MS);
        assert(state.speed_fp == speeds[i]);
        assert(state.distance_fp == distances[i]);
        assert(state.vehicle_y == 20);
    }
}

static void test_speed_above_target_eases_down_by_a_quarter_of_the_gap(void) {
    SimState state = state_at(300, 0);
    state.speed_fp = SIM_MAX_SPEED_FP;
    sim_step(&state, ShapeCircle, SEED_A, TICK_MS);
    assert(state.speed_fp == 4704);
    assert(state.distance_fp == 76870);
    assert(state.vehicle_y == 24);
}

static void test_speed_far_above_target_eases_down_on_rocky(void) {
    SimState state = state_at(130, 0);
    state.speed_fp = 40000;
    sim_step(&state, ShapeLine, SEED_A, TICK_MS);
    assert(state.speed_fp == 31536);
    assert(state.distance_fp == 33753);
    assert(state.vehicle_y == 25);
}

static void test_vehicle_height_follows_the_uphill_slope(void) {
    SimState state = state_at(240, 0);
    sim_step(&state, ShapeTriangle, SEED_A, 500);
    assert(state.speed_fp == 1536);
    assert(state.distance_fp == 62208);
    assert(state.vehicle_y == 29);
    sim_step(&state, ShapeTriangle, SEED_A, 500);
    assert(state.speed_fp == 2688);
    assert(state.distance_fp == 63552);
    assert(state.vehicle_y == 30);
}

int main(void) {
    test_sim_init_resets_a_used_state();
    printf("test_sim_init_resets_a_used_state: PASS\n");

    test_opening_ticks_match_golden_values();
    printf("test_opening_ticks_match_golden_values: PASS\n");

    test_speed_above_target_eases_down_by_a_quarter_of_the_gap();
    printf("test_speed_above_target_eases_down_by_a_quarter_of_the_gap: PASS\n");

    test_speed_far_above_target_eases_down_on_rocky();
    printf("test_speed_far_above_target_eases_down_on_rocky: PASS\n");

    test_vehicle_height_follows_the_uphill_slope();
    printf("test_vehicle_height_follows_the_uphill_slope: PASS\n");

    return 0;
}
