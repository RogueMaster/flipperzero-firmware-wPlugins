#include "wiim_ui.h"
#include "wiim_icons.h"

#include <gui/elements.h>
#include <stdio.h>
#include <string.h>

/* D-pad wheel geometry (aspect-compensated ~49:46 for ST7567 LCD) */
#define WHEEL_CX       94
#define WHEEL_CY       31
#define WHEEL_OUTER_RX 32
#define WHEEL_OUTER_RY 30
#define WHEEL_INNER_RX 11
#define WHEEL_INNER_RY 10
#define WHEEL_CARD_R   8
#define WHEEL_OK_MAX_R 10

/* Left split-pane usable text width (x = 1..59, wheel starts at x = 62) */
#define LEFT_PANE_MAX_W 59u
/* Bottom-left OK-hold legend text budget (x = 9..67; >= 5 blank px clear of wheel ellipse at y = 54, x = 73) */
#define LEGEND_MAX_W    59u

/* 32-bit integer two-region midpoint ellipse rasterizer */
static void
    draw_ellipse(Canvas* canvas, int32_t x0, int32_t y0, int32_t rx, int32_t ry, bool filled) {
    if(rx <= 0 || ry <= 0) {
        canvas_draw_dot(canvas, x0, y0);
        return;
    }

    int32_t rx2 = rx * rx;
    int32_t ry2 = ry * ry;
    int32_t two_rx2 = 2 * rx2;
    int32_t two_ry2 = 2 * ry2;

    int32_t x = 0;
    int32_t y = ry;
    int32_t px = 0;
    int32_t py = two_rx2 * y;

    /* Region 1 */
    int32_t p = ry2 - (rx2 * ry) + (rx2 / 4);
    while(px < py) {
        if(filled) {
            canvas_draw_box(canvas, x0 - x, y0 - y, (size_t)(2 * x + 1), 1u);
            canvas_draw_box(canvas, x0 - x, y0 + y, (size_t)(2 * x + 1), 1u);
        } else {
            canvas_draw_dot(canvas, x0 + x, y0 + y);
            canvas_draw_dot(canvas, x0 - x, y0 + y);
            canvas_draw_dot(canvas, x0 + x, y0 - y);
            canvas_draw_dot(canvas, x0 - x, y0 - y);
        }
        x++;
        px += two_ry2;
        if(p < 0) {
            p += ry2 + px;
        } else {
            y--;
            py -= two_rx2;
            p += ry2 + px - py;
        }
    }

    /* Region 2 */
    p = ry2 * (x * x + x) + (ry2 / 4) + rx2 * (y - 1) * (y - 1) - rx2 * ry2;
    while(y >= 0) {
        if(filled) {
            canvas_draw_box(canvas, x0 - x, y0 - y, (size_t)(2 * x + 1), 1u);
            if(y != 0) {
                canvas_draw_box(canvas, x0 - x, y0 + y, (size_t)(2 * x + 1), 1u);
            }
        } else {
            canvas_draw_dot(canvas, x0 + x, y0 + y);
            canvas_draw_dot(canvas, x0 - x, y0 + y);
            canvas_draw_dot(canvas, x0 + x, y0 - y);
            canvas_draw_dot(canvas, x0 - x, y0 - y);
        }
        y--;
        py -= two_rx2;
        if(p > 0) {
            p += rx2 - py;
        } else {
            x++;
            px += two_ry2;
            p += rx2 - py + px;
        }
    }
}

