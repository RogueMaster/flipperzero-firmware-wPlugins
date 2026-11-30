/* Draw one of Celebrity's screens into a 128x64 framebuffer, on the host.
 *
 * Why this exists: the Flipper's screen is 128x64 with a button row pinned along
 * the bottom, and the arithmetic that decides whether a line of text clears that
 * row is easy to get wrong and impossible to see. This draws the screen with the
 * firmware's own u8g2 and font tables, at the app's own coordinates, and reports
 * where the ink actually landed — so "four teams end at y=51, the button row
 * starts at 54" is a measurement rather than a hope.
 *
 * What it is NOT: a test. The coordinates below are typed out again, so this can
 * drift from main.c without anything failing. It is a drawing board — when you
 * change one of the screens below, change its copy here too, and look at the
 * picture. A screen that is not listed here has no preview at all.
 *
 * Output: the raw framebuffer to the file named by --out, and a report of the
 * ink bands to stdout. preview.py wraps both into PNGs.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <u8g2.h>

#include "icons_generated.h"
#include "../../text_wrap.h"
#include "../../celebrity_font.h"
#include "strings_generated.h"

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

/* The canvas's fonts, from applications/services/gui/canvas.c: helvB08_tr for
 * FontPrimary, haxrcorp4089_tr for FontSecondary. Their tables are extracted
 * from the firmware checkout at build time — see preview.py. */
extern const uint8_t u8g2_font_helvB08_tr[];
extern const uint8_t u8g2_font_haxrcorp4089_tr[];

void u8g2_host_setup(u8g2_t* u8g2);

#define SCREEN_W 128
#define SCREEN_H 64
#define XCENTER  64

/* The bottom strip the app reserves for the four button hints. Nothing else may
 * be drawn into it, on any screen. */
#define BUTTON_ROW_Y 54

/* The notice/details split the game, pause and hand-over screens share: the
 * legend owns the bottom strip, the notice the top half of what is left, the
 * details the bottom half, each block centred in its half (main.c's NOTICE_*
 * and DETAILS_* constants). */
#define NOTICE_CENTER_Y  13
#define NOTICE_LINE_STEP 12
#define DETAILS_LINE1_Y  35
#define DETAILS_LINE2_Y  47

/* The details half for a block that is not two fixed lines (a short error, a
 * single score row): its centre. Mirrors main.c. */
#define SCREEN_HALF_Y    (BUTTON_ROW_Y / 2)
#define DETAILS_CENTER_Y (SCREEN_HALF_Y + (BUTTON_ROW_Y - SCREEN_HALF_Y) / 2)

enum {
    AlignLeft,
    AlignCenter,
    AlignRight,
    AlignTop,
    AlignBottom
};

static u8g2_t fb;

/* canvas_draw_str_aligned from applications/services/gui/canvas.c, same maths:
 * horizontal runs off the string width, vertical off the font's ascent. */
static void draw_str_aligned(int x, int y, int horizontal, int vertical, const char* str) {
    switch(horizontal) {
    case AlignCenter:
        x -= u8g2_GetUTF8Width(&fb, str) / 2;
        break;
    case AlignRight:
        x -= u8g2_GetUTF8Width(&fb, str);
        break;
    default:
        break;
    }
    switch(vertical) {
    case AlignTop:
        y += u8g2_GetAscent(&fb);
        break;
    case AlignCenter:
        y += u8g2_GetAscent(&fb) / 2;
        break;
    default:
        break;
    }
    u8g2_DrawUTF8(&fb, x, y, str);
}

static const Icon* icon_named(const char* name) {
    for(int i = 0; i < icon_count; i++) {
        if(!strcmp(icons[i].name, name)) return &icons[i];
    }
    return NULL;
}

/* A legend cannot be laid out without its icon, so a missing name is a failure
 * of the generated header, not something to draw around. */
static const Icon* require_icon(const char* name) {
    const Icon* icon = icon_named(name);
    if(!icon) {
        fprintf(stderr, "preview: no icon named %s (regenerate icons_generated.h)\n", name);
        exit(2);
    }
    return icon;
}

static void draw_icon(int x, int y, const char* name) {
    for(int i = 0; i < icon_count; i++) {
        if(strcmp(icons[i].name, name)) continue;
        for(int row = 0; row < icons[i].h; row++) {
            for(int col = 0; col < icons[i].w; col++) {
                if(icons[i].rows[row] & (uint16_t)(1u << col))
                    u8g2_DrawPixel(&fb, x + col, y + row);
            }
        }
        return;
    }
    fprintf(stderr, "preview: no icon named %s (regenerate icons_generated.h)\n", name);
}

