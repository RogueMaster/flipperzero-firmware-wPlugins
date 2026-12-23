/**
 * @file varta_result_view.h
 * @brief The screen both reads end on: one verdict, and what can be done about it.
 */
#pragma once

#include <gui/view.h>
#include <gui/view_dispatcher.h>

#include "varta_result_draw.h"

typedef struct VartaResultView VartaResultView;

/** @param view_dispatcher where a pressed key's event goes, as a custom event */
VartaResultView* varta_result_view_alloc(ViewDispatcher* view_dispatcher);

void varta_result_view_free(VartaResultView* result_view);

View* varta_result_view_get_view(VartaResultView* result_view);

/** Copies the result. The strings it points to must outlive the screen. */
void varta_result_view_set(VartaResultView* result_view, const VartaResult* result);
