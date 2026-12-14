#include "lrf_ui.h"
#include "lrf_icons.h"
#include "lrf_menu.h"
#include "lrf_device_art.h"
#include "lrf_dolphin.h"
#include "../lrf_config.h"
#include "../services/lrf_settings.h"
#include <gui/elements.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* 所有正文基线不超过49；底部52..63留给系统原生OK按钮。 */
static void clip_ascii(Canvas* canvas, uint16_t width, const char* text, char* out, size_t size) {
    snprintf(out, size, "%s", text ? text : "");
    /* 只使用英文ASCII，按字符裁剪不会切断多字节字符。 */
    if(canvas_string_width(canvas, out) > width) {
        size_t count = strlen(out);
        while(count && canvas_string_width(canvas, out) > width) {
            out[--count] = '\0';
        }
        if(count > 2) {
            out[count - 1] = '.';
            out[count - 2] = '.';
        }
        while(count && canvas_string_width(canvas, out) > width) {
            out[--count] = '\0';
        }
    }
}

static void text_fit(Canvas* canvas, int32_t x, int32_t y, uint16_t width, const char* text) {
    char clipped[96];
    clip_ascii(canvas, width, text, clipped, sizeof(clipped));
    canvas_draw_str(canvas, x, y, clipped);
}

static void
    text_fit_centered(Canvas* canvas, int32_t cx, int32_t y, uint16_t width, const char* text) {
    char clipped[96];
    clip_ascii(canvas, width, text, clipped, sizeof(clipped));
    canvas_draw_str_aligned(canvas, cx, y, AlignCenter, AlignBottom, clipped);
}

static bool tilt_valid(const LrfUiModel* m) {
    return m->accel_valid && isfinite(m->accel.pitch_deg) && isfinite(m->accel.roll_deg);
}

static bool is_timeout(const LrfUiModel* m) {
    return m->status && (strstr(m->status, "Timeout") || strstr(m->status, "timeout"));
}

static const char* status_text(const LrfUiModel* m) {
    if(!m->serial_ok && m->page != LrfPageLevel) return "UART unavailable";
    if(is_timeout(m)) return m->status;
    if(m->busy) return "Measuring...";
    if(m->scan_enabled) return "Scanning";
    if(m->status && m->status[0]) return m->status;
    return m->ready ? "Ready" : "Starting...";
}

static bool is_vertical(const Canvas* canvas) {
    return canvas_width(canvas) < canvas_height(canvas);
}

static void page_header(Canvas* canvas, const Icon* icon, const char* title, const char* state) {
    const size_t w = canvas_width(canvas);
    canvas_draw_icon(canvas, 0, 0, icon);
    if(is_vertical(canvas)) {
        canvas_set_font(canvas, FontPrimary);
        text_fit(canvas, 19, 12, w - 20, title);
    } else {
        canvas_set_font(canvas, FontSecondary);
        uint16_t state_width = canvas_string_width(canvas, state);
        canvas_draw_str(canvas, w - 1 - state_width, 11, state);
        canvas_set_font(canvas, FontPrimary);
        text_fit(canvas, 20, 12, state_width ? w - 25 - state_width : w - 21, title);
    }
    canvas_draw_line(canvas, 0, 17, w - 1, 17);
}

static void format_measure_state(const LrfUiModel* m, char* state, size_t size) {
    const char* active = is_timeout(m) ? "TIMEOUT" :
                                         (m->busy ? "BUSY" : (m->scan_enabled ? "RUN" : ""));
    snprintf(
        state,
        size,
        "%s%s%s",
        active,
        active[0] && m->have_distance && m->result_stale ? " " : "",
        m->have_distance && m->result_stale ? "OLD" : "");
}

static void
    measure_header(Canvas* canvas, const LrfUiModel* m, const Icon* icon, const char* title) {
    char state[24];
    format_measure_state(m, state, sizeof(state));
    page_header(canvas, icon, title, state);
}

static const char* speed_label(LrfSpeed speed) {
    switch(speed) {
    case LrfSpeedSlow:
        return "Slow";
    case LrfSpeedFast:
        return "Fast";
    default:
        return "Auto";
    }
}

