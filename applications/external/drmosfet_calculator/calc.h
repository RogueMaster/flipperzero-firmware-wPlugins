#pragma once
#include <stddef.h>
#define CALC_EXPR_CAP 49
#define CALC_OUT_CAP  32
typedef enum {
    CalcOk,
    CalcSyntax,
    CalcDivZero,
    CalcRange,
    CalcDomain
} CalcStatus;
CalcStatus calc_eval(const char* expr, double* result);
void calc_format(double value, char out[CALC_OUT_CAP]);
const char* calc_error(CalcStatus status);

typedef enum {
    SciQuadratic,
    SciCardano,
    SciLcm,
    SciFactorial,
    SciPower,
    SciSqrt,
    SciCbrt,
    SciSin,
    SciCos,
    SciTan,
    SciLn,
    SciLog,
    SciAbs,
    SciPercent,
    SciReciprocal,
    SciPi,
    SciE,
    SciQuadraticDelta,
    SciQuadraticVertex,
    SciQuadraticAxis,
    SciQuadraticValue,
    SciExactFactorial,
    SciPermutations,
    SciCombinations,
    SciCount
} ScienceKind;
typedef struct {
    double value[4];
    unsigned count;
} ScienceResult;
CalcStatus calc_science(ScienceKind kind, const double* args, ScienceResult* result);
