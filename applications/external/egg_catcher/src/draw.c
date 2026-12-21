#include "draw.h"
#include <stdio.h>

// Sprites face left. The same artwork is mirrored for the other side.
static void sprite(Canvas* c, int x, int y, bool mirror, const char* rows) {
    for(int i = 0; *rows; rows++) {
        if(*rows == '/') {
            i = 0;
            y++;
        } else {
            if(*rows == '#') canvas_draw_dot(c, mirror ? 127 - x - i : x + i, y);
            i++;
        }
    }
}

static const char hen[] = "....#.#/....####/...#####/..#....#...##/..#.#..####.#/##......#..##/"
                          "..#......#.#/...#..##...#/....#...##/.....####";
static const char bandit[] =
    "...###........###/...#.##......##.#/...#..########..#/..##............##/"
    ".#................#/.#..####....####..#/######.######.#####/"
    ".#####.######.####/.########..#######/..##....##......##/"
    "....#..........#/.....##########";
static const char chick[] = "..###/.#...#/##.#.#/.#....#../.#.....##/..######/...#..#";
static const char egg[] = "..##/.#..#/#....#/#....#/#....#/.####";

static void ramp(Canvas* c, bool right, int y) {
    sprite(c, 1, y - 10, !right, hen);
    int edge = right ? 127 : 0;
    int end = right ? 85 : 42;
    for(int i = 0; i < 2; i++) {
        canvas_draw_line(c, edge, y + i, right ? 112 : 15, y + i);
        canvas_draw_line(c, right ? 112 : 15, y + i, end, y + 8 + i);
    }
    canvas_draw_box(c, right ? 119 : 6, y + 2, 2, 5);
}

static void player(Canvas* c, const Game* g) {
    bool r = g->right;
    int y = g->high ? 26 : 48;
    int x = r ? 76 : 36;
    // Striped tail, overalls and boots
    sprite(
        c,
        68,
        46,
        r,
        ".........###/.......##..##/......####..#/.....######.#/"
        "....##..####/..###....##/######..##/#######.#/########");
    canvas_draw_rbox(c, 57, 39, 14, 18, 4);
    canvas_set_color(c, ColorWhite);
    canvas_draw_box(c, 60, 43, 8, 8);
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 55, 55, 8, 5);
    canvas_draw_box(c, 65, 55, 8, 5);
    for(int i = 0; i < 3; i++)
        canvas_draw_line(c, r ? 69 : 58, 43 + i, r ? 76 : 51, y + 2 + i);
    sprite(c, 54, 28, r, bandit);
    canvas_draw_frame(c, x, y, 16, 3);
    canvas_draw_box(c, x + 2, y + 3, 12, 4);
    canvas_set_color(c, ColorWhite);
    for(int i = 3; i < 14; i += 3)
        canvas_draw_line(c, x + i, y + 4, x + i, y + 5);
    canvas_set_color(c, ColorBlack);
}

void game_draw(Canvas* c, const Game* g) {
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    if(g->menu) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 9, AlignCenter, AlignCenter, "Egg Catcher");
        canvas_draw_line(c, 6, 17, 121, 17);
        canvas_draw_str_aligned(
            c,
            64,
            28,
            AlignCenter,
            AlignCenter,
            g->draft ? "< Height: Manual >" : "< Height: Auto >");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(
            c,
            64,
            41,
            AlignCenter,
            AlignCenter,
            g->draft ? "Up / Down lift or lower" : "Kids mode: Left / Right");
        canvas_draw_str_aligned(c, 64, 56, AlignCenter, AlignCenter, "OK to save and play");
        return;
    }
    ramp(c, false, 12);
    ramp(c, true, 12);
    ramp(c, false, 34);
    ramp(c, true, 34);
    char label[32];
    snprintf(label, sizeof(label), "%u", g->score);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 6, AlignCenter, AlignCenter, label);
    canvas_set_font(c, FontSecondary);
    snprintf(label, sizeof(label), "Streak %u", g->streak);
    canvas_draw_str_aligned(c, 64, 18, AlignCenter, AlignCenter, label);
    for(unsigned i = 0; i < g->count; i++) {
        Egg e = g->eggs[i];
        // Roll to the lip, then drop into the basket over the final six frames.
        int roll = Travel - 6;
        int age = e.age;
        int step = age < roll ? age * 27 / roll : 27;
        int drop = age > roll ? age - roll : 0;
        sprite(c, 15 + step, (e.high ? 6 : 28) + step * 8 / 27 + drop, e.right, egg);
    }
    player(c, g);
    canvas_draw_line(c, 0, 60, 127, 60);
    if(g->flash) {
        if(g->last == Hatch)
            sprite(c, 20 + 14 - g->flash, 53, g->last_right, chick);
        else
            canvas_draw_str(c, g->last_right ? 102 : 16, 52 - (14 - g->flash) / 3, "+1");
    }
}
