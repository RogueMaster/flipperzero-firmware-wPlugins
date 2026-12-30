#include "calc.h"
#include "lab.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static void expect(const char* expr, const char* expected) {
    double value = 0;
    char out[CALC_OUT_CAP];
    assert(calc_eval(expr, &value) == CalcOk);
    calc_format(value, out);
    if(strcmp(out, expected)) {
        fprintf(stderr, "%s => %s, expected %s\n", expr, out, expected);
        assert(0);
    }
}
static void err(const char* expr, CalcStatus expected) {
    double value = 0;
    assert(calc_eval(expr, &value) == expected);
}
static void lab(unsigned id, double a, double b, double c, const char* wanted) {
    double values[3] = {a, b, c}, v = 0;
    char out[CALC_OUT_CAP];
    assert(lab_calculate(id, values, &v) == CalcOk);
    calc_format(v, out);
    if(strcmp(out, wanted)) {
        fprintf(stderr, "lab %u: %s vs %s\n", id, out, wanted);
        assert(0);
    }
}
static void base_test(const char* s, unsigned from, unsigned to, const char* wanted) {
    uint64_t v = 0;
    char out[BASE_CAP];
    assert(base_parse(s, from, &v));
    base_format(v, to, out);
    assert(!strcmp(out, wanted));
}
static void smd(const char* code, const char* wanted) {
    double v = 0;
    char out[CALC_OUT_CAP];
    assert(smd_decode(code, &v) == CalcOk);
    smd_format(v, out);
    if(strcmp(out, wanted)) {
        fprintf(stderr, "%s: %s vs %s\n", code, out, wanted);
        assert(0);
    }
}
static void
    sci(ScienceKind kind,
        double x,
        double y,
        double z,
        unsigned count,
        const char* a,
        const char* b,
        const char* c) {
    double args[3] = {x, y, z};
    ScienceResult r = {0};
    char out[CALC_OUT_CAP];
    assert(calc_science(kind, args, &r) == CalcOk);
    assert(r.count == count);
    const char* expected[3] = {a, b, c};
    for(unsigned i = 0; i < count; i++) {
        calc_format(r.value[i], out);
        assert(!strcmp(out, expected[i]));
    }
}
int main(void) {
    expect("20/(2^2)", "5");
    expect("20/2^2", "5");
    expect("(8+2)^2/4", "25");
    expect("sqrt(144)+2^3", "20");
    expect("(-3)^2+4", "13");
    expect("5*(2+3)^2", "125");
    expect("2+3*4", "14");
    expect("(2+3)*4", "20");
    expect("12/4", "3");
    expect("-3*-2", "6");
    expect("1--2", "3");
    expect(".5+.25", "0.75");
    expect("0.1+0.2", "0.3");
    expect("1/3", "0.333333333");
    expect("2*1e+9", "2e+9");
    expect("0-123.4", "-123.4");
    expect("1/100000", "1e-5");
    expect("1/10000", "0.0001");
    expect("999999999.9", "1e+9");
    expect("12+35+7", "54");
    expect("2+-(-3)", "5");
    expect("0", "0");
    expect("2*(3+4/2)", "10");
    expect(" 2 + 3 ", "5");
    expect("1e-9*2", "2e-9");
    expect("10/4/2", "1.25");
    expect("3.", "3");
    err("1/0", CalcDivZero);
    err("1/(2-2)", CalcDivZero);
    err("1e99*10", CalcRange);
    err("", CalcSyntax);
    err("1+", CalcSyntax);
    err("1..2", CalcSyntax);
    err("(2+3", CalcSyntax);
    err("2(3)", CalcSyntax);
    err("1e", CalcSyntax);
    err("((((((((((((((1))))))))))))))", CalcSyntax);
    expect("5!", "120");
    expect("0!", "1");
    expect("(3+2)!", "120");
    expect("2^3^2", "512");
    expect("-2^2", "-4");
    expect("(-2)^2", "4");
    expect("2^-2", "0.25");
    expect("9^0.5", "3");
    expect("2^(-1)", "0.5");
    expect("sqrt(144)", "12");
    expect("sqrt(0)", "0");
    expect("cbrt(64)", "4");
    expect("cbrt(-8)", "-2");
    expect("cbrt(0)", "0");
    expect("cbrt(0.001)", "0.1");
    expect("cbrt(64)+cbrt(-8)", "2");
    expect("abs(-3)", "3");
    expect("20%*150", "30");
    expect("sin(30)", "0.5");
    expect("cos(60)", "0.5");
    expect("tan(45)", "1");
    expect("sin(180)", "0");
    expect("ln(e)", "1");
    expect("log(1000)", "3");
    expect("pi", "3.14159265");
    expect("D(1,-5,6)", "1");
    expect("X1(1,-5,6)", "3");
    expect("X2(1,-5,6)", "2");
    expect("D(1,2,1)", "0");
    expect("D(1,0,1)", "-4");
    expect("X1(1,2,1)", "-1");
    expect("X1(1,100000000,1)", "-1e-8");
    expect("X2(1,100000000,1)", "-100000000");
    err("(-1)!", CalcDomain);
    err("1.5!", CalcDomain);
    err("70!", CalcRange);
    err("sqrt(-1)", CalcDomain);
    err("ln(0)", CalcDomain);
    err("tan(90)", CalcDomain);
    err("X1(0,3,2)", CalcDomain);
    err("X2(1,0,1)", CalcDomain);
    err("D(1,2)", CalcSyntax);
    err("(-2)^0.5", CalcDomain);
    err("0^0", CalcDomain);
    lab(0, 1000, 5, 0, "5");
    lab(1, 5, 1000, 0, "5");
    lab(2, 5, 10, 0, "500");
    lab(3, 12, 500, 0, "6");
    lab(4, 12, 1000, 2000, "8");
    lab(5, 5, 2, 10, "300");
    lab(6, 5, 2, 10, "0.03");
    lab(7, 1000, 100, 0, "100");
    lab(8, 1000, 1, 0, "159.154943");
    lab(9, 100, 100, 0, "50");
    lab(10, 100, 220, 0, "320");
    double r = 0;
    double zero[3] = {5, 0, 0};
    assert(lab_calculate(1, zero, &r) == CalcDivZero);
    double led[3] = {2, 3, 10};
    assert(lab_calculate(5, led, &r) == CalcDomain);
    double neg[3] = {-5, 10, 0};
    assert(lab_calculate(0, neg, &r) == CalcDomain);
    base_test("255", 10, 16, "FF");
    base_test("FF", 16, 2, "11111111");
    base_test("101010", 2, 10, "42");
    base_test("FFFFFFFFFFFFFFFF", 16, 10, "18446744073709551615");
    base_test("18446744073709551615", 10, 16, "FFFFFFFFFFFFFFFF");
    base_test(
        "FFFFFFFFFFFFFFFF",
        16,
        2,
        "1111111111111111111111111111111111111111111111111111111111111111");
    base_test("0", 2, 10, "0");
    uint64_t bv = 0;
    assert(!base_parse("18446744073709551616", 10, &bv));
    assert(!base_parse("10000000000000000", 16, &bv));
    assert(!base_parse("102", 2, &bv));
    assert(!base_parse("G", 16, &bv));
    smd("103", "10 kOhm");
    smd("472", "4.7 kOhm");
    smd("4702", "47 kOhm");
    smd("100", "10 Ohm");
    smd("1000", "100 Ohm");
    smd("1001", "1 kOhm");
    smd("105", "1 MOhm");
    smd("1004", "1 MOhm");
    smd("2205", "22 MOhm");
    smd("000", "0 Ohm");
    smd("0000", "0 Ohm");
    smd("4R7", "4.7 Ohm");
    smd("1R00", "1 Ohm");
    smd("R22", "220 mOhm");
    smd("0R05", "50 mOhm");
    smd("9999", "999 GOhm");
    double sv = 0;
    assert(smd_decode("12", &sv) == CalcSyntax);
    assert(smd_decode("12A", &sv) == CalcSyntax);
    assert(smd_decode("R2R", &sv) == CalcSyntax);
    assert(smd_decode("12345", &sv) == CalcSyntax);
    sci(SciQuadratic, 1, -5, 6, 3, "1", "3", "2");
    sci(SciQuadraticDelta, 1, -5, 6, 1, "1", 0, 0);
    sci(SciQuadraticDelta, 1, 0, 1, 1, "-4", 0, 0);
    sci(SciQuadraticDelta, 1, 2, 1, 1, "0", 0, 0);
    sci(SciQuadraticVertex, 1, -4, 3, 2, "2", "-1", 0);
    sci(SciQuadraticVertex, -1, 4, -3, 2, "2", "1", 0);
    sci(SciQuadraticAxis, 1, -4, 0, 1, "2", 0, 0);
    double qargs[4] = {1, -4, 3, 2};
    ScienceResult qr;
    assert(
        calc_science(SciQuadraticValue, qargs, &qr) == CalcOk && qr.count == 1 &&
        qr.value[0] == -1);
    qargs[3] = -2;
    assert(calc_science(SciQuadraticValue, qargs, &qr) == CalcOk && qr.value[0] == 15);
    qargs[0] = 0;
    for(ScienceKind k = SciQuadraticDelta; k <= SciQuadraticValue; k++)
        assert(calc_science(k, qargs, &qr) == CalcDomain);
    sci(SciQuadratic, 1, 0, 1, 1, "-4", 0, 0);
    sci(SciQuadratic, 1, 2, 1, 3, "0", "-1", "-1");
    sci(SciQuadratic, 1, 100000000, 1, 3, "1e+16", "-1e-8", "-100000000");
    sci(SciFactorial, 5, 0, 0, 1, "120", 0, 0);
    sci(SciPower, 2, 8, 0, 1, "256", 0, 0);
    sci(SciSqrt, 144, 0, 0, 1, "12", 0, 0);
    sci(SciCbrt, -8, 0, 0, 1, "-2", 0, 0);
    {
        const double inputs[][3] = {
            {24, -56, 0}, {9, -26, 0}, {6, -7, 0}, {-3, 2, 0}, {-7, 6, 0}, {0, 0, 0}, {3, 0, 0}};
        const char* expected[][4] = {
            {"1296", "64", "-8", "2"},
            {"196", "27", "-1", "2"},
            {"20.25", "8", "-1", "1"},
            {"0", "-1", "-2", "1"},
            {"-3.7037037", "-3", "1", "2"},
            {"0", "0", "0", "0"},
            {"1", "1", "-1", "0"}};
        for(unsigned k = 0; k < sizeof(inputs) / sizeof(inputs[0]); k++) {
            ScienceResult cr = {0};
            assert(calc_science(SciCardano, inputs[k], &cr) == CalcOk);
            assert(cr.count == 4);
            for(unsigned i = 0; i < 4; i++) {
                char out[CALC_OUT_CAP];
                calc_format(cr.value[i], out);
                if(strcmp(out, expected[k][i])) {
                    fprintf(
                        stderr,
                        "Cardano case %u, slot %u got %s expected %s\n",
                        k,
                        i,
                        out,
                        expected[k][i]);
                    assert(0);
                }
            }
        }
    }
    sci(SciSin, 30, 0, 0, 1, "0.5", 0, 0);
    sci(SciCos, 60, 0, 0, 1, "0.5", 0, 0);
    sci(SciTan, 45, 0, 0, 1, "1", 0, 0);
    sci(SciLn, 1, 0, 0, 1, "0", 0, 0);
    sci(SciLog, 1000, 0, 0, 1, "3", 0, 0);
    sci(SciAbs, -5, 0, 0, 1, "5", 0, 0);
    sci(SciPercent, 25, 0, 0, 1, "0.25", 0, 0);
    sci(SciReciprocal, 4, 0, 0, 1, "0.25", 0, 0);
    sci(SciPi, 0, 0, 0, 1, "3.14159265", 0, 0);
    sci(SciE, 0, 0, 0, 1, "2.71828183", 0, 0);
    ScienceResult sr = {0};
    double sargs[3] = {0, 1, 1};
    assert(calc_science(SciQuadratic, sargs, &sr) == CalcDomain);
    sargs[0] = -1;
    assert(calc_science(SciSqrt, sargs, &sr) == CalcDomain);
    sargs[0] = 0;
    assert(calc_science(SciReciprocal, sargs, &sr) == CalcDivZero);
    sargs[0] = 90;
    assert(calc_science(SciTan, sargs, &sr) == CalcDomain);
    sci(SciLcm, 6, 8, 0, 3, "24", "4", "3");
    sci(SciLcm, 21, 6, 0, 3, "42", "2", "7");
    sci(SciLcm, 12, 12, 0, 3, "12", "1", "1");
    sci(SciLcm, 1, 7, 0, 3, "7", "7", "1");
    sci(SciLcm, 13, 17, 0, 3, "221", "17", "13");
    double lcargs[3] = {999999, 1000000, 0};
    ScienceResult lc = {0};
    assert(
        calc_science(SciLcm, lcargs, &lc) == CalcOk && lc.count == 3 &&
        lc.value[0] == 999999000000.0 && lc.value[1] == 1000000 && lc.value[2] == 999999);
    lcargs[0] = 0;
    assert(calc_science(SciLcm, lcargs, &lc) == CalcDomain);
    lcargs[0] = 2.5;
    assert(calc_science(SciLcm, lcargs, &lc) == CalcDomain);
    lcargs[0] = -4;
    assert(calc_science(SciLcm, lcargs, &lc) == CalcDomain);
    lcargs[0] = 1000001;
    assert(calc_science(SciLcm, lcargs, &lc) == CalcRange);
    lab(11, 10, 100, 0, "1");
    lab(12, 100, 100, 0, "1");
    lab(13, 10, 5, 1000, "1000");
    lab(14, 10, 5, 1000, "1000");
    lab(15, 100, 200, 0, "300");
    lab(16, 100, 100, 0, "50");
    lab(17, 1000, 1, 0, "159.154943");
    lab(18, 1000, 1, 0, "6.28318531");
    lab(19, 1, 1, 0, "5032.92121");
    lab(20, 2, 10, 0, "20");
    lab(21, 5, 20, 0, "1");
    lab(22, 1, 0, 0, "1000");
    lab(23, 1000, 10, 0, "50");
    lab(24, 2000, 100, 0, "20");
    lab(25, 1, 10, 0, "-20");
    lab(26, 100, 1, 0, "20");
    lab(27, 1, 1000, 0, "2");
    assert(lab_unit_kind("I [mA]") == LabUnitMilliamp && lab_unit_count(LabUnitMilliamp) == 3);
    assert(lab_unit_scale(LabUnitMilliamp, 1, 0.02) == 20);
    assert(lab_unit_scale(LabUnitOhm, 1, 4.7) == 4700);
    assert(lab_unit_scale(LabUnitMicrofarad, 1, 100) == 0.1);
    assert(lab_unit_scale(LabUnitHertz, 1, 2) == 2000);
    assert(!strcmp(lab_unit_name(LabUnitMicrofarad, 2), "pF"));
    double pf = 0;
    char cf[CALC_OUT_CAP];
    assert(cap_decode("104", &pf) == CalcOk);
    cap_format(pf, cf);
    assert(!strcmp(cf, "100 nF"));
    assert(cap_decode("105", &pf) == CalcOk);
    cap_format(pf, cf);
    assert(!strcmp(cf, "1 uF"));
    assert(cap_decode("472", &pf) == CalcOk);
    cap_format(pf, cf);
    assert(!strcmp(cf, "4.7 nF"));
    assert(cap_decode("4R7", &pf) == CalcSyntax);
    assert(cap_decode("1001", &pf) == CalcSyntax);
    lab(28, 1000, 34.342, 20, "1111.11111");
    lab(28, 1000, -34.342, 20, "909.090909");
    lab(28, 1000, 0, -20, "1000");
    lab(29, 100000000, 299.792458, 0, "100.00005");
    lab(29, 100000000, -299.792458, 0, "-99.99995");
    lab(29, 100000000, 0, 0, "0");
    lab(30, 299792458, 0, 0, "1");
    lab(31, 299792458, 0, 0, "0.25");
    lab(32, 299792458, 0, 0, "0.5");
    lab(33, 20, 0, 0, "343.42");
    lab(33, -10, 0, 0, "325.24");
    double bad[3] = {1000, 400, 20};
    assert(lab_calculate(28, bad, &r) == CalcDomain);
    bad[1] = -400;
    assert(lab_calculate(28, bad, &r) == CalcDomain);
    bad[1] = 0;
    bad[2] = 100;
    assert(lab_calculate(28, bad, &r) == CalcDomain);
    bad[1] = 299792458;
    assert(lab_calculate(29, bad, &r) == CalcDomain);
    bad[1] = -299792458;
    assert(lab_calculate(29, bad, &r) == CalcDomain);
    bad[0] = 0;
    assert(lab_calculate(30, bad, &r) == CalcDomain);
    bad[0] = -51;
    assert(lab_calculate(33, bad, &r) == CalcDomain);
    assert(lab_signed_input(28, 1) && lab_signed_input(28, 2));
    assert(lab_signed_input(29, 1) && lab_signed_input(33, 0));
    assert(!lab_signed_input(0, 0) && !lab_signed_input(28, 0));
    assert(lab_unit_kind("v+/- [m/s]") == LabUnitSpeed);
    assert(lab_unit_count(LabUnitSpeed) == 2);
    assert(lab_unit_scale(LabUnitSpeed, 1, 36) == 10);
    double received = 0, shift = 0;
    double d1[3] = {1000, 10, 20};
    assert(lab_doppler_details(28, d1, &received, &shift) == CalcOk);
    assert(received > 1029.99220 && received < 1029.99221);
    assert(shift > 29.99220 && shift < 29.99221);
    d1[1] = -10;
    assert(lab_doppler_details(28, d1, &received, &shift) == CalcOk && shift < 0);
    double d2[3] = {433000000, 100, 0};
    assert(lab_doppler_details(29, d2, &received, &shift) == CalcOk);
    assert(shift > 144.43327 && shift < 144.43329);
    assert(received > 433000144.43327 && received < 433000144.43329);
    d2[1] = -100;
    assert(lab_doppler_details(29, d2, &received, &shift) == CalcOk && shift < 0);
    assert(lab_doppler_details(0, d2, &received, &shift) == CalcSyntax);
    lab(34, 418.6, 6, 60, "1");
    lab(35, 418.6, 6, 1, "1");
    lab(36, 6, 1, 60, "418.6");
    lab(37, 1206, 60, 60, "1");
    lab(38, 1206, 60, 1, "1");
    lab(39, 100, 20, 0, "2000");
    lab(40, 1000, 3600, 0, "1000");
    lab(41, 25, 0, 0, "2000");
    lab(42, 25, 80, 0, "2000");
    lab(43, 0.25, 100, 20, "500");
    lab(44, 1000, 1000, 3600, "1");
    double ht[3] = {0, 100, 600};
    assert(lab_calculate(34, ht, &r) == CalcOk && r == 0);
    assert(lab_calculate(35, ht, &r) == CalcDomain);
    ht[0] = 100;
    ht[1] = 0;
    assert(lab_calculate(34, ht, &r) == CalcDomain);
    assert(lab_calculate(37, ht, &r) == CalcDomain);
    assert(lab_calculate(44, ht, &r) == CalcDomain);
    ht[1] = 100;
    ht[2] = 0;
    assert(lab_calculate(36, ht, &r) == CalcDomain);
    ht[0] = -1;
    assert(lab_calculate(39, ht, &r) == CalcDomain);
    assert(lab_unit_kind("Time [s]") == LabUnitSeconds);
    assert(lab_unit_scale(LabUnitSeconds, 1, 1) == 60);
    assert(lab_unit_scale(LabUnitSeconds, 2, 1) == 3600);
    lab(45, 0.8, 0, 0, "1.66666667");
    lab(46, 3600, 0.8, 0, "6000");
    lab(47, 6000, 0.8, 0, "3600");
    lab(48, 10, 0.8, 0, "6");
    lab(49, 1, 0.8, 0, "5.99170119e+16");
    lab(45, 0, 0, 0, "1");
    lab(49, 1, 0, 0, "0");
    assert(lab_unit_kind("Speed [c]") == LabUnitBeta);
    assert(lab_unit_scale(LabUnitBeta, 1, 299792458) == 1);
    assert(lab_unit_scale(LabUnitBeta, 2, 299792.458) == 1);
    double rel[3] = {1, 1, 0};
    assert(lab_calculate(45, rel, &r) == CalcDomain);
    assert(lab_calculate(49, rel, &r) == CalcDomain);
    rel[0] = -0.1;
    assert(lab_calculate(45, rel, &r) == CalcDomain);
    rel[0] = 0;
    rel[1] = 0.8;
    assert(lab_calculate(49, rel, &r) == CalcDomain);
    puts("PASS calculator regression, physics and 21 thermal/unit checks + relativity");
}