static void set_font(const uint8_t* font) {
    u8g2_SetFontMode(&fb, 1);
    u8g2_SetFont(&fb, font);
}

/* A legend, laid out the way main.c's celebrity_draw_legend() does it: first
 * entry on the left margin, last against the right, anything between spread
 * evenly. The entries belong to the screen, so each screen says its own. */
typedef struct {
    const char* icon;
    const char* label;
} LegendSpec;

static void draw_legend(const LegendSpec* items, size_t count) {
    const int16_t left = 2, right = 124;
    if(count == 0 || count > 4) return;

    set_font(u8g2_font_haxrcorp4089_tr);

    int16_t width[4];
    int16_t total = 0;
    for(size_t i = 0; i < count; i++) {
        const Icon* icon = require_icon(items[i].icon);
        width[i] = (int16_t)(icon->w + 2 + u8g2_GetUTF8Width(&fb, items[i].label));
        total += width[i];
    }

    const int16_t slack = (int16_t)(right - left - total);
    int16_t consumed = 0;
    for(size_t i = 0; i < count; i++) {
        const Icon* icon = require_icon(items[i].icon);
        const int16_t x = (count == 1) ? (int16_t)(XCENTER - width[0] / 2) :
                                         (int16_t)(left + consumed +
                                                   (slack * (int16_t)i) / (int16_t)(count - 1));
        draw_icon(x, BUTTON_ROW_Y, items[i].icon);
        draw_str_aligned(x + icon->w + 2, BUTTON_ROW_Y, AlignLeft, AlignTop, items[i].label);
        consumed += width[i];
    }
}

static const LegendSpec pause_legend[] = {
    {"select", "Resume"},
    {"ButtonUp_7x4", "Who?"},
    {"back_button", "Stop"},
};

/* main.c: case StateGamePaused — "Paused" is the notice, and the turn line and
 * the scores are the two detail lines. */
static void draw_pause(unsigned teams, const int* score, unsigned remaining, unsigned round) {
    char text_str[80];

    set_font(celebrity_font_accented);
    draw_str_aligned(XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, "Paused");

    set_font(u8g2_font_haxrcorp4089_tr);
    /* The app shows the team whose turn it is; the mock has no turn, so it
     * shows the first. */
    snprintf(text_str, sizeof(text_str), "Team 1, Round %u, Time: %us", round, remaining);
    draw_str_aligned(XCENTER, DETAILS_LINE1_Y, AlignCenter, AlignCenter, text_str);

    size_t used = (size_t)snprintf(text_str, sizeof(text_str), "Scores");
    for(unsigned i = 0; i < teams && i < 4 && used < sizeof(text_str); i++) {
        used += (size_t)snprintf(
            text_str + used, sizeof(text_str) - used, "%s%u:%d", i ? " " : " ", i + 1, score[i]);
    }
    if(u8g2_GetUTF8Width(&fb, text_str) > 124) {
        used = 0;
        text_str[0] = '\0';
        for(unsigned i = 0; i < teams && i < 4 && used < sizeof(text_str); i++) {
            used += (size_t)snprintf(
                text_str + used, sizeof(text_str) - used, "%s%u:%d", i ? " " : "", i + 1, score[i]);
        }
    }
    draw_str_aligned(XCENTER, DETAILS_LINE2_Y, AlignCenter, AlignCenter, text_str);
}

/* main.c: case StateTeamHandover — "Time's up!" is the notice; who just
 * finished and who is next are the details. No rule line, by design. */
static void draw_handover(unsigned teams, const int* score, unsigned remaining, unsigned round) {
    (void)remaining, (void)round;

    char text_str[64];

    set_font(celebrity_font_accented);
    draw_str_aligned(XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, "Time's up!");

    set_font(u8g2_font_haxrcorp4089_tr);
    snprintf(text_str, sizeof(text_str), "Team 1 scored %d", score[0]);
    draw_str_aligned(XCENTER, DETAILS_LINE1_Y, AlignCenter, AlignCenter, text_str);

    snprintf(text_str, sizeof(text_str), "Next: Team %u", teams > 1 ? 2u : 1u);
    draw_str_aligned(XCENTER, DETAILS_LINE2_Y, AlignCenter, AlignCenter, text_str);
}

