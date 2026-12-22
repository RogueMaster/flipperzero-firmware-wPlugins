#include "menu_status.h"
#include <string.h>

static void start(FwMenuActivity* s, FwMenuRadio radio, uint32_t seconds, uint32_t now) {
    *s = (FwMenuActivity){.radio = radio, .timed = true, .until = now + seconds * 1000u};
}
static void expire_activity(FwMenuActivity* s, uint32_t now) {
    if(s->timed && (int32_t)(now - s->until) >= 0)
        *s = (FwMenuActivity){0};
}
void fw_menu_status_line(FwMenuActivity* s, const char* line, uint32_t now) {
    uint32_t seconds, active;
    char radio[24];
    if(!strncmp(line, "ready:", 6) || !strcmp(line, "OK stop requested")) {
        *s = (FwMenuActivity){0};
    } else if(!strcmp(line, "OK scan started")) {
        start(s, FwRadioScan, 30, now);
    } else if(!strncmp(line, "OK clients started ", 19) &&
              fw_uint_field(line, "seconds", &seconds) && seconds && seconds <= 600) {
        start(s, FwRadioClients, seconds, now);
    } else if(!strncmp(line, "OK capture id=", 14) && fw_uint_field(line, "seconds", &seconds) &&
              seconds && seconds <= 600) {
        start(s, FwRadioCapture, seconds, now);
    } else if(!strncmp(line, "STATUS ", 7) && fw_field(line, "radio", radio, sizeof(radio))) {
        /* The status page may not have been open to expire the previous job. */
        expire_activity(s, now);
        FwMenuRadio kind = !strcmp(radio, "scanning")      ? FwRadioScan
                           : !strcmp(radio, "discovering") ? FwRadioClients
                           : !strcmp(radio, "capturing")   ? FwRadioCapture
                                                           : FwRadioIdle;
        if(!strcmp(radio, "idle") || !strcmp(radio, "draining"))
            *s = (FwMenuActivity){0};
        else if(kind != FwRadioIdle && kind != s->radio)
            *s = (FwMenuActivity){.radio = kind};
    } else if((s->radio == FwRadioScan && !strncmp(line, "SCAN done ", 10)) ||
              (s->radio == FwRadioClients &&
               (!strcmp(line, "OK clients stopped") ||
                (!strncmp(line, "CLIENTS ", 8) && fw_uint_field(line, "active", &active) &&
                 !active))) ||
              (s->radio == FwRadioCapture &&
               (!strncmp(line, "OK capture stopped", 18) || !strcmp(line, "OK capture discarded") ||
                !strcmp(line, "OK capture closed") ||
                (!strncmp(line, "CAPTURE ", 8) && fw_uint_field(line, "active", &active) &&
                 !active)))) {
        *s = (FwMenuActivity){0};
    }
}
void fw_menu_status_stop(FwMenuActivity* s) { s->stopping = true; }
FwMenuOperation fw_menu_status_operation(FwMenuActivity* s, const FwRecorder* r, uint32_t now) {
    expire_activity(s, now);
    if(fw_recorder_active(r))
        return r->user_stopping || r->phase == FwAbort || r->phase == FwReject ||
                       r->phase == FwClose
                   ? FwMenuStopping
                   : FwMenuActive;
    return s->radio == FwRadioIdle ? FwMenuIdle : s->stopping ? FwMenuStopping : FwMenuActive;
}