/* Per-pixel radial inverse sector glyph renderer (no ColorXOR artifacts) */
static void draw_sector_xbm(
    Canvas* canvas,
    int32_t cx,
    int32_t cy,
    const uint8_t* xbm,
    int32_t w,
    int32_t h,
    int32_t fill_r,
    bool is_center) {
    if(fill_r > 0) {
        canvas_set_color(canvas, ColorBlack);
        if(is_center && fill_r >= WHEEL_OK_MAX_R) {
            draw_ellipse(canvas, cx, cy, WHEEL_INNER_RX, WHEEL_INNER_RY, true);
        } else {
            draw_ellipse(canvas, cx, cy, fill_r, fill_r, true);
        }
    }

    int32_t x0 = cx - (w / 2);
    int32_t y0 = cy - (h / 2);
    int32_t stride = (w + 7) / 8;
    int32_t r_in_sq = (fill_r > 1) ? (fill_r * (fill_r - 1)) : 0;

    for(int32_t ry = 0; ry < h; ry++) {
        for(int32_t rx = 0; rx < w; rx++) {
            uint8_t byte_val = xbm[ry * stride + (rx >> 3)];
            if(((byte_val >> (rx & 7)) & 1u) != 0u) {
                int32_t px = x0 + rx;
                int32_t py = y0 + ry;
                bool invert = false;
                if(fill_r > 0) {
                    if(is_center && fill_r >= WHEEL_OK_MAX_R) {
                        invert = true;
                    } else {
                        int32_t dx = px - cx;
                        int32_t dy = py - cy;
                        if((dx * dx + dy * dy) <= r_in_sq) {
                            invert = true;
                        }
                    }
                }
                canvas_set_color(canvas, invert ? ColorWhite : ColorBlack);
                canvas_draw_dot(canvas, px, py);
            }
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

static void draw_glyph_3x5(Canvas* canvas, int32_t x, int32_t y, const uint8_t rows[5]) {
    for(int32_t row = 0; row < 5; row++) {
        uint8_t bits = rows[row];
        for(int32_t col = 0; col < 3; col++) {
            if((bits & (uint8_t)(0x04u >> col)) != 0u) {
                canvas_draw_dot(canvas, x + col, y + row);
            }
        }
    }
}

static void draw_digit_3x5(Canvas* canvas, int32_t x, int32_t y, uint8_t digit) {
    if(digit > 9u) return;
    draw_glyph_3x5(canvas, x, y, DIGITS_3X5[digit]);
}

/* 9x11 r=2 Bluetooth status pill */
static void draw_bt_pill(Canvas* canvas, int32_t x, int32_t y, bool filled) {
    canvas_set_color(canvas, ColorBlack);
    if(filled) {
        canvas_draw_rbox(canvas, x, y, 9u, 11u, 2u);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_xbm(canvas, x + 2, y + 1, XBM_BT_W, XBM_BT_H, XBM_BT_5X9);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, x, y, 9u, 11u, 2u);
        canvas_draw_xbm(canvas, x + 2, y + 1, XBM_BT_W, XBM_BT_H, XBM_BT_5X9);
    }
}

/* 22x11 anti-split numeric battery gauge (20x11 frame + 2x5 nub + 16x7 bar + 3x5 digits/power glyph) */
static void draw_battery(Canvas* canvas, int32_t x, int32_t y, uint8_t pct, uint8_t power_status) {
    if(pct > 100u) pct = 100u;

    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, x, y, 20u, 11u, 2u);
    canvas_draw_box(canvas, x + 20, y + 3, 2u, 5u);

    int32_t fill = ((int32_t)pct * 16 + 50) / 100;
    int32_t ty = y + 3;

    const uint8_t* power_glyph = NULL;
    if(power_status == WIIM_UI_POWER_CHARGING) {
        power_glyph = GLYPH_POWER_CHARGING_3X5;
    } else if(power_status == WIIM_UI_POWER_FULL) {
        power_glyph = GLYPH_POWER_FULL_3X5;
    }

    if(!power_glyph) {
        if(pct >= 10u && pct < 100u) {
            if(fill > 3 && fill < 7) {
                fill = 3;
            } else if(fill >= 7 && fill <= 10) {
                fill = 8;
            } else if(fill > 10 && fill < 13) {
                fill = 13;
            }
        }

        if(fill > 0) {
            canvas_draw_box(canvas, x + 2, y + 2, (size_t)fill, 7u);
        }

        if(pct == 100u) {
            canvas_set_color(canvas, ColorWhite);
            /* Slim 2px '1' at x+5..6 + '0' at x+8 + '0' at x+12 */
            canvas_draw_box(canvas, x + 6, ty, 1u, 5u);
            canvas_draw_dot(canvas, x + 5, ty + 1);
            draw_digit_3x5(canvas, x + 8, ty, 0u);
            draw_digit_3x5(canvas, x + 12, ty, 0u);
        } else if(pct >= 10u) {
            uint8_t tens = (uint8_t)(pct / 10u);
            uint8_t ones = (uint8_t)(pct % 10u);
            canvas_set_color(canvas, (fill >= 8) ? ColorWhite : ColorBlack);
            draw_digit_3x5(canvas, x + 6, ty, tens);
            canvas_set_color(canvas, (fill >= 13) ? ColorWhite : ColorBlack);
            draw_digit_3x5(canvas, x + 11, ty, ones);
        } else {
            /* pct < 10u always has fill <= 1, never overlapping the centered digit at x+8 */
            canvas_set_color(canvas, ColorBlack);
            draw_digit_3x5(canvas, x + 8, ty, pct);
        }
    } else {
        if(pct < 10u) {
            fill = 0;
        } else if(pct < 100u) {
            if(fill <= 2) {
                fill = 0;
            } else if(fill <= 7) {
                fill = 5;
            } else if(fill <= 12) {
                fill = 10;
            } else if(fill < 15) {
                fill = 15;
            }
        } else {
            fill = 16;
        }

        if(fill > 0) {
            canvas_draw_box(canvas, x + 2, y + 2, (size_t)fill, 7u);
        }

        canvas_set_color(canvas, (fill >= 5) ? ColorWhite : ColorBlack);
        draw_glyph_3x5(canvas, x + 3, ty, power_glyph);

        if(pct == 100u) {
            canvas_set_color(canvas, ColorWhite);
            /* Slim 2px '1' at x+7..8 + '0' at x+10 + '0' at x+14 */
            canvas_draw_box(canvas, x + 8, ty, 1u, 5u);
            canvas_draw_dot(canvas, x + 7, ty + 1);
            draw_digit_3x5(canvas, x + 10, ty, 0u);
            draw_digit_3x5(canvas, x + 14, ty, 0u);
        } else if(pct >= 10u) {
            uint8_t tens = (uint8_t)(pct / 10u);
            uint8_t ones = (uint8_t)(pct % 10u);
            canvas_set_color(canvas, (fill >= 10) ? ColorWhite : ColorBlack);
            draw_digit_3x5(canvas, x + 8, ty, tens);
            canvas_set_color(canvas, (fill >= 15) ? ColorWhite : ColorBlack);
            draw_digit_3x5(canvas, x + 13, ty, ones);
        } else {
            canvas_set_color(canvas, ColorBlack);
            draw_digit_3x5(canvas, x + 10, ty, pct);
        }
    }
    canvas_set_color(canvas, ColorBlack);
}

/* Symmetric 3-page indicator circles centered on (cx, cy), spaced 8 px center-to-center */
static void draw_page_dots(Canvas* canvas, int32_t cx, int32_t cy, WiimUiPage active) {
    uint8_t active_idx = ((uint8_t)active < (uint8_t)WiimUiPageCount) ? (uint8_t)active :
                                                                        (uint8_t)WiimUiPageMedia;
    canvas_set_color(canvas, ColorBlack);
    for(uint8_t i = 0u; i < (uint8_t)WiimUiPageCount; i++) {
        int32_t px = cx + (((int32_t)i - 1) * 8);
        if(i == active_idx) {
            canvas_draw_rbox(canvas, px - 3, cy - 3, 7u, 7u, 2u);
        } else {
            canvas_draw_rframe(canvas, px - 2, cy - 2, 5u, 5u, 1u);
        }
    }
}

/* 25x11 r=2 micro text pill (hollow or solid inverted) */
static void draw_micro_pill(Canvas* canvas, int32_t x, int32_t y, bool filled, const char* label) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);
    if(filled) {
        canvas_draw_rbox(canvas, x, y, 25u, 11u, 2u);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, x + 12, y + 8, AlignCenter, AlignBottom, label);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, x, y, 25u, 11u, 2u);
        canvas_draw_str_aligned(canvas, x + 12, y + 8, AlignCenter, AlignBottom, label);
    }
}

