#include "pwn_protocol.h"
#include "pwn_base64.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define PARSE_BUF_SIZE 768

// Mutable key=value tokenizer. Modifies buffer in-place.
// Returns key (NUL-terminated), sets *val to value string.
// Updates *cursor to next token, or NULL.
static char* next_kv(char** cursor, char** val) {
    char* p = *cursor;
    if(!p) return NULL;

    // Skip spaces
    while(*p == ' ')
        p++;
    if(*p == '\0') {
        *cursor = NULL;
        return NULL;
    }

    char* key = p;
    // Find '='
    while(*p && *p != '=' && *p != ' ')
        p++;
    if(*p != '=') {
        // No '=', skip this token
        while(*p && *p != ' ')
            p++;
        if(*p == ' ') {
            *p = '\0';
            p++;
        }
        *cursor = p;
        return next_kv(cursor, val);
    }

    *p = '\0'; // NUL-terminate key
    char* value = p + 1;
    char* q = value;
    while(*q && *q != ' ')
        q++;
    if(*q == ' ') {
        *q = '\0';
        *cursor = q + 1;
    } else {
        *cursor = NULL;
    }
    *val = value;
    return key;
}

static PwnMood mood_from_string(const char* value) {
    if(strcmp(value, "bored") == 0) return PwnMoodBored;
    if(strcmp(value, "lonely") == 0) return PwnMoodLonely;
    if(strcmp(value, "happy") == 0) return PwnMoodHappy;
    if(strcmp(value, "excited") == 0) return PwnMoodExcited;
    if(strcmp(value, "angry") == 0) return PwnMoodAngry;
    if(strcmp(value, "sleeping") == 0) return PwnMoodSleeping;
    return PwnMoodUnknown;
}

static PwnMode mode_from_string(const char* value) {
    if(strcmp(value, "idle") == 0) return PwnModeIdle;
    if(strcmp(value, "auto_passive") == 0) return PwnModeAutoPassive;
    if(strcmp(value, "auto_active") == 0) return PwnModeAutoActive;
    if(strcmp(value, "manual_attack") == 0) return PwnModeManualAttack;
    return PwnModeIdle;
}

static void decode_ssid(const char* b64, char* out, size_t out_size) {
    if(!b64 || b64[0] == '\0') {
        out[0] = '\0';
        return;
    }
    uint8_t tmp[64];
    size_t len = pwn_base64_decode(b64, strlen(b64), tmp, sizeof(tmp));
    if(len == 0 || len >= out_size) {
        out[0] = '\0';
        return;
    }
    memcpy(out, tmp, len);
    out[len] = '\0';
}

static void apply_status(PwnState* state, char* args) {
    char* cursor = args;
    char* val;
    char* key;
    while((key = next_kv(&cursor, &val)) != NULL) {
        if(strcmp(key, "ch") == 0) {
            state->channel = (uint8_t)atoi(val);
        } else if(strcmp(key, "scan") == 0) {
            state->scanning = atoi(val) != 0;
        } else if(strcmp(key, "mode") == 0) {
            state->mode = mode_from_string(val);
        } else if(strcmp(key, "strict") == 0) {
            state->strict_mode = atoi(val) != 0;
        } else if(strcmp(key, "armed") == 0) {
            state->armed = atoi(val) != 0;
        } else if(strcmp(key, "arm_ttl") == 0) {
            state->arm_ttl = (uint16_t)atoi(val);
            if(state->arm_ttl == 0 && state->armed) {
                state->armed = false;
                pwn_state_add_log(state, "arm expired");
            }
        } else if(strcmp(key, "target") == 0) {
            strncpy(state->attack_target, val, sizeof(state->attack_target) - 1);
            state->attack_target[sizeof(state->attack_target) - 1] = '\0';
        } else if(strcmp(key, "hs") == 0) {
            state->handshakes = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "pmkid") == 0) {
            state->pmkids = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "deauths") == 0) {
            state->deauths = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "dropped") == 0) {
            state->dropped = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "oversize") == 0) {
            state->oversize = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "txq") == 0) {
            state->txq = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "data") == 0) {
            state->data_frames = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "eapol") == 0) {
            const uint32_t value = (uint32_t)strtoul(val, NULL, 10);
            if(value > state->eapol_frames) {
                pwn_state_add_log(state, "EAPOL seen %lu", (unsigned long)value);
            }
            state->eapol_frames = value;
        } else if(strcmp(key, "rssi") == 0) {
            state->rssi = (int16_t)atoi(val);
        } else if(strcmp(key, "mood") == 0) {
            state->mood = mood_from_string(val);
            strncpy(state->face, pwn_mood_face(state->mood), sizeof(state->face) - 1);
            state->face[sizeof(state->face) - 1] = '\0';
        } else if(strcmp(key, "bl") == 0) {
            state->bl_count_esp = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "fw") == 0) {
            if(!state->link_ok) {
                pwn_state_add_log(state, "fw %.*s", 20, val);
            }
        }
    }
}

