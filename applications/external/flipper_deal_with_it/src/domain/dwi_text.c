#include "include/domain/dwi_text.h"

#include <string.h>

bool dwi_utf8_to_latin1(const char* in, char* out, size_t out_cap) {
    if(out_cap == 0) {
        return false;
    }
    size_t n = 0;
    bool ok = true;
    const unsigned char* p = (const unsigned char*)in;
    while(ok && *p != '\0') {
        unsigned code = *p;
        if(code < 0x80) {
            p++;
        } else if((code == 0xC2 || code == 0xC3) && (p[1] & 0xC0) == 0x80) {
            code = ((code & 0x03) << 6) | (p[1] & 0x3F);
            p += 2;
        } else {
            ok = false;
        }
        if(ok && n + 1 >= out_cap) {
            ok = false;
        }
        if(ok) {
            out[n++] = (char)code;
        }
    }
    out[n] = '\0';
    return ok;
}

size_t dwi_latin1_len(const char* s) {
    return strlen(s);
}

bool dwi_latin1_to_utf8(const char* in, char* out, size_t out_cap) {
    if(out_cap == 0) {
        return false;
    }
    size_t n = 0;
    bool ok = true;
    for(const unsigned char* p = (const unsigned char*)in; ok && *p != '\0'; p++) {
        size_t need = *p < 0x80 ? 1 : 2;
        if(n + need >= out_cap) {
            ok = false;
        } else if(need == 1) {
            out[n++] = (char)*p;
        } else {
            out[n++] = (char)(0xC0 | (*p >> 6));
            out[n++] = (char)(0x80 | (*p & 0x3F));
        }
    }
    out[n] = '\0';
    return ok;
}

char dwi_latin1_upper(char c) {
    unsigned char u = (unsigned char)c;
    bool ascii_lower = u >= 'a' && u <= 'z';
    bool accented_lower = u >= 0xE0 && u <= 0xFE && u != 0xF7;
    return ascii_lower || accented_lower ? (char)(u - 0x20) : c;
}
