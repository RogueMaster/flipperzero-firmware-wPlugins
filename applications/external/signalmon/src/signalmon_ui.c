#include "signalmon_ui.h"
#include "signalmon_game.h"
#include "signalmon_species.h"
#include "signalmon_sprites.h"

#include <stdio.h>
#include <string.h>

/* 128x64 Flipper Zero LCD Layout Grid:
 *   Header bar: y = 0..10  (height 11)
 *   Content:    y = 12..52 (height 41)
 *   Footer:     y = 54..63 (height 10, divider at y=53)
 */
#define LCD_W 128
#define LCD_H 64

static void draw_header(Canvas* canvas, const char* left, const char* right) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, LCD_W, 11);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);
    if(left) {
        canvas_draw_str_aligned(canvas, 3, 8, AlignLeft, AlignBottom, left);
    }
    if(right) {
        canvas_draw_str_aligned(canvas, 125, 8, AlignRight, AlignBottom, right);
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_footer(Canvas* canvas, const char* left, const char* right) {
    /* Bottom control-hint bar intentionally removed for a cleaner 128x64 layout. */
    (void)canvas;
    (void)left;
    (void)right;
}

static void draw_sprite_form_xbm(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    uint16_t species_id,
    uint8_t form,
    bool silhouette) {
    const uint8_t* bmp = silhouette ? signalmon_silhouette_24(species_id) :
                                      signalmon_sprite_form_24(species_id, form);
    canvas_draw_xbm(canvas, x, y, SIGNALMON_SPRITE_W, SIGNALMON_SPRITE_H, bmp);
}

static void
    draw_sprite_xbm(Canvas* canvas, int32_t x, int32_t y, uint16_t species_id, bool silhouette) {
    draw_sprite_form_xbm(canvas, x, y, species_id, SignalmonFormBase, silhouette);
}

static void draw_icon_xbm(Canvas* canvas, int32_t x, int32_t y, uint8_t species_id) {
    const uint8_t* bmp = signalmon_icon_12(species_id);
    canvas_draw_xbm(canvas, x, y, SIGNALMON_ICON_W, SIGNALMON_ICON_H, bmp);
}

/* Tiny 5x5 star icon for Favorite creatures (drawn in current color). */
static void draw_star_icon(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_dot(canvas, x + 2, y);
    canvas_draw_line(canvas, x, y + 1, x + 4, y + 1);
    canvas_draw_line(canvas, x + 1, y + 2, x + 3, y + 2);
    canvas_draw_dot(canvas, x + 1, y + 3);
    canvas_draw_dot(canvas, x + 3, y + 3);
}

/* Tiny 5x5 badge icon for Active Team members (drawn in current color). */
static void draw_team_icon(Canvas* canvas, int32_t x, int32_t y) {
    canvas_draw_line(canvas, x, y, x + 4, y);
    canvas_draw_dot(canvas, x, y + 1);
    canvas_draw_dot(canvas, x + 2, y + 1);
    canvas_draw_dot(canvas, x + 4, y + 1);
    canvas_draw_dot(canvas, x, y + 2);
    canvas_draw_dot(canvas, x + 2, y + 2);
    canvas_draw_dot(canvas, x + 4, y + 2);
    canvas_draw_dot(canvas, x + 1, y + 3);
    canvas_draw_dot(canvas, x + 3, y + 3);
    canvas_draw_dot(canvas, x + 2, y + 4);
}

/* Draw crisp sparkle stars around a reveal box. */
static void draw_sparkles(Canvas* canvas, int cx, int cy, uint32_t tick, uint8_t count) {
    static const int8_t offsets[6][2] = {
        {-15, -14},
        {15, -14},
        {-16, 12},
        {16, 12},
        {0, -17},
        {0, 17},
    };
    for(uint8_t i = 0; i < count && i < 6; i++) {
        if(((tick + i) % 2U) == 0) {
            int sx = cx + offsets[i][0];
            int sy = cy + offsets[i][1];
            canvas_draw_line(canvas, sx - 2, sy, sx + 2, sy);
            canvas_draw_line(canvas, sx, sy - 2, sx, sy + 2);
        }
    }
}

/* 1. Title screen (animated) */
static void render_title(Canvas* canvas, const SignalmonState* state) {
    uint32_t t = state->anim_tick;
    /* Subtle animated corner signal arcs well clear of mascots */
    int r1 = 4 + (int)(t % 3) * 2;
    int r2 = 4 + (int)((t + 1) % 3) * 2;
    canvas_draw_circle(canvas, 8, 12, r1);
    canvas_draw_circle(canvas, 120, 12, r2);

    /* Crisp title banner */
    canvas_draw_rbox(canvas, 20, 4, 88, 17, 3);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 16, AlignCenter, AlignBottom, "SIGNALMON");
    canvas_set_color(canvas, ColorBlack);

    /* Two friendly mascot sprites flanking the wide center column (x=36..92) */
    int bob_l = (t % 2 == 0) ? 0 : 2;
    int bob_r = (t % 2 == 0) ? 2 : 0;
    draw_sprite_xbm(canvas, 6, 28 + bob_l, 0, false); /* Taglet */
    draw_sprite_xbm(canvas, 98, 28 + bob_r, 12, false); /* Flickit */

    /* Blinking start prompt */
    canvas_set_font(canvas, FontSecondary);
    if((t % 3) != 2) {
        canvas_draw_str_aligned(
            canvas,
            64,
            40,
            AlignCenter,
            AlignBottom,
            state->save.starter_chosen ? "PRESS OK" : "NEW GAME");
    }
    canvas_draw_str_aligned(canvas, 64, 54, AlignCenter, AlignBottom, "v1.3");
    draw_footer(canvas, "", "");
}