static const char* unit_label(LrfUnit unit) {
    switch(unit) {
    case LrfUnitFeet:
        return "ft";
    case LrfUnitInches:
        return "in";
    default:
        return "m";
    }
}

static void format_distance(float mm, LrfUnit unit, char* number, size_t number_size) {
    if(unit == LrfUnitFeet) {
        snprintf(number, number_size, "%.2f", (double)(mm / 304.8f));
    } else if(unit == LrfUnitInches) {
        snprintf(number, number_size, "%.1f", (double)(mm / 25.4f));
    } else {
        snprintf(number, number_size, "%.3f", (double)(mm / 1000.0f));
    }
}

static void distance_large(Canvas* canvas, const LrfUiModel* m) {
    char number[24];
    const char* unit = unit_label(m->unit);
    if(m->have_distance) {
        if(m->unit == LrfUnitMeters) {
            snprintf(
                number,
                sizeof(number),
                "%lu.%03lu",
                (unsigned long)(m->distance / 1000U),
                (unsigned long)(m->distance % 1000U));
        } else {
            format_distance((float)m->distance, m->unit, number, sizeof(number));
        }
    } else {
        snprintf(
            number,
            sizeof(number),
            m->unit == LrfUnitInches ? "--.-" : (m->unit == LrfUnitFeet ? "--.--" : "--.---"));
    }
    /* Fixed font and anchor: no size changes when the number grows. */
    canvas_set_font(canvas, m->have_distance ? FontBigNumbers : FontPrimary);
    int available = is_vertical(canvas) ? 60 : 124;
    if(canvas_string_width(canvas, number) > (unsigned)available)
        canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, number) > (unsigned)available)
        canvas_set_font(canvas, FontSecondary);
    text_fit_centered(
        canvas,
        is_vertical(canvas) ? 32 : 64,
        is_vertical(canvas) ? 51 : 35,
        is_vertical(canvas) ? 60 : 124,
        number);
    canvas_set_font(canvas, FontSecondary);
    text_fit_centered(
        canvas, is_vertical(canvas) ? 32 : 64, is_vertical(canvas) ? 64 : 46, 30, unit);
}

static const char* distance_notice(const LrfUiModel* m) {
    if(!m->serial_ok || !m->ready || is_timeout(m)) return status_text(m);
    if(m->aim) return "Aiming";
    if(!m->busy && m->status && strcmp(m->status, "Ready") && strcmp(m->status, "Measured") &&
       strcmp(m->status, "Stopped") && strcmp(m->status, "Scanning") &&
       strcmp(m->status, "Measuring") && strcmp(m->status, "Aiming")) {
        return m->status;
    }
    return NULL;
}

static void draw_distance(Canvas* canvas, const LrfUiModel* m) {
    const bool scan = m->page == LrfPageScan;
    measure_header(canvas, m, scan ? &lrf_icon_scan : &lrf_icon_single, scan ? "Scan" : "Single");
    distance_large(canvas, m);
    const char* notice = distance_notice(m);
    char info[40];
    canvas_set_font(canvas, FontSecondary);
    if(is_vertical(canvas)) {
        char state[24];
        format_measure_state(m, state, sizeof(state));
        text_fit_centered(canvas, 32, 29, 60, state);
        canvas_draw_line(canvas, 3, 71, 60, 71);
        text_fit(canvas, 4, 83, 26, "SQ");
        if(m->have_distance)
            snprintf(info, sizeof(info), "%u", (unsigned)m->quality);
        else
            snprintf(info, sizeof(info), "--");
        text_fit(canvas, 31, 83, 29, info);
        text_fit(canvas, 4, 95, 26, "Mode");
        text_fit(canvas, 31, 95, 29, speed_label(m->speed));
        text_fit(canvas, 4, 107, 56, notice ? notice : "");
    } else {
        snprintf(info, sizeof(info), "SQ:%u %s", (unsigned)m->quality, speed_label(m->speed));
        text_fit(canvas, 3, 54, 122, notice ? notice : info);
    }
    elements_button_center(
        canvas,
        scan ? (m->scan_enabled || m->busy ? "Stop" : "Start") : (m->busy ? "Stop" : "Measure"));
}

