#include "calc.h"
#include "lab.h"
#include "study.h"
#include "study_asset.h"
#include "bigint.h"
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
    PageSmd,
    PageStudyGroups,
    PageStudyOps,
    PageStudyAction,
    PageStudyFormula,
    PageStudyLegend,
    PageStudyDescription,
    PageBigResult
} Page;
typedef struct {
    FuriMutex* lock;
    FuriMessageQueue* queue;
    char expr[CALC_EXPR_CAP];
    char result[CALC_OUT_CAP];
    unsigned row, col, saved_row, saved_col;
    Page page;
    StudyKind study_kind;
    StudyCategory study_category;
    unsigned group_index, op_index, action_index, study_page;
    unsigned text_ordinal;
    bool text_cached, text_ok, text_polish, text_example;
    char text_first[STUDY_RECORD_CAP], text_second[STUDY_RECORD_CAP];
    unsigned menu, formula, field, base, result_base, unit_choice;
    bool smd_cap;
    bool physics, thermal;
    unsigned form_units[3], lab_freq_unit;
    char form_text[4][CALC_EXPR_CAP];
    char lab_received[CALC_OUT_CAP], lab_shift[CALC_OUT_CAP];
    bool polish;
    double values[4];
    char scratch[CALC_EXPR_CAP], lab_result[CALC_OUT_CAP], prog[BASE_CAP];
    const char* status;
    uint64_t prog_value;
    char smd_code[5], smd_result[CALC_OUT_CAP];
    unsigned science_index;
    ScienceResult science_result;
    char science_text[4][CALC_OUT_CAP];
    char big_text[BIG_DEC_CAP];
    unsigned big_scroll;
    char ans[CALC_OUT_CAP];
    bool evaluated;
    bool error;
    bool ok_held;
} Calculator;

static const char* const labels[4][6] = {
    {"7", "8", "9", "/", "^", "C"},
    {"4", "5", "6", "*", "(", ")"},
    {"1", "2", "3", "-", "x^2", "sqrt"},
    {"0", ".", "=", "+", "cbrt", "Ans"},
};
static const char* const fn_labels[4][5] = {
    {"!", "^", "sqrt", "cbrt", "%"},
    {"sin", "cos", "tan", "ln", "log"},
    {"D", "X1", "X2", ",", "abs"},
    {"pi", "e", "1/x", "Ans", "Back"},
};
static const char* const fn_tokens[4][5] = {
    {"!", "^", "sqrt(", "cbrt(", "%"},
    {"sin(", "cos(", "tan(", "ln(", "log("},
    {"D(", "X1(", "X2(", ",", "abs("},
    {"pi", "e", "^(-1)", "Ans", "Back"},
};
static const char* const hex_labels[4][5] = {
    {"7", "8", "9", "A", "B"},
    {"4", "5", "6", "C", "D"},
    {"1", "2", "3", "E", "F"},
    {"0", "BASE", "<", "CLR", "="},
};
static const char* const dec_labels[4][4] = {
    {"7", "8", "9", "CLR"},
    {"4", "5", "6", "DEL"},
    {"1", "2", "3", "BASE"},
    {"0", "00", "=", "BACK"},
};
static const char* const bin_labels[2][3] = {
    {"0", "1", "BASE"},
    {"CLR", "DEL", "="},
};
static const char* const elec_labels[4][5] = {
    {"7", "8", "9", "/", "C"},
    {"4", "5", "6", "*", "UNIT"},
    {"1", "2", "3", "-", "("},
    {"0", ".", "=", "+", ")"},
};
static const char* const lab_labels[4][5] = {
    {"7", "8", "9", "/", "C"},
    {"4", "5", "6", "*", "<"},
    {"1", "2", "3", "-", "("},
    {"0", ".", "=", "+", ")"},
};
static const char* const tools_labels[8] = {
    "Calculator",
    "Mathematics",
    "Electronics",
    "Physics & waves",
    "Heat",
    "Programmer",
    "SMD R/C",
    "Language: EN"};
static const char* const tools_pl[8] = {
    "Kalkulator",
    "Matematyka",
    "Elektronika",
    "Fizyka i fale",
    "Cieplo",
    "Programista",
    "Kody SMD R/C",
    "Jezyk: PL"};
static const char* const lab_title_pl[LAB_COUNT] = {
    "Ohm: U = R*I",       "Ohm: I = U/R",        "Ohm: R = U/I",        "Moc P = U*I",
    "Dzielnik napiecia",  "Rezystor LED",        "Moc rezystora LED",   "Stala czasowa RC",
    "Czestotliwosc RC",   "R rownolegly",        "R szeregowy",         "Moc U^2/R",
    "Moc I^2*R",          "Dzielnik: oblicz R1", "Dzielnik: oblicz R2", "C rownolegle",
    "C szeregowo",        "Reaktancja Xc",       "Reaktancja Xl",       "Rezonans LC",
    "Wypelnienie PWM",    "Srednia PWM",         "Czestotliwosc 1/T",   "Energia C",
    "Czas pracy baterii", "Wzmocn. U (dB)",      "Wzmocn. P (dB)",      "RLC R krytyczne",
    "Doppler dzwiek",     "Doppler radio",       "Dlugosc fali EM",     "Antena lambda/4",
    "Antena lambda/2",    "Predkosc dzwieku",    "Akwarium: wzrost T",  "Czajnik: czas",
    "Woda: moc grzania",  "Pokoj: dT powietrza", "Pokoj: czas grzania", "Budynek: straty H",
    "Energia grzania",    "Szybko: 80 W/m2",     "Szacunek mocy z m2",  "Sciana: U*A*dT",
    "Budynek: dT netto",  "Czynnik Lorentza",    "Czas obserwatora",    "Czas wlasny",
    "Skrocenie dlugosci", "Energia kin. relat."};
static const char* const lab_fields_pl[LAB_COUNT][3] = {
    {"Rezyst. [ohm]", "Prad [mA]", 0},
    {"Napiecie [V]", "Rezyst. [ohm]", 0},
    {"Napiecie [V]", "Prad [mA]", 0},
    {"Napiecie [V]", "Prad [mA]", 0},
    {"U wej. [V]", "R1 [ohm]", "R2 [ohm]"},
    {"Zasilanie [V]", "LED Vf [V]", "LED I [mA]"},
    {"Zasilanie [V]", "LED Vf [V]", "LED I [mA]"},
    {"Rezyst. [ohm]", "Pojemn. [uF]", 0},
    {"Rezyst. [ohm]", "Pojemn. [uF]", 0},
    {"R1 [ohm]", "R2 [ohm]", 0},
    {"R1 [ohm]", "R2 [ohm]", 0},
    {"Napiecie [V]", "Rezyst. [ohm]", 0},
    {"Prad [mA]", "Rezyst. [ohm]", 0},
    {"U wej. [V]", "U wyj. [V]", "R2 [ohm]"},
    {"U wej. [V]", "U wyj. [V]", "R1 [ohm]"},
    {"C1 [uF]", "C2 [uF]", 0},
    {"C1 [uF]", "C2 [uF]", 0},
    {"Czest. [Hz]", "Pojemn. [uF]", 0},
    {"Czest. [Hz]", "Cewka [mH]", 0},
    {"Cewka [mH]", "Pojemn. [uF]", 0},
    {"Impuls [ms]", "Okres [ms]", 0},
    {"Umax [V]", "Duty [%]", 0},
    {"Okres [ms]", 0, 0},
    {"Pojemn. [uF]", "Napiecie [V]", 0},
    {"Akum. [mAh]", "Prad [mA]", 0},
    {"U wyj. [V]", "U wej. [V]", 0},
    {"Pwy [W]", "Pwe [W]", 0},
    {"Cewka [mH]", "Pojemn. [uF]", 0},
    {"Czest. [Hz]", "Predkosc [m/s]", "Temp [C]"},
    {"Nosna [Hz]", "Predkosc [m/s]", 0},
    {"Czest. [Hz]", 0, 0},
    {"Czest. [Hz]", 0, 0},
    {"Czest. [Hz]", 0, 0},
    {"Temp [C]", 0, 0},
    {"Moc [W]", "Woda [L]", "Czas [s]"},
    {"Moc [W]", "Woda [L]", "Wzrost [C]"},
    {"Woda [L]", "Wzrost [C]", "Czas [s]"},
    {"Moc [W]", "Powietrze [m3]", "Czas [s]"},
    {"Moc [W]", "Powietrze [m3]", "Wzrost [C]"},
    {"Straty H [W/K]", "Roznica [C]", 0},
    {"Moc [W]", "Czas [s]", 0},
    {"Obszar [m2]", 0, 0},
    {"Obszar [m2]", "Wsk. [W/m2]", 0},
    {"U [W/m2K]", "Obszar [m2]", "Roznica [C]"},
    {"Moc netto [W]", "C [Wh/K]", "Czas [s]"},
    {"Predkosc [c]", 0, 0},
    {"Czas wlasny [s]", "Predkosc [c]", 0},
    {"Czas obserw. [s]", "Predkosc [c]", 0},
    {"Dlugosc L0 [m]", "Predkosc [c]", 0},
    {"Masa [kg]", "Predkosc [c]", 0},
};
static const char* tr(Calculator* app, const char* en, const char* pl) {
    return app->polish ? pl : en;
}
static const char* local_status(Calculator* app, const char* s) {
    if(!app->polish || !s) return s;
    if(!strcmp(s, "SYNTAX")) return "SKLADNIA";
    if(!strcmp(s, "DIV/0")) return "DZIEL/0";
    if(!strcmp(s, "RANGE")) return "ZAKRES";
    if(!strcmp(s, "DOMAIN")) return "DZIEDZINA";
    if(!strcmp(s, "FULL") || !strcmp(s, "FULL (C)")) return "PELNY";
    if(!strcmp(s, "BAD DIGIT")) return "ZLA CYFRA";
    if(!strcmp(s, "BAD CODE")) return "ZLY KOD";
    if(!strcmp(s, "Enter code")) return "Wpisz kod";
    if(!strcmp(s, "POSITIVE")) return "DODATNIE";
    if(!strcmp(s, "Integer 0..200")) return "Calkowita 0..200";
    if(!strcmp(s, "k must be <= n")) return "k musi byc <= n";
    if(!strcmp(s, "a must not be 0")) return "a nie moze byc 0";
    return s;
}
static bool load_language(void) {
    bool pl = false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(storage);
    if(storage_file_open(
           f, "/ext/apps_data/drmosfet_calculator/language.cfg", FSAM_READ, FSOM_OPEN_EXISTING)) {
        char c = 0;
        if(storage_file_read(f, &c, 1) == 1 && (c == 'E' || c == 'P')) pl = c == 'P';
        storage_file_close(f);
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return pl;
}
static void save_language(bool pl) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, "/ext/apps_data/drmosfet_calculator");
    File* f = storage_file_alloc(storage);
    if(storage_file_open(
           f, "/ext/apps_data/drmosfet_calculator/language.cfg", FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        char c = pl ? 'P' : 'E';
        storage_file_write(f, &c, 1);
        storage_file_close(f);
    }
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}
typedef struct {
    const char* title;
    const char* field[4];
    unsigned n;
} ScienceForm;
static const ScienceForm science_forms[SciCount] = {
    {"Real roots", {"a (x^2)", "b (x)", "c (constant)"}, 3},
    {"Cardano: x^3+px+q", {"p (x)", "q (constant)", 0}, 2},
    {"Common denom (LCM)", {"Denominator 1", "Denominator 2", 0}, 2},
    {"Factorial n!", {"n (0..69)", 0, 0}, 1},
    {"Power x^y", {"x (base)", "y (exponent)", 0}, 2},
    {"Square root", {"x", 0, 0}, 1},
    {"Cube root (cbrt)", {"x", 0, 0}, 1},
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
    {"Discriminant (Delta)", {"a (x^2)", "b (x)", "c (constant)"}, 3},
    {"Vertex (p,q)", {"a (x^2)", "b (x)", "c (constant)"}, 3},
    {"Axis of symmetry", {"a (x^2)", "b (x)"}, 2},
    {"Function value f(x)", {"a (x^2)", "b (x)", "c (constant)", "x (argument)"}, 4},
    {"Exact factorial n!", {"n (0..200)"}, 1},
    {"Permutations P(n,k)", {"n (0..200)", "k (0..n)"}, 2},
    {"Combinations C(n,k)", {"n (0..200)", "k (0..n)"}, 2},
};
static const char* const science_title_pl[SciCount] = {
    "Miejsca zerowe",
    "Cardano: x^3+px+q",
    "Wspolny mianownik",
    "Silnia n!",
    "Potega x^y",
    "Pierwiastek kwadrat.",
    "Pierwiastek 3 stopnia",
    "Sinus (stopnie)",
    "Cosinus (stopnie)",
    "Tangens (stopnie)",
    "Logarytm naturalny",
    "Logarytm dziesietny",
    "Wartosc bezwzgledna",
    "Procent x / 100",
    "Odwrotnosc 1/x",
    "Stala pi",
    "Stala e",
    "Delta (wyroznik)",
    "Wierzcholek (p,q)",
    "Os symetrii",
    "Wartosc f(x)",
    "Silnia dokladna n!",
    "Permutacje P(n,k)",
    "Kombinacje C(n,k)"};