/* Zero-allocation width-safe string drawer with ".." ellipsis truncation */
static void
    draw_fitted_str(Canvas* canvas, int32_t x, int32_t y, uint16_t max_w, const char* str) {
    if(!str || str[0] == '\0') return;

    char buf[32];
    size_t len = strlen(str);
    if(len >= sizeof(buf)) {
        len = sizeof(buf) - 1u;
    }
    memcpy(buf, str, len);
    buf[len] = '\0';

    if(canvas_string_width(canvas, buf) <= max_w) {
        canvas_draw_str(canvas, x, y, buf);
        return;
    }

    if(len >= 2u) {
        size_t cut = len - 2u;
        while(cut > 0u) {
            buf[cut] = '.';
            buf[cut + 1u] = '.';
            buf[cut + 2u] = '\0';
            if(canvas_string_width(canvas, buf) <= max_w) {
                canvas_draw_str(canvas, x, y, buf);
                return;
            }
            cut--;
        }
    }

    memcpy(buf, str, len);
    while(len > 0u) {
        buf[len] = '\0';
        if(canvas_string_width(canvas, buf) <= max_w) {
            canvas_draw_str(canvas, x, y, buf);
            return;
        }
        len--;
    }
}

/* Shared 65x61 D-pad wheel chassis with 8 minimalist diagonal sector ticks */
static void draw_dpad_frame(Canvas* canvas) {
    canvas_set_color(canvas, ColorBlack);
    draw_ellipse(canvas, WHEEL_CX, WHEEL_CY, WHEEL_OUTER_RX, WHEEL_OUTER_RY, false);
    draw_ellipse(canvas, WHEEL_CX, WHEEL_CY, WHEEL_INNER_RX, WHEEL_INNER_RY, false);

    /* Inner ring diagonal 2px ticks */
    canvas_draw_line(canvas, WHEEL_CX - 11, WHEEL_CY - 10, WHEEL_CX - 10, WHEEL_CY - 9);
    canvas_draw_line(canvas, WHEEL_CX + 11, WHEEL_CY - 10, WHEEL_CX + 10, WHEEL_CY - 9);
    canvas_draw_line(canvas, WHEEL_CX - 11, WHEEL_CY + 10, WHEEL_CX - 10, WHEEL_CY + 9);
    canvas_draw_line(canvas, WHEEL_CX + 11, WHEEL_CY + 10, WHEEL_CX + 10, WHEEL_CY + 9);

    /* Outer ring diagonal 2px ticks */
    canvas_draw_line(canvas, WHEEL_CX - 21, WHEEL_CY - 19, WHEEL_CX - 20, WHEEL_CY - 18);
    canvas_draw_line(canvas, WHEEL_CX + 21, WHEEL_CY - 19, WHEEL_CX + 20, WHEEL_CY - 18);
    canvas_draw_line(canvas, WHEEL_CX - 21, WHEEL_CY + 19, WHEEL_CX - 20, WHEEL_CY + 18);
    canvas_draw_line(canvas, WHEEL_CX + 21, WHEEL_CY + 19, WHEEL_CX + 20, WHEEL_CY + 18);
}