/* Keep complete labels inside the tape, including ascent and descender space. */
static bool tape_label_fits(Canvas* canvas, int baseline, int top, int bottom) {
    return baseline - (int)canvas_current_font_height(canvas) >= top + 2 &&
           baseline + 2 <= bottom - 2;
}

static void draw_pitch_tape(Canvas* canvas, const LrfUiModel* m) {
    canvas_set_font(canvas, FontSecondary);
    if(!is_vertical(canvas)) {
        const int top = 16, bottom = 61, cy = 39;
        canvas_draw_rframe(canvas, 3, top, 43, bottom - top + 1, 3);
        if(!tilt_valid(m) || !isfinite(m->height_angle)) return;
        int middle = (int)floorf(m->height_angle / 10) * 10;
        for(int deg = middle - 20; deg <= middle + 20; deg += 5) {
            int y = cy + (int)lroundf((m->height_angle - deg) * 1.5f);
            if(y < top + 7 || y > bottom - 3 || deg < -90 || deg > 90) continue;
            canvas_draw_line(canvas, deg % 10 == 0 ? 27 : 34, y, 43, y);
            if(deg % 10 == 0 && tape_label_fits(canvas, y - 2, top, bottom)) {
                char label[8];
                snprintf(label, sizeof(label), "%+d", deg);
                text_fit(canvas, 7, y - 2, 23, label);
            }
        }
        canvas_draw_line(canvas, 48, cy - 3, 43, cy);
        canvas_draw_line(canvas, 43, cy, 48, cy + 3);
        return;
    }
    /* Leave five clear rows before the second-stage information divider. */
    const int top = 23, bottom = 79, cy = 52;
    canvas_draw_rframe(canvas, 5, top, 54, bottom - top + 1, 3);
    if(!tilt_valid(m) || !isfinite(m->height_angle)) return;
    int middle = (int)floorf(m->height_angle / 10) * 10;
    for(int deg = middle - 30; deg <= middle + 30; deg += 5) {
        int y = cy + (int)lroundf((m->height_angle - deg) * 2);
        if(y < top + 7 || y > bottom - 3 || deg < -90 || deg > 90) continue;
        int half = deg % 10 == 0 ? 13 : 6;
        canvas_draw_line(canvas, 32 - half, y, 32 + half, y);
        if(deg % 10 == 0 && tape_label_fits(canvas, y - 2, top, bottom)) {
            char label[8];
            snprintf(label, sizeof(label), "%+d", deg);
            text_fit(canvas, 8, y - 2, 23, label);
        }
    }
    canvas_draw_line(canvas, 6, cy, 17, cy);
    canvas_draw_line(canvas, 6, cy - 3, 10, cy);
    canvas_draw_line(canvas, 6, cy + 3, 10, cy);
    canvas_draw_line(canvas, 47, cy, 58, cy);
    canvas_draw_line(canvas, 58, cy - 3, 54, cy);
    canvas_draw_line(canvas, 58, cy + 3, 54, cy);
}

static void height_info(Canvas* canvas, const LrfUiModel* m, bool vertical) {
    /* Divider padding: portrait y80..84 / y86..90; landscape x49..53 / x55..59. */
    const int x = vertical ? 4 : 60, value_x = vertical ? 18 : 76;
    const int width = vertical ? 43 : 49, first_y = vertical ? 98 : 29;
    const char* labels[] = {"A", "H", "S"};
    canvas_set_font(canvas, FontSecondary);
    if(vertical)
        canvas_draw_line(canvas, 3, 85, 60, 85);
    else
        canvas_draw_line(canvas, 54, 17, 54, 60);
    for(unsigned i = 0; i < 3; ++i) {
        char value[32], number[24];
        if(i == 0) {
            if(tilt_valid(m) && isfinite(m->height_angle))
                snprintf(value, sizeof(value), "%+.1f deg", (double)m->height_angle);
            else
                snprintf(value, sizeof(value), "-- deg");
        } else if(m->height.slant_mm) {
            format_distance(
                i == 1 ? m->height.rise_mm : m->height.slant_mm, m->unit, number, sizeof(number));
            snprintf(value, sizeof(value), "%s %s", number, unit_label(m->unit));
        } else
            snprintf(value, sizeof(value), "-- %s", unit_label(m->unit));
        if(i == 2 && (m->height.stream == HeightDrain || m->height.stream == HeightCapture))
            snprintf(value, sizeof(value), "Wait...");
        else if(i == 2 && is_timeout(m))
            snprintf(value, sizeof(value), "Timeout");
        else if(
            i == 2 && m->status &&
            (strstr(m->status, "retry") || strstr(m->status, "range") ||
             strstr(m->status, "Need")))
            snprintf(value, sizeof(value), "Retry");
        else if(i == 2 && m->height.stream == HeightPreview)
            snprintf(value, sizeof(value), "OK");
        else if(i == 2 && !m->height.slant_mm)
            snprintf(value, sizeof(value), "OK: aim");
        int y = first_y + 12 * i;
        text_fit(canvas, x, y, 12, labels[i]);
        text_fit(canvas, value_x, y, width, value);
    }
}

