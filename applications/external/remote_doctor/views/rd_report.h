#pragma once

#include <stdbool.h>
#include <stdint.h>

#define RD_REPORT_TITLE_MAX 32
#define RD_REPORT_LINES_MAX 12
#define RD_REPORT_LINE_MAX  32
#define RD_REPORT_COUNT_MAX 8

/* What a report screen shows: a title, lines with an optional count on the
 * right, and whether OK opens the verdict. Plain data, so scenes build it. */
typedef struct {
    char title[RD_REPORT_TITLE_MAX];
    char lines[RD_REPORT_LINES_MAX][RD_REPORT_LINE_MAX];
    char counts[RD_REPORT_LINES_MAX][RD_REPORT_COUNT_MAX]; /* "x3", or empty */
    uint8_t line_count;
    bool has_verdict_button;
} RdReport;

void rd_report_start(RdReport* report, const char* title, bool has_verdict_button);

/* Lines past RD_REPORT_LINES_MAX are dropped; count may be NULL. */
void rd_report_add(RdReport* report, const char* line, const char* count);
