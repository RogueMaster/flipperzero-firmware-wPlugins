#include "guard.h"
#include <string.h>

static const char* const names[AtkCount] =
    {"Deauth", "Evil twin", "Pineapple", "Fake hotspot", "Beacon spam", "WPA3 flood", "Pwnagotchi"};
static const char* const commands[AtkCount] = {
    "sniffdeauth",
    "sniffbeacon",
    "sniffpinescan",
    "sniffmultissid",
    "sniffbeacon",
    "sniffsae",
    "sniffpwn"};

const char* atk_name(AtkKind k) {
    return (unsigned)k < AtkCount ? names[k] : "?";
}

const char* atk_command(AtkKind k) {
    return (unsigned)k < AtkCount ? commands[k] : "";
}

static bool beacon_kind(AtkKind k) {
    return k == AtkTwin || k == AtkSpam;
}

int guard_plan(uint32_t mask, AtkKind* turns, int cap) {
    AtkKind others[AtkCount];
    int n_others = 0;
    for(int k = AtkTwin; k < AtkCount; k++) {
        if(!(mask & (1u << k))) continue;
        if(k == AtkSpam && (mask & (1u << AtkTwin))) continue; /* shares the twin turn */
        others[n_others++] = (AtkKind)k;
    }
    bool deauth = mask & (1u << AtkDeauth);
    int n = 0;
    if(n_others == 0) {
        if(deauth && n < cap) turns[n++] = AtkDeauth;
        return n;
    }
    for(int i = 0; i < n_others; i++) {
        if(deauth && n < cap) turns[n++] = AtkDeauth;
        if(n < cap) turns[n++] = others[i];
    }
    return n;
}

void guard_clear_state(Guard* g) {
    watch_reset(&g->deauth);
    memset(g->events, 0, sizeof(g->events));
    memset(g->last_alarm_ms, 0, sizeof(g->last_alarm_ms));
    memset(g->alarmed, 0, sizeof(g->alarmed));
    memset(&g->pending, 0, sizeof(g->pending));
    g->has_pending = false;
    memset(g->suspects, 0, sizeof(g->suspects));
    memset(g->suspect_count, 0, sizeof(g->suspect_count));
    g->name_count = 0;
    memset(g->new_names, 0, sizeof(g->new_names));
    g->new_sec = 0;
    g->beacon_ms = 0;
    memset(g->sae, 0, sizeof(g->sae));
    g->sae_bucket = 0;
}

void guard_init(Guard* g) {
    memset(g, 0, sizeof(*g));
    g->deauth_level = 10;
    g->sae_level = 20;
    g->spam_level = 25;
    guard_clear_state(g);
}

bool guard_is_trusted(const Guard* g, const uint8_t mac[6]) {
    for(int i = 0; i < g->trusted_count; i++)
        if(memcmp(g->trusted[i], mac, 6) == 0) return true;
    return false;
}

void guard_trust(Guard* g, const uint8_t mac[6]) {
    if(guard_is_trusted(g, mac) || g->trusted_count >= GUARD_TRUSTED) return;
    memcpy(g->trusted[g->trusted_count++], mac, 6);
}

static void guard_raise(Guard* g, const Alarm* a) {
    if(g->alarmed[a->kind] && (uint32_t)(a->at_ms - g->last_alarm_ms[a->kind]) < GUARD_COOLDOWN_MS)
        return;
    g->alarmed[a->kind] = true;
    g->last_alarm_ms[a->kind] = a->at_ms;
    g->pending = *a;
    g->has_pending = true;
}

static Suspect* suspect(Guard* g, AtkKind k, const uint8_t* mac, const char* name) {
    Suspect* list = g->suspects[k];
    for(int i = 0; i < g->suspect_count[k]; i++) {
        if(mac ? memcmp(list[i].mac, mac, 6) == 0 : strcmp(list[i].name, name) == 0)
            return &list[i];
    }
    if(g->suspect_count[k] >= GUARD_SUSPECTS) return NULL;
    Suspect* s = &list[g->suspect_count[k]++];
    memset(s, 0, sizeof(*s));
    if(mac) memcpy(s->mac, mac, 6);
    strncpy(s->name, name, MR_ESSID_MAX - 1);
    return s;
}