/* View 0: Calm Sleeping / Deep Sleep face */
static void draw_view_sleep(Canvas* canvas, const WiimUiModel* model) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, 9, "WiiM");
    draw_page_dots(canvas, 50, 5, model->page);
    draw_bt_pill(canvas, 93, 1, model->bt_pill_filled);
    draw_battery(canvas, 104, 1, model->battery_pct, model->power_status);
    canvas_draw_line(canvas, 0, 13, 127, 13);

    canvas_draw_xbm(canvas, 59, 18, XBM_SLEEP_W, XBM_SLEEP_H, XBM_SLEEP_9X9);

    canvas_set_font(canvas, FontPrimary);
    const char* title = (model->link_state == WiimUiLinkStandby) ? "Sleeping" : "Deep Sleep";
    canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignBottom, title);

    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 64, 50, AlignCenter, AlignBottom, "Press any key to wake");
}

/* View 1: Media Remote (Asymmetric Split-Pane) */
static void draw_view_media(Canvas* canvas, const WiimUiModel* model) {
    /* Left column: Header + page dots */
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, 9, "WiiM");
    draw_page_dots(canvas, 50, 5, WiimUiPageMedia);

    /* Left column: Status badge row */
    draw_bt_pill(canvas, 1, 13, model->bt_pill_filled);
    draw_battery(canvas, 12, 13, model->battery_pct, model->power_status);
    if(model->link_state == WiimUiLinkPairingAdv) {
        draw_micro_pill(canvas, 36, 13, true, "PAIR");
    }

    /* Left column: Calm status / alert zone (y = 27..50) */
    if(model->action_queued) {
        canvas_set_font(canvas, FontPrimary);
        draw_fitted_str(canvas, 1, 36, LEFT_PANE_MAX_W, "Queued");
        canvas_set_font(canvas, FontSecondary);
        draw_fitted_str(
            canvas,
            1,
            46,
            LEFT_PANE_MAX_W,
            (model->action_text[0] != '\0') ? model->action_text : "Pending");
    } else if(model->toast_active && model->action_text[0] != '\0') {
        canvas_set_font(canvas, FontPrimary);
        if(canvas_string_width(canvas, model->action_text) > LEFT_PANE_MAX_W) {
            canvas_set_font(canvas, FontSecondary);
        }
        int32_t title_y = (model->link_state != WiimUiLinkConnected) ? 36 : 39;
        draw_fitted_str(canvas, 1, title_y, LEFT_PANE_MAX_W, model->action_text);
        if(model->link_state != WiimUiLinkConnected) {
            canvas_set_font(canvas, FontSecondary);
            draw_fitted_str(
                canvas,
                1,
                46,
                LEFT_PANE_MAX_W,
                (model->link_state == WiimUiLinkPairingAdv) ? "Use WiiM App" : "Offline");
        }
    } else {
        switch(model->link_state) {
        case WiimUiLinkConnected:
            canvas_set_font(canvas, FontPrimary);
            draw_fitted_str(canvas, 1, 39, LEFT_PANE_MAX_W, "Connected");
            break;
        case WiimUiLinkLinking:
            canvas_set_font(canvas, FontPrimary);
            draw_fitted_str(canvas, 1, 36, LEFT_PANE_MAX_W, "Connecting");
            canvas_set_font(canvas, FontSecondary);
            draw_fitted_str(canvas, 1, 46, LEFT_PANE_MAX_W, "to WiiM");
            break;
        case WiimUiLinkPairingAdv:
            canvas_set_font(canvas, FontPrimary);
            draw_fitted_str(canvas, 1, 36, LEFT_PANE_MAX_W, "Pair Mode");
            canvas_set_font(canvas, FontSecondary);
            draw_fitted_str(canvas, 1, 46, LEFT_PANE_MAX_W, "Use WiiM App");
            break;
        case WiimUiLinkReconnectAdv:
            canvas_set_font(canvas, FontPrimary);
            draw_fitted_str(canvas, 1, 36, LEFT_PANE_MAX_W, "Waiting");
            canvas_set_font(canvas, FontSecondary);
            draw_fitted_str(canvas, 1, 46, LEFT_PANE_MAX_W, "for WiiM");
            break;
        case WiimUiLinkOff:
        case WiimUiLinkUnavailable:
        default:
            canvas_set_font(canvas, FontPrimary);
            draw_fitted_str(canvas, 1, 36, LEFT_PANE_MAX_W, "Bluetooth");
            canvas_set_font(canvas, FontSecondary);
            draw_fitted_str(canvas, 1, 46, LEFT_PANE_MAX_W, "Turned Off");
            break;
        }
    }

    /* Left column: Bottom OK-hold legend (baseline y = 61, cap ink y = 54..60, centered dot cy = 57) */
    canvas_draw_disc(canvas, 4, 57, 2u);
    canvas_set_font(canvas, FontSecondary);
    draw_fitted_str(canvas, 9, 61, LEGEND_MAX_W, "Hold: Presets");

    /* Right column: Interactive D-pad wheel */
    draw_dpad_frame(canvas);

    int32_t up_r = ((model->active_dirs & WiimUiDirBitUp) != 0u) ? WHEEL_CARD_R : 0;
    int32_t dn_r = ((model->active_dirs & WiimUiDirBitDown) != 0u) ? WHEEL_CARD_R : 0;
    int32_t lt_r = (int32_t)model->left_hold_radius;
    if(lt_r > WHEEL_CARD_R) lt_r = WHEEL_CARD_R;
    int32_t rt_r = (int32_t)model->right_hold_radius;
    if(rt_r > WHEEL_CARD_R) rt_r = WHEEL_CARD_R;
    int32_t ok_r = (model->ok_hold_radius > 0u) ?
                       (int32_t)model->ok_hold_radius :
                       (((model->active_dirs & WiimUiDirBitOk) != 0u) ? WHEEL_OK_MAX_R : 0);
    if(ok_r > WHEEL_OK_MAX_R) ok_r = WHEEL_OK_MAX_R;

    draw_sector_xbm(
        canvas, WHEEL_CX, WHEEL_CY - 20, XBM_VOL_UP_7X7, XBM_VOL_UP_W, XBM_VOL_UP_H, up_r, false);
    draw_sector_xbm(
        canvas, WHEEL_CX, WHEEL_CY + 20, XBM_VOL_DN_7X3, XBM_VOL_DN_W, XBM_VOL_DN_H, dn_r, false);

    if(model->left_hold_radius > 0u || model->alt_glyph == WiimUiAltMute) {
        draw_sector_xbm(
            canvas, WHEEL_CX - 21, WHEEL_CY, XBM_MUTE_9X7, XBM_MUTE_W, XBM_MUTE_H, lt_r, false);
    } else {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_xbm(
            canvas,
            (WHEEL_CX - 21) - (XBM_PREV_W / 2),
            (WHEEL_CY - 4) - (XBM_PREV_H / 2),
            XBM_PREV_W,
            XBM_PREV_H,
            XBM_PREV_9X7);
        canvas_draw_xbm(
            canvas,
            (WHEEL_CX - 21) - (XBM_MICRO_SUB_W / 2),
            (WHEEL_CY + 5) - (XBM_MICRO_SUB_H / 2),
            XBM_MICRO_SUB_W,
            XBM_MICRO_SUB_H,
            XBM_MICRO_MUTE_7X5);
    }

    if(model->right_hold_radius > 0u || model->alt_glyph == WiimUiAltSource) {
        draw_sector_xbm(
            canvas,
            WHEEL_CX + 21,
            WHEEL_CY,
            XBM_SOURCE_9X7,
            XBM_SOURCE_W,
            XBM_SOURCE_H,
            rt_r,
            false);
    } else {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_xbm(
            canvas,
            (WHEEL_CX + 21) - (XBM_NEXT_W / 2),
            (WHEEL_CY - 4) - (XBM_NEXT_H / 2),
            XBM_NEXT_W,
            XBM_NEXT_H,
            XBM_NEXT_9X7);
        canvas_draw_xbm(
            canvas,
            (WHEEL_CX + 21) - (XBM_MICRO_SUB_W / 2),
            (WHEEL_CY + 5) - (XBM_MICRO_SUB_H / 2),
            XBM_MICRO_SUB_W,
            XBM_MICRO_SUB_H,
            XBM_MICRO_SOURCE_7X5);
    }
    draw_sector_xbm(
        canvas,
        WHEEL_CX,
        WHEEL_CY,
        XBM_PLAY_PAUSE_9X7,
        XBM_PLAY_PAUSE_W,
        XBM_PLAY_PAUSE_H,
        ok_r,
        true);
}

