#include "ui.h"

#include <stdio.h>
#include <string.h>

/* 8 x 8 silhouettes, stored leftmost pixel first in each XBM row. */
static const uint8_t bot[] = {0x08, 0x3C, 0x7E, 0x5A, 0x42, 0x7E, 0x3C, 0x66};
static const uint8_t scav[] = {0x00, 0x81, 0x5A, 0x3C, 0x66, 0x3C, 0x42, 0x81};
static const uint8_t volatile_bot[] = {0xA0, 0x40, 0x3C, 0x66, 0xDB, 0xDB, 0x66, 0x3C};
static const uint8_t splitter[] = {0x42, 0x66, 0xE7, 0xA5, 0xA5, 0xE7, 0x66, 0x42};
static const uint8_t spark[] = {0x00, 0x18, 0x5A, 0x3C, 0x3C, 0x5A, 0x18, 0x00};
static const uint8_t capacitor[] = {0x18, 0x7E, 0x6E, 0x66, 0x42, 0x66, 0x76, 0x7E};
static const uint8_t warden[] = {0x18, 0xFF, 0x81, 0xBD, 0xBD, 0x42, 0x24, 0x18};
static const uint8_t discharged[] = {0x18, 0xE7, 0x81, 0x89, 0x91, 0x42, 0x24, 0x18};
static const uint8_t shell[] = {0x18, 0x3C, 0x66, 0xE7, 0xE7, 0x7E, 0x24, 0x18};
static const uint8_t flame[] = {0x10, 0x18, 0x1A, 0x5E, 0x7F, 0xEF, 0x66, 0x24};
static const uint8_t live_pad[] = {0x10, 0x18, 0x0C, 0x3C, 0x10, 0x08, 0x81, 0xFF};
static const uint8_t crack[] = {0xEF, 0xE7, 0xF3, 0xC3, 0xCF, 0xE7, 0xF3, 0xF7};
static const uint8_t heart[] = {0x00, 0x66, 0xFF, 0xFF, 0x7E, 0x3C, 0x18, 0x00};
static const uint8_t gear[] = {0x18, 0x5A, 0x7E, 0xE7, 0xE7, 0x7E, 0x5A, 0x18};
static const uint8_t ram[] = {0x81, 0xC3, 0xE7, 0x7E, 0x24, 0x3C, 0x18, 0x18};
static const uint8_t ram_spent[] = {0x24, 0x00, 0x00, 0xC3, 0x66, 0x3C, 0x18, 0x18};
static const uint8_t mortar[] = {0x40, 0xA0, 0x50, 0x38, 0x7C, 0x7E, 0xFF, 0xA5};
/* The runner carries a white key across its body above two wheels. */
static const uint8_t courier[] = {0x30, 0x7C, 0x45, 0xF9, 0x86, 0xD6, 0xF9, 0x66};
static const uint8_t alarm_armed[] = {0x18, 0x3C, 0x24, 0x66, 0x66, 0xFF, 0xE7, 0xFF};
static const uint8_t alarm_spent[] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x7E, 0x81, 0xFF};
static const uint8_t howitzer[] = {0x3C, 0x24, 0x3C, 0xE7, 0xFC, 0x7E, 0xFF, 0xA5};
static const uint8_t pincer[] = {0x42, 0xC3, 0xA5, 0x66, 0x3C, 0x18, 0x3C, 0x24};
static const uint8_t coil[] = {0x3C, 0x7E, 0xDB, 0xFF, 0x66, 0x3C, 0x24, 0x18};
static const uint8_t furnace[] = {0x24, 0x36, 0x5E, 0x7C, 0xFF, 0xA5, 0x81, 0xFF};
static const uint8_t furnace_cooling[] = {0x00, 0x00, 0x24, 0x24, 0xFF, 0x81, 0xBD, 0xFF};
static const uint8_t switch_shield[] = {0xFF, 0xBD, 0xE7, 0xE7, 0xFF, 0x7E, 0x3C, 0x18};
static const uint8_t switch_open[] = {0xC3, 0xA5, 0x81, 0x99, 0x99, 0x81, 0xA5, 0xC3};
static const uint8_t relay_pad[] = {0x00, 0x00, 0x00, 0x24, 0x00, 0x81, 0xFF, 0x00};
/* Up, right, down, left: the open edge of the rear plate faces away from the nose. */
static const uint8_t breaker_nose[4][8] = {
    {0x18, 0x3C, 0x7E, 0xC3, 0xFF, 0x99, 0xFF, 0x66},
    {0x1E, 0x3B, 0x6B, 0xEE, 0xEE, 0x6B, 0x3B, 0x1E},
    {0x66, 0xFF, 0x99, 0xFF, 0xC3, 0x7E, 0x3C, 0x18},
    {0x78, 0xDC, 0xD6, 0x77, 0x77, 0xD6, 0xDC, 0x78},
};
static const uint8_t breaker_plate[4][8] = {
    {0x7E, 0xFF, 0xA5, 0x99, 0xBD, 0xFF, 0xFF, 0x7E},
    {0x7E, 0xC7, 0xEF, 0xDF, 0xDF, 0xEF, 0xC7, 0x7E},
    {0x7E, 0xFF, 0xFF, 0xBD, 0x99, 0xA5, 0xFF, 0x7E},
    {0x7E, 0xE3, 0xF7, 0xFB, 0xFB, 0xF7, 0xE3, 0x7E},
};
static const uint8_t breaker_open[4][8] = {
    {0x7E, 0xC3, 0x99, 0x81, 0x81, 0x81, 0x81, 0xC3},
    {0x7F, 0xC1, 0x80, 0xA0, 0xA0, 0x80, 0xC1, 0x7F},
    {0xC3, 0x81, 0x81, 0x81, 0x81, 0x99, 0xC3, 0x7E},
    {0xFE, 0x83, 0x01, 0x05, 0x05, 0x01, 0x83, 0xFE},
};
static const uint8_t armor[] = {0x3C, 0x7E, 0xDB, 0xA5, 0xA5, 0xDB, 0x7E, 0x3C};
static const uint8_t tail[] = {0x3C, 0x42, 0x81, 0x81, 0x81, 0x81, 0x42, 0x3C};
static const uint8_t closed_tail[] = {0x3C, 0x42, 0xBD, 0xBD, 0xBD, 0xBD, 0x42, 0x3C};
static const uint8_t sealed_lift[] = {0x3C, 0x42, 0x42, 0xFF, 0xE7, 0xE7, 0xFF, 0xFF};
static const uint8_t elevator[] = {0xFF, 0x81, 0xA5, 0x99, 0x81, 0xA5, 0x99, 0xFF};
static const uint8_t wall[] = {0xFF, 0xFD, 0xFF, 0x81, 0xFF, 0xBF, 0xFF, 0xFF};
static const uint8_t blast_spark[] = {0x18, 0x18, 0x00, 0xC3, 0xC3, 0x00, 0x18, 0x18};
static const uint8_t blink_ring[] = {0x18, 0x24, 0x42, 0x99, 0x99, 0x42, 0x24, 0x18};
static const char* const tool_names[UcToolCount] = {"Bolt", "Blast", "Blink"};
static const uint8_t key_glyph[] = {0x06, 0x79, 0x29, 0x06};
static const char* const mode_names[UcDifficultyCount] = {"Standard", "Overclock", "Gauntlet"};
static const UcPos directions[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

static void sprite(Canvas* c, int x, int y, const uint8_t* image) {
    canvas_draw_xbm(c, x, y, 8, 8, image);
}

static void right_text(Canvas* c, int x, int y, const char* text) {
    canvas_draw_str_aligned(c, x, y, AlignRight, AlignBottom, text);
}

static void center_text(Canvas* c, int x, int y, const char* text) {
    canvas_draw_str_aligned(c, x, y, AlignCenter, AlignBottom, text);
}

static void heading(Canvas* c, const char* title, const char* value) {
    canvas_draw_box(c, 0, 0, 128, 13);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 10, title);
    canvas_set_font(c, FontSecondary);
    right_text(c, 125, 10, value);
    canvas_set_color(c, ColorBlack);
}

