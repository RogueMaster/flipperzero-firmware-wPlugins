// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the converter's double precision maths. The Flipper's app API
 * has no libm, and the converter must give the same numbers there and on a
 * PC, so it has its own: series that agree with the C library to the last
 * bit or two, which is what the Python tools it follows need (their results
 * are rounded to palette codes and 8-bit samples).
 */

#include <stdint.h>

#include "conv.h"

static const double LN2_HI = DC(6.93147180369123816490e-01),
                    LN2_LO = DC(1.90821492927058770002e-10);

static double scale2(double x, int32_t e) // x * 2^e
{
    union {
        double d;
        uint64_t u;
    } v = {x};
    int32_t be = (int32_t)((v.u >> 52) & 0x7ff) + e;
    if(be <= 0) return DC(0.0);
    v.u = (v.u & ~((uint64_t)0x7ff << 52)) | ((uint64_t)be << 52);
    return v.d;
}

double conv_log(double x) {
    if(x <= 0) return -DC(1e308);
    union {
        double d;
        uint64_t u;
    } v = {x};
    int32_t e = (int32_t)((v.u >> 52) & 0x7ff) - 1023;
    v.u = (v.u & 0x000fffffffffffffull) | 0x3ff0000000000000ull; // m in [1, 2)
    double m = v.d;
    if(m > DC(1.4142135623730951)) m *= DC(0.5), e++;
    // log(m) = 2 atanh(s), s = (m - 1) / (m + 1), |s| < 0.172
    const double s = (m - 1) / (m + 1), s2 = s * s;
    double t = 0, term = s;
    for(int k = 1; k < 40; k += 2) {
        t += term / k;
        term *= s2;
    }
    return e * LN2_HI + (2 * t + e * LN2_LO);
}

double conv_exp(double x) {
    if(x > 709) return DC(1e308);
    if(x < -745) return 0;
    const double kf = x * DC(1.4426950408889634) + (x >= 0 ? DC(0.5) : -DC(0.5));
    const int32_t k = (int32_t)kf;
    const double r = (x - k * LN2_HI) - k * LN2_LO; // |r| <= ln2 / 2
    double sum = 1, term = 1;
    for(int i = 1; i < 30; i++) {
        term *= r / i;
        sum += term;
    }
    return scale2(sum, k);
}

double conv_pow(double x, double y) {
    return x <= 0 ? 0 : conv_exp(y * conv_log(x));
}

double conv_sqrt(double x) {
    if(x <= 0) return 0;
    double r = conv_exp(DC(0.5) * conv_log(x));
    for(int i = 0; i < 3; i++) // Newton: to the last bit
        r = DC(0.5) * (r + x / r);
    return r;
}

// for |x| below a few radians, which is all the filters need
static double series_sin(double x) {
    double sum = x, term = x;
    for(int i = 1; i < 30; i++) {
        term *= -x * x / ((2 * i) * (2 * i + 1));
        sum += term;
    }
    return sum;
}

static double series_cos(double x) {
    double sum = 1, term = 1;
    for(int i = 1; i < 30; i++) {
        term *= -x * x / ((2 * i - 1) * (2 * i));
        sum += term;
    }
    return sum;
}

double conv_sin(double x) {
    return series_sin(x);
}
double conv_cos(double x) {
    return series_cos(x);
}
double conv_tan(double x) {
    return series_sin(x) / series_cos(x);
}

double conv_tanh(double x) {
    if(x > 20) return 1;
    if(x < -20) return -1;
    if(x > -DC(0.25) && x < DC(0.25)) // no cancellation: the series
    {
        // tanh x = x - x^3/3 + 2x^5/15 - 17x^7/315 + ... from sinh / cosh
        double s = x, c = 1, ts = x, tc = 1;
        for(int i = 1; i < 20; i++) {
            ts *= x * x / ((2 * i) * (2 * i + 1));
            tc *= x * x / ((2 * i - 1) * (2 * i));
            s += ts;
            c += tc;
        }
        return s / c;
    }
    const double e = conv_exp(2 * x);
    return (e - 1) / (e + 1);
}

// Python's and numpy's round(): half to even
int32_t conv_round_even(double v) {
    int32_t f = (int32_t)v;
    if(v < 0 && f != v) f--;
    const double d = v - f;
    return d > DC(0.5) || (d == DC(0.5) && (f & 1)) ? f + 1 : f;
}
