#include "traffic.h"
#include <stdio.h>
#include <string.h>

void fw_traffic_init(FwTraffic* t, FwRecorder* recorder, FwTrafficIo io) {
    memset(t, 0, sizeof(*t));
    t->io = io;
    t->recorder = recorder;
}
bool fw_traffic_active(const FwTraffic* t) {
    return t->phase == FwTrafficRunning || t->phase == FwTrafficCooldown;
}
static void say(FwTraffic* t, const char* message) {
    if(t->io.message)
        t->io.message(t->io.context, message);
}
static void finalize(FwTraffic*);
static void observe(void*, const uint8_t*, size_t, uint64_t, uint32_t);
void fw_traffic_fault(FwTraffic* t, const char* reason) {
    if(!fw_traffic_active(t) || t->failed)
        return;
    t->failed = true;
    t->failure = FwTrafficFault;
    snprintf(t->reason, sizeof(t->reason), "%.63s", reason);
    say(t, t->reason);
    if(fw_recorder_active(t->recorder))
        fw_recorder_stop(t->recorder, true);
    else if(!(t->phase == FwTrafficRunning && t->attempt && t->recorder->phase == FwDone))
        finalize(t);
}
static bool attempt(FwTraffic* t, uint32_t now) {
    /* Board time starts at zero each attempt; the joiner supplies the common anchor. */
    if(!fw_recorder_start(t->recorder, t->seconds, 0, now)) {
        fw_traffic_fault(t, "Recorder unavailable");
        return false;
    }
    t->recorder->aggregate = true;
    if(!fw_recorder_expect_target(t->recorder, t->bssid, t->channel, t->deauth)) {
        fw_recorder_abort(t->recorder, "Invalid capture target");
        fw_traffic_fault(t, "Invalid capture target");
        return false;
    }
    t->start_seen = false;
    t->request_queued = t->request_sent = t->burst_complete = t->reply_seen = t->finishing = false;
    t->control = 0;
    t->captured_at = t->query_at = now;
    t->phase = FwTrafficRunning;
    ++t->attempt;
    char message[96];
    snprintf(message, sizeof(message), "Traffic attempt %u/%u: %s; appending to shared PCAP",
             t->attempt, t->deauth ? 3 : 1,
             t->deauth ? "capture + targeted deauth" : "passive capture");
    say(t, message);
    return true;
}
bool fw_traffic_start(FwTraffic* t, const char* bssid, uint8_t channel, const char* client,
                      uint32_t seconds, uint32_t epoch, uint32_t now) {
    if(fw_traffic_active(t) || fw_recorder_active(t->recorder) || !fw_mac(bssid) || channel < 1 ||
       channel > 14 || !seconds || seconds > 600 || epoch > 4102444800u ||
       (client && *client && (!fw_mac(client) || !strcmp(bssid, client))))
        return false;
    FwTrafficIo io = t->io;
    FwRecorder* recorder = t->recorder;
    fw_traffic_init(t, recorder, io);
    strcpy(t->bssid, bssid);
    if(client)
        snprintf(t->client, sizeof(t->client), "%s", client);
    for(unsigned i = 0; i < 17; ++i) {
        if(t->bssid[i] >= 'a' && t->bssid[i] <= 'f')
            t->bssid[i] -= 'a' - 'A';
        if(t->client[i] >= 'a' && t->client[i] <= 'f')
            t->client[i] -= 'a' - 'A';
    }
    if(!strcmp(t->bssid, t->client)) {
        t->phase = FwTrafficError;
        return false;
    }
    t->deauth = t->client[0] != 0;
    t->channel = channel;
    t->seconds = seconds;
    t->epoch = epoch;
    t->started_at = now;
    t->phase = FwTrafficRunning;
    fw_eapol_init(&t->eapol, t->bssid, t->client);
    fw_validation_init(&t->validation, t->eapol.bssid);
    t->eapol.context = t;
    t->eapol.observe = observe;
    if(!t->io.open(t->io.context)) {
        fw_traffic_fault(t, "SD unavailable/full");
        return false;
    }
    t->file_open = true;
    strcpy(t->total.bssid, t->bssid);
    t->total.channel = channel;
    t->total.epoch = epoch;
    t->total.seconds = seconds;
    t->total.traffic_limit = t->deauth ? 3 : 1;
    return attempt(t, now);
}
void fw_traffic_stop(FwTraffic* t) {
    if(!fw_traffic_active(t) || t->cancelled)
        return;
    t->cancelled = true;
    if(fw_recorder_active(t->recorder))
        fw_recorder_stop(t->recorder, true);
    else if(!(t->phase == FwTrafficRunning && t->attempt && t->recorder->phase == FwDone))
        finalize(t);
}
unsigned fw_traffic_mask(const FwTraffic* t) {
    if(!t->eapol.count)
        return 0;
    const FwEapolStation* station = &t->eapol.stations[t->observed_client];
    const FwSecurityProfile* profile = &t->result.profile;
    if(t->result.state == FwValidationPair && profile->descriptor_type == 2 &&
       profile->descriptor_version >= 1 && profile->descriptor_version <= 3)
        return station->masks[0][profile->descriptor_version - 1];
    return station->mask;
}
static void refresh(FwTraffic* t) {
    t->observed_client = t->eapol.best;
    const uint8_t* client =
        t->eapol.count ? t->eapol.stations[t->observed_client].mac : t->eapol.client;
    const FwEapolStation* observed = t->eapol.count ? &t->eapol.stations[t->observed_client] : NULL;
    t->result =
        fw_validation_find_for(&t->validation, client, observed ? observed->descriptor_type : 0,
                               observed ? observed->descriptor_version : 0);
    /* Keep the observation-based diagnostic if no usable pair exists. Otherwise
     * prefer a pair with the most indicators, even if another profile has more
     * observations but no pair. All boxes must belong to the pair's client/version. */
    unsigned best_indicators = 0;
    for(unsigned i = 0; i < t->eapol.count; ++i) {
        for(uint8_t version = 1; version <= 2; ++version) {
            unsigned mask = t->eapol.stations[i].masks[0][version - 1];
            if(!(mask & 2) || !(mask & 5))
                continue; /* Need M2 and either M1 or M3. */
            FwValidationResult r =
                fw_validation_find_for(&t->validation, t->eapol.stations[i].mac, 2, version);
            if(r.state != FwValidationPair)
                continue;
            unsigned indicators = 0;
            for(unsigned bit = 0; bit < 4; ++bit)
                indicators += (mask >> bit) & 1u;
            if(indicators > best_indicators) {
                best_indicators = indicators;
                t->observed_client = i;
                t->result = r;
            }
            if(mask == 15)
                return; /* Complete valid profiles outrank partial pairs. */
        }
    }
}
static bool ready(const FwTraffic* t) {
    /* A saved, structurally compatible M1/M2 or M2/M3 pair is sufficient.
     * M1-M4 indicators remain observations, not the completion criterion. */
    return t->result.state == FwValidationPair;
}
static void observe(void* context, const uint8_t* packet, size_t size, uint64_t time_us,
                    uint32_t record) {
    FwTraffic* t = context;
    /* Ignore other stations before consuming the bounded key table in targeted mode. */
    bool selected = true;
    if(t->deauth && size >= 24 && ((packet[0] >> 2) & 3) == 2) {
        unsigned direction = packet[1] & 3;
        selected = (direction == 1 || direction == 2) &&
                   !memcmp(packet + (direction == 1 ? 10 : 4), t->eapol.client, 6);
    }
    if(selected)
        fw_validation_packet(&t->validation, packet, size, time_us, record, t->attempt);
    refresh(t);
}
bool fw_traffic_write(FwTraffic* t, const uint8_t* bytes, size_t size) {
    if(t->phase != FwTrafficRunning || !t->file_open || !t->start_seen)
        return false;
    FwPcapJoin next = t->join;
    uint8_t out[FW_CHUNK_MAX];
    size_t length;
    if(!fw_join_chunk(&next, bytes, size, out, &length))
        return false;
    if(length && !t->io.write(t->io.context, out, length))
        return false;
    t->join = next;
    return !length || fw_eapol_feed(&t->eapol, out, length);
}
bool fw_traffic_attempt_finish(FwTraffic* t, const FwCaptureInfo* info) {
    if(!t->file_open || info->bytes < 24 || t->completed >= 3 || t->completed + 1 != t->attempt ||
       t->join.awaiting_header || t->join.remaining ||
       t->join.records != t->total.records + info->records ||
       t->join.bytes != t->total.bytes + info->bytes - (t->completed ? 24u : 0u))
        return false;
    FwAttemptInfo* a = &t->total.attempts[t->completed++];
    a->id = info->id;
    a->offset_ms = t->offset_ms;
    a->records = info->records;
    a->bytes = info->bytes;
    a->dropped = info->dropped;
    a->deauth_requested = t->request_sent;
    strcpy(a->reason, info->reason);
    if(t->completed == 1)
        t->total.id = info->id;
    t->total.bytes = t->join.bytes;
    t->total.records = t->join.records;
    /* Each board attempt is bounded to 1 MiB, well below integer overflow. */
    t->total.dropped = UINT32_MAX - t->total.dropped < info->dropped
                           ? UINT32_MAX
                           : t->total.dropped + info->dropped;
    t->total.eapol =
        UINT32_MAX - t->total.eapol < info->eapol ? UINT32_MAX : t->total.eapol + info->eapol;
    for(unsigned i = 0; i < 4; ++i)
        t->total.messages[i] = UINT32_MAX - t->total.messages[i] < info->messages[i]
                                   ? UINT32_MAX
                                   : t->total.messages[i] + info->messages[i];
    t->total.deauth_requested |= t->request_sent;
    t->total.traffic_attempt = t->completed;
    return true;
}
void fw_traffic_abandon(FwTraffic* t, const char* reason) {
    if(t->file_open) {
        t->file_open = false;
        t->io.abandon(t->io.context, reason);
    }
}
static void finalize(FwTraffic* t) {
    refresh(t);
    t->phase = t->failed ? FwTrafficError : t->cancelled ? FwTrafficCancelled : FwTrafficDone;
    if(!t->file_open)
        return;
    if(t->failed || !t->completed || t->completed != t->attempt) {
        fw_traffic_abandon(t, t->failed ? t->reason : "Capture cancelled before completion");
        return;
    }
    t->total.validation = t->result;
    t->total.indicator_mask = (uint8_t)fw_traffic_mask(t);
    strcpy(t->total.reason, t->cancelled ? "cancelled"
                            : ready(t)   ? "structural_pair"
                                         : "incomplete");
    if(t->eapol.count) {
        const uint8_t* c = t->eapol.stations[t->observed_client].mac;
        snprintf(t->total.indicator_client, 18, "%02X:%02X:%02X:%02X:%02X:%02X", c[0], c[1], c[2],
                 c[3], c[4], c[5]);
    } else if(t->deauth)
        strcpy(t->total.indicator_client, t->client);
    if(!t->io.finish(t->io.context, &t->total)) {
        t->failed = true;
        t->failure = FwTrafficFault;
        t->phase = FwTrafficError;
        strcpy(t->reason, "SD finalization failed; partial retained");
        fw_traffic_abandon(t, t->reason);
        say(t, t->reason);
        return;
    }
    t->file_open = false;
    t->saved = 1;
    say(t, "Saved one capture with metadata for the complete workflow");
    say(t, fw_validation_name(t->result.state));
}

