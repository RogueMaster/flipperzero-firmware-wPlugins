/* Eki Log - Suica/ICOCA drawing code.
   Derived from Metroflip (https://github.com/luu176/Metroflip), GPL-3.0. */
#include <toolbox/stream/stream.h>
#include <toolbox/stream/file_stream.h>
#pragma once
#include "eki_log_icons.h"
#include <gui/gui.h>
#include <gui/view.h>
#include <storage/storage.h>
#include "suica_structs.h"
#include "suica_assets.h"

#include <lib/nfc/protocols/felica/felica.h>
#include <lib/nfc/protocols/felica/felica_poller.h>
#include <lib/bit_lib/bit_lib.h>
#include "suica_font.h"

#define SUICA_STATION_LIST_PATH     APP_ASSETS_PATH("suica/")
#define SUICA_IC_TYPE_CODE          0x31
#define SERVICE_CODE_HISTORY_IN_LE  (0x090FU)
#define SERVICE_CODE_TAPS_LOG_IN_LE (0x108FU)
#define SERVICE_CODE_OCTOPUS_IN_LE  (0x0117U)
#define BLOCK_COUNT                 1
#define HISTORY_VIEW_PAGE_NUM       4

#define TERMINAL_NULL                     0x02
#define TERMINAL_FARE_ADJUST_MACHINE      0x03
#define TERMINAL_PORTABLE                 0x04
#define TERMINAL_BUS                      0x05
#define TERMINAL_CARD_VENDING_MACHINE_1   0x07
#define TERMINAL_TICKET_VENDING_MACHINE   0x08
#define TERMINAL_QUICK_REFILL_MACHINE     0x09
#define TERMINAL_CARD_VENDING_MACHINE_2   0x12
#define TERMINAL_TICKET_MACHINE_TYPE_1    0x13
#define TERMINAL_PASMO_ISSUE_MACHINE      0x14
#define TERMINAL_COMMUTER_PASS_VENDING    0x15
#define TERMINAL_AUTO_TICKET_GATE         0x16
#define TERMINAL_SIMPLE_TICKET_GATE       0x17
#define TERMINAL_STATION_EQUIPMENT        0x18
#define TERMINAL_GREEN_WINDOW             0x19
#define TERMINAL_TICKET_OFFICE            0x1A
#define TERMINAL_MOBILE_PHONE             0x1B
#define TERMINAL_CONNECT_ADJUST_MACHINE   0x1C
#define TERMINAL_TRANSFER_ADJUST_MACHINE  0x1D
#define TERMINAL_KANSAI_DEPOSIT_MACHINE   0x1F
#define TERMINAL_WINDOW_TERMINAL_MEITETSU 0x20
#define TERMINAL_CHECKOUT_MACHINE         0x21
#define TERMINAL_KOTODEN_TICKET_GATE      0x22
#define TERMINAL_IN_CAR_SUPP_MACHINE      0x24
#define TERMINAL_SETAMARU_VENDING         0x34
#define TERMINAL_SETAMARU_IN_CAR_MACHINE  0x35
#define TERMINAL_IN_CAR_MACHINE           0x36
#define TERMINAL_VIEW_ALTTE_ATM_TYPE_1    0x46
#define TERMINAL_VIEW_ALTTE_ATM_TYPE_2    0x48
#define TERMINAL_POS                      0xC7
#define TERMINAL_VENDING_MACHINE          0xC8

#define PROCESSING_AUTO_GATE_FARE               0x01
#define PROCESSING_TOP_UP                       0x02
#define PROCESSING_TICKET_PURCHASE              0x03
#define PROCESSING_TICKET_SETTLEMENT            0x04
#define PROCESSING_OVER_TRAVEL_ADJUST           0x05
#define PROCESSING_MANNED_GATE_EXIT             0x06
#define PROCESSING_NEW_ISSUE                    0x07
#define PROCESSING_MANNED_GATE_DEDUCT           0x08
#define PROCESSING_BUS_PITAPA_FLAT              0x0D
#define PROCESSING_BUS_IRUCA_GENERAL            0x0F
#define PROCESSING_REISSUE                      0x11
#define PROCESSING_EXIT_PAYMENT                 0x13
#define PROCESSING_AUTO_TOP_UP                  0x14
#define PROCESSING_BUS_TOP_UP                   0x1F
#define PROCESSING_SPECIAL_BUS_TICKET           0x23
#define PROCESSING_MERCHANDISE_POS              0x46
#define PROCESSING_BONUS_TOP_UP                 0x48
#define PROCESSING_REGISTER_TOP_UP              0x49
#define PROCESSING_CANCEL_POS                   0x4A
#define PROCESSING_ENTRY_AND_POS                0x4B
#define PROCESSING_THIRD_PARTY_PAYMENT          0x84
#define PROCESSING_THIRD_PARTY_ADMISSION        0x85
#define PROCESSING_POS_WITH_PART_CASH           0xC6
#define PROCESSING_ENTRY_AND_POS_WITH_PART_CASH 0xCB

#define ARROW_ANIMATION_FRAME_MS 350

/* Metroflip split the plugin code in two sections; a standalone app does not need it. */
#define SUICA_SPLIT

typedef enum {
    SuicaTrainRideEntry,
    SuicaTrainRideExit,
} SuicaTrainRideType;

typedef enum {
    SuicaRedrawScreen,
} SuicaCustomEvent;

/* Draw text so it never runs past max_w pixels: shortened with "..." if needed. */
SUICA_SPLIT static void
    suica_draw_str_fit(Canvas* canvas, uint8_t x, uint8_t y, uint8_t max_w, const char* text) {
    char buf[40];
    strlcpy(buf, text, sizeof(buf));
    if(canvas_string_width(canvas, buf) > max_w) {
        size_t n = strlen(buf);
        if(n > sizeof(buf) - 4) n = sizeof(buf) - 4;
        do {
            n--;
            memcpy(buf + n, "...", 4);
        } while(n > 1 && canvas_string_width(canvas, buf) > max_w);
    }
    canvas_draw_str(canvas, x, y, buf);
}

/* Bold if it fits, else the narrower font, else shortened. */
SUICA_SPLIT static void
    suica_draw_str_fit_bold(Canvas* canvas, uint8_t x, uint8_t y, uint8_t max_w, const char* text) {
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, text) > max_w) canvas_set_font(canvas, FontSecondary);
    suica_draw_str_fit(canvas, x, y, max_w, text);
}

static bool suica_line_is_generic(const Railway* line) {
    return line->type == SuicaJRGeneric || line->type == SuicaGenericRail;
}

/* Layout "A" for lines without artwork, in a 26 px tall band starting at y:
   small filled badge (or the JR logo) + line name, station name in bold below. */
/* Eki Log: gate time (minutes after midnight) right-aligned at the end of a
   line row; returns the width it took, 0 when the time is unknown. */
static uint8_t suica_draw_gate_time(Canvas* canvas, uint8_t y, int16_t t) {
    if(t < 0) return 0;
    char b[12];
    snprintf(b, sizeof(b), "%02u:%02u", (unsigned)(t / 60) % 24u, (unsigned)(t % 60));
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 107, y, AlignRight, AlignBottom, b);
    return canvas_string_width(canvas, b) + 5;
}

SUICA_SPLIT static void suica_draw_generic_stop(
    Canvas* canvas,
    uint8_t y,
    const Railway* line,
    const Station* station,
    int16_t time) {
    uint8_t w;
    uint8_t tw = suica_draw_gate_time(canvas, y + 8, time);
    canvas_set_font(canvas, FontSecondary);
    if(line->type == SuicaJRGeneric) {
        canvas_draw_icon(canvas, 1, y - 1, &I_Suica_JRLogo);
        w = 22;
    } else {
        w = canvas_string_width(canvas, line->short_name) + 5;
        canvas_draw_rbox(canvas, 1, y, w, 10, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, 4, y + 8, line->short_name);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_set_font(canvas, FontSecondary);
    suica_draw_str_fit(canvas, w + 5, y + 8, 103 - w - tw, line->long_name);
    suica_draw_str_fit_bold(canvas, 1, y + 21, 106, furi_string_get_cstr(station->name));
}

/* Station badge for lines without artwork: company badge on top and the first
   three letters of the station name (generated rows have no numbers). */
SUICA_SPLIT static void suica_draw_generic_badge(
    Canvas* canvas,
    uint8_t cx,
    const Railway* line,
    const Station* station,
    const char* code) {
    char abbr[8] = {0};
    char top[8] = {0};
    strlcpy(top, line->short_name, sizeof(top));
    const char* dash = code ? strchr(code, '-') : NULL;
    if(code && code[0]) {
        // Eki Log: real station number, "JR-O11" -> JR / O11, "N06" -> badge / N06
        if(dash) {
            size_t n = dash - code;
            if(n >= sizeof(top)) n = sizeof(top) - 1;
            memcpy(top, code, n);
            top[n] = '\0';
            strlcpy(abbr, dash + 1, sizeof(abbr));
        } else {
            strlcpy(abbr, code, sizeof(abbr));
        }
    } else {
        const char* name = furi_string_get_cstr(station->name);
        for(size_t i = 0, n = 0; name[i] && n < 3; i++) {
            char c = name[i];
            if(c >= 'a' && c <= 'z') c -= 'a' - 'A';
            if((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) abbr[n++] = c;
        }
    }
    canvas_draw_rbox(canvas, cx - 17, 21, 34, 34, 7);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, cx - 13, 35, 26, 16);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, cx, 33, AlignCenter, AlignBottom, top);
    canvas_set_color(canvas, ColorBlack);
    if(canvas_string_width(canvas, abbr) > 24) canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, cx, 48, AlignCenter, AlignBottom, abbr);
}