static const char* height_level_hint(const LrfUiModel* m) {
    if(!m->serial_ok) return "UART err";
    if(is_timeout(m)) return "Timeout";
    if(!tilt_valid(m)) return "No accel";
    if(!m->ready || m->height.stream == HeightArmed) return "Wait...";
    if(m->height.stream == HeightOff) return "OK: aim";
    return m->level_centered ? "Hold" : "Level";
}

static void draw_height(Canvas* canvas, const LrfUiModel* m) {
    const HeightReading* h = &m->height;
    bool first = h->stage == HeightLevelShot;
    if(!first && !is_vertical(canvas)) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 9, "Height");
        canvas_draw_str_aligned(canvas, 126, 9, AlignRight, AlignBottom, "2/2");
        canvas_draw_line(canvas, 0, 12, 127, 12);
    } else {
        page_header(canvas, &lrf_icon_height, "Height", first ? "1/2" : "2/2");
    }
    canvas_set_font(canvas, FontSecondary);
    if(!is_vertical(canvas)) {
        if(first) {
            float pitch = tilt_valid(m) && !m->level_centered ? m->level_angle : 0.0f;
            lrf_draw_device_height(canvas, 18, 33, false, pitch);
            canvas_set_font(canvas, FontSecondary);
            text_fit(canvas, 84, 40, 43, "Distance");
            canvas_set_font(canvas, FontSecondary);
            text_fit(canvas, 84, 54, 43, height_level_hint(m));
        } else {
            draw_pitch_tape(canvas, m);
            height_info(canvas, m, false);
        }
        return;
    }
    if(first) {
        float pitch = tilt_valid(m) && !m->level_centered ? m->accel.pitch_deg : 0.0f;
        lrf_draw_device_height(canvas, 16, 39, true, pitch);
        canvas_set_font(canvas, FontPrimary);
        text_fit_centered(canvas, 32, 117, 60, "Distance");
        canvas_set_font(canvas, FontSecondary);
        text_fit_centered(canvas, 32, 127, 60, height_level_hint(m));
    } else {
        draw_pitch_tape(canvas, m);
        height_info(canvas, m, true);
    }
}

static void draw_bubble(Canvas* canvas, int32_t cx, int32_t cy, int32_t r, const LrfUiModel* m) {
    canvas_draw_circle(canvas, cx, cy, r);
    canvas_draw_line(canvas, cx - r + 3, cy, cx + r - 3, cy);
    canvas_draw_line(canvas, cx, cy - r + 3, cx, cy + r - 3);
    float x = atan2f(m->accel.y_g, fabsf(m->accel.z_g)) * 57.2957795f;
    float y = -m->accel.pitch_deg;
    const float magnitude = hypotf(x, y);
    if(magnitude > 15.0f) {
        x *= 15.0f / magnitude;
        y *= 15.0f / magnitude;
    }
    const float travel = (float)(r - 4) / 15.0f;
    canvas_draw_circle(canvas, cx + (int32_t)(x * travel), cy + (int32_t)(y * travel), 3);
}

