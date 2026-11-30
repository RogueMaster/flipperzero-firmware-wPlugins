#pragma once

#include <gui/view.h>

#include "../core/settings.h"
#include "../core/stats.h"
#include "../core/store.h"
#include "../core/uart.h"

typedef struct FlipperLogViewLog FlipperLogViewLog;

typedef void (*FlipperLogViewLogMenuCallback)(void* context);

typedef struct {
    FlipperLogRecordType min_level;
    bool show_other;
    bool show_heartbeat;
    FlipperLogSidePanel panel;
    FlipperLogLevelLabel level_label;
    FlipperLogTime time;
    uint32_t offline_after_ms;
} FlipperLogViewLogOptions;

FlipperLogViewLog* flipperlog_view_log_alloc(FlipperLogStore* store, FlipperLogStats* stats);
void flipperlog_view_log_free(FlipperLogViewLog* instance);
View* flipperlog_view_log_get_view(FlipperLogViewLog* instance);

void flipperlog_view_log_set_menu_callback(
    FlipperLogViewLog* instance,
    FlipperLogViewLogMenuCallback callback,
    void* context);
void flipperlog_view_log_set_connection(
    FlipperLogViewLog* instance,
    FlipperLogUartStatus status,
    uint8_t rx_pin,
    uint32_t baud_rate);
void flipperlog_view_log_set_options(
    FlipperLogViewLog* instance,
    const FlipperLogViewLogOptions* options);

void flipperlog_view_log_refresh(FlipperLogViewLog* instance);
void flipperlog_view_log_follow(FlipperLogViewLog* instance);
