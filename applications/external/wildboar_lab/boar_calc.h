#pragma once

#include <stddef.h>
#include <stdint.h>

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
    uint8_t storage_id;
} BoarCalcFormula;

typedef enum {
    BoarCalcOk,
    BoarCalcFirstMustBePositive,
    BoarCalcSecondMustBePositive,
} BoarCalcResult;

enum {
    BoarCalcFormulaCount = 7
};
extern const BoarCalcFormula boar_calc_formulas[BoarCalcFormulaCount];
extern const size_t boar_calc_count;

size_t boar_calc_input_count(const BoarCalcFormula* formula);
BoarCalcResult boar_calc_evaluate(
    const BoarCalcFormula* formula,
    unsigned first_milli,
    unsigned second_milli,
    double* result);
