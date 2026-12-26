#pragma once
/* The numbers from helper.py. No Flipper dependency, so tests can run it
 * on a Mac. All times are seconds on the Flipper's own clock. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define USAGE_LIMITS 3

typedef struct {
    char name[8];
    uint32_t percent;
    uint32_t resets; /* 0 if this limit has not started yet */
} UsageLimit;

typedef struct {
    char plan[12];
    char spent[16]; /* credits spent this month, such as "7.00 EUR", or empty */
    uint32_t updated;
    size_t count;
    UsageLimit limit[USAGE_LIMITS];
} Usage;

/* Reads the helper's file. Returns false, and leaves usage alone, if it is not
 * complete. */
bool usage_parse(Usage* usage, const char* text);

/* Percent used at this moment: 0 once the reset time has passed. */
uint32_t usage_percent(const UsageLimit* limit, uint32_t now);

/* "6d 21h", "4h 30m", "12m" or "<1m" */
void usage_format_time(char* out, size_t size, uint32_t seconds);
