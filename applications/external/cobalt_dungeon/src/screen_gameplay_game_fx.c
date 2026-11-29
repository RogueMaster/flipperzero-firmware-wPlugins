#include "screen_gameplay_game_internal.h"

void fx_combo_start(Game* g) {
    g->combo_fx_start = game_now();
}

void fx_bomb_start(Game* g) {
    g->bomb_fx_x = g->player.x;
    g->bomb_fx_y = g->player.y;
    g->bomb_fx_start = game_now();
    g->bomb_fx_active = true;
}