SUICA_SPLIT static void suica_draw_train_page_1(
    Canvas* canvas,
    SuicaHistory history,
    SuicaHistoryViewModel* model,
    SuicaHistoryType history_type) {
    // Separator
    canvas_draw_icon(canvas, 0, 37, &I_Suica_DashLine);

    // Arrow
    uint8_t arrow_bits[4] = {0b1000, 0b0100, 0b0010, 0b0001};

    // Arrow
    if(model->animator_tick > 3) {
        // 4 steps of animation
        model->animator_tick = 0;
    }
    uint8_t current_arrow_bits = arrow_bits[model->animator_tick];
    canvas_draw_icon(
        canvas,
        110,
        19,
        (current_arrow_bits & 0b1000) ? &I_Suica_FilledArrowDown : &I_Suica_EmptyArrowDown);
    canvas_draw_icon(
        canvas,
        110,
        29,
        (current_arrow_bits & 0b0100) ? &I_Suica_FilledArrowDown : &I_Suica_EmptyArrowDown);
    canvas_draw_icon(
        canvas,
        110,
        39,
        (current_arrow_bits & 0b0010) ? &I_Suica_FilledArrowDown : &I_Suica_EmptyArrowDown);
    canvas_draw_icon(
        canvas,
        110,
        49,
        (current_arrow_bits & 0b0001) ? &I_Suica_FilledArrowDown : &I_Suica_EmptyArrowDown);

    // Entry logo
    switch(history.entry_line.type) {
    case SuicaKeikyu:
        canvas_draw_icon(canvas, 2, 11, &I_Suica_KeikyuLogo);
        break;
    case SuicaJREast:
    case SuicaJRCentral:
    case SuicaJRWest:
    case SuicaJRKyushu:
        canvas_draw_icon(canvas, 1, 12, &I_Suica_JRLogo);
        break;
    case SuicaMobile:
        canvas_draw_icon(canvas, 4, 15, &I_Suica_MobileLogo);
        break;
    case SuicaTokyoMetro:
        canvas_draw_icon(canvas, 2, 12, &I_Suica_TokyoMetroLogo);
        break;
    case SuicaToei:
        canvas_draw_icon(canvas, 4, 11, &I_Suica_ToeiLogo);
        break;
    case SuicaTWR:
        canvas_draw_icon(canvas, 0, 12, &I_Suica_TWRLogo);
        break;
    case SuicaYurikamome:
        canvas_draw_icon(canvas, 0, 12, &I_Suica_YurikamomeLogo);
        break;
    case SuicaTokyoMonorail:
        canvas_draw_icon(canvas, 0, 11, &I_Suica_TokyoMonorailLogo);
        break;
    case SuicaTokyu:
        canvas_draw_icon(canvas, 3, 11, &I_Suica_TokyuLogo);
        break;
    case SuicaOsakaMetro:
        canvas_draw_icon(canvas, 0, 11, &I_Suica_OsakaMetroLogo);
        break;
    case SuicaJRGeneric:
    case SuicaGenericRail:
        suica_draw_generic_stop(
            canvas, 12, &history.entry_line, &history.entry_station, history.in_time);
        break;
    case SuicaRailwayTypeMax:
        canvas_draw_icon(canvas, 5, 11, &I_Suica_QuestionMarkSmall);
        break;
    default:
        break;
    }

    // Entry Text
    if(history.entry_line.type == SuicaMobile) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 28, 28, "Mobile Suica");
    } else if(!suica_line_is_generic(&history.entry_line)) {
        uint8_t tw = suica_draw_gate_time(canvas, 23, history.in_time);
        suica_draw_str_fit_bold(canvas, 26, 23, 82 - tw, history.entry_line.long_name);

        canvas_set_font(canvas, FontSecondary);
        suica_draw_str_fit(canvas, 2, 34, 106, furi_string_get_cstr(history.entry_station.name));
    }

    switch(history_type) {
    case SuicaHistoryTrain:
        // Exit Train
        switch(history.exit_line.type) {
        case SuicaKeikyu:
            canvas_draw_icon(canvas, 2, 39, &I_Suica_KeikyuLogo);
            break;
        case SuicaJREast:
        case SuicaJRCentral:
        case SuicaJRWest:
        case SuicaJRKyushu:
            canvas_draw_icon(canvas, 1, 40, &I_Suica_JRLogo);
            break;
        case SuicaTokyoMetro:
            canvas_draw_icon(canvas, 2, 40, &I_Suica_TokyoMetroLogo);
            break;
        case SuicaToei:
            canvas_draw_icon(canvas, 4, 39, &I_Suica_ToeiLogo);
            break;
        case SuicaTWR:
            canvas_draw_icon(canvas, 0, 40, &I_Suica_TWRLogo);
            break;
        case SuicaYurikamome:
            canvas_draw_icon(canvas, 0, 40, &I_Suica_YurikamomeLogo);
            break;
        case SuicaTokyoMonorail:
            canvas_draw_icon(canvas, 0, 39, &I_Suica_TokyoMonorailLogo);
            break;
        case SuicaTokyu:
            canvas_draw_icon(canvas, 3, 39, &I_Suica_TokyuLogo);
            break;
        case SuicaOsakaMetro:
            canvas_draw_icon(canvas, 0, 39, &I_Suica_OsakaMetroLogo);
            break;
        case SuicaJRGeneric:
        case SuicaGenericRail:
            suica_draw_generic_stop(
                canvas, 40, &history.exit_line, &history.exit_station, history.out_time);
            break;
        case SuicaRailwayTypeMax:
            canvas_draw_icon(canvas, 5, 39, &I_Suica_QuestionMarkSmall);
            break;
        default:
            break;
        }

        // Exit Text
        if(!suica_line_is_generic(&history.exit_line)) {
            uint8_t tw = suica_draw_gate_time(canvas, 51, history.out_time);
            suica_draw_str_fit_bold(canvas, 26, 51, 82 - tw, history.exit_line.long_name);

            canvas_set_font(canvas, FontSecondary);
            suica_draw_str_fit(
                canvas, 2, 62, 106, furi_string_get_cstr(history.exit_station.name));
        }
        break;

    case SuicaHistoryHappyBirthday:
        // Birthday
        canvas_draw_icon(canvas, 5, 42, &I_Suica_CrackingEgg);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 28, 56, "Card issued");
        break;
    case SuicaHistoryTopUp:
        // Top Up
        switch(model->animator_tick) {
        case 0:
            canvas_draw_icon(canvas, 1, 39, &I_Suica_MoneyStack1);
            break;
        case 1:
            canvas_draw_icon(canvas, 1, 39, &I_Suica_MoneyStack2);
            break;
        case 2:
            canvas_draw_icon(canvas, 1, 39, &I_Suica_MoneyStack3);
            break;
        case 3:
            canvas_draw_icon(canvas, 1, 39, &I_Suica_MoneyStack4);
            break;
        default:
            break;
        }

        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 26, 55, "Top Up");
        break;
    default:
        canvas_draw_str(canvas, 5, 56, "Error: draw train incorrectly called");
        break;
    }
}

