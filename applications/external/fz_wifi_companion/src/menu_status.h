#pragma once
#include "menu.h"
#include "recorder.h"

/* Observed terminal jobs, independent of the USB connection or prompt. */
typedef enum {
    FwRadioIdle,
    FwRadioScan,
    FwRadioClients,
    FwRadioCapture
} FwMenuRadio;
typedef struct {
    FwMenuRadio radio;
    bool stopping, timed;
    uint32_t until;
} FwMenuActivity;
void fw_menu_status_line(FwMenuActivity*, const char*, uint32_t now);
void fw_menu_status_stop(FwMenuActivity*);
FwMenuOperation fw_menu_status_operation(FwMenuActivity*, const FwRecorder*, uint32_t now);
