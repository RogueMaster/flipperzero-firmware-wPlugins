#include <furi.h>
#include <furi_hal_random.h>
#include "app_clock.h"
#include "screen_gameplay_game_internal.h"

static uint32_t furi_random(void) {
    return furi_hal_random_get();
}

void game_deps_furi_init(void) {
    game_set_deps((GameDeps){.random = furi_random, .tick = app_clock_now});
}
