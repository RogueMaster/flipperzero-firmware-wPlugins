// Pocket Angler - full-screen shop (Direction 4, option D - hatched card).
//
// Pure drawing: Canvas + GameState only, no furi/storage dependencies.

#include "../game/game.h"
#include "fx.h"
#include "render.h"
#include "shop_sprites.h"

#include <stdio.h>

static const char* const SHOP_ROMAN[4] = {"", "I", "II", "III"};
static const uint8_t SHOP_STAR_BITS[5] = {0x04, 0x0E, 0x1F, 0x0E, 0x0A};
static const uint8_t SHOP_RING_BITS[5] = {0x0E, 0x11, 0x11, 0x11, 0x0E};

static bool shop_item_lure(ShopItem item, uint8_t* lure) {
    if(item == ShopItemLureSpoon) {
        *lure = (uint8_t)LureSpoon;
        return true;
    }
    if(item == ShopItemLureJig) {
        *lure = (uint8_t)LureJig;
        return true;
    }
    return false;
}

static bool shop_item_maxed(const SaveData* save, ShopItem item) {
    switch(item) {
    case ShopItemRod:
        return save->rod_level >= MAX_ROD_LEVEL;
    case ShopItemLine:
        return save->line_level >= MAX_LINE_LEVEL;
    case ShopItemLureSpoon:
        return (save->lures_mask & (1u << LureSpoon)) != 0;
    case ShopItemLureJig:
        return (save->lures_mask & (1u << LureJig)) != 0;
    case ShopItemBait:
    default:
        return save->bait_count[BaitWorm] >= BAIT_MAX;
    }
}

static void shop_item_name(const SaveData* save, ShopItem item, char* buf, size_t size) {
    switch(item) {
    case ShopItemRod:
        snprintf(
            buf,
            size,
            "ROD %s",
            SHOP_ROMAN[save->rod_level <= MAX_ROD_LEVEL ? save->rod_level : 1]);
        break;
    case ShopItemLine:
        snprintf(
            buf,
            size,
            "LINE %s",
            SHOP_ROMAN[save->line_level <= MAX_LINE_LEVEL ? save->line_level : 1]);
        break;
    case ShopItemLureSpoon:
        snprintf(buf, size, "%s", LURES[LureSpoon].name);
        break;
    case ShopItemLureJig:
        snprintf(buf, size, "%s", LURES[LureJig].name);
        break;
    case ShopItemBait:
    default:
        snprintf(
            buf, size, "BAIT %u/%u", (unsigned)save->bait_count[BaitWorm], (unsigned)BAIT_MAX);
        break;
    }
}

static uint8_t shop_sprite_index(const SaveData* save, ShopItem item) {
    switch(item) {
    case ShopItemRod:
        if(save->rod_level <= 1) return SHOP_SPR_ROD1;
        if(save->rod_level == 2) return SHOP_SPR_ROD2;
        return SHOP_SPR_ROD3;
    case ShopItemLine:
        if(save->line_level <= 1) return SHOP_SPR_LINE1;
        if(save->line_level == 2) return SHOP_SPR_LINE2;
        return SHOP_SPR_LINE3;
    case ShopItemBait:
    default:
        if(save->bait_count[BaitWorm] <= 0) return SHOP_SPR_BAIT_EMPTY;
        if(save->bait_count[BaitWorm] < BAIT_MAX) return SHOP_SPR_BAIT_OPEN;
        return SHOP_SPR_BAIT_FULL;
    }
}

static const char* shop_desc(const SaveData* save, ShopItem item) {
    bool maxed = shop_item_maxed(save, item);
    switch(item) {
    case ShopItemRod:
        return maxed ? "REEL 190  STRIKE 1.4s" : "FASTER REEL + STRIKE";
    case ShopItemLine:
        return maxed ? "SNAP 960  MAX LINE" : "HOLDS MORE TENSION";
    case ShopItemLureSpoon:
        return maxed ? "OWNED - PICK IN GEAR" : LURES[LureSpoon].desc;
    case ShopItemLureJig:
        return maxed ? "OWNED - PICK IN GEAR" : LURES[LureJig].desc;
    case ShopItemBait:
    default:
        return maxed ? "5 CHARGES READY" : "FASTER BITES, +1 LUCK";
    }
}

