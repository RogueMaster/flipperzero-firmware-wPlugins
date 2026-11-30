#include "boar_calc.h"
#include <assert.h>
#include <math.h>

int main(void) {
    struct {
        unsigned first, second;
        double expected;
        size_t inputs;
    } cases[] = {
        {2000, 6000, 12, 2},
        {12000, 6000, 2, 2},
        {12000, 2000, 6, 2},
        {12000, 2000, 24, 2},
        {100000, 0, 2.99792458, 1},
        {3000, 0, 99.930819333333, 1},
        {433920, 0, 433920, 1},
    };
    assert(boar_calc_count == sizeof(cases) / sizeof(cases[0]));
    for(size_t i = 0; i < boar_calc_count; ++i) {
        double result;
        assert(boar_calc_input_count(&boar_calc_formulas[i]) == cases[i].inputs);
        assert(
            boar_calc_evaluate(&boar_calc_formulas[i], cases[i].first, cases[i].second, &result) ==
            BoarCalcOk);
        assert(fabs(result - cases[i].expected) < 1e-8);
        if(i == 1 || i == 2) {
            assert(
                boar_calc_evaluate(&boar_calc_formulas[i], 0, 0, &result) ==
                BoarCalcSecondMustBePositive);
        } else if(i == 4 || i == 5) {
            assert(
                boar_calc_evaluate(&boar_calc_formulas[i], 0, 0, &result) ==
                BoarCalcFirstMustBePositive);
        }
    }
    double result;
    assert(boar_calc_evaluate(&boar_calc_formulas[0], 1, 1, &result) == BoarCalcOk);
    assert(fabs(result - 1e-6) < 1e-15);
    assert(
        boar_calc_evaluate(&boar_calc_formulas[0], 999999999, 999999999, &result) == BoarCalcOk);
    assert(result > 999999000000.0);
}
