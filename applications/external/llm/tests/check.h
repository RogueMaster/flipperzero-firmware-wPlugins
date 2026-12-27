/* SPDX-License-Identifier: MIT */
/* Copyright (c) 2026 Chris */

/* Stops a test at the first thing that is wrong, even with NDEBUG. */
#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition)                                                    \
    do {                                                                    \
        if(!(condition)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            exit(1);                                                        \
        }                                                                   \
    } while(0)

#endif