SUICA_SPLIT static void
    suica_draw_train_page_2(Canvas* canvas, SuicaHistory history, SuicaHistoryViewModel* model) {
    FuriString* buffer = furi_string_alloc();

    // Entry
    switch(history.entry_line.type) {
    case SuicaKeikyu:
        canvas_draw_disc(canvas, 24, 38, 24);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, 24, 38, 21);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_icon(canvas, 16, 24, history.entry_line.logo_icon);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.entry_station.station_number);
        canvas_draw_str(canvas, 13, 54, furi_string_get_cstr(buffer));
        break;
    case SuicaTokyoMonorail:
        canvas_draw_rbox(canvas, 8, 22, 34, 34, 7);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 12, 26, 26, 26);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 25, 35, AlignCenter, AlignBottom, history.entry_line.short_name);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.entry_station.station_number);
        canvas_draw_str(canvas, 14, 51, furi_string_get_cstr(buffer));
        break;
    case SuicaJREast:
        if(!furi_string_equal_str(history.entry_station.jr_header, "0")) {
            canvas_draw_rbox(canvas, 4, 13, 42, 51, 10);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(
                canvas,
                25,
                24,
                AlignCenter,
                AlignBottom,
                furi_string_get_cstr(history.entry_station.jr_header));
            canvas_draw_rbox(canvas, 8, 26, 34, 34, 7);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_frame(canvas, 12, 30, 26, 26);
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str_aligned(
                canvas, 25, 39, AlignCenter, AlignBottom, history.entry_line.short_name);
            canvas_set_font(canvas, FontBigNumbers);
            furi_string_printf(buffer, "%02d", history.entry_station.station_number);
            canvas_draw_str(canvas, 14, 54, furi_string_get_cstr(buffer));
        } else {
            canvas_draw_rframe(canvas, 8, 22, 34, 34, 7);
            canvas_draw_frame(canvas, 12, 26, 26, 26);
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str_aligned(
                canvas, 25, 35, AlignCenter, AlignBottom, history.entry_line.short_name);
            canvas_set_font(canvas, FontBigNumbers);
            furi_string_printf(buffer, "%02d", history.entry_station.station_number);
            canvas_draw_str(canvas, 14, 50, furi_string_get_cstr(buffer));
        }
        break;
    case SuicaJRCentral:
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 8, 23, 34, 33);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas,
            24 + history.entry_line.logo_offset[0],
            33 + history.entry_line.logo_offset[1],
            AlignCenter,
            AlignBottom,
            history.entry_line.short_name);
        canvas_draw_box(canvas, 11, 35, 28, 18);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.entry_station.station_number);
        canvas_draw_str(canvas, 14, 51, furi_string_get_cstr(buffer));
        break;
    case SuicaJRWest:
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 7, 18, 36, 36);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_custom_u8g2_font(canvas, u8g2_font_JRWest15);
        canvas_draw_str(
            canvas,
            18 + history.entry_line.logo_offset[0],
            36 + history.entry_line.logo_offset[1],
            history.entry_line.short_name);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.entry_station.station_number);
        canvas_draw_str(canvas, 14, 52, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
        break;
    case SuicaTokyoMetro:
    case SuicaToei:
        canvas_draw_disc(canvas, 24, 38, 24);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, 24, 38, 19);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontBigNumbers);
        canvas_draw_icon(
            canvas,
            17 + history.entry_line.logo_offset[0],
            22 + history.entry_line.logo_offset[1],
            history.entry_line.logo_icon);
        furi_string_printf(buffer, "%02d", history.entry_station.station_number);
        canvas_draw_str(canvas, 13, 53, furi_string_get_cstr(buffer));
        break;
    case SuicaTWR:
        canvas_draw_circle(canvas, 24, 38, 24);
        canvas_draw_circle(canvas, 24, 38, 20);
        canvas_draw_disc(canvas, 24, 38, 18);

        // supplement the circle
        canvas_draw_line(canvas, 39, 49, 35, 53);
        canvas_draw_line(canvas, 13, 23, 9, 27);
        canvas_draw_line(canvas, 39, 27, 35, 23);
        canvas_draw_line(canvas, 13, 53, 9, 49);

        canvas_set_color(canvas, ColorWhite);
        canvas_draw_icon(canvas, 21, 23, history.entry_line.logo_icon);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.entry_station.station_number);
        canvas_draw_str(canvas, 13, 53, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
        break;
    case SuicaYurikamome:
        canvas_draw_circle(canvas, 24, 38, 24);
        canvas_draw_disc(canvas, 24, 38, 21);

        canvas_set_color(canvas, ColorWhite);
        canvas_draw_icon(canvas, 20, 22, history.entry_line.logo_icon);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.entry_station.station_number);
        canvas_draw_str(canvas, 14, 53, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
        break;
    case SuicaTokyu:
        canvas_draw_rbox(canvas, 8, 21, 34, 34, 7);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 24, 33, AlignCenter, AlignBottom, history.entry_line.short_name);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.entry_station.station_number);
        canvas_draw_str(canvas, 14, 51, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
        break;
    case SuicaJRGeneric:
    case SuicaGenericRail:
        suica_draw_generic_badge(
            canvas, 25, &history.entry_line, &history.entry_station, model->ja_code[0]);
        break;
    case SuicaRailwayTypeMax:
        canvas_draw_circle(canvas, 24, 38, 24);
        canvas_draw_circle(canvas, 24, 38, 19);
        canvas_draw_icon(canvas, 14, 22, &I_Suica_QuestionMarkBig);
        break;
    default:
        break;
    }

    // Exit
    switch(history.exit_line.type) {
    case SuicaKeikyu:
        canvas_draw_disc(canvas, 103, 38, 24);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, 103, 38, 21);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_icon(canvas, 95, 24, history.exit_line.logo_icon);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.exit_station.station_number);
        canvas_draw_str(canvas, 92, 54, furi_string_get_cstr(buffer));
        break;
    case SuicaTokyoMonorail:
        canvas_draw_rbox(canvas, 85, 22, 34, 34, 7);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 89, 26, 26, 26);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 102, 35, AlignCenter, AlignBottom, history.exit_line.short_name);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.exit_station.station_number);
        canvas_draw_str(canvas, 91, 51, furi_string_get_cstr(buffer));
        break;
    case SuicaJREast:
        if(!furi_string_equal_str(history.exit_station.jr_header, "0")) {
            canvas_draw_rbox(canvas, 81, 13, 42, 51, 10);
            canvas_set_color(canvas, ColorWhite);
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(
                canvas,
                101,
                24,
                AlignCenter,
                AlignBottom,
                furi_string_get_cstr(history.exit_station.jr_header));
            canvas_draw_rbox(canvas, 85, 26, 34, 34, 7);
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_frame(canvas, 89, 30, 26, 26);
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str_aligned(
                canvas, 102, 39, AlignCenter, AlignBottom, history.exit_line.short_name);
            canvas_set_font(canvas, FontBigNumbers);
            furi_string_printf(buffer, "%02d", history.exit_station.station_number);
            canvas_draw_str(canvas, 91, 54, furi_string_get_cstr(buffer));
        } else {
            canvas_draw_rframe(canvas, 85, 22, 34, 34, 7);
            canvas_draw_frame(canvas, 89, 26, 26, 26);
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str_aligned(
                canvas, 102, 35, AlignCenter, AlignBottom, history.exit_line.short_name);
            canvas_set_font(canvas, FontBigNumbers);
            furi_string_printf(buffer, "%02d", history.exit_station.station_number);
            canvas_draw_str(canvas, 91, 50, furi_string_get_cstr(buffer));
        }
        break;
    case SuicaJRCentral:
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 86, 23, 34, 33);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas,
            102 + history.exit_line.logo_offset[0],
            33 + history.exit_line.logo_offset[1],
            AlignCenter,
            AlignBottom,
            history.exit_line.short_name);
        canvas_draw_box(canvas, 89, 35, 28, 18);
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.exit_station.station_number);
        canvas_draw_str(canvas, 92, 51, furi_string_get_cstr(buffer));
        break;
    case SuicaJRWest:
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 85, 18, 36, 36);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_custom_u8g2_font(canvas, u8g2_font_JRWest15);
        canvas_draw_str(
            canvas,
            96 + history.exit_line.logo_offset[0],
            36 + history.exit_line.logo_offset[1],
            history.exit_line.short_name);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.exit_station.station_number);
        canvas_draw_str(canvas, 92, 52, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
        break;
    case SuicaTokyoMetro:
    case SuicaToei:
        canvas_draw_disc(canvas, 103, 38, 24);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_disc(canvas, 103, 38, 19);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_icon(
            canvas,
            96 + history.exit_line.logo_offset[0],
            22 + history.exit_line.logo_offset[1],
            history.exit_line.logo_icon);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.exit_station.station_number);
        canvas_draw_str(canvas, 92, 53, furi_string_get_cstr(buffer));
        break;
    case SuicaTWR:
        canvas_draw_circle(canvas, 103, 38, 24);
        canvas_draw_circle(canvas, 103, 38, 20);
        canvas_draw_disc(canvas, 103, 38, 18);

        // supplement the circle
        canvas_draw_line(canvas, 118, 49, 114, 53);
        canvas_draw_line(canvas, 118, 27, 114, 23);
        canvas_draw_line(canvas, 92, 23, 88, 27);
        canvas_draw_line(canvas, 92, 53, 88, 49);

        canvas_set_color(canvas, ColorWhite);
        canvas_draw_icon(canvas, 100, 23, history.exit_line.logo_icon);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.exit_station.station_number);
        canvas_draw_str(canvas, 92, 53, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
        break;
    case SuicaYurikamome:
        canvas_draw_circle(canvas, 103, 38, 24);
        canvas_draw_disc(canvas, 103, 38, 21);

        canvas_set_color(canvas, ColorWhite);
        canvas_draw_icon(canvas, 99, 22, history.exit_line.logo_icon);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.exit_station.station_number);
        canvas_draw_str(canvas, 93, 53, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
        break;
    case SuicaTokyu:
        canvas_draw_rbox(canvas, 86, 21, 34, 34, 7);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas, 103, 33, AlignCenter, AlignBottom, history.exit_line.short_name);
        canvas_set_font(canvas, FontBigNumbers);
        furi_string_printf(buffer, "%02d", history.exit_station.station_number);
        canvas_draw_str(canvas, 92, 51, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
        break;
    case SuicaJRGeneric:
    case SuicaGenericRail:
        suica_draw_generic_badge(
            canvas, 102, &history.exit_line, &history.exit_station, model->ja_code[1]);
        break;
    case SuicaRailwayTypeMax:
        canvas_draw_circle(canvas, 103, 38, 24);
        canvas_draw_circle(canvas, 103, 38, 19);
        canvas_draw_icon(canvas, 93, 22, &I_Suica_QuestionMarkBig);
    default:
        break;
    }

    uint8_t arrow_bits[3] = {0b100, 0b010, 0b001};

    // Arrow
    if(model->animator_tick > 2) {
        // 4 steps of animation
        model->animator_tick = 0;
    }
    uint8_t current_arrow_bits = arrow_bits[model->animator_tick];
    canvas_draw_icon(
        canvas,
        51,
        32,
        (current_arrow_bits & 0b100) ? &I_Suica_FilledArrowRight : &I_Suica_EmptyArrowRight);
    canvas_draw_icon(
        canvas,
        59,
        32,
        (current_arrow_bits & 0b010) ? &I_Suica_FilledArrowRight : &I_Suica_EmptyArrowRight);
    canvas_draw_icon(
        canvas,
        67,
        32,
        (current_arrow_bits & 0b001) ? &I_Suica_FilledArrowRight : &I_Suica_EmptyArrowRight);

    furi_string_free(buffer);
}