static const LegendSpec handover_legend[] = {
    {"select", "Go"},
    {"back_button", "Stop"},
};

/* main.c: celebrity_draw_text_page — the wrapped page behind How to play,
 * About and the pause cheat, at the same baselines and the same wrap width.
 *
 * The wrapping itself is text_wrap.h, shared with the app; this only supplies
 * the measuring, which is u8g2's here and the canvas's there. */
static int32_t measure_u8g2(void* ctx, const char* text) {
    (void)ctx;
    return (int32_t)u8g2_GetUTF8Width(&fb, text);
}

static const char* take_line(const char* p, char* out, size_t out_size, int32_t max_width) {
    return text_wrap_next_line(p, out, out_size, max_width, measure_u8g2, NULL);
}

static void draw_text(unsigned teams, const int* score, unsigned remaining, unsigned round) {
    (void)teams, (void)score, (void)remaining, (void)round;

    /* main.c draws every wrapped page with the regular accented font, since the
     * text can come from the card. */
    set_font(celebrity_font_accented_regular);

    char line[128];
    const char* p = PREVIEW_HOWTOPLAY;
    int32_t y = 10; /* PAGE_FIRST_BASELINE */
    while(*p && y <= 43) { /* PAGE_LAST_BASELINE */
        p = take_line(p, line, sizeof(line), 124);
        u8g2_DrawUTF8(&fb, 2, y, line);
        y += 11; /* PAGE_LINE_STEP */
    }
}

static const LegendSpec text_legend[] = {
    {"updown", "Scroll"},
    {"back_button", "Back"},
};

/* main.c: case StateGameActive — the name is the notice, the clock and the
 * turn are the two detail lines. The app draws the name with its own accented
 * font, which this includes from the repository. */
static void draw_game(unsigned teams, const int* score, unsigned remaining, unsigned round) {
    (void)teams, (void)score;

    char text_str[80];
    char line[64];
    const char* name = "Wolfgang Amadeus Mozart"; /* long enough to wrap */
    const char* p;

    set_font(celebrity_font_accented);
    p = take_line(name, line, sizeof(line), 124);
    if(*p) {
        draw_str_aligned(
            XCENTER, NOTICE_CENTER_Y - NOTICE_LINE_STEP / 2, AlignCenter, AlignCenter, line);
        take_line(p, line, sizeof(line), 124);
        draw_str_aligned(
            XCENTER, NOTICE_CENTER_Y + NOTICE_LINE_STEP / 2, AlignCenter, AlignCenter, line);
    } else {
        draw_str_aligned(XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, line);
    }

    set_font(u8g2_font_haxrcorp4089_tr);
    snprintf(text_str, sizeof(text_str), "Time: %us", remaining);
    draw_str_aligned(XCENTER, DETAILS_LINE1_Y, AlignCenter, AlignCenter, text_str);

    snprintf(text_str, sizeof(text_str), "Team 2, Round %u, Score 3", round);
    draw_str_aligned(XCENTER, DETAILS_LINE2_Y, AlignCenter, AlignCenter, text_str);
}

static const LegendSpec game_legend[] = {
    {"ButtonRight_4x7", "Got it!"},
    {"ButtonLeft_4x7", "Skip"},
    {"select", "Pause"},
    {"back_button", "Stop"},
};

/* main.c: case StateError — "Error" is the notice; the message is the details,
 * wrapped at the same 120 px the app uses. */
static void draw_error(unsigned teams, const int* score, unsigned remaining, unsigned round) {
    (void)teams, (void)score, (void)remaining, (void)round;

    set_font(celebrity_font_accented);
    draw_str_aligned(XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, "Error");

    /* The message is measured in the font it is drawn with, as main.c does. */
    set_font(u8g2_font_haxrcorp4089_tr);
    char line[64];
    const char* p =
        take_line("No people match. Change the filter in Settings.", line, sizeof(line), 120);

    if(*p) {
        draw_str_aligned(XCENTER, DETAILS_LINE1_Y, AlignCenter, AlignCenter, line);
        take_line(p, line, sizeof(line), 120);
        draw_str_aligned(XCENTER, DETAILS_LINE2_Y, AlignCenter, AlignCenter, line);
    } else {
        draw_str_aligned(XCENTER, DETAILS_CENTER_Y, AlignCenter, AlignCenter, line);
    }
}

