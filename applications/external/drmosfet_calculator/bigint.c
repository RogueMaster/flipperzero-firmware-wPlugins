#include "bigint.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define LIMBS 42u
#define BASE  1000000000u

typedef struct {
    uint32_t limb[LIMBS];
    unsigned n;
} BigInt;

static bool multiply(BigInt* a, unsigned m) {
    uint64_t carry = 0;
    for(unsigned i = 0; i < a->n; i++) {
        uint64_t t = (uint64_t)a->limb[i] * m + carry;
        a->limb[i] = (uint32_t)(t % BASE);
        carry = t / BASE;
    }
    if(carry) {
        if(a->n == LIMBS) return false;
        a->limb[a->n++] = (uint32_t)carry;
    }
    return true;
}

static bool divide_exact(BigInt* a, unsigned d) {
    if(!d) return false;
    uint64_t remainder = 0;
    for(unsigned i = a->n; i-- > 0;) {
        uint64_t t = remainder * BASE + a->limb[i];
        a->limb[i] = (uint32_t)(t / d);
        remainder = t % d;
    }
    while(a->n > 1 && !a->limb[a->n - 1])
        --a->n;
    return remainder == 0;
}

bool big_parse_n(const char* s, unsigned* out) {
    if(!s || !*s || !out) return false;
    unsigned v = 0;
    while(*s) {
        if(*s < '0' || *s > '9') return false;
        v = v * 10u + (unsigned)(*s++ - '0');
        if(v > BIG_MAX_N) return false;
    }
    *out = v;
    return true;
}

BigStatus big_calculate(BigKind kind, unsigned n, unsigned k, char out[BIG_DEC_CAP]) {
    if(!out) return BigInput;
    out[0] = 0;
    if(n > BIG_MAX_N || (kind != BigFactorial && k > BIG_MAX_N) || (unsigned)kind > BigCombination)
        return BigInput;
    if(kind != BigFactorial && k > n) return BigOrder;
    BigInt a = {{1}, 1};
    if(kind == BigFactorial) {
        for(unsigned i = 2; i <= n; i++)
            if(!multiply(&a, i)) return BigOverflow;
    } else if(kind == BigPermutation) {
        for(unsigned i = 0; i < k; i++)
            if(!multiply(&a, n - i)) return BigOverflow;
    } else {
        if(k > n - k) k = n - k;
        for(unsigned i = 1; i <= k; i++) {
            if(!multiply(&a, n - i + 1) || !divide_exact(&a, i)) return BigOverflow;
        }
    }
    int used = snprintf(out, BIG_DEC_CAP, "%lu", (unsigned long)a.limb[a.n - 1]);
    if(used < 0 || (unsigned)used >= BIG_DEC_CAP) {
        out[0] = 0;
        return BigOverflow;
    }
    for(unsigned i = a.n - 1; i-- > 0;) {
        if((unsigned)used + 9 >= BIG_DEC_CAP) {
            out[0] = 0;
            return BigOverflow;
        }
        int z =
            snprintf(out + used, BIG_DEC_CAP - (unsigned)used, "%09lu", (unsigned long)a.limb[i]);
        if(z != 9) {
            out[0] = 0;
            return BigOverflow;
        }
        used += 9;
    }
    return BigOk;
}

unsigned big_lines(const char* decimal) {
    size_t n = decimal ? strlen(decimal) : 0;
    return (unsigned)(((n + 2) / 3 + 4) / 5);
}

bool big_line(const char* decimal, unsigned row, char out[20]) {
    if(!out) return false;
    out[0] = 0;
    if(!decimal || row >= big_lines(decimal)) return false;
    size_t len = strlen(decimal), groups = (len + 2) / 3, lead = len % 3 ? len % 3 : 3;
    unsigned used = 0;
    for(unsigned g = row * 5; g < groups && g < row * 5 + 5; g++) {
        size_t offset = g ? lead + 3 * (g - 1) : 0;
        size_t n = g ? 3 : lead;
        if(used) out[used++] = ' ';
        memcpy(out + used, decimal + offset, n);
        used += (unsigned)n;
    }
    out[used] = 0;
    return true;
}
