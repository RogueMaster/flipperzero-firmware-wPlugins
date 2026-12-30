#pragma once
#include <stdbool.h>
#include <stddef.h>
#define BIG_MAX_N   200u
#define BIG_DEC_CAP 379u /* 42 * 9 digits + NUL, 200! needs 375 digits */
typedef enum {
    BigFactorial,
    BigPermutation,
    BigCombination
} BigKind;
typedef enum {
    BigOk,
    BigInput,
    BigOrder,
    BigOverflow
} BigStatus;
/* Only literal whole nonnegative decimal input; no floating-point evaluation. */
bool big_parse_n(const char* text, unsigned* out);
BigStatus big_calculate(BigKind kind, unsigned n, unsigned k, char out[BIG_DEC_CAP]);
unsigned big_lines(const char* decimal);
/* Five triplets (up to 19 characters) per row; reading all lines reconstructs decimal exactly. */
bool big_line(const char* decimal, unsigned row, char out[20]);
