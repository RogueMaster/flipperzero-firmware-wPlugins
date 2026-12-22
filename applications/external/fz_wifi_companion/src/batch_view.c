#include "batch_view.h"
#include "auto_view.h"
#include <stdio.h>
#include <string.h>

FwMenuOperation fw_batch_menu_operation(const FwBatch* b) {
    if(b->phase == FwBatchIdle) return FwMenuIdle;
    if(!fw_batch_active(b)) return FwMenuComplete;
    if(b->stop || b->failed || b->phase == FwBatchDrain || b->phase == FwBatchIdleCheck)
        return FwMenuStopping;
    return FwMenuActive;
}
void fw_batch_view(const FwBatch* b, const FwMenu* m, uint32_t now, FwMenuView* v) {
    memset(v, 0, sizeof(*v));
    v->highlight = -1;
    if(m->page == FwMenuBatchResults) {
        strcpy(v->title, "Batch AP results");
        unsigned first = (m->batch_result / 3) * 3;
        for(unsigned i = 0; i < 3 && first + i < b->count; ++i) {
            const FwBatchEntry* e = &b->entries[first + i];
            strcpy(v->lines[i], e->ap.ssid[0] ? e->ap.ssid : "(hidden)");
        }
        if(m->batch_result < b->count)
            strcpy(v->lines[3], fw_batch_outcome_label(b->entries[m->batch_result].outcome));
        v->highlight = (int)(m->batch_result % 3);
        v->scroll_rows = (uint8_t)(1u << (m->batch_result % 3));
        v->scroll_position = m->batch_result;
        v->scroll_total = b->count;
    } else if(m->page == FwMenuBatchDetail) {
        snprintf(v->title, sizeof(v->title), "Batch AP %u/%u", m->batch_result + 1, b->count);
        if(m->batch_result < b->count) {
            const FwBatchEntry* e = &b->entries[m->batch_result];
            strcpy(v->lines[0], e->ap.ssid[0] ? e->ap.ssid : "(hidden)");
            strcpy(v->lines[1], e->ap.mac);
            strcpy(v->lines[2], fw_batch_outcome_label(e->outcome));
            snprintf(
                v->lines[3],
                sizeof(v->lines[3]),
                "Clients %u/%u; PCAP %u",
                e->tried,
                e->clients,
                e->saved);
            v->scroll_rows = 1;
        }
    } else if(fw_batch_active(b)) {
        const FwAuto* a = b->automation;
        if(b->phase == FwBatchRun) {
            fw_auto_view(a, now, v);
            if(a->phase == FwAutoCapture) {
                snprintf(
                    v->lines[3],
                    sizeof(v->lines[3]),
                    "Client %u/%u try %u/3",
                    a->current + 1,
                    a->count,
                    a->traffic->attempt);
            } else if(a->phase == FwAutoWatch)
                snprintf(v->lines[1], sizeof(v->lines[1]), "Watch clients %u/2", a->watches);
        } else if(b->phase == FwBatchRefresh || b->phase == FwBatchSelect) {
            FwMenu busy = {.page = FwMenuBusy};
            fw_menu_view(&busy, a->discovery, now, v);
            strcpy(
                v->lines[1],
                b->phase == FwBatchRefresh ? "Refreshing AP channel" : "Verifying AP target");
        } else {
            strcpy(v->lines[1], b->phase == FwBatchNext ? "Next AP..." : "Stopping / saving...");
        }
        snprintf(v->title, sizeof(v->title), "Batch AP %u/%u", b->current + 1, b->count);
        if(b->current < b->count) {
            const FwAp* ap = &b->entries[b->current].ap;
            strcpy(v->lines[0], ap->ssid[0] ? ap->ssid : "(hidden)");
        }
        v->scroll_rows = 1;
    } else {
        strcpy(
            v->title,
            b->phase == FwBatchError   ? "Batch failed" :
            b->phase == FwBatchStopped ? "Batch stopped" :
                                         "Batch complete");
        unsigned valid = fw_batch_count(b, FwBatchValid), saved = 0, skipped = 0;
        for(unsigned i = 0; i < b->count; ++i) {
            saved += b->entries[i].saved;
            FwBatchOutcome o = b->entries[i].outcome;
            skipped += o == FwBatchNotRediscovered || o == FwBatchUnsupported || o == FwBatchPmf;
        }
        snprintf(
            v->lines[0],
            sizeof(v->lines[0]),
            "Valid %u; incomplete %u",
            valid,
            b->completed - valid - skipped);
        snprintf(
            v->lines[1],
            sizeof(v->lines[1]),
            "Skipped %u; not run %u",
            skipped,
            fw_batch_count(b, FwBatchNotRun));
        snprintf(
            v->lines[2],
            sizeof(v->lines[2]),
            "PCAP %u; report %s",
            saved,
            b->report_ok ? "saved" : "partial");
        snprintf(v->lines[3], sizeof(v->lines[3]), "%.32s", b->reason);
        v->scroll_rows = 8;
    }
    FwMenu controls = *m;
    controls.operation = fw_batch_menu_operation(b);
    fw_menu_buttons(&controls, b->automation->discovery, v);
}
