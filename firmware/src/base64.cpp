#include "base64.h"

static const char kBase64Chars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t base64Encode(const uint8_t* in, size_t len, char* out, size_t out_cap) {
    if (in == nullptr || out == nullptr) {
        return 0;
    }

    // Compute exact output length: 4 bytes per 3-byte group, padded.
    const size_t groups = len / 3;
    const size_t tail = len % 3;
    const size_t needed = (groups * 4) + (tail ? 4 : 0);
    if (out_cap < needed + 1) {  // +1 for NUL
        return 0;
    }

    size_t o = 0;
    for (size_t i = 0; i < groups; ++i) {
        const uint32_t triple = (static_cast<uint32_t>(in[i * 3]) << 16) |
                                (static_cast<uint32_t>(in[i * 3 + 1]) << 8) |
                                (static_cast<uint32_t>(in[i * 3 + 2]));
        out[o++] = kBase64Chars[(triple >> 18) & 0x3f];
        out[o++] = kBase64Chars[(triple >> 12) & 0x3f];
        out[o++] = kBase64Chars[(triple >> 6) & 0x3f];
        out[o++] = kBase64Chars[triple & 0x3f];
    }

    if (tail == 1) {
        const uint32_t val = static_cast<uint32_t>(in[groups * 3]) << 16;
        out[o++] = kBase64Chars[(val >> 18) & 0x3f];
        out[o++] = kBase64Chars[(val >> 12) & 0x3f];
        out[o++] = '=';
        out[o++] = '=';
    } else if (tail == 2) {
        const uint32_t val = (static_cast<uint32_t>(in[groups * 3]) << 16) |
                             (static_cast<uint32_t>(in[groups * 3 + 1]) << 8);
        out[o++] = kBase64Chars[(val >> 18) & 0x3f];
        out[o++] = kBase64Chars[(val >> 12) & 0x3f];
        out[o++] = kBase64Chars[(val >> 6) & 0x3f];
        out[o++] = '=';
    }

    out[o] = '\0';
    return o;
}