SUICA_SPLIT static void
    suica_draw_birthday_page_2(Canvas* canvas, SuicaHistory history, SuicaHistoryViewModel* model) {
    UNUSED(history);
    canvas_draw_icon(canvas, 27, 14, &I_Suica_PenguinHappyBirthday);
    canvas_draw_icon(canvas, 14, 14, &I_Suica_PenguinTodaysVIP);
    canvas_draw_rframe(canvas, 12, 12, 13, 52, 2); // VIP frame
    uint8_t intertic_bits[4] = {0b11000000, 0b11110000, 0b11111111, 0b00000000};

    // Arrow
    if(model->animator_tick > 3) {
        // 4 steps of animation
        model->animator_tick = 0;
    }
    uint8_t current_intertic_bits = intertic_bits[model->animator_tick];
    canvas_draw_icon(
        canvas, 87, 30, (current_intertic_bits & 0b10000000) ? &I_Suica_BigStar : &I_Suica_Nothing);
    canvas_draw_icon(
        canvas,
        90,
        12,
        (current_intertic_bits & 0b01000000) ? &I_Suica_PlusStar : &I_Suica_Nothing);
    canvas_draw_icon(
        canvas,
        99,
        34,
        (current_intertic_bits & 0b00100000) ? &I_Suica_SmallStar : &I_Suica_Nothing);
    canvas_draw_icon(
        canvas,
        103,
        12,
        (current_intertic_bits & 0b00010000) ? &I_Suica_SmallStar : &I_Suica_Nothing);
    canvas_draw_icon(
        canvas,
        106,
        21,
        (current_intertic_bits & 0b00001000) ? &I_Suica_BigStar : &I_Suica_Nothing);
    canvas_draw_icon(
        canvas,
        109,
        43,
        (current_intertic_bits & 0b00000100) ? &I_Suica_PlusStar : &I_Suica_Nothing);
    canvas_draw_icon(
        canvas,
        117,
        28,
        (current_intertic_bits & 0b00000010) ? &I_Suica_BigStar : &I_Suica_Nothing);
    canvas_draw_icon(
        canvas,
        115,
        16,
        (current_intertic_bits & 0b00000100) ? &I_Suica_PlusStar : &I_Suica_Nothing);
}

SUICA_SPLIT static void suica_draw_vending_machine_page_1(
    Canvas* canvas,
    SuicaHistory history,
    SuicaHistoryViewModel* model) {
    FuriString* buffer = furi_string_alloc();
    // Animate Bubbles and LCD Refresh
    if(model->animator_tick > 13) {
        // 14 steps of animation
        model->animator_tick = 0;
    }
    switch(model->animator_tick) {
    case 0:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full1);
        break;
    case 1:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full2);
        break;
    case 2:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full3);
        break;
    case 3:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full4);
        break;
    case 4:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full5);
        break;
    case 5:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full6);
        break;
    case 6:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full7);
        break;
    case 7:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full8);
        break;
    case 8:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full9);
        break;
    case 9:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full10);
        break;
    case 10:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full11);
        break;
    case 11:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full12);
        break;
    case 12:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full13);
        break;
    case 13:
        canvas_draw_icon(canvas, 0, 10, &I_Suica_VendingPage2Full14);
        break;
    default:
        break;
    }

    furi_string_printf(buffer, "%d", history.balance_change);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 98, 39, AlignRight, AlignBottom, furi_string_get_cstr(buffer));
    furi_string_free(buffer);
}

SUICA_SPLIT static void suica_draw_vending_machine_page_2(
    Canvas* canvas,
    SuicaHistory history,
    SuicaHistoryViewModel* model) {
    FuriString* buffer = furi_string_alloc();

    if(model->animator_tick > 41) {
        // 6 steps of animation
        model->animator_tick = 0;
    }

    // Draw Thank You Banner
    canvas_draw_icon(
        canvas, 49 - model->animator_tick, -9 + model->animator_tick, &I_Suica_VendingThankYou);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_box(canvas, 50, 0, 128, 64);
    canvas_draw_box(canvas, 0, 0, 42, 64);

    // Clock Component
    canvas_set_color(canvas, ColorWhite); // Erase part of old frame to allow for new frame
    canvas_draw_line(canvas, 93, 9, 96, 6);
    canvas_draw_line(canvas, 59, 9, 95, 9);
    canvas_set_color(canvas, ColorBlack);
    furi_string_printf(buffer, "%02d:%02d", history.hour, history.minute);
    canvas_draw_line(canvas, 65, 21, 62, 18);
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str(canvas, 65, 19, furi_string_get_cstr(buffer));
    canvas_draw_line(canvas, 93, 21, 96, 18);
    canvas_draw_line(canvas, 66, 21, 93, 21);
    canvas_draw_line(canvas, 96, 6, 96, 17);
    canvas_draw_line(canvas, 62, 12, 62, 17);
    canvas_draw_line(canvas, 62, 12, 59, 9);

    // Vending Machine
    switch(model->animator_tick % 6) {
    case 0:
        canvas_draw_icon(canvas, 4, 12, &I_Suica_VendingMachine1);
        break;
    case 1:
        canvas_draw_icon(canvas, 4, 12, &I_Suica_VendingMachine2);
        break;
    case 2:
        canvas_draw_icon(canvas, 4, 12, &I_Suica_VendingMachine3);
        break;
    case 3:
        canvas_draw_icon(canvas, 4, 12, &I_Suica_VendingMachine4);
        break;
    case 4:
        canvas_draw_icon(canvas, 4, 12, &I_Suica_VendingMachine5);
        break;
    case 5:
        canvas_draw_icon(canvas, 4, 12, &I_Suica_VendingMachine6);
        break;
    default:
        canvas_draw_icon(canvas, 4, 12, &I_Suica_VendingMachine1);
        break;
    }

    // Machine Code
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 75, 35, "Machine");
    canvas_draw_icon(canvas, 119, 25, &I_Suica_ShopPin);
    furi_string_printf(
        buffer, "%01d:%03d:%03d", history.area_code, history.shop_code[0], history.shop_code[1]);
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str(canvas, 75, 45, furi_string_get_cstr(buffer));

    // Animate Vending Machine Flap

    switch(model->animator_tick % 7) {
    case 0:
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlapHollow);
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlap1);
        break;
    case 1:
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlapHollow);
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlap2);
        break;
    case 2:
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlapHollow);
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlap3);
        break;
    case 3:
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlapHollow);
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlap3);
        canvas_draw_icon(canvas, 59, 45, &I_Suica_VendingCan1);
        break;
    case 4:
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlapHollow);
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlap2);
        canvas_draw_icon(canvas, 74, 48, &I_Suica_VendingCan2);
        break;
    case 5:
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlapHollow);
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlap1);
        canvas_draw_icon(canvas, 89, 51, &I_Suica_VendingCan3);
        break;
    case 6:
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlapHollow);
        canvas_draw_icon(canvas, 44, 40, &I_Suica_VendingFlap1);
        canvas_draw_icon(canvas, 110, 54, &I_Suica_VendingCan4);
        break;
    default:
        break;
    }
    furi_string_free(buffer);
}

SUICA_SPLIT static void
    suica_draw_store_page_1(Canvas* canvas, SuicaHistory history, SuicaHistoryViewModel* model) {
    FuriString* buffer = furi_string_alloc();
    furi_string_printf(buffer, "%d", history.balance_change);
    canvas_draw_icon(canvas, 0, 15, &I_Suica_StoreP1Counter);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 98, 39, AlignRight, AlignBottom, furi_string_get_cstr(buffer));
    canvas_draw_icon(canvas, 59, 27, &I_Suica_StoreReceiptDashLine);
    // Animate Taxi and LCD Refresh
    if(model->animator_tick > 11) {
        // 14 steps of animation
        model->animator_tick = 0;
    }

    switch(model->animator_tick % 6) {
    case 0:
    case 1:
    case 2:
        canvas_draw_icon(canvas, 41, 18, &I_Suica_StoreReceiptFrame1);
        break;
    case 3:
    case 4:
    case 5:
        canvas_draw_icon(canvas, 41, 18, &I_Suica_StoreReceiptFrame2);
        break;
    default:
        break;
    }

    switch(model->animator_tick % 6) {
    case 0:
    case 1:
        canvas_draw_icon(canvas, 0, 24, &I_Suica_StoreLightningVertical);
        break;
    case 2:
    case 3:
        canvas_draw_icon(canvas, 3, 31, &I_Suica_StoreLightningHorizontal);
        break;
    case 4:
    case 5:
        canvas_draw_icon(canvas, 0, 24, &I_Suica_StoreLightningVertical);
        canvas_draw_icon(canvas, 3, 31, &I_Suica_StoreLightningHorizontal);
        break;
    default:
        break;
    }
    furi_string_free(buffer);
}

SUICA_SPLIT static void
    suica_draw_store_page_2(Canvas* canvas, SuicaHistory history, SuicaHistoryViewModel* model) {
    FuriString* buffer = furi_string_alloc();
    // Clock Component
    canvas_set_color(canvas, ColorWhite); // Erase part of old frame to allow for new frame
    canvas_draw_line(canvas, 93, 9, 96, 6);
    canvas_draw_line(canvas, 59, 9, 95, 9);
    canvas_set_color(canvas, ColorBlack);
    furi_string_printf(buffer, "%02d:%02d", history.hour, history.minute);
    canvas_draw_line(canvas, 65, 21, 62, 18);
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str(canvas, 65, 19, furi_string_get_cstr(buffer));
    canvas_draw_line(canvas, 93, 21, 96, 18);
    canvas_draw_line(canvas, 66, 21, 93, 21);
    canvas_draw_line(canvas, 96, 6, 96, 17);
    canvas_draw_line(canvas, 62, 12, 62, 17);
    canvas_draw_line(canvas, 62, 12, 59, 9);

    // Machine Code
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 75, 35, "Store");
    canvas_draw_icon(canvas, 104, 25, &I_Suica_ShopPin);
    furi_string_printf(
        buffer, "%01d:%03d:%03d", history.area_code, history.shop_code[0], history.shop_code[1]);
    canvas_set_font(canvas, FontKeyboard);
    canvas_draw_str(canvas, 75, 45, furi_string_get_cstr(buffer));

    // Store Frame
    canvas_draw_icon(canvas, 0, 13, &I_Suica_StoreFrame);
    // Sliding Door
    uint8_t door_position[7] = {20, 18, 14, 6, 2, 0, 0};
    if(model->animator_tick > 20) {
        // 14 steps of animation
        model->animator_tick = 0;
    }

    if(model->animator_tick < 7) {
        canvas_draw_icon(
            canvas, -1 - door_position[6 - model->animator_tick], 28, &I_Suica_StoreSlidingDoor);
    } else if(model->animator_tick < 14) {
        canvas_draw_icon(
            canvas, -1 - door_position[model->animator_tick - 7], 28, &I_Suica_StoreSlidingDoor);
    } else {
        canvas_draw_icon(canvas, -1, 28, &I_Suica_StoreSlidingDoor);
    }

    // Animate Neon and Fan
    switch(model->animator_tick % 4) {
    case 0:
    case 1:
        canvas_draw_icon(canvas, 37, 18, &I_Suica_StoreFan1);
        break;
    case 2:
    case 3:
        canvas_draw_icon(canvas, 37, 18, &I_Suica_StoreFan2);
        break;
    default:
        break;
    }
    furi_string_free(buffer);
}

