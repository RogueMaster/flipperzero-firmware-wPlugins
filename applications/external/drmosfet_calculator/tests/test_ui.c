// Host-only test of the actual application navigation, keypad actions and draw text.
#include <assert.h>
#include "../drmosfet_calculator.c"
static bool contains(Canvas* c, const char* t) {
    for(unsigned i = 0; i < c->count; i++)
        if(!strcmp(c->text[i], t)) return true;
    return false;
}
static void render(Calculator* a, Canvas* c) {
    draw(c, a);
    assert(c->count > 0);
    for(unsigned i = 0; i < c->count; i++) {
        if(c->x[i] < 0 || c->x[i] + c->w[i] > 128) {
            fprintf(
                stderr,
                "Text exceeds screen: %s (%d,%d), width %d page=%d\n",
                c->text[i],
                c->x[i],
                c->y[i],
                c->w[i],
                a->page);
            assert(0);
        }
    }
}
static void
    choose(Calculator* a, const char* const* grid, unsigned rows, unsigned cols, const char* token) {
    unsigned rr = rows, cc = 0;
    for(unsigned r = 0; r < rows; r++)
        for(unsigned c = 0; c < cols; c++)
            if(!strcmp(grid[r * cols + c], token)) {
                rr = r;
                cc = c;
            }
    assert(rr < rows);
    while(a->row != rr)
        navigate(a, InputKeyDown);
    while(a->col != cc)
        navigate(a, InputKeyRight);
    select_key(a);
}
static void form_digits(Calculator* a, const char* s, bool science) {
    const char* const* g = science ? &lab_labels[0][0] : &elec_labels[0][0];
    for(; *s; s++) {
        char key[2] = {*s, 0};
        choose(a, g, 4, 5, key);
    }
}
static void form_enter(Calculator* a, Canvas* c, const char* const v[], unsigned n, bool science) {
    for(unsigned i = 0; i < n; i++) {
        assert(a->field == i);
        render(a, c);
        char step[16];
        snprintf(step, sizeof step, "%u/%u", i + 1, n);
        assert(contains(c, step));
        form_digits(a, v[i], science);
        render(a, c);
        if(science)
            science_next(a);
        else
            lab_next(a);
    }
    render(a, c);
    assert(a->status == 0);
}
typedef struct {
    unsigned n;
    const char* v[4];
    const char* w;
} Case;
static const Case labcases[LAB_COUNT] = {
    {2, {"1000", "5"}, "5"},
    {2, {"5", "1000"}, "5"},
    {2, {"5", "10"}, "500"},
    {2, {"12", "500"}, "6"},
    {3, {"12", "1000", "2000"}, "8"},
    {3, {"5", "2", "15"}, "200"},
    {3, {"5", "2", "10"}, "0.03"},
    {2, {"1000", "100"}, "100"},
    {2, {"1000", "1"}, "159.154943"},
    {2, {"100", "100"}, "50"},
    {2, {"100", "220"}, "320"},
    {2, {"10", "100"}, "1"},
    {2, {"100", "100"}, "1"},
    {3, {"10", "5", "1000"}, "1000"},
    {3, {"10", "5", "1000"}, "1000"},
    {2, {"100", "200"}, "300"},
    {2, {"100", "100"}, "50"},
    {2, {"1000", "1"}, "159.154943"},
    {2, {"1000", "1"}, "6.28318531"},
    {2, {"1", "1"}, "5032.92121"},
    {2, {"2", "10"}, "20"},
    {2, {"5", "20"}, "1"},
    {1, {"1"}, "1000"},
    {2, {"1000", "10"}, "50"},
    {2, {"2000", "100"}, "20"},
    {2, {"1", "10"}, "-20"},
    {2, {"100", "1"}, "20"},
    {2, {"1", "1000"}, "2"},
    {3, {"1000", "36", "20"}, "1029.9922"},
    {2, {"433", "360"}, "144.433277"},
    {1, {"433"}, "0.692361335"},
    {1, {"433"}, "0.173090334"},
    {1, {"433"}, "0.346180667"},
    {1, {"-10"}, "325.24"},
    {3, {"418.6", "6", "1"}, "1"},
    {3, {"418.6", "6", "1"}, "1"},
    {3, {"6", "1", "1"}, "418.6"},
    {3, {"1206", "60", "1"}, "1"},
    {3, {"1206", "60", "1"}, "1"},
    {2, {"100", "20"}, "2000"},
    {2, {"1000", "60"}, "1000"},
    {1, {"25"}, "2000"},
    {2, {"25", "80"}, "2000"},
    {3, {"0.25", "100", "20"}, "500"},
    {3, {"1000", "1000", "60"}, "1"},
    {1, {"0.8"}, "1.66666667"},
    {2, {"3600", "0.8"}, "6000"},
    {2, {"6000", "0.8"}, "3600"},
    {2, {"10", "0.8"}, "6"},
    {2, {"1", "0.8"}, "5.99170119e+16"}};