/* 2. Starter selection (3-step onboarding: intro/name -> pick starter -> tutorial prompt) */
static void render_starter(Canvas* canvas, const SignalmonState* state) {
    if(state->starter_step == 0) {
        draw_header(canvas, "WELCOME!", "STEP 1/3");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 4, 20, "Real tags & signals reveal");
        canvas_draw_str(canvas, 4, 29, "original Signalmon!");
        canvas_draw_line(canvas, 4, 34, 123, 34);
        char buf[28];
        snprintf(buf, sizeof(buf), "Trainer: %s", state->save.trainer_name);
        canvas_draw_str(canvas, 4, 44, buf);
        draw_footer(canvas, "L/R:Edit Name", "OK: Next");
        return;
    }

    if(state->starter_step == 1) {
        SignalmonCategory cat = (SignalmonCategory)(state->starter_cursor % SignalmonCatCount);
        uint16_t sp_id = signalmon_starter_species_id(cat);
        const SignalmonSpecies* sp = signalmon_species_get(sp_id);

        draw_header(canvas, "STARTER", "STEP 2/3");
        /* Larger left sprite showcase box */
        canvas_draw_rframe(canvas, 4, 15, 34, 34, 3);
        draw_sprite_xbm(canvas, 9, 20, sp_id, false);

        /* Right details */
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 44, 24, sp->name);
        canvas_set_font(canvas, FontSecondary);
        char cat_line[24];
        snprintf(
            cat_line,
            sizeof(cat_line),
            "%s (%u/4)",
            signalmon_category_short(cat),
            (unsigned)(state->starter_cursor + 1));
        canvas_draw_str(canvas, 44, 34, cat_line);
        char stats1[24], stats2[24];
        snprintf(stats1, sizeof(stats1), "HP:%u  AT:%u", sp->base_hp, sp->base_atk);
        snprintf(stats2, sizeof(stats2), "DF:%u  SP:%u", sp->base_def, sp->base_spd);
        canvas_draw_str(canvas, 44, 46, stats1);
        canvas_draw_str(canvas, 44, 56, stats2);

        /* 4 dot indicators centered under the sprite box */
        for(uint8_t i = 0; i < 4; i++) {
            int dx = 9 + i * 8;
            if(i == state->starter_cursor) {
                canvas_draw_disc(canvas, dx, 56, 2);
            } else {
                canvas_draw_circle(canvas, dx, 56, 2);
            }
        }
        draw_footer(canvas, "", "");
        return;
    }

    /* step 2: tutorial prompt */
    draw_header(canvas, "STARTER SAVED!", "STEP 3/3");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 22, AlignCenter, AlignBottom, "Show quick tutorial?");

    const char* opts[2] = {"Yes, show me", "No, play now"};
    for(uint8_t i = 0; i < 2; i++) {
        int y = 27 + i * 12;
        if(state->tutorial_prompt_cursor == i) {
            canvas_draw_rbox(canvas, 20, y, 88, 11, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str_aligned(canvas, 64, y + 8, AlignCenter, AlignBottom, opts[i]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_rframe(canvas, 20, y, 88, 11, 2);
            canvas_draw_str_aligned(canvas, 64, y + 8, AlignCenter, AlignBottom, opts[i]);
        }
    }
    draw_footer(canvas, "U/D: Select", "OK: Confirm");
}

/* Quick Tutorial pages */
static void render_tutorial(Canvas* canvas, const SignalmonState* state) {
    char pg[8];
    snprintf(pg, sizeof(pg), "%u/3", (unsigned)(state->tutorial_page + 1));
    draw_header(canvas, "HOW TO PLAY", pg);
    canvas_set_font(canvas, FontSecondary);

    if(state->tutorial_page == 0) {
        canvas_draw_str(canvas, 4, 22, "1. Pick Explore & choose");
        canvas_draw_str(canvas, 4, 31, "   NFC, RFID, IR, Sub-GHz.");
        canvas_draw_str(canvas, 4, 41, "2. Scan your tags/remotes");
        canvas_draw_str(canvas, 4, 50, "   to find new Signalmon!");
    } else if(state->tutorial_page == 1) {
        canvas_draw_str(canvas, 4, 22, "3. Items can be reused");
        canvas_draw_str(canvas, 4, 31, "   after a 4s cooldown.");
        canvas_draw_str(canvas, 4, 41, "4. Duplicates can be kept");
        canvas_draw_str(canvas, 4, 50, "   or turned into Bits.");
    } else {
        canvas_draw_str(canvas, 4, 21, "Icons:   Fav    Team");
        draw_star_icon(canvas, 46, 16);
        draw_team_icon(canvas, 88, 16);
        canvas_draw_str(canvas, 4, 31, "Rarity: C U R E L");
        canvas_draw_str(canvas, 4, 41, "Raw signals are NEVER");
        canvas_draw_str(canvas, 4, 50, "stored or replayed.");
    }

    draw_footer(canvas, "Back: Skip", state->tutorial_page < 2 ? "OK: Next" : "OK: Done");
}

/* 3. Main Menu (7 items in a clean 5-row scrollable window) */
static void render_main_menu(Canvas* canvas, const SignalmonState* state) {
    char right[20];
    snprintf(right, sizeof(right), "%u Bits", (unsigned)state->save.signal_bits);
    draw_header(canvas, state->save.trainer_name, right);

    uint8_t ready_goals = signalmon_goals_ready_count(state);
    char goals_lbl[16];
    if(ready_goals > 0) {
        snprintf(goals_lbl, sizeof(goals_lbl), "Goals (%u!)", (unsigned)ready_goals);
    } else {
        snprintf(goals_lbl, sizeof(goals_lbl), "Goals");
    }

    const char* items[7] = {
        "Explore",
        "Collection",
        "Team",
        "Signalpedia",
        "Shop",
        goals_lbl,
        "Settings",
    };

    uint8_t start = state->menu_scroll;
    if(start > 2) start = 2;
    for(uint8_t row = 0; row < 5; row++) {
        uint8_t i = (uint8_t)(start + row);
        int y = 13 + row * 10;
        if(state->menu_cursor == i) {
            canvas_draw_rbox(canvas, 2, y, 74, 9, 1);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 6, y + 7, items[i]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 6, y + 7, items[i]);
        }
    }

    /* Subtle 2px scrollbar indicator on left menu edge */
    canvas_draw_line(canvas, 78, 14, 78, 60);
    int sb_y = 14 + (int)start * 12;
    canvas_draw_box(canvas, 77, sb_y, 3, 22);

    /* Right side showcase card using full vertical space */
    canvas_draw_rframe(canvas, 82, 13, 44, 48, 2);
    uint8_t lead_idx = state->save.team_indices[0];
    if(lead_idx != SIGNALMON_NO_SLOT && lead_idx < state->save.creature_count) {
        const SignalmonInstance* lead = &state->save.creatures[lead_idx];
        draw_sprite_form_xbm(canvas, 92, 18, lead->species_id, lead->active_form, false);
    } else if(state->save.creature_count > 0) {
        const SignalmonInstance* first = &state->save.creatures[0];
        draw_sprite_form_xbm(canvas, 92, 18, first->species_id, first->active_form, false);
    }
    canvas_draw_line(canvas, 85, 46, 123, 46);
    char prog[16];
    snprintf(
        prog, sizeof(prog), "%u/%u", signalmon_discovered_count(state), SIGNALMON_SPECIES_COUNT);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 104, 57, AlignCenter, AlignBottom, prog);

    draw_footer(canvas, "", "");
}

/* 4. Explore screen */
static void render_explore(Canvas* canvas, const SignalmonState* state, uint32_t now_ms) {
    draw_header(canvas, "EXPLORE", state->save.settings.demo_mode ? "DEMO" : "REAL");

    static const char* const labels[4] = {
        "NFC Tags",
        "125kHz RFID",
        "Infrared",
        "Sub-GHz RX",
    };

    for(uint8_t i = 0; i < 4; i++) {
        int y = 14 + i * 12;
        uint32_t rem = signalmon_cooldown_remaining_ms(state, (SignalmonCategory)i, now_ms);
        char status[16];
        if(rem > 0) {
            snprintf(status, sizeof(status), "%us", (unsigned)((rem + 999U) / 1000U));
        } else {
            snprintf(status, sizeof(status), "READY");
        }

        if(state->menu_cursor == i) {
            canvas_draw_rbox(canvas, 2, y, 124, 11, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 6, y + 8, labels[i]);
            canvas_draw_str_aligned(canvas, 122, y + 8, AlignRight, AlignBottom, status);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 6, y + 8, labels[i]);
            canvas_draw_str_aligned(canvas, 122, y + 8, AlignRight, AlignBottom, status);
        }
    }

    draw_footer(canvas, "", "");
}