static uint32_t hash(const char* s) {
    uint32_t h = 2166136261u;
    while(*s)
        h = (h ^ (uint8_t)*s++) * 16777619u;
    return h;
}

static void spam_advance(Guard* g, uint32_t now_ms) {
    uint32_t sec = now_ms / 1000;
    uint32_t steps = sec - g->new_sec;
    if(steps >= SPAM_WINDOW_S)
        memset(g->new_names, 0, sizeof(g->new_names));
    else
        for(uint32_t i = 1; i <= steps; i++)
            g->new_names[(g->new_sec + i) % SPAM_WINDOW_S] = 0;
    g->new_sec = sec;
}

static void on_beacon(Guard* g, const MrBeacon* b, uint32_t now_ms) {
    /* evil twin: your name from an address you don't own */
    if(g->your_ssid[0] && strcmp(b->essid, g->your_ssid) == 0 && !guard_is_trusted(g, b->bssid)) {
        g->events[AtkTwin]++;
        Suspect* s = suspect(g, AtkTwin, b->bssid, b->essid);
        if(s) {
            s->ch = b->ch;
            s->rssi = b->rssi;
            s->seen_ms = now_ms;
        }
        Alarm a = {
            .kind = AtkTwin,
            .at_ms = now_ms,
            .has_mac = true,
            .ch = b->ch,
            .rssi = b->rssi,
            .amount = 1};
        memcpy(a.mac, b->bssid, 6);
        strncpy(a.name, b->essid, MR_ESSID_MAX - 1);
        guard_raise(g, &a);
    }

    /* beacon spam: names never heard before */
    if(!b->essid[0]) return;
    uint32_t h = hash(b->essid);
    for(int i = 0; i < g->name_count; i++)
        if(g->names[i] == h) return;
    if(g->name_count >= GUARD_NAMES) g->name_count = 0; /* full: start again */
    g->names[g->name_count++] = h;
    if(g->beacon_ms < SPAM_LEARN_MS) return;
    if(g->new_sec == 0) g->new_sec = now_ms / 1000;
    spam_advance(g, now_ms);
    uint16_t* bucket = &g->new_names[g->new_sec % SPAM_WINDOW_S];
    if(*bucket < UINT16_MAX) (*bucket)++;
    g->events[AtkSpam]++;
    uint32_t sum = 0;
    for(int i = 0; i < SPAM_WINDOW_S; i++)
        sum += g->new_names[i];
    if(sum >= g->spam_level) {
        Alarm a = {.kind = AtkSpam, .at_ms = now_ms, .ch = b->ch, .rssi = b->rssi, .amount = sum};
        memcpy(a.mac, b->bssid, 6);
        a.has_mac = true;
        strncpy(a.name, b->essid, MR_ESSID_MAX - 1);
        guard_raise(g, &a);
    }
}

static void sae_advance(Guard* g, uint32_t now_ms) {
    uint32_t t = now_ms / 100;
    uint32_t steps = t - g->sae_bucket;
    if(steps >= WATCH_BUCKETS)
        memset(g->sae, 0, sizeof(g->sae));
    else
        for(uint32_t i = 1; i <= steps; i++)
            g->sae[(g->sae_bucket + i) % WATCH_BUCKETS] = 0;
    g->sae_bucket = t;
}

uint32_t guard_sae_rate(Guard* g, uint32_t now_ms) {
    if(g->events[AtkSae] == 0) return 0;
    sae_advance(g, now_ms);
    uint32_t sum = 0;
    for(int i = 0; i < WATCH_BUCKETS; i++)
        sum += g->sae[i];
    return sum;
}

uint32_t guard_deauth_rate(Guard* g, uint32_t now_ms) {
    return g->deauth.total ? watch_rate(&g->deauth, now_ms) : 0;
}

