#include "fc_ui.h"
#include "fc_digits.h"

#include <string.h>

// The framebuffer is a 128 x 64 XBM. Canvas fonts vary between firmware builds.
static void box(FcFrame* f, int x, int y, int w, int h, bool ink) {
    // Fill one byte-wide strip at a time, clipping to the frame.
    while(w > 0 && (unsigned)x < FcWidth) {
        int bits = 8 - (x & 7);
        if(bits > w) bits = w;
        uint8_t mask = ((1U << bits) - 1) << (x & 7);
        for(int j = y; j < y + h && (unsigned)j < FcHeight; ++j) {
            uint8_t* dst = &f->bits[j * (FcWidth / 8) + (x >> 3)];
            if(ink)
                *dst |= mask;
            else
                *dst &= (uint8_t)~mask;
        }
        x += bits;
        w -= bits;
    }
}

static void tile(FcFrame* f, int x, int y, int w, int h, int r) {
    for(int i = 0; i < h; ++i) {
        int d = i < h / 2 ? i : h - 1 - i;
        int inset = d == 0 ? r : (d < r ? 1 : 0);
        box(f, x + inset, y + i, w - inset * 2, 1, true);
    }
}

// 5x7 uppercase. Latin letters with identical outlines reuse Cyrillic glyphs.
static const uint8_t letters[][7] = {
    {14, 17, 17, 31, 17, 17, 17}, {31, 16, 16, 30, 17, 17, 30}, // А Б
    {30, 17, 17, 30, 17, 17, 30}, {31, 16, 16, 16, 16, 16, 16}, // В Г
    {6, 10, 10, 10, 10, 31, 17},  {31, 16, 16, 30, 16, 16, 31}, // Д Е
    {21, 21, 21, 14, 21, 21, 21}, {14, 17, 1, 6, 1, 17, 14}, // Ж З
    {17, 17, 19, 21, 25, 17, 17}, {10, 4, 17, 19, 21, 25, 17}, // И Й
    {17, 18, 20, 24, 20, 18, 17}, {7, 9, 9, 9, 9, 9, 17}, // К Л
    {17, 27, 21, 21, 17, 17, 17}, {17, 17, 17, 31, 17, 17, 17}, // М Н
    {14, 17, 17, 17, 17, 17, 14}, {31, 17, 17, 17, 17, 17, 17}, // О П
    {30, 17, 17, 30, 16, 16, 16}, {14, 17, 16, 16, 16, 17, 14}, // Р С
    {31, 4, 4, 4, 4, 4, 4},       {17, 17, 17, 15, 1, 17, 14}, // Т У
    {4, 14, 21, 21, 21, 14, 4},   {17, 17, 10, 4, 10, 17, 17}, // Ф Х
    {18, 18, 18, 18, 18, 31, 1},  {17, 17, 17, 15, 1, 1, 1}, // Ц Ч
    {21, 21, 21, 21, 21, 21, 31}, {21, 21, 21, 21, 21, 31, 1}, // Ш Щ
    {24, 8, 8, 14, 9, 9, 14},     {17, 17, 17, 29, 21, 21, 29}, // Ъ Ы
    {16, 16, 16, 30, 17, 17, 30}, {14, 17, 1, 7, 1, 17, 14}, // Ь Э
    {18, 21, 21, 29, 21, 21, 18}, {15, 17, 17, 15, 5, 9, 17}, // Ю Я
    {30, 17, 17, 17, 17, 17, 30}, {31, 16, 16, 30, 16, 16, 16}, // D F
    {14, 17, 16, 23, 17, 17, 14}, {14, 4, 4, 4, 4, 4, 14}, // G I
    {7, 2, 2, 2, 2, 18, 12},      {16, 16, 16, 16, 16, 16, 31}, // J L
    {17, 25, 25, 21, 19, 19, 17}, {14, 17, 17, 17, 21, 18, 13}, // N Q
    {30, 17, 17, 30, 20, 18, 17}, {15, 16, 16, 14, 1, 1, 30}, // R S
    {17, 17, 17, 17, 17, 17, 14}, {17, 17, 17, 17, 17, 10, 4}, // U V
    {17, 17, 17, 21, 21, 21, 10}, {17, 17, 10, 4, 4, 4, 4}, // W Y
    {31, 1, 2, 4, 8, 16, 31}, // Z
};
static const uint8_t latin[26] = {0,  2,  17, 32, 5,  33, 34, 13, 35, 36, 10, 37, 12,
                                  38, 14, 16, 39, 40, 41, 18, 42, 43, 44, 21, 45, 46};