void fw_traffic_sent(FwTraffic* t, const char* command) {
    if(t->phase != FwTrafficRunning)
        return;
    if(!strncmp(command, "capture start ", 14) && !t->start_seen) {
        t->start_seen = true;
        t->captured_at = t->recorder->sent_at;
        if(t->attempt == 1)
            t->first_capture_at = t->captured_at;
        t->offset_ms = t->captured_at - t->first_capture_at;
        if(!fw_join_begin(&t->join, (uint64_t)t->epoch * 1000000 + (uint64_t)t->offset_ms * 1000))
            fw_traffic_fault(t, "Invalid PCAP attempt boundary");
    }
    if(!strncmp(command, "deauth once ", 12)) {
        t->request_sent = true;
        t->control = 1;
        t->reply_seen = false;
    } else if(!strcmp(command, "deauth status")) {
        t->control = 2;
        t->reply_seen = false;
    }
}
void fw_traffic_line(FwTraffic* t, const char* line) {
    if(!fw_traffic_active(t) || !t->control)
        return;
    if(!strncmp(line, "error:", 6) || !strncmp(line, "UNSUPPORTED", 11)) {
        fw_traffic_fault(t, "Deauth rejected; no automatic retry");
        return;
    }
    if(strncmp(line, "DEAUTH ", 7))
        return;
    uint32_t supported, id, request, attempted, accepted, code, limit;
    char client[18], state[16], pmf[16], reason[24];
    if(t->reply_seen || !fw_uint_field(line, "supported", &supported) || supported != 1 ||
       !fw_uint_field(line, "capture", &id) || id != t->recorder->info.id ||
       !fw_uint_field(line, "request", &request) || request != 1 ||
       !fw_field(line, "client", client, sizeof(client)) || strcmp(client, t->client) ||
       !fw_uint_field(line, "attempted", &attempted) ||
       !fw_uint_field(line, "accepted", &accepted) || !fw_uint_field(line, "limit", &limit) ||
       limit != 6 || attempted > limit || accepted > attempted ||
       !fw_uint_field(line, "error", &code) || code ||
       !fw_field(line, "state", state, sizeof(state)) ||
       !fw_field(line, "pmf_ap", pmf, sizeof(pmf))) {
        fw_traffic_fault(t, "Deauth failed/uncertain; no retry");
        return;
    }
    if(!strcmp(pmf, "required") && !strcmp(state, "cancelled") &&
       fw_field(line, "reason", reason, sizeof(reason)) && !strcmp(reason, "pmf_required")) {
        fw_traffic_fault(t, "AP requires protected management frames");
        t->failure = FwTrafficPmfRequired;
        t->reply_seen = true;
        return;
    }
    if((strcmp(pmf, "unknown") && strcmp(pmf, "disabled") && strcmp(pmf, "capable")) ||
       (strcmp(state, "running") && strcmp(state, "complete")) ||
       (!strcmp(state, "complete") && (attempted != limit || accepted != limit))) {
        fw_traffic_fault(t, "Deauth failed/uncertain; no retry");
        return;
    }
    t->reply_seen = true;
    if(!strcmp(state, "complete"))
        t->burst_complete = true;
}
void fw_traffic_prompt(FwTraffic* t) {
    if(!t->control)
        return;
    if(!t->reply_seen && !t->cancelled)
        fw_traffic_fault(t, "Missing deauth reply; no retry");
    t->control = 0;
}
void fw_traffic_tick(FwTraffic* t, uint32_t now, bool board_ready) {
    if(!fw_traffic_active(t))
        return;
    FwRecorder* r = t->recorder;
    if(t->phase == FwTrafficCooldown) {
        if(t->cancelled || t->failed) {
            finalize(t);
            return;
        }
        if((int32_t)(now - t->retry_at) >= 0) {
            if(!board_ready) {
                fw_traffic_fault(t, "Board not ready for retry");
                return;
            }
            attempt(t, now);
        }
        return;
    }
    if(r->phase == FwFailed) {
        if(!t->cancelled && !t->failed) {
            t->failed = true;
            t->failure = FwTrafficFault;
            snprintf(t->reason, sizeof(t->reason), "%.63s", r->error);
        }
        finalize(t);
        return;
    }
    if(r->phase == FwDone) {
        refresh(t); /* Late drained frames can invalidate an earlier candidate. */
        if(t->failed || t->cancelled)
            finalize(t);
        else if(t->deauth && !ready(t) && t->attempt < 3 &&
                (!strcmp(r->info.reason, "timeout") || t->finishing)) {
            if(t->request_sent && !t->burst_complete) {
                fw_traffic_fault(t, "Deauth completion unknown; no retry");
                finalize(t);
                return;
            }
            t->phase = FwTrafficCooldown;
            t->retry_at = now + FW_TRAFFIC_RETRY_MS;
            say(t, "No structurally usable pair; retry in 5 seconds, same PCAP");
        } else
            finalize(t);
        return;
    }
    if(t->cancelled || t->failed || t->finishing)
        return;
    if(ready(t)) {
        t->finishing = true;
        fw_recorder_stop(r, true);
        return;
    }
    if(!t->deauth || !r->info.id || !r->info.sequence || r->phase == FwStatus ||
       r->phase == FwClose || r->phase == FwAbort || t->control)
        return;
    if(!t->request_queued && now - t->captured_at >= 1000) {
        char command[64];
        snprintf(command, sizeof(command), "deauth once %s", t->client);
        if(fw_recorder_command(r, command)) {
            t->request_queued = true;
            t->query_at = now;
        }
    } else if(t->request_sent && !t->burst_complete && now - t->query_at >= 1000) {
        if(fw_recorder_command(r, "deauth status"))
            t->query_at = now;
    }
}
