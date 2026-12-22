#pragma once
#include "automation.h"
#include "sd_store.h"

#define FW_REPORTS FW_FOLDER "/reports"
typedef struct {
    Storage* storage;
    File* text;
    File* json;
    char path[176], json_path[180], partial[192], json_partial[196];
    FwSaveScratch* scratch;
} FwAutoReport;
void fw_auto_report_init(FwAutoReport*, Storage*, FwSaveScratch*);
void fw_auto_report_close(FwAutoReport*);
bool fw_auto_report_open(FwAutoReport*, const FwAuto*);
bool fw_auto_report_save(FwAutoReport*, const FwAuto*, bool final);