static const uint8_t numbers[10][7] = {
    {14, 17, 17, 17, 17, 17, 14},
    {4, 12, 4, 4, 4, 4, 14},
    {14, 17, 1, 2, 4, 8, 31},
    {30, 1, 1, 14, 1, 1, 30},
    {2, 6, 10, 18, 31, 2, 2},
    {31, 16, 16, 30, 1, 1, 30},
    {14, 16, 16, 30, 17, 17, 14},
    {31, 1, 2, 4, 8, 8, 8},
    {14, 17, 17, 14, 17, 17, 14},
    {14, 17, 17, 15, 1, 1, 14},
};
static const uint8_t mark_dot[7] = {0, 0, 0, 0, 0, 0, 16};
static const uint8_t mark_colon[7] = {0, 0, 16, 0, 0, 16, 0};
static const char lower_chars[] = "abchokv";
static const uint8_t lower_glyphs[][7] = {
    {0, 0, 14, 1, 15, 17, 15},
    {16, 16, 30, 17, 17, 17, 30}, // a b
    {0, 0, 14, 17, 16, 17, 14},
    {16, 16, 30, 17, 17, 17, 17}, // c h
    {0, 0, 14, 17, 17, 17, 14},
    {16, 16, 17, 18, 28, 18, 17}, // o k
    {0, 0, 17, 17, 17, 10, 4}, // v
};
static const uint8_t arrow_back[7] = {0, 8, 16, 31, 17, 1, 14};
static const uint8_t bell[9] = {8, 28, 34, 34, 34, 34, 65, 127, 8};

static void
    glyph(FcFrame* f, int x, int y, int w, int h, const uint8_t* rows, int scale, bool ink) {
    for(int j = 0; j < h; ++j) {
        for(int i = 0; i < w; ++i) {
            if(rows[j] & (1U << (w - 1 - i))) {
                box(f, x + i * scale, y + j * scale, scale, scale, ink);
            }
        }
    }
}

static int text(FcFrame* f, int x, int y, const char* s, int scale, bool ink) {
    int pos = 0;
    while(*s) {
        uint8_t c = (uint8_t)*s++;
        const uint8_t* pattern = NULL;
        int advance = 6;
        if(c == 0xd0 && *s) {
            c = (uint8_t)*s++;
            if(c >= 0x90 && c <= 0xaf) pattern = letters[c - 0x90];
        } else if(c >= '0' && c <= '9') {
            pattern = numbers[c - '0'];
        } else if(c == '.' || c == ':') {
            pattern = c == '.' ? mark_dot : mark_colon;
            advance = 2;
        } else if(c >= 'A' && c <= 'Z') {
            pattern = letters[latin[c - 'A']];
        } else if(c >= 'a' && c <= 'z') {
            for(unsigned i = 0; lower_chars[i]; ++i) {
                if(lower_chars[i] == c) {
                    pattern = lower_glyphs[i];
                    break;
                }
            }
        } else {
            advance = 4;
        }
        if(f && pattern) glyph(f, x + pos, y, 5, 7, pattern, scale, ink);
        pos += advance * scale;
    }
    return pos ? pos - scale : 0;
}

static int width(const char* s) {
    return text(NULL, 0, 0, s, 1, true);
}

// Short NUL-separated lists need no pointer tables or runtime relocations.
static const char* item(const char* list, unsigned index) {
    while(index--) {
        while(*list++) {
        }
    }
    return list;
}

static const char* mode(bool ru, unsigned value) {
    return item(ru ? "АВТО\0ВКЛ\0ВЫКЛ" : "AUTO\0ON\0OFF", value);
}

static void label(FcFrame* f, int center, int y, const char* s, bool ink) {
    text(f, center - width(s) / 2, y, s, 1, ink);
}

static void pair(char* dst, unsigned value) {
    dst[0] = '0' + value / 10 % 10;
    dst[1] = '0' + value % 10;
}

static void alarm_text(char* dst, FcAlarm alarm) {
    pair(dst, alarm.hour);
    dst[2] = ':';
    pair(dst + 3, alarm.minute);
    dst[5] = 0;
}

static unsigned numeral(uint16_t minutes, unsigned pos) {
    unsigned v = pos < 2 ? minutes / 60 : minutes % 60;
    return (pos & 1) ? v % 10 : v / 10;
}