/* View 2: Presets 1-8 (Asymmetric Split-Pane + 4x2 Mini Bank Grid) */
static void draw_view_presets(Canvas* canvas, const WiimUiModel* model) {
    /* Left column: Header + page dots */
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, 9, "WiiM");
    draw_page_dots(canvas, 50, 5, WiimUiPagePresets);

    /* Left column: Status badges + bank pill */
    draw_bt_pill(canvas, 1, 13, model->bt_pill_filled);
    draw_battery(canvas, 12, 13, model->battery_pct, model->power_status);
    draw_micro_pill(
        canvas, 36, 13, model->preset_bank_high, model->preset_bank_high ? "5-8" : "1-4");

    /* Left column: Queued / toast alert OR steady 4x2 Mini Preset Bank Grid (y = 27..48) */
    if(model->action_queued) {
        canvas_set_font(canvas, FontPrimary);
        draw_fitted_str(canvas, 1, 36, LEFT_PANE_MAX_W, "Queued");
        canvas_set_font(canvas, FontSecondary);
        draw_fitted_str(
            canvas,
            1,
            46,
            LEFT_PANE_MAX_W,
            (model->action_text[0] != '\0') ? model->action_text : "Pending");
    } else if(model->toast_active && model->action_text[0] != '\0') {
        canvas_set_font(canvas, FontPrimary);
        if(canvas_string_width(canvas, model->action_text) > LEFT_PANE_MAX_W) {
            canvas_set_font(canvas, FontSecondary);
        }
        int32_t title_y = (model->link_state != WiimUiLinkConnected) ? 36 : 39;
        draw_fitted_str(canvas, 1, title_y, LEFT_PANE_MAX_W, model->action_text);
        if(model->link_state != WiimUiLinkConnected) {
            canvas_set_font(canvas, FontSecondary);
            draw_fitted_str(
                canvas,
                1,
                46,
                LEFT_PANE_MAX_W,
                (model->link_state == WiimUiLinkPairingAdv) ? "Use WiiM App" : "Offline");
        }
    } else {
        for(uint8_t row = 0u; row < 2u; row++) {
            bool active_bank = (row == 1u) ? model->preset_bank_high : !model->preset_bank_high;
            int32_t ry = 27 + ((int32_t)row * 12);
            for(uint8_t col = 0u; col < 4u; col++) {
                int32_t cx = 1 + ((int32_t)col * 15);
                uint8_t slot = (uint8_t)(row * 4u + col + 1u);
                if(model->last_preset == slot) {
                    canvas_set_color(canvas, ColorBlack);
                    canvas_draw_rbox(canvas, cx, ry, 13u, 10u, 1u);
                    canvas_set_color(canvas, ColorWhite);
                    draw_digit_3x5(canvas, cx + 5, ry + 2, slot);
                    canvas_set_color(canvas, ColorBlack);
                } else {
                    canvas_set_color(canvas, ColorBlack);
                    if(active_bank) {
                        canvas_draw_rframe(canvas, cx, ry, 13u, 10u, 1u);
                    }
                    draw_digit_3x5(canvas, cx + 5, ry + 2, slot);
                }
            }
        }
    }

    /* Left column: Bottom OK-hold legend (baseline y = 61, cap ink y = 54..60, centered dot cy = 57) */
    canvas_draw_disc(canvas, 4, 57, 2u);
    canvas_set_font(canvas, FontSecondary);
    draw_fitted_str(canvas, 9, 61, LEGEND_MAX_W, "Hold: Media");

    /* Right column: Preset compass wheel */
    draw_dpad_frame(canvas);

    uint8_t base = model->preset_bank_high ? 4u : 0u;
    int32_t up_r = ((model->active_dirs & WiimUiDirBitUp) != 0u) ? WHEEL_CARD_R : 0;
    int32_t rt_r = ((model->active_dirs & WiimUiDirBitRight) != 0u) ? WHEEL_CARD_R : 0;
    int32_t dn_r = ((model->active_dirs & WiimUiDirBitDown) != 0u) ? WHEEL_CARD_R : 0;
    int32_t lt_r = ((model->active_dirs & WiimUiDirBitLeft) != 0u) ? WHEEL_CARD_R : 0;
    int32_t ok_r = (model->ok_hold_radius > 0u) ?
                       (int32_t)model->ok_hold_radius :
                       (((model->active_dirs & WiimUiDirBitOk) != 0u) ? WHEEL_OK_MAX_R : 0);
    if(ok_r > WHEEL_OK_MAX_R) ok_r = WHEEL_OK_MAX_R;

    draw_sector_xbm(
        canvas,
        WHEEL_CX,
        WHEEL_CY - 20,
        XBM_PRESET_NUM[base + 0u],
        XBM_PRESET_NUM_W,
        XBM_PRESET_NUM_H,
        up_r,
        false);
    draw_sector_xbm(
        canvas,
        WHEEL_CX + 21,
        WHEEL_CY,
        XBM_PRESET_NUM[base + 1u],
        XBM_PRESET_NUM_W,
        XBM_PRESET_NUM_H,
        rt_r,
        false);
    draw_sector_xbm(
        canvas,
        WHEEL_CX,
        WHEEL_CY + 20,
        XBM_PRESET_NUM[base + 2u],
        XBM_PRESET_NUM_W,
        XBM_PRESET_NUM_H,
        dn_r,
        false);
    draw_sector_xbm(
        canvas,
        WHEEL_CX - 21,
        WHEEL_CY,
        XBM_PRESET_NUM[base + 3u],
        XBM_PRESET_NUM_W,
        XBM_PRESET_NUM_H,
        lt_r,
        false);
    draw_sector_xbm(
        canvas,
        WHEEL_CX,
        WHEEL_CY,
        model->preset_bank_high ? XBM_BANK_5_8 : XBM_BANK_1_4,
        XBM_BANK_W,
        XBM_BANK_H,
        ok_r,
        true);
}