static const char* shop_delta(ShopItem item) {
    switch(item) {
    case ShopItemRod:
        return "REEL +25/s";
    case ShopItemLine:
        return "SNAP +30";
    case ShopItemLureSpoon:
        return LURES[LureSpoon].name;
    case ShopItemLureJig:
        return LURES[LureJig].name;
    case ShopItemBait:
    default:
        return "BAIT x5";
    }
}

// ---------------------------------------------------------------------------
// Shared chrome
// ---------------------------------------------------------------------------

static void shop_status(Canvas* canvas, const GameState* state) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 4, 9, "SHOP");

    // 3 pager dots, 5x5, selected filled.
    for(uint8_t i = 0; i < ShopItemCount; i++) {
        int32_t x = 53 + (int32_t)i * 9;
        if(i == state->shop_cursor) {
            canvas_draw_box(canvas, x, 2, 5, 5);
        } else {
            canvas_draw_frame(canvas, x, 2, 5, 5);
        }
    }

    char buf[16];
    snprintf(buf, sizeof(buf), "$%lu", (unsigned long)state->save.coins);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 124, 9, AlignRight, AlignBottom, buf);
}

static void shop_chevrons(Canvas* canvas, const GameState* state) {
    if(((state->now_ms / 400u) & 1u) != 0u) return;
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 3, 33, "<");
    canvas_draw_str_aligned(canvas, 124, 33, AlignRight, AlignBottom, ">");
}

static void shop_star(Canvas* canvas, int32_t x, int32_t y) {
    canvas_set_color(canvas, ColorBlack);
    for(int32_t r = 0; r < 5; r++) {
        for(int32_t c = 0; c < 5; c++) {
            if(SHOP_STAR_BITS[r] & (1u << c)) canvas_draw_dot(canvas, x + c, y + r);
        }
    }
}

static void shop_coin_filled(Canvas* canvas, int32_t x, int32_t y) {
    static const int8_t EXT[5] = {1, 2, 2, 2, 1};
    canvas_set_color(canvas, ColorBlack);
    for(int32_t k = 0; k < 5; k++) {
        int32_t half = EXT[k];
        canvas_draw_box(canvas, x + 2 - half, y + k, (size_t)(half * 2 + 1), 1);
    }
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_dot(canvas, x + 1, y + 1);
    canvas_set_color(canvas, ColorBlack);
}

static void shop_coin_hollow(Canvas* canvas, int32_t x, int32_t y) {
    canvas_set_color(canvas, ColorBlack);
    for(int32_t r = 0; r < 5; r++) {
        for(int32_t k = 0; k < 5; k++) {
            if(SHOP_RING_BITS[r] & (1u << k)) canvas_draw_dot(canvas, x + k, y + r);
        }
    }
}

static void shop_max_chip(Canvas* canvas, ShopItem item, int32_t right_x, int32_t y0) {
    const char* label = (item == ShopItemLureSpoon || item == ShopItemLureJig) ? "OWNED" :
                        item == ShopItemBait                                   ? "FULL" :
                                                                                 "MAX";
    canvas_set_font(canvas, FontPrimary);
    int32_t w = (int32_t)canvas_string_width(canvas, label);
    int32_t chip_w = w + 16;
    int32_t x0 = right_x + 1 - chip_w;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, x0, y0, (size_t)chip_w, 13);
    shop_star(canvas, x0 + 4, y0 + 4);
    canvas_draw_str(canvas, x0 + 12, y0 + 11, label);
}

static void shop_price_group(
    Canvas* canvas,
    const GameState* state,
    ShopItem item,
    int32_t right_x,
    int32_t baseline) {
    uint32_t price = game_shop_price(state, item);
    bool poor = state->save.coins < price;
    ShopFeedback feed = state->shop_feedback;
    uint32_t feed_ms = state->shop_feedback_ms;

    bool hidden = feed == ShopFeedbackDenied && feed_ms < 300 && ((feed_ms / 100u) & 1u) == 1u;
    if(hidden) return;

    int32_t dx = 0;
    if(feed == ShopFeedbackDenied && feed_ms < 250) {
        dx = ((feed_ms / 50u) & 1u) ? 1 : -1;
    }

    char buf[16];
    snprintf(buf, sizeof(buf), "%lu", (unsigned long)price);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontBigNumbers);
    int32_t w = (int32_t)canvas_string_width(canvas, buf);
    int32_t rx = right_x + dx;
    canvas_draw_str_aligned(canvas, rx, baseline, AlignRight, AlignBottom, buf);

    if(poor) {
        canvas_set_color(canvas, ColorWhite);
        for(int32_t y = baseline - 14; y <= baseline - 1; y++) {
            for(int32_t x = rx - w; x <= rx - 1; x++) {
                if(((x + y) & 1) == 0) canvas_draw_dot(canvas, x, y);
            }
        }
        canvas_set_color(canvas, ColorBlack);
        shop_coin_hollow(canvas, rx - w - 7, baseline - 9);
    } else {
        shop_coin_filled(canvas, rx - w - 7, baseline - 9);
    }
}

