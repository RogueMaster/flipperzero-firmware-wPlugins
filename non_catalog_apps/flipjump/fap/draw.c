#include "fap/draw.h"
#include <stdint.h>

#define W 64
#define H 128

const char* const SKIN_NAMES[SKIN_COUNT] = {
    "basic",
    "ghost",
    "robot",
    "frog",
    "king",
    "ninja",
    "alien",
    "cat",
    "skull",
    "ufo",
};
const uint32_t SKIN_PRICES[SKIN_COUNT] = {0, 50, 120, 200, 350, 500, 700, 1000, 1500, 2500};

static const char* const MENU_ITEMS[3] = {"play", "skins", "settings"};
static const char* const PAUSE_ITEMS[3] = {"continue", "main menu", "exit"};

static void fmt_u32(uint32_t v, char* buf) {
    char tmp[10];
    int n = 0;
    if(v == 0) {
        tmp[0] = '0';
        n = 1;
    }
    while(v > 0) {
        tmp[n] = '0' + (char)(v % 10);
        v /= 10;
        n++;
    }
    for(int j = 0; j < n; j++) {
        buf[j] = tmp[n - 1 - j];
    }
    buf[n] = 0;
}

static int32_t cw(Canvas* canvas, const char* s) {
    return (int32_t)canvas_string_width(canvas, s);
}

static void centered(Canvas* canvas, const char* s, int32_t y) {
    int32_t x = (W - cw(canvas, s)) / 2;
    canvas_draw_str(canvas, x, y, s);
}

static void right_aligned(Canvas* canvas, const char* s, int32_t y, int32_t rx) {
    canvas_draw_str(canvas, rx - cw(canvas, s), y, s);
}

static void cbox(Canvas* canvas, int32_t x, int32_t y, int32_t w, int32_t h) {
    int32_t x0 = x > 0 ? x : 0;
    int32_t y0 = y > 0 ? y : 0;
    int32_t x1 = x + w < W ? x + w : W;
    int32_t y1 = y + h < H ? y + h : H;
    if(x1 > x0 && y1 > y0) {
        canvas_draw_box(canvas, x0, y0, (size_t)(x1 - x0), (size_t)(y1 - y0));
    }
}

static int32_t clampx(int32_t v) {
    return v < 0 ? 0 : (v > W - 1 ? W - 1 : v);
}

static int32_t clampy(int32_t v) {
    return v < 0 ? 0 : (v > H - 1 ? H - 1 : v);
}

static void cline(Canvas* canvas, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
    canvas_draw_line(canvas, clampx(x1), clampy(y1), clampx(x2), clampy(y2));
}

static void cframe(Canvas* canvas, int32_t x, int32_t y, int32_t w, int32_t h) {
    cline(canvas, x, y, x + w - 1, y);
    cline(canvas, x, y + h - 1, x + w - 1, y + h - 1);
    cline(canvas, x, y, x, y + h - 1);
    cline(canvas, x + w - 1, y, x + w - 1, y + h - 1);
}

static void cdot(Canvas* canvas, int32_t x, int32_t y) {
    if(x >= 0 && x < W && y >= 0 && y < H) {
        canvas_draw_dot(canvas, x, y);
    }
}

static void cdisc(Canvas* canvas, int32_t x, int32_t y, int32_t r) {
    if(x - r >= 0 && x + r < W && y - r >= 0 && y + r < H) {
        canvas_draw_disc(canvas, x, y, (size_t)r);
    }
}

static void banner(Canvas* canvas, const char* text, int32_t y) {
    canvas_set_font(canvas, FontPrimary);
    int32_t w = cw(canvas, text) + 8;
    int32_t x = (W - w) / 2;
    if(x < 0) x = 0;
    cbox(canvas, x, y, w, 12);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_str(canvas, x + 4, y + 9, text);
    canvas_set_color(canvas, ColorBlack);
}

static void logo(Canvas* canvas) {
    static const uint8_t glyphs[8][5] = {
        {0b111, 0b100, 0b110, 0b100, 0b100},
        {0b100, 0b100, 0b100, 0b100, 0b111},
        {0b111, 0b010, 0b010, 0b010, 0b111},
        {0b110, 0b101, 0b110, 0b100, 0b100},
        {0b001, 0b001, 0b001, 0b101, 0b010},
        {0b101, 0b101, 0b101, 0b101, 0b111},
        {0b101, 0b111, 0b101, 0b101, 0b101},
        {0b110, 0b101, 0b110, 0b100, 0b100},
    };
    static const int32_t arc[8] = {4, 2, 1, 0, 0, 1, 2, 4};
    for(int i = 0; i < 8; i++) {
        int32_t lx = 4 + i * 7;
        int32_t ly = 6 + arc[i];
        for(int row = 0; row < 5; row++) {
            for(int col = 0; col < 3; col++) {
                if(glyphs[i][row] & (0b100 >> col)) {
                    cbox(canvas, lx + col * 2, ly + row * 2, 2, 2);
                }
            }
        }
    }
}

