/* The driver packs (src/drivers/packs/): a meter is decoded by one pack only,
 * the one wmbus_pack_of names for its manufacturer. So that pack must find the
 * same driver as the whole registry would, for every (M, V, T).
 *
 * That each .fal has all the source files it needs is checked by
 * scripts/check_packs.py. */

#include "../src/drivers/engine/driver.h"
#include "../src/drivers/packs/packs.h"
#include "../src/protocol/wmbus_manuf.h"

#include <stdio.h>
#include <string.h>

enum {
    MISC,
    TECHEM,
    QUNDIS,
    DIEHL,
    APATOR,
    KAMSTRUP,
    BMETERS
};
_Static_assert(
    MISC == (int)WmbusPackMisc && TECHEM == (int)WmbusPackTechem &&
        QUNDIS == (int)WmbusPackQundis && DIEHL == (int)WmbusPackDiehl &&
        APATOR == (int)WmbusPackApator && KAMSTRUP == (int)WmbusPackKamstrup &&
        BMETERS == (int)WmbusPackBmeters && WmbusPack_Count == 7,
    "the names of registry_list.h in the order of WmbusPackId");

#define DRV(p, d)     extern const WmbusDriver d;
#define DRV2(p, q, d) extern const WmbusDriver d;
#include "../src/drivers/packs/registry_list.h"
#undef DRV
#undef DRV2

static const struct {
    const WmbusDriver* d;
    unsigned packs;
} k_list[] = {
#define DRV(p, d)     {&d, 1u << p},
#define DRV2(p, q, d) {&d, 1u << p | 1u << q},
#include "../src/drivers/packs/registry_list.h"
#undef DRV
#undef DRV2
};
#define COUNT (sizeof(k_list) / sizeof(k_list[0]))

/* driver.c wants one. */
const WmbusDriver* const wmbus_engine_registry[] = {NULL};
const size_t wmbus_engine_registry_len = 0;

static int failures = 0;

/* The first driver for the triple among those of `packs`. */
static const WmbusDriver* find(const char* code, unsigned v, unsigned med, unsigned packs) {
    for(size_t i = 0; i < COUNT; i++) {
        if(!(k_list[i].packs & packs)) continue;
        for(const WmbusMVT* m = k_list[i].d->mvt; m->manuf[0]; m++)
            if(!memcmp(m->manuf, code, 3) && (m->version == 0xFF || m->version == v) &&
               (m->medium == 0xFF || m->medium == med))
                return k_list[i].d;
    }
    return NULL;
}

int main(void) {
    size_t makes = 0;
    unsigned used = 0;
    for(size_t i = 0; i < COUNT; i++) {
        unsigned needed = 0;
        for(const WmbusMVT* m = k_list[i].d->mvt; m->manuf[0]; m++) {
            char code[4] = {m->manuf[0], m->manuf[1], m->manuf[2], 0};
            uint16_t manuf = 0;
            wmbus_manuf_encode(code, &manuf);
            const unsigned pack = 1u << wmbus_pack_of(manuf);
            needed |= pack;
            used |= pack;
            if(m != k_list[i].d->mvt && !memcmp(m->manuf, m[-1].manuf, 3)) continue;
            makes++;
            for(unsigned vt = 0; vt < 0x10000; vt++) {
                const WmbusDriver* want = find(code, vt >> 8, vt & 0xFF, ~0u);
                const WmbusDriver* got = find(code, vt >> 8, vt & 0xFF, pack);
                if(want == got) continue;
                printf(
                    "FAIL %s,%02X,%02X: the pack \"%s\" finds %s, the registry %s\n",
                    code,
                    vt >> 8,
                    vt & 0xFF,
                    wmbus_pack_name(wmbus_pack_of(manuf)),
                    got ? got->title : "nothing",
                    want ? want->title : "nothing");
                failures++;
                break;
            }
        }
        if(k_list[i].packs != needed) {
            printf(
                "FAIL %s: in the packs %02X of registry_list.h, its manufacturers are in %02X\n",
                k_list[i].d->title,
                k_list[i].packs,
                needed);
            failures++;
        }
    }
    if(used != (1u << WmbusPack_Count) - 1) {
        printf("FAIL a pack without a driver: %02X\n", used);
        failures++;
    }
    /* A code nobody knows. */
    if(wmbus_pack_of(0x7FFF) != WmbusPackMisc) {
        printf("FAIL an unknown manufacturer is not in misc\n");
        failures++;
    }
    printf(
        "%s test_packs: %zu drivers, %zu manufacturers of drivers, %d failed\n",
        failures ? "FAIL" : "ok  ",
        COUNT,
        makes,
        failures);
    return failures ? 1 : 0;
}