static void
    shop_tier_track(Canvas* canvas, const SaveData* save, ShopItem item, int32_t x0, int32_t y) {
    // Lures are a one-time purchase: no tier track, the OWNED / price block
    // already says everything.
    if(item == ShopItemLureSpoon || item == ShopItemLureJig) return;
    int32_t cells = item == ShopItemBait ? 5 : 3;
    int32_t owned = item == ShopItemRod  ? save->rod_level :
                    item == ShopItemLine ? save->line_level :
                                           save->bait_count[BaitWorm];
    bool maxed = shop_item_maxed(save, item);
    canvas_set_color(canvas, ColorBlack);
    for(int32_t i = 0; i < cells; i++) {
        int32_t cx = x0 + i * 7;
        if(i < owned) {
            canvas_draw_box(canvas, cx, y, 5, 5);
        } else if(!maxed && (item == ShopItemBait || i == owned)) {
            for(int32_t yy = 0; yy < 5; yy++) {
                for(int32_t xx = 0; xx < 5; xx++) {
                    if(((xx + yy) & 1) == 0) canvas_draw_dot(canvas, cx + xx, y + yy);
                }
            }
        } else {
            canvas_draw_frame(canvas, cx, y, 5, 5);
        }
    }
}

static void shop_banner_modal(Canvas* canvas, ShopItem item, int32_t y) {
    char buf[32];
    snprintf(buf, sizeof(buf), "BOUGHT!  %s", shop_delta(item));

    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 2, y, 124, 14);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 2, y, 124, 14);
    canvas_draw_frame(canvas, 4, y + 2, 120, 10);
    canvas_draw_dot(canvas, 7, y + 7);
    canvas_draw_dot(canvas, 120, y + 7);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, y + 11, AlignCenter, AlignBottom, buf);
}

static void shop_hatch(Canvas* canvas, int32_t y0, int32_t y1, uint32_t now_ms) {
    uint32_t phase = (now_ms / 100u) % 4u;
    canvas_set_color(canvas, ColorBlack);
    for(int32_t y = y0; y <= y1; y++) {
        for(int32_t x = 16; x <= 51; x++) {
            if(((x + y - (int32_t)phase) & 3) == 0) canvas_draw_dot(canvas, x, y);
        }
    }
}

