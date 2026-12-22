#include "batch.h"
#include "capture_name.h"
#include <stdio.h>
#include <string.h>

const char* fw_batch_outcome_name(FwBatchOutcome o) {
    static const char* names[] = {"not_run",
                                  "running",
                                  "valid",
                                  "no_clients",
                                  "exhausted",
                                  "incomplete",
                                  "not_rediscovered",
                                  "unsupported_security",
                                  "pmf_required",
                                  "ap_limit",
                                  "cancelled",
                                  "error"};
    return (unsigned)o < sizeof(names) / sizeof(names[0]) ? names[o] : "error";
}
const char* fw_batch_outcome_label(FwBatchOutcome o) {
    static const char* names[] = {"Not run",           "Running",
                                  "Structure valid",   "No clients",
                                  "Retries exhausted", "Incomplete capture",
                                  "Not rediscovered",  "Unsupported security",
                                  "PMF required",      "AP time limit",
                                  "Cancelled",         "Error"};
    return (unsigned)o < sizeof(names) / sizeof(names[0]) ? names[o] : "Error";
}
const char* fw_batch_phase_name(FwBatchPhase p) {
    static const char* names[] = {"idle",     "next_ap",       "refreshing", "selecting", "auto",
                                  "draining", "checking_idle", "done",       "stopped",   "error"};
    return (unsigned)p < sizeof(names) / sizeof(names[0]) ? names[p] : "error";
}
unsigned fw_batch_count(const FwBatch* b, FwBatchOutcome o) {
    unsigned n = 0;
    for(unsigned i = 0; i < b->count; ++i)
        n += b->entries[i].outcome == o;
    return n;
}
void fw_batch_init(FwBatch* b, FwAuto* a, FwBatchIo io) {
    memset(b, 0, sizeof(*b));
    b->automation = a;
    b->io = io;
}
bool fw_batch_active(const FwBatch* b) {
    return b->phase >= FwBatchNext && b->phase <= FwBatchIdleCheck;
}
FwBatchCommand fw_batch_command(const FwBatch* b, const char* command) {
    if(!fw_batch_active(b))
        return FwBatchCommandPass;
    if(!*command)
        return FwBatchCommandEmpty;
    if(!strcmp(command, "stop") || !strcmp(command, "capture stop") || !strcmp(command, "sd stop"))
        return FwBatchCommandStop;
    if(!strcmp(command, "sd") || !strcmp(command, "sd help") || !strcmp(command, "sd --help") ||
       !strcmp(command, "sd status") || !strcmp(command, "sd info"))
        return FwBatchCommandLocal;
    return FwBatchCommandBusy;
}
static bool busy(const FwBatch* b) {
    const FwAuto* a = b->automation;
    return fw_auto_active(a) || fw_discovery_active(a->discovery) ||
           fw_traffic_active(a->traffic) || fw_recorder_active(a->traffic->recorder);
}
static void finish(FwBatch* b) {
    b->phase = b->failed ? FwBatchError : b->stop ? FwBatchStopped : FwBatchDone;
    if(!b->reason[0])
        strcpy(b->reason, "Batch complete");
    b->report_ok = b->report_open && b->io.checkpoint(b->io.context, b, true);
    b->report_open = false;
    if(!b->report_ok) {
        b->failed = true;
        b->phase = FwBatchError;
        strcpy(b->reason, "Batch report failed; partial retained");
    }
}
static void drain(FwBatch* b, FwBatchOutcome outcome, uint32_t now) {
    b->pending = outcome;
    b->phase = FwBatchDrain;
    b->waiting_at = now;
    fw_auto_stop(b->automation, now);
    fw_discovery_cancel(b->automation->discovery, now);
    fw_traffic_stop(b->automation->traffic);
}
void fw_batch_stop(FwBatch* b, uint32_t now) {
    if(!fw_batch_active(b) || b->stop)
        return;
    b->stop = true;
    if(!b->failed)
        strcpy(b->reason, "Stopped by user");
    /* Preserve an already-decided drain outcome and never interleave an idle query. */
    if(b->phase != FwBatchIdleCheck && b->phase != FwBatchDrain)
        drain(b, FwBatchCancelled, now);
}
void fw_batch_fault(FwBatch* b, const char* reason, uint32_t now) {
    if(!fw_batch_active(b) || b->failed)
        return;
    b->failed = b->stop = true;
    snprintf(b->reason, sizeof(b->reason), "%.63s", reason);
    fw_auto_fault(b->automation, reason, now);
    fw_discovery_fault(b->automation->discovery, reason, now);
    fw_traffic_fault(b->automation->traffic, reason);
    if(b->phase != FwBatchIdleCheck)
        drain(b, FwBatchFault, now);
}
static bool checkpoint(FwBatch* b, uint32_t now) {
    if(b->io.checkpoint(b->io.context, b, false))
        return true;
    fw_batch_fault(b, "Batch report write failed", now);
    return false;
}
bool fw_batch_start(FwBatch* b, uint32_t selection, uint32_t generation, uint32_t ap_limit_ms,
                    uint32_t limit_ms, uint32_t epoch, uint32_t now, bool board_ready) {
    FwAuto* a = b->automation;
    const FwDiscovery* d = a->discovery;
    if(fw_batch_active(b) || busy(b) || !board_ready || !selection || !d->aps_valid ||
       !d->ap_count || d->ap_count > FW_DISCOVERY_LIMIT || generation != d->aps_generation ||
       (d->ap_count < 32 && (selection >> d->ap_count)) || epoch > FW_EPOCH_MAX ||
       ap_limit_ms < 60000 || ap_limit_ms > FW_AUTO_DEADLINE_MS || limit_ms < 60000 ||
       limit_ms > FW_BATCH_DEFAULT_MS)
        return false;
    /* Validate the entire selection before replacing an earlier result. */
    for(unsigned i = 0; i < d->ap_count; ++i)
        if(selection & (1u << i)) {
            if(!fw_mac(d->aps[i].mac) || !d->aps[i].channel || d->aps[i].channel > 14)
                return false;
            for(unsigned j = 0; j < i; ++j)
                if((selection & (1u << j)) && !strcmp(d->aps[i].mac, d->aps[j].mac))
                    return false;
        }
    fw_batch_init(b, a, b->io);
    for(unsigned i = 0; i < d->ap_count; ++i)
        if(selection & (1u << i))
            b->entries[b->count++].ap = d->aps[i];
    b->epoch = epoch;
    b->started = b->waiting_at = now;
    b->ap_limit_ms = ap_limit_ms;
    b->limit_ms = limit_ms;
    b->phase = FwBatchNext;
    if(!b->io.begin(b->io.context, b)) {
        b->failed = true;
        b->phase = FwBatchError;
        strcpy(b->reason, "Cannot create batch SD report");
        return false;
    }
    b->report_open = true;
    checkpoint(b, now);
    return true;
}
static void collect(FwBatch* b, uint32_t now) {
    if(b->current >= b->count || b->entries[b->current].outcome != FwBatchRunning)
        return;
    FwBatchEntry* e = &b->entries[b->current];
    const FwAuto* a = b->automation;
    e->elapsed_ms = now - b->ap_started;
    if(b->auto_started) {
        e->clients = a->count;
        e->tried = a->completed;
        e->saved = a->saved;
        const char* path = b->io.ap_report(b->io.context);
        const char* name = path ? strrchr(path, '/') : NULL;
        snprintf(e->report, sizeof(e->report), "%s", name ? name + 1 : path ? path : "");
    }
    e->outcome = b->failed ? FwBatchFault : b->pending;
    ++b->completed;
}
static void end_ap(FwBatch* b, uint32_t now) {
    collect(b, now);
    if(b->failed || b->stop) {
        finish(b);
        return;
    }
    b->phase = FwBatchNext;
    b->waiting_at = now;
    if(!checkpoint(b, now))
        return;
    ++b->current;
    b->auto_started = false;
    if(b->current == b->count)
        finish(b);
}
void fw_batch_line(FwBatch* b, const char* line) {
    if(b->phase != FwBatchIdleCheck)
        return;
    if(!strncmp(line, "error:", 6) || !strncmp(line, "UNSUPPORTED", 11))
        b->idle_bad = true;
    if(strncmp(line, "STATUS ", 7))
        return;
    char radio[24];
    if(b->idle_reply || !fw_field(line, "radio", radio, sizeof(radio)) || strcmp(radio, "idle"))
        b->idle_bad = true;
    b->idle_reply = true;
}
void fw_batch_prompt(FwBatch* b) {
    if(b->phase == FwBatchIdleCheck)
        b->idle_prompt = true;
}
static bool security_supported(const FwAp* ap) {
    return !strcmp(ap->auth, "WPA2") || !strcmp(ap->auth, "WPA/WPA2") ||
           !strcmp(ap->auth, "WPA2/WPA3");
}
void fw_batch_tick(FwBatch* b, uint32_t now, bool board_ready) {
    if(!fw_batch_active(b))
        return;
    FwAuto* a = b->automation;
    FwDiscovery* d = a->discovery;
    b->elapsed_ms = now - b->started;
    if(!b->stop && b->elapsed_ms >= b->limit_ms) {
        fw_batch_stop(b, now);
        strcpy(b->reason, "Batch time limit reached");
    }
    if(!b->stop && b->current < b->count && b->entries[b->current].outcome == FwBatchRunning &&
       b->phase != FwBatchDrain && b->phase != FwBatchIdleCheck &&
       now - b->ap_started >= b->ap_limit_ms)
        drain(b, FwBatchApLimit, now);
    /* Only Batch ticks Auto while it owns the controllers. */
    fw_auto_tick(a, now, board_ready);
    if(b->phase == FwBatchDrain) {
        if(busy(b)) {
            b->waiting_at = now;
            return; /* Existing controllers have bounded stop/abort transactions. */
        }
        bool capture_failed = false;
        if(b->auto_started)
            for(unsigned i = 0; i < a->count; ++i)
                capture_failed |= a->clients[i].outcome == FwAutoFailed;
        bool pmf_skip = a->traffic->failure == FwTrafficPmfRequired &&
                        (b->pending == FwBatchPmf || b->pending == FwBatchApLimit);
        if((b->auto_started &&
            (!a->report_ok || (a->failed && !pmf_skip) || (capture_failed && !pmf_skip))) ||
           d->result == FwDiscoverError)
            fw_batch_fault(b, "Operation failed during cleanup", now);
        d->result = FwDiscoverNone;
        if(!board_ready) {
            if(now - b->waiting_at < 10000)
                return;
            b->failed = b->stop = true;
            strcpy(b->reason, "Board prompt missing after cleanup");
            collect(b, now);
            finish(b);
            return;
        }
        b->phase = FwBatchIdleCheck;
        b->idle_reply = b->idle_prompt = b->idle_bad = false;
        b->waiting_at = now;
        if(!b->io.send(b->io.context, "status")) {
            b->failed = b->stop = true;
            strcpy(b->reason, "UART idle check could not start");
            collect(b, now);
            finish(b);
        }
        return;
    }
    if(b->phase == FwBatchIdleCheck) {
        if(!b->idle_prompt && now - b->waiting_at < 3000)
            return;
        if(!b->idle_prompt || !b->idle_reply || b->idle_bad) {
            b->failed = b->stop = true;
            strcpy(b->reason, "Radio idle not confirmed; batch stopped");
        }
        end_ap(b, now);
        return;
    }
    if(b->phase == FwBatchNext) {
        if(!board_ready) {
            if(now - b->waiting_at >= 5000)
                fw_batch_fault(b, "Board prompt missing", now);
            return;
        }
        b->ap_started = now;
        b->entries[b->current].outcome = FwBatchRunning;
        b->pending = FwBatchRunning;
        b->auto_started = false;
        b->phase = FwBatchRefresh;
        if(!checkpoint(b, now))
            return;
        if(!fw_discovery_scan(d, false, now))
            fw_batch_fault(b, "Cannot refresh AP list", now);
        return;
    }
    if(b->phase == FwBatchRefresh || b->phase == FwBatchSelect) {
        if(fw_discovery_active(d))
            return;
        FwDiscoverResult result = d->result;
        d->result = FwDiscoverNone;
        FwBatchEntry* e = &b->entries[b->current];
        if(b->phase == FwBatchRefresh && result == FwDiscoverApResult && d->aps_valid) {
            unsigned index = 0;
            while(index < d->ap_count && strcmp(d->aps[index].mac, e->ap.mac))
                ++index;
            if(index == d->ap_count) {
                drain(b, FwBatchNotRediscovered, now);
                return;
            }
            e->ap = d->aps[index];
            if(!security_supported(&e->ap)) {
                drain(b, FwBatchUnsupported, now);
                return;
            }
            b->phase = FwBatchSelect;
            if(!fw_discovery_start(d, FwDiscoverSelect, index, now))
                fw_batch_fault(b, "Cannot select batch AP", now);
        } else if(b->phase == FwBatchSelect && result == FwDiscoverTargetResult &&
                  d->target_valid && !strcmp(d->selected.mac, e->ap.mac) &&
                  d->selected.channel == e->ap.channel) {
            uint64_t epoch = b->epoch ? (uint64_t)b->epoch + b->elapsed_ms / 1000 : 0;
            if(epoch > FW_EPOCH_MAX) {
                fw_batch_fault(b, "UTC anchor expired", now);
                return;
            }
            b->phase = FwBatchRun;
            /* Auto may fail opening its report; include its error but no stale path. */
            bool started = fw_auto_start(a, (uint32_t)epoch, now, board_ready);
            b->auto_started = started || (a->phase == FwAutoError && a->started == now &&
                                          !strcmp(a->ap.mac, e->ap.mac));
            if(!started)
                fw_batch_fault(b, "Cannot start AP automation", now);
        } else
            fw_batch_fault(b, d->error[0] ? d->error : "Invalid AP discovery result", now);
        return;
    }
    if(b->phase == FwBatchRun && !fw_auto_active(a)) {
        if(!a->report_ok)
            fw_batch_fault(b, "AP report save failed", now);
        else if(a->phase == FwAutoSuccess && a->end == FwAutoEndValid)
            drain(b, FwBatchValid, now);
        else if(a->phase == FwAutoIncomplete && a->end == FwAutoEndNoClients)
            drain(b, FwBatchNoClients, now);
        else if(a->phase == FwAutoIncomplete && a->end == FwAutoEndExhausted)
            drain(b, FwBatchExhausted, now);
        else if(a->phase == FwAutoIncomplete && a->end == FwAutoEndIncomplete)
            drain(b, FwBatchIncomplete, now);
        else if(a->phase == FwAutoError && a->current < a->count &&
                a->clients[a->current].outcome == FwAutoFailed &&
                a->traffic->failure == FwTrafficPmfRequired) {
            /* The typed PMF rejection is per AP; other uncertain failures stop the batch. */
            drain(b, FwBatchPmf, now);
        } else if(a->phase == FwAutoCancelled)
            fw_batch_stop(b, now);
        else
            fw_batch_fault(b, a->reason[0] ? a->reason : "AP automation failed", now);
    }
}
