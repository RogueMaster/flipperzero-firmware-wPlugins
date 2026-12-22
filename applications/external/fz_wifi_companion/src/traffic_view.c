#include "traffic_view.h"
#include <stdio.h>
#include <string.h>

static const char* validation_label(FwValidationState state) {
    switch(state) {
    case FwValidationMissingSsid:
        return "Need captured SSID";
    case FwValidationAmbiguousSsid:
        return "Conflicting SSIDs";
    case FwValidationKeyLimit:
        return "Too many key frames";
    case FwValidationNoPair:
        return "No usable WPA2 pair";
    case FwValidationAmbiguousNonce:
        return "Conflicting nonces";
    case FwValidationAmbiguousProfile:
        return "Conflicting profiles";
    case FwValidationPair:
        return "Handshake structure: valid";
    default:
        return "Not checked yet";
    }
}
FwMenuOperation fw_traffic_menu_operation(const FwTraffic* t) {
    /* A terminal request can clear the controller while its result page is still
     * open. Any inactive result remains dismissible with Done or Back. */
    if(!fw_traffic_active(t)) return FwMenuComplete;
    return t->cancelled || t->failed || t->finishing ? FwMenuStopping : FwMenuActive;
}
void fw_traffic_view(const FwTraffic* t, const char* filename, uint32_t now, FwMenuView* v) {
    memset(v, 0, sizeof(*v));
    v->highlight = -1;
    FwMenu menu = {.page = FwMenuTrafficRun, .operation = fw_traffic_menu_operation(t)};
    fw_menu_buttons(&menu, NULL, v);
    if(t->phase == FwTrafficIdle) {
        strcpy(v->title, "Result cleared");
        strcpy(v->lines[0], "See Terminal/SD status");
        return;
    }
    v->eapol_visible = true;
    v->eapol_mask = (uint8_t)fw_traffic_mask(t);
    if(t->phase != FwTrafficError) fw_menu_filename(v, 0, filename);
    if(t->phase == FwTrafficRunning) {
        snprintf(
            v->title,
            sizeof(v->title),
            "%s %u/%u",
            t->deauth ? "Deauth" : "Passive",
            t->attempt,
            t->deauth ? 3 : 1);
        if(t->cancelled || t->failed || t->finishing)
            strcpy(v->lines[3], "Stopping / saving...");
        else {
            v->progress_visible = true;
            bool started = t->start_seen && t->recorder && t->recorder->info.id;
            if(started && t->seconds) {
                uint64_t duration = (uint64_t)t->seconds * 1000;
                uint32_t elapsed = now - t->captured_at;
                v->progress_percent = elapsed >= duration ? 100 :
                                                            (uint8_t)(100ull * elapsed / duration);
            }
            /* This bar measures the current capture window, not handshake validity.
             * Keep row 2 free: the renderer places it between M1-M4 and status. */
            if(!started)
                strcpy(v->lines[3], "Starting capture...");
            else if(t->result.state == FwValidationPair || fw_traffic_mask(t) == 15)
                snprintf(
                    v->lines[3], sizeof(v->lines[3]), "%s", validation_label(t->result.state));
            else if(t->eapol.count) {
                const uint8_t* mac = t->eapol.stations[t->observed_client].mac;
                snprintf(
                    v->lines[3],
                    sizeof(v->lines[3]),
                    "%02X:%02X:%02X:%02X:%02X:%02X",
                    mac[0],
                    mac[1],
                    mac[2],
                    mac[3],
                    mac[4],
                    mac[5]);
            }
            if(!v->lines[3][0]) strcpy(v->lines[3], t->deauth ? t->client : "Awaiting EAPOL");
        }
    } else if(t->phase == FwTrafficCooldown) {
        snprintf(v->title, sizeof(v->title), "Retry %u/3", t->attempt + 1);
        int32_t wait = (int32_t)(t->retry_at - now);
        v->progress_visible = !t->cancelled && !t->failed;
        uint32_t remaining = wait > 0 ? (uint32_t)wait : 0;
        if(remaining > FW_TRAFFIC_RETRY_MS) remaining = FW_TRAFFIC_RETRY_MS;
        v->progress_percent =
            (uint8_t)(100u * (FW_TRAFFIC_RETRY_MS - remaining) / FW_TRAFFIC_RETRY_MS);
        snprintf(v->lines[3], sizeof(v->lines[3]), "%s", validation_label(t->result.state));
    } else if(t->phase == FwTrafficError) {
        strcpy(v->title, "Traffic failed");
        snprintf(v->lines[0], sizeof(v->lines[0]), "%.21s", t->reason);
        if(strlen(t->reason) > 21)
            snprintf(v->lines[2], sizeof(v->lines[2]), "%.21s", t->reason + 21);
        if(strlen(t->reason) > 42)
            snprintf(v->lines[3], sizeof(v->lines[3]), "%.21s", t->reason + 42);
    } else {
        strcpy(
            v->title,
            t->phase == FwTrafficCancelled      ? "Traffic stopped" :
            t->result.state == FwValidationPair ? "WPA2 pair found" :
            v->eapol_mask == 15                 ? "Pair check failed" :
                                                  "EAPOL incomplete");
        snprintf(v->lines[2], sizeof(v->lines[2]), "%u PCAP saved", t->saved);
        snprintf(v->lines[3], sizeof(v->lines[3]), "%s", validation_label(t->result.state));
    }
}