static void footer(Canvas* c, const char* left, const char* right) {
    canvas_draw_line(c, 0, 52, 127, 52);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 62, left);
    right_text(c, 126, 62, right);
}

static void title(Canvas* c) {
    /* Five-column stencil lettering for the logotype at twice native scale. */
    static const uint8_t lettering[][7] = {
        {17, 17, 17, 17, 17, 17, 14}, /* U */
        {17, 25, 25, 21, 19, 19, 17}, /* N */
        {30, 17, 17, 17, 17, 17, 30}, /* D */
        {31, 16, 16, 30, 16, 16, 31}, /* E */
        {30, 17, 17, 30, 20, 18, 17}, /* R */
        {15, 16, 16, 16, 16, 16, 15}, /* C */
        {16, 16, 16, 16, 16, 16, 31}, /* L */
        {14, 17, 17, 17, 17, 17, 14}, /* O */
        {15, 16, 16, 16, 16, 16, 15}, /* C */
        {17, 18, 20, 24, 20, 18, 17}, /* K */
    };
    for(int letter = 0; letter < 10; letter++) {
        for(int row = 0; row < 7; row++) {
            for(int col = 0; col < 5; col++) {
                if(lettering[letter][row] & (16 >> col)) {
                    canvas_draw_box(c, 5 + letter * 12 + col * 2, 5 + row * 2, 2, 2);
                }
            }
        }
    }
    canvas_draw_line(c, 4, 22, 123, 22);
    sprite(c, 10, 27, bot);
    canvas_draw_str(c, 21, 34, "You");
    sprite(c, 47, 27, scav);
    canvas_draw_str(c, 58, 34, "Scav");
    sprite(c, 91, 27, elevator);
    canvas_draw_str(c, 102, 34, "Lift");
    center_text(c, 64, 48, "Beat six bosses to win.");
    footer(c, "< Records", "Guide >");
    center_text(c, 64, 62, "OK  Start");
}

static void reticle(Canvas* c, int x, int y) {
    /* Brackets occupy the one-pixel margin around an eight-pixel sprite. */
    for(int i = 0; i <= 1; i++) {
        int edge = 9 * i;
        canvas_draw_line(c, x, y + edge, x + 2, y + edge);
        canvas_draw_line(c, x + 7, y + edge, x + 9, y + edge);
        canvas_draw_line(c, x + edge, y, x + edge, y + 2);
        canvas_draw_line(c, x + edge, y + 7, x + edge, y + 9);
    }
}

static void warning_dots(Canvas* c, int x, int y) {
    canvas_draw_dot(c, x + 1, y);
    canvas_draw_dot(c, x + 8, y);
    canvas_draw_dot(c, x + 1, y + 9);
    canvas_draw_dot(c, x + 8, y + 9);
}

static void key_badge(Canvas* c, int x, int y) {
    canvas_draw_box(c, x, y, 8, 5);
    canvas_set_color(c, ColorWhite);
    canvas_draw_xbm(c, x, y + 1, 7, 4, key_glyph);
    canvas_set_color(c, ColorBlack);
}

// Margins are shared, keeping a full 8x8 sprite on all 70 cells.
static int tile_x(int column) {
    return 1 + column * 9;
}

static int tile_y(int row) {
    return row * 9;
}

static void draw_threats(Canvas* c, const UcGame* g) {
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            int eta = uc_enemy_threat_eta(g, (UcPos){x, y});
            if(eta == 1) reticle(c, tile_x(x), tile_y(y));
            if(eta == 2) warning_dots(c, tile_x(x), tile_y(y));
        }
    }
}

/* A fixed nozzle marks the first beam cell, including weapons mounted on
 * the outer rim. Warning dashes and hot beams run along the same track. */
static UcPos beam_origin(const UcLaser* laser) {
    int dx = laser->step.x;
    int dy = laser->step.y;
    int x = dx == 0 ? 5 : (dx > 0 ? 0 : 9);
    int y = dy == 0 ? 5 : (dy > 0 ? 0 : 9);
    return (UcPos){tile_x(laser->start.x) + x, tile_y(laser->start.y) + y};
}

static void beam_track(Canvas* c, const UcLaser* laser) {
    int eta = uc_laser_eta(laser, laser->start);
    if(!eta) return;
    UcPos p = beam_origin(laser);
    UcPos d = laser->step;
    int last = laser->length * 9;
    if(eta == 1) {
        canvas_draw_line(c, p.x, p.y, p.x + last * d.x, p.y + last * d.y);
    } else {
        for(int n = 0; n < last; n += 5) {
            canvas_draw_line(
                c, p.x + n * d.x, p.y + n * d.y, p.x + (n + 1) * d.x, p.y + (n + 1) * d.y);
        }
    }
}

static void beam_nozzle(Canvas* c, const UcLaser* laser) {
    UcPos p = beam_origin(laser);
    UcPos d = laser->step;
    for(int row = 0; row < 3; row++) {
        int half = 3 - row;
        int x = p.x + row * d.x;
        int y = p.y + row * d.y;
        canvas_draw_line(c, x - half * d.y, y - half * d.x, x + half * d.y, y + half * d.x);
    }
    if(!uc_laser_eta(laser, laser->start)) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_dot(c, p.x + d.x, p.y + d.y);
        canvas_set_color(c, ColorBlack);
    }
}

static bool has_alarm(const UcGame* g) {
    return g->alarm.x >= 0 && g->alarm.y >= 0 && g->alarm.x < UC_W && g->alarm.y < UC_H;
}

static const char* action_text(UcEvent event) {
    switch(event) {
    case UcReady:
        return "To lift";
    case UcMoved:
        return "Moved";
    case UcWaited:
        return "Wait";
    case UcWall:
        return "Wall";
    case UcStrike:
        return "Hit!";
    case UcPushed:
        return "Shoved";
    case UcSalvaged:
        return "Scrap!";
    case UcHurt:
        return "Hurt!";
    case UcWarning:
        return "Aiming";
    case UcMissed:
        return "Missed";
    case UcFriendlyFire:
        return "Bot hit!";
    case UcWeakHit:
        return "Weak!";
    case UcPlated:
        return "Armor";
    case UcBoltHit:
        return "Hit!";
    case UcBoltMiss:
        return "Missed";
    case UcLocked:
        return "Sealed";
    case UcCooling:
        return "Cooling";
    case UcCoreDown:
        return "Lift free";
    case UcShielded:
        return "Guard";
    case UcBlastFired:
        return "Burst";
    case UcBlinked:
        return "Jumped";
    case UcNoLanding:
        return "No jump";
    case UcCoreShift:
        return "Shifted!";
    case UcTailOnly:
        return "Sealed";
    case UcWallCrash:
        return "Jam!";
    case UcRearOnly:
        return "Rear!";
    case UcDentedWall:
        return "No jam";
    case UcSecurity:
        return "Get key";
    case UcAlarm:
        return "Guard!";
    case UcLaserHit:
        return "Laser!";
    case UcBreach:
        return "Breach";
    case UcWard:
        return "Ward!";
    default:
        return "";
    }
}

