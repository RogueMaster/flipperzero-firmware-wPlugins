#pragma once

#include <stdio.h>

static int failures = 0;
#define CHECK(ok, ...)                                 \
    do {                                               \
        if(!(ok)) {                                    \
            failures++;                                \
            printf("FAIL %s:%d ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                       \
            printf("\n");                              \
        }                                              \
    } while(0)
