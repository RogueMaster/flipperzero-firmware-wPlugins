/* Diehl Metering family — Hydrus, Sharky, Aerius gas, etc.
 *
 * All drivers in this file ride on the generic OMS DIF/VIF walker.
 * IZAR (PRIOS-scrambled payloads) has its own decoder in izar.c.
 *
 * Sources of the (M,V,T) triples below:
 *   wmbusmeters/drivers/src/{hydrus,sharky,sharky774,
 *                            aerius,dme173,dme_07}.xmq
 */

#include "../../engine/driver.h"
#include "../../../protocol/wmbus_app_layer.h"

#include <stdio.h>

/* ---- Diehl Hydrus (water) ---- */

/* HYDRUS 2.0 error word, record 04 FD 17: one flag per bit, E = current,
 * A = continuous (kept 3 days), H = historical (kept 15 months). From the
 * mask table of the Diehl "HYDRUS 2.0 Domestic, FW 1.1.1" product
 * specification, p. 37 (link and a display check of H05 = 0x00080000 in
 * wmbusmeters issue #2204). 0: bit not in the table. */
#define E(n) (n)
#define A(n) (0x40 | (n))
#define H(n) (0x80 | (n))
static const uint8_t k_hydrus_flag[] = {
    A(1),  A(4),  A(2),  A(5),  A(11), A(6),  A(17), A(22), /* bits 0..7   */
    A(14), A(13), E(11), E(7),  E(12), E(14), E(13), E(0), /* bits 8..15  */
    E(18), E(9),  H(4),  H(5),  H(11), H(6),  H(17), 0, /* bits 16..23 */
    H(12), H(22), H(14), H(13), /* bits 24..27 */
};

/* The same flags in the TPL status byte: the meter reports one of them at a
 * time, as a code over the whole byte except bit 2 (low battery), so bits
 * 7..5 mean nothing without bits 4, 3, 1 and 0. Same specification, p. 25;
 * only the codes that use bits 7..5. (E99, printed there as 0x20, has the
 * bit columns of 0x02; 0x20 is H04.) */
static const struct {
    uint8_t status, flag;
} k_hydrus_status[] = {
    {0x20, H(4)},  {0x2B, A(4)},  {0x33, A(22)}, {0x40, H(11)}, {0x4B, A(2)},  {0x50, E(11)},
    {0x53, A(11)}, {0x60, H(6)},  {0x6B, A(6)},  {0x70, E(7)},  {0x80, H(5)},  {0x88, E(12)},
    {0x93, A(5)},  {0xA0, H(17)}, {0xA8, E(18)}, {0xB3, A(17)}, {0xC0, H(13)}, {0xD0, E(13)},
    {0xD3, A(13)}, {0xE0, H(14)}, {0xF0, E(14)}, {0xF3, A(14)},
};
#undef E
#undef A
#undef H

/* The meters these two tables fit: version 0x76 (the specification) and
 * 0x61, whose status 0x80 and error word matched the H05 on the display
 * (issue #2204); the hydrus.xmq telegram with status 0xC0 has H13 in its error
 * word too. 0x75 and 0x63 rest on one meter each, whose status and error word
 * agree: 0x40 = H11 with H11, H06, H17 (issue #1035), and 0xE0 = H14 with H12,
 * H14, H13 (PR #2192). */
static bool is_hydrus2(uint8_t version, uint8_t medium) {
    return (version == 0x76 || version == 0x61 || version == 0x75 || version == 0x63) &&
           medium == 0x07;
}

/* HYDRUS 1.3 (version 0x70, "Generation-ID 70") has another table: Diehl
 * "HYDRUS 1.3" product specification, p. 34. The high nibble is one code, for
 * one or two errors (E) or alarms (A); bit 3 (error C1) and bit 2 (alarm A9,
 * battery) keep their standard meaning beside it. Its error word is not
 * described there. Public: status 0x30, issue #488. */
static const char* hydrus13_flag(uint8_t status) {
    switch(status >> 4) {
    case 0x1:
        return "E1/E4 temp/sonic"; /* temperature out of range, ultrasonic */
    case 0x3:
        return "E7 air in pipe";
    case 0x7:
        return "A4 sensor fault"; /* ultrasonic or temperature measuring */
    case 0x9:
        return "A3/A5 idle/leak"; /* no usage, leakage */
    case 0xB:
        return "A1 backflow";
    case 0xD:
        return "A6 below 3 C";
    case 0xF:
        return "A7 air in pipe";
    default:
        return NULL;
    }
}

static const char* hydrus_flag_name(uint8_t number) {
    switch(number) {
    case 0:
        return "comm limit";
    case 1:
        return "checksum";
    case 2:
        return "temp sensor";
    case 4:
        return "flow sensor";
    case 5:
        return "leakage";
    case 6:
        return "backflow";
    case 7:
        return "air in pipe";
    case 9:
        return "low battery";
    case 11:
        return "undersized";
    case 12:
        return "no usage";
    case 13:
        return "high temp";
    case 14:
        return "freeze risk";
    case 17:
        return "fallback";
    case 18:
        return "log access";
    case 22:
        return "interference";
    default:
        return "";
    }
}

/* "H05 leakage": the code as on the meter's display, and its name. */
static int hydrus_flag_str(uint8_t f, char* out, size_t cap) {
    return snprintf(
        out,
        cap,
        "%c%02u %s",
        (f & 0x80) ? 'H' :
        (f & 0x40) ? 'A' :
                     'E',
        (unsigned)(f & 0x3F),
        hydrus_flag_name(f & 0x3F));
}

