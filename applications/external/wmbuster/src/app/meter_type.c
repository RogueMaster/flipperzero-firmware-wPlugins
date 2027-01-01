#include "meter_type.h"

#include "water_history.h"
#include "../protocol/wmbus_manuf.h"

#include <stddef.h>
#include <string.h>

/* Meters that send the type of a radio converter (0x37) and often name no
 * other. By the rows of their drivers (src/drivers/europe/), which are not in
 * memory while the list is shown. */
static WmbusTypeFilter converter_type(uint16_t manuf, uint8_t version) {
    static const struct {
        char code[4];
        uint8_t version, type;
    } k[] = {
        {"ELR", 0x11, WmbusTypeWater},
        {"ELR", 0x12, WmbusTypeWater},
        {"QDS", 0x23, WmbusTypeHeat},
        {"QDS", 0x3C, WmbusTypeHeat},
        {"QDS", 0x3E, WmbusTypeHeat},
        {"QDS", 0x3F, WmbusTypeHeat},
        {"QDS", 0x46, WmbusTypeHeat},
        {"QDS", 0x47, WmbusTypeHeat},
        {"QDS", 0x48, WmbusTypeHeat},
        {"LSE", 0x23, WmbusTypeHeat},
        {"LSE", 0x3E, WmbusTypeHeat},
        {"LSE", 0x46, WmbusTypeHeat},
        {"LSE", 0x47, WmbusTypeHeat},
        {"LSE", 0x48, WmbusTypeHeat},
        {"DEV", 0x02, WmbusTypeElectricity},
        {"ESY", 0x30, WmbusTypeElectricity},
        {"IOM", 0x01, WmbusTypeElectricity},
        {"XEE", 0x02, WmbusTypeElectricity},
    };
    char code[4];
    wmbus_manuf_decode(manuf, code);
    for(size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if(k[i].version == version && !memcmp(k[i].code, code, 3))
            return (WmbusTypeFilter)k[i].type;
    return WmbusTypeOther;
}

WmbusTypeFilter meter_type_of(uint16_t manuf, uint8_t version, uint8_t medium) {
    /* First, as some water meters send the type of another group. */
    if(water_history_is_water(manuf, version, medium)) return WmbusTypeWater;
    switch(medium) { /* names: wmbus_medium.c */
    case 0x04:
    case 0x05:
    case 0x0A:
    case 0x0B:
    case 0x0C:
    case 0x0D:
    case 0x43:
    case 0xC3: /* Techem */
        return WmbusTypeHeat;
    case 0x08:
    case 0x80: /* Techem */
        return WmbusTypeHca;
    case 0x02:
    case 0x20:
        return WmbusTypeElectricity;
    case 0x03:
        return WmbusTypeGas;
    case 0x37:
        return converter_type(manuf, version);
    default:
        return WmbusTypeOther;
    }
}

bool meter_type_shows(WmbusTypeFilter filter, const WmbusMeter* m) {
    return filter == WmbusTypeAll ||
           filter == meter_type_of(m->manuf, m->version, meter_shown_medium(m));
}
