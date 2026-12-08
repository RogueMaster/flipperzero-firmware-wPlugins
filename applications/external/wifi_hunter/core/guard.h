/* Attack watch for seven kinds of WiFi attack. Pure C: the app feeds it parsed
 * Marauder lines and the clock; it says which kind is under way and keeps the
 * suspects so the app can lead you to them.
 *
 * Marauder sniffs one thing at a time, so kinds that need different commands
 * take turns (guard_plan). Evil twin and beacon spam share one command. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "marauder.h"
#include "watch.h"

typedef enum {
    AtkDeauth,
    AtkTwin, /* a copy of your WiFi: your name from an address you don't own */
    AtkPine, /* WiFi Pineapple (Marauder's pinescan) */
    AtkKarma, /* one radio offering many network names (multissid) */
    AtkSpam, /* beacon spam: a burst of names never seen before */
    AtkSae, /* WPA3 (SAE commit) flood */
    AtkPwn, /* Pwnagotchi */
    AtkCount,
} AtkKind;

const char* atk_name(AtkKind k); /* "Deauth", "Evil twin", ... */
const char* atk_command(AtkKind k); /* Marauder command that hears it */

/* Turn order for the kinds in `mask` (bit per AtkKind). Kinds sharing a
 * command share a turn. With deauth and other turns, deauth gets every other
 * turn. Writes up to `cap` kinds (the turn's lead kind) and returns how many. */
int guard_plan(uint32_t mask, AtkKind* turns, int cap);

#define GUARD_SUSPECTS    8
#define GUARD_TRUSTED     4
#define GUARD_NAMES       192
#define GUARD_COOLDOWN_MS 30000
#define SPAM_WINDOW_S     10
#define SPAM_LEARN_MS     8000

typedef struct {
    uint8_t mac[6];
    int ch;
    int rssi;
    int ssids; /* karma: names offered */
    char name[MR_ESSID_MAX];
    uint32_t seen_ms;
} Suspect;

typedef struct {
    AtkKind kind;
    uint32_t at_ms;
    uint8_t mac[6]; /* who to hunt (deauth: the attacked network) */
    bool has_mac;
    int ch;
    int rssi;
    uint32_t amount; /* frames/s, new names, suspects ... */
    char name[MR_ESSID_MAX];
} Alarm;

typedef struct {
    /* settings */
    char your_ssid[MR_ESSID_MAX];
    uint8_t trusted[GUARD_TRUSTED][6];
    uint8_t trusted_count;
    uint32_t deauth_level; /* frames per second */
    uint32_t sae_level;
    uint32_t spam_level; /* new names in SPAM_WINDOW_S */

    /* state */
    Watch deauth;
    uint32_t events[AtkCount]; /* lines that counted toward each kind */
    uint32_t last_alarm_ms[AtkCount];
    bool alarmed[AtkCount]; /* raised at least once */
    Alarm pending; /* newest alarm not yet taken by the app */
    bool has_pending;

    Suspect suspects[AtkCount][GUARD_SUSPECTS];
    uint8_t suspect_count[AtkCount];

    /* beacon spam: hashes of names heard, and new names per second */
    uint32_t names[GUARD_NAMES];
    uint16_t name_count;
    uint16_t new_names[SPAM_WINDOW_S];
    uint32_t new_sec;
    uint32_t beacon_ms; /* time spent listening to beacons (learning) */

    /* SAE commits per second */
    uint16_t sae[WATCH_BUCKETS];
    uint32_t sae_bucket;
    uint8_t sae_ap[6];
} Guard;

void guard_init(Guard* g);
void guard_clear_state(Guard* g); /* keep settings, forget what was heard */
bool guard_is_trusted(const Guard* g, const uint8_t mac[6]);
void guard_trust(Guard* g, const uint8_t mac[6]);

/* Feed one line heard while kind `listening` had the board. */
void guard_line(Guard* g, AtkKind listening, const char* line, uint32_t now_ms);
/* Call regularly with the kind that has the board (counts learning time). */
void guard_tick(Guard* g, AtkKind listening, uint32_t elapsed_ms, uint32_t now_ms);

/* Takes the newest alarm, if any. */
bool guard_take_alarm(Guard* g, Alarm* out);
uint32_t guard_deauth_rate(Guard* g, uint32_t now_ms);
uint32_t guard_sae_rate(Guard* g, uint32_t now_ms);
