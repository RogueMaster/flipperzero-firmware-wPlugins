#include "lab.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    double speed[] = {
        0,
        1e-12,
        1e-8,
        1e-4,
        0.1,
        0.5,
        0.8,
        0.99,
        0.999999,
        0.999999999,
        0.999999999999,
        0.9999999999999999};
    double r = 0;
    for(unsigned i = 0; i < sizeof(speed) / sizeof(speed[0]); i++) {
        double b = speed[i];
        for(unsigned id = 45; id <= 49; id++) {
            double a = id == 45 ? b : id == 46 ? 3600 : id == 47 ? 6000 : id == 48 ? 10 : 1;
            double v[3] = {a, b, 0};
            assert(lab_calculate(id, v, &r) == CalcOk);
            printf("%u %.17g %.17g %.17g\n", id, b, a, r);
        }
    }
    for(unsigned id = 45; id <= 49; id++) {
        double v[3] = {id == 45 ? 1 : 1, 1, 0};
        assert(lab_calculate(id, v, &r) == CalcDomain);
        v[0] = id == 45 ? -1 : 1;
        v[1] = -1;
        assert(lab_calculate(id, v, &r) == CalcDomain);
    }
    return 0;
}
