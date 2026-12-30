/* Host-side regression test for Diehl IZAR / PRIOS routing and decoding.
 *
 * Every frame goes through `wmbus_link_parse` (which re-reads the Diehl
 * A field) and the registry lookup in `wmbus_engine_decode_ctx`, so a
 * transposed (M, V, T) row or a missing address transform fails here.
 *
 * Telegrams are the public wmbusmeters reference telegrams from
 * `drivers/src/izarv2.xmq` (upstream `mvt = MFCT,VER,TYPE`) and
 * `drivers/src/apatorna1.xmq`, plus synthetic frames with zeroed IDs.
 * Expected IDs and totals are the upstream `json` values.
 * Build with `make -C tests test_izar`. */

#include "../src/drivers/engine/driver.h"
#include "../src/protocol/wmbus_link.h"

#include <stdio.h>
#include <string.h>

extern const WmbusDriver wmbus_drv_diehl_izar;
extern const WmbusDriver wmbus_drv_apator_na1;
extern const WmbusDriver wmbus_drv_diehl_hydrus;
extern const WmbusDriver wmbus_drv_diehl_sharky;
extern const WmbusDriver wmbus_drv_diehl_aerius;
extern const WmbusDriver wmbus_drv_diehl_water;
extern const WmbusDriver wmbus_drv_sappel;
extern const WmbusDriver wmbus_drv_hydrometer;

/* Same relative order as src/drivers/engine/registry.c. */
const WmbusDriver* const wmbus_engine_registry[] = {
    &wmbus_drv_diehl_izar,
    &wmbus_drv_apator_na1,
    &wmbus_drv_diehl_hydrus,
    &wmbus_drv_diehl_sharky,
    &wmbus_drv_diehl_aerius,
    &wmbus_drv_diehl_water,
    &wmbus_drv_sappel,
    &wmbus_drv_hydrometer,
};
const size_t wmbus_engine_registry_len =
    sizeof(wmbus_engine_registry) / sizeof(wmbus_engine_registry[0]);