static const char* const science_fields_pl[SciCount][4] = {
    {"a (x^2)", "b (x)", "c (stala)"},
    {"p (x)", "q (stala)", 0},
    {"Mianownik 1", "Mianownik 2", 0},
    {"n (0..69)", 0, 0},
    {"x (podstawa)", "y (wykladnik)", 0},
    {"x", 0, 0},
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
    {"a (x^2)", "b (x)", "c (stala)"},
    {"a (x^2)", "b (x)", "c (stala)"},
    {"a (x^2)", "b (x)"},
    {"a (x^2)", "b (x)", "c (stala)", "x (argument)"},
    {"n (0..200)"},
    {"n (0..200)", "k (0..n)"},
    {"n (0..200)", "k (0..n)"},
};
static const char* local_key(Calculator* app, const char* key) {
    if(!app->polish) return key;
    if(!strcmp(key, "BACK") || !strcmp(key, "Back")) return "WROC";
    if(!strcmp(key, "BASE")) return "TRYB";
    if(!strcmp(key, "UNIT")) return "JEDN";
    if(!strcmp(key, "CLR")) return "C";
    if(!strcmp(key, "DEL")) return "<";
    return key;
}
static const char* const smd_labels[4][4] = {
    {"7", "8", "9", "R"},
    {"4", "5", "6", "C"},
    {"1", "2", "3", "<"},
    {"0", "=", "Back", "R/C"},
};
static void right_text(Canvas* c, uint8_t x, uint8_t y, const char* s, uint8_t max) {
    unsigned original_width = canvas_string_width(c, s);
    unsigned dots_width = canvas_string_width(c, "...");
    bool clipped = original_width > max;
    unsigned allowed = clipped && max > dots_width ? max - dots_width : max;
    while(*s && canvas_string_width(c, s) > allowed)
        ++s;
    unsigned width = canvas_string_width(c, s);
    canvas_draw_str(c, x - width, y, s);
    if(clipped && max > dots_width) canvas_draw_str(c, x - width - dots_width, y, "...");
}
static bool relativity_form(const Calculator* app) {
    return app->formula >= LAB_RELATIVITY_START && app->formula < LAB_COUNT;
}
static bool relativity_time(const Calculator* app) {
    return app->formula == 46 || app->formula == 47;
}
static bool doppler_form(const Calculator* app) {
    return app->formula == 28 || app->formula == 29;
}
static bool doppler_speed(const Calculator* app) {
    return app->page == PageLabInput && doppler_form(app) && app->field == 1;
}
static unsigned default_unit(const Calculator* app) {
    if(app->thermal &&
       lab_unit_kind(lab_formulas[app->formula].inputs[app->field]) == LabUnitSeconds)
        return 1; // minutes
    if(!app->physics) return 0;
    if(doppler_speed(app)) return 1; // km/h
    if(app->formula >= 29 && app->formula <= 32 && app->field == 0) return 2; // MHz
    return 0;
}
static void draw_form_value(Canvas* c, Calculator* app, const char* label, unsigned count) {
    char step[16];
    snprintf(step, sizeof step, "%u/%u", app->field + 1, count);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 1, 7, label);
    right_text(c, 127, 7, step, 30);
    canvas_draw_line(c, 0, 9, 127, 9);
    const char* hint = app->status ? local_status(app, app->status) :
                       doppler_speed(app) ?
                                     (app->scratch[0] == '-' ? tr(app, "AWAY", "ODDALANIE") :
                                                               tr(app, "TOWARD", "ZBLIZANIE")) :
                       app->field + 1 == count ? tr(app, "= result", "= wynik") :
                                                 tr(app, "= next", "= dalej");
    canvas_draw_str(c, 1, 18, hint);
    unsigned reserved = canvas_string_width(c, hint) + 4;
    unsigned width = reserved < 105 ? 127 - reserved : 22;
    const char* entry = app->scratch[0] ? app->scratch : "0";
    canvas_set_font(c, FontPrimary);
    if(canvas_string_width(c, entry) > width) canvas_set_font(c, FontSecondary);
    right_text(c, 127, 18, entry, width);
}
static void grid(Canvas* c, Calculator* app, bool functions) {
    canvas_set_font(c, FontSecondary);
    unsigned cols = functions ? 5 : 6;
    for(unsigned r = 0; r < 4; r++)
        for(unsigned k = 0; k < cols; k++) {
            unsigned x = 128 * k / cols, y = 20 + r * 11, w = 128 * (k + 1) / cols - x;
            bool selected = r == app->row && k == app->col;
            canvas_set_color(c, ColorBlack);
            if(selected)
                canvas_draw_rbox(c, x, y, w - 1, 11, 2);
            else
                canvas_draw_rframe(c, x, y, w - 1, 11, 2);
            canvas_set_color(c, selected ? ColorWhite : ColorBlack);
            const char* label = functions ? fn_labels[r][k] : labels[r][k];
            if(!functions && (!strcmp(label, "sqrt") || !strcmp(label, "cbrt"))) {
                // Draw the radical ourselves: the LCD font has no reliable Unicode radical.
                unsigned cx = x + (w - 1) / 2;
                bool cube = !strcmp(label, "cbrt");
                unsigned left = cx - (cube ? 1 : 5);
                canvas_draw_line(c, left, y + 5, left + 2, y + 8);
                canvas_draw_line(c, left + 2, y + 8, left + 5, y + 2);
                canvas_draw_line(c, left + 5, y + 2, left + 10, y + 2);
                if(cube) canvas_draw_str_aligned(c, cx - 5, y + 5, AlignCenter, AlignCenter, "3");
            } else {
                canvas_draw_str_aligned(
                    c, x + (w - 1) / 2, y + 6, AlignCenter, AlignCenter, local_key(app, label));
            }
        }
    canvas_set_color(c, ColorBlack);
}
static void item(Canvas* c, const char* s, unsigned line, bool sel) {
    unsigned y = 12 + line * 10;
    canvas_set_color(c, ColorBlack);
    if(sel) canvas_draw_box(c, 0, y, 128, 10);
    canvas_set_color(c, sel ? ColorWhite : ColorBlack);
    canvas_draw_str(c, 3, y + 8, s);
    canvas_set_color(c, ColorBlack);
}
static void science_grid(Canvas* c, Calculator* app) {
    canvas_set_font(c, FontSecondary);
    for(unsigned r = 0; r < 4; r++)
        for(unsigned k = 0; k < 5; k++) {
            unsigned x = 128 * k / 5, y = 20 + r * 11, w = 128 * (k + 1) / 5 - x;
            bool selected = r == app->row && k == app->col;
            canvas_set_color(c, ColorBlack);
            if(selected)
                canvas_draw_rbox(c, x, y, w - 1, 11, 2);
            else
                canvas_draw_rframe(c, x, y, w - 1, 11, 2);
            canvas_set_color(c, selected ? ColorWhite : ColorBlack);
            canvas_draw_str_aligned(
                c,
                x + (w - 1) / 2,
                y + 6,
                AlignCenter,
                AlignCenter,
                doppler_speed(app) && r == 2 && k == 3 ?
                    "+/-" :
                    local_key(
                        app, app->page == PageLabInput ? elec_labels[r][k] : lab_labels[r][k]));
        }
    canvas_set_color(c, ColorBlack);
}
static const char* base_name(unsigned base) {
    return base == 16 ? "HEX" : base == 2 ? "BIN" : "DEC";
}
static unsigned next_base(unsigned base) {
    return base == 10 ? 16 : base == 16 ? 2 : 10;
}
static unsigned previous_base(unsigned base) {
    return base == 10 ? 2 : base == 2 ? 16 : 10;
}
static unsigned prog_rows(unsigned base) {
    return base == 2 ? 2 : 4;
}
static unsigned prog_cols(unsigned base) {
    return base == 2 ? 3 : base == 10 ? 4 : 5;
}
static const char* prog_key(unsigned base, unsigned row, unsigned col) {
    return base == 2  ? bin_labels[row][col] :
           base == 10 ? dec_labels[row][col] :
                        hex_labels[row][col];
}
static void tabs(Canvas* c, unsigned base) {
    const unsigned modes[3] = {10, 16, 2};
    canvas_set_font(c, FontSecondary);
    for(unsigned i = 0; i < 3; i++) {
        int x = (int)i * 43;
        bool active = base == modes[i];
        canvas_set_color(c, ColorBlack);
        if(active)
            canvas_draw_rbox(c, x, 0, 42, 11, 2);
        else
            canvas_draw_rframe(c, x, 0, 42, 11, 2);
        canvas_set_color(c, active ? ColorWhite : ColorBlack);
        canvas_draw_str_aligned(c, x + 21, 5, AlignCenter, AlignCenter, base_name(modes[i]));
    }
    canvas_set_color(c, ColorBlack);
}
static void prog_grid(Canvas* c, Calculator* app) {
    unsigned rows = prog_rows(app->base), cols = prog_cols(app->base);
    unsigned h = 44 / rows;
    canvas_set_font(c, FontSecondary);
    for(unsigned r = 0; r < rows; r++)
        for(unsigned k = 0; k < cols; k++) {
            unsigned x = 128 * k / cols, y = 20 + r * h;
            unsigned width = 128 * (k + 1) / cols - x;
            bool selected = r == app->row && k == app->col;
            canvas_set_color(c, ColorBlack);
            if(selected)
                canvas_draw_rbox(c, x, y, width - 1, h, 2);
            else
                canvas_draw_rframe(c, x, y, width - 1, h, 2);
            canvas_set_color(c, selected ? ColorWhite : ColorBlack);
            canvas_draw_str_aligned(
                c,
                x + (width - 1) / 2,
                y + h / 2 + 1,
                AlignCenter,
                AlignCenter,
                local_key(app, prog_key(app->base, r, k)));
        }
    canvas_set_color(c, ColorBlack);
}
static void result_center(Canvas* c, const char* s, int y) {
    canvas_draw_str_aligned(c, 64, y, AlignCenter, AlignCenter, s);
}
static void prog_result(Canvas* c, Calculator* app) {
    tabs(c, app->result_base);
    char digits[BASE_CAP], buf[BASE_CAP], line[32];
    base_format(app->prog_value, app->result_base, digits);
    unsigned len = strlen(digits);
    canvas_set_font(c, FontSecondary);
    if(app->result_base == 2) {
        unsigned pad = (4 - len % 4) % 4;
        memset(buf, '0', pad);
        memcpy(buf + pad, digits, len + 1);
        len += pad;
        unsigned lines = (len + 15) / 16;
        unsigned first_y = 16 + (4 - lines) * 5;
        for(unsigned off = 0, row = 0; off < len; off += 16, row++) {
            unsigned j = 0;
            for(unsigned i = off; i < len && i < off + 16; i++) {
                if(i != off && (i - off) % 4 == 0) line[j++] = ' ';
                line[j++] = buf[i];
            }
            line[j] = 0;
            result_center(c, line, first_y + row * 10);
        }
    } else {
        unsigned group = app->result_base == 16 ? 4 : 3;
        unsigned j = 0;
        for(unsigned i = 0; i < len; i++) {
            if(i && ((len - i) % group == 0)) buf[j++] = ' ';
            buf[j++] = digits[i];
        }
        buf[j] = 0;
        canvas_set_font(c, FontPrimary);
        if(canvas_string_width(c, buf) <= 124)
            result_center(c, buf, 33);
        else {
            unsigned half = j / 2;
            while(half < j && buf[half] != ' ')
                half++;
            if(half == j) half = j / 2;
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
// Study navigation: category -> group -> operation -> formula/legend/description/calculate.
static const StudyGroup* study_groups(StudyCategory category, unsigned* n) {
    switch(category) {
    case CatScience:
        *n = sizeof(groups_science) / sizeof(groups_science[0]);
        return groups_science;
    case CatElectronics:
        *n = sizeof(groups_electronics) / sizeof(groups_electronics[0]);
        return groups_electronics;
    case CatPhysics:
        *n = sizeof(groups_physics) / sizeof(groups_physics[0]);
        return groups_physics;
    case CatHeat:
        *n = sizeof(groups_heat) / sizeof(groups_heat[0]);
        return groups_heat;
    default:
        *n = sizeof(groups_smd) / sizeof(groups_smd[0]);
        return groups_smd;
    }
}
static const char* study_category_title(Calculator* app) {
    switch(app->study_category) {
    case CatScience:
        return tr(app, "MATHEMATICS", "MATEMATYKA");
    case CatElectronics:
        return tr(app, "ELECTRONICS", "ELEKTRONIKA");
    case CatPhysics:
        return tr(app, "PHYSICS", "FIZYKA");
    case CatHeat:
        return tr(app, "HEAT", "CIEPLO");
    default:
        return tr(app, "SMD CODES", "KODY SMD");
    }
}
static const char* study_op_title(Calculator* app, unsigned id) {
    if(app->study_category == CatScience)
        return id == SciCount ? tr(app, "Expression palette", "Paleta wyrazen") :
               app->polish    ? science_title_pl[id] :
                                science_forms[id].title;
    if(app->study_category == CatSmd)
        return id == 0 ? tr(app, "Resistor", "Rezystor") : tr(app, "Capacitor", "Kondensator");
    return app->polish ? lab_title_pl[id] : lab_formulas[id].title;
}
static const StudyLesson* study_lesson(const Calculator* app) {
    switch(app->study_kind) {
    case StudyLab:
        return &study_lab[app->formula];
    case StudyScience:
        return &study_science[app->science_index];
    case StudyProg:
        return &study_generic[0];
    case StudySmdR:
        return &study_generic[1];
    case StudySmdC:
        return &study_generic[2];
    default:
        return &study_generic[3];
    }
}
static const char* study_title(Calculator* app) {
    if(app->study_kind == StudyLab) return study_op_title(app, app->formula);
    if(app->study_kind == StudyScience) return study_op_title(app, app->science_index);
    if(app->study_kind == StudyProg) return tr(app, "Number bases", "Systemy liczbowe");
    if(app->study_kind == StudySmdR) return tr(app, "SMD resistor", "Rezystor SMD");
    if(app->study_kind == StudySmdC) return tr(app, "SMD capacitor", "Kondensator SMD");
    return tr(app, "Expressions", "Wyrazenia");
}
_Static_assert(LAB_COUNT + SciCount + 4 == STUDY_LESSONS, "asset lesson count");
static unsigned study_ordinal(const Calculator* a) {
    switch(a->study_kind) {
    case StudyLab:
        return a->formula;
    case StudyScience:
        return LAB_COUNT + a->science_index;
    case StudyProg:
        return LAB_COUNT + SciCount;
    case StudySmdR:
        return LAB_COUNT + SciCount + 1;
    case StudySmdC:
        return LAB_COUNT + SciCount + 2;
    default:
        return LAB_COUNT + SciCount + 3;
    }
}
static void study_prepare_text(Calculator* a) {
    unsigned ordinal = study_ordinal(a);
    bool example = a->page == PageStudyDescription;
    if(a->text_cached && a->text_ordinal == ordinal && a->text_polish == a->polish &&
       a->text_example == example)
        return;
    a->text_ordinal = ordinal;
    a->text_polish = a->polish;
    a->text_example = example;
    a->text_cached = true;
    a->text_ok = study_asset_load(ordinal, a->polish, example, a->text_first, a->text_second);
    if(!a->text_ok) {
        strcpy(
            a->text_first,
            tr(a,
               "SD text unavailable.\nCalc still works.",
               "Brak tekstu na SD.\nObliczenia dzialaja."));
        a->text_second[0] = 0;
    }
}
static void study_page_start(Calculator* app, Page page) {
    app->page = page;
    app->study_page = 0;
    app->text_cached = false;
    study_prepare_text(app);
}
static void study_select_operation(Calculator* app, unsigned id) {
    if(app->study_category == CatScience) {
        app->study_kind = id == SciCount ? StudyAdvanced : StudyScience;
        app->science_index = id;
    } else if(app->study_category == CatSmd) {
        app->study_kind = id == 0 ? StudySmdR : StudySmdC;
    } else {
        app->study_kind = StudyLab;
        app->formula = id;
        app->physics = app->study_category == CatPhysics;
        app->thermal = app->study_category == CatHeat;
    }
    app->action_index = 0;
    app->page = PageStudyAction;
}
static void study_bounded(Canvas* c, unsigned x, unsigned y, const char* str, unsigned width) {
    char buf[64];
    snprintf(buf, sizeof buf, "%.63s", str);
    unsigned n = (unsigned)strlen(buf);
    if(canvas_string_width(c, buf) > width && n > 1) {
        do {
            --n;
            buf[n] = 0;
        } while(n > 1 && (unsigned)canvas_string_width(c, buf) + 5u > width);
        buf[n] = '.';
        buf[n + 1] = 0;
    }
    canvas_draw_str(c, x, y, buf);
}
static void study_header(Canvas* c, const char* title, unsigned selected, unsigned count) {
    canvas_set_font(c, FontSecondary);
    char pos[24];
    snprintf(pos, sizeof pos, "%u/%u", selected + 1, count);
    unsigned w = canvas_string_width(c, pos);
    study_bounded(c, 2, 8, title, w < 118 ? 121 - w : 5);
    right_text(c, 127, 8, pos, 40);
    canvas_draw_line(c, 0, 10, 127, 10);
}
static void study_footer(Canvas* c, const char* s) {
    canvas_set_font(c, FontSecondary);
    canvas_draw_line(c, 0, 53, 127, 53);
    result_center(c, s, 61);
}
#define STUDY_VISIBLE    4u
#define STUDY_WIDTH      122u
#define STUDY_TEXT_CHARS 21u
static unsigned study_first(unsigned selected, unsigned count) {
    return selected >= STUDY_VISIBLE ? (selected < count ? selected - 3 : 0) : 0;
}
static void study_scrollbar(Canvas* c, unsigned first, unsigned total) {
    if(total <= STUDY_VISIBLE) return;
    unsigned h = 40 * STUDY_VISIBLE / total;
    if(h < 4) h = 4;
    unsigned y = 12 + (40 - h) * first / (total - STUDY_VISIBLE);
    canvas_set_color(c, ColorBlack);
    canvas_draw_line(c, 127, 12, 127, 51);
    canvas_draw_box(c, 124, y, 3, h);
}
static void draw_study_menu(Canvas* c, Calculator* app) {
    unsigned sel, count, first, n;
    const StudyGroup* groups = study_groups(app->study_category, &n);
    const StudyGroup* g = &groups[app->group_index < n ? app->group_index : 0];
    const char* title;
    const char* const action_en[] = {"Formula + legend", "Description / example", "Calculate"};
    const char* const action_pl[] = {"Wzor i legenda", "Opis / przyklad", "Oblicz"};
    if(app->page == PageTools) {
        title = "DR.MOSFET";
        sel = app->menu;
        count = 8;
    } else if(app->page == PageStudyGroups) {
        title = study_category_title(app);
        sel = app->group_index;
        count = n;
    } else if(app->page == PageStudyOps) {
        title = g->title[app->polish];
        sel = app->op_index;
        count = g->n;
    } else {
        title = study_title(app);
        sel = app->action_index;
        count = 3;
    }
    study_header(c, title, sel, count);
    first = study_first(sel, count);
    for(unsigned i = 0; i < 4 && first + i < count; ++i) {
        unsigned ix = first + i;
        const char* label =
            app->page == PageTools       ? (app->polish ? tools_pl[ix] : tools_labels[ix]) :
            app->page == PageStudyGroups ? groups[ix].title[app->polish] :
            app->page == PageStudyOps    ? study_op_title(app, g->id[ix]) :
                                           (app->polish ? action_pl[ix] : action_en[ix]);
        unsigned y = 12 + i * 10;
        bool selected = ix == sel;
        if(selected) canvas_draw_box(c, 0, y, count > 4 ? 123 : 128, 10);
        canvas_set_color(c, selected ? ColorWhite : ColorBlack);
        study_bounded(c, 3, y + 8, label, count > 4 ? 118 : 122);
        canvas_set_color(c, ColorBlack);
    }
    study_scrollbar(c, first, count);
    study_footer(c, tr(app, "OK select | Back", "OK wybierz | Wroc"));
}
// One scrollable document for formula and legend, one for examples.
typedef struct {
    Canvas* c;
    unsigned row, top;
} StudyDocument;
static bool doc_visible(const StudyDocument* d, unsigned row) {
    return d->c && row >= d->top && row < d->top + STUDY_VISIBLE;
}
static unsigned doc_y(const StudyDocument* d, unsigned row) {
    return 12 + 10 * (row - d->top);
}
static void doc_line(StudyDocument* d, const char* line, bool center) {
    if(doc_visible(d, d->row)) {
        unsigned w = canvas_string_width(d->c, line);
        if(center && w <= STUDY_WIDTH)
            canvas_draw_str(d->c, (STUDY_WIDTH - w) / 2, doc_y(d, d->row) + 8, line);
        else
            study_bounded(d->c, 2, doc_y(d, d->row) + 8, line, STUDY_WIDTH - 2);
    }
    ++d->row;
}
static void doc_text(StudyDocument* d, const char* p) {
    while(*p) {
        const char* end = strchr(p, '\n');
        size_t remain = end ? (size_t)(end - p) : strlen(p);
        if(!remain) {
            doc_line(d, "", false);
            p = end + 1;
            continue;
        }
        while(remain) {
            size_t n = remain > STUDY_TEXT_CHARS ? STUDY_TEXT_CHARS : remain;
            if(n < remain) {
                size_t k = n;
                while(k > 0 && p[k] != ' ')
                    --k;
                if(k > 0) n = k;
            }
            char line[STUDY_TEXT_CHARS + 1];
            memcpy(line, p, n);
            line[n] = 0;
            doc_line(d, line, false);
            p += n;
            remain -= n;
            while(remain && *p == ' ') {
                ++p;
                --remain;
            }
        }
        if(end) p = end + 1;
    }
}
// New study notation: @ at the start of denominator requests a radical over the
// following text with a superscript 2 at its end; @ in a numerator-only formula
// requests a superscript 2 appended to the inline expression. Legacy notation
// remains byte-identical on LCD. The markers never appear on screen.
static void doc_superscript_two(Canvas* c, unsigned x, unsigned y) {
    canvas_draw_line(c, x, y, x + 2, y);
    canvas_draw_line(c, x + 2, y, x + 2, y + 1);
    canvas_draw_line(c, x + 2, y + 1, x, y + 3);
    canvas_draw_line(c, x, y + 3, x + 2, y + 3);
}
static void doc_radical(Canvas* c, unsigned x, unsigned y, const char* s) {
    unsigned w = canvas_string_width(c, s);
    canvas_draw_line(c, x, y + 6, x + 2, y + 8);
    canvas_draw_line(c, x + 2, y + 8, x + 5, y + 2);
    canvas_draw_line(c, x + 5, y + 2, x + 6 + w + 3, y + 2);
    canvas_draw_str(c, x + 6, y + 10, s);
    doc_superscript_two(c, x + 6 + w, y + 3);
}
static void doc_equation(StudyDocument* d, const StudyEquation* e) {
    char left[24], eq[64];
    snprintf(left, sizeof left, "%s%s", e->lhs, e->lhs[0] ? " = " : "");
    if(!e->den && e->num[0] == '@') {
        snprintf(eq, sizeof eq, "%s%s", left, e->num + 1);
        if(doc_visible(d, d->row)) {
            Canvas* c = d->c;
            unsigned w = canvas_string_width(c, eq), y = doc_y(d, d->row);
            unsigned start = w + 4 <= STUDY_WIDTH ? (STUDY_WIDTH - w - 4) / 2 : 0;
            if(w + 4 <= STUDY_WIDTH) {
                canvas_draw_str(c, start, y + 8, eq);
                doc_superscript_two(c, start + w, y + 1);
            } else
                study_bounded(c, 2, y + 8, eq, STUDY_WIDTH - 2);
        }
        ++d->row;
        return;
    }
    if(!e->den) {
        snprintf(eq, sizeof eq, "%s%s", left, e->num);
        if(strlen(eq) <= 23)
            doc_line(d, eq, true);
        else {
            doc_line(d, left, false);
            doc_text(d, e->num);
        }
        return;
    }
    bool radical = e->den[0] == '@';
    const char* den = e->den + (radical ? 1 : 0);
    unsigned den_chars = strlen(den) + (radical ? 3 : 0);
    unsigned longest = strlen(e->num) > den_chars ? strlen(e->num) : den_chars;
    if(strlen(left) + longest + 1 > 23) {
        doc_line(d, left, false);
        left[0] = 0;
    }
    unsigned first = d->row;
    if(d->c && (doc_visible(d, first) || doc_visible(d, first + 1))) {
        Canvas* c = d->c;
        unsigned nw = canvas_string_width(c, e->num),
                 dw = canvas_string_width(c, den) + (radical ? 10 : 0);
        unsigned frac = (nw > dw ? nw : dw) + 4, lw = canvas_string_width(c, left),
                 total = lw + frac;
        if(total > STUDY_WIDTH) {
            lw = 0;
            total = frac;
        }
        unsigned start = total <= STUDY_WIDTH ? (STUDY_WIDTH - total) / 2 : 0,
                 mid = start + lw + frac / 2;
        if(doc_visible(d, first)) {
            unsigned y = doc_y(d, first);
            canvas_draw_str(c, mid - nw / 2, y + 8, e->num);
            if(lw) canvas_draw_str(c, start, y + (doc_visible(d, first + 1) ? 13 : 8), left);
            canvas_draw_line(
                c,
                start + lw,
                y + (radical ? 9 : 10),
                start + lw + frac - 1,
                y + (radical ? 9 : 10));
        }
        if(doc_visible(d, first + 1)) {
            unsigned y = doc_y(d, first + 1);
            if(radical)
                doc_radical(c, mid - dw / 2, y, den);
            else
                canvas_draw_str(c, mid - dw / 2, y + 8, den);
        }
    }
    d->row += 2;
}
static unsigned study_document(Canvas* c, Calculator* a) {
    StudyDocument d = {c, 0, a->study_page};
    const StudyLesson* l = study_lesson(a);
    study_prepare_text(a);
    if(a->page == PageStudyDescription) {
        doc_line(&d, tr(a, "PRACTICAL USE", "ZASTOSOWANIE"), false);
        doc_text(&d, a->text_first);
        doc_line(&d, tr(a, "WORKED EXAMPLE", "PRZYKLAD / UWAGI"), false);
        doc_text(&d, a->text_second);
    } else {
        for(unsigned i = 0; i < l->n; ++i)
            doc_equation(&d, &l->eq[i]);
        doc_line(&d, tr(a, "LEGEND / UNITS", "LEGENDA / JEDN."), false);
        doc_text(&d, a->text_first);
    }
    return d.row;
}
static unsigned study_scroll_max(Calculator* a) {
    unsigned rows = study_document(NULL, a);
    return rows > STUDY_VISIBLE ? rows - STUDY_VISIBLE : 0;
}
static void draw_study_document(Canvas* c, Calculator* a) {
    unsigned rows = study_document(NULL, a), max = rows > STUDY_VISIBLE ? rows - STUDY_VISIBLE : 0;
    study_header(
        c,
        a->page == PageStudyDescription ? tr(a, "EXAMPLE", "PRZYKLAD") :
                                          tr(a, "FORMULA + LEGEND", "WZOR I LEGENDA"),
        a->study_page,
        max + 1);
    study_document(c, a);
    study_scrollbar(c, a->study_page, rows);
    study_footer(
        c,
        a->page == PageStudyDescription ? tr(a, "Up/Down | OK: calc", "Gora/dol | OK: licz") :
                                          tr(a, "Up/Down | OK: ex.", "Gora/dol | OK: opis"));
}
static unsigned big_scroll_max(const Calculator* a) {
    unsigned lines = big_lines(a->big_text);
    return lines > STUDY_VISIBLE ? lines - STUDY_VISIBLE : 0;
}
static void draw_big_result(Canvas* c, Calculator* a) {
    if(a->status) {
        study_header(c, tr(a, "EXACT RESULT", "DOKLADNY WYNIK"), 0, 1);
        result_center(c, local_status(a, a->status), 32);
        study_footer(c, tr(a, "OK again | Back", "OK ponow | Wroc"));
        return;
    }
    char title[24], line[20];
    unsigned lines = big_lines(a->big_text), max = big_scroll_max(a);
    snprintf(title, sizeof title, tr(a, "%u DIGITS", "%u CYFR"), (unsigned)strlen(a->big_text));
    study_header(c, title, a->big_scroll, max + 1);
    for(unsigned i = 0; i < STUDY_VISIBLE && a->big_scroll + i < lines; i++)
        if(big_line(a->big_text, a->big_scroll + i, line))
            study_bounded(c, 3, 20 + i * 10, line, 118);
    study_scrollbar(c, a->big_scroll, lines);
    study_footer(c, tr(a, "Up/Down | OK new", "Gora/dol | OK nowy"));
}
static void draw(Canvas* c, void* ctx) {
    Calculator* app = ctx;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontSecondary);
    switch(app->page) {
    case PageTools:
    case PageStudyGroups:
    case PageStudyOps:
    case PageStudyAction:
        draw_study_menu(c, app);
        break;
    case PageStudyFormula:
    case PageStudyLegend:
    case PageStudyDescription:
        draw_study_document(c, app);
        break;
    case PageScienceMenu: {
        canvas_draw_str(c, 2, 8, tr(app, "SCIENCE (DEG)", "NAUKOWY (DEG)"));
        char index[16];
        snprintf(index, sizeof index, "%u/%u", app->science_index + 1, (unsigned)SciCount + 1);
        right_text(c, 127, 8, index, 48);
        unsigned first = app->science_index < 5 ? 0 : app->science_index - 4;
        for(unsigned i = 0; i < 5 && first + i <= SciCount; i++) {
            const char* label =
                first + i == SciCount ?
                    tr(app, "Advanced functions", "Zaawansowane") :
                    (app->polish ? science_title_pl[first + i] : science_forms[first + i].title);
            item(c, label, i, app->science_index == first + i);
        }
        break;
    }
    case PageScienceInput: {
        const ScienceForm* sf = &science_forms[app->science_index];
        const char* label = app->polish ? science_fields_pl[app->science_index][app->field] :
                                          sf->field[app->field];
        draw_form_value(c, app, label, sf->n);
        science_grid(c, app);
        break;
    }
    case PageBigResult:
        draw_big_result(c, app);
        break;
    case PageScienceResult:
        canvas_draw_str(
            c,
            2,
            8,
            app->polish ? science_title_pl[app->science_index] :
                          science_forms[app->science_index].title);
        canvas_draw_line(c, 0, 11, 127, 11);
        if(app->status) {
            canvas_set_font(c, FontSecondary);
            result_center(c, local_status(app, app->status), 30);
            if(app->values[0] == 0 &&
               (app->science_index == SciQuadratic || app->science_index >= SciQuadraticDelta))
                result_center(c, tr(app, "Not quadratic", "To nie jest kwadratowa"), 44);
        } else if(app->science_index == SciLcm) {
            canvas_set_font(c, FontSecondary);
            canvas_draw_str(c, 2, 22, tr(app, "LCM:", "NWW:"));
            right_text(c, 126, 22, app->science_text[0], 95);
            canvas_draw_str(c, 2, 34, "d1 x");
            right_text(c, 126, 34, app->science_text[1], 95);
            canvas_draw_str(c, 2, 46, "d2 x");
            right_text(c, 126, 46, app->science_text[2], 95);
        } else if(app->science_index == SciCardano) {
            canvas_set_font(c, FontSecondary);
            double d = app->science_result.value[0];
            const char* names[4] = {"Delta:", "A:", "B:", "x:"};
            if(d < 0) {
                names[1] = "x1:";
                names[2] = "x2:";
                names[3] = "x3:";
            } else if(d == 0) {
                names[1] = "A=B:";
                names[2] = "x1:";
                names[3] = "x2:";
            }
            for(unsigned i = 0; i < 4; i++) {
                unsigned y = 20 + i * 10;
                canvas_draw_str(c, 2, y, names[i]);
                right_text(c, 126, y, app->science_text[i], 85);
            }
        } else if(app->science_index == SciQuadraticVertex) {
            canvas_set_font(c, FontSecondary);
            canvas_draw_str(c, 2, 22, "p (x):");
            right_text(c, 126, 22, app->science_text[0], 91);
            canvas_draw_str(c, 2, 34, "q (y):");
            right_text(c, 126, 34, app->science_text[1], 91);
            result_center(
                c,
                app->values[0] > 0 ? tr(app, "Minimum", "Minimum") :
                                     tr(app, "Maximum", "Maksimum"),
                46);
        } else if(app->science_index == SciQuadraticAxis) {
            canvas_set_font(c, FontSecondary);
            canvas_draw_str(c, 2, 32, "x =");
            right_text(c, 126, 32, app->science_text[0], 96);
            result_center(c, tr(app, "Axis of symmetry", "Os symetrii"), 46);
        } else if(app->science_index == SciQuadratic) {
            canvas_set_font(c, FontSecondary);
            canvas_draw_str(c, 2, 22, "Delta:");
            right_text(c, 126, 22, app->science_text[0], 85);
            if(app->science_result.value[0] == 0) {
                canvas_draw_str(c, 2, 34, "x0:");
                right_text(c, 126, 34, app->science_text[1], 99);
                result_center(c, tr(app, "Double root", "Pierw. podwojny"), 46);
            } else if(app->science_result.count == 3) {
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
        result_center(c, tr(app, "OK again | Back", "OK ponow | Wroc"), 60);
        break;
    case PageLab: {
        canvas_draw_str(
            c,
            2,
            8,
            app->thermal ? tr(app, "HEAT", "CIEPLO") :
            app->physics ? tr(app, "PHYSICS / WAVES", "FIZYKA I FALE") :
                           tr(app, "ELECTRONICS", "ELEKTRONIKA"));
        unsigned start = app->thermal ? LAB_PHYSICS_END : app->physics ? LAB_ELECTRONICS_COUNT : 0;
        unsigned end = app->thermal ? LAB_HEAT_END :
                       app->physics ? LAB_PHYSICS_END :
                                      LAB_ELECTRONICS_COUNT;
        char step[24];
        snprintf(step, sizeof step, "%u/%u", app->formula - start + 1, end - start);
        right_text(c, 127, 8, step, 32);
        unsigned first = app->formula < start + 5 ? start : app->formula - 4;
        for(unsigned i = 0; i < 5 && first + i < end; i++)
            item(
                c,
                app->polish ? lab_title_pl[first + i] : lab_formulas[first + i].title,
                i,
                app->formula == first + i);
        break;
    }
    case PageLabInput: {
        const char* fld = app->polish ? lab_fields_pl[app->formula][app->field] :
                                        lab_formulas[app->formula].inputs[app->field];
        LabUnitKind uk = lab_unit_kind(lab_formulas[app->formula].inputs[app->field]);
        char field_label[32];
        if(uk != LabUnitNone) {
            const char* bracket = strchr(fld, '[');
            unsigned n = bracket ? (unsigned)(bracket - fld) : strlen(fld);
            snprintf(
                field_label,
                sizeof field_label,
                "%.*s[%s]",
                (int)n,
                fld,
                lab_unit_name(uk, app->unit_choice));
        } else
            snprintf(field_label, sizeof field_label, "%s", fld);
        draw_form_value(c, app, field_label, lab_formulas[app->formula].n);
        science_grid(c, app);
        break;
    }
    case PageLabResult:
        canvas_draw_str(
            c, 2, 8, app->polish ? lab_title_pl[app->formula] : lab_formulas[app->formula].title);
        canvas_draw_line(c, 0, 11, 127, 11);
        if(doppler_form(app) && !app->status) {
            canvas_set_font(c, FontSecondary);
            char label[32];
            snprintf(
                label,
                sizeof label,
                "%s [%s]",
                tr(app, "Received", "Odebrana"),
                lab_unit_name(LabUnitHertz, app->lab_freq_unit));
            canvas_draw_str(c, 2, 20, label);
            canvas_set_font(c, FontPrimary);
            right_text(c, 126, 30, app->lab_received, 124);
            canvas_set_font(c, FontSecondary);
            canvas_draw_str(c, 2, 40, tr(app, "Shift [Hz]", "Zmiana [Hz]"));
            canvas_set_font(c, FontPrimary);
            right_text(c, 126, 50, app->lab_shift, 124);
        } else {
            if(app->thermal && !app->status) {
                static const char* const equations[] = {
                    "dT=P*t/(4186*L)",
                    "t=4186*L*dT/P/60",
                    "P=4186*L*dT/t",
                    "dT=P*t/(1206*V)",
                    "t=1206*V*dT/P/60",
                    "P=H*dT",
                    "E=P*t/3600",
                    "P=80*A",
                    "P=A*q",
                    "P=U*A*dT",
                    "dT=Pnet*t/C/3600"};
                canvas_set_font(c, FontSecondary);
                result_center(c, equations[app->formula - LAB_PHYSICS_END], 19);
            }
            canvas_set_font(c, FontPrimary);
            result_center(c, local_status(app, app->lab_result), 31);
            canvas_set_font(c, FontSecondary);
            if(!app->status) {
                const char* unit = relativity_time(app) ?
                                       lab_unit_name(LabUnitSeconds, app->form_units[0]) :
                                   app->formula == 45 ? tr(app, "dimensionless", "bez jednostki") :
                                                        lab_formulas[app->formula].unit;
                result_center(c, unit, (app->thermal || relativity_form(app)) ? 40 : 43);
                if(relativity_form(app))
                    result_center(c, tr(app, "Inertial frames", "Uklad inercjalny"), 49);
                if(app->formula >= 30 && app->formula <= 32)
                    right_text(c, 126, 47, tr(app, "Free space", "W prozni"), 95);
                if(app->thermal) {
                    const char* note =
                        app->formula <= 36 ?
                            tr(app, "No boil/losses", "Bez wrzenia/strat") :
                        app->formula <= 38 ?
                            tr(app, "Air only, no losses", "Tylko pow., bez strat") :
                        app->formula == 41 ? tr(app, "Illustrative only", "Tylko przyklad") :
                        app->formula == 42 ? tr(app, "Rough estimate", "Szacunek") :
                        app->formula == 44 ? tr(app, "Net heat, const. C", "Moc netto, stale C") :
                        app->formula == 40 ? tr(app, "P x t", "P x t") :
                                             tr(app, "Steady state", "Stan ustalony");
                    result_center(c, note, 49);
                }
            } else if(doppler_form(app)) {
                result_center(c, tr(app, "Check speed and temp.", "Sprawdz predk. i T"), 44);
            }
        }
        canvas_set_font(c, FontSecondary);
        canvas_draw_line(c, 0, 53, 127, 53);
        result_center(c, tr(app, "OK again | Back", "OK ponow | Wroc"), 60);
        break;
    case PageSmd:
        canvas_draw_str(
            c,
            1,
            7,
            app->smd_cap ? tr(app, "C CODE 3 DIGIT", "C KOD 3 CYFRY") :
                           tr(app, "R SMD 3/4", "R SMD 3/4"));
        right_text(c, 127, 7, app->smd_code[0] ? app->smd_code : "---", 42);
        canvas_draw_line(c, 0, 9, 127, 9);
        canvas_set_font(c, FontPrimary);
        right_text(c, 127, 20, local_status(app, app->smd_result), 126);
        canvas_set_font(c, FontSecondary);
        for(unsigned r = 0; r < 4; r++)
            for(unsigned k = 0; k < 4; k++) {
                if(!smd_labels[r][k][0]) continue;
                uint8_t x = (uint8_t)(k * 32), y = (uint8_t)(22 + r * 10);
                bool selected = r == app->row && k == app->col;
                canvas_set_color(c, ColorBlack);
                if(selected)
                    canvas_draw_box(c, x, y, 31, 10);
                else
                    canvas_draw_frame(c, x, y, 31, 10);
                canvas_set_color(c, selected ? ColorWhite : ColorBlack);
                canvas_draw_str_aligned(
                    c,
                    x + 15,
                    y + 5,
                    AlignCenter,
                    AlignCenter,
                    app->smd_cap && !strcmp(smd_labels[r][k], "R") ?
                        "-" :
                        local_key(app, smd_labels[r][k]));
            }
        canvas_set_color(c, ColorBlack);
        break;
    case PageProg:
        tabs(c, app->base);
        if(app->status) {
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
        if(!app->expr[0] && app->page == PageCalc)
            canvas_draw_str(c, 1, 8, tr(app, "Hold OK: menu", "Trzymaj OK: menu"));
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
static void input(InputEvent* event, void* ctx) {
    Calculator* app = ctx;
    furi_message_queue_put(app->queue, event, 0);
}
static void reset(Calculator* app) {
    app->expr[0] = 0;
    strcpy(app->result, "0");
    app->evaluated = false;
    app->error = false;
}
static void preview(Calculator* app) {
    double v = 0;
    if(!app->expr[0])
        strcpy(app->result, "0");
    else if(calc_eval(app->expr, &v) == CalcOk)
        calc_format(v, app->result);
    else
        strcpy(app->result, "...");
}
static void erase(Calculator* app) {
    size_t len = strlen(app->expr);
    if(len) app->expr[len - 1] = 0;
    app->evaluated = false;
    app->error = false;
    preview(app);
}
static void home(Calculator* app) {
    app->page = PageCalc;
    app->row = app->saved_row;
    app->col = app->saved_col;
}
static void open_tools(Calculator* app) {
    if(app->page == PageCalc) {
        app->saved_row = app->row;
        app->saved_col = app->col;
    }
    app->page = PageTools;
    app->menu = 0;
    app->status = 0;
}
static bool science_big(unsigned index) {
    return index >= SciExactFactorial && index <= SciCombinations;
}
static void science_finish(Calculator* app) {
    if(science_big(app->science_index)) {
        BigKind kind = (BigKind)(app->science_index - SciExactFactorial);
        BigStatus bs =
            big_calculate(kind, (unsigned)app->values[0], (unsigned)app->values[1], app->big_text);
        app->status = bs == BigOk    ? NULL :
                      bs == BigOrder ? "k must be <= n" :
                      bs == BigInput ? "Integer 0..200" :
                                       "RANGE";
        app->big_scroll = 0;
        app->page = PageBigResult;
        return;
    }
    CalcStatus s =
        calc_science((ScienceKind)app->science_index, app->values, &app->science_result);
    app->status = s == CalcOk ? 0 : calc_error(s);
    if(s == CalcDomain &&
       (app->science_index == SciQuadratic || app->science_index >= SciQuadraticDelta) &&
       app->values[0] == 0)
        app->status = "a must not be 0";
    if(s == CalcOk) {
        for(unsigned i = 0; i < app->science_result.count; i++) {
            if(app->science_index == SciLcm) {
                char exact[BASE_CAP];
                base_format((uint64_t)app->science_result.value[i], 10, exact);
                strcpy(app->science_text[i], exact);
            } else
                calc_format(app->science_result.value[i], app->science_text[i]);
        }
        if(app->science_index == SciCardano)
            strcpy(
                app->ans,
                app->science_text
                    [app->science_result.value[0] > 0 ? 3 :
                                                        1 + (app->science_result.value[0] == 0)]);
        else if(app->science_index != SciQuadratic)
            strcpy(app->ans, app->science_text[0]);
    }
    app->page = PageScienceResult;
}
static void science_begin(Calculator* app) {
    if(app->science_index == SciCount) {
        app->page = PageScience;
        app->row = 0;
        app->col = 0;
        return;
    }
    app->page = PageScienceInput;
    app->field = 0;
    memset(app->values, 0, sizeof(app->values));
    memset(app->form_text, 0, sizeof(app->form_text));
    app->scratch[0] = 0;
    app->status = 0;
    app->row = 3;
    app->col = 0;
    if(!science_forms[app->science_index].n) science_finish(app);
}
static void science_next(Calculator* app) {
    double value = 0;
    CalcStatus s = CalcOk;
    if(science_big(app->science_index)) {
        unsigned n;
        if(!big_parse_n(app->scratch, &n)) {
            app->status = "Integer 0..200";
            return;
        }
        if(app->field == 1 && n > (unsigned)app->values[0]) {
            app->status = "k must be <= n";
            return;
        }
        value = n;
    } else
        s = calc_eval(app->scratch[0] ? app->scratch : "0", &value);
    if(s != CalcOk) {
        app->status = calc_error(s);
        return;
    }
    strcpy(app->form_text[app->field], app->scratch[0] ? app->scratch : "0");
    app->values[app->field++] = value;
    app->scratch[0] = 0;
    app->status = 0;
    if(app->field >= science_forms[app->science_index].n) science_finish(app);
}
static void lab_begin(Calculator* app) {
    app->page = PageLabInput;
    app->field = 0;
    memset(app->values, 0, sizeof app->values);
    memset(app->form_text, 0, sizeof app->form_text);
    app->scratch[0] = 0;
    app->status = 0;
    app->row = 3;
    app->col = 0;
    app->unit_choice = default_unit(app);
    app->lab_freq_unit = app->unit_choice;
}
static void lab_next(Calculator* app) {
    double value = 0;
    CalcStatus s = calc_eval(app->scratch[0] ? app->scratch : "0", &value);
    if(s != CalcOk) {
        app->status = calc_error(s);
        return;
    }
    if(value < 0 && !lab_signed_input(app->formula, app->field)) {
        app->status = "POSITIVE";
        return;
    }
    LabUnitKind unit_kind = lab_unit_kind(lab_formulas[app->formula].inputs[app->field]);
    double converted = lab_unit_scale(unit_kind, app->unit_choice, value);
    if(unit_kind == LabUnitBeta && !(converted >= 0 && converted < 1)) {
        app->status = "0 <= v < c";
        return;
    }
    if(app->formula == 49 && app->field == 0 && !(converted > 0)) {
        app->status = "POSITIVE";
        return;
    }
    strcpy(app->form_text[app->field], app->scratch[0] ? app->scratch : "0");
    app->form_units[app->field] = app->unit_choice;
    if(app->field == 0) app->lab_freq_unit = app->unit_choice;
    value = converted;
    app->values[app->field++] = value;
    app->scratch[0] = 0;
    app->status = 0;
    if(app->field < lab_formulas[app->formula].n) {
        app->unit_choice = default_unit(app);
        return;
    }
    s = lab_calculate(app->formula, app->values, &value);
    if(s == CalcOk && doppler_form(app)) {
        double received = 0, shift = 0;
        s = lab_doppler_details(app->formula, app->values, &received, &shift);
        if(s == CalcOk) {
            double divisor = lab_unit_scale(LabUnitHertz, app->lab_freq_unit, 1);
            calc_format(received / divisor, app->lab_received);
            if(shift > 0) {
                app->lab_shift[0] = '+';
                char temp[CALC_OUT_CAP];
                calc_format(shift, temp);
                snprintf(app->lab_shift, sizeof app->lab_shift, "+%.29s", temp);
            } else
                calc_format(shift, app->lab_shift);
        }
    }
    app->status = s == CalcOk ? 0 : calc_error(s);
    if(s == CalcOk) {
        if(relativity_time(app)) value /= lab_unit_scale(LabUnitSeconds, app->form_units[0], 1);
        calc_format(value, app->lab_result);
        strcpy(app->ans, app->lab_result);
    } else
        strcpy(app->lab_result, app->status);
    app->page = PageLabResult;
}
static void erase_text(char* s) {
    size_t n = strlen(s);
    if(n) s[n - 1] = 0;
}
static void smd_update(Calculator* app) {
    double ohms = 0;
    CalcStatus s = app->smd_cap ? cap_decode(app->smd_code, &ohms) :
                                  smd_decode(app->smd_code, &ohms);
    if(s == CalcOk) {
        if(app->smd_cap)
            cap_format(ohms, app->smd_result);
        else
            smd_format(ohms, app->smd_result);
        calc_format(ohms, app->ans);
    } else
        strcpy(app->smd_result, strlen(app->smd_code) < 3 ? "Enter code" : "BAD CODE");
}
static void smd_select(Calculator* app, const char* key) {
    if(app->smd_cap && !strcmp(key, "R")) return;
    if(!strcmp(key, "Back")) {
        open_tools(app);
        return;
    }
    if(!strcmp(key, "R/C")) {
        app->smd_cap = !app->smd_cap;
        app->study_kind = app->smd_cap ? StudySmdC : StudySmdR;
        app->op_index = app->smd_cap ? 1 : 0;
        app->smd_code[0] = 0;
        smd_update(app);
        return;
    }
    if(!strcmp(key, "C"))
        app->smd_code[0] = 0;
    else if(!strcmp(key, "<"))
        erase_text(app->smd_code);
    else if(strcmp(key, "=") && key[0]) {
        size_t n = strlen(app->smd_code);
        if(n < (app->smd_cap ? 3 : 4)) {
            app->smd_code[n] = key[0];
            app->smd_code[n + 1] = 0;
        } else {
            strcpy(app->smd_result, "FULL (C)");
            return;
        }
    }
    smd_update(app);
}
static void prog_change_base(Calculator* app, unsigned target) {
    uint64_t n = 0;
    app->status = 0;
    if(app->prog[0] && !base_parse(app->prog, app->base, &n)) {
        app->status = "RANGE";
        return;
    }
    app->base = target;
    if(app->prog[0]) base_format(n, app->base, app->prog);
    app->row = prog_rows(app->base) - 1;
    app->col = 0;
}
static void prog_select(Calculator* app, const char* key) {
    app->status = 0;
    if(!strcmp(key, "CLR")) {
        app->prog[0] = 0;
        return;
    }
    if(!strcmp(key, "<") || !strcmp(key, "DEL")) {
        erase_text(app->prog);
        return;
    }
    if(!strcmp(key, "BACK")) {
        open_tools(app);
        return;
    }
    if(!strcmp(key, "BASE")) {
        prog_change_base(app, next_base(app->base));
        return;
    }
    if(!strcmp(key, "=")) {
        if(!app->prog[0]) strcpy(app->prog, "0");
        if(base_parse(app->prog, app->base, &app->prog_value)) {
            app->result_base = app->base;
            app->page = PageProgResult;
        } else
            app->status = "RANGE";
        return;
    }
    uint64_t n = 0;
    size_t len = strlen(app->prog);
    size_t add = strlen(key);
    if(len + add >= BASE_CAP) {
        app->status = "FULL";
        return;
    }
    if(!base_parse(key, app->base, &n)) {
        app->status = "BAD DIGIT";
        return;
    }
    memcpy(app->prog + len, key, add + 1);
    if(!base_parse(app->prog, app->base, &n)) {
        app->prog[len] = 0;
        app->status = "RANGE";
    }
}
static void insert_token(Calculator* app, const char* token) {
    if(!strcmp(token, "Ans")) token = app->ans;
    char key = token[0];
    if(app->evaluated) {
        if(!app->error) {
            if(key == '+' || key == '-' || key == '*' || key == '/' || key == '^' || key == '!' ||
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
    if(len + add >= sizeof(app->expr)) {
        strcpy(app->result, "FULL");
        return;
    }
    memcpy(app->expr + len, token, add + 1);
    preview(app);
}
static void evaluate(Calculator* app) {
    if(!app->expr[0]) return;
    double v = 0;
    CalcStatus s = calc_eval(app->expr, &v);
    app->error = s != CalcOk;
    app->evaluated = true;
    if(s == CalcOk) {
        calc_format(v, app->result);
        strcpy(app->ans, app->result);
    } else
        strcpy(app->result, calc_error(s));
}
static void study_begin_calculation(Calculator* app) {
    app->action_index = 2;
    if(app->study_kind == StudyLab)
        lab_begin(app);
    else if(app->study_kind == StudyScience || app->study_kind == StudyAdvanced) {
        if(app->study_kind == StudyAdvanced) app->science_index = SciCount;
        science_begin(app);
    } else if(app->study_kind == StudyProg) {
        app->page = PageProg;
        app->row = 3;
        app->col = 0;
        app->base = 10;
        app->prog[0] = 0;
        app->status = 0;
    } else {
        app->page = PageSmd;
        app->row = 3;
        app->col = 0;
        app->smd_code[0] = 0;
        app->smd_cap = app->study_kind == StudySmdC;
        smd_update(app);
    }
}
static void select_key(Calculator* app) {
    const char* key;
    switch(app->page) {
    case PageTools:
        if(app->menu == 0)
            home(app);
        else if(app->menu == 7) {
            app->polish = !app->polish;
            save_language(app->polish);
        } else if(app->menu == 5) {
            app->study_kind = StudyProg;
            app->action_index = 0;
            app->page = PageStudyAction;
        } else {
            app->study_category = app->menu == 1 ? CatScience :
                                  app->menu == 2 ? CatElectronics :
                                  app->menu == 3 ? CatPhysics :
                                  app->menu == 4 ? CatHeat :
                                                   CatSmd;
            app->group_index = 0;
            app->op_index = 0;
            app->page = app->study_category == CatSmd ? PageStudyOps : PageStudyGroups;
        }
        break;
    case PageStudyGroups:
        app->op_index = 0;
        app->page = PageStudyOps;
        break;
    case PageStudyOps: {
        unsigned count;
        const StudyGroup* groups = study_groups(app->study_category, &count);
        if(app->group_index < count && app->op_index < groups[app->group_index].n)
            study_select_operation(app, groups[app->group_index].id[app->op_index]);
        break;
    }
    case PageStudyAction:
        if(app->action_index == 0)
            study_page_start(app, PageStudyFormula);
        else if(app->action_index == 1)
            study_page_start(app, PageStudyDescription);
        else
            study_begin_calculation(app);
        break;
    case PageStudyFormula:
    case PageStudyLegend:
    case PageStudyDescription:
        if(app->page != PageStudyDescription) {
            app->action_index = 1;
            study_page_start(app, PageStudyDescription);
        } else
            study_begin_calculation(app);
        break;
    case PageScience:
        key = fn_tokens[app->row][app->col];
        home(app);
        if(strcmp(key, "Back")) insert_token(app, key);
        break;
    case PageScienceMenu:
        science_begin(app);
        break;
    case PageScienceInput:
        key = lab_labels[app->row][app->col];
        app->status = 0;
        if(!strcmp(key, "="))
            science_next(app);
        else if(!strcmp(key, "C"))
            app->scratch[0] = 0;
        else if(!strcmp(key, "<"))
            erase_text(app->scratch);
        else {
            size_t n = strlen(app->scratch);
            if(n + 1 < sizeof(app->scratch)) {
                app->scratch[n] = key[0];
                app->scratch[n + 1] = 0;
            } else
                app->status = "FULL";
        }
        break;
    case PageBigResult:
    case PageScienceResult:
        science_begin(app);
        break;
    case PageLab:
        lab_begin(app);
        break;
    case PageLabInput:
        key = elec_labels[app->row][app->col];
        app->status = 0;
        if(!strcmp(key, "="))
            lab_next(app);
        else if(!strcmp(key, "UNIT")) {
            LabUnitKind k = lab_unit_kind(lab_formulas[app->formula].inputs[app->field]);
            app->unit_choice = (app->unit_choice + 1) % lab_unit_count(k);
        } else if(!strcmp(key, "C"))
            app->scratch[0] = 0;
        else if(doppler_speed(app) && !strcmp(key, "-")) {
            size_t n = strlen(app->scratch);
            if(app->scratch[0] == '-')
                memmove(app->scratch, app->scratch + 1, n);
            else if(n + 1 < sizeof app->scratch) {
                memmove(app->scratch + 1, app->scratch, n + 1);
                app->scratch[0] = '-';
            } else
                app->status = "FULL";
        } else if(!strcmp(key, "<"))
            erase_text(app->scratch);
        else {
            size_t n = strlen(app->scratch);
            if(n + 1 < sizeof(app->scratch)) {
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
        if(!strcmp(key, "C"))
            reset(app);
        else if(!strcmp(key, "="))
            evaluate(app);
        else if(!strcmp(key, "x^2"))
            insert_token(app, "^2");
        else if(!strcmp(key, "sqrt"))
            insert_token(app, "sqrt(");
        else if(!strcmp(key, "cbrt"))
            insert_token(app, "cbrt(");
        else
            insert_token(app, key);
        break;
    }
}
static bool back(Calculator* app) {
    app->status = 0;
    switch(app->page) {
    case PageTools:
        return false;
    case PageStudyGroups:
        app->page = PageTools;
        break;
    case PageStudyOps:
        app->page = app->study_category == CatSmd ? PageTools : PageStudyGroups;
        break;
    case PageStudyAction:
        app->page = app->study_kind == StudyProg ? PageTools : PageStudyOps;
        break;
    case PageStudyFormula:
    case PageStudyLegend:
    case PageStudyDescription:
        app->page = PageStudyAction;
        break;
    case PageScience:
        app->page = PageStudyAction;
        break;
    case PageScienceMenu:
        open_tools(app);
        break;
    case PageScienceInput:
        if(app->scratch[0])
            erase_text(app->scratch);
        else if(app->field > 0) {
            --app->field;
            strcpy(app->scratch, app->form_text[app->field]);
        } else
            app->page = PageStudyAction;
        break;
    case PageBigResult:
    case PageScienceResult:
        app->page = PageStudyAction;
        break;
    case PageLab:
        open_tools(app);
        break;
    case PageLabInput:
        if(app->scratch[0])
            erase_text(app->scratch);
        else if(app->field > 0) {
            --app->field;
            app->unit_choice = app->form_units[app->field];
            strcpy(app->scratch, app->form_text[app->field]);
        } else
            app->page = PageStudyAction;
        break;
    case PageLabResult:
        app->page = PageStudyAction;
        break;
    case PageProg:
        if(app->prog[0])
            erase_text(app->prog);
        else
            app->page = PageStudyAction;
        break;
    case PageProgResult:
        app->page = PageProg;
        break;
    case PageSmd:
        if(app->smd_code[0]) {
            erase_text(app->smd_code);
            smd_update(app);
        } else
            app->page = PageStudyAction;
        break;
    default:
        if(app->expr[0])
            erase(app);
        else if(app->page == PageCalc)
            open_tools(app);
        else
            return false;
        break;
    }
    return true;
}
static void navigate(Calculator* app, InputKey key) {
    if(app->page == PageBigResult) {
        unsigned max = big_scroll_max(app);
        if(key == InputKeyUp && app->big_scroll > 0) --app->big_scroll;
        if(key == InputKeyDown && app->big_scroll < max) ++app->big_scroll;
        if(key == InputKeyLeft) app->big_scroll = app->big_scroll > 4 ? app->big_scroll - 4 : 0;
        if(key == InputKeyRight)
            app->big_scroll = app->big_scroll + 4 < max ? app->big_scroll + 4 : max;
        return;
    }
    if(app->page == PageStudyGroups || app->page == PageStudyOps || app->page == PageStudyAction) {
        unsigned n;
        const StudyGroup* g = study_groups(app->study_category, &n);
        unsigned* index = app->page == PageStudyGroups ? &app->group_index :
                          app->page == PageStudyOps    ? &app->op_index :
                                                         &app->action_index;
        unsigned count = app->page == PageStudyGroups ? n :
                         app->page == PageStudyOps    ? g[app->group_index].n :
                                                        3;
        if(key == InputKeyUp) *index = (*index + count - 1) % count;
        if(key == InputKeyDown) *index = (*index + 1) % count;
        return;
    }
    if(app->page == PageStudyFormula || app->page == PageStudyLegend ||
       app->page == PageStudyDescription) {
        unsigned max = study_scroll_max(app);
        if(key == InputKeyUp && app->study_page > 0) --app->study_page;
        if(key == InputKeyDown && app->study_page < max) ++app->study_page;
        if(key == InputKeyLeft) app->study_page = app->study_page > 4 ? app->study_page - 4 : 0;
        if(key == InputKeyRight)
            app->study_page = app->study_page + 4 < max ? app->study_page + 4 : max;
        return;
    }
    if(app->page == PageTools || app->page == PageLab || app->page == PageScienceMenu) {
        unsigned* i = app->page == PageTools       ? &app->menu :
                      app->page == PageScienceMenu ? &app->science_index :
                                                     &app->formula;
        unsigned start = app->page != PageLab ? 0 :
                         app->thermal         ? LAB_PHYSICS_END :
                         app->physics         ? LAB_ELECTRONICS_COUNT :
                                                0;
        unsigned n = app->page == PageTools       ? 8 :
                     app->page == PageScienceMenu ? (unsigned)SciCount + 1 :
                     app->thermal                 ? LAB_HEAT_END - LAB_PHYSICS_END :
                     app->physics                 ? LAB_PHYSICS_END - LAB_ELECTRONICS_COUNT :
                                                    LAB_ELECTRONICS_COUNT;
        if(key == InputKeyUp) *i = start + (*i - start + n - 1) % n;
        if(key == InputKeyDown) *i = start + (*i - start + 1) % n;
        return;
    }
    if(app->page == PageLabResult || app->page == PageScienceResult) return;
    if(app->page == PageProgResult) {
        if(key == InputKeyRight || key == InputKeyDown)
            app->result_base = next_base(app->result_base);
        if(key == InputKeyLeft || key == InputKeyUp)
            app->result_base = previous_base(app->result_base);
        return;
    }
    if(app->page == PageProg) {
        unsigned rows = prog_rows(app->base), cols = prog_cols(app->base);
        if(key == InputKeyUp) app->row = (app->row + rows - 1) % rows;
        if(key == InputKeyDown) app->row = (app->row + 1) % rows;
        if(key == InputKeyLeft) app->col = (app->col + cols - 1) % cols;
        if(key == InputKeyRight) app->col = (app->col + 1) % cols;
        return;
    }
    if(key == InputKeyUp) app->row = (app->row + 3) % 4;
    if(key == InputKeyDown) app->row = (app->row + 1) % 4;
    unsigned cols = app->page == PageSmd ? 4 : app->page == PageCalc ? 6 : 5;
    if(key == InputKeyLeft) app->col = (app->col + cols - 1) % cols;
    if(key == InputKeyRight) app->col = (app->col + 1) % cols;
}
static void handle_ok(Calculator* app, InputType type) {
    if(type == InputTypePress || type == InputTypeRelease) {
        app->ok_held = false;
    } else if(type == InputTypeLong && !app->ok_held) {
        app->ok_held = true;
        if(app->page == PageCalc || app->page == PageScience)
            open_tools(app);
        else if(app->page == PageLabInput)
            lab_next(app);
        else if(app->page == PageScienceInput)
            science_next(app);
        else if(app->page == PageProg)
            prog_select(app, "=");
        else if(app->page == PageSmd)
            smd_update(app);
        else
            select_key(app);
    } else if(type == InputTypeShort && !app->ok_held) {
        select_key(app);
    }
}
int32_t drmosfet_calculator_app(void* context) {
    UNUSED(context);
    Calculator app = {0};
    app.polish = load_language();
    app.lock = furi_mutex_alloc(FuriMutexTypeNormal);
    app.queue = furi_message_queue_alloc(32, sizeof(InputEvent));
    reset(&app);
    strcpy(app.ans, "0");
    app.row = 3;
    app.col = 0;
    app.saved_row = 3;
    app.saved_col = 0;
    app.page = PageTools;
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw, &app);
    view_port_input_callback_set(vp, input, &app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);
    bool running = true;
    bool exit_pending = false;
    InputEvent event;
    while(running) {
        if(furi_message_queue_get(app.queue, &event, FuriWaitForever) != FuriStatusOk) continue;
        // The GUI routes the release back to the viewport that received the press.
        // Keep the viewport registered until the entire Back key gesture ends.
        if(exit_pending) {
            if(event.key == InputKeyBack && event.type == InputTypeRelease) running = false;
            continue;
        }
        furi_mutex_acquire(app.lock, FuriWaitForever);
        if(event.type == InputTypeLong && event.key == InputKeyBack)
            exit_pending = true;
        else if(
            event.type == InputTypeLong && app.page == PageProg &&
            (event.key == InputKeyLeft || event.key == InputKeyRight)) {
            prog_change_base(
                &app, event.key == InputKeyRight ? next_base(app.base) : previous_base(app.base));
        } else if(event.type == InputTypeLong && event.key == InputKeyUp) {
            if(app.page == PageStudyFormula || app.page == PageStudyLegend ||
               app.page == PageStudyDescription || app.page == PageBigResult)
                navigate(&app, InputKeyUp);
            else if(app.page == PageTools)
                home(&app);
            else
                open_tools(&app);
        } else if(event.key == InputKeyOk) {
            handle_ok(&app, event.type);
        } else if(event.type == InputTypeShort || event.type == InputTypeRepeat) {
            if(event.key == InputKeyBack && event.type == InputTypeShort)
                exit_pending = !back(&app);
            else
                navigate(&app, event.key);
        }
        furi_mutex_release(app.lock);
        if(running && !exit_pending) view_port_update(vp);
    }
    // Removal synchronizes with GUI callbacks before freeing their context.
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_message_queue_free(app.queue);
    furi_mutex_free(app.lock);
    return 0;
}