/* 5. Scan screen */
static void render_scan(Canvas* canvas, const SignalmonState* state, uint32_t now_ms) {
    char title[24];
    snprintf(title, sizeof(title), "SCAN: %s", signalmon_category_name(state->scan_category));
    draw_header(canvas, title, state->scan_is_demo ? "DEMO" : "RX");

    canvas_set_font(canvas, FontSecondary);

    if(state->scan_state == SignalmonScanStateCooldown) {
        uint32_t rem = signalmon_cooldown_remaining_ms(state, state->scan_category, now_ms);
        uint32_t secs = (rem + 999U) / 1000U;
        char buf[32];
        snprintf(buf, sizeof(buf), "Cooldown: %us", (unsigned)secs);
        canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignBottom, buf);
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignBottom, "Reuse item shortly");
        /* Progress bar */
        canvas_draw_frame(canvas, 20, 42, 88, 6);
        int fill = (int)((SIGNALMON_COOLDOWN_MS - rem) * 84U / SIGNALMON_COOLDOWN_MS);
        if(fill < 0) fill = 0;
        if(fill > 84) fill = 84;
        canvas_draw_box(canvas, 22, 44, (size_t)fill, 2);
        draw_footer(canvas, "Back: Cancel", "Please wait");
        return;
    }

    if(state->scan_state == SignalmonScanStateFreqSelect) {
        canvas_draw_str_aligned(canvas, 64, 21, AlignCenter, AlignBottom, "Select RX frequency:");
        canvas_draw_rbox(canvas, 20, 25, 88, 12, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas,
            64,
            35,
            AlignCenter,
            AlignBottom,
            signalmon_subghz_freq_label(state->subghz_freq_idx));
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 48, AlignCenter, AlignBottom, "Receive-only mode");
        draw_footer(canvas, "L/R: Freq", "OK: Start RX");
        return;
    }

    if(state->scan_state == SignalmonScanStateTimeout) {
        canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignBottom, "Scan timed out");
        canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignBottom, "No signal detected.");
        canvas_draw_str_aligned(canvas, 64, 47, AlignCenter, AlignBottom, "Try moving closer.");
        draw_footer(canvas, "Back:Exit", "OK:Retry");
        return;
    }

    if(state->scan_state == SignalmonScanStateUnsupported) {
        canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignBottom, "Unsupported signal");
        canvas_draw_str_aligned(
            canvas, 64, 36, AlignCenter, AlignBottom, "Try a compatible item.");
        draw_footer(canvas, "Back:Exit", "OK:Retry");
        return;
    }

    if(state->scan_state == SignalmonScanStateUnidentified) {
        canvas_draw_str_aligned(canvas, 64, 24, AlignCenter, AlignBottom, "Signal detected,");
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignBottom, "but not identified.");
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignBottom, "Try a supported item.");
        draw_footer(canvas, "Back:Exit", "OK:Retry");
        return;
    }

    if(state->scan_state == SignalmonScanStateUnavailable) {
        canvas_draw_str_aligned(canvas, 64, 25, AlignCenter, AlignBottom, "Hardware unavailable");
        if(state->scan_error_detail) {
            canvas_draw_str_aligned(
                canvas, 64, 36, AlignCenter, AlignBottom, state->scan_error_detail);
        }
        canvas_draw_str_aligned(
            canvas, 64, 47, AlignCenter, AlignBottom, "Try Demo Mode in Settings");
        draw_footer(canvas, "Back: Explore", "");
        return;
    }

    /* Active scanning animation + category-specific instruction */
    int r = 4 + (int)(state->anim_tick % 3) * 4;
    canvas_draw_circle(canvas, 18, 30, r);
    canvas_draw_disc(canvas, 18, 30, 2);

    if(state->scan_category == SignalmonCatNFC) {
        canvas_draw_str(canvas, 34, 24, "Hold NFC tag");
        canvas_draw_str(canvas, 34, 33, "on back side.");
    } else if(state->scan_category == SignalmonCatRFID) {
        canvas_draw_str(canvas, 34, 24, "Hold 125kHz tag");
        canvas_draw_str(canvas, 34, 33, "on back side.");
    } else if(state->scan_category == SignalmonCatIR) {
        canvas_draw_str(canvas, 34, 24, "Point remote");
        canvas_draw_str(canvas, 34, 33, "& press button.");
    } else {
        char fbuf[24];
        snprintf(fbuf, sizeof(fbuf), "RX %s", signalmon_subghz_freq_label(state->subghz_freq_idx));
        canvas_draw_str(canvas, 34, 24, fbuf);
        canvas_draw_str(canvas, 34, 33, "Use transmitter.");
    }

    if(state->scan_is_demo) {
        canvas_draw_str(canvas, 34, 46, "DEMO: Press OK!");
        draw_footer(canvas, "Back: Exit", "OK: Sim");
    } else {
        canvas_draw_str(canvas, 34, 46, "Listening...");
        draw_footer(canvas, "Back: Cancel", "No save");
    }
}

