#include "tpms_proto.h"
#include "tpms_bits.h"

#include <string.h>

/* Schrader MRXGG4: 17-bit NRZ sync 0x1D55A already matched start pulse + 000 + nibble 0x3.
 * Remaining 120 chips Manchester-decode (01->0, 10->1) to 60 bits; prepend 0xF for CRC8. */
bool tpms_decode_schrader_gg4(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t dec[8] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, dec, 60) < 60) return false;
    tpms_bits_invert_partial(dec, 60);

    uint8_t b[8] = {0};
    b[0] = 0xF0;
    uint16_t pos = 4;
    for(uint16_t i = 0; i < 60; i++) {
        tpms_bit_append(b, &pos, tpms_bit_at(dec, i));
    }

    if(tpms_crc8(b, 7, 0x07, 0xF0) != b[7]) return false;

    frame->id = ((uint32_t)(b[1] & 0x0F) << 24) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 8) |
                b[4];
    frame->bit_count = 64;
    frame->pressure_kpa_x100 = (int32_t)b[5] * 250;
    frame->temperature_c = (int16_t)b[6] - 50;
    frame->flags = (uint16_t)(((b[0] & 0x0F) << 4) | (b[1] >> 4));
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 8);
    frame->raw_len = 8;
    return true;
}

static bool tpms_all_zeros_range(const uint8_t* bits, uint16_t start, uint16_t count) {
    for(uint16_t i = 0; i < count; i++) {
        if(tpms_bit_at(bits, (uint16_t)(start + i)) != 0) return false;
    }
    return true;
}

/* Schrader EG53MA4: burst-tail decoder on Manchester stream (~40 zeros + 80 payload bits). */
bool tpms_decode_schrader_eg53ma4(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 92) return false;

    /* Try exact burst end and end-1 (in case of a single trailing glitch bit). */
    for(uint8_t trim = 0; trim <= 1; trim++) {
        if(nbits < (uint16_t)(92 + trim)) continue;
        const uint16_t start = (uint16_t)(nbits - 80 - trim);
        if(!tpms_all_zeros_range(bits, (uint16_t)(start - 12), 12)) continue;

        uint8_t b[10] = {0};
        tpms_bits_extract(bits, start, 80, b);
        if(!b[1] && !b[2] && !b[4] && !b[5] && !b[7] && !b[8]) continue;
        if((tpms_add_bytes(b, 9) & 0xFF) != b[9]) continue;

        const int32_t temp_f = b[8];
        const int32_t temp_c_num = (temp_f - 32) * 5;
        const int16_t temp_c = (int16_t)((temp_c_num >= 0 ? temp_c_num + 4 : temp_c_num - 4) / 9);

        frame->id = ((uint32_t)b[4] << 16) | ((uint32_t)b[5] << 8) | b[6];
        frame->bit_count = 80;
        frame->pressure_kpa_x100 = (int32_t)b[7] * 250;
        frame->temperature_c = temp_c;
        frame->flags = b[3];
        frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
        memcpy(frame->raw, b, 10);
        frame->raw_len = 10;
        return true;
    }
    return false;
}

/* Schrader SMD3MA4 (Subaru) / NIS315G3 (Nissan/Infiniti 3039 share identical wire format;
 * SMD3MA4 uses 0.2 PSI/step, NIS315G3 uses 0.25 PSI/step). */
bool tpms_decode_schrader_smd3ma4(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[5] = {0};
    if(tpms_manchester_decode(bits, 0, nbits, b, 38) < 38) return false;
    tpms_bits_invert_partial(b, 38);

    /* Bit 0 is the fixed leading 1-bit from the preamble tail. */
    if((b[0] & 0x80) == 0) return false;
    if(!b[0] && !b[1] && !b[2] && !b[3]) return false;

    uint32_t sum = 0;
    for(uint8_t i = 0; i < 5; i++) {
        sum += ((b[i] >> 0) & 3U) + ((b[i] >> 2) & 3U) + ((b[i] >> 4) & 3U) + ((b[i] >> 6) & 3U);
    }
    if((sum & 3U) != 1U) return false;

    const uint8_t flags = (b[0] & 0x70) >> 4;
    const uint32_t id = ((uint32_t)(b[0] & 0x0F) << 20) | ((uint32_t)b[1] << 12) |
                        ((uint32_t)b[2] << 4) | (b[3] >> 4);
    const uint8_t pressure = (uint8_t)(((b[3] & 0x0F) << 4) | (b[4] >> 4));

    frame->id = id;
    frame->bit_count = 38;
    frame->pressure_kpa_x100 = tpms_kpa_from_psi_x100((int32_t)pressure * 20);
    frame->flags = flags;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 5);
    frame->raw_len = 5;
    return true;
}

