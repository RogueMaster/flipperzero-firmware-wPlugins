#include "recorder.h"
#include <stdio.h>
#include <string.h>

void fw_recorder_init(FwRecorder* r, FwRecorderIo io) {
    memset(r, 0, sizeof(*r));
    r->io = io;
}

bool fw_recorder_active(const FwRecorder* r) { return r->phase > FwIdle && r->phase < FwDone; }

bool fw_recorder_pending(const FwRecorder* r) {
    return r->phase == FwPreflight || r->phase == FwTarget || r->phase == FwStart ||
           r->phase == FwReject;
}

static void message(FwRecorder* r, const char* text) {
    if(r->io.message)
        r->io.message(r->io.context, text);
}

void fw_recorder_abort(FwRecorder* r, const char* reason) {
    if(!fw_recorder_active(r) || r->phase == FwAbort || r->phase == FwReject)
        return;
    snprintf(r->error, sizeof(r->error), "%s", reason);
    bool unopened = r->prepare && (r->phase == FwPreflight || r->phase == FwTarget);
    if(unopened) {
        char* suffix = strstr(r->error, "; partial retained");
        if(suffix)
            *suffix = 0;
    } else {
        r->io.abandon(r->io.context, r->error);
    }
    /* A rejected command can still have guidance and a prompt in flight. */
    bool drain = r->prepare && r->sent && !r->prompt && !r->possible_start;
    r->phase = r->possible_start ? FwAbort : drain ? FwReject : FwFailed;
    r->reply = r->sent = r->prompt = false;
    r->attempts = 0;
    r->delay_until = 0;
    r->queued[0] = 0;
    /* The terminal reports the error once, with the final SD status. */
    if(!r->prepare)
        message(r, r->error);
}

bool fw_recorder_start(FwRecorder* r, uint32_t seconds, uint32_t epoch, uint32_t now) {
    if(fw_recorder_active(r) || !seconds || seconds > 600 || epoch > 4102444800u)
        return false;
    FwRecorderIo io = r->io;
    fw_recorder_init(r, io);
    r->phase = FwPreflight;
    r->info.seconds = seconds;
    r->info.epoch = epoch;
    r->started_at = now;
    return true;
}

bool fw_recorder_expect_target(FwRecorder* r, const char* bssid, uint8_t channel, bool deauth) {
    if(r->phase != FwPreflight || r->sent || !fw_mac(bssid) || channel < 1 || channel > 14)
        return false;
    strcpy(r->expected_bssid, bssid);
    r->expected_channel = channel;
    r->require_deauth = deauth;
    return true;
}

static void request(FwRecorder* r) {
    switch(r->phase) {
    case FwPreflight:
        strcpy(r->command, "status");
        break;
    case FwTarget:
        strcpy(r->command, "target show");
        break;
    case FwStart:
        snprintf(r->command, sizeof(r->command), "capture start %lu %lu",
                 (unsigned long)r->info.seconds, (unsigned long)r->info.epoch);
        r->possible_start = true;
        break;
    case FwRead:
    case FwAck:
        snprintf(r->command, sizeof(r->command), "capture %s %lu %lu",
                 r->phase == FwRead ? "read" : "ack", (unsigned long)r->info.id,
                 (unsigned long)r->info.sequence);
        break;
    case FwStatus:
        strcpy(r->command, "capture status");
        break;
    case FwClose:
        snprintf(r->command, sizeof(r->command), "capture close %lu", (unsigned long)r->info.id);
        break;
    case FwStop:
        strcpy(r->command, r->global_stop ? "stop" : "capture stop");
        break;
    case FwUser:
        strcpy(r->command, r->queued);
        r->queued[0] = 0;
        break;
    case FwAbort:
        strcpy(r->command, "capture discard");
        break;
    default:
        break;
    }
}