static void draw_level(Canvas* canvas, const LrfUiModel* m) {
    bool valid = tilt_valid(m);
    bool wide = !is_vertical(canvas);
    int cx = wide ? 64 : 32, width = wide ? 124 : 60;
    page_header(canvas, &lrf_icon_level, "Level", m->calibrating ? "CAL" : "Hold OK");
    canvas_set_font(canvas, FontSecondary);
    if(!valid) {
        text_fit_centered(
            canvas, cx, wide ? 35 : 55, width, m->accel_initialized ? "No data" : "No sensor");
        elements_button_center(canvas, "Probe");
        return;
    }
    char line[32];
    const char* status = m->calibrating ?
                             "CALIBRATING" :
                             (m->level_centered ? "LEVEL" : (m->level_flat ? "FLAT" : "EDGE"));
    if(m->status && strcmp(m->status, "Saved") == 0)
        status = "Saved";
    else if(m->status && (strstr(m->status, "retry") || strstr(m->status, "again")))
        status = "Retry";
    if(m->level_flat && !wide) {
        snprintf(line, sizeof(line), "LR %+.1f", (double)m->accel.pitch_deg);
        text_fit_centered(canvas, 32, 29, 60, line);
        snprintf(
            line,
            sizeof(line),
            "FB %+.1f",
            (double)(atan2f(m->accel.y_g, fabsf(m->accel.z_g)) * 57.2957795f));
        text_fit_centered(canvas, 32, 40, 60, line);
        draw_bubble(canvas, 32, 72, 26, m);
        canvas_draw_circle(canvas, 32, 72, 4);
        text_fit_centered(canvas, 32, 114, 60, status);
    } else {
        /* Level alone rotates to landscape and keeps a full-width spirit level. */
        canvas_draw_rframe(canvas, 6, 23, 116, 22, 6);
        canvas_draw_line(canvas, 59, 23, 59, 44);
        canvas_draw_line(canvas, 69, 23, 69, 44);
        float angle = fmaxf(-15, fminf(15, m->level_angle));
        canvas_draw_disc(canvas, 64 - (int)lroundf(angle * 51 / 15), 34, 4);
        snprintf(line, sizeof(line), "%+.1f deg", (double)m->level_angle);
        text_fit(canvas, 4, 58, 65, line);
        canvas_draw_str_aligned(canvas, 124, 58, AlignRight, AlignBottom, status);
    }
}

/* The full URL always uses native Secondary text, never the clipping helpers. */
static void draw_about_dolphin(Canvas* canvas, bool nfc_active) {
    const bool vertical = is_vertical(canvas);
    const int cx = vertical ? 32 : 90;
    canvas_draw_icon(canvas, vertical ? 6 : 0, 0, &lrf_icon_dolphin);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, cx, vertical ? 76 : 12, AlignCenter, AlignBottom, "Shop URL");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas, cx, vertical ? 90 : 26, AlignCenter, AlignBottom, LRF_ABOUT_URL_LINE1);
    canvas_draw_str_aligned(
        canvas, cx, vertical ? 102 : 38, AlignCenter, AlignBottom, LRF_ABOUT_URL_LINE2);
    /* Framed NFC badge and an explicit phone action remain below both URL lines. */
    const int badge_y = vertical ? 106 : 42;
    canvas_draw_rframe(canvas, cx - 13, badge_y, 26, 11, 2);
    canvas_draw_str_aligned(canvas, cx, badge_y + 9, AlignCenter, AlignBottom, "NFC");
    canvas_draw_str_aligned(
        canvas,
        cx,
        vertical ? 125 : 61,
        AlignCenter,
        AlignBottom,
        nfc_active ? "Tap phone" : "NFC failed");
}

static void draw_about_specs(Canvas* canvas, int left, int right, int baseline, int step) {
    const char* labels[] = {"Acc", "Rng", "Hgt"};
    const char* values[] = {LRF_DISTANCE_ACCURACY_LABEL, LRF_DISTANCE_RANGE_LABEL, "ref."};
    canvas_set_font(canvas, FontSecondary);
    for(unsigned i = 0; i < 3; ++i) {
        canvas_draw_str_aligned(
            canvas, left, baseline + step * i, AlignLeft, AlignBottom, labels[i]);
        canvas_draw_str_aligned(
            canvas, right, baseline + step * i, AlignRight, AlignBottom, values[i]);
    }
}

