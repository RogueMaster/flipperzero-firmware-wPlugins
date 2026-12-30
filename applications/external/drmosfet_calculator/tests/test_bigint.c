#include "bigint.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void check(BigKind kind, unsigned n, unsigned k) {
    char value[BIG_DEC_CAP], joined[BIG_DEC_CAP], row[20];
    assert(big_calculate(kind, n, k, value) == BigOk);
    unsigned j = 0;
    for(unsigned r = 0; r < big_lines(value); r++) {
        assert(big_line(value, r, row));
        assert(strlen(row) <= 19);
        for(const char* p = row; *p; p++)
            if(*p != ' ') joined[j++] = *p;
    }
    joined[j] = 0;
    assert(!strcmp(joined, value));
    assert(!big_line(value, big_lines(value), row));
    printf("%u %u %u %s\n", (unsigned)kind, n, k, value);
}
int main(void) {
    unsigned n = 1;
    char o[BIG_DEC_CAP];
    assert(big_parse_n("0", &n) && n == 0);
    assert(big_parse_n("000200", &n) && n == 200);
    assert(!big_parse_n("201", &n));
    assert(!big_parse_n("200.0", &n));
    assert(!big_parse_n("-1", &n));
    assert(!big_parse_n("1e2", &n));
    assert(!big_parse_n("1+1", &n));
    assert(!big_parse_n("", &n));
    assert(!big_parse_n(NULL, &n));
    assert(big_calculate(BigCombination, 52, 53, o) == BigOrder && !o[0]);
    assert(big_calculate(BigFactorial, 201, 0, o) == BigInput && !o[0]);
    assert(big_calculate(BigPermutation, 200, 201, o) == BigInput && !o[0]);
    for(unsigned i = 0; i <= 200; i++) {
        check(BigFactorial, i, 0);
        for(unsigned k = 0; k <= i; k++) {
            check(BigPermutation, i, k);
            check(BigCombination, i, k);
        }
    }
    return 0;
}