SUICA_SPLIT static void
    suica_draw_top_up_page_2(Canvas* canvas, SuicaHistory history, SuicaHistoryViewModel* model) {
    FuriString* buffer = furi_string_alloc();
    furi_string_printf(buffer, "%d", history.balance_change);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 98, 40, AlignRight, AlignBottom, furi_string_get_cstr(buffer));
    furi_string_free(buffer);

    // Static last frame of the old 27-frame animation (saves ~13 KB of RAM)
    UNUSED(model);
    canvas_draw_icon(canvas, 0, 0, &I_Suica_TopUpPage2_0027);
}

SUICA_SPLIT static void
    suica_draw_balance_page(Canvas* canvas, SuicaHistory history, SuicaHistoryViewModel* model) {
    FuriString* buffer = furi_string_alloc();

    // Balance
    canvas_set_font(canvas, FontBigNumbers);
    canvas_draw_icon(canvas, 0, 48, &I_Suica_YenSign);
    canvas_draw_icon(canvas, 111, 48, &I_Suica_YenKanji);

    furi_string_printf(buffer, "%d", history.balance);
    canvas_draw_str_aligned(
        canvas, 109, 64, AlignRight, AlignBottom, furi_string_get_cstr(buffer));

    furi_string_printf(buffer, "%d", history.previous_balance);
    canvas_draw_str_aligned(
        canvas, 109, 26, AlignRight, AlignBottom, furi_string_get_cstr(buffer));

    furi_string_printf(buffer, "%d", history.balance_change);
    canvas_draw_str_aligned(
        canvas, 109, 43, AlignRight, AlignBottom, furi_string_get_cstr(buffer));

    // Separator
    canvas_draw_line(canvas, 26, 45, 128, 45);
    canvas_draw_line(canvas, 26, 46, 128, 46);

    if(history.balance_sign == SuicaBalanceAdd) {
        // Animate plus sign
        if(model->animator_tick > 3) {
            // 9 steps of animation
            model->animator_tick = 0;
        }
        switch(model->animator_tick) {
        case 0:
            canvas_draw_icon(canvas, 28, 28, &I_Suica_PlusSign1);
            break;
        case 1:
        case 3:
            canvas_draw_icon(canvas, 27, 27, &I_Suica_PlusSign2);
            break;
        case 2:
            canvas_draw_icon(canvas, 26, 26, &I_Suica_PlusSign3);
            break;
        default:
            break;
        }
    } else if(history.balance_sign == SuicaBalanceSub) {
        // Animate plus sign
        if(model->animator_tick > 12) {
            // 9 steps of animation
            model->animator_tick = 0;
        }
        switch(model->animator_tick) {
        case 0:
        case 1:
        case 2:
        case 3:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign0);
            break;
        case 4:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign1);
            break;
        case 5:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign2);
            break;
        case 6:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign3);
            break;
        case 7:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign4);
            break;
        case 8:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign5);
            break;
        case 9:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign6);
            break;
        case 10:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign7);
            break;
        case 11:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign8);
            break;
        case 12:
            canvas_draw_icon(canvas, 28, 32, &I_Suica_MinusSign9);
            break;
        default:
            break;
        }
    } else {
        canvas_draw_str(canvas, 30, 28, "=");
    }
    furi_string_free(buffer);
}

/* Bus rides have no bespoke artwork - show the decoded line/stop codes
   instead of a blank body (drawn on pages 0 and 1). */
static void suica_draw_bus_page(Canvas* canvas, SuicaHistory history) {
    canvas_draw_icon(canvas, 0, 37, &I_Suica_DashLine);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 23, "Bus Ride");
    canvas_set_font(canvas, FontSecondary);
    FuriString* buffer = furi_string_alloc();
    furi_string_printf(
        buffer, "Line: 0x%02X%02X", history.bus_line_code[0], history.bus_line_code[1]);
    canvas_draw_str(canvas, 2, 35, furi_string_get_cstr(buffer));
    furi_string_printf(buffer, "Stop: 0x%02X%02X", history.shop_code[0], history.shop_code[1]);
    canvas_draw_str(canvas, 2, 47, furi_string_get_cstr(buffer));
    furi_string_free(buffer);
}

/* Entries whose terminal code we don't decode yet - say so instead of
   rendering an empty screen under the header. */
static void suica_fmt_num(char* out, size_t len, uint32_t v) {
    char tmp[16];
    snprintf(tmp, sizeof(tmp), "%lu", (unsigned long)v);
    size_t n = strlen(tmp), o = 0;
    for(size_t i = 0; i < n && o + 1 < len; i++) {
        if(i && (n - i) % 3 == 0 && o + 2 < len) out[o++] = ',';
        out[o++] = tmp[i];
    }
    out[o] = '\0';
}

static void suica_draw_unknown_page(Canvas* canvas, SuicaHistoryViewModel* m) {
    const uint8_t* b = m->travel_history + (m->entry - 1) * 16;
    char buf[32], num[16];
    canvas_draw_icon(canvas, 4, 17, &I_Suica_UnknownIcon);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 16, 26, "Unknown entry");
    canvas_set_font(canvas, FontSecondary);
    snprintf(buf, sizeof(buf), "Type 0x%02X  Terminal 0x%02X", b[1], b[0]);
    canvas_draw_str(canvas, 4, 38, buf);
    canvas_draw_line(canvas, 4, 43, 123, 43);
    canvas_draw_str(canvas, 4, 56, "Balance");
    canvas_set_font(canvas, FontPrimary);
    suica_fmt_num(num, sizeof(num), m->history.balance);
    snprintf(buf, sizeof(buf), "%s yen", num);
    canvas_draw_str_aligned(canvas, 123, 56, AlignRight, AlignBottom, buf);
}

#define SUICA_STATS_PAGE_NUM 7

SUICA_SPLIT static void suica_draw_toast(Canvas* canvas, SuicaHistoryViewModel* model) {
    if(model->toast_ticks == 0) return;
    canvas_set_font(canvas, FontSecondary);
    uint16_t w = canvas_string_width(canvas, model->toast) + 8;
    if(w > 128) w = 128;
    uint8_t x = (128 - w) / 2;
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_rbox(canvas, x, 47, w, 15, 3);
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_rframe(canvas, x, 47, w, 15, 3);
    canvas_draw_str_aligned(canvas, 64, 55, AlignCenter, AlignCenter, model->toast);
}

/* Eki Log: one stop on the Japanese page. Row 1: number box (or company badge),
   line name in Japanese, gate time. Row 2: station name in Japanese. */
static void suica_draw_stop_ja(
    Canvas* canvas,
    SuicaHistoryViewModel* m,
    uint8_t y,
    bool exit,
    const Railway* line,
    const Station* st,
    int16_t time) {
    const char* code = m->ja_code[exit ? 1 : 0];
    const char* box = code[0] ? code : line->short_name;
    canvas_set_font(canvas, FontSecondary);
    uint8_t bw = 0;
    if(box && box[0] && strcmp(box, "0") != 0) {
        bw = canvas_string_width(canvas, box) + 5;
        canvas_draw_rbox(canvas, 1, y, bw, 11, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, 4, y + 9, box);
        canvas_set_color(canvas, ColorBlack);
        bw += 3;
    }
    uint8_t tw = suica_draw_gate_time(canvas, y + 9, time);
    uint8_t li = exit ? 2 : 0;
    int16_t room = 106 - 1 - bw - tw;
    if(m->ja_w[li] && m->ja_w[li] <= room) {
        canvas_draw_xbm(canvas, 1 + bw, y, m->ja_w[li], 12, m->ja_bmp[li]);
    } else if(room > 0) {
        canvas_set_font(canvas, FontSecondary);
        suica_draw_str_fit(canvas, 1 + bw, y + 9, room, line->long_name);
    }
    uint8_t si = exit ? 3 : 1;
    if(m->ja_w[si]) {
        canvas_draw_xbm(canvas, 1, y + 13, m->ja_w[si], 12, m->ja_bmp[si]);
    } else {
        suica_draw_str_fit_bold(canvas, 1, y + 23, 106, furi_string_get_cstr(st->name));
    }
}

SUICA_SPLIT static void suica_draw_train_page_ja(Canvas* canvas, SuicaHistoryViewModel* m) {
    canvas_draw_icon(canvas, 0, 37, &I_Suica_DashLine);
    if(m->animator_tick > 3) m->animator_tick = 0;
    for(uint8_t i = 0; i < 4; i++) {
        canvas_draw_icon(
            canvas,
            110,
            19 + i * 10,
            (m->animator_tick == i) ? &I_Suica_FilledArrowDown : &I_Suica_EmptyArrowDown);
    }
    suica_draw_stop_ja(
        canvas,
        m,
        11,
        false,
        &m->history.entry_line,
        &m->history.entry_station,
        m->history.in_time);
    suica_draw_stop_ja(
        canvas, m, 39, true, &m->history.exit_line, &m->history.exit_station, m->history.out_time);
}

