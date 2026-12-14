#pragma once

#include <gui/view.h>

#include "../rd_events.h"
#include "rd_report.h"

/* A title over scrollable lines (Up/Down); OK sends RdEventOpenVerdict when the
 * report has a verdict button. Used by both tests and the verdict. */
typedef struct RdReportView RdReportView;
typedef void (*RdReportViewCallback)(RdEvent event, void* context);

RdReportView* rd_report_view_alloc(RdReportViewCallback callback, void* context);
void rd_report_view_free(RdReportView* report_view);
View* rd_report_view_get_view(RdReportView* report_view);

/* Copies the report. keep_scroll leaves the scroll position as it was, so a
 * list that grows under the user's eyes does not jump back to the top. */
void rd_report_view_set(RdReportView* report_view, const RdReport* report, bool keep_scroll);
