#include "fp_memory.h"
#include <stdint.h>
void fp_secure_zero(void* ptr, size_t len) {
    volatile uint8_t* p = (volatile uint8_t*)ptr;
    while(len--)
        *p++ = 0;
}
bool fp_ct_equal(const void* a, const void* b, size_t len) {
    const uint8_t* x = a;
    const uint8_t* y = b;
    uint8_t d = 0;
    while(len--)
        d |= *x++ ^ *y++;
    return d == 0;
}
