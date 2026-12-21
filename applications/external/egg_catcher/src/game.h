#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    TickMs = 40,
    HoldMs = 200,
    Travel = 90,
    Capacity = 4
};
typedef enum {
    Left,
    Right,
    Up,
    Down,
    Ok,
    Back
} Button;
typedef enum {
    Quiet,
    Catch,
    Hatch
} Result;
typedef struct {
    bool right, high;
    unsigned age;
} Egg;

typedef struct {
    Egg eggs[Capacity]; // Oldest first
    unsigned count, countdown, score, streak, flash;
    uint32_t seed;
    bool right, high, manual, menu, draft, holding, quit;
    uint32_t pressed_at;
    Result last;
    bool last_right;
} Game;

void game_init(Game* g, uint32_t seed, bool manual);
void game_input(Game* g, Button button, bool pressed, uint32_t now);
Result game_tick(Game* g, uint32_t now);
