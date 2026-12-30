/** The timetable in use and the QR code of the page that updates it. */
#pragma once

#include <gui/view.h>

#include "lbj_draw.h"

typedef struct LbjViewSync LbjViewSync;

LbjViewSync* lbj_view_sync_alloc(void);
void lbj_view_sync_free(LbjViewSync* instance);
View* lbj_view_sync_get_view(LbjViewSync* instance);

/** The data is copied. */
void lbj_view_sync_update(LbjViewSync* instance, const LbjTimetableInfo* info);