static void advance(FwRecorder* r) {
    r->phase = r->next;
    r->sent = r->reply = r->prompt = false;
    r->attempts = 0;
    if(r->phase == FwStatus && r->queued[0]) {
        r->queued[0] = 0;
        message(r, "Capture ended before queued command; command was not sent");
    }
    if(r->phase == FwRead && r->stop_requested) {
        r->phase = FwStop;
        r->stop_requested = false;
    } else if(r->phase == FwRead && r->queued[0]) {
        r->phase = FwUser;
    }
}

void fw_recorder_tick(FwRecorder* r, uint32_t now) {
    if(!fw_recorder_active(r))
        return;
    if(r->phase == FwReject) {
        if(r->prompt || now - r->sent_at >= 3000)
            r->phase = FwFailed;
        return;
    }
    if(r->phase != FwAbort && now - r->started_at > (r->info.seconds + 60) * 1000u) {
        fw_recorder_abort(r, "error: capture deadline exceeded; partial retained");
        if(r->phase != FwAbort)
            return;
    }
    if(r->reply && r->prompt) {
        if(r->phase == FwTarget && r->next == FwStart && r->prepare && !r->prepare(r->io.context)) {
            fw_recorder_abort(r,
                              "error: SD unavailable/full, invalid name, or output already exists");
            return;
        }
        if(r->phase == FwClose) {
            r->possible_start = false;
            if(!r->io.finish(r->io.context, &r->info)) {
                fw_recorder_abort(r, "error: SD finalization failed; inspect partial files");
            } else {
                r->phase = FwDone;
                message(r, r->aggregate ? "Capture attempt drained to shared PCAP"
                                        : "Saved capture with metadata");
            }
            return;
        }
        if(r->phase == FwAbort) {
            r->phase = FwFailed;
            return;
        }
        bool waited = r->phase == FwRead && r->next == FwRead;
        advance(r);
        if(waited) {
            r->delay_until = now + 50;
            return;
        }
    }
    if(r->delay_until && (int32_t)(now - r->delay_until) < 0)
        return;
    r->delay_until = 0;
    if(r->sent && now - r->sent_at < 3000)
        return;
    if(r->sent) {
        if(r->phase == FwAbort) {
            r->phase = FwFailed;
            return;
        }
        if(++r->attempts >= 5 || (!r->reply && (r->phase == FwStart || r->phase == FwUser))) {
            fw_recorder_abort(r, "error: board response timeout; partial retained");
            return;
        }
        /* Once processed, request only a prompt, never append/write the reply twice. */
        if(r->reply) {
            if(!r->io.send(r->io.context, ""))
                fw_recorder_abort(r, "error: UART send failed");
            r->sent_at = now;
            return;
        }
    } else {
        request(r);
    }
    r->sent = true;
    r->sent_at = now;
    r->prompt = false;
    if(!r->io.send(r->io.context, r->command)) {
        r->sent = false;
        if(r->phase == FwAbort)
            r->phase = FwFailed;
        else
            fw_recorder_abort(r, "error: UART send failed; partial retained");
    }
}

static void response(FwRecorder* r, FwPhase next) {
    r->reply = true;
    r->next = next;
}

static bool final_status(FwRecorder* r, const char* line) {
    uint32_t id, active, queued, sequence, bytes, records, unused;
    char validation[24], reason[24];
    if(!fw_uint_field(line, "id", &id) || id != r->info.id ||
       !fw_uint_field(line, "active", &active) || active ||
       !fw_uint_field(line, "queued", &queued) || queued ||
       !fw_uint_field(line, "sequence", &sequence) || sequence != r->info.sequence ||
       !fw_uint_field(line, "bytes", &bytes) || bytes > FW_BYTE_LIMIT ||
       !fw_uint_field(line, "retained", &records) || records != r->pcap.records ||
       bytes + 24 != r->pcap.bytes ||
       !fw_field(line, "validation", validation, sizeof(validation)) ||
       strcmp(validation, "unvalidated") || !fw_field(line, "reason", reason, sizeof(reason)) ||
       (strcmp(reason, "timeout") && strcmp(reason, "stopped") && strcmp(reason, "byte_limit")) ||
       !fw_uint_field(line, "dropped", &r->info.dropped) ||
       !fw_uint_field(line, "eapol", &r->info.eapol))
        return false;
    const char* counts[] = {"seen", "filtered", "invalid"};
    for(unsigned i = 0; i < 3; ++i)
        if(!fw_uint_field(line, counts[i], &unused))
            return false;
    const char* messages[] = {"m1", "m2", "m3", "m4"};
    for(unsigned i = 0; i < 4; ++i)
        if(!fw_uint_field(line, messages[i], &r->info.messages[i]))
            return false;
    strcpy(r->info.reason, reason);
    r->info.bytes = r->pcap.bytes;
    r->info.records = r->pcap.records;
    return true;
}

