#pragma once

#include <stddef.h>
#include <assert.h>
#include <stdlib.h>
#include <furi_hal_random.h>
#include "stddef.h"
#ifdef __cplusplus
extern "C" {
#endif

static const char fliplock_password_available_chars[] = "abcdefghijklmnopqrstuvwxyz"
                                                        "abcdefghijklmnopqrstuvwxyz"
                                                        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                                        "0123456789"
                                                        "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";

enum {
    NUM_PASSWORD = sizeof(fliplock_password_available_chars) - 1,
};

void generate_password(char* buffer, size_t buffer_length);

#ifdef __cplusplus
}
#endif