static void draw_about(Canvas* canvas, const LrfUiModel* m) {
    if(m->about_page == 1) {
        draw_about_dolphin(canvas, m->nfc_active);
        return;
    }
    canvas_set_font(canvas, FontPrimary);
    if(is_vertical(canvas)) {
        canvas_draw_str_aligned(canvas, 32, 9, AlignCenter, AlignBottom, "FZLRF");
        /* Complete device bounds: x2..61, y11..46, clear of title and credit. */
        lrf_draw_device_about(canvas, 2, 18);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 32, 56, AlignCenter, AlignBottom, "Designed by");
        canvas_draw_str_aligned(canvas, 32, 66, AlignCenter, AlignBottom, "MTCK");
        /* Rng + range uses 62px; use the full column to retain a visible gap. */
        draw_about_specs(canvas, 0, 64, 80, 13);
        elements_button_right(canvas, "URL");
    } else {
        /* Device occupies the left column; credit, specifications and hint fit the right 64px. */
        canvas_draw_str_aligned(canvas, 32, 9, AlignCenter, AlignBottom, "FZLRF");
        lrf_draw_device_about(canvas, 2, 17);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 96, 8, AlignCenter, AlignBottom, "Designed by");
        canvas_draw_str_aligned(canvas, 96, 18, AlignCenter, AlignBottom, "MTCK");
        draw_about_specs(canvas, 64, 128, 29, 10);
        elements_button_right(canvas, "URL");
    }
}

static void draw_ab(Canvas* canvas, const LrfUiModel* m) {
    const AbReading* r = &m->ab;
    const bool done = r->stage == AbDone;
    const bool lost = r->stage == AbLost;
    const bool waiting = !m->accel_initialized || lost || !m->serial_ok;
    char line[48], number[24];
    canvas_set_font(canvas, FontPrimary);
    text_fit_centered(canvas, 32, 11, 62, "3D Dist");
    canvas_draw_line(canvas, 2, 14, 61, 14);
    canvas_set_font(canvas, FontSecondary);
    if(waiting || r->stage == AbZero) {
        canvas_draw_icon(canvas, 24, 24, &lrf_icon_ab);
        const char* title = !m->accel_initialized ? "Gyro error" :
                            !m->serial_ok         ? "UART error" :
                            lost                  ? "Track lost" :
                                                    "Gyro zero";
        text_fit_centered(canvas, 32, 56, 62, title);
        text_fit_centered(canvas, 32, 72, 62, waiting ? "Start over" : "Rest on desk");
        if(waiting)
            elements_button_center(canvas, "Retry");
        else {
            canvas_draw_frame(canvas, 7, 82, 50, 8);
            if(r->zero_progress) canvas_draw_box(canvas, 8, 83, 6 * r->zero_progress, 6);
        }
        return;
    }
    if(!done) {
        bool second = r->stage == AbAimB;
        canvas_draw_rbox(canvas, 1, 19, 62, 30, 4);
        canvas_set_color(canvas, ColorWhite);
        canvas_set_font(canvas, FontPrimary);
        text_fit_centered(canvas, 32, 38, 60, second ? "B  >>" : "<<  A");
        canvas_set_color(canvas, ColorBlack);
        canvas_set_font(canvas, FontSecondary);
        if(second) {
            format_distance(r->a_mm, m->unit, number, sizeof(number));
            snprintf(line, sizeof(line), "A %s %s", number, unit_label(m->unit));
            text_fit_centered(canvas, 32, 63, 62, line);
            snprintf(
                line,
                sizeof(line),
                "%.1f deg  %us",
                (double)r->angle_deg,
                (unsigned)r->seconds_left);
            text_fit_centered(canvas, 32, 78, 62, line);
        }
        if(m->status && strcmp(m->status, "Ready") && strcmp(m->status, "Stopped"))
            text_fit_centered(canvas, 32, 93, 62, m->status);
        bool active = m->scan_enabled || m->aim || m->busy;
        int y = 104, sign = active ? 1 : -1;
        canvas_draw_line(canvas, 18, y - 4, 18, y + 4);
        canvas_draw_line(canvas, 15, y + sign, 18, y + 4 * sign);
        canvas_draw_line(canvas, 21, y + sign, 18, y + 4 * sign);
        canvas_draw_str(canvas, 25, y + 3, active ? "Stop" : "Aim");
        elements_button_center(canvas, second ? "B" : "A");
        return;
    }
    for(unsigned i = 0; i < 2; ++i) {
        uint32_t mm = i ? r->b_mm : r->a_mm;
        if(mm)
            format_distance(mm, m->unit, number, sizeof(number));
        else
            snprintf(number, sizeof(number), "--");
        snprintf(line, sizeof(line), "%c %s %s", i ? 'B' : 'A', number, unit_label(m->unit));
        text_fit(canvas, 2, 27 + 13 * i, 61, line);
    }
    canvas_draw_line(canvas, 2, 45, 61, 45);
    snprintf(line, sizeof(line), "%.1f deg", (double)r->angle_deg);
    text_fit_centered(canvas, 32, 57, 62, line);
    text_fit_centered(canvas, 32, 71, 62, r->approximate ? "A-B approx" : "A-B dist.");
    format_distance(r->span_mm, m->unit, number, sizeof(number));
    canvas_set_font(canvas, FontPrimary);
    if(canvas_string_width(canvas, number) > 62) canvas_set_font(canvas, FontSecondary);
    text_fit_centered(canvas, 32, 87, 62, number);
    canvas_set_font(canvas, FontSecondary);
    text_fit_centered(canvas, 32, 100, 62, unit_label(m->unit));
    elements_button_center(canvas, "New");
}