/* 6. Discovery screen (4-stage animated reveal) */
static void render_discovery(Canvas* canvas, const SignalmonState* state) {
    const SignalmonSpecies* sp = signalmon_species_get(state->pending.species_id);
    const char* badge = state->pending_is_demo ? "DEMO" :
                                                 (state->pending_is_new ? "NEW!" : "FOUND");

    if(state->disc_stage == SignalmonDiscStageDetected) {
        draw_header(canvas, "SIGNAL DETECTED!", badge);
        int r = 5 + (int)(state->anim_tick % 4) * 4;
        canvas_draw_circle(canvas, 64, 33, r);
        canvas_draw_disc(canvas, 64, 33, 3);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 49, AlignCenter, AlignBottom, "Signal detected!");
        draw_footer(canvas, "Revealing...", "OK: Skip");
        return;
    }

    if(state->disc_stage == SignalmonDiscStageAnimate) {
        draw_header(canvas, "SIGNALMON!", badge);
        uint8_t stars = (uint8_t)(sp->rarity + 2);
        draw_sparkles(canvas, 64, 32, state->anim_tick, stars);
        canvas_draw_circle(canvas, 64, 32, 8 + (int)(state->anim_tick % 3) * 3);
        draw_footer(canvas, signalmon_rarity_name(sp->rarity), "OK: Skip");
        return;
    }

    if(state->disc_stage == SignalmonDiscStageSilhouette) {
        draw_header(canvas, "WHO IS IT?", badge);
        draw_sprite_xbm(canvas, 52, 18, sp->id, true);
        if(sp->rarity >= SignalmonRarityUncommon) {
            draw_sparkles(canvas, 64, 30, state->anim_tick, (uint8_t)(sp->rarity + 1));
        }
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignBottom, "???");
        draw_footer(canvas, signalmon_category_name(sp->category), "OK: Reveal");
        return;
    }

    /* Full Reveal — prominent sprite box, dedicated rarity badge, sparkles, clear choices */
    draw_header(canvas, "FOUND!", badge);

    /* Prominent showcase frame for the discovered creature */
    canvas_draw_rframe(canvas, 4, 14, 34, 34, 3);
    if(sp->rarity >= SignalmonRarityRare) {
        /* Double border corner flourish for Rare/Epic/Legendary */
        canvas_draw_rframe(canvas, 2, 12, 38, 38, 4);
    }
    draw_sprite_xbm(canvas, 9, 19, sp->id, false);

    /* Animated sparkles scaled by rarity */
    uint8_t stars = (sp->rarity >= SignalmonRarityLegendary) ? 6 :
                    (sp->rarity >= SignalmonRarityEpic)      ? 5 :
                    (sp->rarity >= SignalmonRarityRare)      ? 4 :
                    (sp->rarity >= SignalmonRarityUncommon)  ? 2 :
                                                               0;
    if(stars > 0) {
        draw_sparkles(canvas, 21, 31, state->anim_tick, stars);
    }

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 44, 22, sp->name);

    /* Dedicated Rarity Badge pill */
    canvas_set_font(canvas, FontSecondary);
    const char* rname = signalmon_rarity_name(sp->rarity);
    int rwidth = (int)strlen(rname) * 6 + 6;
    if(sp->rarity >= SignalmonRarityRare) {
        canvas_draw_rbox(canvas, 44, 25, (size_t)rwidth, 10, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, 47, 33, rname);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, 44, 25, (size_t)rwidth, 10, 2);
        canvas_draw_str(canvas, 47, 33, rname);
    }

    char status_line[24];
    if(state->pending_is_demo) {
        snprintf(
            status_line, sizeof(status_line), "%s [DEMO]", signalmon_category_short(sp->category));
    } else if(state->pending_is_new) {
        snprintf(
            status_line, sizeof(status_line), "%s . New!", signalmon_category_short(sp->category));
    } else if(state->pending_is_duplicate) {
        snprintf(
            status_line,
            sizeof(status_line),
            "%s . Duplicate",
            signalmon_category_short(sp->category));
    } else {
        snprintf(
            status_line,
            sizeof(status_line),
            "%s . Boxed!",
            signalmon_category_short(sp->category));
    }
    canvas_draw_str(canvas, 44, 46, status_line);

    if(state->pending_is_duplicate || state->pending_storage_full) {
        canvas_draw_rbox(canvas, 34, 51, 60, 11, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, 59, AlignCenter, AlignBottom, "Continue");
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, 8, 51, 46, 11, 2);
        canvas_draw_str_aligned(canvas, 31, 59, AlignCenter, AlignBottom, "View");
        canvas_draw_rbox(canvas, 62, 51, 58, 11, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 91, 59, AlignCenter, AlignBottom, "Continue");
        canvas_set_color(canvas, ColorBlack);
    }
}

/* 7. Duplicate choice screen */
static void render_duplicate(Canvas* canvas, const SignalmonState* state) {
    const SignalmonSpecies* sp = signalmon_species_get(state->pending.species_id);
    char title[28];
    snprintf(title, sizeof(title), "DUP: %s", sp->name);
    draw_header(canvas, title, state->pending_storage_full ? "FULL" : "CHOICE");

    draw_sprite_xbm(canvas, 6, 25, sp->id, false);
    uint32_t bits = signalmon_duplicate_bits(sp->rarity);

    char opt1[24];
    char opt2[28];
    snprintf(opt1, sizeof(opt1), state->pending_storage_full ? "Full (200)" : "Keep copy");
    snprintf(opt2, sizeof(opt2), "Bits (+%uB)", (unsigned)bits);

    const char* opts[2] = {opt1, opt2};
    for(uint8_t i = 0; i < 2; i++) {
        int y = 20 + i * 19;
        if(state->dup_cursor == i) {
            canvas_draw_rbox(canvas, 36, y, 88, 15, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 42, y + 10, opts[i]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_rframe(canvas, 36, y, 88, 15, 2);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 42, y + 10, opts[i]);
        }
    }
    draw_footer(canvas, "", "");
}

/* 8. Collection screen */
static void render_collection(Canvas* canvas, const SignalmonState* state) {
    char title[24];
    snprintf(
        title,
        sizeof(title),
        "COL: %u/%u",
        (unsigned)state->save.creature_count,
        SIGNALMON_MAX_CREATURES);
    draw_header(canvas, title, signalmon_filter_name(state->col_filter));

    if(state->col_view_count == 0) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignBottom, "No matches");
        draw_footer(canvas, "L/R: Filter", "Back: Menu");
        return;
    }

    uint16_t visible = 3;
    uint16_t start = state->col_scroll;
    for(uint16_t row = 0; row < visible && (start + row) < state->col_view_count; row++) {
        uint16_t list_i = start + row;
        uint16_t idx = state->col_view_indices[list_i];
        const SignalmonInstance* inst = &state->save.creatures[idx];
        const SignalmonSpecies* sp = signalmon_species_get(inst->species_id);
        int y = 13 + row * 16;
        bool sel = (list_i == state->col_cursor);

        if(sel) {
            canvas_draw_rbox(canvas, 2, y, 124, 15, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        draw_icon_xbm(canvas, 4, y + 1, sp->id);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 20, y + 10, signalmon_instance_display_name(inst));

        /* Clear symbols & spaced rarity/level instead of cryptic RL2*T */
        char meta[16];
        snprintf(
            meta,
            sizeof(meta),
            "%s L%u",
            signalmon_rarity_short(sp->rarity),
            (unsigned)inst->level);
        canvas_draw_str_aligned(canvas, 123, y + 10, AlignRight, AlignBottom, meta);

        int icon_x = 123 - (int)strlen(meta) * 6 - 8;
        uint8_t tslot = signalmon_find_team_slot(state, idx);
        if(tslot != SIGNALMON_NO_SLOT) {
            draw_team_icon(canvas, icon_x, y + 5);
            icon_x -= 8;
        }
        if(inst->is_favorite) {
            draw_star_icon(canvas, icon_x, y + 5);
        }

        if(sel) canvas_set_color(canvas, ColorBlack);
    }

    draw_footer(canvas, "", "");
}