bool tpms_decode_schrader_mrxbc5a4(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 45) return false;
    const uint8_t* b = bits;

    const uint32_t id = ((uint32_t)(b[0] & 0x1F) << 19) | ((uint32_t)b[1] << 11) |
                        ((uint32_t)b[2] << 3) | (b[3] >> 5);
    if(id == 0 || id == 0xFFFFFF) return false;

    uint8_t even_ones = 0;
    uint8_t ones = 0;
    for(uint8_t i = 3; i < 38; i++) {
        if(tpms_bit_at(b, i)) {
            ones++;
            if(((i - 3) & 1) == 0) even_ones++;
        }
    }
    const uint8_t expected = (uint8_t)((even_ones + 2U * ones - 1U) & 0x03U);
    const uint8_t actual = (b[4] >> 2) & 0x03;
    if(expected != actual) return false;

    const uint16_t pressure_kpa = (uint16_t)(((uint16_t)(b[3] & 0x1F) << 4) | (b[4] >> 4));
    const int16_t temp_raw = (int16_t)(((b[4] & 0x03) << 5) | (b[5] >> 3));
    const int16_t temp_c = temp_raw - 50;
    if(pressure_kpa > 450 || temp_c < -40 || temp_c > 85) return false;

    frame->id = id;
    frame->bit_count = 45;
    frame->pressure_kpa_x100 = (int32_t)pressure_kpa * 100;
    frame->temperature_c = temp_c;
    frame->flags = b[0] >> 5;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 6);
    frame->raw_len = 6;
    return true;
}

bool tpms_decode_schrader_motorcycle(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 56) return false;
    const uint8_t* b = bits;
    if(tpms_crc8(b, 7, 0x07, 0xE0) != 0) return false;

    const uint32_t id = ((uint32_t)(b[0] & 0x03) << 22) | ((uint32_t)b[1] << 14) |
                        ((uint32_t)b[2] << 6) | (b[3] >> 2);
    const uint16_t pressure_raw = (uint16_t)(((uint16_t)(b[3] & 0x03) << 8) | b[4]);

    frame->id = id;
    frame->bit_count = 56;
    frame->pressure_kpa_x100 = (int32_t)pressure_raw * 50;
    frame->temperature_c = (int16_t)b[5] - 50;
    frame->flags = b[0] >> 2;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 7);
    frame->raw_len = 7;
    return true;
}

/* GM Aftermarket: burst-tail decoder on Manchester stream (48 zeros + 80 data + 0..2 trailer). */
bool tpms_decode_gm(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 96) return false;

    static const uint8_t trims[3] = {2, 0, 1};
    for(uint8_t t = 0; t < 3; t++) {
        const uint8_t trim = trims[t];
        if(nbits < (uint16_t)(96 + trim)) continue;
        const uint16_t start = (uint16_t)(nbits - 80 - trim);
        if(start < 24) continue;
        if(!tpms_all_zeros_range(bits, (uint16_t)(start - 24), 24)) continue;

        uint8_t b[10] = {0};
        tpms_bits_extract(bits, start, 80, b);
        if(!b[0] && !b[1] && !b[4] && !b[5] && !b[7] && !b[8]) continue;
        if((tpms_add_bytes(b, 9) & 0xFF) != b[9]) continue;

        const uint16_t flags = (uint16_t)(((uint16_t)b[0] << 8) | b[1]);
        frame->id = ((uint32_t)b[3] << 24) | ((uint32_t)b[4] << 16) | ((uint32_t)b[5] << 8) | b[6];
        frame->bit_count = 80;
        frame->pressure_kpa_x100 = (int32_t)b[7] * 275;
        frame->temperature_c = (int16_t)b[8] - 60;
        frame->flags = flags;
        frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_BATTERY | TPMS_HAS_FLAGS;
        if((flags >> 5) & 1U) frame->have |= TPMS_BATTERY_LOW;
        memcpy(frame->raw, b, 10);
        frame->raw_len = 10;
        return true;
    }
    return false;
}

