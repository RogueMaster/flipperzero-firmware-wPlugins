#include "include/domain/dwi_drop.h"

#include <assert.h>
#include <stdio.h>

static void test_never_moves_up_nor_overshoots(void) {
    int16_t previous = dwi_drop_y(0);
    for(uint32_t t = 1; t <= DWI_DROP_MS + 100; t++) {
        int16_t y = dwi_drop_y(t);
        assert(y >= previous);
        assert(y <= DWI_DROP_TO_Y);
        previous = y;
    }
}

int main(void) {
    test_never_moves_up_nor_overshoots();
    puts("test_dwi_drop: ok");
    return 0;
}
