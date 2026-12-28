#include "text_rows.h"

#include <stdbool.h>
#include <string.h>

size_t wmbus_text_fit(const char* src, size_t cap) {
    if(cap == 0) return 0;
    size_t n = 0, row_end = 0;
    while(n < cap - 1 && src[n])
        if(src[n++] == '\n') row_end = n;
    return (src[n] && row_end) ? row_end : n;
}

void wmbus_text_copy(char* dst, size_t cap, const char* src) {
    if(cap == 0) return;
    size_t n = wmbus_text_fit(src, cap);
    memcpy(dst, src, n);
    dst[n] = 0;
}

void wmbus_text_summary(const char* text, char* out, size_t cap) {
    static const char* const no_reading[] = {
        "ErrFlags",
        "ErrMask",
        "Model",
        "HWVer",
        "FWVer",
        "SWVer",
        "ParamSet",
        "DigitalOut",
        "DigitalIn",
        "SupplierInfo",
        "SinceRead",
        "TariffDur",
        "TariffStart",
        "TDur",
        "TStart", /* as shortened by record_label() */
        "Meter "};
    if(cap == 0) return;
    out[0] = 0;
    const char* nl = strchr(text, '\n');
    const char* p = (nl && nl[1]) ? nl + 1 : text;
    while(*p) {
        while(*p == ' ' || *p == '\t')
            p++;
        const char* v = p;
        while(*v && *v != ' ' && *v != '\t' && *v != '\n')
            v++;
        bool skip = false;
        for(size_t i = 0; i < sizeof(no_reading) / sizeof(no_reading[0]); i++)
            skip |= !strncmp(p, no_reading[i], strlen(no_reading[i])); /* also "ErrFlags#1" */
        while(*v == ' ' || *v == '\t')
            v++;
        if(!skip) {
            if(!*v || *v == '\n') v = p; /* a line without a value stays whole */
            size_t k = 0;
            while(k < cap - 1 && v[k] && v[k] != '\n') {
                out[k] = v[k];
                k++;
            }
            while(k > 0 && (out[k - 1] == ' ' || out[k - 1] == '\t'))
                k--;
            out[k] = 0;
            return;
        }
        while(*v && *v != '\n')
            v++;
        p = *v ? v + 1 : v;
    }
}