bool tpms_decode_gear_hive(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 72) return false;

    uint8_t p[9];
    p[0] = bits[0] ^ 0x94;
    for(uint8_t i = 1; i < 9; i++) {
        p[i] = bits[i] ^ bits[i - 1];
    }

    if((p[6] & 0x3C) != 0x20) return false;
    if((p[7] & 0x3F) != 0x35) return false;

    const uint8_t sensor_class = p[1] & 0x0F;
    const uint8_t base = (uint8_t)((80 + sensor_class * 64) & 0xFF);
    const uint8_t pressure_raw = (uint8_t)((p[5] - base) & 0xFF);
    const uint8_t temp_raw = (uint8_t)((p[7] >> 6) | ((p[6] & 0x03) << 2));

    frame->id = ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 8) | p[4];
    frame->bit_count = 72;
    frame->pressure_kpa_x100 = (int32_t)pressure_raw * 625;
    frame->temperature_c = (int16_t)temp_raw + 21;
    frame->flags = sensor_class;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, p, 9);
    frame->raw_len = 9;
    return true;
}

bool tpms_decode_tyreguard400(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 60) return false;

    /* Reconstruct the full 88-bit frame with 28-bit sync 0xFD5FD5F for CRC-8. */
    uint8_t b[11] = {0xFD, 0x5F, 0xD5, 0xF0, 0, 0, 0, 0, 0, 0, 0};
    uint16_t pos = 28;
    for(uint16_t i = 0; i < 60; i++) {
        tpms_bit_append(b, &pos, tpms_bit_at(bits, i));
    }

    if(tpms_crc8(b, 11, 0x31, 0xDD) != 0) return false;

    const uint8_t flags = b[9];
    const uint16_t pressure_kpa = (uint16_t)(b[7] | (((uint16_t)(flags & 0x70)) << 4));

    frame->id = ((uint32_t)(b[3] & 0x0F) << 24) | ((uint32_t)b[4] << 16) | ((uint32_t)b[5] << 8) |
                b[6];
    frame->bit_count = 60;
    frame->pressure_kpa_x100 = (int32_t)pressure_kpa * 100;
    frame->temperature_c = (int16_t)b[8] - 40;
    frame->flags = flags;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_FLAGS;
    memcpy(frame->raw, b, 11);
    frame->raw_len = 11;
    return true;
}

bool tpms_decode_smartire(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[6] = {0};
    uint16_t decoded = 0;
    tpms_diff_manchester_decode(bits, 0, nbits, b, 47, &decoded);
    if(decoded < 47) return false;

    /* Clear trailing bit 47 so noise/silence never corrupts CRC-7. */
    b[5] &= 0xFE;
    if(tpms_crc7(b, 6, 0x45, 0x6F) != 0) return false;

    const uint8_t type = (b[1] >> 6) & 0x03;
    const int32_t value = (int32_t)b[0] - 40;
    if(type != 0 && type != 1) return false;

    frame->id = ((uint32_t)(b[1] & 0x3F) << 16) | ((uint32_t)b[2] << 8) | b[3];
    frame->bit_count = 47;
    frame->flags = b[4] & 0x7F;
    frame->have = TPMS_HAS_FLAGS;
    if(type == 0) {
        frame->pressure_kpa_x100 = value * 250;
        frame->have |= TPMS_HAS_PRESSURE;
    } else {
        frame->temperature_c = (int16_t)value;
        frame->have |= TPMS_HAS_TEMP;
    }
    memcpy(frame->raw, b, 6);
    frame->raw_len = 6;
    return true;
}

