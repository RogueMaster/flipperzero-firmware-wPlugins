#include "fliplock_password_generator.h"

/**
 * @brief Generate an integer in the inclusive requested random range.
 *
 * @param min Minimum inclusive random value.
 * @param max Maximum inclusive random value.
 * @return The requested numeric value or count.
 */
uint32_t fl_rand_range(uint32_t min, uint32_t max) {
    return min + (furi_hal_random_get() % (max - min + 1));
}

/**
 * @brief Generate random password characters in a caller-owned buffer.
 *
 * @param buffer Caller-owned buffer that receives generated or loaded text.
 * @param buffer_length Total buffer capacity, including the null terminator.
 * @return None.
 */
void generate_password(char* buffer, size_t buffer_length) {
    assert(buffer != NULL && buffer_length != 0);
    if(buffer == NULL || buffer_length == 0) return;

    for(size_t i = 0; i < buffer_length - 1; i++) {
        buffer[i] = fliplock_password_available_chars[fl_rand_range(
            0, NUM_PASSWORD - 1)];
    }
    buffer[buffer_length - 1] = '\0';
}
