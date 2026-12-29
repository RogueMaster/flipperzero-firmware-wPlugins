#include "ui.h"
#include "lettering.h"

#include <stdio.h>
#include <string.h>

static const char* const family_names[FamilyCount] = {
    "Alkali metal",
    "Alkaline earth",
    "Transition metal",
    "Post-transition",
    "Metalloid",
    "Nonmetal",
    "Halogen",
    "Noble gas",
    "Lanthanide",
    "Actinide",
    "Unknown",
};

/* the last one is the whole table */
static const char* const badge_names[BADGE_COUNT] = {
    "Alkali metals",
    "Alkaline earths",
    "Transition metals",
    "Post-transition",
    "Metalloids",
    "Nonmetals",
    "Halogens",
    "Noble gases",
    "Lanthanides",
    "Actinides",
    "Superheavies",
    "Whole table",
};

static const char* const family_short[FamilyCount] = {
    "Alkali",
    "Earth",
    "Trans",
    "Post",
    "M-loid",
    "Nonm",
    "Halog",
    "Noble",
    "Lanth",
    "Actin",
    "?",
};

static const char* const state_short[] = {"Sol", "Liq", "Gas"};

/* ---- small pieces ---- */

static void draw_arrow(Canvas* canvas, int x, int y, Arrow arrow) {
    /* 5x5, x and y are the top left corner */
    for(int i = 0; i < 3; i++) {
        if(arrow == ArrowUp) canvas_draw_line(canvas, x + 2 - i, y + i, x + 2 + i, y + i);
        if(arrow == ArrowDown)
            canvas_draw_line(canvas, x + 2 - i, y + 4 - i, x + 2 + i, y + 4 - i);
        if(arrow == ArrowLeft) canvas_draw_line(canvas, x + i, y + 2 - i, x + i, y + 2 + i);
        if(arrow == ArrowRight)
            canvas_draw_line(canvas, x + 4 - i, y + 2 - i, x + 4 - i, y + 2 + i);
    }
    if(arrow == ArrowUp) canvas_draw_line(canvas, x + 2, y + 2, x + 2, y + 4);
    if(arrow == ArrowDown) canvas_draw_line(canvas, x + 2, y, x + 2, y + 2);
    if(arrow == ArrowLeft) canvas_draw_line(canvas, x + 2, y + 2, x + 4, y + 2);
    if(arrow == ArrowRight) canvas_draw_line(canvas, x, y + 2, x + 2, y + 2);
}

static void draw_ok(Canvas* canvas, int x, int y) {
    canvas_draw_circle(canvas, x + 3, y + 3, 3);
    canvas_draw_box(canvas, x + 2, y + 2, 3, 3);
}

typedef enum {
    ButtonLeft,
    ButtonOk,
    ButtonRight,
} Button;

