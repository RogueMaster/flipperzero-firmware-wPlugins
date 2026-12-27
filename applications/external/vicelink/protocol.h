#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    char mode;
    uint8_t hero, hp, stars, engine;
    uint16_t speed;
    uint16_t metres;
    uint8_t bond, tier, temper, group, partner;
    uint32_t receipt;
    int16_t amount;
    uint8_t sequence, result;
    uint16_t commands;
    bool phone, new_context;
    bool driving, menu;
} Frame;

enum {
    Heal = 1,
    Armour,
    ClearWanted,
    Repair,
    Refuel,
    ShieldOn,
    ShieldOff,
    Noon,
    Midnight,
    ClearSky,
    Rain,
    Sunrise,
    Waypoint,
    FavoriteCar,
    CommandCount
};
enum {
    Checked = 1,
    Sent,
    Blocked,
    Unknown,
    NoArmour,
    UnsafeGround,
    LostPin,
    Waiting,
    NeedLive,
    NeedCar,
    Unavailable
};
static bool can_run(const Frame* f, unsigned id) {
    return id && id < CommandCount && f->mode == 'L' && f->hero && !f->menu &&
           (f->commands & (1u << (id - 1))) && ((id != Repair && id != Refuel) || f->driving);
}

#define WIRE_SIZE 20
#define WIRE_TEXT (WIRE_SIZE * 2)

static uint8_t checksum(const uint8_t* data) {
    uint8_t crc = 0;
    for(unsigned i = 0; i < WIRE_SIZE - 1; ++i) {
        crc ^= data[i];
        for(unsigned j = 0; j < 8; ++j)
            crc = (uint8_t)((crc << 1) ^ ((crc & 128) ? 7 : 0));
    }
    return crc;
}
static bool unhex(const char* s, uint8_t* data) {
    if(!s || strlen(s) != WIRE_TEXT) return false;
    for(unsigned i = 0; i < WIRE_TEXT; ++i) {
        unsigned n = (uint8_t)s[i];
        if(n >= '0' && n <= '9')
            n -= '0';
        else if(n >= 'A' && n <= 'F')
            n -= 'A' - 10;
        else
            return false;
        if(i & 1)
            data[i / 2] |= n;
        else
            data[i / 2] = (uint8_t)(n << 4);
    }
    return true;
}
static void hex_reply(const uint8_t* data, char* s) {
    const char digits[] = "0123456789ABCDEF";
    for(unsigned i = 0; i < WIRE_SIZE; ++i) {
        *s++ = digits[data[i] >> 4];
        *s++ = digits[data[i] & 15];
    }
    *s = 0;
}
static bool decode_frame(const uint8_t* packet, Frame* out) {
    if(packet[0] != 4 || checksum(packet) != packet[19]) return false;
    Frame f = {0};
    f.sequence = packet[1];
    f.commands = packet[17] | ((packet[18] & 15u) << 8);
    f.new_context = (packet[18] & 128u) != 0;
    f.result = (packet[18] >> 4) & 7;
    if(f.result > LostPin || (packet[2] != 'L' && (f.result || f.commands || f.new_context)))
        return false;
    f.mode = (char)packet[2];
    if(f.mode != 'W' && f.mode != 'L' && f.mode != 'D') return false;
    uint32_t bits, social;
    memcpy(&bits, packet + 3, 4);
    memcpy(&social, packet + 7, 4);
    memcpy(&f.receipt, packet + 11, 4);
    memcpy(&f.amount, packet + 15, 2);
    if(f.mode == 'L' && !f.receipt && packet[16] == 0xA8 && packet[15] >= 1 && packet[15] <= 3) {
        f.commands |= (uint16_t)packet[15] << 12;
        f.amount = 0;
    }
    if((!f.receipt != !f.amount) || (f.receipt && f.mode != 'L') || f.amount < -200 ||
       f.amount > 200 || f.amount % 2)
        return false;
    if(f.mode == 'W' ? (bits | social) != 0 : !(bits & (1u << 30))) return false;
    f.hero = bits & 3;
    f.hp = (bits >> 2) & 127;
    f.stars = (bits >> 9) & 7;
    f.driving = (bits & 4096) != 0;
    f.speed = (bits >> 13) & 1023;
    f.engine = (bits >> 23) & 127;
    f.menu = (bits >> 31) != 0;
    f.bond = social & 127;
    f.tier = (social >> 7) & 3;
    f.temper = (social >> 9) & 3;
    f.group = (social >> 11) & 3;
    f.phone = (social & 8192) != 0;
    f.partner = (social >> 14) & 3;
    f.metres = social >> 16;
    if(f.group == 3 || f.partner == 3 || (f.bond > 100 && f.bond != 127)) return false;
    if(f.hero == 3 || (f.hp > 100 && f.hp != 127) || (f.engine > 100 && f.engine != 127))
        return false;
    *out = f;
    return true;
}
