/**
 * @file sniffer_card_result_view.h
 * @brief The screen every read, write and save ends on.
 */
#pragma once

#include <gui/view.h>
#include <gui/view_dispatcher.h>

#include "sniffer_card_result_draw.h"

typedef struct SnifferCardResultView SnifferCardResultView;

/** @param view_dispatcher where a pressed key's event goes, as a custom event */
SnifferCardResultView* sniffer_card_result_view_alloc(ViewDispatcher* view_dispatcher);

void sniffer_card_result_view_free(SnifferCardResultView* result_view);

View* sniffer_card_result_view_get_view(SnifferCardResultView* result_view);

/** Copies the result. The key labels it points to must outlive the screen. */
void sniffer_card_result_view_set(
    SnifferCardResultView* result_view,
    const SnifferCardResult* result);