static void shop_spr2x(Canvas* canvas, uint8_t index, int32_t px, int32_t py) {
    const ShopSpr* s = &SHOP_SPRITES[index];
    for(int32_t y = 0; y < 16; y++) {
        for(int32_t x = 0; x < 16; x++) {
            uint16_t bit = (uint16_t)(1u << x);
            if(s->ink[y] & bit) {
                canvas_set_color(canvas, ColorBlack);
                canvas_draw_box(canvas, px + x * 2, py + y * 2, 2, 2);
            } else if(s->mask[y] & bit) {
                canvas_set_color(canvas, ColorWhite);
                canvas_draw_box(canvas, px + x * 2, py + y * 2, 2, 2);
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

static void shop_spr_negative(Canvas* canvas, uint8_t index, int32_t px, int32_t py) {
    const ShopSpr* s = &SHOP_SPRITES[index];
    canvas_set_color(canvas, ColorWhite);
    for(int32_t y = 0; y < 16; y++) {
        for(int32_t x = 0; x < 16; x++) {
            if(s->ink[y] & (uint16_t)(1u << x)) {
                canvas_draw_box(canvas, px + x * 2, py + y * 2, 2, 2);
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

// Hand-drawn 16x16 lure art for the two one-time shop lures (drawn at 2x in
// the hero box). '#' ink, '-' white detail, '.' clear.
static const char* const SHOP_LURE_SPOON_ART[16] = {
    "................",
    "................",
    ".......###......",
    "......#####.....",
    ".....#######....",
    "....#########...",
    "....#########...",
    "....###---###...",
    "....###---###...",
    "....#########...",
    "....#########...",
    ".....#######....",
    "......#####.....",
    ".......###......",
    ".......#........",
    "................",
};
static const char* const SHOP_LURE_JIG_ART[16] = {
    "................",
    "................",
    ".......###......",
    "......#####.....",
    "......#####.....",
    ".....#######....",
    ".....#######....",
    "....#########...",
    "....##-##-##....",
    "....##-##-##....",
    ".....#-#-#-#....",
    ".....#-#-#-#....",
    "......#.#.#.....",
    "......#.#.#.....",
    ".......#.#......",
    "................",
};

static const char* const* shop_lure_art(uint8_t lure) {
    return lure == LureJig ? SHOP_LURE_JIG_ART : SHOP_LURE_SPOON_ART;
}

static void shop_lure_2x(Canvas* canvas, uint8_t lure, int32_t px, int32_t py) {
    draw_spr3(canvas, shop_lure_art(lure), 16, 16, px, py, 2, true, false, ColorBlack);
}

static void shop_lure_negative(Canvas* canvas, uint8_t lure, int32_t px, int32_t py) {
    draw_spr3(canvas, shop_lure_art(lure), 16, 16, px, py, 2, false, true, ColorWhite);
    canvas_set_color(canvas, ColorBlack);
}

static void shop_hero_extras(
    Canvas* canvas,
    const SaveData* save,
    ShopItem item,
    int32_t px,
    int32_t py,
    uint32_t now_ms) {
    if(item == ShopItemRod && save->rod_level >= MAX_ROD_LEVEL) {
        bool on = ((now_ms / 400u) & 1u) != 0u;
        canvas_set_color(canvas, on ? ColorBlack : ColorWhite);
        canvas_draw_box(canvas, px + 26, py + 8, 2, 2);
        canvas_draw_box(canvas, px + 20, py + 12, 2, 2);
        canvas_set_color(canvas, ColorBlack);
    }
    if(item == ShopItemBait) {
        for(int32_t i = 0; i < 5; i++) {
            int32_t x = px + 4 + i * 5;
            int32_t y = py + 21;
            canvas_set_color(canvas, ColorBlack);
            if(i < (int32_t)save->bait_count[BaitWorm]) {
                canvas_draw_box(canvas, x, y, 4, 4);
            } else {
                canvas_draw_frame(canvas, x, y, 4, 4);
            }
        }
    }
}

static void
    shop_description(Canvas* canvas, const SaveData* save, ShopItem item, int32_t baseline) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, baseline, AlignCenter, AlignBottom, shop_desc(save, item));
}

// ---------------------------------------------------------------------------
// Option D - hatched card
// ---------------------------------------------------------------------------

void draw_shop(Canvas* canvas, const GameState* state) {
    const SaveData* save = &state->save;
    ShopItem item = (ShopItem)state->shop_cursor;
    uint8_t lure_id = 0;
    bool is_lure = shop_item_lure(item, &lure_id);
    uint8_t spr = is_lure ? 0 : shop_sprite_index(save, item);

    shop_status(canvas, state);

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, 12, 10, 104, 38);
    shop_chevrons(canvas, state);

    bool flash = state->shop_feedback == ShopFeedbackBought &&
                 state->shop_feedback_ms < SHOP_FLASH_MS;
    if(flash) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 16, 12, 36, 34);
        if(is_lure) {
            shop_lure_negative(canvas, lure_id, 18, 13);
        } else {
            shop_spr_negative(canvas, spr, 18, 13);
        }
    } else {
        shop_hatch(canvas, 12, 45, state->now_ms);
        if(is_lure) {
            shop_lure_2x(canvas, lure_id, 18, 13);
        } else {
            shop_spr2x(canvas, spr, 18, 13);
        }
        shop_hero_extras(canvas, save, item, 18, 13, state->now_ms);
    }

    char name[24];
    shop_item_name(save, item, name, sizeof(name));
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 58, 21, name);
    shop_tier_track(canvas, save, item, 58, 23);

    if(shop_item_maxed(save, item)) {
        shop_max_chip(canvas, item, 113, 28);
    } else {
        shop_price_group(canvas, state, item, 113, 40);
    }

    if(state->shop_feedback == ShopFeedbackBought && state->shop_feedback_ms < SHOP_BOUGHT_MS) {
        shop_banner_modal(canvas, item, 48);
    } else {
        shop_description(canvas, save, item, 56);
    }
}