static void draw_foe(Canvas* c, const UcGame* g, const UcEnemy* e) {
    const uint8_t* face = scav;
    int facing = 0;
    switch(e->type) {
    case UcScav:
        break;
    case UcVolatile:
        face = volatile_bot;
        break;
    case UcSplitter:
        face = splitter;
        break;
    case UcSpark:
        face = spark;
        break;
    case UcCapacitor:
        face = capacitor;
        break;
    case UcWarden:
        face = e->guard_spent ? discharged : warden;
        break;
    case UcRam:
        face = e->recovery ? ram_spent : ram;
        break;
    case UcMortar:
        face = mortar;
        break;
    case UcCourier:
        face = courier;
        break;
    case UcHowitzer:
        face = howitzer;
        break;
    case UcPincer:
        face = pincer;
        break;
    case UcCoil:
        face = coil;
        break;
    case UcFurnace:
        face = e->recovery ? furnace_cooling : furnace;
        break;
    case UcBreaker:
        if(e->facing.x > 0)
            facing = 1;
        else if(e->facing.y > 0)
            facing = 2;
        else if(e->facing.x < 0)
            facing = 3;
        face = breaker_nose[facing];
        break;
    case UcSwitchboard:
        face = (e->sweep == UcOpenFirst || e->sweep == UcOpenLast) ? switch_open : switch_shield;
        break;
    }

    UcPos previous = e->pos;
    for(int i = 0; i < e->segment_count; i++) {
        UcPos next = e->segments[i];
        for(int j = 4; j <= 5; ++j) {
            canvas_draw_line(
                c,
                tile_x(previous.x) + j,
                tile_y(previous.y) + j,
                tile_x(next.x) + j,
                tile_y(next.y) + j);
        }
        previous = next;
    }

    int x = tile_x(e->pos.x);
    int y = tile_y(e->pos.y);
    sprite(c, x + 1, y + 1, face);
    if(e->aiming) {
        canvas_draw_box(c, x + 3, y, 4, 1);
        canvas_draw_box(c, x + 4, y + 1, 2, 1);
    }
    if(e->charged) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, x + 5, y + 1, 4, 4);
        canvas_set_color(c, ColorBlack);
        canvas_draw_box(c, x + 6, y + 2, 3, 1);
        canvas_draw_box(c, x + 7, y + 1, 1, 3);
    }
    if(uc_warded(g, e)) {
        canvas_draw_line(c, x + 2, y + 9, x + 7, y + 9);
        canvas_draw_dot(c, x + 2, y + 8);
        canvas_draw_dot(c, x + 7, y + 8);
    }
    for(int i = 0; i < e->segment_count; i++) {
        UcPos p = e->segments[i];
        const uint8_t* part = i + 1 == e->segment_count ? tail : armor;
        if(e->type == UcFurnace) {
            part = uc_furnace_weak(e, p) ? tail : (i ? closed_tail : armor);
        }
        if(e->type == UcBreaker) part = e->recovery ? breaker_open[facing] : breaker_plate[facing];
        sprite(c, tile_x(p.x) + 1, tile_y(p.y) + 1, part);
    }
}

static void highlight_target(Canvas* c, const UcGame* g, UcPos p, int index) {
    int x = tile_x(p.x);
    int y = tile_y(p.y);
    if(index >= 0 &&
       (g->enemies[index].type == UcBreaker || g->enemies[index].type == UcFurnace ||
        g->enemies[index].type == UcSwitchboard || g->enemies[index].type == UcCourier)) {
        /* Frame the target without reversing its armor or key glyph. */
        canvas_draw_line(c, x, y + 4, x, y + 5);
        canvas_draw_line(c, x + 9, y + 4, x + 9, y + 5);
        canvas_draw_line(c, x + 4, y, x + 5, y);
        canvas_draw_line(c, x + 4, y + 9, x + 5, y + 9);
    } else {
        canvas_set_color(c, ColorXOR);
        canvas_draw_box(c, x + 1, y + 1, 8, 8);
        canvas_set_color(c, ColorBlack);
    }
}

static void rear_approach(Canvas* c, const UcGame* g, const UcEnemy* boss) {
    if(!boss->recovery) return;
    UcPos d = boss->facing;
    UcPos rear = boss->segments[0];
    UcPos p = {rear.x - d.x, rear.y - d.y};
    if(p.x < 0 || p.y < 0 || p.x >= UC_W || p.y >= UC_H || g->walls[p.y][p.x] ||
       (p.x == g->lift.x && p.y == g->lift.y) || uc_enemy_at(g, p) >= 0 || uc_threat_eta(g, p))
        return;
    int x = tile_x(p.x) + 4;
    int y = tile_y(p.y) + 4;
    canvas_draw_line(c, x - 2 * d.x, y - 2 * d.y, x + 2 * d.x, y + 2 * d.y);
    canvas_draw_line(c, x + 2 * d.x, y + 2 * d.y, x + 2 * d.y, y - 2 * d.x);
    canvas_draw_line(c, x + 2 * d.x, y + 2 * d.y, x - 2 * d.y, y + 2 * d.x);
}

static void bolt_sights(Canvas* c, const UcGame* g) {
    for(int i = 0; i < 4; i++) {
        UcPos p = g->player;
        uint16_t pierced = 0;
        for(int n = 0; n < g->reach; n++) {
            p.x += directions[i].x;
            p.y += directions[i].y;
            if(uc_cracked(g, p)) {
                highlight_target(c, g, p, -1);
                break;
            }
            if(p.x < 0 || p.y < 0 || p.x >= UC_W || p.y >= UC_H || g->walls[p.y][p.x]) break;
            int cx = tile_x(p.x) + 4;
            int cy = tile_y(p.y) + 4;
            int enemy = uc_enemy_at(g, p);
            if(enemy >= 0) {
                if(pierced & (1u << enemy)) continue;
                highlight_target(c, g, p, enemy);
                if(!uc_bolt_passes(g, &g->enemies[enemy], p, pierced)) break;
                pierced |= 1u << enemy;
                continue;
            }
            /* Arrowheads indicate possible shots; enemy warnings keep their brackets. */
            canvas_draw_line(
                c,
                cx - directions[i].x * 3,
                cy - directions[i].y * 3,
                cx + directions[i].x * 2,
                cy + directions[i].y * 2);
            canvas_draw_dot(
                c, cx + directions[i].x + directions[i].y, cy + directions[i].y + directions[i].x);
            canvas_draw_dot(
                c, cx + directions[i].x - directions[i].y, cy + directions[i].y - directions[i].x);
        }
    }
}

static void draw_sights(Canvas* c, const UcGame* g) {
    switch(g->tool) {
    case UcBlast:
        for(int y = 0; y < UC_H; y++) {
            for(int x = 0; x < UC_W; x++) {
                UcPos p = {x, y};
                if(!uc_blast_cell(g, p)) continue;
                int enemy = uc_enemy_at(g, p);
                if(enemy >= 0 || uc_cracked(g, p) || (g->lift.x == x && g->lift.y == y) ||
                   (g->alarm_live && g->alarm.x == x && g->alarm.y == y)) {
                    highlight_target(c, g, p, enemy);
                } else {
                    sprite(c, tile_x(x) + 1, tile_y(y) + 1, blast_spark);
                }
            }
        }
        break;
    case UcBlink:
        for(int i = 0; i < 4; i++) {
            UcPos p;
            if(uc_blink_dest(g, directions[i].x, directions[i].y, &p)) {
                if(g->mod) {
                    UcPos q = g->player;
                    while(q.x != p.x || q.y != p.y) {
                        q.x += directions[i].x;
                        q.y += directions[i].y;
                        int enemy = uc_enemy_at(g, q);
                        if(enemy >= 0) highlight_target(c, g, q, enemy);
                    }
                }
                if(g->alarm_live && p.x == g->alarm.x && p.y == g->alarm.y) {
                    highlight_target(c, g, p, -1);
                } else {
                    canvas_set_bitmap_mode(c, true);
                    sprite(c, tile_x(p.x) + 1, tile_y(p.y) + 1, blink_ring);
                    canvas_set_bitmap_mode(c, false);
                }
            }
        }
        break;
    default:
        bolt_sights(c, g);
        break;
    }
}

static const char* boss_state(const UcEnemy* boss, UcEvent event) {
    if(boss->type == UcFurnace) {
        static const char* const open[][4] = {
            {"", "Tail 1", "Tail 2", "Tail 3"}, {"", "Mid 1", "Mid 2", "Mid 3"}};
        if(boss->recovery > 0 && boss->recovery <= 3) return open[boss->belly][boss->recovery];
        if(boss->venting) return "Vent!";
        if(event == UcWeakHit) return "Shed!";
        return boss->belly ? "->Mid" : "->Tail";
    }
    if(boss->type == UcBreaker) {
        static const char* const jam[] = {"", "Jam 1", "Jam 2", "Jam 3", "Jam 4", "Jam 5"};
        if(boss->recovery > 0 && boss->recovery <= 5) return jam[boss->recovery];
        if(uc_breaker_spent_lane(boss) || event == UcDentedWall) return "Dent";
        return boss->aiming ? "Rush!" : "Plate";
    }
    if(uc_sweep_echo(boss)) return "Both!";
    switch(boss->sweep) {
    case UcSweepRow:
        return "Row!";
    case UcSweepColumn:
        return "Col!";
    case UcOpenFirst:
        return "Open2";
    case UcOpenLast:
        return "Open1";
    default:
        return event == UcCoreShift ? "Shift!" : "Guard";
    }
}