/* 9. Creature Detail screen (4 readable tabs: INFO, STATS, FORMS, ACTS) */
static void render_detail(Canvas* canvas, const SignalmonState* state) {
    if(state->detail_idx >= state->save.creature_count) {
        draw_header(canvas, "DETAILS", "EMPTY");
        draw_footer(canvas, "", "");
        return;
    }
    const SignalmonInstance* inst = &state->save.creatures[state->detail_idx];
    const SignalmonSpecies* sp = signalmon_species_get(inst->species_id);
    const char* tab_names[4] = {"INFO", "STATS", "FORMS", "ACTS"};
    draw_header(canvas, signalmon_instance_display_name(inst), tab_names[state->detail_tab]);

    if(state->detail_tab == SignalmonDetailTabInfo) {
        /* Larger 34x34 sprite showcase (y=13..46) with generous breathing gap before desc at y=60 */
        canvas_draw_rframe(canvas, 4, 13, 34, 34, 3);
        draw_sprite_form_xbm(canvas, 9, 18, sp->id, inst->active_form, false);
        canvas_set_font(canvas, FontSecondary);
        char line1[28], line2[28];
        snprintf(line1, sizeof(line1), "#%03u %s", (unsigned)(sp->id + 1), sp->name);
        snprintf(
            line2,
            sizeof(line2),
            "%s . %s . L%u",
            signalmon_category_short(sp->category),
            signalmon_rarity_short(sp->rarity),
            (unsigned)inst->level);
        uint8_t ts = signalmon_find_team_slot(state, state->detail_idx);
        canvas_draw_str(canvas, 43, 22, line1);
        canvas_draw_str(canvas, 43, 33, line2);
        int bx = 43;
        if(inst->is_favorite) {
            draw_star_icon(canvas, bx, 39);
            canvas_draw_str(canvas, bx + 7, 44, "Fav");
            bx += 29;
        }
        if(ts != SIGNALMON_NO_SLOT) {
            draw_team_icon(canvas, bx, 39);
            canvas_draw_str(canvas, bx + 7, 44, "Team");
        }
        canvas_draw_line(canvas, 4, 50, 123, 50);
        canvas_draw_str(canvas, 4, 60, sp->desc);
        draw_footer(canvas, "", "");
        return;
    }

    if(state->detail_tab == SignalmonDetailTabStats) {
        canvas_set_font(canvas, FontSecondary);
        char lv_line[24];
        if(inst->level >= SIGNALMON_MAX_LEVEL) {
            snprintf(lv_line, sizeof(lv_line), "Lv %u MAX", (unsigned)inst->level);
            canvas_draw_str(canvas, 4, 21, lv_line);
            canvas_draw_str_aligned(canvas, 124, 21, AlignRight, AlignBottom, "MAX LEVEL");
        } else {
            uint32_t need = signalmon_xp_for_next_level(inst->level);
            snprintf(
                lv_line, sizeof(lv_line), "Lv %u/%u", (unsigned)inst->level, SIGNALMON_MAX_LEVEL);
            canvas_draw_str(canvas, 4, 21, lv_line);
            char xp_txt[20];
            snprintf(xp_txt, sizeof(xp_txt), "XP %u/%u", (unsigned)inst->xp, (unsigned)need);
            canvas_draw_str_aligned(canvas, 124, 21, AlignRight, AlignBottom, xp_txt);
        }

        /* XP progress bar */
        canvas_draw_frame(canvas, 4, 23, 120, 4);
        if(inst->level >= SIGNALMON_MAX_LEVEL) {
            canvas_draw_box(canvas, 5, 24, 118, 2);
        } else {
            uint32_t need = signalmon_xp_for_next_level(inst->level);
            int xpw = (need > 0) ? (int)(inst->xp * 118U / need) : 0;
            if(xpw > 118) xpw = 118;
            if(xpw > 0) canvas_draw_box(canvas, 5, 24, (size_t)xpw, 2);
        }

        const char* labels[4] = {"HP", "ATK", "DEF", "SPD"};
        uint16_t vals[4] = {inst->hp, inst->atk, inst->def, inst->spd};
        for(uint8_t i = 0; i < 4; i++) {
            int y = 34 + i * 9;
            canvas_draw_str(canvas, 4, y, labels[i]);
            char vbuf[8];
            snprintf(vbuf, sizeof(vbuf), "%u", (unsigned)vals[i]);
            canvas_draw_str_aligned(canvas, 124, y, AlignRight, AlignBottom, vbuf);
            canvas_draw_frame(canvas, 28, y - 6, 74, 5);
            int w = (int)(vals[i] * 70U / 150U);
            if(w > 70) w = 70;
            if(w > 0) canvas_draw_box(canvas, 30, y - 4, (size_t)w, 1);
        }
        draw_footer(canvas, "", "");
        return;
    }

    if(state->detail_tab == SignalmonDetailTabForms) {
        uint8_t mask = inst->unlocked_forms_mask | signalmon_forms_mask_for_level(inst->level);
        uint8_t sel_f =
            (state->detail_form_cursor < SIGNALMON_FORM_COUNT) ? state->detail_form_cursor : 0;
        bool sel_unlocked = (mask & (1U << sel_f)) != 0;

        /* Left live sprite preview of selected form */
        canvas_draw_rframe(canvas, 4, 15, 34, 34, 3);
        draw_sprite_form_xbm(canvas, 9, 20, sp->id, sel_f, !sel_unlocked);
        canvas_set_font(canvas, FontSecondary);
        char req_txt[16];
        snprintf(req_txt, sizeof(req_txt), "Lv %u+", (unsigned)signalmon_form_unlock_level(sel_f));
        canvas_draw_str_aligned(canvas, 21, 59, AlignCenter, AlignBottom, req_txt);

        /* Right form selector list */
        for(uint8_t f = 0; f < SIGNALMON_FORM_COUNT; f++) {
            int y = 15 + f * 15;
            bool unlocked = (mask & (1U << f)) != 0;
            bool active = (inst->active_form == f);
            bool sel = (sel_f == f);
            const char* tag = active ? "ON" : (unlocked ? "OK" : "--");

            if(sel) {
                canvas_draw_rbox(canvas, 42, y, 83, 13, 2);
                canvas_set_color(canvas, ColorWhite);
            } else {
                canvas_draw_rframe(canvas, 42, y, 83, 13, 2);
            }
            canvas_draw_str(canvas, 46, y + 9, signalmon_form_name(f));
            canvas_draw_str_aligned(canvas, 121, y + 9, AlignRight, AlignBottom, tag);
            if(sel) canvas_set_color(canvas, ColorBlack);
        }
        draw_footer(canvas, "", "");
        return;
    }

    /* ACTIONS tab (6 scrollable items) */
    uint8_t ts = signalmon_find_team_slot(state, state->detail_idx);
    const char* acts[6] = {
        "Upgrade",
        (ts != SIGNALMON_NO_SLOT) ? "Remove Team" : "Add to Team",
        inst->is_favorite ? "Unfavorite" : "Favorite",
        "Rename",
        "Convert Bits",
        "Release",
    };
    uint8_t start = (state->detail_action_cursor >= 4) ? (state->detail_action_cursor - 3) : 0;
    for(uint8_t row = 0; row < 4 && (start + row) < 6; row++) {
        uint8_t ai = start + row;
        int y = 14 + row * 12;
        if(ai == state->detail_action_cursor) {
            canvas_draw_rbox(canvas, 4, y, 120, 11, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 9, y + 8, acts[ai]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 9, y + 8, acts[ai]);
        }
    }
    draw_footer(canvas, "", "");
}

