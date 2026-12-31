#include "classic_card.h"

/* The transport card of Kazan (Russia).
 *
 * Based on Metrodroid (GPLv3+), Copyright 2018 Google, and for the tickets on the parser of
 * Momentum (GPLv3+), Copyright 2023 Leptoptilos. */

#define KAZAN_KEY_1 0xE954024EE754
#define KAZAN_KEY_2 0x2058EAEE8446

typedef enum {
    KazanTrips,
    KazanDays,
    KazanPurse,
    KazanUnlimited,
} KazanKind;

static const struct {
    uint8_t type;
    KazanKind kind;
    const char* name;
} kazan_tickets[] = {
    {0x00, KazanUnlimited, "None"},
    {0x01, KazanTrips, "Token"},
    {0x0F, KazanTrips, "Metro only"},
    {0x51, KazanDays, "Social, adult"},
    {0x53, KazanPurse, "Purse"},
    {0x60, KazanUnlimited, "Unlimited"},
    {0x67, KazanDays, "Tram+trolleybus, 1 month"},
    {0x6D, KazanTrips, "Tram, 60 min, 10 trips"},
};

static DateTime kazan_get_time(const uint8_t* bytes, bool time) {
    return (DateTime){
        .year = 2000 + bytes[0],
        .month = bytes[1],
        .day = bytes[2],
        .hour = time ? bytes[3] : 0,
        .minute = time ? bytes[4] : 0,
    };
}

static bool kazan_show(View* view, const MfClassicData* data) {
    const uint8_t* ticket = classic_get_block(data, 8, 0);
    const uint8_t* trip = classic_get_block(data, 8, 2);
    const uint8_t* counter = classic_get_block(data, 9, 0);
    if(!ticket) return false;
    if(!classic_has_key(data, 8, KAZAN_KEY_1) && !classic_has_key(data, 8, KAZAN_KEY_2)) {
        return false;
    }

    uint8_t page = metroflip_card_view_add_page(view, "Overview");
    size_t uid_len;
    const uint8_t* uid = mf_classic_get_uid(data, &uid_len);
    card_add(view, page, "Number", "%010lu", (uint32_t)bit_lib_bytes_to_num_le(uid, 4));

    uint8_t type = ticket[6];
    KazanKind kind = KazanTrips;
    const char* name = NULL;
    for(size_t i = 0; i < COUNT_OF(kazan_tickets); i++) {
        if(kazan_tickets[i].type != type) continue;
        kind = kazan_tickets[i].kind;
        name = kazan_tickets[i].name;
    }
    if(name) {
        card_add(view, page, "Ticket", "%s", name);
    } else {
        card_add(view, page, "Ticket", "0x%02X", type);
    }

    if(counter) {
        uint32_t left = bit_lib_bytes_to_num_le(counter, 4);
        if(kind == KazanPurse) {
            card_add_money(view, page, "Balance", " RUB", left * 100);
        } else if(kind == KazanTrips) {
            card_add(view, page, "Trips Left", "%lu", left);
        } else if(kind == KazanDays) {
            card_add(view, page, "Days", "%lu", left);
        }
    }
    classic_add_time(view, page, "Valid From", kazan_get_time(&ticket[7], false), false);
    classic_add_time(view, page, "Valid To", kazan_get_time(&ticket[10], false), false);
    if(trip) classic_add_time(view, page, "Last Trip", kazan_get_time(&trip[1], true), true);
    return true;
}

const ClassicCard kazan_card = {.title = "Kazan", .show = kazan_show};