static void suica_draw_fit(Canvas* c, int x, int y, const char* str, int max_w) {
    if(canvas_string_width(c, str) <= max_w) {
        canvas_draw_str(c, x, y, str);
        return;
    }
    char b[56];
    size_t n = strlen(str);
    if(n > sizeof(b) - 4) n = sizeof(b) - 4;
    while(n > 0) {
        memcpy(b, str, n);
        strcpy(b + n, "...");
        if(canvas_string_width(c, b) <= max_w) break;
        n--;
    }
    canvas_draw_str(c, x, y, b);
}

/* 3x5 pixel font for the calendar: digits and the weekday letters. */
static const uint16_t suica_mini_digits[10] =
    {0x7B6F, 0x2C97, 0x73E7, 0x72CF, 0x5BC9, 0x79CF, 0x79EF, 0x7292, 0x7BEF, 0x7BCF};
static uint16_t suica_mini_glyph(char ch) {
    if(ch >= '0' && ch <= '9') return suica_mini_digits[ch - '0'];
    switch(ch) {
    case 'M':
        return 0x5FED;
    case 'T':
        return 0x7492;
    case 'W':
        return 0x5BFD;
    case 'F':
        return 0x79A4;
    case 'S':
        return 0x79CF;
    default:
        return 0;
    }
}
/* rows top to bottom, 3 bits each (bit 2 = left), 15 bits in all */
static void suica_mini_str(Canvas* c, int x, int y, const char* str) {
    for(; *str; str++, x += 4) {
        uint16_t g = suica_mini_glyph(*str);
        for(uint8_t r = 0; r < 5; r++)
            for(uint8_t col = 0; col < 3; col++)
                if(g & (1 << (14 - r * 3 - col))) canvas_draw_dot(c, x + col, y + r);
    }
}

static uint8_t suica_days_in_month(uint8_t y, uint8_t mo) {
    static const uint8_t d[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if(mo < 1 || mo > 12) return 30;
    if(mo == 2 && (y % 4) == 0) return 29; // 2000-2099
    return d[mo - 1];
}

/* 0 = Monday */
static uint8_t suica_weekday(uint8_t y, uint8_t mo, uint8_t day) {
    static const uint8_t t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int yy = 2000 + y - (mo < 3);
    int w = (yy + yy / 4 - yy / 100 + yy / 400 + t[mo - 1] + day) % 7; // 0 = Sunday
    return (w + 6) % 7;
}

static void suica_raw_date(const uint8_t* b, uint8_t* y, uint8_t* mo, uint8_t* d) {
    *y = (b[4] & 0xFE) >> 1;
    *mo = ((b[4] & 0x01) << 3) | ((b[5] & 0xE0) >> 5);
    *d = b[5] & 0x1F;
}

static void suica_draw_calendar(Canvas* canvas, SuicaHistoryViewModel* m) {
    static const char* const months[12] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    uint8_t count[32] = {0};
    uint32_t spent[32] = {0};
    for(size_t e = 1; e <= m->size; e++) {
        uint8_t y, mo, d;
        suica_raw_date(&m->travel_history[(e - 1) * 16], &y, &mo, &d);
        if(y != m->cal_y || mo != m->cal_m || d > 31) continue;
        if(count[d] < 255) count[d]++;
        if(e < m->size) {
            const uint8_t* cur = &m->travel_history[(e - 1) * 16];
            const uint8_t* prev = &m->travel_history[e * 16];
            int32_t delta =
                (int32_t)(cur[10] | (cur[11] << 8)) - (int32_t)(prev[10] | (prev[11] << 8));
            if(delta < 0) spent[d] += (uint32_t)(-delta);
        }
    }
    char buf[32], num[16];
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontPrimary);
    snprintf(buf, sizeof(buf), "%s %u", months[(m->cal_m + 11) % 12], 2000 + m->cal_y);
    canvas_draw_str(canvas, 1, 8, buf);
    canvas_set_font(canvas, FontSecondary);
    if(count[m->cal_d]) {
        suica_fmt_num(num, sizeof(num), spent[m->cal_d]);
        snprintf(buf, sizeof(buf), "%u: x%u  %s", m->cal_d, count[m->cal_d], num);
    } else {
        snprintf(buf, sizeof(buf), "%u: -", m->cal_d);
    }
    canvas_draw_str_aligned(canvas, 127, 8, AlignRight, AlignBottom, buf);
    const char* wd = "MTWTFSS";
    for(uint8_t i = 0; i < 7; i++) {
        char one[2] = {wd[i], 0};
        suica_mini_str(canvas, 8 + i * 18, 10, one);
    }
    uint8_t first = suica_weekday(m->cal_y, m->cal_m, 1);
    uint8_t dim = suica_days_in_month(m->cal_y, m->cal_m);
    for(uint8_t d = 1; d <= dim; d++) {
        uint8_t cell = first + d - 1;
        int x = (cell % 7) * 18 + 1, y = 16 + (cell / 7) * 8;
        snprintf(buf, sizeof(buf), "%u", d);
        int tx = x + 9 - (int)strlen(buf) * 2;
        if(count[d]) {
            canvas_draw_rbox(canvas, x + 1, y, 15, 7, 1);
            canvas_set_color(canvas, ColorWhite);
            suica_mini_str(canvas, tx, y + 1, buf);
            canvas_set_color(canvas, ColorBlack);
        } else {
            suica_mini_str(canvas, tx, y + 1, buf);
        }
        if(d == m->cal_d) canvas_draw_rframe(canvas, x - 1, y - 1, 19, 9, 2);
    }
}

/* Achievements, in the order of their bits. */
static const char* const SuicaAchName[SUICA_ACH_NUM] = {
    "First ride",
    "10 rides",
    "50 rides",
    "100 rides",
    "Airport run",
    "Big fare",
    "Early bird",
    "Night owl",
    "Explorer",
    "Wanderer",
    "Line hopper",
    "Week of travel"};
static const char* const SuicaAchHint[SUICA_ACH_NUM] = {
    "1 ride",
    "10",
    "50",
    "100",
    "airport",
    "1,000+ yen",
    "before 6:00",
    "after 22:00",
    "10 stations",
    "25 stations",
    "5 lines",
    "7 days"};

static void suica_draw_collection(Canvas* canvas, SuicaHistoryViewModel* m) {
    const SuicaStats* st = &m->stats;
    char buf[32], num[16];
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_icon(canvas, 2, 1, &I_MenuTrophy_10x10);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 15, 10, "Collection");
    snprintf(buf, sizeof(buf), "%u/4", m->coll_page + 1);
    canvas_draw_str_aligned(canvas, 125, 10, AlignRight, AlignBottom, buf);
    canvas_set_color(canvas, ColorBlack);
    uint8_t got = 0;
    for(uint8_t i = 0; i < SUICA_ACH_NUM; i++)
        if(st->achievements & (1UL << i)) got++;
    if(m->coll_page == 0) {
        snprintf(buf, sizeof(buf), "%u", st->stations_seen);
        canvas_set_font(canvas, FontBigNumbers);
        canvas_draw_str(canvas, 2, 35, buf);
        int w = canvas_string_width(canvas, buf);
        canvas_set_font(canvas, FontSecondary);
        suica_fmt_num(num, sizeof(num), SUICA_TOTAL_STATIONS);
        canvas_draw_str(canvas, 6 + w, 26, "stations");
        snprintf(buf, sizeof(buf), "of %s", num);
        canvas_draw_str(canvas, 6 + w, 35, buf);
        canvas_draw_rframe(canvas, 2, 39, 124, 6, 1);
        uint8_t bw = (uint8_t)(124UL * st->stations_seen / SUICA_TOTAL_STATIONS);
        if(st->stations_seen && bw < 3) bw = 3;
        if(bw) canvas_draw_rbox(canvas, 2, 39, bw, 6, 1);
        snprintf(buf, sizeof(buf), "%u lines", st->lines_seen);
        canvas_draw_str(canvas, 2, 59, buf);
        canvas_draw_icon(canvas, 66, 51, &I_StarOn_9x9);
        snprintf(buf, sizeof(buf), "%u/%u", got, SUICA_ACH_NUM);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 78, 59, buf);
    } else {
        for(uint8_t r = 0; r < 4; r++) {
            uint8_t i = (m->coll_page - 1) * 4 + r;
            if(i >= SUICA_ACH_NUM) break;
            bool on = st->achievements & (1UL << i);
            int y = 14 + r * 12;
            canvas_draw_icon(canvas, 2, y + 1, on ? &I_StarOn_9x9 : &I_StarOff_9x9);
            canvas_set_font(canvas, on ? FontPrimary : FontSecondary);
            canvas_draw_str(canvas, 15, y + 9, SuicaAchName[i]);
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str_aligned(canvas, 126, y + 9, AlignRight, AlignBottom, SuicaAchHint[i]);
        }
    }
}

/* One stats row: small icon, label, value right-aligned in bold. */
static void suica_stats_row(Canvas* c, int y, const Icon* ic, const char* label, uint32_t v) {
    char num[16];
    int x = 2;
    if(ic) {
        canvas_draw_icon(c, 2, y - 9, ic);
        x = 17;
    }
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, x, y, label);
    canvas_set_font(c, FontPrimary);
    suica_fmt_num(num, sizeof(num), v);
    canvas_draw_str_aligned(c, 125, y, AlignRight, AlignBottom, num);
}