static const char* boss_hint(const UcEnemy* boss) {
    if(boss->type == UcFurnace) {
        if(boss->venting) return "Dodge!";
        if(boss->recovery) return boss->belly ? "Hit mid" : "Hit tail";
        return NULL; // Draw the head itself beside the bait prompt.
    }
    if(boss->type == UcSwitchboard) {
        if(boss->surge_fuse) return boss->surge_fuse == 2 ? "Surge 2" : "Surge 1";
        if(boss->sweep == UcOpenFirst || boss->sweep == UcOpenLast) return "Hit core";
        return uc_sweep_echo(boss) ? "Cross!" : "Dodge";
    }
    if(boss->aftershock_eta) return boss->aftershock_eta == 2 ? "Shock 2" : "Shock 1";
    if(boss->recovery) return "Hit rear";
    if(boss->dent_direction.x < 0) return "Dent W";
    if(boss->dent_direction.x > 0) return "Dent E";
    if(boss->dent_direction.y < 0) return "Dent N";
    if(boss->dent_direction.y > 0) return "Dent S";
    return "Bait it";
}

static void draw_hint(Canvas* c, int y, const char* text) {
    if(text) {
        center_text(c, 111, y, text);
    } else {
        // Lure the head. The arrow on the bottom row forecasts the next weak part.
        canvas_draw_str(c, 97, y, "Bait");
        sprite(c, 116, y - 7, furnace);
    }
}

static bool has_jump(const UcGame* g) {
    for(int i = 0; i < 4; ++i) {
        if(uc_blink_dest(g, directions[i].x, directions[i].y, NULL)) return true;
    }
    return false;
}

// The badge always shows time to impact, even during aim or an explosion.
static void notice(Canvas* c, const UcGame* g, const UcEnemy* boss, const char* fallback) {
    int eta = uc_threat_eta(g, g->player);
    bool laser = false;
    bool covered = false;
    for(int i = 0; i < g->laser_count; i++) {
        const UcLaser* source = &g->lasers[i];
        if(!uc_laser_eta(source, g->player)) continue;
        UcLaser path = uc_laser_path(g, source);
        int beam = uc_laser_eta(&path, g->player);
        if(beam && beam == eta) laser = true;
        if(!beam) covered = true;
    }
    const char* label = boss ? boss_state(boss, g->event) : fallback;
    if(!eta) {
        center_text(c, 111, 62, !boss && covered ? "Cover" : label);
        return;
    }
    int width = boss ? 8 : 34;
    if(eta == 1) {
        canvas_draw_box(c, 94, 53, width, 11);
        canvas_set_color(c, ColorWhite);
    } else {
        canvas_draw_frame(c, 94, 53, width, 11);
    }
    if(boss) {
        center_text(c, 98, 62, eta == 1 ? "1" : "2");
        canvas_set_color(c, ColorBlack);
        center_text(c, 115, 62, label);
    } else {
        const char* countdown = eta == 1 ? "Hit in 1" : "Hit in 2";
        if(laser) countdown = eta == 1 ? "Beam 1" : "Beam 2";
        center_text(c, 111, 62, countdown);
    }
    canvas_set_color(c, ColorBlack);
}

static void draw_banks(Canvas* c, const UcEnemy* boss) {
    for(int bank = 0; bank < 3; bank++) {
        int x = 95 + bank * 11;
        int remaining = boss->hp - bank * boss->bank_size;
        canvas_draw_frame(c, x, 30, 10, 3);
        if(remaining > 0) {
            int fill = remaining >= boss->bank_size ?
                           8 :
                           (8 * remaining + boss->bank_size - 1) / boss->bank_size;
            canvas_draw_box(c, x + 1, 31, fill, 1);
        }
    }
}

static void aim_hud(Canvas* c, const UcGame* g, const UcEnemy* boss) {
    static const char* const action[] = {"D-pad", "OK fire", "D-pad"};
    static const char* const mods[] = {"Pierce", "Push", "Phase"};
    char value[24];
    const char* title = g->mod ? mods[g->tool] : tool_names[g->tool];
    const char* prompt = action[g->tool];
    const char* hint = boss ? boss_hint(boss) : "Back";
    const char* status = "Cancel";
    if(g->tool == UcBlink) {
        bool pinned = uc_blink_pinned(g);
        if(pinned || !has_jump(g)) {
            title = pinned ? "Pinned" : "No ring";
            prompt = "Back";
            hint = "to walk";
            status = "";
        } else if(g->event == UcNoLanding) {
            title = "No hop";
        }
    }
    center_text(c, 111, 19, title);
    snprintf(value, sizeof(value), "Dist %d", g->reach);
    center_text(c, 111, 29, value);
    canvas_draw_line(c, 96, 31, 125, 31);
    center_text(c, 111, 40, prompt);
    draw_hint(c, 50, hint);
    notice(c, g, boss, status);
}

static void hud(Canvas* c, const UcUi* ui, const UcEnemy* boss) {
    const UcGame* g = &ui->game;
    char value[24];
    if(ui->screen == UcAim) {
        snprintf(value, sizeof(value), "AIM");
    } else if(g->difficulty == UcGauntlet || g->cycle >= 100) {
        snprintf(value, sizeof(value), "C%d", g->cycle);
    } else {
        snprintf(value, sizeof(value), "C%d F%d", g->cycle, g->floor);
    }
    canvas_draw_box(c, 94, 0, 34, 11);
    canvas_set_color(c, ColorWhite);
    center_text(c, 111, 9, value);
    canvas_set_color(c, ColorBlack);
    if(ui->screen == UcAim) {
        aim_hud(c, g, boss);
        return;
    }
    sprite(c, 94, 12, heart);
    snprintf(value, sizeof(value), "%d/%d", g->hp, g->max_hp);
    right_text(c, 127, 19, value);
    if(boss) {
        snprintf(value, sizeof(value), boss->hp > 99 ? "B %d" : "Core %d", boss->hp);
        center_text(c, 111, 28, value);
        if(boss->bank_size > 0) draw_banks(c, boss);
    } else {
        sprite(c, 95, 22, gear);
        snprintf(value, sizeof(value), "%d", g->scrap);
        right_text(c, 127, 29, value);
        canvas_draw_line(c, 95, 32, 126, 32);
    }
    const char* hint = value;
    if(g->bomb_count)
        hint = "Fuse 1";
    else if(g->chain > 1)
        snprintf(value, sizeof(value), "x%d KO", g->chain);
    else if(boss)
        hint = boss_hint(boss);
    else if(g->quick_boss)
        hint = "+75!";
    else if(uc_lift_locked(g))
        hint = g->alarm_live ? "Chase!" : "Get key";
    else if(g->floor == uc_floor_count(g->difficulty) || has_alarm(g) || g->difficulty == UcOverclock)
        hint = "To lift";
    else
        snprintf(value, sizeof(value), "Atk %d", g->power);
    draw_hint(c, 41, hint);

    canvas_draw_str(c, 95, 51, tool_names[g->tool]);
    if(g->cooldown > 0) {
        snprintf(value, sizeof(value), "%dt", g->cooldown);
        right_text(c, 127, 51, value);
    } else if(g->tool == UcBlink && uc_blink_pinned(g)) {
        right_text(c, 127, 51, "X");
    } else if(g->tool == UcBlink && !has_jump(g)) {
        right_text(c, 127, 51, "--");
    } else {
        for(int i = 0; i < 2; ++i) {
            canvas_draw_line(c, 119, 47 + i, 121, 49 + i);
            canvas_draw_line(c, 121, 49 + i, 126, 44 + i);
        }
    }

    const char* event = action_text(g->event);
    if(g->event == UcReady && uc_lift_locked(g)) {
        event = "Locked";
    } else if(g->event == UcMoved || g->event == UcWaited) {
        snprintf(value, sizeof(value), "%lu", (unsigned long)g->score);
        event = g->score ? value : "Hold OK";
    }
    notice(c, g, boss, event);
}