/* The black tabs along the bottom edge that Flipper apps use. */
static void draw_button(Canvas* canvas, Button button, const char* text) {
    canvas_set_font(canvas, FontSecondary);
    int w = canvas_string_width(canvas, text) + 15;
    int x = button == ButtonLeft ? 0 : button == ButtonRight ? 128 - w : 64 - w / 2;
    canvas_draw_box(canvas, x, 53, w, 11);
    canvas_draw_box(canvas, x + 1, 52, w - 2, 1);
    canvas_set_color(canvas, ColorWhite);
    if(button == ButtonOk) {
        draw_ok(canvas, x + 3, 55);
        canvas_draw_str(canvas, x + 12, 62, text);
    } else if(button == ButtonLeft) {
        draw_arrow(canvas, x + 3, 56, ArrowLeft);
        canvas_draw_str(canvas, x + 11, 62, text);
    } else {
        canvas_draw_str(canvas, x + 4, 62, text);
        draw_arrow(canvas, x + w - 8, 56, ArrowRight);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_right(Canvas* canvas, int x, int y, const char* text) {
    canvas_draw_str(canvas, x - canvas_string_width(canvas, text) + 1, y, text);
}

static void draw_center(Canvas* canvas, int x, int y, const char* text) {
    canvas_draw_str(canvas, x - canvas_string_width(canvas, text) / 2, y, text);
}

/* Breaks text into lines that fit, returns where the next line would go. */
static int draw_wrapped(Canvas* canvas, int x, int y, int width, int leading, const char* text) {
    char line[48];
    while(*text) {
        size_t fit = 0;
        for(size_t n = 1; n < sizeof(line); n++) {
            if(text[n - 1] == ' ' || text[n - 1] == '\0') {
                memcpy(line, text, n - 1);
                line[n - 1] = '\0';
                if(fit && canvas_string_width(canvas, line) > width) break;
                fit = n - 1;
            }
            if(text[n - 1] == '\0') break;
        }
        if(!fit) break;
        memcpy(line, text, fit);
        line[fit] = '\0';
        canvas_draw_str(canvas, x, y, line);
        y += leading;
        text += fit;
        while(*text == ' ')
            text++;
    }
    return y;
}

static void draw_title(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, title);
    canvas_draw_line(canvas, 0, 12, 127, 12);
    canvas_set_font(canvas, FontSecondary);
}

/* The tile from the app: number in the corner, big symbol in the middle. */
static void draw_tile(Canvas* canvas, int x, int y, uint8_t z) {
    const Element* e = element_get(z);
    char number[4];
    snprintf(number, sizeof(number), "%d", z);
    canvas_draw_rframe(canvas, x, y, 49, 46, 4);
    canvas_draw_rframe(canvas, x + 1, y + 1, 47, 44, 3);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, x + 5, y + 11, number);

    int width = -1;
    uint8_t w;
    for(const char* c = e->symbol; *c; c++) {
        big_glyph(*c, &w);
        width += w + 1;
    }
    int left = x + (49 - width) / 2;
    for(const char* c = e->symbol; *c; c++) {
        const uint8_t* bits = big_glyph(*c, &w);
        if(bits) canvas_draw_xbm(canvas, left, y + 17, w, BIG_GLYPH_HEIGHT, bits);
        left += w + 1;
    }
}

/* ---- menu ---- */