static const LegendSpec error_legend[] = {
    {"back_button", "Exit"},
};

/* main.c: case StateGameOver — the winner is the notice, the score rows are the
 * details. The highest score wins; level on top is a tie. */
static void draw_gameover(unsigned teams, const int* score, unsigned remaining, unsigned round) {
    (void)remaining, (void)round;

    char text_str[32];

    int best = score[0];
    for(unsigned i = 1; i < teams; i++) {
        if(score[i] > best) best = score[i];
    }
    unsigned winners = 0, first = 0;
    for(unsigned i = 0; i < teams; i++) {
        if(score[i] != best) continue;
        if(winners == 0) first = i;
        winners++;
    }

    char winner[32];
    if(winners == 1) {
        snprintf(winner, sizeof(winner), "Team %u wins!", first + 1);
    } else {
        snprintf(winner, sizeof(winner), "It's a tie!");
    }

    set_font(celebrity_font_accented);
    draw_str_aligned(XCENTER, NOTICE_CENTER_Y, AlignCenter, AlignCenter, winner);

    set_font(u8g2_font_haxrcorp4089_tr);
    const unsigned per_row = (teams + 1) / 2;
    const unsigned rows = (teams + per_row - 1) / per_row;
    for(unsigned row = 0; row < rows; row++) {
        size_t used = 0;
        text_str[0] = '\0';
        for(unsigned col = 0; col < per_row; col++) {
            const unsigned team = row * per_row + col;
            if(team >= teams) break;
            used += (size_t)snprintf(
                text_str + used,
                sizeof(text_str) - used,
                "%sTeam %u: %d",
                col ? "   " : "",
                team + 1,
                score[team]);
        }
        if(used == 0) continue;
        const int y = (rows == 1) ? DETAILS_CENTER_Y :
                                    (row == 0 ? DETAILS_LINE1_Y : DETAILS_LINE2_Y);
        draw_str_aligned(XCENTER, y, AlignCenter, AlignCenter, text_str);
    }
}

static const LegendSpec gameover_legend[] = {
    {"select", "Play again"},
    {"back_button", "Stop"},
};

typedef struct {
    const char* name;
    const char* blurb;
    void (*draw)(unsigned teams, const int* score, unsigned remaining, unsigned round);
    const LegendSpec* legend;
    size_t legend_count;
    bool by_teams; /* drawn once per team count, or once at all */
} Screen;

static const Screen screens[] = {
    {"game",
     "a turn in progress, for 1 to 4 teams",
     draw_game,
     game_legend,
     COUNT_OF(game_legend),
     true},
    {"pause",
     "the pause screen, for 1 to 4 teams",
     draw_pause,
     pause_legend,
     COUNT_OF(pause_legend),
     true},
    {"handover",
     "the hand-over between turns",
     draw_handover,
     handover_legend,
     COUNT_OF(handover_legend),
     true},
    {"gameover",
     "the winner and final scores, for 1 to 4 teams",
     draw_gameover,
     gameover_legend,
     COUNT_OF(gameover_legend),
     true},
    {"error", "the no-match error page", draw_error, error_legend, COUNT_OF(error_legend), false},
    {"text",
     "a wrapped page, holding How to play",
     draw_text,
     text_legend,
     COUNT_OF(text_legend),
     false},
};

static const Screen* find_screen(const char* name) {
    for(size_t i = 0; i < sizeof(screens) / sizeof(screens[0]); i++) {
        if(!strcmp(screens[i].name, name)) return &screens[i];
    }
    return NULL;
}

static int pixel(const uint8_t* buf, int x, int y) {
    /* u8g2_ll_hvline_vertical_top_lsb: one byte per column per 8-row tile. */
    return (buf[(y / 8) * SCREEN_W + x] >> (y % 8)) & 1;
}

/* Where did the ink land? Contiguous runs of inked rows, with their x extent,
 * plus the one question worth asking of every screen: does anything run into the
 * button row? */
