// Runs on a computer:
//   cc -Wall -Wextra -fsanitize=address,undefined -I. tests/test_proto.c rabalux_proto.c -o /tmp/t && /tmp/t
#include "rabalux_proto.h"

#include <stdio.h>

static int failures = 0;
#define CHECK(cond)                                        \
    do {                                                   \
        if(!(cond)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #cond); \
            failures++;                                    \
        }                                                  \
    } while(0)

int main(void) {
    // Codes received from the real remote: 02B301 (On) to 02B315 (Light blue)
    CHECK(rabalux_button_code(0) == 0x02B301);
    CHECK(rabalux_button_code(2) == 0x02B303);
    CHECK(rabalux_button_code(20) == 0x02B315);

    for(uint8_t i = 0; i < RABALUX_BUTTON_COUNT; i++) {
        CHECK(rabalux_button_name(i)[0] != '\0');

        // Read the pulses back: long high + short low = 1, short high + long low = 0
        uint32_t code = 0;
        for(uint8_t step = 0; step < RABALUX_FRAME_STEPS; step += 2) {
            bool high_level, low_level;
            const uint32_t high = rabalux_encode_step(rabalux_button_code(i), step, &high_level);
            const uint32_t low = rabalux_encode_step(rabalux_button_code(i), step + 1, &low_level);
            CHECK(high_level && !low_level);
            if(step < 48) {
                CHECK((high == 1203 && low == 401) || (high == 401 && low == 1203));
                code = (code << 1) | (high > low);
            } else {
                CHECK(high == 401 && low == 12030); // Sync
            }
        }
        CHECK(code == 0x02B301u + i);
    }
    CHECK(rabalux_button_name(RABALUX_BUTTON_COUNT)[0] == '\0');

    printf(failures ? "%d FAILED\n" : "all tests passed\n", failures);
    return failures != 0;
}