/* EezTire E618 / Carchet / TST-507: burst-tail decoder on Manchester stream (0x0000 + 64b). */
bool tpms_decode_eezrv(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    if(nbits < 72) return false;

    for(uint8_t trim = 0; trim <= 1; trim++) {
        if(nbits < (uint16_t)(72 + trim)) continue;
        const uint16_t start = (uint16_t)(nbits - 64 - trim);
        if(start < 8) continue;
        if(!tpms_all_zeros_range(bits, (uint16_t)(start - 8), 8)) continue;

        uint8_t raw[8] = {0};
        tpms_bits_extract(bits, start, 64, raw);
        const uint8_t cc = raw[0];
        const uint8_t* b = &raw[1];

        uint32_t sum = tpms_add_bytes(b, 7);
        if(sum > 0xFF) sum |= 0x80;
        if((sum & 0xFF) != cc) continue;

        /* Reject SP372 / iMars T240 frames per rtl_433. */
        const uint8_t m0 = (uint8_t)~raw[0];
        const uint8_t m1 = (uint8_t)~raw[1];
        const uint8_t m7 = (uint8_t)~raw[7];
        if(m7 == m0 && (m0 & 0x0F) == (m1 & 0x0F)) continue;

        const uint8_t flags1 = b[5];
        const uint8_t flags2 = b[6];
        if((flags1 & 0x0F) || (flags2 & 0xDE)) continue;

        const uint16_t pressure_raw = (uint16_t)(((uint16_t)(flags2 & 0x01) << 8) | b[3]);
        frame->id = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2];
        frame->bit_count = 64;
        frame->pressure_kpa_x100 = (int32_t)pressure_raw * 250;
        frame->temperature_c = (int16_t)b[4] - 50;
        frame->flags = (uint16_t)(((uint16_t)flags1 << 8) | flags2);
        frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP | TPMS_HAS_BATTERY | TPMS_HAS_FLAGS;
        if(flags1 & 0x80) frame->have |= TPMS_BATTERY_LOW;
        memcpy(frame->raw, raw, 8);
        frame->raw_len = 8;
        return true;
    }
    return false;
}

static bool tpms_sp372_extract(const uint8_t* bits, uint16_t nbits, uint8_t out[8]) {
    if(nbits < 152) return false;

    /* Try extracting the trailing 128 Manchester chips (with 0..2 trailing chip tolerance)
     * preceded by at least 20 alternating 1010... preamble chips. */
    for(uint8_t trim = 0; trim <= 2; trim++) {
        if(nbits < (uint16_t)(148 + trim)) continue;
        const uint16_t start = (uint16_t)(nbits - 128 - trim);
        if(start < 20) continue;

        bool preamble_ok = true;
        for(uint16_t i = 0; i < 20; i++) {
            const uint8_t expected = (i & 1) ? 0 : 1; /* ...1010 ending with 0 before start */
            if(tpms_bit_at(bits, (uint16_t)(start - 20 + i)) != expected) {
                preamble_ok = false;
                break;
            }
        }
        if(!preamble_ok) continue;

        memset(out, 0, 8);
        if(tpms_manchester_decode(bits, start, (uint16_t)(start + 128), out, 64) < 64) continue;
        tpms_bits_invert(out, 8);
        if(out[7] != out[0]) continue;
        if((out[0] & 0x0F) != (out[1] & 0x0F)) continue;
        return true;
    }
    return false;
}

bool tpms_decode_jansite_ty468(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[8];
    if(!tpms_sp372_extract(bits, nbits, b)) return false;

    const uint8_t checksum = (uint8_t)((b[3] + b[4]) & 0xFF);
    int16_t temp_off;
    int32_t pres_off;
    if(checksum == 0xFB) {
        temp_off = 224;
        pres_off = 273;
    } else if(checksum == 0x64) {
        temp_off = 153;
        pres_off = 201;
    } else {
        return false;
    }

    frame->id = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[3];
    frame->bit_count = 64;
    frame->temperature_c = (int16_t)(temp_off - ((b[2] + b[5]) & 0xFF));
    frame->pressure_kpa_x100 = (pres_off - (int32_t)((b[5] + b[6]) & 0xFF)) * 250;
    frame->have = TPMS_HAS_PRESSURE | TPMS_HAS_TEMP;
    memcpy(frame->raw, b, 8);
    frame->raw_len = 8;
    return true;
}

bool tpms_decode_imars_t240(const uint8_t* bits, uint16_t nbits, TpmsFrame* frame) {
    uint8_t b[8];
    if(!tpms_sp372_extract(bits, nbits, b)) return false;

    const uint8_t checksum = (uint8_t)((b[3] + b[4]) & 0xFF);
    if(checksum != 0x41 && checksum != 0x3C) return false;

    frame->id = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[3];
    frame->bit_count = 64;
    frame->have = 0;
    memcpy(frame->raw, b, 8);
    frame->raw_len = 8;
    return true;
}