static int report(const uint8_t* buf) {
    int bands[SCREEN_H][3]; /* top, bottom, count */
    int nbands = 0;
    for(int y = 0; y < SCREEN_H; y++) {
        int first = -1, last = -1;
        for(int x = 0; x < SCREEN_W; x++) {
            if(pixel(buf, x, y)) {
                if(first < 0) first = x;
                last = x;
            }
        }
        if(first < 0) continue;
        if(nbands > 0 && bands[nbands - 1][1] == y - 1) {
            bands[nbands - 1][1] = y;
            if(first < bands[nbands - 1][2]) bands[nbands - 1][2] = first;
        } else {
            bands[nbands][0] = y;
            bands[nbands][1] = y;
            bands[nbands][2] = first;
            nbands++;
        }
    }

    int last_row_of_text = -1;
    int bad = 0;
    printf("  ink bands (y range, left edge):\n");
    for(int i = 0; i < nbands; i++) {
        int top = bands[i][0], bottom = bands[i][1];
        int in_buttons = top >= BUTTON_ROW_Y;
        if(!in_buttons && bottom > last_row_of_text) last_row_of_text = bottom;
        if(!in_buttons && bottom >= BUTTON_ROW_Y) bad = 1;
        printf(
            "    y=%2d..%-2d  x from %3d  %s\n",
            top,
            bottom,
            bands[i][2],
            in_buttons ? "(button row)" : "");
    }
    if(last_row_of_text >= 0) {
        int clear = BUTTON_ROW_Y - 1 - last_row_of_text;
        printf(
            "  lowest text row: y=%d, %d px clear of the button row at y=%d\n",
            last_row_of_text,
            clear,
            BUTTON_ROW_Y);
        if(clear < 0) {
            printf("  OVERLAP: text runs into the button row\n");
        } else if(clear == 0) {
            printf("  tight: nothing between the text and the buttons\n");
        }
    }
    return bad;
}

int main(int argc, char** argv) {
    const char* screen_name = NULL;
    const char* out_path = NULL;
    unsigned teams = 2;
    unsigned remaining = 45;
    unsigned round = 2;

    for(int i = 1; i < argc; i++) {
        if(!strcmp(argv[i], "--teams") && i + 1 < argc) {
            teams = (unsigned)atoi(argv[++i]);
        } else if(!strcmp(argv[i], "--remaining") && i + 1 < argc) {
            remaining = (unsigned)atoi(argv[++i]);
        } else if(!strcmp(argv[i], "--round") && i + 1 < argc) {
            round = (unsigned)atoi(argv[++i]);
        } else if(!strcmp(argv[i], "--out") && i + 1 < argc) {
            out_path = argv[++i];
        } else if(!strcmp(argv[i], "--list")) {
            for(size_t s = 0; s < sizeof(screens) / sizeof(screens[0]); s++)
                printf(
                    "%-10s %-52s [%s]\n",
                    screens[s].name,
                    screens[s].blurb,
                    screens[s].by_teams ? "teams" : "single");
            return 0;
        } else if(argv[i][0] != '-') {
            screen_name = argv[i];
        } else {
            fprintf(stderr, "preview: unknown option %s\n", argv[i]);
            return 2;
        }
    }
    if(!screen_name || !out_path) {
        fprintf(stderr, "usage: render <screen> --out FILE [--teams N] [--remaining SECS]\n");
        fprintf(stderr, "       render --list\n");
        return 2;
    }

    const Screen* screen = find_screen(screen_name);
    if(!screen) {
        fprintf(stderr, "preview: no screen called '%s' (try --list)\n", screen_name);
        return 2;
    }
    if(teams < 1 || teams > 4) {
        fprintf(stderr, "preview: --teams is 1 to 4 (the app's TEAM_MAX)\n");
        return 2;
    }

    static uint8_t buf[SCREEN_W * (SCREEN_H / 8)];
    u8g2_host_setup(&fb);
    u8g2_SetupBuffer(&fb, buf, SCREEN_H / 8, u8g2_ll_hvline_vertical_top_lsb, U8G2_R0);
    u8g2_InitDisplay(&fb);
    u8g2_ClearBuffer(&fb);
    u8g2_SetDrawColor(&fb, 1);

    /* A scoreboard with the teams separated, so equal-looking numbers can't hide
     * a wrong index. */
    int score[4] = {5, 3, 2, 1};
    screen->draw(teams, score, remaining, round);
    draw_legend(screen->legend, screen->legend_count);

    printf(
        "%s, %u team%s, round %u, %us left\n",
        screen->name,
        teams,
        teams == 1 ? "" : "s",
        round,
        remaining);
    int bad = report(buf);

    FILE* f = fopen(out_path, "wb");
    if(!f) {
        fprintf(stderr, "preview: cannot write %s\n", out_path);
        return 1;
    }
    fwrite(buf, 1, sizeof(buf), f);
    fclose(f);
    return bad;
}