static void draw_menu(Canvas* canvas, const App* app) {
    static const char* const names[MenuCount] = {
        "Daily",
        "Random",
        "Collection",
        "Badges",
        "Stats",
        "Settings",
        "How to play",
    };
    canvas_draw_xbm(
        canvas, (128 - WORDMARK_WIDTH) / 2, 1, WORDMARK_WIDTH, WORDMARK_HEIGHT, wordmark_bits);
    canvas_set_font(canvas, FontSecondary);

    for(int i = 0; i < 4; i++) {
        int item = app->menu_top + i;
        int y = 18 + i * 11;
        char info[24] = "";
        if(item == MenuDaily) {
            const Round* daily = &app->save.daily;
            bool today = daily->target && app->save.daily_day == app_today(app);
            if(!today || (daily->status == RoundPlaying && !daily->guess_count)) {
                int number = app_today(app) - FIRST_DAY + 1;
                if(app->save.zone_set && number > 0) {
                    snprintf(info, sizeof(info), "#%d", number);
                }
            } else if(daily->status == RoundPlaying) {
                snprintf(info, sizeof(info), "%d/%d", daily->guess_count, MAX_GUESSES);
            } else {
                snprintf(info, sizeof(info), daily->status == RoundWon ? "Solved" : "Missed");
            }
        } else if(item == MenuRandom) {
            const Round* random = &app->save.random;
            if(random->target && random->status == RoundPlaying && random->guess_count) {
                snprintf(info, sizeof(info), "%d/%d", random->guess_count, MAX_GUESSES);
            }
        } else if(item == MenuCollection) {
            snprintf(info, sizeof(info), "%d/%d", app_collected_count(app), ELEMENT_COUNT);
        } else if(item == MenuBadges) {
            snprintf(info, sizeof(info), "%d/%d", app_badge_count(app), BADGE_COUNT);
        }
        if(item == app->menu) {
            canvas_draw_rbox(canvas, 2, y, 119, 11, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 7, y + 9, names[item]);
        draw_right(canvas, 116, y + 9, info);
        canvas_set_color(canvas, ColorBlack);
    }
    /* scroll bar */
    for(int y = 18; y < 62; y += 2) {
        canvas_draw_dot(canvas, 125, y);
    }
    canvas_draw_box(canvas, 124, 18 + app->menu * 36 / (MenuCount - 1), 3, 8);
}

/* ---- table ---- */

static void draw_table_small(Canvas* canvas, const App* app, bool collection) {
    for(uint8_t z = 1; z <= ELEMENT_COUNT; z++) {
        const Element* e = element_get(z);
        int x = 1 + (e->col - 1) * 7;
        int y = (e->row - 1) * 5 + (e->row > 7 ? 3 : 0);
        if(z == app->cursor) continue;
        if(collection) {
            if(app_collected(app, z)) {
                canvas_draw_box(canvas, x, y + 1, 6, 4);
            } else {
                canvas_draw_frame(canvas, x, y + 1, 6, 4);
            }
        } else if(round_has_guessed(app->round, z)) {
            canvas_draw_box(canvas, x, y + 1, 6, 4);
        } else if(app->save.ruled_out && !app->possible[z - 1]) {
            canvas_draw_box(canvas, x + 2, y + 2, 2, 2);
        } else {
            canvas_draw_frame(canvas, x, y + 1, 6, 4);
        }
    }
    /* the cursor sits on top of its neighbours, a ring around the cell */
    const Element* e = element_get(app->cursor);
    int x = 1 + (e->col - 1) * 7;
    int y = (e->row - 1) * 5 + (e->row > 7 ? 3 : 0);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, x - 1, y - 1, 8, 8);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_frame(canvas, x - 1, y - 1, 8, 8);
    canvas_draw_box(canvas, x + 1, y + 1, 4, 4);
}

static void draw_table_large(Canvas* canvas, const App* app) {
    int cam_x = (int)(app->cam_x + 1000.5f) - 1000;
    int cam_y = (int)(app->cam_y + 1000.5f) - 1000;
    canvas_set_font(canvas, FontSecondary);
    for(uint8_t z = 1; z <= ELEMENT_COUNT; z++) {
        const Element* e = element_get(z);
        int x = (e->col - 1) * CELL_W - cam_x;
        int y = (e->row - 1) * CELL_H + (e->row > 7 ? TABLE_GAP : 0) - cam_y;
        if(x <= -CELL_W || x >= 128 || y <= -CELL_H || y >= TABLE_VIEW) continue;
        bool guessed = round_has_guessed(app->round, z);
        bool out = app->save.ruled_out && !app->possible[z - 1];
        int text = x + (CELL_W - canvas_string_width(canvas, e->symbol)) / 2;
        if(z == app->cursor) {
            canvas_draw_rbox(canvas, x, y, CELL_W - 1, CELL_H - 1, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, text, y + 9, e->symbol);
            canvas_set_color(canvas, ColorBlack);
        } else if(guessed) {
            /* crossed out */
            canvas_draw_str(canvas, text, y + 9, e->symbol);
            canvas_draw_line(canvas, x + 1, y + 5, x + CELL_W - 3, y + 5);
        } else if(out) {
            canvas_draw_box(canvas, x + 7, y + 5, 2, 2);
        } else {
            canvas_draw_rframe(canvas, x, y, CELL_W - 1, CELL_H - 1, 2);
            canvas_draw_str(canvas, text, y + 9, e->symbol);
        }
    }
}

