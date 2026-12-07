#include "vbe_num.h"

static uint64_t mask_for(uint8_t length) {
    return length >= 8 ? UINT64_MAX : ((1ULL << (8 * length)) - 1);
}

bool vbe_field_is_valid(const VbeField* f) {
    if(f->sector > 15 || f->block > 2) return false;
    if(!(f->length == 1 || f->length == 2 || f->length == 3 || f->length == 4 || f->length == 8)) {
        return false;
    }
    return (unsigned)f->offset + f->length <= 16;
}

VbeNum vbe_field_decode(const uint8_t block[16], const VbeField* f) {
    uint64_t raw = 0;
    for(uint8_t i = 0; i < f->length; i++) {
        const uint8_t byte = f->little_endian ? block[f->offset + f->length - 1 - i] :
                                                block[f->offset + i];
        raw = (raw << 8) | byte;
    }

    VbeNum n = {false, raw};
    if(f->is_signed && (raw >> (8 * f->length - 1)) & 1) {
        n.neg = true;
        n.mag = (~raw + 1) & mask_for(f->length);
        if(f->length == 8 && raw == 0) n.neg = false;
    }
    return n;
}

void vbe_field_range(const VbeField* f, VbeNum* min, VbeNum* max) {
    if(f->is_signed) {
        const uint64_t half = 1ULL << (8 * f->length - 1);
        min->neg = true;
        min->mag = half;
        max->neg = false;
        max->mag = half - 1;
    } else {
        min->neg = false;
        min->mag = 0;
        max->neg = false;
        max->mag = mask_for(f->length);
    }
}

bool vbe_field_encode(uint8_t block[16], const VbeField* f, VbeNum v) {
    VbeNum min, max;
    vbe_field_range(f, &min, &max);
    if(v.mag == 0) v.neg = false;
    if(v.neg ? v.mag > min.mag || !f->is_signed : v.mag > max.mag) return false;

    uint64_t raw = v.neg ? (~v.mag + 1) & mask_for(f->length) : v.mag;
    for(uint8_t i = 0; i < f->length; i++) {
        const uint8_t byte = raw & 0xFF;
        raw >>= 8;
        block[f->offset + (f->little_endian ? i : f->length - 1 - i)] = byte;
    }
    return true;
}

VbeStepResult
    vbe_num_step(VbeNum cur, bool up, uint32_t step, VbeNum min, VbeNum max, VbeNum* out) {
    VbeNum r = cur;

    if(up) {
        if(cur.neg) {
            if(cur.mag > step) {
                r.mag = cur.mag - step;
            } else {
                const uint64_t m = step - cur.mag;
                r.neg = false;
                r.mag = m > max.mag ? max.mag : m;
            }
        } else {
            const uint64_t room = max.mag - cur.mag;
            r.mag = step > room ? max.mag : cur.mag + step;
        }
    } else {
        if(cur.neg) {
            const uint64_t room = min.mag - cur.mag;
            r.mag = step > room ? min.mag : cur.mag + step;
        } else if(cur.mag >= step) {
            r.mag = cur.mag - step;
        } else {
            const uint64_t d = step - cur.mag;
            if(min.neg && d <= min.mag) {
                r.neg = true;
                r.mag = d;
            } else {
                r = min;
            }
        }
    }
    if(r.mag == 0) r.neg = false;

    *out = r;
    if(r.neg == cur.neg && r.mag == cur.mag) return up ? VbeStepAtMax : VbeStepAtMin;
    return VbeStepChanged;
}

void vbe_num_to_str(VbeNum v, char* out, size_t out_size) {
    char tmp[24];
    size_t n = 0;
    uint64_t m = v.mag;
    do {
        tmp[n++] = (char)('0' + m % 10);
        m /= 10;
    } while(m);

    size_t i = 0;
    if(v.neg && i + 1 < out_size) out[i++] = '-';
    while(n && i + 1 < out_size)
        out[i++] = tmp[--n];
    if(out_size) out[i] = '\0';
}