SUICA_SPLIT static void suica_draw_stats(Canvas* canvas, SuicaHistoryViewModel* model) {
    const SuicaStats* st = &model->stats;
    char buf[40];
    canvas_set_color(canvas, ColorBlack);
    // black title bar
    const char* titles[SUICA_STATS_PAGE_NUM] = {
        "Summary",
        "Fares",
        "Top stations",
        "Top routes",
        "Ride times",
        "Spend per day",
        "Per month"};
    canvas_draw_box(canvas, 0, 0, 128, 13);
    canvas_set_color(canvas, ColorWhite);
    canvas_draw_icon(canvas, 2, 1, &I_MenuStats_10x10);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 15, 10, titles[model->stats_page]);
    snprintf(buf, sizeof(buf), "%d/%d", model->stats_page + 1, SUICA_STATS_PAGE_NUM);
    canvas_draw_str_aligned(canvas, 125, 10, AlignRight, AlignBottom, buf);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font(canvas, FontSecondary);

    if(!st->valid) {
        canvas_draw_str(canvas, 2, 30, "No history on this card.");
    } else if(model->stats_page == 0) {
        snprintf(buf, sizeof(buf), "%u rides", st->trips);
        suica_stats_row(canvas, 25, &I_Suica_TrainIcon, buf, st->spent_train);
        snprintf(buf, sizeof(buf), "%u shops/bus", st->other_count);
        suica_stats_row(canvas, 37, &I_Suica_ShopIcon, buf, st->spent_other);
        snprintf(buf, sizeof(buf), "%u top-ups", st->topup_count);
        suica_stats_row(canvas, 49, &I_Suica_TopUpIcon, buf, st->topped_up);
        suica_stats_row(canvas, 61, NULL, "", st->balance);
        canvas_draw_icon(canvas, 0, 52, &I_Suica_CardIcon);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 19, 61, "Balance (yen)");
    } else if(model->stats_page == 1) {
        uint32_t total = st->spent_train + st->spent_other;
        snprintf(
            buf,
            sizeof(buf),
            "%02d-%02d-%02d > %02d-%02d-%02d",
            st->first_year,
            st->first_month,
            st->first_day,
            st->last_year,
            st->last_month,
            st->last_day);
        canvas_draw_str_aligned(canvas, 64, 22, AlignCenter, AlignBottom, buf);
        canvas_draw_line(canvas, 2, 23, 125, 23);
        suica_stats_row(canvas, 33, NULL, "Spent (yen)", total);
        suica_stats_row(
            canvas, 43, NULL, "Average fare", st->trips ? st->spent_train / st->trips : 0);
        suica_stats_row(canvas, 53, NULL, "Highest fare", st->fare_max);
        snprintf(buf, sizeof(buf), "Per day (%u days)", st->days);
        suica_stats_row(canvas, 63, NULL, buf, st->days ? total / st->days : 0);
    } else if(model->stats_page == 2) {
        uint8_t mx = st->top_count[0];
        if(mx == 0) {
            canvas_draw_str(canvas, 2, 30, "No known stations.");
        }
        for(uint8_t i = 0; i < SUICA_STATS_TOP_NUM && mx; i++) {
            if(st->top_count[i] == 0) break;
            int y = 22 + i * 15;
            canvas_set_font(canvas, FontSecondary);
            canvas_draw_str(canvas, 2, y, st->top_station[i]);
            canvas_set_font(canvas, FontPrimary);
            snprintf(buf, sizeof(buf), "%d", st->top_count[i]);
            canvas_draw_str_aligned(canvas, 125, y, AlignRight, AlignBottom, buf);
            canvas_draw_rframe(canvas, 2, y + 2, 124, 5, 1);
            uint8_t w = (uint8_t)(124 * st->top_count[i] / mx);
            if(w < 4) w = 4;
            canvas_draw_rbox(canvas, 2, y + 2, w, 5, 1);
        }
    } else if(model->stats_page == 3) {
        if(st->route_count[0] == 0) canvas_draw_str(canvas, 2, 30, "No complete rides yet.");
        for(uint8_t i = 0; i < SUICA_STATS_TOP_NUM && st->route_count[i]; i++) {
            int y = 22 + i * 16;
            char num[16];
            canvas_set_font(canvas, FontSecondary);
            snprintf(buf, sizeof(buf), "%s - %s", st->route_a[i], st->route_b[i]);
            suica_draw_fit(canvas, 2, y, buf, 124);
            snprintf(buf, sizeof(buf), "%u rides", st->route_count[i]);
            canvas_draw_str(canvas, 8, y + 8, buf);
            buf[0] = '\0';
            if(st->route_fare[i]) {
                suica_fmt_num(num, sizeof(num), st->route_fare[i]);
                snprintf(buf, sizeof(buf), "%s yen", num);
            }
            if(st->route_dur[i] >= 0) {
                size_t l = strlen(buf);
                snprintf(buf + l, sizeof(buf) - l, "%s%d min", l ? "  " : "", st->route_dur[i]);
            }
            canvas_draw_str_aligned(canvas, 125, y + 8, AlignRight, AlignBottom, buf);
        }
    } else if(model->stats_page == 4) {
        if(st->timed_n == 0 && st->gate_first < 0) {
            canvas_draw_str(canvas, 2, 28, "No gate times yet.");
            canvas_draw_str(canvas, 2, 40, "Read the card after a");
            canvas_draw_str(canvas, 2, 50, "ride to get its times.");
        } else {
            snprintf(buf, sizeof(buf), "%u", st->timed_n);
            canvas_draw_str(canvas, 2, 23, "Rides with times");
            canvas_set_font(canvas, FontPrimary);
            canvas_draw_str_aligned(canvas, 125, 23, AlignRight, AlignBottom, buf);
            const char* lab[4] = {"Average ride", "Longest ride", "Earliest gate", "Latest gate"};
            for(uint8_t i = 0; i < 4; i++) {
                int y = 33 + i * 10;
                canvas_set_font(canvas, FontSecondary);
                canvas_draw_str(canvas, 2, y, lab[i]);
                if(i < 2) {
                    if(st->timed_n)
                        snprintf(buf, sizeof(buf), "%u min", i ? st->dur_max : st->dur_avg);
                    else
                        strcpy(buf, "-");
                } else {
                    int16_t t = i == 2 ? st->gate_first : st->gate_last;
                    if(t >= 0)
                        snprintf(buf, sizeof(buf), "%02d:%02d", t / 60, t % 60);
                    else
                        strcpy(buf, "-");
                }
                canvas_set_font(canvas, FontPrimary);
                canvas_draw_str_aligned(canvas, 125, y, AlignRight, AlignBottom, buf);
            }
        }
    } else if(model->stats_page == 6) {
        static const char* const mon[12] = {
            "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        uint8_t n = st->month_n > 6 ? 6 : st->month_n;
        uint8_t first = st->month_n - n;
        if(n == 0) {
            canvas_draw_str(canvas, 2, 30, "No spending yet.");
        } else {
            char num[16];
            uint32_t cur = st->month_spent[st->month_n - 1];
            suica_fmt_num(num, sizeof(num), cur);
            snprintf(
                buf, sizeof(buf), "%s: %s yen", mon[st->month_key[st->month_n - 1] % 12], num);
            canvas_draw_str(canvas, 2, 22, buf);
            if(st->month_n >= 2 && st->month_spent[st->month_n - 2]) {
                uint32_t prev = st->month_spent[st->month_n - 2];
                int32_t pct = (int32_t)(((int64_t)cur - (int64_t)prev) * 100 / (int64_t)prev);
                snprintf(buf, sizeof(buf), "%+ld%%", (long)pct);
                canvas_set_font(canvas, FontPrimary);
                canvas_draw_str_aligned(canvas, 125, 22, AlignRight, AlignBottom, buf);
                canvas_set_font(canvas, FontSecondary);
            }
            uint32_t mx = 1;
            for(uint8_t i = first; i < st->month_n; i++)
                if(st->month_spent[i] > mx) mx = st->month_spent[i];
            const uint8_t top = 26, base = 54;
            uint8_t slot = 124 / n;
            if(slot > 30) slot = 30;
            uint8_t x0 = 2 + (124 - slot * n) / 2;
            canvas_draw_line(canvas, 1, base, 126, base);
            for(uint8_t i = 0; i < n; i++) {
                uint32_t v = st->month_spent[first + i];
                uint8_t h = (uint8_t)(v * (base - top) / mx);
                if(v && h == 0) h = 1;
                uint8_t x = x0 + i * slot;
                if(h) canvas_draw_box(canvas, x + 3, base - h, slot - 6, h);
                canvas_draw_str_aligned(
                    canvas,
                    x + slot / 2,
                    63,
                    AlignCenter,
                    AlignBottom,
                    mon[st->month_key[first + i] % 12]);
            }
        }
    } else {
        // Eki Log: bar chart of the spend per day (last SUICA_CHART_DAYS days used)
        uint32_t mx = 0;
        for(uint8_t i = 0; i < st->chart_n; i++)
            if(st->chart_spent[i] > mx) mx = st->chart_spent[i];
        if(st->chart_n == 0 || mx == 0) {
            canvas_draw_str(canvas, 2, 30, "No spending yet.");
        } else {
            char num[16];
            suica_fmt_num(num, sizeof(num), mx);
            snprintf(buf, sizeof(buf), "max %s", num);
            canvas_draw_str_aligned(canvas, 126, 22, AlignRight, AlignBottom, buf);
            const uint8_t top = 24, base = 53, area = 124;
            uint8_t step = area / st->chart_n;
            if(step > 14) step = 14;
            uint8_t bw = step > 2 ? step - 1 : step;
            uint8_t x0 = 2 + (area - step * st->chart_n) / 2;
            canvas_draw_line(canvas, 1, base, 126, base);
            for(uint8_t i = 0; i < st->chart_n; i++) {
                uint8_t h = (uint8_t)((st->chart_spent[i] * (base - top)) / mx);
                if(st->chart_spent[i] && h == 0) h = 1;
                if(h) canvas_draw_box(canvas, x0 + i * step, base - h, bw, h);
            }
            uint16_t k0 = st->chart_key[0], k1 = st->chart_key[st->chart_n - 1];
            snprintf(buf, sizeof(buf), "%02d-%02d", (k0 >> 5) & 0x0F, k0 & 0x1F);
            canvas_draw_str(canvas, 2, 63, buf);
            snprintf(buf, sizeof(buf), "%02d-%02d", (k1 >> 5) & 0x0F, k1 & 0x1F);
            canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, buf);
            snprintf(buf, sizeof(buf), "%d days", st->chart_n);
            canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, buf);
        }
    }
}

