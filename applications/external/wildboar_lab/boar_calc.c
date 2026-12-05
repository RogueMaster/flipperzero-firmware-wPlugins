#include "boar_calc.h"

// These IDs match the formula indexes stored by releases before 1.0.
const BoarCalcFormula boar_calc_formulas[] = {
    {"Ohm: voltage", {"I (A)", "R (ohm)"}, "V", BoarCalcProduct, 0},
    {"Ohm: current", {"V (V)", "R (ohm)"}, "A", BoarCalcRatio, 1},
    {"Ohm: resistance", {"V (V)", "I (A)"}, "ohm", BoarCalcRatio, 2},
    {"DC power", {"V (V)", "I (A)"}, "W", BoarCalcProduct, 3},
    {"Wavelength", {"f (MHz)", NULL}, "m", BoarCalcWave, 4},
    {"Frequency", {"Wave (m)", NULL}, "MHz", BoarCalcWave, 5},
    {"MHz to kHz", {"f (MHz)", NULL}, "kHz", BoarCalcMHzToKHz, 6},
};

const size_t boar_calc_count = sizeof(boar_calc_formulas) / sizeof(boar_calc_formulas[0]);

size_t boar_calc_input_count(const BoarCalcFormula* formula) {
    return formula->inputs[1] ? 2 : 1;
}

BoarCalcResult boar_calc_evaluate(
    const BoarCalcFormula* formula,
    unsigned first_milli,
    unsigned second_milli,
    double* result) {
    const double first = first_milli / 1000.0;
    const double second = second_milli / 1000.0;
    switch(formula->operation) {
    case BoarCalcProduct:
        *result = first * second;
        break;
    case BoarCalcRatio:
        if(!second_milli) return BoarCalcSecondMustBePositive;
        *result = first / second;
        break;
    case BoarCalcWave:
        if(!first_milli) return BoarCalcFirstMustBePositive;
        *result = 299792458 / ((double)first_milli * 1000);
        break;
    case BoarCalcMHzToKHz:
        *result = first_milli;
        break;
    }
    return BoarCalcOk;
}
