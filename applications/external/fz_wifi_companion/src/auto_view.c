#include "auto_view.h"
#include "traffic_view.h"
#include <stdio.h>
#include <string.h>

FwMenuOperation fw_auto_menu_operation(const FwAuto* a) {
    if(a->phase == FwAutoIdle) return FwMenuIdle;
    if(!fw_auto_active(a)) return FwMenuComplete;
    if(a->phase == FwAutoStopping || a->cancelled || a->failed ||
       (a->phase == FwAutoWatch && fw_discovery_cancelling(a->discovery)) ||
       (a->phase == FwAutoCapture && fw_traffic_menu_operation(a->traffic) == FwMenuStopping))
        return FwMenuStopping;
    return FwMenuActive;
}
static void buttons(const FwAuto* a, FwMenuView* v) {
    FwMenu menu = {.page = FwMenuAutoRun, .operation = fw_auto_menu_operation(a)};
    fw_menu_buttons(&menu, NULL, v);
}
void fw_auto_view(const FwAuto* a, uint32_t now, FwMenuView* v) {
    memset(v, 0, sizeof(*v));
    v->highlight = -1;
    if(a->phase == FwAutoWatch) {
        FwMenu m = {.page = FwMenuBusy};
        fw_menu_view(&m, a->discovery, now, v);
        snprintf(v->title, sizeof(v->title), "Auto: watch clients %u/2", a->watches);
        buttons(a, v);
        return;
    }
    if(a->phase == FwAutoCapture ||
       (a->phase == FwAutoStopping && fw_traffic_active(a->traffic))) {
        fw_traffic_view(a->traffic, "", now, v);
        snprintf(
            v->title,
            sizeof(v->title),
            "Auto %u/%u try %u/3",
            a->current + 1,
            a->count,
            a->traffic->attempt);
        strcpy(v->lines[0], a->clients[a->current].client.mac);
        buttons(a, v);
        return;
    }
    strcpy(v->title, fw_auto_active(a) ? "Auto workflow" : "Auto report");
    buttons(a, v);
    if(fw_auto_active(a)) {
        strcpy(
            v->lines[0], a->phase == FwAutoStopping ? "Stopping / saving..." : "Next client...");
        snprintf(v->lines[1], sizeof(v->lines[1]), "Tried %u/%u", a->completed, a->count);
        buttons(a, v);
        return;
    }
    strcpy(
        v->lines[0],
        a->phase == FwAutoSuccess    ? "Handshake structure: valid" :
        a->phase == FwAutoCancelled  ? "Cancelled" :
        a->phase == FwAutoIncomplete ? "No complete handshake" :
                                       "Auto failed");
    snprintf(
        v->lines[1],
        sizeof(v->lines[1]),
        "Tried %u/%u; saved %u",
        a->completed,
        a->count,
        a->saved);
    snprintf(
        v->lines[2],
        sizeof(v->lines[2]),
        "%.32s",
        a->phase == FwAutoSuccess ? a->clients[a->current].client.mac : a->reason);
    strcpy(v->lines[3], a->report_ok ? "Report: SD / reports" : "Report incomplete on SD");
}
