#include <assert.h>
#include "../drmosfet_calculator.c"
static bool has(Canvas* c, const char* t) {
    for(unsigned i = 0; i < c->count; i++)
        if(!strcmp(c->text[i], t)) return true;
    return false;
}
int main(void) {
    for(unsigned pl = 0; pl < 2; pl++) {
        Calculator a = {0};
        Canvas c = {0};
        a.polish = pl;
        a.study_kind = StudyScience;
        a.science_index = SciQuadratic;
        study_page_start(&a, PageStudyFormula);
        assert(!a.text_ok);
        for(unsigned i = 0; i <= study_scroll_max(&a); i++) {
            a.study_page = i;
            draw(&c, &a);
        }
        assert(has(&c, pl ? "Brak tekstu na SD." : "SD text unavailable."));
        assert(has(&c, pl ? "Obliczenia dzialaja." : "Calc still works."));
        study_page_start(&a, PageStudyDescription);
        assert(!a.text_ok);
        study_begin_calculation(&a);
        a.values[0] = 1;
        a.values[1] = -5;
        a.values[2] = 6;
        science_finish(&a);
        assert(
            a.status == 0 && a.science_result.count == 3 && a.science_result.value[1] == 3 &&
            a.science_result.value[2] == 2);
    }
    puts("PASS missing SD asset: PL/EN warning, formula navigation, root calculation intact");
    return 0;
}
