#include "include/domain/dwi_layout.h"

static bool measure(const char* s, size_t len, DwiGlyphWidth w, void* ctx, unsigned* px) {
    unsigned total = 0;
    for(size_t i = 0; i < len; i++) {
        total += w(ctx, (uint8_t)s[i]);
    }
    *px = total;
    return total <= DWI_LINE_PX;
}

bool dwi_layout_wrap(const char* latin1, DwiGlyphWidth w, void* ctx, DwiLayout* out) {
    out->count = 0;
    const unsigned space_px = w(ctx, (uint8_t)' ');
    // The first word always starts a line and assigns line_px, so the initial value is never read.
    // mull-ignore-next: cxx_init_const
    unsigned line_px = 0;
    size_t pos = 0;
    while(latin1[pos] != '\0') {
        size_t end = pos;
        while(latin1[end] != '\0' && latin1[end] != ' ') {
            end++;
        }
        unsigned word_px;
        if(!measure(latin1 + pos, end - pos, w, ctx, &word_px)) {
            return false;
        }
        if(out->count > 0 && line_px + space_px + word_px <= DWI_LINE_PX) {
            line_px += space_px + word_px;
            out->len[out->count - 1] = (uint8_t)(end - out->start[out->count - 1]);
        } else {
            if(out->count == DWI_LINES) {
                return false;
            }
            out->start[out->count] = (uint8_t)pos;
            out->len[out->count] = (uint8_t)(end - pos);
            out->count++;
            line_px = word_px;
        }
        pos = latin1[end] == ' ' ? end + 1 : end;
    }
    return true;
}

void dwi_compose(
    const char* const pieces[DWI_PIECES],
    const uint8_t order[DWI_PIECES],
    char* out,
    size_t cap) {
    if(cap == 0) {
        return;
    }
    size_t n = 0;
    for(int k = 0; k < DWI_PIECES; k++) {
        if(k > 0 && n + 1 < cap) {
            out[n++] = ' ';
        }
        for(const char* p = pieces[order[k] - 1]; *p != '\0' && n + 1 < cap; p++) {
            out[n++] = *p;
        }
    }
    out[n] = '\0';
}