static int hex2nyb(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static size_t hex2bin(const char* s, uint8_t* out, size_t cap) {
    size_t n = 0;
    while(*s && n < cap) {
        if(*s == ' ' || *s == '|' || *s == '_') {
            s++;
            continue;
        }
        int hi = hex2nyb(*s++);
        if(hi < 0) break;
        int lo = hex2nyb(*s++);
        if(lo < 0) break;
        out[n++] = (uint8_t)((hi << 4) | lo);
    }
    return n;
}

/* Parse `hex`, check the A field as read (id, version, medium), decode
 * it through the registry and check that `want` (if set) is present. */
static int
    run(const char* name,
        const char* hex,
        uint32_t id,
        uint8_t version,
        uint8_t medium,
        const char* const* want) {
    uint8_t fr[300];
    size_t flen = hex2bin(hex, fr, sizeof(fr));
    WmbusLinkFrame link;
    if(!wmbus_link_parse(fr, flen, &link)) {
        printf("FAIL %s: link parse failed\n", name);
        return 1;
    }
    int fail = 0;
    if(link.id != id || link.version != version || link.medium != medium) {
        printf(
            "FAIL %s: read ID=%08X V=%02X T=%02X, want ID=%08X V=%02X T=%02X\n",
            name,
            (unsigned)link.id,
            link.version,
            link.medium,
            (unsigned)id,
            version,
            medium);
        fail = 1;
    }
    WmbusDecodeCtx ctx;
    wmbus_engine_ctx_init(&ctx, &link, link.ci, link.apdu, link.apdu_len);
    char out[1024] = {0};
    wmbus_engine_decode_ctx(&ctx, out, sizeof(out));
    for(; want && *want; want++) {
        if(!strstr(out, *want)) {
            printf("FAIL %s: missing '%s'\n", name, *want);
            fail = 1;
        }
    }
    printf("%s %s\n", fail ? "FAIL" : "ok  ", name);
    if(fail) printf("%s\n", out);
    return fail;
}

int main(void) {
    int fails = 0;

    /* SAP PRIOS (CI 0xA2): the A field is read as V 0x00, T 0x07 and the
     * ID is unchanged. Prefix C19UA is upstream's `prefix`. */
    fails +=
        run("izar SAP,00,07",
            "1944304C72242421D401A2_013D4013DD8B46A4999C1293E582CC",
            0x21242472,
            0x00,
            0x07,
            (const char* const[]){"Diehl IZAR water\n", "Total 3.488 m3", "Prefix C19UA", NULL});

    /* DME PRIOS: Ver and Type are sent before the ID (DME,78,07). */
    fails +=
        run("izar DME,78,07 long",
            "2944A511780729662366A20118001378D3B3DB8CEDD77731F25832AAF3DA8CADF9774EA673172E8C61F2",
            0x66236629,
            0x78,
            0x07,
            (const char* const[]){
                "Diehl IZAR water\n", "Total 16.760 m3", "Prev mon 11.840 m3", NULL});

    fails +=
        run("izar DME,78,07 CI A1",
            "1944A511780779194820A1_21170013355F8EDB2D03C6912B1E37",
            0x20481979,
            0x78,
            0x07,
            (const char* const[]){"Diehl IZAR water\n", "Total 4.366 m3", NULL});

    fails +=
        run("izar SAP CI A3",
            "1944304c9c5824210c04a363140013716577ec59e8663ab0d31c",
            0x2124589C,
            0x00,
            0x07,
            (const char* const[]){"Diehl IZAR water\n", "Total 38.944 m3", "Prefix H19CA", NULL});

    fails +=
        run("izar SAP second key",
            "1944304CDEFFE420CC01A2_63120013258F907B0AFF12529AC33B",
            0x20E4FFDE,
            0x00,
            0x07,
            (const char* const[]){"Diehl IZAR water\n", "Total 159.832 m3", "Prefix C15SA", NULL});

    /* HYD PRIOS (HYD,86,07). */
    fails +=
        run("izar HYD,86,07",
            "19442423860775035048A251520015BEB6B2E1ED623A18FC74A5",
            0x48500375,
            0x86,
            0x07,
            (const char* const[]){"Diehl IZAR water\n", "Total 521.602 m3", NULL});

    /* Corrupted frames (SAP,00,07 frame above, one byte changed): the
     * first decoded byte must be the 0x4B marker, so a flipped first
     * encrypted byte or a flipped seed byte (here the CI, A2 -> A1) may
     * not be shown as a reading.
     *
     * The marker cannot cover every seed byte, as in upstream: apdu[0]
     * (general alarm and period) sits in seed bits 23..16, which reach
     * the keystream only from the second byte on. The marker still
     * matches while the totals and the date after it come out wrong. Bits
     * 7..4 of apdu[1] behave the same from the third byte on. The body
     * has no checksum and no field with a value that a genuine meter is
     * bound to send (a total may run backwards, a date may be unset), so
     * no further check is made. On air such a change is caught by the
     * link CRC: apdu[0] is in a 16-byte Format A block, where the CRC
     * detects any error of up to 5 bits. These frames enter after the CRC
     * has been removed. */
    fails +=
        run("izar corrupted marker rejected",
            "1944304C72242421D401A2_013D4013DE8B46A4999C1293E582CC",
            0x21242472,
            0x00,
            0x07,
            (const char* const[]){"PRIOS key unknown", NULL});
    fails +=
        run("izar corrupted seed byte rejected",
            "1944304C72242421D401A1_013D4013DD8B46A4999C1293E582CC",
            0x21242472,
            0x00,
            0x07,
            (const char* const[]){"PRIOS key unknown", NULL});

    /* Synthetic: a DME OMS frame (CI 0x7A, configuration word bit 12
     * clear) keeps its standard A field and reaches Hydrus. */
    fails +=
        run("DME OMS not re-read",
            "0E44A511"
            "00000000"
            "7007"
            "7A"
            "00000000",
            0x00000000,
            0x70,
            0x07,
            (const char* const[]){"Diehl Hydrus water\n", NULL});

    /* Synthetic: CI 0x7A with configuration word bit 12 set (AccessNo,
     * Status, then CW 0x1000 little-endian) is REAL_DATA upstream: Ver and
     * Type come first. */
    fails +=
        run("DME REAL_DATA re-read",
            "0E44A511"
            "7007"
            "00000000"
            "7A"
            "00000010",
            0x00000000,
            0x70,
            0x07,
            (const char* const[]){"Diehl Hydrus water\n", NULL});

    /* apatorna1.xmq: APA,14,07 (version 0x14, water). */
    fails +=
        run("apator na1 APA,14,07",
            "1C440106813591041407A0B000266A705474DDB80D9A0EB9AE2EF29D96",
            0x04913581,
            0x14,
            0x07,
            (const char* const[]){"Apator NA-1 water\n", NULL});

    printf("%s: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
