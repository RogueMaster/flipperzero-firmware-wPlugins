#include "pwn_base64.h"
#include <stdbool.h>
#include <string.h>

static const uint8_t b64_table[256] = {
    ['A'] = 0,  ['B'] = 1,  ['C'] = 2,  ['D'] = 3,  ['E'] = 4,  ['F'] = 5,
    ['G'] = 6,  ['H'] = 7,  ['I'] = 8,  ['J'] = 9,  ['K'] = 10, ['L'] = 11,
    ['M'] = 12, ['N'] = 13, ['O'] = 14, ['P'] = 15, ['Q'] = 16, ['R'] = 17,
    ['S'] = 18, ['T'] = 19, ['U'] = 20, ['V'] = 21, ['W'] = 22, ['X'] = 23,
    ['Y'] = 24, ['Z'] = 25, ['a'] = 26, ['b'] = 27, ['c'] = 28, ['d'] = 29,
    ['e'] = 30, ['f'] = 31, ['g'] = 32, ['h'] = 33, ['i'] = 34, ['j'] = 35,
    ['k'] = 36, ['l'] = 37, ['m'] = 38, ['n'] = 39, ['o'] = 40, ['p'] = 41,
    ['q'] = 42, ['r'] = 43, ['s'] = 44, ['t'] = 45, ['u'] = 46, ['v'] = 47,
    ['w'] = 48, ['x'] = 49, ['y'] = 50, ['z'] = 51, ['0'] = 52, ['1'] = 53,
    ['2'] = 54, ['3'] = 55, ['4'] = 56, ['5'] = 57, ['6'] = 58, ['7'] = 59,
    ['8'] = 60, ['9'] = 61, ['+'] = 62, ['/'] = 63,
};

static bool b64_is_valid(uint8_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
           (c >= '0' && c <= '9') || c == '+' || c == '/';
}

size_t pwn_base64_decode(const char* input, size_t input_len,
                         uint8_t* output, size_t output_size) {
    if(!input || !output || input_len == 0) return 0;

    // Strip padding from count
    size_t pad = 0;
    if(input_len >= 1 && input[input_len - 1] == '=') pad++;
    if(input_len >= 2 && input[input_len - 2] == '=') pad++;

    size_t out_max = (input_len / 4) * 3;
    if(pad > 0) out_max -= pad;
    if(out_max > output_size) return 0;

    size_t out_idx = 0;
    uint32_t accum = 0;
    int bits = 0;

    for(size_t i = 0; i < input_len; i++) {
        uint8_t c = (uint8_t)input[i];
        if(c == '=' || c == '\n' || c == '\r' || c == ' ') continue;
        if(!b64_is_valid(c)) return 0;

        accum = (accum << 6) | b64_table[c];
        bits += 6;
        if(bits >= 8) {
            bits -= 8;
            if(out_idx < output_size) {
                output[out_idx++] = (uint8_t)((accum >> bits) & 0xFF);
            }
        }
    }
    return out_idx;
}

static const char b64_enc_table[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

size_t pwn_base64_encode(const uint8_t* input, size_t input_len,
                         char* output, size_t output_size) {
    if(!input || !output) return 0;
    size_t needed = ((input_len + 2) / 3) * 4 + 1;
    if(needed > output_size) return 0;

    size_t out_idx = 0;
    for(size_t i = 0; i < input_len; i += 3) {
        uint32_t a = input[i];
        uint32_t b = (i + 1 < input_len) ? input[i + 1] : 0;
        uint32_t c = (i + 2 < input_len) ? input[i + 2] : 0;
        uint32_t triple = (a << 16) | (b << 8) | c;

        output[out_idx++] = b64_enc_table[(triple >> 18) & 0x3F];
        output[out_idx++] = b64_enc_table[(triple >> 12) & 0x3F];
        output[out_idx++] = (i + 1 < input_len) ? b64_enc_table[(triple >> 6) & 0x3F] : '=';
        output[out_idx++] = (i + 2 < input_len) ? b64_enc_table[triple & 0x3F] : '=';
    }
    output[out_idx] = '\0';
    return out_idx;
}