// Two stationary faces and one foreshortened leaf swinging around the seam.
// Projected leaf height follows the cosine of its angle. Only changing
// digits turn; the higher positions follow with a small mechanical lag.
static void flap(FcFrame* f, int x, int top, int half, unsigned old, unsigned next, int phase) {
    static const uint8_t projection[] = {100, 95, 81, 59, 31, 0, 31, 59, 81, 95, 100};
    if(old == next || phase >= FcFlipSteps) {
        old = next;
        phase = FcFlipSteps;
    } else if(phase < 0) {
        phase = 0;
    }
    int cover = (projection[phase] * half + 50) / 100;
    int pivot = top + half;
    tile(f, x, top, 28, half * 2, 3);

    for(int side = 0; side < 2; ++side) {
        bool moving = (side == 0) ? (phase < 5) : (phase > 5);
        for(int d = 0; d < half; ++d) {
            int y = side ? pivot + d : pivot - 1 - d;
            bool front = moving && d < cover;
            int k = front ? ((2 * d + 1) * half / (2 * cover)) : d;
            unsigned digit = (side ^ front) ? old : next;
            if(k < half - 4) {
                int row = k * 20 / (half - 4);
                // Every 20-bit row fits between the two 4-pixel margins.
                uint32_t mask = fc_masks[fc_numbers[digit][side ? 20 + row : 19 - row]];
                mask <<= (x + 4) & 7;
                uint8_t* dst = &f->bits[y * (FcWidth / 8) + ((x + 4) >> 3)];
                while(mask) {
                    *dst++ &= (uint8_t)~mask;
                    mask >>= 8;
                }
            }
            if(moving && cover < half && cover && d == cover - 1) {
                box(f, x + 1, y, 26, 1, false);
            }
            if(moving && cover < half && d == cover) box(f, x + 1, y, 26, 1, true);
        }
    }
    box(f, x, pivot - 1, 28, 1, true);
    box(f, x, pivot, 28, 1, false);
    for(int hinge = 1; hinge < 27; hinge += 24) {
        box(f, x + hinge, pivot - 2, 2, 4, false);
        box(f, x + hinge, pivot - 1, 2, 2, true);
    }
}

static void footer(FcFrame* f, const FcState* s) {
    bool ru = s->prefs.ru;
    const char* names =
        s->prefs.date ?
            (ru ? "ПН\0ВТ\0СР\0ЧТ\0ПТ\0СБ\0ВС" : "MON\0TUE\0WED\0THU\0FRI\0SAT\0SUN") :
            (ru ? "ПОНЕДЕЛЬНИК\0ВТОРНИК\0СРЕДА\0ЧЕТВЕРГ\0ПЯТНИЦА\0СУББОТА\0ВОСКРЕСЕНЬЕ" :
                  "MONDAY\0TUESDAY\0WEDNESDAY\0THURSDAY\0FRIDAY\0SATURDAY\0SUNDAY");
    unsigned w = s->now.weekday <= 7 ? s->now.weekday : 0;
    bool day = s->prefs.day && w;
    bool date = s->prefs.date;
    bool alarm = s->alarm.enabled;
    const char* name = day ? item(names, w - 1) : NULL;
    int day_w = day ? width(name) + 8 : 0;
    char date_buf[] = "00.00.0000";
    pair(date_buf, s->now.day);
    pair(date_buf + 3, s->now.month);
    pair(date_buf + 6, s->now.year / 100);
    pair(date_buf + 8, s->now.year);
    int date_w = date ? width(date_buf) : 0;
    char alarm_buf[6];
    alarm_text(alarm_buf, s->alarm);
    int alarm_w = alarm ? width(alarm_buf) + 10 : 0;
    int count = day + date + alarm;
    int gap = (128 - day_w - date_w - alarm_w) / (count + 1);
    int x = (128 - day_w - date_w - alarm_w - (count - 1) * gap) / 2;
    if(day) {
        tile(f, x, 51, day_w, 12, 2);
        text(f, x + 4, 53, name, 1, false);
        x += day_w + gap;
    }
    if(date) {
        text(f, x, 53, date_buf, 1, true);
        x += date_w + gap;
    }
    if(alarm) {
        glyph(f, x, 52, 7, 9, bell, 1, true);
        text(f, x + 10, 53, alarm_buf, 1, true);
    }
}

static void clock_face(FcFrame* f, const FcState* s) {
    bool info = s->prefs.date || s->prefs.day || s->alarm.enabled;
    int top = info ? 1 : 2;
    int half = info ? 24 : 30;
    for(int i = 0; i < 4; ++i) {
        int x = 1 + i * 30 + (i >= 2 ? 8 : 0);
        flap(
            f,
            x,
            top,
            half,
            numeral(s->from_minutes, i),
            numeral(s->now.minutes, i),
            (int)s->step - (3 - i));
    }
    tile(f, 62, top + half - half / 3 - 2, 4, 4, 1);
    tile(f, 62, top + half + half / 3 - 2, 4, 4, 1);
    if(info) footer(f, s);
}

