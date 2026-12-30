
#include "drmosfet_calculator.c"
int main(void) {
    printf("{");
    for(unsigned pl = 0; pl < 2; pl++) {
        Calculator a = {0};
        a.polish = pl;
        if(pl) printf(",");
        printf("\"%s\":{", pl ? "pl" : "en");
        for(unsigned family = 0; family < 3; family++) {
            if(family) printf(",");
            printf("\"%s\":[", family == 0 ? "lab" : family == 1 ? "science" : "generic");
            unsigned n = family == 0 ? LAB_COUNT : family == 1 ? SciCount : 4;
            for(unsigned i = 0; i < n; i++) {
                if(i) printf(",");
                if(family == 0) {
                    a.study_kind = StudyLab;
                    a.formula = i;
                } else if(family == 1) {
                    a.study_kind = StudyScience;
                    a.science_index = i;
                } else {
                    a.study_kind = i == 0 ? StudyProg :
                                   i == 1 ? StudySmdR :
                                   i == 2 ? StudySmdC :
                                            StudyAdvanced;
                }
                a.page = PageStudyFormula;
                unsigned f = study_scroll_max(&a);
                a.page = PageStudyDescription;
                unsigned d = study_scroll_max(&a);
                printf("[%u,%u]", f, d);
            }
            printf("]");
        }
        printf("}");
    }
    printf("}\n");
    return 0;
}