/* 9b. Upgrade screen (select item, preview level/XP/forms, feed anim, result) */
static void render_upgrade(Canvas* canvas, const SignalmonState* state) {
    if(state->detail_idx >= state->save.creature_count) {
        draw_header(canvas, "UPGRADE", "EMPTY");
        return;
    }
    const SignalmonInstance* inst = &state->save.creatures[state->detail_idx];
    const SignalmonSpecies* sp = signalmon_species_get(inst->species_id);

    if(state->upgrade_stage == SignalmonUpgradeStageAnim) {
        draw_header(canvas, "UPGRADING", signalmon_instance_display_name(inst));
        int bounce = (state->anim_tick % 2U == 0) ? 0 : -3;
        draw_sprite_form_xbm(canvas, 52, 22 + bounce, sp->id, inst->active_form, false);
        draw_sparkles(canvas, 64, 34, state->anim_tick, 6);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas,
            64,
            59,
            AlignCenter,
            AlignBottom,
            signalmon_item_get((SignalmonItemId)state->upgrade_used_item)->name);
        return;
    }

    if(state->upgrade_stage == SignalmonUpgradeStageResult) {
        draw_header(canvas, "UPGRADED!", signalmon_instance_display_name(inst));
        draw_sprite_form_xbm(canvas, 6, 18, sp->id, inst->active_form, false);
        canvas_set_font(canvas, FontSecondary);
        char lv_txt[24];
        if(state->upgrade_levels_gained > 0) {
            snprintf(
                lv_txt,
                sizeof(lv_txt),
                "Lv %u -> Lv %u!",
                (unsigned)state->upgrade_old_level,
                (unsigned)state->upgrade_new_level);
        } else {
            snprintf(lv_txt, sizeof(lv_txt), "XP added! (Lv %u)", (unsigned)inst->level);
        }
        canvas_draw_str(canvas, 36, 24, lv_txt);
        if(state->upgrade_levels_gained > 0) {
            char g1[24], g2[24];
            snprintf(
                g1,
                sizeof(g1),
                "HP+%u  AT+%u",
                (unsigned)state->upgrade_hp_gain,
                (unsigned)state->upgrade_atk_gain);
            snprintf(
                g2,
                sizeof(g2),
                "DF+%u  SP+%u",
                (unsigned)state->upgrade_def_gain,
                (unsigned)state->upgrade_spd_gain);
            canvas_draw_str(canvas, 36, 35, g1);
            canvas_draw_str(canvas, 36, 45, g2);
        } else {
            uint32_t need = signalmon_xp_for_next_level(inst->level);
            char xp_txt[24];
            snprintf(xp_txt, sizeof(xp_txt), "XP %u/%u", (unsigned)inst->xp, (unsigned)need);
            canvas_draw_str(canvas, 36, 36, xp_txt);
        }
        if(state->upgrade_new_form_unlocked > 0) {
            char fm[28];
            snprintf(
                fm, sizeof(fm), "NEW: %s!", signalmon_form_name(state->upgrade_new_form_unlocked));
            canvas_draw_rbox(canvas, 12, 50, 104, 11, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str_aligned(canvas, 64, 58, AlignCenter, AlignBottom, fm);
            canvas_set_color(canvas, ColorBlack);
        }
        return;
    }

    /* Select stage */
    char lv_hdr[12];
    if(inst->level >= SIGNALMON_MAX_LEVEL) {
        snprintf(lv_hdr, sizeof(lv_hdr), "MAX LV");
    } else {
        snprintf(lv_hdr, sizeof(lv_hdr), "Lv%u", (unsigned)inst->level);
    }
    draw_header(canvas, signalmon_instance_display_name(inst), lv_hdr);

    if(inst->level >= SIGNALMON_MAX_LEVEL) {
        draw_sprite_form_xbm(canvas, 12, 22, sp->id, inst->active_form, false);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 44, 34, "MAX LEVEL");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 44, 46, "Lv 30 reached!");
        return;
    }

    if(!signalmon_has_any_upgrade_item(state)) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignBottom, "No upgrade items!");
        canvas_draw_str_aligned(canvas, 64, 39, AlignCenter, AlignBottom, "Buy some at the Shop.");
        canvas_draw_rbox(canvas, 28, 46, 72, 12, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 64, 55, AlignCenter, AlignBottom, "Go to Shop");
        canvas_set_color(canvas, ColorBlack);
        return;
    }

    uint8_t cur_item = (state->upgrade_cursor < SignalmonItemCount) ? state->upgrade_cursor : 0;
    for(uint8_t i = 0; i < SignalmonItemCount; i++) {
        const SignalmonItemDef* def = signalmon_item_get((SignalmonItemId)i);
        uint16_t qty = state->save.item_counts[i];
        int y = 13 + i * 11;
        char left[22], right[16];
        snprintf(left, sizeof(left), "%s (+%u)", def->short_name, (unsigned)def->xp);
        snprintf(right, sizeof(right), "x%u", (unsigned)qty);
        if(cur_item == i) {
            canvas_draw_rbox(canvas, 2, y, 124, 10, 1);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 6, y + 8, left);
        canvas_draw_str_aligned(canvas, 122, y + 8, AlignRight, AlignBottom, right);
        if(cur_item == i) canvas_set_color(canvas, ColorBlack);
    }

    /* Bottom preview strip */
    canvas_draw_line(canvas, 2, 47, 125, 47);
    uint8_t next_lv = inst->level;
    uint32_t next_xp = inst->xp;
    uint8_t next_mask = 0;
    signalmon_preview_upgrade(inst, (SignalmonItemId)cur_item, &next_lv, &next_xp, &next_mask);
    char prev[30];
    if(next_lv >= SIGNALMON_MAX_LEVEL) {
        snprintf(prev, sizeof(prev), "Lv%u->MAX (30)", (unsigned)inst->level);
    } else if(next_lv > inst->level) {
        uint32_t need = signalmon_xp_for_next_level(next_lv);
        snprintf(
            prev,
            sizeof(prev),
            "Lv%u->%u XP %u/%u",
            (unsigned)inst->level,
            (unsigned)next_lv,
            (unsigned)next_xp,
            (unsigned)need);
    } else {
        uint32_t need = signalmon_xp_for_next_level(inst->level);
        snprintf(
            prev,
            sizeof(prev),
            "XP %u->%u/%u",
            (unsigned)inst->xp,
            (unsigned)next_xp,
            (unsigned)need);
    }
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 59, AlignCenter, AlignBottom, prev);
}

/* 9c. Bits Shop screen */
static void render_shop(Canvas* canvas, const SignalmonState* state) {
    char bits_hdr[20];
    snprintf(bits_hdr, sizeof(bits_hdr), "%u Bits", (unsigned)state->save.signal_bits);
    draw_header(canvas, "BITS SHOP", bits_hdr);

    for(uint8_t i = 0; i < SignalmonItemCount; i++) {
        const SignalmonItemDef* def = signalmon_item_get((SignalmonItemId)i);
        uint16_t qty = state->save.item_counts[i];
        int y = 14 + i * 16;
        bool sel = (state->shop_cursor == i);
        if(sel) {
            canvas_draw_rbox(canvas, 2, y, 124, 14, 2);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_rframe(canvas, 2, y, 124, 14, 2);
        }
        canvas_set_font(canvas, FontSecondary);
        char l1[24], r1[18];
        snprintf(l1, sizeof(l1), "%s +%uXP", def->short_name, (unsigned)def->xp);
        snprintf(r1, sizeof(r1), "%uB x%u", (unsigned)def->price, (unsigned)qty);
        canvas_draw_str(canvas, 6, y + 10, l1);
        canvas_draw_str_aligned(canvas, 122, y + 10, AlignRight, AlignBottom, r1);
        if(sel) canvas_set_color(canvas, ColorBlack);
    }
    draw_footer(canvas, "", "");
}

