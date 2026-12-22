#pragma once
#include "batch.h"
#include "auto_report.h"

/* Same report file layout; each report keeps independent handles and paths. */
typedef FwAutoReport FwBatchReport;
void fw_batch_report_init(FwBatchReport*, Storage*, FwSaveScratch*);
void fw_batch_report_close(FwBatchReport*);
bool fw_batch_report_open(FwBatchReport*, const FwBatch*);
bool fw_batch_report_save(FwBatchReport*, const FwBatch*, bool final);