static void draw_picker(Canvas* canvas, const App* app) {
    const Element* e = element_get(app->cursor);
    char text[24];

    if(app->overview) {
        draw_table_small(canvas, app, false);
    } else {
        draw_table_large(canvas, app);
    }
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 0, 50, 128, 14);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_line(canvas, 0, 51, 127, 51);

    canvas_set_font(canvas, FontPrimary);
    if(app->message) {
        canvas_draw_str(canvas, 2, 62, "Already guessed");
    } else {
        snprintf(text, sizeof(text), "%d  %s", app->cursor, e->name);
        canvas_draw_str(canvas, 2, 62, text);
    }
    canvas_set_font(canvas, FontSecondary);
    snprintf(text, sizeof(text), "%d/%d", app->round->guess_count + 1, MAX_GUESSES);
    draw_right(canvas, 126, 62, text);
}

static void draw_collection(Canvas* canvas, const App* app) {
    char text[24];
    draw_table_small(canvas, app, true);
    canvas_draw_line(canvas, 0, 51, 127, 51);
    canvas_set_font(canvas, FontPrimary);
    snprintf(text, sizeof(text), "%d  %s", app->cursor, element_get(app->cursor)->name);
    canvas_draw_str(canvas, 2, 62, text);
    canvas_set_font(canvas, FontSecondary);
    if(app_collected(app, app->cursor)) draw_ok(canvas, 119, 55); /* opens its fact */
}

/* ---- badges and freezes ---- */

static void draw_medal(Canvas* canvas, int x, int y, bool earned) {
    /* 9x9 */
    if(!earned) {
        canvas_draw_circle(canvas, x + 4, y + 4, 4);
        return;
    }
    canvas_draw_disc(canvas, x + 4, y + 4, 4);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_line(canvas, x + 2, y + 4, x + 3, y + 5);
    canvas_draw_line(canvas, x + 3, y + 5, x + 6, y + 2);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_badges(Canvas* canvas, const App* app) {
    char text[16];
    draw_title(canvas, "Badges");
    snprintf(text, sizeof(text), "%d/%d", app_badge_count(app), BADGE_COUNT);
    draw_right(canvas, 126, 9, text);
    for(int i = 0; i < BADGE_ROWS; i++) {
        uint8_t size, count = app_badge(app, app->badge_top + i, &size);
        int y = 15 + i * 12;
        draw_medal(canvas, 1, y + 1, count == size);
        canvas_draw_str(canvas, 14, y + 9, badge_names[app->badge_top + i]);
        snprintf(text, sizeof(text), "%d/%d", count, size);
        draw_right(canvas, 121, y + 9, text);
    }
    for(int y = 16; y < 62; y += 2) {
        canvas_draw_dot(canvas, 125, y);
    }
    canvas_draw_box(canvas, 124, 16 + app->badge_top * 36 / (BADGE_COUNT - BADGE_ROWS), 3, 10);
}

/* The big picture beside a piece of news: a medal, or a snowflake. */
static void draw_award(Canvas* canvas, int x, int y, bool medal) {
    /* x and y are the middle */
    if(medal) {
        for(int i = 0; i < 6; i++) {
            /* the ribbon's two ends */
            canvas_draw_line(canvas, x - 9 + i, y + 6, x - 12 + i, y + 19);
            canvas_draw_line(canvas, x + 9 - i, y + 6, x + 12 - i, y + 19);
        }
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, x, y - 3, 14);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_disc(canvas, x, y - 3, 12);
        canvas_set_color(canvas, ColorWhite);
        for(int i = 0; i < 3; i++) {
            canvas_draw_line(canvas, x - 6, y - 4 + i, x - 2, y + i);
            canvas_draw_line(canvas, x - 2, y + i, x + 6, y - 8 + i);
        }
        canvas_set_color(canvas, ColorBlack);
        return;
    }
    static const int8_t arms[3][2] = {{0, 16}, {14, 8}, {14, -8}};
    static const int8_t tips[3][2][2] = {{{5, 0}, {-5, 0}}, {{0, 6}, {5, -2}}, {{0, -6}, {5, 2}}};
    for(int side = -1; side <= 1; side += 2) {
        for(int i = 0; i < 3; i++) {
            int ex = arms[i][0] * side, ey = arms[i][1] * side;
            canvas_draw_line(canvas, x, y, x + ex, y + ey);
            canvas_draw_line(canvas, x + 1, y, x + ex + 1, y + ey);
            /* two short branches, from two thirds of the way out */
            for(int j = 0; j < 2; j++) {
                int bx = x + ex * 5 / 8, by = y + ey * 5 / 8;
                int tx = tips[i][j][0], ty = i ? tips[i][j][1] : 5;
                canvas_draw_line(canvas, bx, by, bx + tx * side, by + ty * side);
            }
        }
    }
}

