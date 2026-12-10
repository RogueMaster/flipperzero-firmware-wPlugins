#include "fliplock_password_generator.h"

uint32_t fl_rand_range(uint32_t min, uint32_t max) {
    return min + (furi_hal_random_get() % (max - min + 1));
}

void generate_password(char* buffer, size_t buffer_length) {
    assert(buffer != NULL && buffer_length != 0);
    if(buffer == NULL || buffer_length == 0) return;

    // Reserve the final byte for the NUL terminator.
    for(size_t i = 0; i < buffer_length - 1; i++) {
        buffer[i] = fliplock_password_available_chars[fl_rand_range(
            0, NUM_PASSWORD - 1)];
    }
    buffer[buffer_length - 1] = '\0';
}
