#pragma once

#include <furi.h>

#include "store.h"

typedef enum {
    FlipperLogExportStatusSaved,
    FlipperLogExportStatusEmpty,
    FlipperLogExportStatusFailed,
} FlipperLogExportStatus;

FlipperLogExportStatus flipperlog_export_save(FlipperLogStore* store, FuriString* file_name);
