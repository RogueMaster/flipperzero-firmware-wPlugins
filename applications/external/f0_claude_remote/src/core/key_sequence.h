#pragma once

#include <stddef.h>

#include "transport_key.h"

typedef struct {
    const TransportKey* keys;
    size_t count;
} KeySequence;

/* A constant initializer calls no function, so the constructor is a macro: outside a function a
 * compound literal has static storage, and its sizeof is a constant. */
#define KEY_SEQUENCE(...)                                                            \
    {                                                                                \
        .keys = (const TransportKey[]){__VA_ARGS__},                                 \
        .count = sizeof((const TransportKey[]){__VA_ARGS__}) / sizeof(TransportKey), \
    }