void lrf_ui_draw(Canvas* canvas, void* model) {
    const LrfUiModel* m = model;
    if(!canvas || !m) return;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font_direction(canvas, CanvasDirectionLeftToRight);
    switch(m->page) {
    case LrfPageSingle:
    case LrfPageScan:
        draw_distance(canvas, m);
        break;
    case LrfPageAB:
        draw_ab(canvas, m);
        break;
    case LrfPageHeight:
        draw_height(canvas, m);
        break;
    case LrfPageAbout:
        draw_about(canvas, m);
        break;
    case LrfPageLevel:
        draw_level(canvas, m);
        break;
    default:
        page_header(canvas, &lrf_icon_single, "Rangefinder", "");
        canvas_set_font(canvas, FontSecondary);
        text_fit(canvas, 0, 34, 128, "Select a page");
        elements_button_center(canvas, "Probe");
        break;
    }
}

/* Native 16x16 icons; the shared menu table also supplies navigation targets. */

static void draw_focus_corners(Canvas* canvas, int32_t x, int32_t y) {
    /* A 20x20 clear focus area; only the four three-pixel corners are inked. */
    canvas_draw_line(canvas, x, y - 2, x + 3, y - 2);
    canvas_draw_line(canvas, x, y - 2, x, y + 1);
    canvas_draw_line(canvas, x + 16, y - 2, x + 19, y - 2);
    canvas_draw_line(canvas, x + 19, y - 2, x + 19, y + 1);
    canvas_draw_line(canvas, x, y + 14, x, y + 17);
    canvas_draw_line(canvas, x, y + 17, x + 3, y + 17);
    canvas_draw_line(canvas, x + 19, y + 14, x + 19, y + 17);
    canvas_draw_line(canvas, x + 16, y + 17, x + 19, y + 17);
}