static void coin(Canvas* canvas, int32_t x, int32_t y) {
    cdisc(canvas, x, y, 3);
    canvas_set_color(canvas, ColorWhite);
    cdot(canvas, x - 1, y - 1);
    canvas_set_color(canvas, ColorBlack);
}

static void stats_centered(Canvas* canvas, uint32_t high, uint32_t coins, int32_t y) {
    char hb[12];
    char cb[12];
    fmt_u32(high, hb);
    fmt_u32(coins, cb);
    int32_t hw = cw(canvas, hb);
    int32_t cw2 = cw(canvas, cb);
    int32_t total = hw + 4 + 1 + 4 + 6 + 2 + cw2;
    int32_t x = (W - total) / 2;
    canvas_draw_str(canvas, x, y, hb);
    x += hw + 4;
    cline(canvas, x, y - 6, x, y);
    x += 5;
    coin(canvas, x + 3, y - 4);
    canvas_draw_str(canvas, x + 8, y, cb);
}

static void coin_count_centered(Canvas* canvas, uint32_t value, int32_t y) {
    char buf[12];
    fmt_u32(value, buf);
    int32_t nw = cw(canvas, buf);
    int32_t total = 6 + 2 + nw;
    int32_t x0 = (W - total) / 2;
    coin(canvas, x0 + 3, y - 4);
    canvas_draw_str(canvas, x0 + 8, y, buf);
}

static void player(Canvas* canvas, int32_t px, int32_t py, uint8_t skin) {
    switch(skin) {
    case 1:
        cframe(canvas, px, py, 10, 10);
        cdisc(canvas, px + 3, py + 4, 1);
        cdisc(canvas, px + 7, py + 4, 1);
        cline(canvas, px + 1, py + 9, px + 2, py + 11);
        break;
    case 2:
        cbox(canvas, px, py + 1, 10, 9);
        cline(canvas, px + 5, py + 1, px + 5, py - 2);
        cdisc(canvas, px + 5, py - 3, 1);
        canvas_set_color(canvas, ColorWhite);
        cbox(canvas, px + 2, py + 3, 2, 2);
        cbox(canvas, px + 6, py + 3, 2, 2);
        canvas_set_color(canvas, ColorBlack);
        break;
    case 3:
        cbox(canvas, px - 1, py + 2, 12, 8);
        cdisc(canvas, px + 2, py + 2, 2);
        cdisc(canvas, px + 8, py + 2, 2);
        canvas_set_color(canvas, ColorWhite);
        cdisc(canvas, px + 2, py + 2, 1);
        cdisc(canvas, px + 8, py + 2, 1);
        canvas_set_color(canvas, ColorBlack);
        break;
    case 4:
        cbox(canvas, px, py + 3, 10, 7);
        cline(canvas, px + 1, py + 3, px + 1, py);
        cline(canvas, px + 1, py, px + 3, py + 2);
        cline(canvas, px + 3, py + 2, px + 5, py - 1);
        cline(canvas, px + 5, py - 1, px + 7, py + 2);
        cline(canvas, px + 7, py + 2, px + 9, py);
        cline(canvas, px + 9, py, px + 9, py + 3);
        canvas_set_color(canvas, ColorWhite);
        cdisc(canvas, px + 3, py + 6, 1);
        cdisc(canvas, px + 7, py + 6, 1);
        canvas_set_color(canvas, ColorBlack);
        break;
    case 5:
        cbox(canvas, px, py, 10, 10);
        canvas_set_color(canvas, ColorWhite);
        cbox(canvas, px, py + 2, 10, 3);
        canvas_set_color(canvas, ColorBlack);
        cdisc(canvas, px + 3, py + 3, 1);
        cdisc(canvas, px + 7, py + 3, 1);
        cline(canvas, px + 9, py + 2, px + 11, py);
        cline(canvas, px + 9, py + 3, px + 11, py + 4);
        break;
    case 6:
        cdisc(canvas, px + 5, py + 5, 5);
        canvas_set_color(canvas, ColorWhite);
        cdisc(canvas, px + 3, py + 4, 2);
        cdisc(canvas, px + 7, py + 4, 2);
        canvas_set_color(canvas, ColorBlack);
        cdisc(canvas, px + 3, py + 4, 1);
        cdisc(canvas, px + 7, py + 4, 1);
        break;
    case 7:
        cbox(canvas, px + 1, py + 2, 8, 8);
        cline(canvas, px + 1, py + 2, px + 1, py);
        cline(canvas, px + 1, py, px + 3, py + 2);
        cline(canvas, px + 8, py + 2, px + 8, py);
        cline(canvas, px + 8, py, px + 6, py + 2);
        canvas_set_color(canvas, ColorWhite);
        cdisc(canvas, px + 3, py + 5, 1);
        cdisc(canvas, px + 7, py + 5, 1);
        canvas_set_color(canvas, ColorBlack);
        cline(canvas, px - 1, py + 6, px + 1, py + 6);
        cline(canvas, px + 9, py + 6, px + 11, py + 6);
        break;
    case 8:
        cframe(canvas, px, py, 10, 9);
        cbox(canvas, px + 1, py + 2, 3, 3);
        cbox(canvas, px + 6, py + 2, 3, 3);
        cline(canvas, px + 3, py + 7, px + 3, py + 8);
        cline(canvas, px + 5, py + 7, px + 5, py + 8);
        cline(canvas, px + 7, py + 7, px + 7, py + 8);
        break;
    case 9:
        cbox(canvas, px - 1, py + 5, 12, 3);
        cdisc(canvas, px + 5, py + 4, 3);
        canvas_set_color(canvas, ColorWhite);
        cdisc(canvas, px + 5, py + 4, 1);
        cdot(canvas, px + 1, py + 6);
        cdot(canvas, px + 5, py + 6);
        cdot(canvas, px + 9, py + 6);
        canvas_set_color(canvas, ColorBlack);
        break;
    default:
        cbox(canvas, px, py, 10, 10);
        canvas_set_color(canvas, ColorWhite);
        cdisc(canvas, px + 3, py + 3, 1);
        cdisc(canvas, px + 6, py + 3, 1);
        canvas_set_color(canvas, ColorBlack);
        break;
    }
}