static void draw_news(Canvas* canvas, const App* app) {
    char text[80];
    const char* title;
    News news = app_news(app);
    uint8_t family = element_get(app->round->target)->family, size;
    if(news == NewsSaved) {
        title = "Streak saved!";
        snprintf(
            text,
            sizeof(text),
            app->news_saved == 1 ? "A freeze covered the day you missed." :
                                   "Your freezes covered the days you missed.");
    } else if(news == NewsFreeze) {
        title = "Freeze earned";
        snprintf(text, sizeof(text), "It covers a day you miss. You have %d.", app->save.freezes);
    } else if(news == NewsBadge) {
        title = "New badge!";
        app_badge(app, family, &size);
        snprintf(text, sizeof(text), "%s: you found all %d.", badge_names[family], size);
    } else {
        title = "Table complete!";
        snprintf(text, sizeof(text), "You found all %d elements. Amazing!", ELEMENT_COUNT);
    }
    draw_award(canvas, 20, 24, news >= NewsBadge);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 42, 12, title);
    canvas_set_font(canvas, FontSecondary);
    draw_wrapped(canvas, 42, 25, 82, 10, text);
    draw_button(canvas, ButtonOk, "OK");
}

/* ---- clues ---- */

typedef struct {
    uint8_t x, w;
    const char* label;
} Column;

static const Column columns[ClueCount] = {
    {14, 25, "No."},
    {40, 20, "Grp"},
    {61, 16, "Row"},
    {78, 18, "St."},
    {97, 31, "Family"},
};

static void clue_value(ClueKind kind, uint8_t z, char* out, size_t size) {
    const Element* e = element_get(z);
    switch(kind) {
    case ClueNumber:
        snprintf(out, size, "%d", z);
        break;
    case ClueGroup:
        if(e->group) {
            snprintf(out, size, "%d", e->group);
        } else {
            snprintf(out, size, "-");
        }
        break;
    case ClueRow:
        snprintf(out, size, "%d", e->period);
        break;
    case ClueState:
        snprintf(out, size, "%s", state_short[e->state]);
        break;
    default:
        snprintf(out, size, "%s", family_short[e->family]);
        break;
    }
}

