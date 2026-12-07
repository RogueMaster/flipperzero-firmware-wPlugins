#include "vbe_keyparse.h"

static int hex_val(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool vbe_keyparse_line(const char* line, uint8_t key[6]) {
    if(line[0] == '#') return false;
    uint8_t tmp[6];
    for(int i = 0; i < 6; i++) {
        const char hi = line[2 * i];
        if(hi == '\0') return false;
        const char lo = line[2 * i + 1];
        if(lo == '\0') return false;
        const int h = hex_val(hi);
        const int l = hex_val(lo);
        if(h < 0 || l < 0) return false;
        tmp[i] = (uint8_t)((h << 4) | l);
    }
    for(int i = 0; i < 6; i++)
        key[i] = tmp[i];
    return true;
}
