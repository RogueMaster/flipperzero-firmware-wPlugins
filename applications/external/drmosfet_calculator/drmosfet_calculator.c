#include "calc.h"
#include "lab.h"
#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <stdio.h>
#include <storage/storage.h>
#include <string.h>

typedef enum {
    PageCalc,
    PageTools,
    PageScience,
    PageScienceMenu,
    PageScienceInput,
    PageScienceResult,
    PageLab,
    PageLabInput,
    PageLabResult,
    PageProg,
    PageProgResult,
    PageSmd
} Page;
typedef struct {
    FuriMutex *lock;
    FuriMessageQueue *queue;
    char expr[CALC_EXPR_CAP];
    char result[CALC_OUT_CAP];
    unsigned row, col, saved_row, saved_col;
    Page page;
    unsigned menu, formula, field, base, result_base, unit_choice;
    bool smd_cap;
    bool polish;
    double values[3];
    char scratch[CALC_EXPR_CAP], lab_result[CALC_OUT_CAP], prog[BASE_CAP];
    const char *status;
    uint64_t prog_value;
    char smd_code[5], smd_result[CALC_OUT_CAP];
    unsigned science_index;
    ScienceResult science_result;
    char science_text[3][CALC_OUT_CAP];
    char ans[CALC_OUT_CAP];
    bool evaluated;
    bool error;
} Calculator;

static const char *const labels[4][6] = {
    {"7", "8", "9", "/", "^", "C"},
    {"4", "5", "6", "*", "(", ")"},
    {"1", "2", "3", "-", "x^2", "F"},
    {"0", ".", "=", "+", "sqrt", "Ans"},
};
static const char *const fn_labels[4][5] = {
    {"!", "^", "sqrt", "x^2", "%"},
    {"sin", "cos", "tan", "ln", "log"},
    {"D", "X1", "X2", ",", "abs"},
    {"pi", "e", "1/x", "Ans", "Back"},
};
static const char *const fn_tokens[4][5] = {
    {"!", "^", "sqrt(", "^2", "%"},
    {"sin(", "cos(", "tan(", "ln(", "log("},
    {"D(", "X1(", "X2(", ",", "abs("},
    {"pi", "e", "^(-1)", "Ans", "Back"},
};
static const char *const hex_labels[4][5] = {
    {"7", "8", "9", "A", "B"},
    {"4", "5", "6", "C", "D"},
    {"1", "2", "3", "E", "F"},
    {"0", "BASE", "<", "CLR", "="},
};
static const char *const dec_labels[4][4] = {
    {"7", "8", "9", "CLR"},
    {"4", "5", "6", "DEL"},
    {"1", "2", "3", "BASE"},
    {"0", "00", "=", "BACK"},
};
static const char *const bin_labels[2][3] = {
    {"0", "1", "BASE"},
    {"CLR", "DEL", "="},
};
static const char *const elec_labels[4][5] = {
    {"7", "8", "9", "/", "C"},
    {"4", "5", "6", "*", "UNIT"},
    {"1", "2", "3", "-", "("},
    {"0", ".", "=", "+", ")"},
};
static const char *const lab_labels[4][5] = {
    {"7", "8", "9", "/", "C"},
    {"4", "5", "6", "*", "<"},
    {"1", "2", "3", "-", "("},
    {"0", ".", "=", "+", ")"},
};
static const char *const tools_labels[6] = {"Scientific",   "Electronics",  "HEX/BIN/DEC",
                                            "SMD R/C code", "Language: EN", "Back"};
static const char *const tools_pl[6] = {"Naukowy",      "Elektronika", "Programista",
                                        "Kody R/C SMD", "Jezyk: PL",   "Wroc"};
static const char *const lab_title_pl[LAB_COUNT] = {
    "Ohm: U = R*I",       "Ohm: I = U/R",        "Ohm: R = U/I",        "Moc P = U*I",
    "Dzielnik napiecia",  "Rezystor LED",        "Moc rezystora LED",   "Stala czasowa RC",
    "Czestotliwosc RC",   "R rownolegly",        "R szeregowy",         "Moc U^2/R",
    "Moc I^2*R",          "Dzielnik: oblicz R1", "Dzielnik: oblicz R2", "C rownolegle",
    "C szeregowo",        "Reaktancja Xc",       "Reaktancja Xl",       "Rezonans LC",
    "Wypelnienie PWM",    "Srednia PWM",         "Czestotliwosc 1/T",   "Energia C",
    "Czas pracy baterii", "Wzmocn. U (dB)",      "Wzmocn. P (dB)",      "RLC R krytyczne"};
