#pragma once

#include <stddef.h>

typedef enum {
    BoarCalcProduct,
    BoarCalcRatio,
    BoarCalcWave,
    BoarCalcMHzToKHz,
} BoarCalcOperation;

typedef struct {
    const char* title;
    const char* inputs[2];
    const char* result_unit;
    BoarCalcOperation operation;
} BoarCalcFormula;

typedef enum {
    BoarCalcOk,
    BoarCalcFirstMustBePositive,
    BoarCalcSecondMustBePositive,
} BoarCalcResult;

extern const BoarCalcFormula boar_calc_formulas[];
extern const size_t boar_calc_count;

size_t boar_calc_input_count(const BoarCalcFormula* formula);
BoarCalcResult boar_calc_evaluate(
    const BoarCalcFormula* formula,
    unsigned first_milli,
    unsigned second_milli,
    double* result);