static void enemy(Canvas* canvas, int32_t x, int32_t y, bool armored) {
    cbox(canvas, x - 6, y - 4, 12, 10);
    cline(canvas, x - 6, y - 4, x - 8, y - 7);
    cline(canvas, x - 8, y - 7, x - 4, y - 7);
    cline(canvas, x + 6, y - 4, x + 8, y - 7);
    cline(canvas, x + 8, y - 7, x + 4, y - 7);
    canvas_set_color(canvas, ColorWhite);
    cbox(canvas, x - 4, y - 2, 2, 2);
    cbox(canvas, x + 2, y - 2, 2, 2);
    cline(canvas, x - 3, y + 3, x + 3, y + 3);
    canvas_set_color(canvas, ColorBlack);
    if(armored) {
        canvas_set_color(canvas, ColorWhite);
        cbox(canvas, x - 5, y - 3, 10, 4);
        canvas_set_color(canvas, ColorBlack);
        cframe(canvas, x - 5, y - 3, 10, 4);
        cdot(canvas, x - 3, y - 1);
        cdot(canvas, x + 3, y - 1);
    }
}

static void spring(Canvas* canvas, int32_t x, int32_t y) {
    cbox(canvas, x + 7, y - 3, 6, 2);
    cline(canvas, x + 8, y - 1, x + 12, y - 2);
}

static void labeled_num_centered(Canvas* canvas, const char* label, uint32_t num, int32_t y) {
    char buf[12];
    fmt_u32(num, buf);
    int32_t lw = cw(canvas, label);
    int32_t nw = cw(canvas, buf);
    int32_t x0 = (W - lw - nw) / 2;
    canvas_draw_str(canvas, x0, y, label);
    canvas_draw_str(canvas, x0 + lw, y, buf);
}

