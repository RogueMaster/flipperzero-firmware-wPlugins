#include "pwn_state.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PwnState* pwn_state_alloc(void) {
    PwnState* state = malloc(sizeof(PwnState));
    furi_check(state != NULL);
    memset(state, 0, sizeof(PwnState));

    state->mutex = furi_mutex_alloc(FuriMutexTypeRecursive);
    state->mood = PwnMoodUnknown;
    state->mode = PwnModeIdle;
    strncpy(state->face, "(?_?)", sizeof(state->face) - 1);
    state->channel = 1;
    state->rssi = -100;
    state->last_rx_tick = furi_get_tick();
    strncpy(state->attack_target, "-", sizeof(state->attack_target) - 1);
    return state;
}

void pwn_state_free(PwnState* state) {
    furi_check(state != NULL);
    furi_mutex_free(state->mutex);
    free(state);
}

void pwn_state_lock(PwnState* state) {
    furi_check(state != NULL);
    furi_mutex_acquire(state->mutex, FuriWaitForever);
}

void pwn_state_unlock(PwnState* state) {
    furi_check(state != NULL);
    furi_mutex_release(state->mutex);
}

void pwn_state_add_log(PwnState* state, const char* fmt, ...) {
    furi_check(state != NULL);
    furi_mutex_acquire(state->mutex, FuriWaitForever);

    va_list args;
    va_start(args, fmt);
    vsnprintf(state->log[state->log_head], PWN_LOG_LINE_LEN, fmt, args);
    va_end(args);

    state->log_head = (state->log_head + 1) % PWN_LOG_DEPTH;
    if(state->log_count < PWN_LOG_DEPTH) {
        state->log_count++;
    }

    furi_mutex_release(state->mutex);
}

static PwnApEntry* find_ap(PwnState* state, const char* bssid) {
    for(uint8_t i = 0; i < state->ap_count; i++) {
        if(strcmp(state->aps[i].bssid, bssid) == 0) {
            return &state->aps[i];
        }
    }
    return NULL;
}

void pwn_state_update_ap(
    PwnState* state,
    const char* bssid,
    const char* ssid,
    uint8_t ch,
    int8_t rssi,
    const char* sec,
    uint8_t clients) {
    PwnApEntry* ap = find_ap(state, bssid);
    if(ap == NULL) {
        if(state->ap_count >= PWN_AP_MAX) {
            // Evict oldest (lowest last_seen_tick)
            uint8_t oldest = 0;
            for(uint8_t i = 1; i < state->ap_count; i++) {
                if(state->aps[i].last_seen_tick < state->aps[oldest].last_seen_tick) {
                    oldest = i;
                }
            }
            ap = &state->aps[oldest];
        } else {
            ap = &state->aps[state->ap_count++];
        }
        memset(ap, 0, sizeof(PwnApEntry));
        strncpy(ap->bssid, bssid, sizeof(ap->bssid) - 1);
    }

    if(ssid && ssid[0] != '\0') {
        strncpy(ap->ssid, ssid, sizeof(ap->ssid) - 1);
        ap->ssid[sizeof(ap->ssid) - 1] = '\0';
    }
    ap->channel = ch;
    ap->rssi = rssi;
    if(sec) {
        strncpy(ap->security, sec, sizeof(ap->security) - 1);
        ap->security[sizeof(ap->security) - 1] = '\0';
    }
    ap->clients = clients;
    ap->last_seen_tick = furi_get_tick();
}

void pwn_state_age_aps(PwnState* state, uint32_t now_tick, uint32_t timeout_ms) {
    uint8_t write = 0;
    for(uint8_t read = 0; read < state->ap_count; read++) {
        if(now_tick - state->aps[read].last_seen_tick <= timeout_ms) {
            if(write != read) {
                state->aps[write] = state->aps[read];
            }
            write++;
        }
    }
    state->ap_count = write;
}

void pwn_state_clear_aps(PwnState* state) {
    state->ap_count = 0;
}

uint8_t pwn_state_sort_aps_by_rssi(PwnState* state) {
    // Insertion sort, strongest RSSI first (e.g. -40 before -80).
    for(uint8_t i = 1; i < state->ap_count; i++) {
        PwnApEntry key = state->aps[i];
        int8_t j = (int8_t)i - 1;
        while(j >= 0 && state->aps[j].rssi < key.rssi) {
            state->aps[j + 1] = state->aps[j];
            j--;
        }
        state->aps[j + 1] = key;
    }
    return state->ap_count;
}

void pwn_state_mark_captured(PwnState* state, const char* bssid) {
    PwnApEntry* ap = find_ap(state, bssid);
    if(ap) {
        ap->captured = true;
    }
}

void pwn_state_mark_hs(PwnState* state, const char* bssid) {
    PwnApEntry* ap = find_ap(state, bssid);
    if(ap) {
        ap->captured = true;
        ap->has_hs = true;
    }
}

void pwn_state_mark_pmkid(PwnState* state, const char* bssid) {
    PwnApEntry* ap = find_ap(state, bssid);
    if(ap) {
        ap->captured = true;
        ap->has_pmkid = true;
    }
}

void pwn_state_remove_ap(PwnState* state, const char* bssid) {
    for(uint8_t i = 0; i < state->ap_count; i++) {
        if(strcmp(state->aps[i].bssid, bssid) == 0) {
            // Shift down
            for(uint8_t j = i; j + 1 < state->ap_count; j++) {
                state->aps[j] = state->aps[j + 1];
            }
            state->ap_count--;
            return;
        }
    }
}

const char* pwn_mood_name(PwnMood mood) {
    switch(mood) {
    case PwnMoodBored:
        return "bored";
    case PwnMoodLonely:
        return "lonely";
    case PwnMoodHappy:
        return "happy";
    case PwnMoodExcited:
        return "excited";
    case PwnMoodAngry:
        return "angry";
    case PwnMoodSleeping:
        return "sleeping";
    case PwnMoodUnknown:
    default:
        return "unknown";
    }
}

const char* pwn_mood_face(PwnMood mood) {
    switch(mood) {
    case PwnMoodBored:
        return "(-_-)";
    case PwnMoodLonely:
        return "(o_o)";
    case PwnMoodHappy:
        return "(^_^)";
    case PwnMoodExcited:
        return "(>_<)";
    case PwnMoodAngry:
        return "(>:[)";
    case PwnMoodSleeping:
        return "(-.-)";
    case PwnMoodUnknown:
    default:
        return "(?_?)";
    }
}

const char* pwn_mode_name(PwnMode mode) {
    switch(mode) {
    case PwnModeIdle:
        return "IDLE";
    case PwnModeAutoPassive:
        return "AUTO-P";
    case PwnModeAutoActive:
        return "AUTO-A";
    case PwnModeManualAttack:
        return "ATTACK";
    default:
        return "?";
    }
}