static void draw_burst(Canvas* c, UcParticle fx, int frame) {
    int x = tile_x(fx.pos.x) + 4;
    int y = tile_y(fx.pos.y) + 4;
    bool big = fx.kind == UcMeltdown;
    if(fx.kind == UcImpact) {
        if(frame == 1 || frame == 3) canvas_draw_box(c, x - 3, y - 3, 8, 8);
        return;
    }
    if(!big && frame > UC_HIT_FRAMES) return;
    int radius = (big ? 2 : 1) * frame + 1;
    if(frame == 1) canvas_draw_box(c, x - 2, y - 2, 6, 6);
    static const UcPos rays[] = {
        {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
    for(int i = 0; i < 8; ++i) {
        if(fx.kind == UcDebris && (i & 1) == 0) continue;
        int length = big || frame == 2 ? 3 : 1;
        for(int j = 0; j < length; ++j) {
            int d = (i & 1) ? (radius * 3) / 4 + j : radius + j;
            int px = x + d * rays[i].x;
            int py = y + d * rays[i].y;
            if(px >= 1 && px <= 91 && py >= 0 && py <= 63) canvas_draw_dot(c, px, py);
        }
    }
}

static void impact(Canvas* c, const UcUi* ui) {
    const UcEffects* fx = &ui->game.effects;
    int frame = ui->fx_frame;
    if(!frame) return;
    canvas_set_color(c, ColorXOR);
    for(int i = 0; i < fx->count; ++i)
        draw_burst(c, fx->particles[i], frame);
    if(fx->hurt && (frame == 1 || frame == 3)) {
        UcPos p = ui->game.player;
        canvas_draw_box(c, tile_x(p.x) + 1, tile_y(p.y) + 1, 8, 8);
    }
    canvas_set_color(c, ColorBlack);
}

// Shift only the playfield by one column in the Flipper's fullscreen buffer.
// The separator and status strip stay still, including the damage countdown.
static void recoil(Canvas* c, const UcUi* ui) {
    if(!ui->game.effects.hurt || ui->fx_frame == 0 || ui->fx_frame > 2) return;
    if(canvas_get_buffer_size(c) != 128 * 8) return;
    uint8_t* pixels = canvas_get_buffer(c);
    for(int row = 0; row < 8; ++row) {
        uint8_t* start = pixels + row * 128;
        if(ui->fx_frame == 1) {
            memmove(start + 1, start, 92);
        } else {
            memmove(start, start + 1, 92);
        }
    }
}

static void board(Canvas* c, const UcUi* ui) {
    const UcGame* g = &ui->game;
    bool aiming = ui->screen == UcAim;
    bool sealed = uc_lift_locked(g);
    const UcEnemy* boss = NULL;
    const UcEnemy* carrier = NULL;
    int floors = uc_floor_count(g->difficulty);
    bool relay_floor = g->floor == floors && uc_cycle_boss(g->cycle) == UcSwitchboard;
    canvas_draw_line(c, 93, 0, 93, 63);
    for(int y = 0; y < UC_H; y++) {
        for(int x = 0; x < UC_W; x++) {
            int px = tile_x(x);
            int py = tile_y(y);
            if(g->walls[y][x]) {
                sprite(c, px + 1, py + 1, g->walls[y][x] == UcCracked ? crack : wall);
            } else if(g->heat[y][x]) {
                sprite(c, px + 1, py + 1, g->heat[y][x] == UC_LIVE_PAD ? live_pad : flame);
            } else if(x == g->lift.x && y == g->lift.y) {
                sprite(c, px + 1, py + 1, sealed ? sealed_lift : elevator);
            } else if(relay_floor && uc_relay_pad((UcPos){x, y})) {
                sprite(c, px + 1, py + 1, relay_pad);
            } else {
                canvas_draw_dot(c, px + 4, py + 4);
            }
        }
    }
    for(int i = 0; i < g->laser_count; i++) {
        UcLaser path = uc_laser_path(g, &g->lasers[i]);
        beam_track(c, &path);
    }
    for(int i = 0; i < g->bomb_count; ++i) {
        sprite(c, tile_x(g->bombs[i].x) + 1, tile_y(g->bombs[i].y) + 1, shell);
    }
    if(has_alarm(g)) {
        sprite(
            c,
            tile_x(g->alarm.x) + 1,
            tile_y(g->alarm.y) + 1,
            g->alarm_live ? alarm_armed : alarm_spent);
    }
    for(int i = 0; i < g->enemy_count; i++) {
        const UcEnemy* e = &g->enemies[i];
        if(e->hp <= 0) continue;
        if(e->type == UcBreaker) rear_approach(c, g, e);
        draw_foe(c, g, e);
        if(e->key_carrier) carrier = e;
        if(e->type == UcFurnace || e->type == UcSwitchboard || e->type == UcBreaker) boss = e;
    }
    sprite(c, tile_x(g->player.x) + 1, tile_y(g->player.y) + 1, bot);
    if(aiming) draw_sights(c, g);
    if(carrier && carrier->type != UcCourier) {
        key_badge(c, tile_x(carrier->pos.x) + 1, tile_y(carrier->pos.y) + 4);
    }
    impact(c, ui);
    for(int i = 0; i < g->laser_count; i++)
        beam_nozzle(c, &g->lasers[i]);
    if(has_alarm(g)) {
        /* Edge markings remain visible under bots and power previews. */
        int x = tile_x(g->alarm.x);
        int y = tile_y(g->alarm.y);
        if(g->alarm_live) {
            canvas_draw_line(c, x, y + 3, x, y + 6);
            canvas_draw_line(c, x + 9, y + 3, x + 9, y + 6);
        } else {
            canvas_draw_line(c, x + 3, y + 9, x + 6, y + 9);
        }
    }
    draw_threats(c, g);
    recoil(c, ui);
    hud(c, ui, boss);
}

static void mode_select(Canvas* c, const UcUi* ui) {
    static const char* const details[][4] = {
        {"4 rooms + boss", "Reach the lift", "Bump to hit", "Repairs +2 HP"},
        {"2 packed rooms", "then a boss", "Hunt key bots", "Repairs +1 HP"},
        {"Boss fights", "Shop between", "each fight", "Repairs +1 HP"},
    };
    heading(c, "Choose mode", "6 cycles");
    for(int i = 0; i < UcDifficultyCount; i++) {
        int top = 15 + i * 12;
        if(ui->cursor == i) {
            canvas_draw_box(c, 2, top, 53, 11);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 6, top + 8, mode_names[i]);
        canvas_set_color(c, ColorBlack);
    }
    canvas_draw_line(c, 57, 15, 57, 50);
    for(int line = 0; line < 4; line++) {
        canvas_draw_str(c, 61, 21 + 9 * line, details[ui->cursor][line]);
    }
    footer(c, "OK  Loadout", "Back  Title");
}

static void loadout(Canvas* c, const UcUi* ui) {
    static const char* const descriptions[] = {
        "Shoot in a line", "Hit all 8 neighbors", "Vault walls or bots"};
    heading(c, "Loadout", mode_names[ui->difficulty]);
    for(int i = 0; i < UcToolCount; i++) {
        int top = 13 + 10 * i;
        if(ui->cursor == i) {
            canvas_draw_box(c, 2, top, 124, 10);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 6, top + 8, tool_names[i]);
        canvas_draw_str(c, 44, top + 8, descriptions[i]);
        canvas_set_color(c, ColorBlack);
    }
    center_text(c, 64, 50, "Hold OK to aim. Back cancels.");
    footer(c, ui->profile.briefed ? "OK  Start run" : "OK  How to play", "Back  Mode");
}

// Use the board's own sprites and warning marks, at the same scale.
static void basics(Canvas* c) {
    sprite(c, 3, 14, bot);
    canvas_draw_str(c, 15, 21, "D-pad moves. Bump to hit.");
    sprite(c, 3, 23, elevator);
    canvas_draw_str(c, 15, 30, "Reach the lift to descend.");
    warning_dots(c, 2, 31);
    canvas_draw_dot(c, 6, 35);
    canvas_draw_str(c, 15, 39, "Hit in 2 turns");
    reticle(c, 73, 31);
    canvas_draw_dot(c, 77, 35);
    canvas_draw_str(c, 86, 39, "Hit in 1");
    canvas_draw_str(c, 3, 49, "Tap OK to wait. Hold to aim.");
}

static void briefing(Canvas* c, const UcUi* ui) {
    heading(c, "First run", tool_names[ui->cursor]);
    basics(c);
    footer(c, "OK  Start run", "Back  Loadout");
}

static void guide(Canvas* c, int page) {
    static const char* const names[] = {
        "How to play",    "Bolt & Blast",  "Blink",        "Warnings",      "Wall lasers",
        "Cracked walls",  "Courier alarm", "Artillery",    "Flanking",      "Volatile",
        "Reinforcements", "Warden",        "The Furnace",  "Broken shells", "Switchboard",
        "Relay jumps",    "The Breaker",   "Dented walls", "Rematches",     "Run modes",
        "Workshop",       "Tool mods",     "Scoring",      "Overtime"};
    _Static_assert(sizeof(names) / sizeof(names[0]) == UC_GUIDE_PAGES, "Missing guide page");
    char number[16];
    snprintf(number, sizeof(number), "%d/%d", page + 1, UC_GUIDE_PAGES);
    heading(c, names[page], number);
    switch(page) {
    case UcGuideBasics:
        basics(c);
        break;
    case 1:
        canvas_draw_str(c, 3, 21, "Hold OK for a free preview.");
        canvas_draw_str(c, 3, 30, "Bolt fires with the D-pad.");
        canvas_draw_str(c, 3, 39, "+1 damage at 3 or more tiles.");
        canvas_draw_str(c, 3, 49, "Blast hits all around. Tap OK.");
        break;
    case 2:
        sprite(c, 3, 14, blink_ring);
        canvas_draw_str(c, 15, 21, "Jump over a wall or bot.");
        canvas_draw_str(c, 3, 30, "D-pad jumps to a ring.");
        canvas_draw_str(c, 3, 39, "Blink -- means no landing.");
        canvas_draw_str(c, 3, 49, "X means pinned. Jump early!");
        break;
    case UcGuideWarnings:
        warning_dots(c, 2, 15);
        canvas_draw_str(c, 15, 23, "Dots give you two turns.");
        reticle(c, 2, 28);
        canvas_draw_str(c, 15, 36, "Brackets? Move now!");
        canvas_draw_str(c, 3, 48, "Bar above a bot = armed.");
        break;
    case UcGuideLasers:
        canvas_draw_str(c, 3, 21, "Dashes warn. Solid beams hit.");
        canvas_draw_str(c, 3, 30, "Two hot turns, then three off.");
        canvas_draw_str(c, 3, 39, "Bots block beams safely.");
        canvas_draw_str(c, 3, 49, "Cover lasts for this turn.");
        break;
    case 5:
        sprite(c, 3, 14, crack);
        canvas_draw_str(c, 15, 21, "Bump once to break it.");
        canvas_draw_str(c, 3, 30, "Shots, blasts and rams work.");
        canvas_draw_str(c, 3, 39, "Try opening a shorter route.");
        canvas_draw_str(c, 3, 49, "Check for longer beams!");
        break;
    case UcGuideCourier:
        sprite(c, 3, 14, courier);
        canvas_draw_str(c, 15, 21, "Catch it for the lift key.");
        sprite(c, 3, 24, alarm_armed);
        canvas_draw_str(c, 15, 31, "It races to this alarm pad.");
        canvas_draw_str(c, 3, 40, "One Pincer answers the call.");
        canvas_draw_str(c, 3, 49, "The guard drops no scrap.");
        break;
    case 7:
        sprite(c, 3, 14, mortar);
        canvas_draw_str(c, 15, 21, "Mortars hit one tile for 2.");
        sprite(c, 3, 23, howitzer);
        canvas_draw_str(c, 15, 30, "Howitzers hit a cross for 3.");
        canvas_draw_str(c, 3, 40, "Mortars often aim beside you.");
        canvas_draw_str(c, 3, 49, "Both lob shells over walls.");
        break;
    case 8:
        sprite(c, 3, 14, scav);
        sprite(c, 13, 14, ram);
        canvas_draw_str(c, 25, 21, "Scavs bite. Rams rush.");
        sprite(c, 3, 23, coil);
        sprite(c, 13, 23, tail);
        canvas_draw_str(c, 25, 30, "Strike a coil tail for +2.");
        sprite(c, 3, 32, pincer);
        canvas_draw_str(c, 15, 39, "Pincers strike diagonally.");
        sprite(c, 3, 42, ram_spent);
        canvas_draw_str(c, 15, 49, "Rams rest after a miss.");
        break;
    case 9:
        sprite(c, 3, 14, volatile_bot);
        canvas_draw_str(c, 15, 21, "Scrap it to arm a shell.");
        sprite(c, 3, 23, shell);
        canvas_draw_str(c, 15, 30, "Step off the cross in one.");
        canvas_draw_str(c, 3, 39, "It hits you for 2 and breaks");
        canvas_draw_str(c, 3, 49, "walls. Lure bots into it.");
        break;
    case 10:
        sprite(c, 3, 14, splitter);
        canvas_draw_str(c, 15, 21, "Splitters leave two Sparks.");
        sprite(c, 3, 23, spark);
        canvas_draw_str(c, 15, 30, "Fast bites. No scrap.");
        sprite(c, 3, 32, capacitor);
        canvas_draw_str(c, 15, 39, "A dead Capacitor boosts");
        canvas_draw_str(c, 3, 49, "the nearest bot's next hit +2.");
        break;
    case 11:
        sprite(c, 3, 14, warden);
        canvas_draw_str(c, 15, 21, "Blocks a hit for neighbors");
        canvas_draw_str(c, 3, 30, "with a bar below their feet.");
        sprite(c, 3, 32, discharged);
        canvas_draw_str(c, 15, 39, "Recharges when it hits");
        canvas_draw_str(c, 3, 49, "or misses. Bait friendly fire.");
        break;
    case UcGuideFurnace:
        sprite(c, 3, 14, furnace);
        canvas_draw_str(c, 15, 21, "Bait a vent beside the head.");
        sprite(c, 3, 23, tail);
        canvas_draw_str(c, 15, 30, "Hit the ring in 3 turns.");
        canvas_draw_str(c, 3, 39, "Its diagonals blast first.");
        canvas_draw_str(c, 3, 49, "Tail, middle, then tail again.");
        break;
    case 13:
        sprite(c, 3, 14, shell);
        canvas_draw_str(c, 15, 21, "Each hit sheds a shell.");
        canvas_draw_str(c, 3, 30, "Dodge the cross as it flees.");
        canvas_draw_str(c, 3, 39, "Approach from the side to");
        canvas_draw_str(c, 3, 49, "reach the next open link.");
        break;
    case UcGuideSwitchboard:
        sprite(c, 3, 14, switch_shield);
        canvas_draw_str(c, 15, 21, "Dodge row, then column.");
        canvas_draw_str(c, 3, 30, "Jumps reverse that order.");
        canvas_draw_str(c, 3, 39, "Sweep 2 repeats line 1 too.");
        sprite(c, 3, 42, switch_open);
        canvas_draw_str(c, 15, 49, "Hit once in two open turns.");
        break;
    case 15:
        sprite(c, 3, 14, relay_pad);
        canvas_draw_str(c, 15, 21, "Hits move it clockwise.");
        sprite(c, 3, 23, pincer);
        canvas_draw_str(c, 15, 30, "Old pads spawn pincers.");
        canvas_draw_str(c, 3, 39, "Your old tile and sides surge.");
        canvas_draw_str(c, 3, 49, "Two moves to clear the cross.");
        break;
    case UcGuideBreaker:
        sprite(c, 3, 14, breaker_nose[1]);
        canvas_draw_str(c, 15, 21, "Sidestep its charge lane.");
        canvas_draw_str(c, 3, 30, "A fresh wall direction jams it.");
        sprite(c, 3, 32, breaker_open[1]);
        canvas_draw_str(c, 15, 39, "Stand behind the open rear.");
        canvas_draw_str(c, 3, 49, "Break 3 locks, one per jam.");
        break;
    case 17:
        canvas_draw_str(c, 3, 21, "Dent W? Bait it N, E, or S.");
        canvas_draw_str(c, 3, 30, "Behind its rear, shock in 2.");
        canvas_draw_str(c, 3, 39, "Follow the arrow to strike.");
        canvas_draw_str(c, 3, 49, "Standard jams for 5, else 4.");
        break;
    case 18:
        sprite(c, 3, 14, flame);
        canvas_draw_str(c, 15, 21, "C4 trail burns for 2 turns.");
        sprite(c, 3, 23, live_pad);
        canvas_draw_str(c, 15, 30, "C5 old pad stays live");
        canvas_draw_str(c, 15, 39, "until the next jump.");
        sprite(c, 3, 42, crack);
        canvas_draw_str(c, 15, 49, "C6 rush breaks cracks.");
        break;
    case 19:
        canvas_draw_str(c, 3, 21, "Howitzers guard bosses 1 & 3.");
        canvas_draw_str(c, 3, 30, "C4+ elites have a small +.");
        canvas_draw_str(c, 3, 39, "Their next attack gets +2.");
        key_badge(c, 3, 44);
        canvas_draw_str(c, 15, 49, "Scrap the key bot to exit.");
        break;
    case UcGuideWorkshop:
        canvas_draw_str(c, 3, 21, "One repair per workshop.");
        canvas_draw_str(c, 3, 30, "Standard heals 2, others 1.");
        canvas_draw_str(c, 3, 39, "Hull raises max HP up to 10.");
        canvas_draw_str(c, 3, 49, "Core bonuses last all run.");
        break;
    case 21:
        canvas_draw_str(c, 3, 21, "Pierce shoots through kills.");
        canvas_draw_str(c, 3, 30, "Aftershock pushes bots out.");
        canvas_draw_str(c, 3, 39, "Phase hits bots crossed for 2.");
        canvas_draw_str(c, 3, 49, "Reactor refills after 2 KOs.");
        break;
    case 22:
        canvas_draw_str(c, 3, 21, "Lift +50. Untouched +50.");
        canvas_draw_str(c, 3, 30, "Each extra chain kill +30.");
        canvas_draw_str(c, 3, 39, "Friendly fire kill +20.");
        canvas_draw_str(c, 3, 49, "Boss in 20 turns or less +75.");
        break;
    default:
        canvas_draw_str(c, 3, 21, "Win at C6. Overtime is C7+.");
        canvas_draw_str(c, 3, 30, "Seven guards. Lift +100.");
        canvas_draw_str(c, 3, 39, "Laser hits rise from 2 to 3.");
        canvas_draw_str(c, 3, 49, "Tools reload 2 turns slower.");
        break;
    }
    footer(c, "< > Page", "OK Exit");
    center_text(c, 64, 62, "Up/Dn 6");
}

static void records(Canvas* c, const UcUi* ui) {
    const UcProfile* profile = &ui->profile;
    heading(c, "Records", ui->save_failed ? "Save failed" : "Best score");
    char text[24];
    for(int i = 0; i < UcDifficultyCount; ++i) {
        int y = 21 + 9 * i;
        canvas_draw_str(c, 4, y, mode_names[i]);
        snprintf(text, sizeof(text), "%lu", (unsigned long)profile->best[i]);
        right_text(c, 124, y, profile->best[i] ? text : "--");
    }
    const char* labels[] = {
        profile->sound ? "Sound on" : "Sound off", profile->vibration ? "Buzz on" : "Buzz off"};
    for(int i = 0; i <= 1; ++i) {
        int x = i * 64;
        if(ui->cursor == i) {
            canvas_draw_box(c, x + 1, 41, 62, 10);
            canvas_set_color(c, ColorWhite);
        }
        center_text(c, x + 32, 49, labels[i]);
        canvas_set_color(c, ColorBlack);
    }
    footer(c, "< > Select", "OK  Toggle");
}

static void pause_menu(Canvas* c, const UcUi* ui) {
    static const char* const rows[] = {"Resume", "Field guide", "Records & FX", "End run"};
    char text[32];
    const UcGame* g = &ui->game;
    snprintf(text, sizeof(text), "%s  C%d F%d", mode_names[g->difficulty], g->cycle, g->floor);
    heading(c, "Paused", text);
    for(int i = 0; i < 4; i++) {
        int top = 14 + i * 9;
        if(ui->cursor == i) {
            canvas_draw_box(c, 1, top, 65, 9);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 4, top + 8, rows[i]);
        canvas_set_color(c, ColorBlack);
    }
    canvas_draw_line(c, 68, 15, 68, 49);
    snprintf(text, sizeof(text), "%lu pts", (unsigned long)g->score);
    right_text(c, 125, 22, text);
    snprintf(text, sizeof(text), "Clean %d", g->clean_rooms);
    right_text(c, 125, 34, text);
    snprintf(text, sizeof(text), "Chain x%d", g->best_chain);
    right_text(c, 125, 46, text);
    footer(c, "OK  Select", "Back  Resume");
}

static void confirm_end(Canvas* c, const UcGame* g) {
    char score[40];
    heading(c, "End run?", mode_names[g->difficulty]);
    snprintf(score, sizeof(score), "Cycle %d   %lu pts", g->cycle, (unsigned long)g->score);
    center_text(c, 64, 26, score);
    center_text(c, 64, 42, "This run can't be resumed.");
    footer(c, "Back  Resume", "OK  End run");
}

static void shop(Canvas* c, const UcUi* ui) {
    static const char* const rows[] = {
        "Repair",
        "Power",
        "Shove",
        "Hull",
        "Reach",
        "Coolant",
        "",
        "Overkill",
        "Reactor",
        "Descend"};
    static const char* const mods[] = {"Pierce", "Aftershock", "Phase"};
    static const char* const mod_effect[] = {"Fire past", "Blast also", "Cross bots"};
    static const char* const mod_detail[] = {"each kill", "pushes", "for 2 dmg"};
    const UcGame* g = &ui->game;
    char text[32];
    snprintf(text, sizeof(text), "Scrap %d", g->scrap);
    heading(c, g->cycle_service ? "Boss workshop" : "Lift workshop", text);
    const int visible = 5;
    const int total = UcItemCount + 1;
    int first = ui->cursor - visible / 2;
    if(first < 0) first = 0;
    if(first > total - visible) first = total - visible;
    for(int row = 0; row < visible; row++) {
        int i = first + row;
        int top = 13 + 10 * row;
        if(i == ui->cursor) {
            canvas_draw_box(c, 0, top, 67, 10);
            canvas_set_color(c, ColorWhite);
        }
        if(i == UcItemCount || uc_can_buy(g, (UcItem)i)) {
            canvas_draw_box(c, 3, top + 4, 3, 3);
        } else {
            canvas_draw_frame(c, 3, top + 4, 3, 3);
        }
        const char* label = i == UcMod ? mods[g->tool] : rows[i];
        if(i == UcItemCount && g->cycle_service) label = "Next boss";
        canvas_draw_str(c, 9, top + 8, label);
        if(i < UcItemCount) {
            if(uc_item_maxed(g, (UcItem)i)) {
                right_text(c, 65, top + 8, "-");
            } else {
                snprintf(text, sizeof(text), "%d", uc_price(g, (UcItem)i));
                right_text(c, 65, top + 8, text);
            }
        }
        canvas_set_color(c, ColorBlack);
    }
    canvas_draw_line(c, 70, 14, 70, 62);
    canvas_draw_box(c, 69, 14 + 49 * first / total, 3, 49 * visible / total);

    const char* effect;
    const char* detail = text;
    switch(ui->cursor) {
    case UcRepair:
        effect = uc_repair_amount(g) == 1 ? "Heal 1 HP" : "Heal 2 HP";
        snprintf(text, sizeof(text), "HP %d/%d", g->hp, g->max_hp);
        break;
    case UcPower:
        effect = "+1 damage";
        snprintf(text, sizeof(text), "Hit %d/%d", g->power, uc_power_cap(uc_workshop_cycle(g)));
        break;
    case UcShove:
        effect = "Push bots";
        detail = "one tile";
        break;
    case UcHull:
        effect = "+1 max HP";
        snprintf(text, sizeof(text), "Hull %d/%d", g->max_hp, UC_MAX_HP);
        break;
    case UcReach:
        effect = g->tool == UcBlast ? "+1 straight" : "+1 range";
        snprintf(text, sizeof(text), "Tiles %d/%d", g->reach, uc_reach_cap(g->tool));
        break;
    case UcCoolant:
        effect = "-1 reload";
        snprintf(
            text,
            sizeof(text),
            "%dt, min %d",
            uc_reload_turns(g),
            uc_workshop_cycle(g) > UC_WIN_CYCLE ? 3 : 1);
        break;
    case UcMod:
        effect = mod_effect[g->tool];
        detail = mod_detail[g->tool];
        break;
    case UcOverkill:
        effect = "Bump kill";
        detail = "spill dmg";
        break;
    case UcReactor:
        effect = "2 kills in 1";
        detail = "refill tool";
        break;
    default:
        if(g->cycle_service) {
            effect = "Next fight";
            snprintf(text, sizeof(text), "Boss %d", g->cycle + 1);
        } else {
            if(g->cycle > UC_WIN_CYCLE)
                effect = g->room_hit ? "Lift +100" : "Clean +150";
            else
                effect = g->room_hit ? "Lift +50" : "Clean +100";
            snprintf(text, sizeof(text), "Floor %d", g->floor + 1);
        }
        break;
    }
    canvas_draw_str(c, 75, 27, effect);
    canvas_draw_str(c, 75, 38, detail);
    canvas_draw_line(c, 75, 45, 125, 45);

    const char* prompt;
    if(ui->cursor == UcItemCount) {
        prompt = "OK  Go";
    } else {
        UcItem item = (UcItem)ui->cursor;
        if(uc_item_maxed(g, item)) {
            prompt = "Maxed";
            if(item == UcRepair) prompt = g->repair_used ? "Used" : "Full HP";
        } else {
            prompt = uc_can_buy(g, item) ? "OK  Buy" : "Low scrap";
        }
    }
    canvas_draw_str(c, 75, 57, prompt);
}

static void core_reward(Canvas* c, const UcUi* ui) {
    static const char* const names[] = {"Drive", "Plating", "Counter"};
    char plating[32];
    int heal = uc_repair_amount(&ui->game);
    if(ui->game.max_hp < UC_MAX_HP) {
        snprintf(plating, sizeof(plating), "+1 max, heal %d", heal);
    } else if(uc_can_take_core(&ui->game, UcPlating)) {
        snprintf(plating, sizeof(plating), "Heal %d HP", heal);
    } else {
        snprintf(plating, sizeof(plating), "Full hull & HP");
    }
    const char* effects[] = {
        uc_can_take_core(&ui->game, UcDrive) ? "+1 power" : "Power at cap",
        plating,
        "+2 vs aiming foes"};
    char label[48];
    snprintf(label, sizeof(label), "Cycle %d clear", ui->game.cycle);
    heading(c, "Core reward", label);
    for(int i = 0; i < UcCoreCount; i++) {
        int top = 15 + i * 12;
        if(ui->cursor == i) {
            canvas_draw_box(c, 2, top, 124, 11);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 6, top + 8, names[i]);
        canvas_draw_str(c, 45, top + 8, effects[i]);
        canvas_set_color(c, ColorBlack);
    }
    if(uc_can_take_core(&ui->game, (UcCore)ui->cursor)) {
        if(ui->game.difficulty == UcGauntlet) {
            snprintf(label, sizeof(label), "OK  Fit & enter workshop");
        } else {
            snprintf(label, sizeof(label), "OK  Fit & enter cycle %d", ui->game.cycle + 1);
        }
    } else {
        snprintf(label, sizeof(label), "Maxed   Choose another core");
    }
    footer(c, label, "");
}

static void report(Canvas* c, const UcUi* ui, bool won) {
    const UcGame* g = &ui->game;
    char text[40];
    heading(c, won ? "Six cores!" : "Hull breached", mode_names[g->difficulty]);
    // Three-pixel stencils match the title lettering.
    static const uint8_t grades[][7] = {
        {30, 17, 17, 17, 17, 17, 30},
        {15, 16, 16, 16, 16, 16, 15},
        {30, 17, 17, 30, 17, 17, 30},
        {14, 17, 17, 31, 17, 17, 17},
        {15, 16, 16, 14, 1, 1, 30}};
    char rank = *uc_rank(g);
    const uint8_t* letter = grades[rank == 'S' ? 4 : 'D' - rank];
    canvas_draw_frame(c, 1, 15, 28, 35);
    for(int y = 0; y < 7; ++y) {
        for(int x = 0; x < 5; ++x) {
            if(letter[y] & (16 >> x)) canvas_draw_box(c, 8 + 3 * x, 17 + 3 * y, 3, 3);
        }
    }
    center_text(c, 15, 47, "Rank");
    snprintf(text, sizeof(text), "%lu pts", (unsigned long)g->score);
    canvas_draw_str(c, 33, 21, text);
    if(ui->save_failed)
        right_text(c, 126, 21, "Unsaved");
    else if(ui->new_best)
        right_text(c, 126, 21, "New best!");
    snprintf(text, sizeof(text), "C%d F%d", g->cycle, g->floor);
    canvas_draw_str(c, 33, 30, text);
    snprintf(text, sizeof(text), "%d turns", g->turn);
    right_text(c, 126, 30, text);
    snprintf(text, sizeof(text), "%d KOs", g->kills);
    canvas_draw_str(c, 33, 39, text);
    snprintf(text, sizeof(text), "Chain x%d", g->best_chain);
    right_text(c, 126, 39, text);
    snprintf(text, sizeof(text), "%d clean", g->clean_rooms);
    canvas_draw_str(c, 33, 48, text);
    snprintf(text, sizeof(text), "PB %lu", (unsigned long)ui->profile.best[g->difficulty]);
    right_text(c, 126, 48, text);
    if(won)
        footer(c, "OK  Overtime", "Back  Finish");
    else
        footer(c, "OK  New run", "Back  Title");
}

void uc_draw(Canvas* canvas, const UcUi* ui) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    canvas_set_bitmap_mode(canvas, false);
    switch(ui->screen) {
    case UcTitle:
        title(canvas);
        break;
    case UcModeSelect:
        mode_select(canvas, ui);
        break;
    case UcLoadout:
        loadout(canvas, ui);
        break;
    case UcBriefing:
        briefing(canvas, ui);
        break;
    case UcBoard:
    case UcAim:
        board(canvas, ui);
        break;
    case UcReward:
        core_reward(canvas, ui);
        break;
    case UcHelp:
        guide(canvas, ui->help_page);
        break;
    case UcPause:
        pause_menu(canvas, ui);
        break;
    case UcConfirmEnd:
        confirm_end(canvas, &ui->game);
        break;
    case UcLift:
        shop(canvas, ui);
        break;
    case UcRecords:
        records(canvas, ui);
        break;
    case UcResult:
    case UcVictory:
        report(canvas, ui, ui->screen == UcVictory);
        break;
    }
}