static void draw_menu(Canvas* canvas, const Snapshot* snap) {
    logo(canvas);

    canvas_set_font(canvas, FontSecondary);
    stats_centered(canvas, snap->high_score, snap->coins_total, 32);

    int32_t anim = (int32_t)snap->anim;
    int32_t cycle = anim / 64;
    int32_t ph = anim % 64;
    int32_t scroll = cycle * 24 + ((ph < 32 ? ph : 32) * 3) / 4;
    for(int32_t k = 0; k < 3; k++) {
        int32_t py = 34 + ((k * 24 + scroll) % 72);
        if(py < 38 || py > 86) {
            continue;
        }
        cbox(canvas, 43, py, 20, 2);
    }
    int32_t feet;
    if(ph < 32) {
        feet = 82 - (10 * ph) / 32;
    } else {
        int32_t q = ph - 32;
        feet = 72 + (10 * q * q) / 1024;
    }
    int32_t st = anim % 128;
    int32_t sway = st < 64 ? st / 8 - 4 : 12 - st / 8;
    player(canvas, 48 + sway, feet - 10, snap->skin_selected);

    for(int i = 0; i < 3; i++) {
        int32_t y = 72 + i * 14;
        const char* ptr = MENU_ITEMS[i];
        if(snap->menu_cursor == i) {
            int32_t fw = 13 + cw(canvas, ptr) + 4;
            cframe(canvas, 0, y - 8, fw, 13);
        }
        int32_t iy = y - 7;
        if(i == 0) {
            cline(canvas, 4, iy, 4, iy + 7);
            cline(canvas, 4, iy, 9, iy + 3);
            cline(canvas, 4, iy + 7, 9, iy + 3);
        } else if(i == 1) {
            cline(canvas, 4, iy + 1, 3, iy + 3);
            cline(canvas, 4, iy + 1, 5, iy);
            cline(canvas, 5, iy, 7, iy);
            cline(canvas, 7, iy, 8, iy + 1);
            cline(canvas, 8, iy + 1, 9, iy + 3);
            cline(canvas, 3, iy + 3, 4, iy + 4);
            cline(canvas, 9, iy + 3, 8, iy + 4);
            cline(canvas, 4, iy + 4, 4, iy + 7);
            cline(canvas, 8, iy + 4, 8, iy + 7);
            cline(canvas, 4, iy + 7, 8, iy + 7);
        } else {
            cdisc(canvas, 6, iy + 4, 2);
            cline(canvas, 6, iy, 6, iy + 1);
            cline(canvas, 6, iy + 7, 6, iy + 8);
            cline(canvas, 2, iy + 4, 3, iy + 4);
            cline(canvas, 9, iy + 4, 10, iy + 4);
        }
        canvas_draw_str(canvas, 13, y, ptr);
    }

    centered(canvas, "made by kolo", 122);
}

static void draw_game(Canvas* canvas, const Snapshot* snap) {
    for(int i = 0; i < snap->platform_count; i++) {
        const SnapPlatform* p = &snap->platforms[i];
        if(p->y < -8.0f || p->y > 136.0f || p->x < -32.0f || p->x > 96.0f) {
            continue;
        }
        int32_t xi = (int32_t)p->x;
        int32_t yi = (int32_t)p->y;
        if(p->kind == 0) {
            cbox(canvas, xi, yi, 20, 2);
        } else if(p->kind == 1) {
            cframe(canvas, xi, yi, 20, 4);
            cdot(canvas, xi + 10, yi + 2);
        } else if(p->kind == 2) {
            cframe(canvas, xi, yi, 20, 4);
            cline(canvas, xi + 6, yi, xi + 10, yi + 3);
            cline(canvas, xi + 10, yi + 3, xi + 14, yi);
        } else {
            cbox(canvas, xi, yi, 8, 3);
            cbox(canvas, xi + 12, yi + 2, 8, 3);
        }
        if(p->has_spring) {
            spring(canvas, xi, yi);
        }
        if(p->has_coin) {
            coin(canvas, xi + 10, yi - 9);
        }
    }

    for(int i = 0; i < snap->enemy_count; i++) {
        const SnapEnemy* e = &snap->enemies[i];
        if(e->y > -16.0f && e->y < 144.0f) {
            enemy(canvas, (int32_t)e->x, (int32_t)e->y, e->armored);
        }
    }

    for(int i = 0; i < snap->bullet_count; i++) {
        const SnapBullet* b = &snap->bullets[i];
        if(b->y > -4.0f && b->y < 132.0f) {
            cbox(canvas, (int32_t)b->x - 1, (int32_t)b->y - 4, 3, 5);
        }
    }

    player(canvas, (int32_t)snap->player_x - 5, (int32_t)snap->player_y, snap->skin_selected);

    canvas_set_font(canvas, FontSecondary);
    char buf[12];
    fmt_u32(snap->score, buf);
    canvas_draw_str(canvas, 2, 9, buf);
    fmt_u32(snap->run_coins, buf);
    int32_t nw = cw(canvas, buf);
    right_aligned(canvas, buf, 9, 62);
    coin(canvas, 62 - nw - 5, 4);
}

