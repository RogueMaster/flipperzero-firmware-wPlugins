#include "include/domain/terrain.h"
#include "include/domain/terrain_kind.h"

#include <assert.h>
#include <stdio.h>

#define SEED_A 12345u
#define SEED_B 999u

#define GOLDEN_END_A 2332
#define GOLDEN_END_B 1047

typedef struct {
    int32_t start;
    TerrainKind kind;
    int16_t first_height;
    int16_t last_height;
} TerrainRun;

// Golden runs of consecutive same-kind positions, captured from the generator: terrain must
// stay numerically identical for every seed, so a change here is a change to every saved race.
static const TerrainRun RUNS_SEED_A[] = {
    {0, TerrainFlat, 20, 20},        {128, TerrainRocky, 13, 13},
    {176, TerrainFlat, 20, 20},      {214, TerrainUphill, 20, 35},
    {265, TerrainRocky, 24, 22},     {289, TerrainObstacle, 24, 24},
    {342, TerrainUphill, 20, 35},    {367, TerrainFlat, 20, 20},
    {512, TerrainUphill, 20, 35},    {543, TerrainRocky, 21, 28},
    {578, TerrainFlat, 20, 20},      {598, TerrainRocky, 12, 22},
    {692, TerrainFlat, 20, 20},      {735, TerrainUphill, 20, 35},
    {795, TerrainFlat, 20, 20},      {826, TerrainRocky, 15, 15},
    {860, TerrainObstacle, 24, 24},  {899, TerrainFlat, 20, 20},
    {940, TerrainUphill, 20, 35},    {979, TerrainFlat, 20, 20},
    {1060, TerrainRocky, 20, 24},    {1114, TerrainFlat, 20, 20},
    {1224, TerrainObstacle, 24, 24}, {1275, TerrainFlat, 20, 20},
    {1298, TerrainObstacle, 24, 24}, {1324, TerrainFlat, 20, 20},
    {1364, TerrainObstacle, 24, 24}, {1423, TerrainRocky, 27, 16},
    {1477, TerrainUphill, 20, 35},   {1526, TerrainRocky, 24, 26},
    {1620, TerrainUphill, 20, 35},   {1664, TerrainRocky, 28, 24},
    {1746, TerrainUphill, 20, 35},   {1789, TerrainObstacle, 24, 24},
    {1822, TerrainRocky, 26, 15},    {1877, TerrainUphill, 20, 35},
    {1931, TerrainRocky, 25, 12},    {1987, TerrainObstacle, 24, 24},
    {2022, TerrainRocky, 28, 19},    {2101, TerrainObstacle, 24, 24},
    {2145, TerrainRocky, 26, 15},    {2196, TerrainUphill, 20, 35},
    {2280, TerrainObstacle, 24, 24},
};
static const TerrainRun RUNS_SEED_B[] = {
    {0, TerrainFlat, 20, 20},       {34, TerrainRocky, 21, 28},     {84, TerrainFlat, 20, 20},
    {130, TerrainRocky, 18, 20},    {190, TerrainFlat, 20, 20},     {261, TerrainRocky, 28, 14},
    {320, TerrainObstacle, 24, 24}, {355, TerrainFlat, 20, 20},     {378, TerrainRocky, 27, 16},
    {408, TerrainFlat, 20, 20},     {441, TerrainRocky, 26, 12},    {498, TerrainUphill, 20, 35},
    {527, TerrainFlat, 20, 20},     {740, TerrainObstacle, 24, 24}, {779, TerrainFlat, 20, 20},
    {804, TerrainRocky, 12, 23},    {881, TerrainObstacle, 24, 24}, {964, TerrainRocky, 25, 21},
};

static void assert_runs_match(uint32_t seed, const TerrainRun *runs, int count, int32_t end) {
    for (int i = 0; i < count; i++) {
        int32_t last = (i + 1 < count ? runs[i + 1].start : end) - 1;
        TerrainSample first = terrain_at(seed, runs[i].start);
        TerrainSample tail = terrain_at(seed, last);
        assert(first.kind == runs[i].kind);
        assert(first.height == runs[i].first_height);
        assert(tail.kind == runs[i].kind);
        assert(tail.height == runs[i].last_height);
    }
}

static void test_terrain_matches_golden_runs(void) {
    assert_runs_match(SEED_A, RUNS_SEED_A, (int)(sizeof RUNS_SEED_A / sizeof RUNS_SEED_A[0]),
                      GOLDEN_END_A);
    assert_runs_match(SEED_B, RUNS_SEED_B, (int)(sizeof RUNS_SEED_B / sizeof RUNS_SEED_B[0]),
                      GOLDEN_END_B);
}

static void test_rng_golden_sequence(void) {
    uint32_t state = gurpil_rng_seed(SEED_A);
    assert(gurpil_rng_next(&state) == 3336926330u);
    assert(gurpil_rng_next(&state) == 1697253807u);
    assert(gurpil_rng_next(&state) == 2816511904u);
}

static void test_zero_seed_is_nudged_to_a_valid_state(void) {
    assert(gurpil_rng_seed(0) == 1u);
    uint32_t state = gurpil_rng_seed(0);
    assert(gurpil_rng_next(&state) == 270369u);
}

// Seed 5's zone around x = 365 draws exactly the flat weight: the draw must fall to rocky.
static void test_draw_equal_to_flat_weight_picks_rocky(void) {
    assert(terrain_at(5u, 365).kind == TerrainRocky);
}

int main(void) {
    test_terrain_matches_golden_runs();
    printf("test_terrain_matches_golden_runs: PASS\n");

    test_rng_golden_sequence();
    printf("test_rng_golden_sequence: PASS\n");

    test_zero_seed_is_nudged_to_a_valid_state();
    printf("test_zero_seed_is_nudged_to_a_valid_state: PASS\n");

    test_draw_equal_to_flat_weight_picks_rocky();
    printf("test_draw_equal_to_flat_weight_picks_rocky: PASS\n");

    return 0;
}
