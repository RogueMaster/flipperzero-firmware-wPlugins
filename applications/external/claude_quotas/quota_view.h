/** Turns the app state into the exact text and bars on screen, then draws them. */
#pragma once

#include "quota_protocol.h"

#include <gui/canvas.h>

#define QUOTA_ROWS      2
#define QUOTA_BAR_WIDTH 116

typedef struct {
    /* Choices kept between launches. */
    bool wifi;
    bool french;
    bool show_used;

    /** Time until reset instead of percentages. */
    bool details;
    /** 0 for the general limits, then the models two by two. */
    uint8_t page;
    /** The USB or GPIO port is open. */
    bool port_open;
    /** The other side is present and answering. */
    bool linked;
    /** A reading is on its way. The one on screen, if any, is old. */
    bool waiting;
    /** QuotaError, or QuotaErrorNone. */
    uint8_t error;
    bool has_reading;
    QuotaReading reading;
    /** Seconds since the reading was received. */
    uint32_t elapsed;
} QuotaState;

typedef enum {
    QuotaLinkLive,
    QuotaLinkWaiting,
    QuotaLinkProblem,
} QuotaLink;

typedef struct {
    char title[12];
    char mode[12];
    uint8_t page;
    uint8_t pages;
    struct {
        /** Empty when the page has a single limit. */
        char label[16];
        char value[16];
        uint8_t bar;
        bool show_bar;
    } rows[QUOTA_ROWS];
    /** The values are not the current ones: their bars are drawn in grey. */
    bool old;
    uint8_t link;
    char status[24];
    char hint[16];
} QuotaView;

/** Number of pages for the limits received so far, at least 1. */
uint8_t quota_view_pages(const QuotaState* state);

/** Two equal views draw the same pixels, so memcmp() tells whether to redraw. */
void quota_view_build(QuotaView* view, const QuotaState* state);

void quota_view_draw(Canvas* canvas, const QuotaView* view);