static void draw_game_over(Canvas* canvas, const Snapshot* snap) {
    banner(canvas, "game over", 8);

    canvas_set_font(canvas, FontPrimary);
    labeled_num_centered(canvas, "score: ", snap->score, 40);

    canvas_set_font(canvas, FontSecondary);
    labeled_num_centered(canvas, "coins: ", snap->run_coins, 58);

    if(snap->new_record && (snap->anim & 0x10) != 0) {
        centered(canvas, "NEW RECORD!", 74);
    }

    labeled_num_centered(canvas, "best: ", snap->high_score, 96);

    centered(canvas, "ok - retry", 110);
    centered(canvas, "back - menu", 121);
}

static void draw_pause(Canvas* canvas, const Snapshot* snap) {
    banner(canvas, "paused", 16);

    canvas_set_font(canvas, FontSecondary);
    labeled_num_centered(canvas, "score: ", snap->score, 50);

    for(int i = 0; i < 3; i++) {
        int32_t y = 66 + i * 14;
        const char* ptr = PAUSE_ITEMS[i];
        int32_t w = cw(canvas, ptr);
        int32_t x = (W - w) / 2;
        if(snap->menu_cursor == i) {
            cframe(canvas, x - 5, y - 8, w + 10, 13);
        }
        canvas_draw_str(canvas, x, y, ptr);
    }
}

static void draw_shop(Canvas* canvas, const Snapshot* snap) {
    banner(canvas, "skins", 4);

    canvas_set_font(canvas, FontSecondary);
    coin_count_centered(canvas, snap->coins_total, 28);

    char buf[12];
    if(snap->shop_scroll > 0) {
        cline(canvas, 56, 31, 58, 28);
        cline(canvas, 58, 28, 60, 31);
    }
    if(snap->shop_scroll + SHOP_VISIBLE < SKIN_COUNT) {
        cline(canvas, 56, 124, 58, 127);
        cline(canvas, 58, 127, 60, 124);
    }
    for(int32_t vi = 0; vi < SHOP_VISIBLE; vi++) {
        int32_t i = snap->shop_scroll + vi;
        if(i >= SKIN_COUNT) {
            break;
        }
        int32_t top = 34 + vi * 18;
        int32_t base = top + 12;
        bool selected = snap->menu_cursor == i;

        if(selected) {
            cframe(canvas, 1, top, 62, 16);
        }

        player(canvas, 4, top + 3, (uint8_t)i);

        canvas_draw_str(canvas, 17, base, SKIN_NAMES[i]);

        bool owned = (snap->skin_owned & (1u << i)) != 0;
        bool in_use = snap->skin_selected == i;
        if(in_use) {
            right_aligned(canvas, "use", base, 60);
        } else if(owned) {
            right_aligned(canvas, "own", base, 60);
        } else {
            fmt_u32(SKIN_PRICES[i], buf);
            right_aligned(canvas, buf, base, 60);
        }
    }
}

static void draw_settings(Canvas* canvas, const Snapshot* snap) {
    banner(canvas, "settings", 4);

    canvas_set_font(canvas, FontSecondary);
    const char* names[2] = {"sound", "vibro"};
    bool ons[2] = {snap->sound_on, snap->vibro_on};
    for(int i = 0; i < 2; i++) {
        int32_t y = 40 + i * 20;
        if(snap->menu_cursor == i) {
            canvas_draw_str(canvas, 6, y, ">");
        }
        canvas_draw_str(canvas, 14, y, names[i]);
        cframe(canvas, 51, y - 7, 9, 9);
        if(ons[i]) {
            cbox(canvas, 53, y - 5, 5, 5);
        }
    }

    centered(canvas, "ok - toggle", 108);
    centered(canvas, "back - menu", 120);
}

void draw_frame(Canvas* canvas, const Snapshot* snap) {
    canvas_clear(canvas);
    if(snap->scene == SCENE_MENU) {
        draw_menu(canvas, snap);
    } else if(snap->scene == SCENE_PLAYING) {
        draw_game(canvas, snap);
    } else if(snap->scene == SCENE_GAME_OVER) {
        draw_game_over(canvas, snap);
    } else if(snap->scene == SCENE_SHOP) {
        draw_shop(canvas, snap);
    } else if(snap->scene == SCENE_PAUSE) {
        draw_pause(canvas, snap);
    } else {
        draw_settings(canvas, snap);
    }
}