static const char *const lab_fields_pl[LAB_COUNT][3] = {
    {"R [ohm]", "I [mA]", 0},
    {"U [V]", "R [ohm]", 0},
    {"U [V]", "I [mA]", 0},
    {"U [V]", "I [mA]", 0},
    {"Uwe [V]", "R1 [ohm]", "R2 [ohm]"},
    {"Zasilanie [V]", "LED Vf [V]", "LED I [mA]"},
    {"Zasilanie [V]", "LED Vf [V]", "LED I [mA]"},
    {"R [ohm]", "C [uF]", 0},
    {"R [ohm]", "C [uF]", 0},
    {"R1 [ohm]", "R2 [ohm]", 0},
    {"R1 [ohm]", "R2 [ohm]", 0},
    {"U [V]", "R [ohm]", 0},
    {"I [mA]", "R [ohm]", 0},
    {"Uwe [V]", "Uwy [V]", "R2 [ohm]"},
    {"Uwe [V]", "Uwy [V]", "R1 [ohm]"},
    {"C1 [uF]", "C2 [uF]", 0},
    {"C1 [uF]", "C2 [uF]", 0},
    {"f [Hz]", "C [uF]", 0},
    {"f [Hz]", "L [mH]", 0},
    {"L [mH]", "C [uF]", 0},
    {"Impuls [ms]", "Okres [ms]", 0},
    {"Umax [V]", "Duty [%]", 0},
    {"Okres [ms]", 0, 0},
    {"C [uF]", "U [V]", 0},
    {"Pojemn. [mAh]", "I [mA]", 0},
    {"Uwy [V]", "Uwe [V]", 0},
    {"Pwy [W]", "Pwe [W]", 0},
    {"L [mH]", "C [uF]", 0},
};
static const char *tr(Calculator *app, const char *en, const char *pl) {
    return app->polish ? pl : en;
}
static const char *local_status(Calculator *app, const char *s) {
    if (!app->polish || !s)
        return s;
    if (!strcmp(s, "SYNTAX"))
        return "SKLADNIA";
    if (!strcmp(s, "DIV/0"))
        return "DZIEL/0";
    if (!strcmp(s, "RANGE"))
        return "ZAKRES";
    if (!strcmp(s, "DOMAIN"))
        return "DZIEDZINA";
    if (!strcmp(s, "FULL") || !strcmp(s, "FULL (C)"))
        return "PELNY";
    if (!strcmp(s, "BAD DIGIT"))
        return "ZLA CYFRA";
    if (!strcmp(s, "BAD CODE"))
        return "ZLY KOD";
    if (!strcmp(s, "Enter code"))
        return "Wpisz kod";
    if (!strcmp(s, "POSITIVE"))
        return "DODATNIE";
    if (!strcmp(s, "a must not be 0"))
        return "a nie moze byc 0";
    return s;
}
static bool load_language(void) {
    bool pl = false;
    Storage *storage = furi_record_open(RECORD_STORAGE);
    File *f = storage_file_alloc(storage);
    if (storage_file_open(f, "/ext/apps_data/drmosfet_calculator/language.cfg", FSAM_READ,
                          FSOM_OPEN_EXISTING)) {
        char c = 0;
        if (storage_file_read(f, &c, 1) == 1 && (c == 'E' || c == 'P'))
            pl = c == 'P';
        storage_file_close(f);
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return pl;
}
static void save_language(bool pl) {
    Storage *storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, "/ext/apps_data/drmosfet_calculator");
    File *f = storage_file_alloc(storage);
    if (storage_file_open(f, "/ext/apps_data/drmosfet_calculator/language.cfg", FSAM_WRITE,
                          FSOM_CREATE_ALWAYS)) {
        char c = pl ? 'P' : 'E';
        storage_file_write(f, &c, 1);
        storage_file_close(f);
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}
typedef struct {
    const char *title;
    const char *field[3];
    unsigned n;
} ScienceForm;
static const ScienceForm science_forms[SciCount] = {
    {"Quadratic: D, x1, x2", {"a (x^2)", "b (x)", "c (constant)"}, 3},
    {"Common denom (LCM)", {"Denominator 1", "Denominator 2", 0}, 2},
    {"Factorial n!", {"n (0..69)", 0, 0}, 1},
    {"Power x^y", {"x (base)", "y (exponent)", 0}, 2},
    {"Square root", {"x", 0, 0}, 1},
    {"Sine (deg)", {"Angle (deg)", 0, 0}, 1},
    {"Cosine (deg)", {"Angle (deg)", 0, 0}, 1},
    {"Tangent (deg)", {"Angle (deg)", 0, 0}, 1},
    {"Natural logarithm", {"x", 0, 0}, 1},
    {"Log base 10", {"x", 0, 0}, 1},
    {"Absolute value", {"x", 0, 0}, 1},
    {"Percent x / 100", {"x", 0, 0}, 1},
    {"Reciprocal 1/x", {"x", 0, 0}, 1},
    {"Constant pi", {0, 0, 0}, 0},
    {"Constant e", {0, 0, 0}, 0},
};
static const char *const science_title_pl[SciCount] = {"Rownanie kwadratowe",
                                                       "Wspolny mianownik",
                                                       "Silnia n!",
                                                       "Potega x^y",
                                                       "Pierwiastek",
                                                       "Sinus (stopnie)",
                                                       "Cosinus (stopnie)",
                                                       "Tangens (stopnie)",
                                                       "Logarytm naturalny",
                                                       "Logarytm dziesietny",
                                                       "Wartosc bezwzgledna",
                                                       "Procent x / 100",
                                                       "Odwrotnosc 1/x",
                                                       "Stala pi",
                                                       "Stala e"};
static const char *const science_fields_pl[SciCount][3] = {
    {"a (x^2)", "b (x)", "c (stala)"},
    {"Mianownik 1", "Mianownik 2", 0},
    {"n (0..69)", 0, 0},
    {"x (podstawa)", "y (wykladnik)", 0},
    {"x", 0, 0},
    {"Kat (stopnie)", 0, 0},
    {"Kat (stopnie)", 0, 0},
    {"Kat (stopnie)", 0, 0},
    {"x", 0, 0},
    {"x", 0, 0},
    {"x", 0, 0},
    {"x", 0, 0},
    {"x", 0, 0},
    {0, 0, 0},
    {0, 0, 0},
};
static const char *local_key(Calculator *app, const char *key) {
    if (!app->polish)
        return key;
    if (!strcmp(key, "BACK") || !strcmp(key, "Back"))
        return "WROC";
    if (!strcmp(key, "BASE"))
        return "TRYB";
    if (!strcmp(key, "UNIT"))
        return "JEDN";
    if (!strcmp(key, "CLR"))
        return "C";
    if (!strcmp(key, "DEL"))
        return "<";
    return key;
}
static const char *const smd_labels[4][4] = {
    {"7", "8", "9", "R"},
    {"4", "5", "6", "C"},
    {"1", "2", "3", "<"},
    {"0", "=", "Back", "R/C"},
};
static void right_text(Canvas *c, uint8_t x, uint8_t y, const char *s, uint8_t max) {
    size_t len = strlen(s);
    while (len > 0 && canvas_string_width(c, s) > max) {
        ++s;
        --len;
    }
    canvas_draw_str(c, x - canvas_string_width(c, s), y, s);
}
static void grid(Canvas *c, Calculator *app, bool functions) {
    canvas_set_font(c, FontSecondary);
    unsigned cols = functions ? 5 : 6;
    for (unsigned r = 0; r < 4; r++)
        for (unsigned k = 0; k < cols; k++) {
            unsigned x = 128 * k / cols, y = 20 + r * 11, w = 128 * (k + 1) / cols - x;
            bool selected = r == app->row && k == app->col;
            canvas_set_color(c, ColorBlack);
            if (selected)
                canvas_draw_rbox(c, x, y, w - 1, 11, 2);
            else
                canvas_draw_rframe(c, x, y, w - 1, 11, 2);
            canvas_set_color(c, selected ? ColorWhite : ColorBlack);
            canvas_draw_str_aligned(c, x + (w - 1) / 2, y + 6, AlignCenter, AlignCenter,
                                    local_key(app, functions ? fn_labels[r][k] : labels[r][k]));
        }
    canvas_set_color(c, ColorBlack);
}
static void item(Canvas *c, const char *s, unsigned line, bool sel) {
    unsigned y = 12 + line * 10;
    canvas_set_color(c, ColorBlack);
    if (sel)
        canvas_draw_box(c, 0, y, 128, 10);
    canvas_set_color(c, sel ? ColorWhite : ColorBlack);
    canvas_draw_str(c, 3, y + 8, s);
    canvas_set_color(c, ColorBlack);
}
static void science_grid(Canvas *c, Calculator *app) {
    canvas_set_font(c, FontSecondary);
    for (unsigned r = 0; r < 4; r++)
        for (unsigned k = 0; k < 5; k++) {
            unsigned x = 128 * k / 5, y = 20 + r * 11, w = 128 * (k + 1) / 5 - x;
            bool selected = r == app->row && k == app->col;
            canvas_set_color(c, ColorBlack);
            if (selected)
                canvas_draw_rbox(c, x, y, w - 1, 11, 2);
            else
                canvas_draw_rframe(c, x, y, w - 1, 11, 2);
            canvas_set_color(c, selected ? ColorWhite : ColorBlack);
            canvas_draw_str_aligned(
                c, x + (w - 1) / 2, y + 6, AlignCenter, AlignCenter,
                local_key(app, app->page == PageLabInput ? elec_labels[r][k] : lab_labels[r][k]));
        }
    canvas_set_color(c, ColorBlack);
}
static const char *base_name(unsigned base) {
    return base == 16 ? "HEX" : base == 2 ? "BIN" : "DEC";
}
static unsigned next_base(unsigned base) { return base == 10 ? 16 : base == 16 ? 2 : 10; }
static unsigned previous_base(unsigned base) { return base == 10 ? 2 : base == 2 ? 16 : 10; }
static unsigned prog_rows(unsigned base) { return base == 2 ? 2 : 4; }
static unsigned prog_cols(unsigned base) { return base == 2 ? 3 : base == 10 ? 4 : 5; }
static const char *prog_key(unsigned base, unsigned row, unsigned col) {
    return base == 2    ? bin_labels[row][col]
           : base == 10 ? dec_labels[row][col]
                        : hex_labels[row][col];
}
static void tabs(Canvas *c, unsigned base) {
    const unsigned modes[3] = {10, 16, 2};
    canvas_set_font(c, FontSecondary);
    for (unsigned i = 0; i < 3; i++) {
        int x = (int)i * 43;
        bool active = base == modes[i];
        canvas_set_color(c, ColorBlack);
        if (active)
            canvas_draw_rbox(c, x, 0, 42, 11, 2);
        else
            canvas_draw_rframe(c, x, 0, 42, 11, 2);
        canvas_set_color(c, active ? ColorWhite : ColorBlack);
        canvas_draw_str_aligned(c, x + 21, 5, AlignCenter, AlignCenter, base_name(modes[i]));
    }
    canvas_set_color(c, ColorBlack);
}
static void prog_grid(Canvas *c, Calculator *app) {
    unsigned rows = prog_rows(app->base), cols = prog_cols(app->base);
    unsigned h = 44 / rows;
    canvas_set_font(c, FontSecondary);
    for (unsigned r = 0; r < rows; r++)
        for (unsigned k = 0; k < cols; k++) {
            unsigned x = 128 * k / cols, y = 20 + r * h;
            unsigned width = 128 * (k + 1) / cols - x;
            bool selected = r == app->row && k == app->col;
            canvas_set_color(c, ColorBlack);
            if (selected)
                canvas_draw_rbox(c, x, y, width - 1, h, 2);
            else
                canvas_draw_rframe(c, x, y, width - 1, h, 2);
            canvas_set_color(c, selected ? ColorWhite : ColorBlack);
            canvas_draw_str_aligned(c, x + (width - 1) / 2, y + h / 2 + 1, AlignCenter, AlignCenter,
                                    local_key(app, prog_key(app->base, r, k)));
        }
    canvas_set_color(c, ColorBlack);
}
static void result_center(Canvas *c, const char *s, int y) {
    canvas_draw_str_aligned(c, 64, y, AlignCenter, AlignCenter, s);
}
static void prog_result(Canvas *c, Calculator *app) {
    tabs(c, app->result_base);
    char digits[BASE_CAP], buf[BASE_CAP], line[32];
    base_format(app->prog_value, app->result_base, digits);
    unsigned len = strlen(digits);
    canvas_set_font(c, FontSecondary);
    if (app->result_base == 2) {
        unsigned pad = (4 - len % 4) % 4;
        memset(buf, '0', pad);
        memcpy(buf + pad, digits, len + 1);
        len += pad;
        unsigned lines = (len + 15) / 16;
        unsigned first_y = 16 + (4 - lines) * 5;
        for (unsigned off = 0, row = 0; off < len; off += 16, row++) {
            unsigned j = 0;
            for (unsigned i = off; i < len && i < off + 16; i++) {
                if (i != off && (i - off) % 4 == 0)
                    line[j++] = ' ';
                line[j++] = buf[i];
            }
            line[j] = 0;
            result_center(c, line, first_y + row * 10);
        }
    } else {
        unsigned group = app->result_base == 16 ? 4 : 3;
        unsigned j = 0;
        for (unsigned i = 0; i < len; i++) {
            if (i && ((len - i) % group == 0))
                buf[j++] = ' ';
            buf[j++] = digits[i];
        }
        buf[j] = 0;
        canvas_set_font(c, FontPrimary);
        if (canvas_string_width(c, buf) <= 124)
            result_center(c, buf, 33);
        else {
            unsigned half = j / 2;
            while (half < j && buf[half] != ' ')
                half++;
            if (half == j)
                half = j / 2;
            memcpy(line, buf, half);
            line[half] = 0;
            result_center(c, line, 25);
            result_center(c, buf + half + (buf[half] == ' '), 39);
        }
        canvas_set_font(c, FontSecondary);
        result_center(c, tr(app, "unsigned 64-bit", "64-bit bez znaku"), 49);
    }
    canvas_set_font(c, FontSecondary);
    canvas_draw_line(c, 0, 54, 127, 54);
    result_center(c, tr(app, "< > base    OK edit", "< > tryb  OK edytuj"), 60);
}
static void draw(Canvas *c, void *ctx) {
    Calculator *app = ctx;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    switch (app->page) {
    case PageTools: {
        canvas_draw_str(c, 2, 8, "DR.MOSFET - MENU");
        unsigned first = app->menu >= 5 ? 1 : 0;
        for (unsigned i = 0; i < 5; i++)
            item(c, app->polish ? tools_pl[first + i] : tools_labels[first + i], i,
                 app->menu == first + i);
        break;
    }
    case PageScienceMenu: {
        canvas_draw_str(c, 2, 8, tr(app, "SCIENCE (DEG)", "NAUKOWY (DEG)"));
        char index[16];
        snprintf(index, sizeof index, "%u/%u", app->science_index + 1, (unsigned)SciCount + 1);
        right_text(c, 127, 8, index, 48);
        unsigned first = app->science_index < 5 ? 0 : app->science_index - 4;
        for (unsigned i = 0; i < 5 && first + i <= SciCount; i++) {
            const char *label =
                first + i == SciCount
                    ? tr(app, "Advanced functions", "Zaawansowane")
                    : (app->polish ? science_title_pl[first + i] : science_forms[first + i].title);
            item(c, label, i, app->science_index == first + i);
        }
        break;
    }
    case PageScienceInput: {
        const ScienceForm *sf = &science_forms[app->science_index];
        canvas_draw_str(c, 1, 7,
                        app->polish ? science_fields_pl[app->science_index][app->field]
                                    : sf->field[app->field]);
        char step[16];
        snprintf(step, sizeof step, app->polish ? "%u/%u = dalej" : "%u/%u = next", app->field + 1,
                 sf->n);
        right_text(c, 127, 7, app->status ? local_status(app, app->status) : step, 55);
        canvas_draw_line(c, 0, 9, 127, 9);
        canvas_set_font(c, FontPrimary);
        right_text(c, 127, 18, app->scratch[0] ? app->scratch : "0", 126);
        science_grid(c, app);
        break;
    }
    case PageScienceResult:
        canvas_draw_str(c, 2, 8,
                        app->polish ? science_title_pl[app->science_index]
                                    : science_forms[app->science_index].title);
        canvas_draw_line(c, 0, 11, 127, 11);
        if (app->status) {
            canvas_set_font(c, FontPrimary);
            result_center(c, local_status(app, app->status), 32);
        } else if (app->science_index == SciLcm) {
            canvas_set_font(c, FontSecondary);
            canvas_draw_str(c, 2, 22, tr(app, "LCM:", "NWW:"));
            right_text(c, 126, 22, app->science_text[0], 95);
            canvas_draw_str(c, 2, 34, "d1 x");
            right_text(c, 126, 34, app->science_text[1], 95);
            canvas_draw_str(c, 2, 46, "d2 x");
            right_text(c, 126, 46, app->science_text[2], 95);
        } else if (app->science_index == SciQuadratic) {
            canvas_set_font(c, FontSecondary);
            canvas_draw_str(c, 2, 22, "Delta:");
            right_text(c, 126, 22, app->science_text[0], 85);
            if (app->science_result.count == 3) {
                canvas_draw_str(c, 2, 34, "x1:");
                right_text(c, 126, 34, app->science_text[1], 99);
                canvas_draw_str(c, 2, 46, "x2:");
                right_text(c, 126, 46, app->science_text[2], 99);
            } else
                result_center(c, tr(app, "No real roots", "Brak rzeczyw. rozw."), 38);
        } else {
            canvas_set_font(c, FontPrimary);
            result_center(c, app->science_text[0], 32);
            canvas_set_font(c, FontSecondary);
            result_center(c, tr(app, "Saved to Ans", "Zapisano w Ans"), 46);
        }
        canvas_set_font(c, FontSecondary);
        canvas_draw_line(c, 0, 53, 127, 53);
        result_center(c, tr(app, "OK again | Back menu", "OK ponow | Wroc"), 60);
        break;
    case PageLab: {
        canvas_draw_str(c, 2, 8, tr(app, "ELECTRONICS", "ELEKTRONIKA"));
        unsigned first = app->formula < 5 ? 0 : app->formula - 4;
        for (unsigned i = 0; i < 5 && first + i < LAB_COUNT; i++)
            item(c, app->polish ? lab_title_pl[first + i] : lab_formulas[first + i].title, i,
                 app->formula == first + i);
        break;
    }
    case PageLabInput: {
        const char *fld = app->polish ? lab_fields_pl[app->formula][app->field]
                                      : lab_formulas[app->formula].inputs[app->field];
        LabUnitKind uk = lab_unit_kind(lab_formulas[app->formula].inputs[app->field]);
        char field_label[32];
        if (uk != LabUnitNone) {
            const char *bracket = strchr(fld, '[');
            unsigned n = bracket ? (unsigned)(bracket - fld) : strlen(fld);
            snprintf(field_label, sizeof field_label, "%.*s[%s]", (int)n, fld,
                     lab_unit_name(uk, app->unit_choice));
        } else
            snprintf(field_label, sizeof field_label, "%s", fld);
        canvas_draw_str(c, 1, 7, field_label);
        right_text(c, 127, 7,
                   app->status ? local_status(app, app->status) : tr(app, "= next", "= dalej"), 42);
        canvas_draw_line(c, 0, 9, 127, 9);
        canvas_set_font(c, FontPrimary);
        right_text(c, 127, 20, app->scratch[0] ? app->scratch : "0", 126);
        science_grid(c, app);
        break;
    }
    case PageLabResult:
        canvas_draw_str(
            c, 2, 8, app->polish ? lab_title_pl[app->formula] : lab_formulas[app->formula].title);
        canvas_draw_line(c, 0, 11, 127, 11);
        canvas_set_font(c, FontPrimary);
        right_text(c, 126, 30, local_status(app, app->lab_result), 126);
        canvas_set_font(c, FontSecondary);
        if (!app->status)
            canvas_draw_str(c, 2, 42, lab_formulas[app->formula].unit);
        canvas_draw_str(c, 2, 60, tr(app, "OK=again  Back=menu", "OK=ponow  Wroc"));
        break;
    case PageSmd:
        canvas_draw_str(c, 1, 7,
                        app->smd_cap ? tr(app, "C CODE 3 DIGIT", "C KOD 3 CYFRY")
                                     : tr(app, "R SMD 3/4", "R SMD 3/4"));
        right_text(c, 127, 7, app->smd_code[0] ? app->smd_code : "---", 42);
        canvas_draw_line(c, 0, 9, 127, 9);
        canvas_set_font(c, FontPrimary);
        right_text(c, 127, 20, local_status(app, app->smd_result), 126);
        canvas_set_font(c, FontSecondary);
        for (unsigned r = 0; r < 4; r++)
            for (unsigned k = 0; k < 4; k++) {
                if (!smd_labels[r][k][0])
                    continue;
                uint8_t x = (uint8_t)(k * 32), y = (uint8_t)(22 + r * 10);
                bool selected = r == app->row && k == app->col;
                canvas_set_color(c, ColorBlack);
                if (selected)
                    canvas_draw_box(c, x, y, 31, 10);
                else
                    canvas_draw_frame(c, x, y, 31, 10);
                canvas_set_color(c, selected ? ColorWhite : ColorBlack);
                canvas_draw_str_aligned(c, x + 15, y + 5, AlignCenter, AlignCenter,
                                        local_key(app, smd_labels[r][k]));
            }
        canvas_set_color(c, ColorBlack);
        break;
    case PageProg:
        tabs(c, app->base);
        if (app->status) {
            canvas_set_font(c, FontSecondary);
            result_center(c, local_status(app, app->status), 15);
        } else {
            canvas_set_font(c, FontPrimary);
            right_text(c, 125, 19, app->prog[0] ? app->prog : "0", 124);
        }
        prog_grid(c, app);
        break;
    case PageProgResult:
        prog_result(c, app);
        break;
    default:
        right_text(c, 127, 8, app->expr[0] ? app->expr : "0", 126);
        canvas_draw_line(c, 0, 10, 127, 10);
        canvas_draw_str(c, 1, 18, "=");
        canvas_set_font(c, FontPrimary);
        right_text(c, 127, 19, local_status(app, app->result), 112);
        grid(c, app, app->page == PageScience);
        break;
    }
    furi_mutex_release(app->lock);
}
static void input(InputEvent *event, void *ctx) {
    Calculator *app = ctx;
    furi_message_queue_put(app->queue, event, 0);
}
static void reset(Calculator *app) {
    app->expr[0] = 0;
    strcpy(app->result, "0");
    app->evaluated = false;
    app->error = false;
}
static void preview(Calculator *app) {
    double v = 0;
    if (!app->expr[0])
        strcpy(app->result, "0");
    else if (calc_eval(app->expr, &v) == CalcOk)
        calc_format(v, app->result);
    else
        strcpy(app->result, "...");
}
static void erase(Calculator *app) {
    size_t len = strlen(app->expr);
    if (len)
        app->expr[len - 1] = 0;
    app->evaluated = false;
    app->error = false;
    preview(app);
}
static void home(Calculator *app) {
    app->page = PageCalc;
    app->row = app->saved_row;
    app->col = app->saved_col;
}
static void open_tools(Calculator *app) {
    if (app->page == PageCalc) {
        app->saved_row = app->row;
        app->saved_col = app->col;
    }
    app->page = PageTools;
    app->menu = 0;
    app->status = 0;
}
static void science_finish(Calculator *app) {
    CalcStatus s = calc_science((ScienceKind)app->science_index, app->values, &app->science_result);
    app->status = s == CalcOk ? 0 : calc_error(s);
    if (s == CalcDomain && app->science_index == SciQuadratic && app->values[0] == 0)
        app->status = "a must not be 0";
    if (s == CalcOk) {
        for (unsigned i = 0; i < app->science_result.count; i++) {
            if (app->science_index == SciLcm) {
                char exact[BASE_CAP];
                base_format((uint64_t)app->science_result.value[i], 10, exact);
                strcpy(app->science_text[i], exact);
            } else
                calc_format(app->science_result.value[i], app->science_text[i]);
        }
        if (app->science_index != SciQuadratic)
            strcpy(app->ans, app->science_text[0]);
    }
    app->page = PageScienceResult;
}
static void science_begin(Calculator *app) {
    if (app->science_index == SciCount) {
        app->page = PageScience;
        app->row = 0;
        app->col = 0;
        return;
    }
    app->page = PageScienceInput;
    app->field = 0;
    memset(app->values, 0, sizeof(app->values));
    app->scratch[0] = 0;
    app->status = 0;
    app->row = 3;
    app->col = 0;
    if (!science_forms[app->science_index].n)
        science_finish(app);
}
static void science_next(Calculator *app) {
    double value = 0;
    CalcStatus s = calc_eval(app->scratch, &value);
    if (s != CalcOk) {
        app->status = calc_error(s);
        return;
    }
    app->values[app->field++] = value;
    app->scratch[0] = 0;
    app->status = 0;
    if (app->field >= science_forms[app->science_index].n)
        science_finish(app);
}
static void lab_begin(Calculator *app) {
    app->page = PageLabInput;
    app->field = 0;
    app->scratch[0] = 0;
    app->status = 0;
    app->row = 3;
    app->col = 0;
    app->unit_choice = 0;
}
static void lab_next(Calculator *app) {
    double value = 0;
    CalcStatus s = calc_eval(app->scratch, &value);
    if (s != CalcOk) {
        app->status = calc_error(s);
        return;
    }
    if (value < 0) {
        app->status = "POSITIVE";
        return;
    }
    value = lab_unit_scale(lab_unit_kind(lab_formulas[app->formula].inputs[app->field]),
                           app->unit_choice, value);
    app->values[app->field++] = value;
    app->scratch[0] = 0;
    app->status = 0;
    app->unit_choice = 0;
    if (app->field < lab_formulas[app->formula].n)
        return;
    s = lab_calculate(app->formula, app->values, &value);
    app->status = s == CalcOk ? 0 : calc_error(s);
    if (s == CalcOk) {
        calc_format(value, app->lab_result);
        strcpy(app->ans, app->lab_result);
    } else
        strcpy(app->lab_result, app->status);
    app->page = PageLabResult;
}
static void erase_text(char *s) {
    size_t n = strlen(s);
    if (n)
        s[n - 1] = 0;
}
static void smd_update(Calculator *app) {
    double ohms = 0;
    CalcStatus s =
        app->smd_cap ? cap_decode(app->smd_code, &ohms) : smd_decode(app->smd_code, &ohms);
    if (s == CalcOk) {
        if (app->smd_cap)
            cap_format(ohms, app->smd_result);
        else
            smd_format(ohms, app->smd_result);
        calc_format(ohms, app->ans);
    } else
        strcpy(app->smd_result, strlen(app->smd_code) < 3 ? "Enter code" : "BAD CODE");
}
static void smd_select(Calculator *app, const char *key) {
    if (!strcmp(key, "Back")) {
        open_tools(app);
        return;
    }
    if (!strcmp(key, "R/C")) {
        app->smd_cap = !app->smd_cap;
        app->smd_code[0] = 0;
        smd_update(app);
        return;
    }
    if (!strcmp(key, "C"))
        app->smd_code[0] = 0;
    else if (!strcmp(key, "<"))
        erase_text(app->smd_code);
    else if (strcmp(key, "=") && key[0]) {
        size_t n = strlen(app->smd_code);
        if (n < (app->smd_cap ? 3 : 4)) {
            app->smd_code[n] = key[0];
            app->smd_code[n + 1] = 0;
        } else {
            strcpy(app->smd_result, "FULL (C)");
            return;
        }
    }
    smd_update(app);
}
static void prog_change_base(Calculator *app, unsigned target) {
    uint64_t n = 0;
    app->status = 0;
    if (app->prog[0] && !base_parse(app->prog, app->base, &n)) {
        app->status = "RANGE";
        return;
    }
    app->base = target;
    if (app->prog[0])
        base_format(n, app->base, app->prog);
    app->row = prog_rows(app->base) - 1;
    app->col = 0;
}
static void prog_select(Calculator *app, const char *key) {
    app->status = 0;
    if (!strcmp(key, "CLR")) {
        app->prog[0] = 0;
        return;
    }
    if (!strcmp(key, "<") || !strcmp(key, "DEL")) {
        erase_text(app->prog);
        return;
    }
    if (!strcmp(key, "BACK")) {
        open_tools(app);
        return;
    }
    if (!strcmp(key, "BASE")) {
        prog_change_base(app, next_base(app->base));
        return;
    }
    if (!strcmp(key, "=")) {
        if (!app->prog[0])
            strcpy(app->prog, "0");
        if (base_parse(app->prog, app->base, &app->prog_value)) {
            app->result_base = app->base;
            app->page = PageProgResult;
        } else
            app->status = "RANGE";
        return;
    }
    uint64_t n = 0;
    size_t len = strlen(app->prog);
    size_t add = strlen(key);
    if (len + add >= BASE_CAP) {
        app->status = "FULL";
        return;
    }
    if (!base_parse(key, app->base, &n)) {
        app->status = "BAD DIGIT";
        return;
    }
    memcpy(app->prog + len, key, add + 1);
    if (!base_parse(app->prog, app->base, &n)) {
        app->prog[len] = 0;
        app->status = "RANGE";
    }
}
static void insert_token(Calculator *app, const char *token) {
    if (!strcmp(token, "Ans"))
        token = app->ans;
    char key = token[0];
    if (app->evaluated) {
        if (!app->error) {
            if (key == '+' || key == '-' || key == '*' || key == '/' || key == '^' || key == '!' ||
                key == '%')
                strcpy(app->expr, app->result);
            else
                app->expr[0] = 0;
        }
        app->evaluated = false;
        app->error = false;
        strcpy(app->result, "0");
    }
    size_t len = strlen(app->expr), add = strlen(token);
    if (len + add >= sizeof(app->expr)) {
        strcpy(app->result, "FULL");
        return;
    }
    memcpy(app->expr + len, token, add + 1);
    preview(app);
}
static void evaluate(Calculator *app) {
    if (!app->expr[0])
        return;
    double v = 0;
    CalcStatus s = calc_eval(app->expr, &v);
    app->error = s != CalcOk;
    app->evaluated = true;
    if (s == CalcOk) {
        calc_format(v, app->result);
        strcpy(app->ans, app->result);
    } else
        strcpy(app->result, calc_error(s));
}
static void select_key(Calculator *app) {
    const char *key;
    switch (app->page) {
    case PageTools:
        if (app->menu == 0) {
            app->page = PageScienceMenu;
            app->science_index = 0;
        } else if (app->menu == 1) {
            app->page = PageLab;
            app->formula = 0;
        } else if (app->menu == 2) {
            app->page = PageProg;
            app->row = 3;
            app->col = 0;
            app->base = 10;
            app->prog[0] = 0;
            app->status = 0;
        } else if (app->menu == 3) {
            app->page = PageSmd;
            app->row = 3;
            app->col = 0;
            app->smd_code[0] = 0;
            smd_update(app);
        } else if (app->menu == 4) {
            app->polish = !app->polish;
            save_language(app->polish);
        } else
            home(app);
        break;
    case PageScience:
        key = fn_tokens[app->row][app->col];
        home(app);
        if (strcmp(key, "Back"))
            insert_token(app, key);
        break;
    case PageScienceMenu:
        science_begin(app);
        break;
    case PageScienceInput:
        key = lab_labels[app->row][app->col];
        app->status = 0;
        if (!strcmp(key, "="))
            science_next(app);
        else if (!strcmp(key, "C"))
            app->scratch[0] = 0;
        else if (!strcmp(key, "<"))
            erase_text(app->scratch);
        else {
            size_t n = strlen(app->scratch);
            if (n + 1 < sizeof(app->scratch)) {
                app->scratch[n] = key[0];
                app->scratch[n + 1] = 0;
            } else
                app->status = "FULL";
        }
        break;
    case PageScienceResult:
        science_begin(app);
        break;
    case PageLab:
        lab_begin(app);
        break;
    case PageLabInput:
        key = elec_labels[app->row][app->col];
        app->status = 0;
        if (!strcmp(key, "="))
            lab_next(app);
        else if (!strcmp(key, "UNIT")) {
            LabUnitKind k = lab_unit_kind(lab_formulas[app->formula].inputs[app->field]);
            app->unit_choice = (app->unit_choice + 1) % lab_unit_count(k);
        } else if (!strcmp(key, "C"))
            app->scratch[0] = 0;
        else if (!strcmp(key, "<"))
            erase_text(app->scratch);
        else {
            size_t n = strlen(app->scratch);
            if (n + 1 < sizeof(app->scratch)) {
                app->scratch[n] = key[0];
                app->scratch[n + 1] = 0;
            } else
                app->status = "FULL";
        }
        break;
    case PageLabResult:
        lab_begin(app);
        break;
    case PageProg:
        prog_select(app, prog_key(app->base, app->row, app->col));
        break;
    case PageSmd:
        smd_select(app, smd_labels[app->row][app->col]);
        break;
    case PageProgResult:
        app->page = PageProg;
        break;
    default:
        key = labels[app->row][app->col];
        if (!strcmp(key, "F"))
            open_tools(app);
        else if (!strcmp(key, "C"))
            reset(app);
        else if (!strcmp(key, "="))
            evaluate(app);
        else if (!strcmp(key, "x^2"))
            insert_token(app, "^2");
        else if (!strcmp(key, "sqrt"))
            insert_token(app, "sqrt(");
        else
            insert_token(app, key);
        break;
    }
}
static bool back(Calculator *app) {
    app->status = 0;
    switch (app->page) {
    case PageTools:
        home(app);
        break;
    case PageScience:
        app->page = PageScienceMenu;
        break;
    case PageScienceMenu:
        open_tools(app);
        break;
    case PageScienceInput:
        if (app->scratch[0])
            erase_text(app->scratch);
        else
            app->page = PageScienceMenu;
        break;
    case PageScienceResult:
        app->page = PageScienceMenu;
        break;
    case PageLab:
        open_tools(app);
        break;
    case PageLabInput:
        if (app->scratch[0])
            erase_text(app->scratch);
        else
            app->page = PageLab;
        break;
    case PageLabResult:
        app->page = PageLab;
        break;
    case PageProg:
        if (app->prog[0])
            erase_text(app->prog);
        else
            open_tools(app);
        break;
    case PageProgResult:
        app->page = PageProg;
        break;
    case PageSmd:
        if (app->smd_code[0]) {
            erase_text(app->smd_code);
            smd_update(app);
        } else
            open_tools(app);
        break;
    default:
        if (app->expr[0])
            erase(app);
        else
            return false;
        break;
    }
    return true;
}
static void navigate(Calculator *app, InputKey key) {
    if (app->page == PageTools || app->page == PageLab || app->page == PageScienceMenu) {
        unsigned *i = app->page == PageTools         ? &app->menu
                      : app->page == PageScienceMenu ? &app->science_index
                                                     : &app->formula;
        unsigned n = app->page == PageTools         ? 6
                     : app->page == PageScienceMenu ? (unsigned)SciCount + 1
                                                    : LAB_COUNT;
        if (key == InputKeyUp)
            *i = (*i + n - 1) % n;
        if (key == InputKeyDown)
            *i = (*i + 1) % n;
        return;
    }
    if (app->page == PageLabResult || app->page == PageScienceResult)
        return;
    if (app->page == PageProgResult) {
        if (key == InputKeyRight || key == InputKeyDown)
            app->result_base = next_base(app->result_base);
        if (key == InputKeyLeft || key == InputKeyUp)
            app->result_base = previous_base(app->result_base);
        return;
    }
    if (app->page == PageProg) {
        unsigned rows = prog_rows(app->base), cols = prog_cols(app->base);
        if (key == InputKeyUp)
            app->row = (app->row + rows - 1) % rows;
        if (key == InputKeyDown)
            app->row = (app->row + 1) % rows;
        if (key == InputKeyLeft)
            app->col = (app->col + cols - 1) % cols;
        if (key == InputKeyRight)
            app->col = (app->col + 1) % cols;
        return;
    }
    if (key == InputKeyUp)
        app->row = (app->row + 3) % 4;
    if (key == InputKeyDown)
        app->row = (app->row + 1) % 4;
    unsigned cols = app->page == PageSmd ? 4 : app->page == PageCalc ? 6 : 5;
    if (key == InputKeyLeft)
        app->col = (app->col + cols - 1) % cols;
    if (key == InputKeyRight)
        app->col = (app->col + 1) % cols;
}
int32_t drmosfet_calculator_app(void *context) {
    UNUSED(context);
    Calculator app = {0};
    app.polish = load_language();
    app.lock = furi_mutex_alloc(FuriMutexTypeNormal);
    app.queue = furi_message_queue_alloc(12, sizeof(InputEvent));
    reset(&app);
    strcpy(app.ans, "0");
    app.row = 3;
    app.col = 0;
    ViewPort *vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw, &app);
    view_port_input_callback_set(vp, input, &app);
    Gui *gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    bool running = true;
    InputEvent event;
    while (running) {
        if (furi_message_queue_get(app.queue, &event, FuriWaitForever) != FuriStatusOk)
            continue;
        furi_mutex_acquire(app.lock, FuriWaitForever);
        if (event.type == InputTypeLong && event.key == InputKeyBack)
            running = false;
        else if (event.type == InputTypeLong && app.page == PageProg &&
                 (event.key == InputKeyLeft || event.key == InputKeyRight)) {
            prog_change_base(&app, event.key == InputKeyRight ? next_base(app.base)
                                                              : previous_base(app.base));
        } else if (event.type == InputTypeLong && event.key == InputKeyUp) {
            if (app.page == PageTools)
                home(&app);
            else
                open_tools(&app);
        } else if (event.type == InputTypeLong && event.key == InputKeyOk) {
            if (app.page == PageCalc)
                evaluate(&app);
            else if (app.page == PageLabInput)
                lab_next(&app);
            else if (app.page == PageScienceInput)
                science_next(&app);
            else if (app.page == PageProg)
                prog_select(&app, "=");
            else if (app.page == PageSmd)
                smd_update(&app);
            else
                select_key(&app);
        } else if (event.type == InputTypeShort || event.type == InputTypeRepeat) {
            if (event.key == InputKeyOk && event.type == InputTypeShort)
                select_key(&app);
            else if (event.key == InputKeyBack && event.type == InputTypeShort)
                running = back(&app);
            else
                navigate(&app, event.key);
        }
        furi_mutex_release(app.lock);
        if (running)
            view_port_update(vp);
    }
    view_port_enabled_set(vp, false);
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app.queue);
    furi_mutex_free(app.lock);
    return 0;
}
