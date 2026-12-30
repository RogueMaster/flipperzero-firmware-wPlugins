/* Which driver pack a manufacturer is in: see packs.h. */

#include "packs.h"
#include "../../protocol/wmbus_manuf.h"

#include <string.h>

/* The codes one after the other, 3 letters each. */
static const struct {
    const char* name;
    const char* codes;
} k_packs[WmbusPack_Count] = {
    [WmbusPackMisc] = {"misc", ""},
    [WmbusPackTechem] = {"techem", "TCH"},
    [WmbusPackQundis] = {"qundis", "QDSLSEBRAIST"},
    [WmbusPackDiehl] = {"diehl", "DMEHYDSAP"},
    [WmbusPackApator] = {"apator", "APAAPTDEVEGMNESIMTAMT"},
    [WmbusPackKamstrup] = {"kamstrup", "KAMKAW"},
    /* BMeters, Zenner and Engelmann */
    [WmbusPackBmeters] = {"bmeters", "BMPBMTZRIZENZRMEFEEFNDWZ"},
};

WmbusPackId wmbus_pack_of(uint16_t manuf) {
    char code[4];
    wmbus_manuf_decode(manuf, code);
    for(int p = 0; p < WmbusPack_Count; p++)
        for(const char* c = k_packs[p].codes; *c; c += 3)
            if(!memcmp(c, code, 3)) return (WmbusPackId)p;
    return WmbusPackMisc;
}

const char* wmbus_pack_name(WmbusPackId id) {
    return k_packs[id].name;
}