static const char* auto_sleep_value(uint8_t preset) {
    switch((WiimUiAutoSleepPreset)preset) {
    case WiimUiAutoSleep15s:
        return "<15s>";
    case WiimUiAutoSleep2m:
        return "<2m>";
    case WiimUiAutoSleep5m:
        return "<5m>";
    case WiimUiAutoSleepOff:
        return "<Off>";
    case WiimUiAutoSleep45s:
    case WiimUiAutoSleepCount:
    default:
        return "<45s>";
    }
}

static const char* sys_item_value(const WiimUiModel* model, WiimUiSysItem item) {
    switch(item) {
    case WiimUiSysStandby:
        return "On/Off";
    case WiimUiSysBtPair:
        return "Hold 3s";
    case WiimUiSysSleepNow:
        return ">";
    case WiimUiSysAutoSleep:
        return auto_sleep_value(model->auto_sleep_preset);
    case WiimUiSysUnpair:
        return model->is_bonded ? "Paired" : "None";
    case WiimUiSysCount:
    default:
        return "";
    }
}

/* View 3: System & Settings (Full-Width Header + 3-Row Scrollable List + Footer) */
static void draw_view_system(Canvas* canvas, const WiimUiModel* model) {
    static const uint8_t* const sys_icons[WiimUiSysCount] = {
        XBM_SYS_POWER_7X7,
        XBM_SYS_BT_7X7,
        XBM_SYS_MOON_7X7,
        XBM_SYS_TIMER_7X7,
        XBM_SYS_TRASH_7X7,
    };
    static const char* const sys_labels[WiimUiSysCount] = {
        "WiiM Power",
        "BT Audio Pair",
        "Sleep Now",
        "Auto Sleep",
        "Unpair Remote",
    };

    /* Header (y = 0..13) */
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, 9, "WiiM");
    draw_page_dots(canvas, 50, 5, WiimUiPageSystem);
    draw_bt_pill(canvas, 93, 1, model->bt_pill_filled);
    draw_battery(canvas, 104, 1, model->battery_pct, model->power_status);
    canvas_draw_line(canvas, 0, 13, 127, 13);

    /* Scrollable 3-row window (y = 15..49) */
    uint8_t cursor = model->sys_cursor;
    if(cursor >= (uint8_t)WiimUiSysCount) {
        cursor = (uint8_t)(WiimUiSysCount - 1);
    }

    uint8_t top = (cursor < 2u) ? 0u : (uint8_t)(cursor - 1u);
    uint8_t max_top = (uint8_t)(WiimUiSysCount - 3);
    if(top > max_top) {
        top = max_top;
    }

    canvas_set_font(canvas, FontSecondary);
    for(uint8_t vis = 0u; vis < 3u; vis++) {
        uint8_t idx = (uint8_t)(top + vis);
        int32_t ry = 15 + ((int32_t)vis * 12);
        bool selected = (idx == cursor);
        const char* val = sys_item_value(model, (WiimUiSysItem)idx);
        uint16_t val_w = canvas_string_width(canvas, val);
        uint16_t label_max_w = (val_w + 4u < 104u) ? (uint16_t)(104u - val_w - 4u) : 20u;

        if(selected) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_rbox(canvas, 1, ry, 121u, 11u, 2u);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }

        canvas_draw_xbm(canvas, 4, ry + 2, XBM_SYS_ICON_W, XBM_SYS_ICON_H, sys_icons[idx]);
        draw_fitted_str(canvas, 14, ry + 8, label_max_w, sys_labels[idx]);
        canvas_draw_str_aligned(canvas, 118, ry + 8, AlignRight, AlignBottom, val);
        canvas_set_color(canvas, ColorBlack);
    }

    elements_scrollbar_pos(canvas, 126, 15, 35, (size_t)cursor, (size_t)WiimUiSysCount);
    canvas_set_color(canvas, ColorBlack);

    /* Footer (y = 52..62, baseline y = 61) */
    canvas_draw_line(canvas, 0, 52, 127, 52);
    canvas_set_font(canvas, FontSecondary);
    static const char* const footer_hint = "OK / Back";
    uint16_t hint_w = canvas_string_width(canvas, footer_hint);
    uint16_t footer_left_max_w = (hint_w + 6u < 124u) ? (uint16_t)(124u - hint_w - 6u) : 40u;

    if(model->action_queued) {
        char queue_buf[WIIM_UI_ACTION_MAX_LEN + 12u];
        if(model->action_text[0] != '\0') {
            snprintf(queue_buf, sizeof(queue_buf), "Queued: %s", model->action_text);
        } else {
            snprintf(queue_buf, sizeof(queue_buf), "Queued");
        }
        draw_fitted_str(canvas, 2, 61, footer_left_max_w, queue_buf);
    } else if(model->toast_active && model->action_text[0] != '\0') {
        draw_fitted_str(canvas, 2, 61, footer_left_max_w, model->action_text);
    } else if(model->link_state == WiimUiLinkOff || model->link_state == WiimUiLinkUnavailable) {
        draw_fitted_str(canvas, 2, 61, footer_left_max_w, "BT Off");
    } else if(model->link_state == WiimUiLinkConnected) {
        draw_fitted_str(canvas, 2, 61, footer_left_max_w, "Connected");
    } else if(model->link_state == WiimUiLinkLinking) {
        draw_fitted_str(canvas, 2, 61, footer_left_max_w, "Connecting");
    } else if(model->link_state == WiimUiLinkPairingAdv) {
        draw_fitted_str(canvas, 2, 61, footer_left_max_w, "Pair Mode");
    } else if(model->is_bonded) {
        draw_fitted_str(canvas, 2, 61, footer_left_max_w, "Paired");
    } else {
        draw_fitted_str(canvas, 2, 61, footer_left_max_w, "Not Paired");
    }
    canvas_draw_str_aligned(canvas, 126, 61, AlignRight, AlignBottom, footer_hint);
}

