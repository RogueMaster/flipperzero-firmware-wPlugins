#pragma once

#include <gui/view.h>
#include "../beacon_sweep_types.h"

typedef struct DetailView DetailView;

DetailView* detail_view_alloc(void);
void detail_view_free(DetailView* instance);

View* detail_view_get_view(DetailView* instance);

void detail_view_set_finding(DetailView* instance, const BeaconFinding* finding);