static const Case scicases[SciCount] = {
    {3, {"1", "-5", "6"}, "1"},
    {2, {"24", "-56"}, "1296"},
    {2, {"6", "8"}, "24"},
    {1, {"5"}, "120"},
    {2, {"2", "8"}, "256"},
    {1, {"144"}, "12"},
    {1, {"-8"}, "-2"},
    {1, {"30"}, "0.5"},
    {1, {"60"}, "0.5"},
    {1, {"45"}, "1"},
    {1, {"1"}, "0"},
    {1, {"1000"}, "3"},
    {1, {"-5"}, "5"},
    {1, {"25"}, "0.25"},
    {1, {"4"}, "0.25"},
    {0, {0}, "3.14159265"},
    {0, {0}, "2.71828183"},
    {3, {"1", "-5", "6"}, "1"},
    {3, {"1", "-4", "3"}, "2"},
    {2, {"1", "-4"}, "2"},
    {4, {"1", "-4", "3", "2"}, "-1"},
    {1, {"52"}, "80658175170943878571660636856403766975289505440883277824000000000000"},
    {2, {"52", "5"}, "311875200"},
    {2, {"52", "5"}, "2598960"}};

static unsigned checked_forms, checked_screens, checked_fractions;
static void check_screen(Calculator* a, Canvas* c) {
    render(a, c);
    for(unsigned i = 0; i < c->count; i++)
        assert(c->y[i] >= 0 && c->y[i] <= 64);
    for(unsigned i = 0; i < c->lines; i++) {
        assert(c->lx1[i] >= 0 && c->lx1[i] < 128 && c->lx2[i] >= 0 && c->lx2[i] < 128);
        assert(c->ly1[i] >= 0 && c->ly1[i] < 64 && c->ly2[i] >= 0 && c->ly2[i] < 64);
    }
    ++checked_screens;
}
static void choose_menu(Calculator* a, unsigned index, Canvas* c) {
    assert(index < 8);
    a->page = PageTools;
    a->menu = 0;
    for(unsigned i = 0; i < index; i++)
        navigate(a, InputKeyDown);
    assert(a->menu == index);
    check_screen(a, c);
    select_key(a);
}
static bool scrollbar(Canvas* c) {
    for(unsigned i = 0; i < c->lines; i++)
        if(c->lx1[i] == 127 && c->lx2[i] == 127 && c->ly1[i] == 12 && c->ly2[i] == 51) return true;
    return false;
}
static void check_document(Calculator* a, Canvas* c, bool formula) {
    unsigned max = study_scroll_max(a);
    bool heading = false, examples = false;
    unsigned bars = 0;
    bool saw_num[7] = {0}, saw_den[7] = {0};
    const StudyLesson* l = study_lesson(a);
    for(unsigned row = 0; row <= max; row++) {
        assert(a->study_page == row);
        check_screen(a, c);
        if(max) assert(scrollbar(c));
        for(unsigned j = 0; j < c->lines; j++)
            if(c->ly1[j] == c->ly2[j] && c->ly1[j] >= 12 && c->ly1[j] <= 52 &&
               c->lx2[j] > c->lx1[j] + 3)
                ++bars;
        for(unsigned i = 0; i < l->n && formula; i++)
            if(l->eq[i].den) {
                saw_num[i] |= contains(c, l->eq[i].num);
                saw_den[i] |=
                    contains(c, l->eq[i].den[0] == '@' ? l->eq[i].den + 1 : l->eq[i].den);
            }
        heading |= contains(c, a->polish ? "LEGENDA / JEDN." : "LEGEND / UNITS");
        examples |= contains(c, a->polish ? "PRZYKLAD / UWAGI" : "WORKED EXAMPLE");
        navigate(a, InputKeyDown);
    }
    assert(a->study_page == max);
    if(formula) {
        assert(heading);
        for(unsigned i = 0; i < l->n; i++)
            if(l->eq[i].den) {
                assert(saw_num[i] && saw_den[i]);
                ++checked_fractions;
            }
        unsigned expected = 0;
        for(unsigned i = 0; i < l->n; i++)
            if(l->eq[i].den) ++expected;
        assert(bars >= expected);
    } else
        assert(examples);
    navigate(a, InputKeyRight);
    assert(a->study_page == max);
    while(a->study_page)
        navigate(a, InputKeyUp);
    navigate(a, InputKeyLeft);
    assert(a->study_page == 0);
    check_screen(a, c);
    if(max) {
        navigate(a, InputKeyRight);
        assert(a->study_page == (max < 4 ? max : 4));
        navigate(a, InputKeyLeft);
        assert(a->study_page == 0);
    }
}
static void check_lesson_pages(Calculator* a, Canvas* c, bool calculate) {
    assert(a->page == PageStudyAction && a->action_index == 0);
    check_screen(a, c);
    assert(contains(c, a->polish ? "Wzor i legenda" : "Formula + legend"));
    assert(contains(c, a->polish ? "Opis / przyklad" : "Description / example"));
    assert(contains(c, a->polish ? "Oblicz" : "Calculate"));
    select_key(a);
    assert(a->page == PageStudyFormula);
    check_screen(a, c);
    back(a);
    assert(a->page == PageStudyAction && a->action_index == 0);
    select_key(a);
    check_document(a, c, true);
    select_key(a);
    assert(a->page == PageStudyDescription && a->action_index == 1);
    check_document(a, c, false);
    if(!calculate) {
        back(a);
        return;
    }
    select_key(a);
}
static void test_family(
    Calculator* a,
    Canvas* c,
    unsigned category,
    unsigned enum_cat,
    bool sci,
    bool* visited) {
    choose_menu(a, category, c);
    assert(a->page == PageStudyGroups && a->study_category == enum_cat);
    unsigned n;
    const StudyGroup* g = study_groups(a->study_category, &n);
    for(unsigned i = 0; i < n; i++) {
        assert(a->group_index == i);
        check_screen(a, c);
        select_key(a);
        for(unsigned j = 0; j < g[i].n; j++) {
            assert(a->page == PageStudyOps && a->op_index == j);
            check_screen(a, c);
            unsigned id = g[i].id[j];
            select_key(a);
            if(sci && id == SciCount) {
                assert(a->study_kind == StudyAdvanced);
                check_lesson_pages(a, c, false);
                assert(a->page == PageStudyAction);
                back(a);
                navigate(a, InputKeyDown);
                continue;
            }
            assert(!visited[id]);
            visited[id] = true;
            assert(
                sci ? a->study_kind == StudyScience && a->science_index == id :
                      a->study_kind == StudyLab && a->formula == id);
            check_lesson_pages(a, c, true);
            const Case* t = sci ? &scicases[id] : &labcases[id];
            if(t->n) {
                assert(a->page == (sci ? PageScienceInput : PageLabInput));
                form_enter(a, c, t->v, t->n, sci);
            }
            bool big = sci && science_big(id);
            assert(a->page == (big ? PageBigResult : sci ? PageScienceResult : PageLabResult));
            const char* actual = big ? a->big_text : sci ? a->science_text[0] : a->lab_result;
            if(strcmp(actual, t->w)) {
                fprintf(stderr, "id %u got %s expected %s\n", id, actual, t->w);
                assert(0);
            }
            if(big) {
                unsigned max = big_scroll_max(a);
                for(unsigned row = 0; row <= max; row++) {
                    assert(a->big_scroll == row);
                    check_screen(a, c);
                    if(max) assert(scrollbar(c));
                    navigate(a, InputKeyDown);
                }
                assert(a->big_scroll == max);
            }
            check_screen(a, c);
            ++checked_forms;
            back(a);
            assert(a->page == PageStudyAction && a->action_index == 2);
            back(a);
            assert(a->page == PageStudyOps && a->op_index == j);
            navigate(a, InputKeyDown);
        }
        back(a);
        assert(a->page == PageStudyGroups && a->group_index == i);
        navigate(a, InputKeyDown);
    }
    back(a);
    assert(a->page == PageTools && a->menu == category);
}
static void test_study_locale(bool pl) {
    Calculator a = {0};
    Canvas c = {0};
    a.polish = pl;
    a.page = PageTools;
    a.saved_row = 3;
    reset(&a);
    strcpy(a.ans, "0");
    bool lab_seen[LAB_COUNT] = {0}, sci_seen[SciCount] = {0};
    test_family(&a, &c, 1, CatScience, true, sci_seen);
    test_family(&a, &c, 2, CatElectronics, false, lab_seen);
    test_family(&a, &c, 3, CatPhysics, false, lab_seen);
    test_family(&a, &c, 4, CatHeat, false, lab_seen);
    for(unsigned i = 0; i < LAB_COUNT; i++)
        assert(lab_seen[i]);
    for(unsigned i = 0; i < SciCount; i++)
        assert(sci_seen[i]);
    choose_menu(&a, 5, &c);
    assert(a.study_kind == StudyProg);
    check_lesson_pages(&a, &c, true);
    assert(a.page == PageProg);
    check_screen(&a, &c);
    for(const char* s = "255"; *s; s++) {
        char t[2] = {*s, 0};
        choose(&a, &dec_labels[0][0], 4, 4, t);
    }
    prog_select(&a, "=");
    assert(a.page == PageProgResult);
    check_screen(&a, &c);
    assert(contains(&c, "255"));
    navigate(&a, InputKeyRight);
    check_screen(&a, &c);
    assert(contains(&c, "FF"));
    navigate(&a, InputKeyRight);
    check_screen(&a, &c);
    assert(contains(&c, "1111 1111") || contains(&c, "11111111"));
    for(unsigned mode = 0; mode < 2; mode++) {
        choose_menu(&a, 6, &c);
        assert(a.page == PageStudyOps);
        if(mode) navigate(&a, InputKeyDown);
        select_key(&a);
        assert(a.study_kind == (mode ? StudySmdC : StudySmdR));
        check_lesson_pages(&a, &c, true);
        assert(a.page == PageSmd && a.smd_cap == (mode != 0));
        for(const char* s = mode ? "104" : "472"; *s; s++) {
            char t[2] = {*s, 0};
            choose(&a, &smd_labels[0][0], 4, 4, t);
        }
        check_screen(&a, &c);
        assert(!strcmp(a.smd_result, mode ? "100 nF" : "4.7 kOhm"));
    }
    choose_menu(&a, 7, &c);
    assert(a.polish != pl);
    select_key(&a);
    assert(a.polish == pl);
    choose_menu(&a, 0, &c);
    assert(a.page == PageCalc);
    reset(&a);
    a.row = 3;
    a.col = 0;
    for(const char* s = "(2+3)*4"; *s; s++) {
        char t[2] = {*s, 0};
        choose(&a, &labels[0][0], 4, 6, t);
    }
    evaluate(&a);
    assert(!strcmp(a.result, "20"));
    check_screen(&a, &c);
    // Real keyboard positions and gestures, including a held OK followed by repeats.
    reset(&a);
    a.row = 2;
    a.col = 5;
    check_screen(&a, &c);
    assert(contains(&c, pl ? "Trzymaj OK: menu" : "Hold OK: menu"));
    bool radical = false;
    for(unsigned i = 0; i < c.lines; i++)
        if(c.ly1[i] == 47 && c.ly2[i] == 50 && c.lx1[i] >= 106) radical = true;
    assert(radical);
    handle_ok(&a, InputTypePress);
    handle_ok(&a, InputTypeShort);
    handle_ok(&a, InputTypeRelease);
    assert(!strcmp(a.expr, "sqrt("));
    for(const char* s = "81)"; *s; s++) {
        char t[2] = {*s, 0};
        choose(&a, &labels[0][0], 4, 6, t);
    }
    choose(&a, &labels[0][0], 4, 6, "=");
    assert(!strcmp(a.result, "9"));
    reset(&a);
    a.row = 3;
    a.col = 4;
    handle_ok(&a, InputTypePress);
    handle_ok(&a, InputTypeShort);
    handle_ok(&a, InputTypeRelease);
    assert(!strcmp(a.expr, "cbrt("));
    for(const char* s = "27)"; *s; s++) {
        char t[2] = {*s, 0};
        choose(&a, &labels[0][0], 4, 6, t);
    }
    choose(&a, &labels[0][0], 4, 6, "=");
    assert(!strcmp(a.result, "3"));
    a.row = 2;
    a.col = 5;
    handle_ok(&a, InputTypePress);
    handle_ok(&a, InputTypeLong);
    handle_ok(&a, InputTypeRepeat);
    handle_ok(&a, InputTypeLong);
    handle_ok(&a, InputTypeShort);
    assert(a.page == PageTools && a.menu == 0 && !strcmp(a.expr, "cbrt(27)"));
    handle_ok(&a, InputTypeRelease);
    check_screen(&a, &c);
    handle_ok(&a, InputTypePress);
    handle_ok(&a, InputTypeShort);
    handle_ok(&a, InputTypeRelease);
    assert(a.page == PageCalc && a.row == 2 && a.col == 5 && !strcmp(a.result, "3"));
    puts(pl ? "PASS PL: roots and long OK" : "PASS EN: roots and long OK");
    printf(
        "PASS %s: all 74 study actions, scrolling combined formulas/legends and contextual examples, results and back-navigation, SMD/base/raw calculator\n",
        pl ? "PL" : "EN");
}
static void test_big_ui_edge(bool pl) {
    Calculator a = {0};
    Canvas c = {0};
    a.polish = pl;
    a.study_kind = StudyScience;
    a.science_index = SciExactFactorial;
    science_begin(&a);
    strcpy(a.scratch, "201");
    science_next(&a);
    assert(a.field == 0 && a.status);
    strcpy(a.scratch, "2.5");
    science_next(&a);
    assert(a.field == 0 && a.status);
    strcpy(a.scratch, "200");
    science_next(&a);
    assert(a.page == PageBigResult && !a.status && strlen(a.big_text) == 375);
    unsigned max = big_scroll_max(&a);
    assert(max == 21);
    for(unsigned i = 0; i <= max; i++) {
        assert(a.big_scroll == i);
        check_screen(&a, &c);
        assert(scrollbar(&c));
        navigate(&a, InputKeyDown);
    }
    navigate(&a, InputKeyLeft);
    assert(a.big_scroll == max - 4);
    navigate(&a, InputKeyRight);
    assert(a.big_scroll == max);
    navigate(&a, InputKeyUp);
    assert(a.big_scroll == max - 1);
    back(&a);
    assert(a.page == PageStudyAction);
    a.science_index = SciCombinations;
    science_begin(&a);
    strcpy(a.scratch, "52");
    science_next(&a);
    strcpy(a.scratch, "53");
    science_next(&a);
    assert(a.field == 1 && a.status);
    strcpy(a.scratch, "5");
    science_next(&a);
    assert(a.page == PageBigResult && !a.status && !strcmp(a.big_text, "2598960"));
    puts(
        pl ? "PASS PL exact bigint limits and scrolling" :
             "PASS EN exact bigint limits and scrolling");
}
static void test_relativity_ui(bool pl) {
    Calculator a = {0};
    Canvas c = {0};
    a.polish = pl;
    a.study_kind = StudyLab;
    a.study_category = CatPhysics;
    a.physics = true;
    a.formula = 46;
    lab_begin(&a);
    a.unit_choice = 1;
    strcpy(a.scratch, "60");
    lab_next(&a);
    assert(a.field == 1);
    strcpy(a.scratch, "0.8");
    lab_next(&a);
    assert(a.page == PageLabResult && !a.status && !strcmp(a.lab_result, "100"));
    check_screen(&a, &c);
    assert(contains(&c, "min"));
    a.formula = 45;
    lab_begin(&a);
    a.unit_choice = 1;
    strcpy(a.scratch, "299792458");
    lab_next(&a);
    assert(a.field == 0 && a.status);
    check_screen(&a, &c);
    strcpy(a.scratch, "239833966.4");
    lab_next(&a);
    assert(a.page == PageLabResult && !a.status && !strcmp(a.lab_result, "1.66666667"));
    check_screen(&a, &c);
    a.formula = 45;
    study_page_start(&a, PageStudyFormula);
    bool radical = false;
    for(unsigned i = 0; i <= study_scroll_max(&a); i++) {
        a.study_page = i;
        check_screen(&a, &c);
        for(unsigned j = 0; j < c.lines; j++)
            if(c.lx2[j] == c.lx1[j] + 3 && c.ly2[j] == c.ly1[j] - 6) radical = true;
    }
    assert(radical);
    puts(
        pl ? "PASS PL relativity units, speed limit, graphic radical" :
             "PASS EN relativity units, speed limit, graphic radical");
}
int main(void) {
    test_relativity_ui(false);
    test_relativity_ui(true);
    test_big_ui_edge(false);
    test_big_ui_edge(true);
    test_study_locale(false);
    test_study_locale(true);
    printf(
        "PASS %u calculations, %u rendered study screens, %u horizontal fraction bars\n",
        checked_forms,
        checked_screens,
        checked_fractions);
    assert(checked_forms == 148 && checked_fractions > 50);
    return 0;
}
