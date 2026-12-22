#include "discovery.h"
#include "protocol.h"
#include <stdio.h>
#include <string.h>

/* A strict token reader, including the empty value used by hidden SSIDs. */
static bool field(const char* text, const char* key, char* out, size_t size) {
    bool found = false;
    size_t key_len = strlen(key);
    while(*text) {
        const char* end = strchr(text, ' ');
        if(!end)
            end = text + strlen(text);
        size_t length = (size_t)(end - text);
        if(length > key_len && !strncmp(text, key, key_len) && text[key_len] == '=') {
            size_t n = length - key_len - 1;
            if(found || n >= size)
                return false;
            memcpy(out, text + key_len + 1, n);
            out[n] = 0;
            found = true;
        }
        text = *end ? end + 1 : end;
    }
    return found;
}
static bool number(const char* text, const char* key, uint32_t max, uint32_t* value) {
    char token[24];
    return field(text, key, token, sizeof(token)) && fw_number(token, max, value);
}
static bool mac(const char* text, const char* key, char out[18]) {
    if(!field(text, key, out, 18) || !fw_mac(out))
        return false;
    for(unsigned i = 0; i < 17; ++i)
        if(out[i] >= 'a' && out[i] <= 'f')
            out[i] -= 'a' - 'A';
    return true;
}
static bool signal(const char* text, int8_t* rssi, bool* known) {
    char token[16];
    if(!field(text, "rssi", token, sizeof(token)))
        return false;
    *known = strcmp(token, "unknown") != 0;
    if(!*known) {
        *rssi = 0;
        return true;
    }
    bool negative = token[0] == '-';
    uint32_t value;
    if(!fw_number(token + (negative ? 1 : 0), negative ? 128 : 127, &value))
        return false;
    *rssi = (int8_t)(negative ? -(int)value : (int)value);
    return true;
}
static bool row(const char* text, const char* name, unsigned index) {
    char prefix[24];
    snprintf(prefix, sizeof(prefix), "%s %u ", name, index);
    return !strncmp(text, prefix, strlen(prefix));
}
static int hex(char c) {
    if(c >= '0' && c <= '9')
        return c - '0';
    if(c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if(c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}
bool fw_ap_parse(const char* text, unsigned index, FwAp* ap) {
    FwAp value = {0};
    char ssid[65];
    uint32_t channel, ignored;
    bool known;
    if(!row(text, "AP", index) || !mac(text, "bssid", value.mac) ||
       !number(text, "channel", 14, &channel) || !channel || !signal(text, &value.rssi, &known) ||
       !known || !field(text, "auth", value.auth, sizeof(value.auth)) || !value.auth[0] ||
       !number(text, "auth_id", UINT32_MAX, &ignored) || !number(text, "wps", 1, &ignored) ||
       !field(text, "ssid_hex", ssid, sizeof(ssid)) || strlen(ssid) % 2)
        return false;
    for(size_t i = 0; ssid[2 * i]; ++i) {
        int hi = hex(ssid[2 * i]), lo = hex(ssid[2 * i + 1]);
        if(hi < 0 || lo < 0)
            return false;
        int byte = hi * 16 + lo;
        value.ssid[i] = byte >= 32 && byte <= 126 ? (char)byte : '?';
    }
    value.channel = (uint8_t)channel;
    *ap = value;
    return true;
}
bool fw_client_parse(const char* text, unsigned index, FwClient* client) {
    FwClient value = {0};
    char age[24], evidence[16];
    if(!row(text, "CLIENT", index) || !mac(text, "mac", value.mac) ||
       !signal(text, &value.rssi, &value.have_rssi) || !number(text, "tx", UINT32_MAX, &value.tx) ||
       !number(text, "rx", UINT32_MAX, &value.rx) || !field(text, "age_ms", age, sizeof(age)) ||
       !age[0] || !field(text, "evidence", evidence, sizeof(evidence)) || strcmp(evidence, "data"))
        return false;
    for(const char* p = age; *p; ++p) {
        if(*p < '0' || *p > '9' || value.age_ms > (UINT64_MAX - (unsigned)(*p - '0')) / 10)
            return false;
        value.age_ms = value.age_ms * 10 + (unsigned)(*p - '0');
    }
    *client = value;
    return true;
}
void fw_discovery_init(FwDiscovery* d, FwDiscoverIo io) {
    memset(d, 0, sizeof(*d));
    d->io = io;
}
bool fw_discovery_active(const FwDiscovery* d) { return d->phase != FwDiscoverIdle; }
bool fw_discovery_cancelling(const FwDiscovery* d) {
    return d->phase == FwDiscoverCancel || d->phase == FwDiscoverDrain;
}
void fw_discovery_invalidate(FwDiscovery* d) {
    ++d->aps_generation;
    d->aps_valid = d->target_valid = d->clients_valid = false;
    d->scan_progress_valid = false;
    d->watch_progress_valid = false;
    d->ap_count = d->client_count = 0;
}
static void finish(FwDiscovery* d, FwDiscoverResult result) {
    d->phase = FwDiscoverIdle;
    d->result = result;
}
static void error(FwDiscovery* d, const char* text) {
    d->bad = true;
    snprintf(d->error, sizeof(d->error), "%.63s", text);
}
static void send(FwDiscovery* d, FwDiscoverPhase phase, const char* cmd, uint32_t now,
                 uint32_t timeout) {
    d->phase = phase;
    d->started = now;
    d->timeout = timeout;
    d->reply = d->header = d->ack = d->prompt = d->bad = false;
    d->rows = d->expected = 0;
    if(!d->io.send(d->io.context, cmd)) {
        error(d, "UART send failed");
        finish(d, FwDiscoverError);
    }
}
bool fw_discovery_start(FwDiscovery* d, FwDiscoverAction action, unsigned index, uint32_t now) {
    if(fw_discovery_active(d) || action > FwDiscoverClients)
        return false;
    if(action == FwDiscoverSelect) {
        if(!d->aps_valid || index >= d->ap_count)
            return false;
        d->pending = d->aps[index];
        d->target_valid = d->clients_valid = false;
    } else if(action == FwDiscoverClients) {
        if(!d->target_valid)
            return false;
        d->pending = d->selected;
        d->clients_valid = false;
        d->client_count = 0;
    } else {
        ++d->aps_generation;
        d->aps_valid = false;
        d->ap_count = 0;
        d->scan_active = d->scan_progress_valid = false;
        d->scan_completed = d->scan_total = d->scan_channel = 0;
    }
    d->action = action;
    d->result = FwDiscoverNone;
    d->error[0] = 0;
    d->cancelling_error = false;
    d->watch_progress_valid = false;
    d->watch_elapsed_ms = 0;
    send(d, FwDiscoverCheck, "status", now, 3000);
    return fw_discovery_active(d);
}
bool fw_discovery_scan(FwDiscovery* d, bool active, uint32_t now) {
    if(!fw_discovery_start(d, FwDiscoverScan, 0, now))
        return false;
    d->scan_active = active;
    return true;
}
static void watch_progress(FwDiscovery* d, uint32_t now) {
    if(d->phase != FwDiscoverWatching || !d->ack)
        return;
    if(!d->watch_progress_valid) {
        d->watch_progress_valid = true;
        d->watch_started = now;
    }
    uint32_t elapsed = now - d->watch_started;
    d->watch_elapsed_ms = elapsed < FW_CLIENT_WATCH_MS ? elapsed : FW_CLIENT_WATCH_MS;
}
void fw_discovery_cancel(FwDiscovery* d, uint32_t now) {
    if(!fw_discovery_active(d) || fw_discovery_cancelling(d))
        return;
    watch_progress(d, now);
    /* Only these phases have started a radio operation owned by the menu. */
    if(d->phase == FwDiscoverScanning || d->phase == FwDiscoverWatching) {
        send(d, FwDiscoverCancel, "stop", now, 5000);
    } else {
        /* Retain the original deadline and any prompt already received. */
        d->phase = FwDiscoverDrain;
    }
}
void fw_discovery_fault(FwDiscovery* d, const char* text, uint32_t now) {
    if(!fw_discovery_active(d))
        return;
    watch_progress(d, now);
    bool owns_radio = d->phase == FwDiscoverScanning || d->phase == FwDiscoverWatching;
    error(d, text);
    if(owns_radio)
        send(d, FwDiscoverCancel, "stop", now, 5000);
    d->cancelling_error = true;
}
static bool identity(const char* text, const FwAp* ap) {
    char address[18];
    uint32_t channel;
    return mac(text, "bssid", address) && number(text, "channel", 14, &channel) &&
           !strcmp(address, ap->mac) && channel == ap->channel;
}
void fw_discovery_line(FwDiscovery* d, const char* text) {
    if(!fw_discovery_active(d) || d->phase == FwDiscoverDrain)
        return;
    if(!strncmp(text, "error:", 6)) {
        error(d, text);
        return;
    }
    uint32_t n, total, flag, code;
    switch(d->phase) {
    case FwDiscoverCheck:
        if(!strncmp(text, "STATUS ", 7)) {
            char state[16];
            if(d->reply || !field(text, "radio", state, sizeof(state)) || strcmp(state, "idle"))
                error(d, "Board busy; stop terminal job first");
            d->reply = true;
        }
        break;
    case FwDiscoverScanning:
        if(!strncmp(text, "SCAN progress ", 14)) {
            char mode[8];
            uint32_t completed, channels, channel;
            if(d->reply || !number(text, "completed", 14, &completed) ||
               !number(text, "total", 14, &channels) || !channels || completed > channels ||
               !number(text, "channel", 14, &channel) || !channel ||
               !field(text, "mode", mode, sizeof(mode)) ||
               strcmp(mode, d->scan_active ? "active" : "passive") ||
               (d->scan_progress_valid &&
                (channels != d->scan_total || completed < d->scan_completed)))
                error(d, "Invalid scan progress");
            else {
                d->scan_progress_valid = true;
                d->scan_completed = (uint8_t)completed;
                d->scan_total = (uint8_t)channels;
                d->scan_channel = (uint8_t)channel;
            }
        }
        if(!strcmp(text, "OK scan started"))
            d->ack = true;
        if(!strncmp(text, "SCAN done ", 10)) {
            if(d->reply || !number(text, "count", FW_DISCOVERY_LIMIT, &n) ||
               !number(text, "total", UINT32_MAX, &total) || total < n ||
               !number(text, "cancelled", 1, &flag) || flag || !number(text, "error", 0, &code))
                error(d, "AP scan failed or cancelled");
            else if(!d->bad && d->scan_progress_valid)
                d->scan_completed = d->scan_total; // Successful completion is authoritative.
            d->reply = true;
        }
        break;
    case FwDiscoverAps:
        if(!strncmp(text, "APS ", 4)) {
            if(d->header || !number(text, "count", FW_DISCOVERY_LIMIT, &n) ||
               !number(text, "total", UINT32_MAX, &total) || total < n ||
               !number(text, "scanning", 0, &flag))
                error(d, "Invalid AP list header");
            else {
                d->expected = n;
                d->ap_total = total;
            }
            d->header = true;
        } else if(!strncmp(text, "AP ", 3)) {
            FwAp ap;
            if(!d->header || d->rows >= d->expected || !fw_ap_parse(text, d->rows + 1, &ap))
                error(d, "Invalid AP list row");
            else {
                for(unsigned i = 0; i < d->rows; ++i)
                    if(!strcmp(ap.mac, d->aps[i].mac))
                        error(d, "Duplicate AP identity");
                d->aps[d->rows++] = ap;
            }
        } else if(!strcmp(text, "OK aps"))
            d->reply = true;
        break;
    case FwDiscoverSet:
        if(!strcmp(text, "OK target selected"))
            d->reply = true;
        break;
    case FwDiscoverVerify:
        if(!strncmp(text, "TARGET ", 7)) {
            if(d->reply || !identity(text, &d->pending)) {
                d->target_valid = d->clients_valid = false;
                error(d, "Target changed; select AP again");
            }
            d->reply = true;
        }
        break;
    case FwDiscoverWatching:
        if(!strcmp(text, "OK clients started seconds=30"))
            d->ack = true;
        else if(!strncmp(text, "CLIENTS ", 8)) {
            char reason[20];
            if(d->header || !number(text, "active", 0, &flag) ||
               !number(text, "count", FW_DISCOVERY_LIMIT, &n) ||
               !number(text, "limit", FW_DISCOVERY_LIMIT, &total) || total != FW_DISCOVERY_LIMIT ||
               !number(text, "overflow", UINT32_MAX, &d->client_overflow) ||
               !field(text, "reason", reason, sizeof(reason)) || strcmp(reason, "timeout") ||
               !identity(text, &d->selected))
                error(d, "Invalid client list header");
            else
                d->expected = n;
            d->header = true;
        } else if(!strncmp(text, "CLIENT ", 7)) {
            FwClient client;
            if(!d->header || d->rows >= d->expected || !fw_client_parse(text, d->rows + 1, &client))
                error(d, "Invalid client list row");
            else {
                if(!strcmp(client.mac, d->selected.mac))
                    error(d, "AP listed as a client");
                for(unsigned i = 0; i < d->rows; ++i)
                    if(!strcmp(client.mac, d->clients[i].mac))
                        error(d, "Duplicate client identity");
                d->clients[d->rows++] = client;
            }
        } else if(!strcmp(text, "OK clients"))
            d->reply = true;
        break;
    case FwDiscoverCancel:
        if(!strcmp(text, "OK stop requested"))
            d->reply = true;
        break;
    default:
        break;
    }
}
void fw_discovery_prompt(FwDiscovery* d) {
    /* A previous transaction's trailing prompt can arrive after Stop was sent. */
    if(d->phase == FwDiscoverCancel && !d->reply)
        return;
    if(fw_discovery_active(d))
        d->prompt = true;
}
void fw_discovery_tick(FwDiscovery* d, uint32_t now) {
    if(!fw_discovery_active(d))
        return;
    if(d->phase == FwDiscoverDrain) {
        /* A cancelled request cannot advance. Transport faults still take priority. */
        if(d->prompt || now - d->started >= d->timeout)
            finish(d, d->bad ? FwDiscoverError : FwDiscoverCancelled);
        return;
    }
    watch_progress(d, now);
    if(now - d->started >= d->timeout) {
        if(d->phase == FwDiscoverScanning || d->phase == FwDiscoverWatching) {
            fw_discovery_fault(d, "Board timed out; stopping", now);
            return;
        }
        error(d, "No board reply; check board / reset");
        finish(d, FwDiscoverError);
        return;
    }
    if(!d->prompt)
        return;
    if(d->bad || !d->reply ||
       ((d->phase == FwDiscoverAps || d->phase == FwDiscoverWatching) &&
        (!d->header || d->rows != d->expected)) ||
       ((d->phase == FwDiscoverScanning || d->phase == FwDiscoverWatching) && !d->ack)) {
        if(!d->bad)
            error(d, "Incomplete board reply");
        if(d->phase == FwDiscoverScanning || d->phase == FwDiscoverWatching) {
            /* A spurious/malformed early prompt must not strand our radio job. */
            send(d, FwDiscoverCancel, "stop", now, 5000);
            d->cancelling_error = true;
            return;
        }
        finish(d, FwDiscoverError);
        return;
    }
    switch(d->phase) {
    case FwDiscoverCheck:
        if(d->action == FwDiscoverScan)
            send(d, FwDiscoverScanning, d->scan_active ? "wifi scan active" : "wifi scan passive",
                 now, 30000);
        else if(d->action == FwDiscoverSelect) {
            char command[64];
            snprintf(command, sizeof(command), "target set %s %u", d->pending.mac,
                     d->pending.channel);
            send(d, FwDiscoverSet, command, now, 3000);
        } else
            send(d, FwDiscoverVerify, "target show", now, 3000);
        break;
    case FwDiscoverScanning:
        send(d, FwDiscoverAps, "wifi aps", now, 3000);
        break;
    case FwDiscoverAps:
        d->ap_count = d->rows;
        d->aps_valid = true;
        finish(d, FwDiscoverApResult);
        break;
    case FwDiscoverSet:
        send(d, FwDiscoverVerify, "target show", now, 3000);
        break;
    case FwDiscoverVerify:
        if(d->action == FwDiscoverSelect) {
            d->selected = d->pending;
            d->target_valid = true;
            finish(d, FwDiscoverTargetResult);
        } else
            send(d, FwDiscoverWatching, "clients watch 30", now, 35000);
        break;
    case FwDiscoverWatching:
        d->client_count = d->rows;
        d->clients_valid = true;
        d->watch_elapsed_ms = FW_CLIENT_WATCH_MS;
        finish(d, FwDiscoverClientResult);
        break;
    case FwDiscoverCancel:
        finish(d, d->cancelling_error ? FwDiscoverError : FwDiscoverCancelled);
        break;
    default:
        break;
    }
}
