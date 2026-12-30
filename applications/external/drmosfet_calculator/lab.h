#pragma once
#include "calc.h"
#include <stdbool.h>
#include <stdint.h>
#define LAB_ELECTRONICS_COUNT 28
#define LAB_PHYSICS_END       34
#define LAB_HEAT_END          45
#define LAB_RELATIVITY_START  45
#define LAB_COUNT             50
#define BASE_CAP              65
typedef struct {
    const char* title;
    const char* inputs[3];
    const char* unit;
    unsigned n;
} LabFormula;
extern const LabFormula lab_formulas[LAB_COUNT];
CalcStatus lab_calculate(unsigned id, const double v[3], double* result);
bool lab_signed_input(unsigned id, unsigned field);
CalcStatus lab_doppler_details(unsigned id, const double v[3], double* received, double* shift);
bool base_parse(const char* text, unsigned base, uint64_t* value);
void base_format(uint64_t value, unsigned base, char out[BASE_CAP]);

CalcStatus smd_decode(const char* code, double* ohms);
void smd_format(double ohms, char out[CALC_OUT_CAP]);

typedef enum {
    LabUnitNone,
    LabUnitVolt,
    LabUnitMilliamp,
    LabUnitOhm,
    LabUnitMicrofarad,
    LabUnitHertz,
    LabUnitMillihenry,
    LabUnitMillis,
    LabUnitWatt,
    LabUnitMilliampHour,
    LabUnitSpeed,
    LabUnitSeconds,
    LabUnitBeta
} LabUnitKind;
LabUnitKind lab_unit_kind(const char* label);
unsigned lab_unit_count(LabUnitKind kind);
const char* lab_unit_name(LabUnitKind kind, unsigned index);
double lab_unit_scale(LabUnitKind kind, unsigned index, double value);
CalcStatus cap_decode(const char* code, double* pf);
void cap_format(double pf, char out[CALC_OUT_CAP]);
