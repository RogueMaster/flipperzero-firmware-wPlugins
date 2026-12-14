#include "rd_report.h"

#include <stdio.h>
#include <string.h>

void rd_report_start(RdReport* report, const char* title, bool has_verdict_button) {
    memset(report, 0, sizeof(*report));
    snprintf(report->title, sizeof(report->title), "%s", title);
    report->has_verdict_button = has_verdict_button;
}

void rd_report_add(RdReport* report, const char* line, const char* count) {
    if(report->line_count >= RD_REPORT_LINES_MAX) return;
    const uint8_t index = report->line_count++;
    snprintf(report->lines[index], RD_REPORT_LINE_MAX, "%s", line);
    snprintf(report->counts[index], RD_REPORT_COUNT_MAX, "%s", count ? count : "");
}
