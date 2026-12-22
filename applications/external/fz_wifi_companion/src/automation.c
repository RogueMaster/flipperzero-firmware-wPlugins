#include "automation.h"
#include "capture_name.h"
#include <stdio.h>
#include <string.h>

const char* fw_auto_phase_name(FwAutoPhase phase) {
    static const char* names[] = {"idle",    "watching",   "next_client", "capturing", "stopping",
                                  "success", "incomplete", "cancelled",   "error"};
    return (unsigned)phase < sizeof(names) / sizeof(names[0]) ? names[phase] : "error";
}
const char* fw_auto_outcome_name(FwAutoOutcome outcome) {
    static const char* names[] = {"untried", "running",   "incomplete",
                                  "valid",   "cancelled", "error"};
    return (unsigned)outcome < sizeof(names) / sizeof(names[0]) ? names[outcome] : "error";
}
void fw_auto_init(FwAuto* a, FwDiscovery* d, FwTraffic* t, FwAutoIo io) {
    memset(a, 0, sizeof(*a));
    a->discovery = d;
    a->traffic = t;
    a->io = io;
}
bool fw_auto_active(const FwAuto* a) {
    return a->phase >= FwAutoWatch && a->phase <= FwAutoStopping;
}
static bool target_valid(const FwAuto* a) {
    const FwDiscovery* d = a->discovery;
    return d->target_valid && !strcmp(d->selected.mac, a->ap.mac) &&
           d->selected.channel == a->ap.channel;
}
static void finish(FwAuto* a, FwAutoPhase phase, FwAutoEnd end, const char* reason) {
    a->phase = phase;
    a->end = end;
    if(reason != a->reason)
        snprintf(a->reason, sizeof(a->reason), "%.63s", reason);
    a->report_ok = a->report_open && a->io.checkpoint(a->io.context, a, true);
    a->report_open = false;
    if(!a->report_ok) {
        a->phase = FwAutoError;
        a->end = FwAutoEndFault;
        a->failed = true;
        strcpy(a->reason, "Report save failed; partial retained");
    }
}
void fw_auto_fault(FwAuto* a, const char* reason, uint32_t now) {
    if(!fw_auto_active(a) || a->failed)
        return;
    a->failed = true;
    snprintf(a->reason, sizeof(a->reason), "%.63s", reason);
    fw_discovery_fault(a->discovery, reason, now);
    fw_traffic_fault(a->traffic, reason);
    a->phase = FwAutoStopping;
}
void fw_auto_stop(FwAuto* a, uint32_t now) {
    if(!fw_auto_active(a) || a->cancelled)
        return;
    a->cancelled = true;
    if(!a->failed)
        strcpy(a->reason, "Stopped by user");
    fw_discovery_cancel(a->discovery, now);
    fw_traffic_stop(a->traffic);
    a->phase = FwAutoStopping;
}
static bool checkpoint(FwAuto* a, uint32_t now) {
    if(a->io.checkpoint(a->io.context, a, false))
        return true;
    fw_auto_fault(a, "Report write failed; stopping", now);
    return false;
}
static void watch(FwAuto* a, uint32_t now) {
    a->phase = FwAutoWatch;
    ++a->watches;
    if(!checkpoint(a, now))
        return;
    if(!fw_discovery_start(a->discovery, FwDiscoverClients, 0, now))
        fw_auto_fault(a, "Could not start client observation", now);
}
bool fw_auto_start(FwAuto* a, uint32_t epoch, uint32_t now, bool board_ready) {
    FwDiscovery* d = a->discovery;
    FwTraffic* t = a->traffic;
    if(fw_auto_active(a) || !board_ready || fw_discovery_active(d) || fw_traffic_active(t) ||
       fw_recorder_active(t->recorder) || !d->target_valid || !fw_mac(d->selected.mac) ||
       d->selected.channel < 1 || d->selected.channel > 14 || epoch > FW_EPOCH_MAX)
        return false;
    FwAutoIo io = a->io;
    fw_auto_init(a, d, t, io);
    a->ap = d->selected;
    a->epoch = epoch;
    a->started = now;
    a->phase = FwAutoWatch;
    if(!a->io.begin(a->io.context, a)) {
        a->phase = FwAutoError;
        a->end = FwAutoEndFault;
        a->failed = true;
        strcpy(a->reason, "Cannot create SD report");
        return false;
    }
    a->report_open = true;
    watch(a, now);
    return true;
}
static int compare(const FwClient* x, const FwClient* y) {
    if(x->age_ms != y->age_ms)
        return x->age_ms < y->age_ms ? -1 : 1;
    uint64_t tx = (uint64_t)x->tx + x->rx, ty = (uint64_t)y->tx + y->rx;
    if(tx != ty)
        return tx > ty ? -1 : 1;
    if(x->have_rssi != y->have_rssi)
        return x->have_rssi ? -1 : 1;
    if(x->have_rssi && x->rssi != y->rssi)
        return x->rssi > y->rssi ? -1 : 1;
    return strcmp(x->mac, y->mac);
}
static bool snapshot(FwAuto* a) {
    const FwDiscovery* d = a->discovery;
    if(!d->clients_valid || d->client_count > FW_DISCOVERY_LIMIT)
        return false;
    a->overflow = d->client_overflow;
    for(unsigned i = 0; i < d->client_count; ++i) {
        FwClient c = d->clients[i];
        if(!fw_mac(c.mac))
            return false;
        for(unsigned j = 0; j < 17; ++j)
            if(c.mac[j] >= 'a' && c.mac[j] <= 'f')
                c.mac[j] -= 'a' - 'A';
        if(!strcmp(c.mac, a->ap.mac))
            return false;
        bool duplicate = false;
        for(unsigned j = 0; j < a->count; ++j)
            duplicate |= !strcmp(c.mac, a->clients[j].client.mac);
        if(duplicate)
            continue;
        unsigned pos = a->count++;
        while(pos && compare(&c, &a->clients[pos - 1].client) < 0) {
            a->clients[pos] = a->clients[pos - 1];
            --pos;
        }
        a->clients[pos].client = c;
    }
    return true;
}
static void collect(FwAuto* a) {
    if(a->current >= a->count || a->clients[a->current].outcome != FwAutoTrying)
        return;
    FwAutoClient* c = &a->clients[a->current];
    const FwTraffic* t = a->traffic;
    c->attempts = t->attempt;
    c->mask = fw_traffic_mask(t);
    c->validation = t->result.state;
    c->packets = t->join.records;
    c->bytes = t->join.bytes;
    c->dropped = t->total.dropped;
    c->saved = t->saved != 0;
    const char* name = a->io.filename(a->io.context);
    snprintf(c->filename, sizeof(c->filename), "%s", name ? name : "");
    bool valid = t->phase == FwTrafficDone && c->saved && c->validation == FwValidationPair;
    c->outcome = a->failed || t->phase == FwTrafficError          ? FwAutoFailed
                 : a->cancelled || t->phase == FwTrafficCancelled ? FwAutoInterrupted
                 : valid                                          ? FwAutoFound
                                                                  : FwAutoMiss;
    snprintf(c->reason, sizeof(c->reason), "%.63s", t->reason[0] ? t->reason : t->total.reason);
    ++a->completed;
    a->saved += c->saved;
}
void fw_auto_tick(FwAuto* a, uint32_t now, bool board_ready) {
    if(!fw_auto_active(a))
        return;
    a->elapsed_ms = now - a->started;
    FwDiscovery* d = a->discovery;
    FwTraffic* t = a->traffic;
    if(!target_valid(a))
        fw_auto_fault(a, "AP target changed; stopped", now);
    if(a->elapsed_ms >= FW_AUTO_DEADLINE_MS)
        fw_auto_fault(a, "Run time limit reached", now);
    if(a->phase == FwAutoStopping) {
        if(fw_discovery_active(d) || fw_traffic_active(t) || fw_recorder_active(t->recorder))
            return;
        if(d->result == FwDiscoverError && !a->failed) {
            a->failed = true;
            snprintf(a->reason, sizeof(a->reason), "%.63s", d->error[0] ? d->error : "Stop failed");
        }
        d->result = FwDiscoverNone;
        bool trying = a->current < a->count && a->clients[a->current].outcome == FwAutoTrying;
        collect(a);
        if(trying && a->clients[a->current].outcome == FwAutoFailed && !a->failed) {
            a->failed = true;
            snprintf(a->reason, sizeof(a->reason), "%.63s",
                     t->reason[0] ? t->reason : "Capture failed during stop");
        }
        finish(a, a->failed ? FwAutoError : FwAutoCancelled,
               a->failed ? FwAutoEndFault : FwAutoEndCancelled, a->reason);
        return;
    }
    if(a->phase == FwAutoWatch) {
        if(fw_discovery_active(d))
            return;
        FwDiscoverResult result = d->result;
        d->result = FwDiscoverNone;
        if(result != FwDiscoverClientResult || !snapshot(a)) {
            fw_auto_fault(a, d->error[0] ? d->error : "Client observation failed", now);
            return;
        }
        if(!a->count) {
            if(a->watches < 2 && board_ready)
                watch(a, now);
            else
                finish(a, FwAutoIncomplete, FwAutoEndNoClients, "No clients observed");
            return;
        }
        a->phase = FwAutoNext;
        a->waiting_at = now;
        checkpoint(a, now);
        return;
    }
    if(a->phase == FwAutoNext) {
        if(!board_ready) {
            if(now - a->waiting_at >= 5000)
                fw_auto_fault(a, "Board prompt missing", now);
            return;
        }
        uint64_t epoch = a->epoch ? (uint64_t)a->epoch + a->elapsed_ms / 1000 : 0;
        if(epoch > FW_EPOCH_MAX) {
            fw_auto_fault(a, "UTC anchor expired", now);
            return;
        }
        a->clients[a->current].outcome = FwAutoTrying;
        a->phase = FwAutoCapture;
        if(!checkpoint(a, now)) {
            a->clients[a->current].outcome = FwAutoUntried;
            return;
        }
        if(!fw_traffic_start(t, a->ap.mac, a->ap.channel, a->clients[a->current].client.mac,
                             FW_AUTO_SECONDS, (uint32_t)epoch, now)) {
            if(t->phase != FwTrafficError)
                a->clients[a->current].outcome = FwAutoUntried;
            fw_auto_fault(a, t->phase == FwTrafficError ? t->reason : "Capture could not start",
                          now);
        }
        return;
    }
    if(a->phase == FwAutoCapture && !fw_traffic_active(t)) {
        if(fw_recorder_active(t->recorder))
            return;
        collect(a);
        if(t->phase == FwTrafficError || !t->saved) {
            finish(a, FwAutoError, FwAutoEndFault, t->reason[0] ? t->reason : "Capture not saved");
        } else if(t->phase == FwTrafficCancelled) {
            finish(a, FwAutoCancelled, FwAutoEndCancelled, "Capture cancelled");
        } else if(a->clients[a->current].outcome == FwAutoFound) {
            finish(a, FwAutoSuccess, FwAutoEndValid, "Handshake structure: valid");
        } else if(t->completed != 3 ||
                  (strcmp(t->recorder->info.reason, "timeout") && !t->finishing)) {
            /* Byte limits and unexpected termination must not launch another burst. */
            finish(a, FwAutoIncomplete, FwAutoEndIncomplete, "Capture ended before retry limit");
        } else if(++a->current >= a->count) {
            finish(a, FwAutoIncomplete, FwAutoEndExhausted, "All clients tried; no complete pair");
        } else {
            a->phase = FwAutoNext;
            a->waiting_at = now;
            checkpoint(a, now);
        }
    }
}