static void apply_ap(PwnState* state, char* args) {
    char bssid[18] = {0};
    char ssid_b64[64] = {0};
    uint8_t ch = 0;
    int8_t rssi = -100;
    char sec[12] = {0};
    uint8_t clients = 0;

    char* cursor = args;
    char* val;
    char* key;
    while((key = next_kv(&cursor, &val)) != NULL) {
        if(strcmp(key, "bssid") == 0) {
            strncpy(bssid, val, sizeof(bssid) - 1);
        } else if(strcmp(key, "ssid") == 0) {
            strncpy(ssid_b64, val, sizeof(ssid_b64) - 1);
        } else if(strcmp(key, "ch") == 0) {
            ch = (uint8_t)atoi(val);
        } else if(strcmp(key, "rssi") == 0) {
            rssi = (int8_t)atoi(val);
        } else if(strcmp(key, "sec") == 0) {
            strncpy(sec, val, sizeof(sec) - 1);
        } else if(strcmp(key, "clients") == 0) {
            clients = (uint8_t)atoi(val);
        }
    }

    if(bssid[0] != '\0') {
        char ssid_dec[33] = {0};
        decode_ssid(ssid_b64, ssid_dec, sizeof(ssid_dec));
        if(ssid_dec[0] == '\0') {
            strncpy(ssid_dec, "<hidden>", sizeof(ssid_dec) - 1);
        }
        pwn_state_update_ap(state, bssid, ssid_dec, ch, rssi, sec, clients);
    }
}

static void apply_frame(PwnState* state, PwnPcap* pcap, char* args) {
    uint32_t ts_ms = 0;
    uint8_t ch = 1;
    int8_t rssi = -100;
    uint16_t len = 0;
    const char* data_ptr = NULL;

    char* cursor = args;
    char* val;
    char* key;
    while((key = next_kv(&cursor, &val)) != NULL) {
        if(strcmp(key, "ts") == 0) {
            ts_ms = (uint32_t)strtoul(val, NULL, 10);
        } else if(strcmp(key, "ch") == 0) {
            ch = (uint8_t)atoi(val);
        } else if(strcmp(key, "rssi") == 0) {
            rssi = (int8_t)atoi(val);
        } else if(strcmp(key, "len") == 0) {
            len = (uint16_t)atoi(val);
        } else if(strcmp(key, "data") == 0) {
            data_ptr = val;
        }
    }

    if(data_ptr && len > 0 && len <= PWN_PCAP_FRAME_MAX && pcap) {
        uint8_t decoded[PWN_PCAP_FRAME_MAX];
        size_t decoded_len =
            pwn_base64_decode(data_ptr, strlen(data_ptr), decoded, sizeof(decoded));
        if(decoded_len == len) {
            pwn_pcap_enqueue(pcap, ts_ms, ch, rssi, decoded, (uint16_t)decoded_len);
        } else {
            state->dropped++;
        }
    }
}

