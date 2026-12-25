#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MIN(a, b)   ((a) < (b) ? (a) : (b))
#define COUNT_OF(x) (sizeof(x) / sizeof((x)[0]))
#define furi_check(x)                       \
    do {                                    \
        if(!(x)) {                          \
            printf("furi_check: %s\n", #x); \
            abort();                        \
        }                                   \
    } while(0)
#define FURI_LOG_I(tag, ...) ((void)0)
#define FURI_LOG_W(tag, ...) ((void)0)
uint32_t furi_get_tick(void);
void furi_delay_ms(uint32_t ms);
void furi_delay_us(uint32_t us);