void guard_line(Guard* g, AtkKind listening, const char* line, uint32_t now_ms) {
    if(listening == AtkDeauth) {
        MrDeauth d;
        if(!mr_parse_deauth(line, &d)) return;
        watch_add(&g->deauth, &d, now_ms);
        g->events[AtkDeauth]++;
        uint32_t rate = watch_rate(&g->deauth, now_ms);
        if(rate >= g->deauth_level) {
            Alarm a = {
                .kind = AtkDeauth,
                .at_ms = now_ms,
                .has_mac = true,
                .ch = d.ch,
                .rssi = d.rssi,
                .amount = rate};
            memcpy(a.mac, d.src, 6);
            guard_raise(g, &a);
        }
    } else if(beacon_kind(listening)) {
        MrBeacon b;
        if(mr_parse_beacon(line, &b)) on_beacon(g, &b, now_ms);
    } else if(listening == AtkPine || listening == AtkKarma) {
        MrSuspect m;
        if(!mr_parse_suspect(line, &m)) return;
        g->events[listening]++;
        Suspect* s = suspect(g, listening, m.mac, m.ssid);
        if(s) {
            s->ch = m.ch;
            s->rssi = m.rssi;
            s->ssids = m.ssids;
            s->seen_ms = now_ms;
            if(m.ssid[0]) strncpy(s->name, m.ssid, MR_ESSID_MAX - 1);
        }
        Alarm a = {
            .kind = listening, .at_ms = now_ms, .has_mac = true, .ch = m.ch, .rssi = m.rssi};
        a.amount = listening == AtkKarma ? (uint32_t)m.ssids : g->suspect_count[listening];
        memcpy(a.mac, m.mac, 6);
        strncpy(a.name, m.ssid, MR_ESSID_MAX - 1);
        guard_raise(g, &a);
    } else if(listening == AtkSae) {
        uint8_t src[6], dst[6];
        if(!mr_parse_sae(line, src, dst)) return;
        if(g->events[AtkSae] == 0) g->sae_bucket = now_ms / 100;
        g->events[AtkSae]++;
        sae_advance(g, now_ms);
        uint16_t* b = &g->sae[g->sae_bucket % WATCH_BUCKETS];
        if(*b < UINT16_MAX) (*b)++;
        memcpy(g->sae_ap, dst, 6);
        uint32_t rate = guard_sae_rate(g, now_ms);
        if(rate >= g->sae_level) {
            Alarm a = {.kind = AtkSae, .at_ms = now_ms, .has_mac = true, .amount = rate};
            memcpy(a.mac, dst, 6);
            guard_raise(g, &a);
        }
    } else if(listening == AtkPwn) {
        char name[MR_ESSID_MAX];
        int count;
        if(mr_parse_pwn_name(line, name)) {
            g->events[AtkPwn]++;
            Suspect* s = suspect(g, AtkPwn, NULL, name);
            if(s) s->seen_ms = now_ms;
            Alarm a = {.kind = AtkPwn, .at_ms = now_ms, .amount = g->suspect_count[AtkPwn]};
            strncpy(a.name, name, MR_ESSID_MAX - 1);
            guard_raise(g, &a);
        } else if(mr_parse_pwn_count(line, &count) && g->suspect_count[AtkPwn]) {
            /* belongs to the newest name heard */
            Suspect* newest = &g->suspects[AtkPwn][0];
            for(int i = 1; i < g->suspect_count[AtkPwn]; i++)
                if(g->suspects[AtkPwn][i].seen_ms >= newest->seen_ms)
                    newest = &g->suspects[AtkPwn][i];
            newest->ssids = count;
        }
    }
}

void guard_tick(Guard* g, AtkKind listening, uint32_t elapsed_ms, uint32_t now_ms) {
    (void)now_ms;
    if(beacon_kind(listening) && g->beacon_ms < SPAM_LEARN_MS) g->beacon_ms += elapsed_ms;
}

bool guard_take_alarm(Guard* g, Alarm* out) {
    if(!g->has_pending) return false;
    *out = g->pending;
    g->has_pending = false;
    return true;
}