static void apply_hs(PwnState* state, char* args) {
    char bssid[18] = {0};

    char* cursor = args;
    char* val;
    char* key;
    while((key = next_kv(&cursor, &val)) != NULL) {
        if(strcmp(key, "bssid") == 0) {
            strncpy(bssid, val, sizeof(bssid) - 1);
        }
    }

    if(bssid[0] != '\0') {
        pwn_state_mark_hs(state, bssid);
    }
    pwn_state_add_log(state, "HS %s", bssid);
}

static void apply_pmkid(PwnState* state, char* args) {
    char bssid[18] = {0};

    char* cursor = args;
    char* val;
    char* key;
    while((key = next_kv(&cursor, &val)) != NULL) {
        if(strcmp(key, "bssid") == 0) {
            strncpy(bssid, val, sizeof(bssid) - 1);
        }
    }

    if(bssid[0] != '\0') {
        pwn_state_mark_pmkid(state, bssid);
    }
    pwn_state_add_log(state, "PMKID %s", bssid);
}

static void apply_attack(PwnState* state, char* args) {
    char bssid[18] = {0};
    char state_str[8] = {0};

    char* cursor = args;
    char* val;
    char* key;
    while((key = next_kv(&cursor, &val)) != NULL) {
        if(strcmp(key, "state") == 0) {
            strncpy(state_str, val, sizeof(state_str) - 1);
        } else if(strcmp(key, "bssid") == 0) {
            strncpy(bssid, val, sizeof(bssid) - 1);
        }
    }

    if(strcmp(state_str, "on") == 0) {
        // Mode is owned by STATUS (auto_active vs manual_attack).
        if(bssid[0] != '\0') {
            strncpy(state->attack_target, bssid, sizeof(state->attack_target) - 1);
            state->attack_target[sizeof(state->attack_target) - 1] = '\0';
        }
        pwn_state_add_log(state, "attack on %s", bssid);
    } else {
        strncpy(state->attack_target, "-", sizeof(state->attack_target) - 1);
        state->attack_target[sizeof(state->attack_target) - 1] = '\0';
        pwn_state_add_log(state, "attack off");
    }
}

void pwn_protocol_handle_line(PwnState* state, PwnPcap* pcap, const char* line) {
    if(state == NULL || line == NULL) return;

    char buffer[PARSE_BUF_SIZE];
    strncpy(buffer, line, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';

    char* args = strchr(buffer, ' ');
    if(args != NULL) {
        *args = '\0';
        args++;
    } else {
        args = (char*)"";
    }

    const char* verb = buffer;

    pwn_state_lock(state);
    state->link_ok = true;
    state->last_rx_tick = furi_get_tick();

    if(strcmp(verb, "STATUS") == 0) {
        apply_status(state, args);
    } else if(strcmp(verb, "RDY") == 0) {
        pwn_state_add_log(state, "link up");
    } else if(strcmp(verb, "PONG") == 0) {
        pwn_state_add_log(state, "pong");
    } else if(strcmp(verb, "AP") == 0) {
        apply_ap(state, args);
    } else if(strcmp(verb, "FRAME") == 0) {
        apply_frame(state, pcap, args);
    } else if(strcmp(verb, "HS") == 0) {
        apply_hs(state, args);
    } else if(strcmp(verb, "PMKID") == 0) {
        apply_pmkid(state, args);
    } else if(strcmp(verb, "ATTACK") == 0) {
        apply_attack(state, args);
    } else if(strcmp(verb, "BL") == 0) {
        // BL item=... from ESP - informational
        pwn_state_add_log(state, "BL sync");
    } else if(strcmp(verb, "RSP") == 0) {
        pwn_state_add_log(state, "OK %.*s", 50, args);
    } else if(strcmp(verb, "ERR") == 0) {
        pwn_state_add_log(state, "ERR %.*s", 50, args);
    } else if(strcmp(verb, "LOG") == 0) {
        pwn_state_add_log(state, "ESP %.*s", 50, args);
    } else {
        // Unknown verb - ignore (forward compatibility)
    }

    pwn_state_unlock(state);
}