/* Clean 13px top status bar for isolated modal dialogs */
static void draw_modal_header(Canvas* canvas, const WiimUiModel* model) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, 9, "WiiM");
    draw_bt_pill(canvas, 93, 1, model->bt_pill_filled);
    draw_battery(canvas, 104, 1, model->battery_pct, model->power_status);
    canvas_draw_line(canvas, 0, 13, 127, 13);
}

/* Modal Views (rendered cleanly on cleared canvas without background bleed) */
static void draw_modal(Canvas* canvas, const WiimUiModel* model) {
    switch(model->modal) {
    case WiimUiModalHoldProgress: {
        canvas_clear(canvas);
        draw_modal_header(canvas, model);
        elements_bold_rounded_frame(canvas, 10, 17, 107u, 41u);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 29, AlignCenter, AlignBottom, "BT Audio Pair (3s)");

        canvas_draw_rframe(canvas, 18, 34, 92u, 8u, 1u);
        uint32_t pct = (model->hold_progress_pct > 100u) ? 100u :
                                                           (uint32_t)model->hold_progress_pct;
        uint32_t fill_w = ((92u - 4u) * pct) / 100u;
        if(fill_w > 0u) {
            canvas_draw_box(canvas, 20, 36, (size_t)fill_w, 4u);
        }

        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 51, AlignCenter, AlignBottom, "Holding... Back: Stop");
        break;
    }

    case WiimUiModalConfirmUnpair: {
        canvas_clear(canvas);
        canvas_set_color(canvas, ColorBlack);
        elements_bold_rounded_frame(canvas, 4, 3, 119u, 45u);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 16, AlignCenter, AlignBottom, "Unpair Remote?");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 28, AlignCenter, AlignBottom, "Clears saved pairing.");
        canvas_draw_str_aligned(canvas, 64, 39, AlignCenter, AlignBottom, "Re-pair in WiiM Home.");
        elements_button_left(canvas, "Cancel");
        elements_button_right(canvas, "Unpair");
        canvas_set_color(canvas, ColorBlack);
        break;
    }

    case WiimUiModalResetting: {
        canvas_clear(canvas);
        draw_modal_header(canvas, model);
        elements_bold_rounded_frame(canvas, 14, 21, 99u, 32u);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignBottom, "Unpairing...");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignBottom, "Clearing pairing...");
        break;
    }

    case WiimUiModalNone:
    default:
        break;
    }
}