void lrf_ui_draw_menu(Canvas* canvas, void* model) {
    const LrfMenuModel* m = model;
    if(!canvas || !m) return;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font_direction(canvas, CanvasDirectionLeftToRight);
    if(is_vertical(canvas)) {
        char page_str[8];
        snprintf(
            page_str, sizeof(page_str), "%u/%u", (unsigned)(m->slot + 1U), (unsigned)m->count);
        canvas_set_font(canvas, FontPrimary);
        text_fit(canvas, 2, 11, 40, "LRF");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 62, 11, AlignRight, AlignBottom, page_str);
        canvas_draw_line(canvas, 2, 14, 61, 14);
        const uint8_t visible = 5;
        uint8_t start = m->slot >= visible ? (uint8_t)(m->slot - visible + 1U) : 0U;
        if(start > m->count - visible) start = m->count - visible;
        for(uint8_t row = 0; row < visible; ++row) {
            const uint8_t slot = start + row;
            const int32_t x = 2;
            const int32_t y = 20 + 21 * row;
            const LrfMenuItem* item = lrf_menu_item(slot, m->count);
            if(!item) continue;
            canvas_draw_icon(canvas, x + 2, y, item->icon);
            if(m->slot == slot) draw_focus_corners(canvas, x, y);
            canvas_set_font(canvas, FontPrimary);
            if(canvas_string_width(canvas, item->label) > 36)
                canvas_set_font(canvas, FontSecondary);
            text_fit(canvas, x + 22, y + 12, 36, item->label);
        }
        elements_scrollbar_pos(canvas, 63, 18, 106, m->slot, m->count);
        return;
    }
    const uint8_t page = m->slot >= 4 ? 1 : 0;
    canvas_set_font(canvas, FontPrimary);
    text_fit(canvas, 2, 11, 106, "Laser Rangefinder");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 11, AlignRight, AlignBottom, page ? "2/2" : "1/2");
    canvas_draw_line(canvas, 2, 14, 125, 14);
    for(uint8_t local = 0; local < 4; ++local) {
        const uint8_t slot = page * 4 + local;
        const LrfMenuItem* item = lrf_menu_item(slot, m->count);
        if(!item) continue;
        const int32_t x = 2 + 64 * (local % 2);
        const int32_t y = 20 + 24 * (local / 2);
        canvas_draw_icon(canvas, x + 2, y, item->icon);
        if(m->slot == slot) draw_focus_corners(canvas, x, y);
        canvas_set_font(canvas, FontPrimary);
        canvas_set_font(canvas, FontPrimary);
        if(canvas_string_width(canvas, item->label) > 37) canvas_set_font(canvas, FontSecondary);
        text_fit(canvas, x + 23, y + 12, 37, item->label);
    }
}

void lrf_ui_draw_settings(Canvas* canvas, void* model) {
    const LrfSettingsModel* m = model;
    if(!canvas || !m) return;
    const bool vertical = is_vertical(canvas);
    const uint8_t visible = 3;
    const uint8_t selected = m->selected < LrfSettingCount ? m->selected : 0;
    uint8_t start = selected >= visible ? selected - visible + 1U : 0U;
    if(start > LrfSettingCount - visible) start = LrfSettingCount - visible;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    canvas_set_font_direction(canvas, CanvasDirectionLeftToRight);
    page_header(canvas, &lrf_icon_settings, "Setup", "");
    for(uint8_t row = 0; row < visible; ++row) {
        const LrfSetting setting = (LrfSetting)(start + row);
        const bool focused = selected == start + row;
        const int y = 19 + row * (vertical ? 32 : 11);
        const int width = vertical ? 59 : 122;
        if(focused) {
            canvas_draw_rbox(canvas, 1, y, width, vertical ? 31 : 11, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_set_font(canvas, FontSecondary);
        if(vertical) {
            text_fit_centered(canvas, 30, y + 11, 54, lrf_settings_label(setting));
            canvas_set_font(canvas, FontPrimary);
            text_fit_centered(
                canvas, 30, y + 26, 40, lrf_settings_value_label(&m->values, setting));
            if(focused) {
                canvas_draw_str(canvas, 4, y + 26, "<");
                canvas_draw_str(canvas, 51, y + 26, ">");
            }
        } else {
            text_fit(canvas, 4, y + 9, 67, lrf_settings_label(setting));
            canvas_draw_str_aligned(
                canvas,
                118,
                y + 9,
                AlignRight,
                AlignBottom,
                lrf_settings_value_label(&m->values, setting));
        }
        canvas_set_color(canvas, ColorBlack);
    }
    elements_scrollbar_pos(
        canvas, vertical ? 63 : 127, 19, vertical ? 96 : 33, selected, LrfSettingCount);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(
        canvas,
        vertical ? 32 : 64,
        vertical ? 125 : 61,
        AlignCenter,
        AlignBottom,
        m->save_failed ? "Save failed" : "<  Change  >");
}
