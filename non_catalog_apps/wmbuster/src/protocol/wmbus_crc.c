#include "wmbus_crc.h"
#include <string.h>

uint16_t wmbus_crc(const uint8_t* data, size_t len) {
    uint16_t crc = 0x0000;
    for(size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for(int b = 0; b < 8; b++) {
            if(crc & 0x8000)
                crc = (uint16_t)((crc << 1) ^ 0x3D65);
            else
                crc = (uint16_t)(crc << 1);
        }
    }
    return (uint16_t)(crc ^ 0xFFFF);
}

/* Format A block sizes: first block is 10 data bytes + 2 CRC = 12.
 * Following blocks are up to 16 + 2 = 18, and the final one may be shorter. */
bool wmbus_crc_verify_format_a(
    const uint8_t* frame,
    size_t frame_len,
    uint8_t* out,
    size_t out_capacity,
    size_t* out_len) {
    if(frame_len < 12) return false;
    /* L-field is frame[0]; total packet length = L + 1 (L counts everything
     * after itself, excluding CRCs). */
    size_t L = frame[0];
    /* Total raw length (with CRCs) for Format A: */
    size_t blocks = 1 + ((L > 9) ? ((L - 9 + 15) / 16) : 0);
    size_t needed = 12 + (blocks > 1 ? (blocks - 1) * 18 : 0);
    /* Last block may be shorter — recompute exactly. */
    if(L > 9) {
        size_t rest = L - 9;
        size_t full = rest / 16;
        size_t tail = rest % 16;
        needed = 12 + full * 18 + (tail ? (tail + 2) : 0);
    } else {
        needed = 12; /* only first block */
    }
    if(frame_len < needed) return false;

    size_t out_pos = 0;
    /* Block 1 */
    uint16_t c = wmbus_crc(frame, 10);
    uint16_t got = (uint16_t)((frame[10] << 8) | frame[11]);
    if(c != got) return false;
    if(out_capacity < 10) return false;
    memcpy(out, frame, 10);
    out_pos = 10;

    size_t pos = 12;
    while(pos < needed) {
        size_t remain = needed - pos;
        size_t blk = (remain >= 18) ? 16 : (remain - 2);
        c = wmbus_crc(&frame[pos], blk);
        got = (uint16_t)((frame[pos + blk] << 8) | frame[pos + blk + 1]);
        if(c != got) return false;
        if(out_pos + blk > out_capacity) return false;
        memcpy(&out[out_pos], &frame[pos], blk);
        out_pos += blk;
        pos += blk + 2;
    }
    if(out_len) *out_len = out_pos;
    return true;
}

/* Format B layout (EN 13757-4). L counts every byte after itself, CRCs
 * included, so the frame is L + 1 bytes long.
 *   L <= 128: one CRC at the end of the frame.
 *   L >  128: block 1+2 is the first 126 bytes (L byte included) followed by
 *             its CRC, block 3 is everything after that followed by its CRC.
 * The boundary: 126 data bytes + 2 CRC = 128 wire bytes fill block 1+2, so
 * L = 127 (128 bytes in total) is the longest single-CRC frame. L = 128 would
 * leave one stray byte after block 1+2, which cannot hold block 3 (it needs
 * at least its CRC), so it keeps the single-CRC reading, as before.
 * The 126 comes from the task brief and EN 13757-4; rtl_433 m_bus.c
 * (L_OFFSET) was not available to cross-check. */
#define FMT_B_BLOCK12_DATA 126
#define FMT_B_SINGLE_MAX_L 128

static bool format_b_check(
    const uint8_t* frame,
    size_t frame_len,
    uint8_t* out,
    size_t out_capacity,
    size_t* out_len) {
    if(frame_len < 3) return false;
    size_t L = frame[0];
    size_t total = L + 1;
    if(L < 3 || frame_len < total) return false;

    size_t crcs = (L > FMT_B_SINGLE_MAX_L) ? 2 : 1;
    size_t data = total - crcs * 2;
    if(out && out_capacity < data) return false;

    size_t first = (crcs == 2) ? FMT_B_BLOCK12_DATA : data;
    uint16_t c = wmbus_crc(frame, first);
    if(c != (uint16_t)((frame[first] << 8) | frame[first + 1])) return false;
    if(crcs == 2) {
        size_t rest = total - first - 4;
        const uint8_t* b3 = &frame[first + 2];
        c = wmbus_crc(b3, rest);
        if(c != (uint16_t)((b3[rest] << 8) | b3[rest + 1])) return false;
        if(out) {
            memcpy(out, frame, first);
            memcpy(&out[first], b3, rest);
        }
    } else if(out) {
        memcpy(out, frame, first);
    }
    if(out) {
        /* The CRCs are gone, so L must shrink with them: out_len == L + 1,
         * the same invariant the Format A output has. */
        out[0] = (uint8_t)(data - 1);
        if(out_len) *out_len = data;
    }
    return true;
}

bool wmbus_crc_verify_format_b(const uint8_t* frame, size_t frame_len) {
    return format_b_check(frame, frame_len, NULL, 0, NULL);
}

bool wmbus_crc_strip_format_b(
    const uint8_t* frame,
    size_t frame_len,
    uint8_t* out,
    size_t out_capacity,
    size_t* out_len) {
    return format_b_check(frame, frame_len, out, out_capacity, out_len);
}
