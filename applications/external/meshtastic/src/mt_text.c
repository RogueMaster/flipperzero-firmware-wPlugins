// SPDX-License-Identifier: GPL-3.0-only
#include "mt_text.h"

#include <stdio.h>
#include <string.h>

size_t mt_text_ascii(char* dst, size_t dst_size, const char* src) {
    if(!dst_size) return 0;
    size_t n = 0;
    for(; *src && n + 1 < dst_size; src++) {
        unsigned char c = (unsigned char)*src;
        if(c < 0x20 || c > 0x7E) continue;
        if(c == ' ' && (n == 0 || dst[n - 1] == ' ')) continue;
        dst[n++] = (char)c;
    }
    if(n && dst[n - 1] == ' ') n--;
    dst[n] = '\0';
    return n;
}

// The start of item `index` and its length, or NULL.
static const char*
    mt_text_list_find(const char* list, char separator, uint16_t index, size_t* len) {
    uint16_t seen = 0;
    const char* p = list;
    while(*p) {
        const char* start = p;
        while(*p && *p != separator)
            p++;
        if(p > start) {
            if(seen == index) {
                *len = (size_t)(p - start);
                return start;
            }
            seen++;
        }
        if(*p) p++;
    }
    *len = seen; // not found: how many there are, for the count
    return NULL;
}

uint16_t mt_text_list_count(const char* list, char separator) {
    size_t count = 0;
    mt_text_list_find(list, separator, UINT16_MAX, &count);
    return (uint16_t)count;
}

bool mt_text_list_item(
    const char* list,
    char separator,
    uint16_t index,
    char* dst,
    size_t dst_size) {
    size_t len = 0;
    const char* item = mt_text_list_find(list, separator, index, &len);
    if(!item || !dst_size) return false;
    if(len > dst_size - 1) len = dst_size - 1;
    for(size_t i = 0; i < len; i++)
        dst[i] = item[i];
    dst[len] = '\0';
    return true;
}

void mt_text_age(char* dst, size_t dst_size, uint32_t now, uint32_t then) {
    if(!then) {
        snprintf(dst, dst_size, "-");
        return;
    }
    uint32_t age = now > then ? now - then : 0;
    if(age < 60) {
        snprintf(dst, dst_size, "now");
    } else if(age < 60 * 60) {
        snprintf(dst, dst_size, "%lum", (unsigned long)(age / 60));
    } else if(age < 48 * 60 * 60) {
        snprintf(dst, dst_size, "%luh", (unsigned long)(age / (60 * 60)));
    } else {
        snprintf(dst, dst_size, "%lud", (unsigned long)(age / (24 * 60 * 60)));
    }
}

// One code point of UTF-8 at *src, which is moved past it. Bytes that are not UTF-8
// come back as 0xFFFD, one at a time.
static uint32_t mt_text_utf8_get(const unsigned char** src) {
    const unsigned char* p = *src;
    uint32_t c = *p++;
    uint8_t more = 0;
    if(c >= 0xF0 && c <= 0xF4) {
        c &= 0x07;
        more = 3;
    } else if(c >= 0xE0 && c < 0xF0) {
        c &= 0x0F;
        more = 2;
    } else if(c >= 0xC2 && c < 0xE0) {
        c &= 0x1F;
        more = 1;
    } else if(c >= 0x80) {
        *src = p;
        return 0xFFFD;
    }
    for(; more; more--) {
        if((*p & 0xC0) != 0x80) {
            *src = p; // cut short: what follows starts afresh
            return 0xFFFD;
        }
        c = (c << 6) | (*p++ & 0x3F);
    }
    *src = p;
    return c;
}

size_t mt_text_emoji(
    char* dst,
    size_t dst_size,
    const char* src,
    MtTextEmojiLookup lookup,
    void* context) {
    if(!dst_size) return 0;
    const unsigned char* p = (const unsigned char*)src;
    size_t n = 0;
    while(*p) {
        uint32_t c = mt_text_utf8_get(&p);
        if(c < 0x80) {
            if(c < 0x20 || c > 0x7E) continue;
            if(c == ' ' && (n == 0 || dst[n - 1] == ' ')) continue;
            if(n + 1 >= dst_size) break;
            dst[n++] = (char)c;
            continue;
        }
        int32_t index = lookup ? lookup(context, c) : -1;
        if(index < 0 || index > MT_TEXT_EMOJI_MAX) continue;
        if(n + 2 >= dst_size) break;
        dst[n++] = (char)(0x80 | (index >> 7));
        dst[n++] = (char)(0x80 | (index & 0x7F));
    }
    if(n && dst[n - 1] == ' ') n--;
    dst[n] = '\0';
    return n;
}