static const char* hydrus_status(
    uint8_t version,
    uint8_t medium,
    const WmbusStatusFlag* flag,
    char* out,
    size_t cap) {
    const uint8_t status = flag->status;
    /* The codes are in bits 7..5. Bit 4 alone may be one too; beside them it is
     * part of theirs. */
    if(!(flag->part & 0xE0) && (flag->part != 0x10 || (status & 0xE0))) return NULL;
    if(version == 0x70) {
        const char* f = hydrus13_flag(status);
        if(f) snprintf(out, cap, "%s", f);
        return f ? "Status" : NULL;
    }
    if(!is_hydrus2(version, medium)) return NULL;
    for(size_t i = 0; i < sizeof(k_hydrus_status) / sizeof(k_hydrus_status[0]); i++) {
        if(k_hydrus_status[i].status != (status & ~0x04)) continue;
        uint8_t f = k_hydrus_status[i].flag;
        hydrus_flag_str(f, out, cap);
        /* Short: "H04 flow sensor" must fit beside it and the scrollbar. */
        return (f & 0x80) ? "Past" : "Status";
    }
    return NULL;
}

/* The flags of the current 4-byte error word. */
static void hydrus_flags_cb(const WmbusRecord* r, void* ctx) {
    if(r->hdr_len == 3 && r->hdr[0] == 0x04 && r->hdr[1] == 0xFD && r->hdr[2] == 0x17 &&
       r->raw_len == 4)
        *(uint32_t*)ctx = (uint32_t)r->raw[0] | ((uint32_t)r->raw[1] << 8) |
                          ((uint32_t)r->raw[2] << 16) | ((uint32_t)r->raw[3] << 24);
}

static size_t hydrus_notes(
    uint8_t version,
    uint8_t medium,
    const uint8_t* rec,
    size_t len,
    char* out,
    size_t cap) {
    out[0] = 0;
    if(!is_hydrus2(version, medium)) return 0;
    uint32_t flags = 0;
    wmbus_app_parse(rec, len, hydrus_flags_cb, &flags);

    size_t pos = 0;
    for(unsigned bit = 0; bit < sizeof(k_hydrus_flag); bit++) {
        uint8_t f = k_hydrus_flag[bit];
        if(!f || !(flags & (1UL << bit))) continue;
        char flag[20];
        hydrus_flag_str(f, flag, sizeof(flag));
        int n =
            snprintf(out + pos, cap - pos, "%s  %s\n", (f & 0x80) ? "PastError" : "Error", flag);
        if(n < 0 || (size_t)n >= cap - pos) {
            out[pos] = 0; /* whole rows only */
            break;
        }
        pos += (size_t)n;
    }
    return pos;
}

static const WmbusMVT k_mvt_hydrus[] = {
    {"DME", 0x70, 0x06},
    {"DME", 0x70, 0x07},
    {"DME", 0x70, 0x16},
    {"DME", 0x76, 0x07},
    {"DME", 0x61, 0x07},
    {"DME", 0x75, 0x07},
    {"HYD", 0x24, 0x07},
    {"HYD", 0x8B, 0x06},
    {"HYD", 0x8B, 0x07},
    /* HYD,85,07 and HYD,86,07 are IZAR (PRIOS), see izar.c. */
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_diehl_hydrus = {
    .title = "Diehl Hydrus water",
    .mvt = k_mvt_hydrus,
    .fn = &(const WmbusDriverFns){.notes = hydrus_notes, .status = hydrus_status},
};

/* ---- Diehl Sharky (heat / cooling) ---- */
static const WmbusMVT k_mvt_sharky[] = {
    {"DME", 0x40, 0x04},
    {"DME", 0x41, 0x04},
    {"DME", 0x41, 0x0C},
    {"DME", 0x41, 0x0D},
    {"HYD", 0x20, 0x04},
    {"SAP", 0x01, 0x04},
    {"DME", 0x40, 0x0C},
    {"HYD", 0x2F, 0x04},
    {"HYD", 0x53, 0x04},
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_diehl_sharky = {
    .title = "Diehl Sharky heat",
    .mvt = k_mvt_sharky,
};

/* ---- Diehl Aerius gas ---- */
static const WmbusMVT k_mvt_aerius[] = {{"DME", 0x30, 0x03}, {{0}, 0, 0}};
const WmbusDriver wmbus_drv_diehl_aerius = {
    .title = "Diehl Aerius gas",
    .mvt = k_mvt_aerius,
};

/* ---- Generic Diehl water (DME 173, dme_07) ---- */
static const WmbusMVT k_mvt_diehl_water[] = {
    {"DME", 0x63, 0x07},
    {"DME", 0x7B, 0x07},
    {"SAP", 0x00, 0x07},
    /* (SAP,0x15,0x07) is now in izar.c — that line of meters speaks
     * PRIOS, not raw OMS. */
    {{0}, 0, 0}};
const WmbusDriver wmbus_drv_diehl_water = {
    .title = "Diehl water",
    .mvt = k_mvt_diehl_water, /* 0x63 */
    .fn = &(const WmbusDriverFns){.notes = hydrus_notes, .status = hydrus_status},
};

/* IZAR (Diehl/Sappel/Hydrometer water meters with PRIOS scrambling) lives
 * in its own file `izar.c` because the LFSR decoder is non-trivial — see
 * the file header comment there for the protocol port. */