static void suica_history_draw_callback(Canvas* canvas, void* model) {
    canvas_set_bitmap_mode(canvas, true);
    SuicaHistoryViewModel* my_model = (SuicaHistoryViewModel*)model;
    // Eki Log: nothing to draw while no card is loaded (e.g. while leaving)
    if(!my_model->travel_history || my_model->size == 0 || !my_model->history.entry_station.name) {
        return;
    }
    if(my_model->calendar_mode) {
        suica_draw_calendar(canvas, my_model);
        return;
    }
    if(my_model->collection_mode) {
        suica_draw_collection(canvas, my_model);
        return;
    }
    if(my_model->stats_mode) {
        suica_draw_stats(canvas, my_model);
        suica_draw_toast(canvas, my_model);
        return;
    }
    FuriString* buffer = furi_string_alloc();
    // catch the case where the page and entry are not initialized

    if(my_model->entry > my_model->size || my_model->entry < 1) {
        my_model->entry = 1;
    }

    // Get previous balance if we are not at the earliest entry
    if(my_model->entry < my_model->size) {
        my_model->history.previous_balance = my_model->travel_history[(my_model->entry * 16) + 10];
        my_model->history.previous_balance |= my_model->travel_history[(my_model->entry * 16) + 11]
                                              << 8;
    } else {
        my_model->history.previous_balance = 0;
    }
    // Calculate balance change
    if(my_model->history.previous_balance < my_model->history.balance) {
        my_model->history.balance_change =
            my_model->history.balance - my_model->history.previous_balance;
        my_model->history.balance_sign = SuicaBalanceAdd;
    } else if(my_model->history.previous_balance > my_model->history.balance) {
        my_model->history.balance_change =
            my_model->history.previous_balance - my_model->history.balance;
        my_model->history.balance_sign = SuicaBalanceSub;
    } else {
        my_model->history.balance_change = 0;
        my_model->history.balance_sign = SuicaBalanceEqual;
    }

    switch((uint8_t)my_model->page) {
    case 0:
        switch(my_model->history.history_type) {
        case SuicaHistoryTrain:
            suica_draw_train_page_1(canvas, my_model->history, my_model, SuicaHistoryTrain);
            break;
        case SuicaHistoryHappyBirthday:
            suica_draw_train_page_1(
                canvas, my_model->history, my_model, SuicaHistoryHappyBirthday);
            break;
        case SuicaHistoryVendingMachine:
            suica_draw_vending_machine_page_1(canvas, my_model->history, my_model);
            break;
        case SuicaHistoryPosAndTaxi:
            suica_draw_store_page_1(canvas, my_model->history, my_model);
            break;
        case SuicaHistoryTopUp:
            suica_draw_train_page_1(canvas, my_model->history, my_model, SuicaHistoryTopUp);
            break;
        case SuicaHistoryBus:
            suica_draw_bus_page(canvas, my_model->history);
            break;
        default:
            suica_draw_unknown_page(canvas, my_model);
            break;
        }
        break;
    case 1:
        // Eki Log: Japanese page for rides; other entries repeat the first page
        if(my_model->history.history_type == SuicaHistoryTrain) {
            suica_draw_train_page_ja(canvas, my_model);
        } else {
            my_model->page = 0;
            furi_string_free(buffer);
            suica_history_draw_callback(canvas, model);
            my_model->page = 1;
            return;
        }
        break;
    case 2:
        switch(my_model->history.history_type) {
        case SuicaHistoryTrain:
            suica_draw_train_page_2(canvas, my_model->history, my_model);
            break;
        case SuicaHistoryHappyBirthday:
            suica_draw_birthday_page_2(canvas, my_model->history, my_model);
            break;
        case SuicaHistoryVendingMachine:

            suica_draw_vending_machine_page_2(canvas, my_model->history, my_model);
            break;
        case SuicaHistoryPosAndTaxi:
            suica_draw_store_page_2(canvas, my_model->history, my_model);
            break;
        case SuicaHistoryTopUp:
            suica_draw_top_up_page_2(canvas, my_model->history, my_model);
            break;
        case SuicaHistoryBus:
            suica_draw_bus_page(canvas, my_model->history);
            break;
        default:
            suica_draw_unknown_page(canvas, my_model);
            break;
        }
        break;
    case 3:
        suica_draw_balance_page(canvas, my_model->history, my_model);
        break;
    default:
        break;
    }

    // The the banner last so it is on top

    // Draw Top Left Icons
    canvas_draw_icon(canvas, 0, 0, &I_Suica_CardIcon);
    switch(my_model->history.history_type) {
    case SuicaHistoryTrain:
        canvas_draw_icon(canvas, 20, 0, &I_Suica_TrainIcon);
        break;
    case SuicaHistoryHappyBirthday:
        canvas_draw_icon(canvas, 20, 0, &I_Suica_BdayCakeIcon);
        break;
    case SuicaHistoryVendingMachine:
        canvas_draw_icon(canvas, 21, 0, &I_Suica_VendingIcon);
        break;
    case SuicaHistoryPosAndTaxi:
        canvas_draw_icon(canvas, 19, 0, &I_Suica_ShopIcon);
        break;
    case SuicaHistoryTopUp:
        canvas_draw_icon(canvas, 20, 0, &I_Suica_TopUpIcon);
        break;
    default:
        canvas_draw_icon(canvas, 22, 0, &I_Suica_UnknownIcon);
        break;
    }

    // Date
    furi_string_printf(
        buffer,
        "20%02d-%02d-%02d",
        my_model->history.year,
        my_model->history.month,
        my_model->history.day);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 37, 8, furi_string_get_cstr(buffer));
    // Frame
    canvas_draw_line(canvas, 33, 0, 33, 6);
    canvas_draw_line(canvas, 36, 9, 33, 6);
    canvas_draw_line(canvas, 92, 9, 36, 9);
    canvas_draw_line(canvas, 93, 9, 96, 6);
    canvas_draw_line(canvas, 96, 0, 96, 6);

    // Entry Num
    bool wide = my_model->entry > 99;
    if(!wide) {
        canvas_draw_box(canvas, 106, 0, 13, 9);
        furi_string_printf(buffer, "%02d", my_model->entry);
        canvas_set_font(canvas, FontKeyboard);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, 107, 8, furi_string_get_cstr(buffer));
        canvas_set_color(canvas, ColorBlack);
    }

    switch(my_model->page) {
    case 0:
        canvas_draw_icon(canvas, 100, 0, &I_Suica_EntrySlider1);
        break;
    case 1:
        canvas_draw_icon(canvas, 100, 0, &I_Suica_EntrySlider2);
        break;
    case 2:
        canvas_draw_icon(canvas, 100, 0, &I_Suica_EntrySlider3);
        break;
    case 3:
        canvas_draw_icon(canvas, 100, 0, &I_Suica_EntrySlider4);
        break;
    default:
        break;
    }

    canvas_set_color(canvas, ColorWhite);
    if(my_model->entry == 1) {
        canvas_draw_box(canvas, 99, 0, 6, 9);
        canvas_set_color(canvas, ColorBlack);
        switch(my_model->page) {
        case 0:
            canvas_draw_icon(canvas, 101, 0, &I_Suica_EntryStopL1);
            break;
        case 1:
            canvas_draw_icon(canvas, 101, 0, &I_Suica_EntryStopL2);
            break;
        case 2:
            canvas_draw_icon(canvas, 101, 0, &I_Suica_EntryStopL3);
            break;
        case 3:
            canvas_draw_icon(canvas, 101, 0, &I_Suica_EntryStopL4);
            break;
        default:
            break;
        }
    } else if(my_model->entry == my_model->size) {
        canvas_draw_box(canvas, 120, 0, 6, 9);
        canvas_set_color(canvas, ColorBlack);
        switch(my_model->page) {
        case 0:
            canvas_draw_icon(canvas, 120, 0, &I_Suica_EntryStopR1);
            break;
        case 1:
            canvas_draw_icon(canvas, 120, 0, &I_Suica_EntryStopR2);
            break;
        case 2:
            canvas_draw_icon(canvas, 120, 0, &I_Suica_EntryStopR3);
            break;
        case 3:
            canvas_draw_icon(canvas, 120, 0, &I_Suica_EntryStopR4);
            break;
        default:
            break;
        }
    }

    // Eki Log: entries past 99 get a wider box over the slider
    if(wide) {
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_box(canvas, 103, 0, 20, 9);
        furi_string_printf(buffer, "%d", my_model->entry);
        canvas_set_font(canvas, FontKeyboard);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(
            canvas, 113, 8, AlignCenter, AlignBottom, furi_string_get_cstr(buffer));
    }

    canvas_set_color(canvas, ColorBlack);
    suica_draw_toast(canvas, my_model);

    furi_string_free(buffer);
}