bool mt_text_emoji_at(const char* text, uint16_t* index) {
    unsigned char a = (unsigned char)text[0];
    if(!(a & 0x80)) return false;
    unsigned char b = (unsigned char)text[1];
    if(!(b & 0x80)) return false;
    if(index) *index = (uint16_t)(((a & 0x7F) << 7) | (b & 0x7F));
    return true;
}

bool mt_text_has_emoji(const char* text, size_t len) {
    for(size_t i = 0; i < len && text[i]; i++) {
        if((unsigned char)text[i] & 0x80) return true;
    }
    return false;
}

size_t mt_text_utf8_put(char* dst, uint32_t c) {
    if(c < 0x80) {
        dst[0] = (char)c;
        return 1;
    }
    if(c < 0x800) {
        dst[0] = (char)(0xC0 | (c >> 6));
        dst[1] = (char)(0x80 | (c & 0x3F));
        return 2;
    }
    if(c < 0x10000) {
        dst[0] = (char)(0xE0 | (c >> 12));
        dst[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        dst[2] = (char)(0x80 | (c & 0x3F));
        return 3;
    }
    dst[0] = (char)(0xF0 | (c >> 18));
    dst[1] = (char)(0x80 | ((c >> 12) & 0x3F));
    dst[2] = (char)(0x80 | ((c >> 6) & 0x3F));
    dst[3] = (char)(0x80 | (c & 0x3F));
    return 4;
}

size_t
    mt_text_template(char* dst, size_t dst_size, const char* src, const MtTextTemplateValues* v) {
    static const char* const names[] = {"{time}", "{battery}", "{snr}", "{nodes}"};
    const char* values[] = {v->time, v->battery, v->snr, v->nodes};
    if(!dst_size) return 0;
    size_t n = 0;
    while(*src && n + 1 < dst_size) {
        bool replaced = false;
        if(*src == '{') {
            for(size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
                size_t len = strlen(names[i]);
                if(strncmp(src, names[i], len) != 0) continue;
                const char* value = values[i] && values[i][0] ? values[i] : "?";
                while(*value && n + 1 < dst_size)
                    dst[n++] = *value++;
                src += len;
                replaced = true;
                break;
            }
        }
        if(!replaced) dst[n++] = *src++;
    }
    dst[n] = '\0';
    return n;
}

void mt_text_fixed(char* dst, size_t dst_size, float v, uint8_t places, bool plus) {
    static const uint32_t scales[] = {1, 10, 100, 1000};
    if(places > 3) places = 3;
    uint32_t scale = scales[places];
    bool negative = v < 0;
    float a = (negative ? -v : v) * (float)scale + 0.5f;
    if(a > 4e9f) a = 4e9f;
    uint32_t n = (uint32_t)a;
    if(!n) negative = false; // no "-0.0"
    const char* sign = negative ? "-" : plus ? "+" : "";
    if(places) {
        snprintf(
            dst,
            dst_size,
            "%s%lu.%0*lu",
            sign,
            (unsigned long)(n / scale),
            (int)places,
            (unsigned long)(n % scale));
    } else {
        snprintf(dst, dst_size, "%s%lu", sign, (unsigned long)n);
    }
}

bool mt_text_is_sensor_state(const uint8_t* payload, size_t len) {
    // the firmware's "%s state: %i": digits (a sign, perhaps) after the last " state: "
    static const char key[] = " state: ";
    const size_t key_len = sizeof(key) - 1;
    while(len && (payload[len - 1] == 0x07 || payload[len - 1] == '\0'))
        len--;
    size_t digits = len;
    while(digits && payload[digits - 1] >= '0' && payload[digits - 1] <= '9')
        digits--;
    if(digits == len) return false;
    if(digits && payload[digits - 1] == '-') digits--;
    return digits >= key_len && memcmp(payload + digits - key_len, key, key_len) == 0;
}