/* Match: solid. Close: outlined. No match: plain. */
static void draw_clue_cell(Canvas* canvas, int x, int y, int w, Clue clue, const char* value) {
    int text_w = canvas_string_width(canvas, value) - 1;
    int total = text_w + (clue.arrow ? 7 : 0);
    int left = x + (w - total) / 2;
    if(clue.match == MatchExact) {
        canvas_draw_rbox(canvas, x, y, w, 10, 2);
        canvas_set_color(canvas, ColorWhite);
    } else if(clue.match == MatchClose) {
        canvas_draw_rframe(canvas, x, y, w, 10, 2);
    }
    canvas_draw_str(canvas, left, y + 8, value);
    if(clue.arrow) draw_arrow(canvas, left + text_w + 2, y + 3, clue.arrow);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_clue_row(Canvas* canvas, int y, uint8_t z, uint8_t target, uint8_t shown) {
    char value[12];
    for(uint8_t kind = 0; kind < ClueCount; kind++) {
        const Column* col = &columns[kind];
        if(kind >= shown) {
            canvas_draw_box(canvas, col->x + col->w / 2 - 1, y + 4, 2, 2);
            continue;
        }
        clue_value(kind, z, value, sizeof(value));
        draw_clue_cell(canvas, col->x, y, col->w, clue_get(kind, z, target), value);
    }
}

static void draw_clues(Canvas* canvas, const App* app) {
    const Round* round = app->round;
    char text[40];
    canvas_set_font(canvas, FontSecondary);
    for(int i = 0; i < ClueCount; i++) {
        draw_center(canvas, columns[i].x + columns[i].w / 2, 8, columns[i].label);
    }

    int count = round->guess_count;
    int focus = app->clue_row < count ? app->clue_row : count - 1;
    int top = count > 4 ? count - 4 : 0;
    if(focus < top) top = focus;
    for(int i = 0; i < 4 && top + i < count; i++) {
        int index = top + i, y = 10 + i * 10;
        uint8_t z = round->guesses[index];
        bool newest = index == count - 1;
        if(index == app->clue_row) {
            canvas_draw_box(canvas, 0, y, 14, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 2, y + 8, element_get(z)->symbol);
        canvas_set_color(canvas, ColorBlack);
        draw_clue_row(canvas, y, z, round->target, newest ? app->reveal : ClueCount);
    }

    if(app->clue_row < count) {
        /* the selected guess in full */
        const Element* e = element_get(round->guesses[app->clue_row]);
        canvas_draw_line(canvas, 0, 51, 127, 51);
        snprintf(text, sizeof(text), "%s, %s", e->name, family_names[e->family]);
        if(canvas_string_width(canvas, text) > 126) {
            snprintf(text, sizeof(text), "%s, %s", e->symbol, family_names[e->family]);
        }
        canvas_draw_str(canvas, 2, 62, text);
    } else if(app->reveal == ClueCount) {
        if(round->status == RoundPlaying) {
            snprintf(text, sizeof(text), "Guess %d/%d", count + 1, MAX_GUESSES);
            draw_button(canvas, ButtonOk, text);
            draw_button(canvas, ButtonRight, "Hint");
        } else if(!app->wait) {
            draw_button(canvas, ButtonOk, "Done");
        }
    }
}

static void draw_hints(Canvas* canvas, const App* app) {
    const Round* round = app->round;
    char text[40];
    draw_title(canvas, "Hints");
    snprintf(text, sizeof(text), "%d left", MAX_HINTS - round->hint_count);
    draw_right(canvas, 126, 9, text);
    if(!round->hint_count) {
        draw_center(canvas, 64, 34, "Stuck? You get 3 a game.");
    }
    for(int i = 0; i < round->hint_count; i++) {
        hint_text(round->hints[i], round->target, text, sizeof(text));
        canvas_draw_box(canvas, 2, 19 + i * 11, 3, 3);
        canvas_draw_str(canvas, 9, 24 + i * 11, text);
    }
    draw_button(canvas, ButtonLeft, "Back");
    if(round->hint_count < MAX_HINTS) draw_button(canvas, ButtonOk, "Get hint");
}

/* ---- end of a round ---- */

static void draw_end(Canvas* canvas, const App* app) {
    const Round* round = app->round;
    const Element* e = element_get(round->target);
    char text[32];
    draw_tile(canvas, 0, 0, round->target);

    canvas_set_font(canvas, FontPrimary);
    if(round->status == RoundWon) {
        snprintf(text, sizeof(text), "Solved in %d!", round->guess_count);
    } else {
        snprintf(text, sizeof(text), "Not solved");
    }
    canvas_draw_str(canvas, 53, 9, text);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 53, 21, e->name);
    canvas_draw_str(canvas, 53, 31, family_names[e->family]);
    if(app->collected_now) {
        snprintf(text, sizeof(text), "New! %d/%d", app_collected_count(app), ELEMENT_COUNT);
        canvas_draw_str(canvas, 53, 43, text);
    } else if(app_is_daily(app)) {
        snprintf(text, sizeof(text), "Streak: %d", app_streak(app));
        canvas_draw_str(canvas, 53, 43, text);
    }
    draw_button(canvas, ButtonLeft, "Clues");
    draw_button(canvas, ButtonOk, app_is_daily(app) ? "Random" : "Again");
    draw_button(canvas, ButtonRight, "Fact");
}

static void draw_fact(Canvas* canvas, const App* app) {
    const Element* e = element_get(app->fact);
    draw_title(canvas, e->name);
    draw_wrapped(canvas, 2, 23, 124, 10, e->fact);
}

/* ---- the rest ---- */

static void draw_stats(Canvas* canvas, const App* app) {
    const SaveData* save = &app->save;
    char text[16];
    draw_title(canvas, "Stats");

    const char* const labels[] = {"Played", "Solved", "Streak", "Best", "Freezes"};
    int values[] = {save->played, save->won, app_streak(app), save->best, save->freezes};
    for(int i = 0; i < 5; i++) {
        int y = 22 + i * 10;
        canvas_draw_str(canvas, 2, y, labels[i]);
        snprintf(text, sizeof(text), "%d", values[i]);
        draw_right(canvas, 52, y, text);
    }

    /* how many guesses it took */
    int most = 1;
    for(int i = 0; i < MAX_GUESSES; i++) {
        if(save->solved_in[i] > most) most = save->solved_in[i];
    }
    for(int i = 0; i < MAX_GUESSES; i++) {
        int x = 61 + i * 8, h = 1 + save->solved_in[i] * 34 / most;
        canvas_draw_box(canvas, x, 53 - h, 7, h);
        snprintf(text, sizeof(text), "%d", i + 1);
        draw_center(canvas, x + 4, 62, text);
    }
}

static void format_zone(const App* app, char* out, size_t size) {
    int offset = app->save.utc_offset;
    int minutes = offset < 0 ? -offset : offset;
    if(minutes % 60) {
        snprintf(out, size, "UTC%c%d:%02d", offset < 0 ? '-' : '+', minutes / 60, minutes % 60);
    } else {
        snprintf(out, size, "UTC%c%d", offset < 0 ? '-' : '+', minutes / 60);
    }
}

static void draw_settings(Canvas* canvas, const App* app) {
    static const char* const names[SettingCount] = {
        "Sound",
        "Vibration",
        "Dim ruled out",
        "Time zone",
    };
    const SaveData* save = &app->save;
    char zone[16];
    format_zone(app, zone, sizeof(zone));
    const char* values[SettingCount] = {
        save->sound ? "On" : "Off",
        save->vibration ? "On" : "Off",
        save->ruled_out ? "On" : "Off",
        zone,
    };
    draw_title(canvas, "Settings");
    for(int i = 0; i < SettingCount; i++) {
        int y = 15 + i * 12;
        if(i == app->setting) {
            canvas_draw_rbox(canvas, 0, y, 128, 12, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 5, y + 9, names[i]);
        int w = canvas_string_width(canvas, values[i]);
        draw_center(canvas, 98, y + 9, values[i]);
        if(i == app->setting) {
            draw_arrow(canvas, 98 - w / 2 - 9, y + 3, ArrowLeft);
            draw_arrow(canvas, 98 + w / 2 + 4, y + 3, ArrowRight);
        }
        canvas_set_color(canvas, ColorBlack);
    }
}

static void draw_time_zone(Canvas* canvas, const App* app) {
    char zone[16];
    draw_title(canvas, "Your time zone");
    draw_wrapped(canvas, 2, 23, 124, 9, "So you get the same Daily as everyone else.");
    format_zone(app, zone, sizeof(zone));
    canvas_set_font(canvas, FontPrimary);
    draw_center(canvas, 64, 46, zone);
    draw_arrow(canvas, 28, 40, ArrowLeft);
    draw_arrow(canvas, 95, 40, ArrowRight);
    draw_button(canvas, ButtonOk, "Play");
}

static void draw_help(Canvas* canvas, const App* app) {
    static const char* const titles[HELP_PAGES] = {
        "How to play",
        "Reading clues",
        "Arrows",
        "Buttons",
        "The Daily",
        "Streak freezes",
    };
    static const Clue exact = {MatchExact, ArrowNone};
    static const Clue close = {MatchClose, ArrowUp};
    static const Clue none = {MatchNone, ArrowUp};
    char page[8];
    draw_title(canvas, titles[app->help_page]);
    snprintf(page, sizeof(page), "%d/%d", app->help_page + 1, HELP_PAGES);
    draw_right(canvas, 126, 9, page);

    switch(app->help_page) {
    case 0:
        draw_wrapped(
            canvas,
            2,
            23,
            124,
            10,
            "Guess the mystery element in 8 tries. Each guess gives you five clues that point to the answer.");
        break;
    case 1:
        draw_clue_cell(canvas, 2, 15, 26, exact, "26");
        canvas_draw_str(canvas, 34, 23, "Match");
        draw_clue_cell(canvas, 2, 27, 26, close, "26");
        canvas_draw_str(canvas, 34, 35, "Close: No. within 5,");
        canvas_draw_str(canvas, 34, 44, "Grp or Row within 1");
        draw_clue_cell(canvas, 2, 48, 26, none, "26");
        canvas_draw_str(canvas, 34, 56, "Not close");
        break;
    case 2:
        draw_arrow(canvas, 2, 18, ArrowUp);
        draw_arrow(canvas, 9, 18, ArrowDown);
        canvas_draw_str(canvas, 20, 23, "No.: higher or lower");
        draw_arrow(canvas, 2, 29, ArrowLeft);
        draw_arrow(canvas, 9, 29, ArrowRight);
        canvas_draw_str(canvas, 20, 34, "Grp: which way across");
        draw_arrow(canvas, 2, 40, ArrowUp);
        draw_arrow(canvas, 9, 40, ArrowDown);
        canvas_draw_str(canvas, 20, 45, "Row: up or down the table");
        canvas_draw_str(canvas, 2, 57, "Bottom two rows: no Grp");
        break;
    case 3:
        draw_ok(canvas, 2, 16);
        canvas_draw_str(canvas, 14, 23, "Guess the element");
        draw_ok(canvas, 2, 27);
        canvas_draw_str(canvas, 14, 34, "Hold: see the whole table");
        canvas_draw_str(canvas, 2, 45, "Back: see your clues");
        canvas_draw_str(canvas, 2, 56, "Hold Back: save and exit");
        break;
    case 4:
        draw_wrapped(
            canvas,
            2,
            23,
            124,
            10,
            "One element a day, same for everyone. Update Time zone in Settings when clocks change.");
        break;
    default:
        draw_wrapped(
            canvas,
            2,
            23,
            124,
            10,
            "A 7-day streak earns a freeze, and so does every week after. Each covers a day you miss. You can hold 2.");
        break;
    }
}

void ui_draw(Canvas* canvas, const App* app) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    switch(app->screen) {
    case ScreenMenu:
        draw_menu(canvas, app);
        break;
    case ScreenPicker:
        draw_picker(canvas, app);
        break;
    case ScreenClues:
        draw_clues(canvas, app);
        break;
    case ScreenHints:
        draw_hints(canvas, app);
        break;
    case ScreenEnd:
        draw_end(canvas, app);
        break;
    case ScreenFact:
        draw_fact(canvas, app);
        break;
    case ScreenCollection:
        draw_collection(canvas, app);
        break;
    case ScreenStats:
        draw_stats(canvas, app);
        break;
    case ScreenSettings:
        draw_settings(canvas, app);
        break;
    case ScreenHelp:
        draw_help(canvas, app);
        break;
    case ScreenTimeZone:
        draw_time_zone(canvas, app);
        break;
    case ScreenBadges:
        draw_badges(canvas, app);
        break;
    case ScreenNews:
        draw_news(canvas, app);
        break;
    }
}