void fw_recorder_line(FwRecorder* r, const char* line) {
    if(!fw_recorder_active(r) || !*line || !strncmp(line, "Next: ", 6))
        return;
    if(!strncmp(line, "ready:", 6) || !strcmp(line, "restarting")) {
        r->possible_start = false;
        fw_recorder_abort(r, "error: board restarted; partial retained");
        return;
    }
    if(!r->sent)
        return;
    if(r->phase == FwUser) {
        message(r, line);
        return;
    }
    if(r->phase == FwAbort) {
        if(!strcmp(line, "OK capture discarded"))
            response(r, FwFailed);
        return;
    }
    if(r->reply)
        return;
    if(!strncmp(line, "error:", 6) || !strncmp(line, "UNSUPPORTED", 11)) {
        if(r->phase == FwStart)
            r->possible_start = false; /* Explicit rejection owns no new job. */
        fw_recorder_abort(r, "error: board rejected recording operation; partial retained");
        return;
    }
    uint32_t n, seconds, epoch, limit;
    char text[40];
    switch(r->phase) {
    case FwPreflight:
        if(strncmp(line, "STATUS ", 7))
            return;
        if(!fw_field(line, "radio", text, sizeof(text)))
            goto invalid;
        if(strcmp(text, "idle")) {
            fw_recorder_abort(r, "error: board is busy; stop or finish its current job first");
            return;
        }
        if(r->require_deauth &&
           (!fw_field(line, "deauth", text, sizeof(text)) || strcmp(text, "available"))) {
            fw_recorder_abort(r, "error: board does not support deauth");
            return;
        }
        response(r, FwTarget);
        break;
    case FwTarget:
        if(strncmp(line, "TARGET ", 7))
            return;
        if(!strcmp(line, "TARGET none")) {
            fw_recorder_abort(r, "error: select an AP before sd capture");
            return;
        }
        if(!fw_field(line, "bssid", r->info.bssid, sizeof(r->info.bssid)) ||
           !fw_mac(r->info.bssid) || !fw_uint_field(line, "channel", &n) || n < 1 || n > 14)
            goto invalid;
        if(r->expected_bssid[0] &&
           (strcmp(r->expected_bssid, r->info.bssid) || r->expected_channel != n)) {
            fw_recorder_abort(r, "error: target changed; select the AP again");
            return;
        }
        r->info.channel = (uint8_t)n;
        r->pcap.channel = (uint8_t)n;
        response(r, FwStart);
        break;
    case FwStart:
        if(strncmp(line, "OK capture ", 11))
            return;
        if(!fw_uint_field(line, "id", &n) || !n || !fw_uint_field(line, "seconds", &seconds) ||
           seconds != r->info.seconds || !fw_uint_field(line, "epoch", &epoch) ||
           epoch != r->info.epoch || !fw_uint_field(line, "limit", &limit) ||
           limit != FW_BYTE_LIMIT || !fw_field(line, "format", text, sizeof(text)) ||
           strcmp(text, "pcap-radiotap"))
            goto invalid;
        r->info.id = n;
        response(r, FwRead);
        break;
    case FwRead:
        if(fw_pair(line, "WAIT", r->info.id, r->info.sequence))
            response(r, FwRead);
        else if(fw_pair(line, "END", r->info.id, r->info.sequence)) {
            if(!fw_pcap_complete(&r->pcap))
                goto invalid;
            response(r, FwStatus);
        } else if(!strncmp(line, "DATA ", 5)) {
            uint8_t bytes[FW_CHUNK_MAX];
            size_t size;
            if(!fw_chunk(line, r->info.id, r->info.sequence, bytes, &size))
                return; /* Bounded retry. */
            if(r->info.sequence == 0 && size != 24)
                goto invalid;
            FwPcap next = r->pcap;
            if(!fw_pcap_feed(&next, bytes, size))
                goto invalid;
            if(!r->io.write(r->io.context, bytes, size)) {
                fw_recorder_abort(r, "error: SD write/sync failed; partial retained");
                return;
            }
            r->pcap = next;
            response(r, FwAck);
        }
        break;
    case FwAck:
        if(fw_pair(line, "ACK", r->info.id, r->info.sequence)) {
            if(r->info.sequence == UINT32_MAX)
                goto invalid;
            ++r->info.sequence;
            response(r, FwRead);
        }
        break;
    case FwStatus:
        if(strncmp(line, "CAPTURE ", 8))
            return;
        if(!final_status(r, line))
            goto invalid;
        response(r, FwClose);
        break;
    case FwClose:
        if(!strcmp(line, "OK capture closed"))
            response(r, FwDone);
        break;
    case FwStop:
        if(!strcmp(line, "OK capture stopped; pending data retained") ||
           (r->global_stop && !strcmp(line, "OK stop requested")))
            response(r, FwRead);
        break;
    default:
        break;
    }
    return;
invalid:
    fw_recorder_abort(r, "error: invalid board state or PCAP data; partial retained");
}

