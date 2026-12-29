/** Everything known about one train. */
#pragma once

#include <gui/view.h>

#include "lbj_draw.h"

typedef struct LbjViewDetail LbjViewDetail;

typedef enum {
    LbjViewDetailEventNewer, /**< Up */
    LbjViewDetailEventOlder, /**< Down */
} LbjViewDetailEvent;

typedef void (*LbjViewDetailCallback)(LbjViewDetailEvent event, void* context);

LbjViewDetail* lbj_view_detail_alloc(void);
void lbj_view_detail_free(LbjViewDetail* instance);
View* lbj_view_detail_get_view(LbjViewDetail* instance);
void lbj_view_detail_set_callback(
    LbjViewDetail* instance,
    LbjViewDetailCallback callback,
    void* context);

/** Show a train; the data is copied. */
void lbj_view_detail_update(LbjViewDetail* instance, const LbjDetailModel* data);