/* Subtle 2 px bottom exit progress bar during awake Back hold (200..1000 ms) */
static void draw_back_exit_bar(Canvas* canvas, uint8_t pct) {
    if(pct == 0u) return;
    if(pct > 100u) pct = 100u;
    uint32_t w = (128u * (uint32_t)pct) / 100u;
    if(w < 2u) w = 2u;
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 62, (size_t)w, 2u);
}

void wiim_ui_render(Canvas* canvas, const WiimUiModel* model) {
    if(!canvas || !model) return;

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    bool is_sleep_face =
        (model->link_state == WiimUiLinkStandby || model->link_state == WiimUiLinkSleeping);

    if(model->modal != WiimUiModalNone) {
        draw_modal(canvas, model);
        if(!is_sleep_face) {
            draw_back_exit_bar(canvas, model->back_hold_pct);
        }
        canvas_set_color(canvas, ColorBlack);
        return;
    }

    if(is_sleep_face) {
        draw_view_sleep(canvas, model);
    } else {
        switch(model->page) {
        case WiimUiPageMedia:
            draw_view_media(canvas, model);
            break;
        case WiimUiPagePresets:
            draw_view_presets(canvas, model);
            break;
        case WiimUiPageSystem:
            draw_view_system(canvas, model);
            break;
        case WiimUiPageCount:
        default:
            draw_view_media(canvas, model);
            break;
        }
        draw_back_exit_bar(canvas, model->back_hold_pct);
    }

    canvas_set_color(canvas, ColorBlack);
}