void fw_recorder_prompt(FwRecorder* r) {
    if(!r->sent && r->phase != FwReject)
        return;
    r->prompt = true;
    if(r->phase == FwUser)
        response(r, FwRead);
}

void fw_recorder_stop(FwRecorder* r, bool global) {
    if(!fw_recorder_active(r) || r->phase == FwAbort || r->phase == FwReject)
        return;
    if(!r->possible_start) {
        fw_recorder_abort(r, "Recording cancelled before capture started");
        return;
    }
    if(r->queued[0]) {
        r->queued[0] = 0;
        message(r, "Queued command cancelled by stop");
    }
    r->user_stopping = true;
    r->stop_requested = true;
    r->global_stop |= global;
}

bool fw_recorder_command(FwRecorder* r, const char* command) {
    if(!fw_recorder_active(r) || r->phase == FwAbort || r->phase == FwReject ||
       r->phase == FwStatus || r->phase == FwClose || !fw_command(command))
        return false;
    if(!strcmp(command, "stop") || !strcmp(command, "capture stop")) {
        fw_recorder_stop(r, !strcmp(command, "stop"));
        return true;
    }
    if(r->queued[0])
        return false;
    /* Prevent manual changes to the recorder-owned transfer/session. */
    if(!strncmp(command, "capture ", 8) && strcmp(command, "capture status") &&
       strcmp(command, "capture help") && strcmp(command, "capture --help"))
        return false;
    if(!strcmp(command, "reset"))
        return false;
    if(!strncmp(command, "deauth once ", 12) && !strchr(command + 12, ' ')) {
        uint32_t client;
        if(!r->info.id || !r->info.sequence)
            return false;
        if(fw_mac(command + 12)) {
            snprintf(r->queued, sizeof(r->queued), "deauth once %lu %s 1",
                     (unsigned long)r->info.id, command + 12);
        } else if(fw_number(command + 12, 32, &client) && client) {
            snprintf(r->queued, sizeof(r->queued), "deauth once %lu %lu 1",
                     (unsigned long)r->info.id, (unsigned long)client);
        } else
            return false;
    } else {
        strcpy(r->queued, command);
    }
    return true;
}