static void chevron(FcFrame* f, int x, int y, int sign, bool ink) {
    for(int d = 0; d < 3; ++d) {
        box(f, x - d * sign, y - d, 1, 1, ink);
        box(f, x - d * sign, y + d, 1, 1, ink);
    }
}

static void menu(FcFrame* f, const FcState* s) {
    bool ru = s->prefs.ru;
    const char* titles = ru ? "ДАТА\0ДЕНЬ НЕДЕЛИ\0ПОДСВЕТКА\0БУДИЛЬНИК\0ЯЗЫК" :
                              "DATE\0WEEKDAY\0BACKLIGHT\0ALARM\0LANGUAGE";
    const char* on = mode(ru, FcOn);
    const char* off = mode(ru, FcOff);
    char buf[6];
    alarm_text(buf, s->alarm);
    const char* values[] = {
        s->prefs.date ? on : off,
        s->prefs.day ? on : off,
        mode(ru, s->prefs.light),
        s->alarm.enabled ? buf : off,
        ru ? "РУССКИЙ" : "ENGLISH",
    };
    const char* title = s->save_error ? (ru ? "ОШИБКА ЗАПИСИ" : "SAVE ERROR") :
                                        (ru ? "НАСТРОЙКИ" : "SETTINGS");
    label(f, 64, 1, title, true);
    for(int i = 0; i < 2; ++i) {
        int length = s->save_error ? 17 : 23;
        int x = i == 0 ? 3 : 125 - length;
        box(f, x, 4, length, 1, true);
        box(f, x + length / 2 - 1, 3, 3, 3, true);
    }
    for(int i = 0; i < FcRows; ++i) {
        int y = 9 + 9 * i;
        bool active = s->row == i;
        if(active) tile(f, 0, y, 128, 9, 2);
        text(f, 4, y + 1, item(titles, i), 1, !active);
        label(f, 99, y + 1, values[i], !active);
        if(active && i != FcAlarmItem) chevron(f, 73, y + 4, -1, false);
        if(active || i == FcAlarmItem) chevron(f, 125, y + 4, 1, !active);
    }
    text(f, 3, 56, ru ? "АВТОР Kabachok" : "AUTHOR Kabachok", 1, true);
    tile(f, 92, 55, 35, 9, 2);
    label(f, 109, 56, "v" FAP_VERSION, false);
}

static void editor(FcFrame* f, const FcState* s) {
    bool ru = s->prefs.ru;
    glyph(f, ru ? 2 : 23, 2, 7, 9, bell, 1, true);
    text(f, ru ? 13 : 34, 3, ru ? "СИСТЕМНЫЙ БУДИЛЬНИК" : "SYSTEM ALARM", 1, true);
    box(f, 1, 13, 126, 1, true);
    char digits[3] = {0};
    for(int i = 0; i < FcFields; ++i) {
        int cx = 19 + i * 42;
        bool active = s->field == i;
        if(active) {
            tile(f, cx - 17, 22, 35, 22, 3);
            for(int j = 0; j < 4; ++j) {
                box(f, cx - j, 16 + j, 1 + 2 * j, 1, true);
                box(f, cx - j, 49 - j, 1 + 2 * j, 1, true);
            }
        }
        if(i == FcEnabled) {
            label(f, cx, 29, mode(ru, s->draft.enabled ? FcOn : FcOff), !active);
        } else {
            pair(digits, i ? s->draft.minute : s->draft.hour);
            text(f, cx - 11, 26, digits, 2, !active);
        }
    }
    box(f, 39, 28, 3, 3, true);
    box(f, 39, 35, 3, 3, true);
    tile(f, 1, 52, 17, 12, 2);
    text(f, 4, 54, "OK", 1, false);
    text(f, 21, 54, ru ? "СОХРАНИТЬ" : "SAVE", 1, true);
    glyph(f, 81, 54, 5, 7, arrow_back, 1, true);
    text(f, 90, 54, ru ? "ОТМЕНА" : "CANCEL", 1, true);
}

void fc_draw(FcFrame* frame, const FcState* state) {
    memset(frame->bits, 0, sizeof(frame->bits));
    if(state->page == FcMenu)
        menu(frame, state);
    else if(state->page == FcSetAlarm)
        editor(frame, state);
    else
        clock_face(frame, state);
}