/* 9d. Collection Goals screen (15 one-time milestones) */
static void render_goals(Canvas* canvas, const SignalmonState* state) {
    uint8_t ready = signalmon_goals_ready_count(state);
    char hdr_r[16];
    if(ready > 0) {
        snprintf(hdr_r, sizeof(hdr_r), "%u READY", (unsigned)ready);
    } else if(state->save.collector_badge) {
        snprintf(hdr_r, sizeof(hdr_r), "BADGE *");
    } else {
        snprintf(
            hdr_r,
            sizeof(hdr_r),
            "%u/%u",
            (unsigned)(state->goals_cursor + 1),
            (unsigned)SignalmonGoalCount);
    }
    draw_header(canvas, "GOALS", hdr_r);

    uint8_t start = state->goals_scroll;
    if(start + 4 > SignalmonGoalCount) start = SignalmonGoalCount - 4;
    for(uint8_t row = 0; row < 4; row++) {
        uint8_t gi = (uint8_t)(start + row);
        SignalmonGoalId g = (SignalmonGoalId)gi;
        SignalmonGoalStatus st = signalmon_goal_status(state, g);
        uint16_t cur = 0, target = 1;
        signalmon_goal_progress(state, g, &cur, &target);

        int y = 13 + row * 12;
        bool sel = (gi == state->goals_cursor);
        if(sel) {
            canvas_draw_rbox(canvas, 2, y, 124, 11, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 6, y + 8, signalmon_goal_title(g));

        char st_txt[18];
        if(st == SignalmonGoalClaimed) {
            snprintf(st_txt, sizeof(st_txt), "Done");
        } else if(st == SignalmonGoalReady) {
            snprintf(st_txt, sizeof(st_txt), "CLAIM!");
        } else {
            snprintf(st_txt, sizeof(st_txt), "%u/%u", (unsigned)cur, (unsigned)target);
        }
        canvas_draw_str_aligned(canvas, 122, y + 8, AlignRight, AlignBottom, st_txt);
        if(sel) canvas_set_color(canvas, ColorBlack);
    }
    draw_footer(canvas, "", "");
}

/* 10. Team screen (3 numbered slots) */
static void render_team(Canvas* canvas, const SignalmonState* state) {
    if(state->team_mode == 1) {
        char hdr[20];
        snprintf(hdr, sizeof(hdr), "SLOT %u ACTIONS", (unsigned)(state->team_cursor + 1));
        draw_header(canvas, hdr, "EDIT");

        static const char* const acts[5] = {
            "View Details",
            "Replace",
            "Move Up",
            "Move Down",
            "Remove",
        };
        uint8_t start = (state->team_action_cursor >= 4) ? (state->team_action_cursor - 3) : 0;
        for(uint8_t row = 0; row < 4 && (start + row) < 5; row++) {
            uint8_t ai = start + row;
            int y = 14 + row * 12;
            if(ai == state->team_action_cursor) {
                canvas_draw_rbox(canvas, 4, y, 120, 11, 2);
                canvas_set_color(canvas, ColorWhite);
                canvas_set_font(canvas, FontSecondary);
                canvas_draw_str(canvas, 9, y + 8, acts[ai]);
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_set_font(canvas, FontSecondary);
                canvas_draw_str(canvas, 9, y + 8, acts[ai]);
            }
        }
        draw_footer(canvas, "", "");
        return;
    }

    draw_header(canvas, "ACTIVE TEAM", state->team_reordering ? "MOVE" : "MAX 3");
    for(uint8_t s = 0; s < SIGNALMON_TEAM_SIZE; s++) {
        int y = 13 + s * 16;
        bool sel = (s == state->team_cursor);
        if(sel) {
            canvas_draw_rbox(canvas, 2, y, 124, 15, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        char num[4];
        snprintf(num, sizeof(num), "%u.", (unsigned)(s + 1));
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 6, y + 10, num);

        uint8_t idx = state->save.team_indices[s];
        if(idx != SIGNALMON_NO_SLOT && idx < state->save.creature_count) {
            const SignalmonInstance* inst = &state->save.creatures[idx];
            draw_icon_xbm(canvas, 18, y + 1, inst->species_id);
            canvas_draw_str(canvas, 34, y + 10, signalmon_instance_display_name(inst));
            char lv[8];
            snprintf(lv, sizeof(lv), "L%u", (unsigned)inst->level);
            canvas_draw_str_aligned(canvas, 122, y + 10, AlignRight, AlignBottom, lv);
        } else {
            canvas_draw_str(canvas, 20, y + 10, "(Empty - Add)");
        }
        if(sel) canvas_set_color(canvas, ColorBlack);
    }

    draw_footer(canvas, "", "");
}

/* 11. Signalpedia screen (List default + optional 6x2 Grid view via Hold OK) */
static void render_signalpedia(Canvas* canvas, const SignalmonState* state) {
    char title[24];
    if(state->save.collector_badge) {
        snprintf(
            title,
            sizeof(title),
            "PEDIA %u/%u*",
            signalmon_discovered_count(state),
            SIGNALMON_SPECIES_COUNT);
    } else {
        snprintf(
            title,
            sizeof(title),
            "PEDIA %u/%u",
            signalmon_discovered_count(state),
            SIGNALMON_SPECIES_COUNT);
    }

    if(state->pedia_grid_mode && !state->pedia_show_detail) {
        uint16_t pg = (uint16_t)(state->pedia_cursor / 12U) + 1;
        uint16_t max_pg = (uint16_t)((state->pedia_view_count + 11U) / 12U);
        if(max_pg == 0) max_pg = 1;
        char pg_str[16];
        snprintf(pg_str, sizeof(pg_str), "PG %u/%u", (unsigned)pg, (unsigned)max_pg);
        draw_header(canvas, title, pg_str);

        uint16_t start = (uint16_t)((state->pedia_cursor / 12U) * 12U);
        for(uint8_t slot = 0; slot < 12 && (start + slot) < state->pedia_view_count; slot++) {
            uint16_t i = (uint16_t)(start + slot);
            uint16_t sid = state->pedia_view_ids[i];
            bool seen = signalmon_is_species_discovered(state, sid);
            int col = slot % 6;
            int row = slot / 6;
            int x = 4 + col * 20;
            int y = 14 + row * 24;
            bool sel = (i == state->pedia_cursor);

            if(sel) {
                canvas_draw_rbox(canvas, x, y, 18, 22, 2);
                canvas_set_color(canvas, ColorWhite);
            } else {
                canvas_draw_rframe(canvas, x, y, 18, 22, 2);
            }
            if(seen) {
                draw_icon_xbm(canvas, x + 3, y + 5, sid);
            } else {
                canvas_set_font(canvas, FontSecondary);
                canvas_draw_str_aligned(canvas, x + 9, y + 14, AlignCenter, AlignBottom, "?");
            }
            if(sel) canvas_set_color(canvas, ColorBlack);
        }
        draw_footer(canvas, "", "");
        return;
    }

    draw_header(canvas, title, signalmon_filter_name(state->pedia_filter));

    if(state->pedia_view_count == 0) {
        draw_footer(canvas, "", "");
        return;
    }

    uint16_t sp_id = state->pedia_view_ids[state->pedia_cursor];
    const SignalmonSpecies* sp = signalmon_species_get(sp_id);
    bool found = signalmon_is_species_discovered(state, sp_id);

    if(state->pedia_show_detail) {
        /* Larger 34x34 sprite showcase (y=13..46) with generous breathing gap before desc at y=60 */
        uint8_t fmask = state->save.species_forms_mask[sp->id];
        if(found && fmask == 0) fmask = 1U;
        uint8_t highest_form = 0;
        if(found) {
            if(fmask & (1U << SignalmonFormAdvanced))
                highest_form = SignalmonFormAdvanced;
            else if(fmask & (1U << SignalmonFormUpgraded))
                highest_form = SignalmonFormUpgraded;
        }
        canvas_draw_rframe(canvas, 4, 13, 34, 34, 3);
        draw_sprite_form_xbm(canvas, 9, 18, sp->id, highest_form, !found);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 43, 22, found ? sp->name : "???");
        canvas_set_font(canvas, FontSecondary);
        char line[28];
        snprintf(
            line,
            sizeof(line),
            "#%03u %s . %s",
            (unsigned)(sp->id + 1),
            signalmon_category_short(sp->category),
            signalmon_rarity_short(sp->rarity));
        canvas_draw_str(canvas, 43, 32, line);

        /* Form unlock pills: B / U / A */
        canvas_draw_str(canvas, 43, 44, "Form:");
        for(uint8_t f = 0; f < SIGNALMON_FORM_COUNT; f++) {
            int fx = 79 + f * 15;
            bool unl = found && ((fmask & (1U << f)) != 0);
            if(unl) {
                canvas_draw_rbox(canvas, fx, 36, 12, 10, 2);
                canvas_set_color(canvas, ColorWhite);
                canvas_draw_str_aligned(
                    canvas, fx + 6, 44, AlignCenter, AlignBottom, signalmon_form_short(f));
                canvas_set_color(canvas, ColorBlack);
            } else {
                canvas_draw_rframe(canvas, fx, 36, 12, 10, 2);
                canvas_draw_str_aligned(canvas, fx + 6, 44, AlignCenter, AlignBottom, "-");
            }
        }

        canvas_draw_line(canvas, 4, 50, 123, 50);
        canvas_draw_str(canvas, 4, 60, found ? sp->desc : "Undiscovered.");
        draw_footer(canvas, "", "");
        return;
    }

    uint16_t start = state->pedia_scroll;
    for(uint8_t row = 0; row < 3 && (start + row) < state->pedia_view_count; row++) {
        uint16_t i = (uint16_t)(start + row);
        uint16_t sid = state->pedia_view_ids[i];
        const SignalmonSpecies* item = signalmon_species_get(sid);
        bool seen = signalmon_is_species_discovered(state, sid);
        int y = 13 + row * 16;
        bool sel = (i == state->pedia_cursor);
        if(sel) {
            canvas_draw_rbox(canvas, 2, y, 124, 15, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        char row_txt[28];
        snprintf(
            row_txt,
            sizeof(row_txt),
            "#%03u %s",
            (unsigned)(item->id + 1),
            seen ? item->name : "???");
        canvas_set_font(canvas, FontSecondary);
        if(seen) draw_icon_xbm(canvas, 4, y + 1, sid);
        canvas_draw_str(canvas, 20, y + 10, row_txt);
        canvas_draw_str_aligned(
            canvas, 123, y + 10, AlignRight, AlignBottom, signalmon_category_short(item->category));
        if(sel) canvas_set_color(canvas, ColorBlack);
    }

    draw_footer(canvas, "", "");
}

/* 12. Settings screen */
static void render_settings(Canvas* canvas, const SignalmonState* state) {
    draw_header(canvas, "SETTINGS", "v1.3");

    char l0[28], l1[28], l2[28];
    snprintf(
        l0, sizeof(l0), "Animations: %s", state->save.settings.animations_enabled ? "ON" : "OFF");
    snprintf(l1, sizeof(l1), "LED/Sound:  %s", state->save.settings.sound_enabled ? "ON" : "OFF");
    snprintf(l2, sizeof(l2), "Demo Mode:  %s", state->save.settings.demo_mode ? "ON" : "OFF");

    const char* items[6] = {
        l0,
        l1,
        l2,
        "Rename Trainer",
        "Show Tutorial",
        "Reset Save",
    };

    uint8_t start = (state->settings_cursor >= 4) ? (state->settings_cursor - 3) : 0;
    for(uint8_t row = 0; row < 4 && (start + row) < 6; row++) {
        uint8_t si = start + row;
        int y = 14 + row * 12;
        if(si == state->settings_cursor) {
            canvas_draw_rbox(canvas, 4, y, 120, 11, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 9, y + 8, items[si]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 9, y + 8, items[si]);
        }
    }

    draw_footer(canvas, "", "");
}

/* Shared Confirm Dialog */
static void render_confirm(Canvas* canvas, const SignalmonState* state) {
    draw_header(canvas, "CONFIRM", "");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignBottom, state->confirm_line1);
    canvas_draw_str_aligned(canvas, 64, 37, AlignCenter, AlignBottom, state->confirm_line2);

    const char* btns[2] = {"Cancel", "Confirm"};
    for(uint8_t i = 0; i < 2; i++) {
        int x = 12 + i * 56;
        if(state->confirm_cursor == i) {
            canvas_draw_rbox(canvas, x, 45, 48, 13, 2);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str_aligned(canvas, x + 24, 54, AlignCenter, AlignBottom, btns[i]);
            canvas_set_color(canvas, ColorBlack);
        } else {
            canvas_draw_rframe(canvas, x, 45, 48, 13, 2);
            canvas_draw_str_aligned(canvas, x + 24, 54, AlignCenter, AlignBottom, btns[i]);
        }
    }
    draw_footer(canvas, "", "");
}

/* Shared Message Dialog */
static void render_message(Canvas* canvas, const SignalmonState* state) {
    draw_header(canvas, state->message_title, "");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignBottom, state->message_line1);
    canvas_draw_str_aligned(canvas, 64, 39, AlignCenter, AlignBottom, state->message_line2);
    draw_footer(canvas, "", "OK: Continue");
}

void signalmon_ui_render(Canvas* canvas, const SignalmonState* state, uint32_t now_ms) {
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    switch(state->screen) {
    case SignalmonScreenTitle:
        render_title(canvas, state);
        break;
    case SignalmonScreenStarter:
        render_starter(canvas, state);
        break;
    case SignalmonScreenTutorial:
        render_tutorial(canvas, state);
        break;
    case SignalmonScreenMainMenu:
        render_main_menu(canvas, state);
        break;
    case SignalmonScreenExplore:
        render_explore(canvas, state, now_ms);
        break;
    case SignalmonScreenScan:
        render_scan(canvas, state, now_ms);
        break;
    case SignalmonScreenDiscovery:
        render_discovery(canvas, state);
        break;
    case SignalmonScreenDuplicate:
        render_duplicate(canvas, state);
        break;
    case SignalmonScreenCollection:
        render_collection(canvas, state);
        break;
    case SignalmonScreenDetail:
        render_detail(canvas, state);
        break;
    case SignalmonScreenUpgrade:
        render_upgrade(canvas, state);
        break;
    case SignalmonScreenTeam:
        render_team(canvas, state);
        break;
    case SignalmonScreenSignalpedia:
        render_signalpedia(canvas, state);
        break;
    case SignalmonScreenShop:
        render_shop(canvas, state);
        break;
    case SignalmonScreenGoals:
        render_goals(canvas, state);
        break;
    case SignalmonScreenSettings:
        render_settings(canvas, state);
        break;
    case SignalmonScreenConfirm:
        render_confirm(canvas, state);
        break;
    case SignalmonScreenMessage:
        render_message(canvas, state);
        break;
    default:
        render_main_menu(canvas, state);
        break;
    }
}
