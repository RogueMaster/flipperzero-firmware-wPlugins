#include "bitchat_utf8.h"

#include <string.h>

static inline bool is_cont(uint8_t b) {
    return (b & 0xC0u) == 0x80u;
}

size_t bitchat_utf8_decode(const char* s, uint32_t* out_cp) {
    if(!s || s[0] == '\0') {
        if(out_cp) *out_cp = 0;
        return 0;
    }

    uint8_t b0 = (uint8_t)s[0];
    if(b0 < 0x80u) {
        if(out_cp) *out_cp = b0;
        return 1;
    }

    /* 2-byte UTF-8: 0xC2..0xDF (rejects overlong 0xC0, 0xC1) */
    if(b0 >= 0xC2u && b0 <= 0xDFu) {
        uint8_t b1 = (uint8_t)s[1];
        if(is_cont(b1)) {
            if(out_cp) *out_cp = ((uint32_t)(b0 & 0x1Fu) << 6) | (uint32_t)(b1 & 0x3Fu);
            return 2;
        }
        if(out_cp) *out_cp = 0xFFFDu;
        return 1;
    }

    /* 3-byte UTF-8: 0xE0..0xEF */
    if(b0 >= 0xE0u && b0 <= 0xEFu) {
        uint8_t b1 = (uint8_t)s[1];
        uint8_t b2 = (b1 != 0) ? (uint8_t)s[2] : 0;
        if(is_cont(b1) && is_cont(b2)) {
            uint32_t cp = ((uint32_t)(b0 & 0x0Fu) << 12) | ((uint32_t)(b1 & 0x3Fu) << 6) |
                          (uint32_t)(b2 & 0x3Fu);
            /* Reject overlong (< 0x800) and UTF-16 surrogates (0xD800..0xDFFF) */
            if(cp >= 0x800u && (cp < 0xD800u || cp > 0xDFFFu)) {
                if(out_cp) *out_cp = cp;
                return 3;
            }
        }
        if(out_cp) *out_cp = 0xFFFDu;
        return 1;
    }

    /* 4-byte UTF-8: 0xF0..0xF4 */
    if(b0 >= 0xF0u && b0 <= 0xF4u) {
        uint8_t b1 = (uint8_t)s[1];
        uint8_t b2 = (b1 != 0) ? (uint8_t)s[2] : 0;
        uint8_t b3 = (b2 != 0) ? (uint8_t)s[3] : 0;
        if(is_cont(b1) && is_cont(b2) && is_cont(b3)) {
            uint32_t cp = ((uint32_t)(b0 & 0x07u) << 18) | ((uint32_t)(b1 & 0x3Fu) << 12) |
                          ((uint32_t)(b2 & 0x3Fu) << 6) | (uint32_t)(b3 & 0x3Fu);
            if(cp >= 0x10000u && cp <= 0x10FFFFu) {
                if(out_cp) *out_cp = cp;
                return 4;
            }
        }
        if(out_cp) *out_cp = 0xFFFDu;
        return 1;
    }

    if(out_cp) *out_cp = 0xFFFDu;
    return 1;
}

size_t bitchat_utf8_prev_char_len(const char* buf, size_t len) {
    if(!buf || len == 0) return 0;

    size_t back = 1;
    while(back < len && back < 4 && is_cont((uint8_t)buf[len - back])) {
        back++;
    }

    /* Verify that buf[len - back .. len - 1] is actually one valid UTF-8 sequence */
    char tmp[5];
    memcpy(tmp, buf + (len - back), back);
    tmp[back] = '\0';

    uint32_t cp = 0;
    size_t dec = bitchat_utf8_decode(tmp, &cp);
    if(dec == back && cp != 0xFFFDu) {
        return back;
    }
    return 1;
}

size_t bitchat_utf8_truncate_bytes(const char* src, size_t max_bytes, char* dst, size_t dst_cap) {
    if(!dst || dst_cap == 0) return 0;
    if(!src) {
        dst[0] = '\0';
        return 0;
    }

    size_t limit = max_bytes;
    if(limit > dst_cap - 1) limit = dst_cap - 1;

    size_t pos = 0;
    while(src[pos] != '\0') {
        uint32_t cp = 0;
        size_t clen = bitchat_utf8_decode(src + pos, &cp);
        if(clen == 0 || pos + clen > limit) break;
        memcpy(dst + pos, src + pos, clen);
        pos += clen;
    }
    dst[pos] = '\0';
    return pos;
}

void bitchat_utf8_sanitize_inplace(char* s) {
    if(!s) return;
    for(size_t i = 0; s[i] != '\0'; i++) {
        uint8_t c = (uint8_t)s[i];
        if(c < 0x20u || c == 0x7Fu) {
            s[i] = ' ';
        }
    }
}

bool bitchat_utf8_decompose(uint32_t cp, BitchatGlyphDecomp* out) {
    if(!out) return false;
    out->base = '\0';
    out->multi = NULL;
    out->diacritic = BitchatDiacriticNone;
    out->is_upper = false;

    if(cp >= 0x20u && cp <= 0x7Eu) {
        out->base = (char)cp;
        out->is_upper = (cp >= 'A' && cp <= 'Z');
        return true;
    }

    switch(cp) {
    /* Swedish & Nordic primary letters */
    case 0x00C5u:
        out->base = 'A';
        out->diacritic = BitchatDiacriticRing;
        out->is_upper = true;
        return true; /* A-ring */
    case 0x00E5u:
        out->base = 'a';
        out->diacritic = BitchatDiacriticRing;
        out->is_upper = false;
        return true; /* a-ring */
    case 0x00C4u:
        out->base = 'A';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = true;
        return true; /* A-umlaut */
    case 0x00E4u:
        out->base = 'a';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = false;
        return true; /* a-umlaut */
    case 0x00D6u:
        out->base = 'O';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = true;
        return true; /* O-umlaut */
    case 0x00F6u:
        out->base = 'o';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = false;
        return true; /* o-umlaut */
    case 0x00D8u:
        out->base = 'O';
        out->diacritic = BitchatDiacriticSlash;
        out->is_upper = true;
        return true; /* O-slash */
    case 0x00F8u:
        out->base = 'o';
        out->diacritic = BitchatDiacriticSlash;
        out->is_upper = false;
        return true; /* o-slash */
    case 0x00C6u:
        out->multi = "AE";
        out->is_upper = true;
        return true; /* AE */
    case 0x00E6u:
        out->multi = "ae";
        out->is_upper = false;
        return true; /* ae */

    /* Common Western European Latin-1 */
    case 0x00C0u:
        out->base = 'A';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = true;
        return true;
    case 0x00C1u:
        out->base = 'A';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = true;
        return true;
    case 0x00C2u:
        out->base = 'A';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = true;
        return true;
    case 0x00C3u:
        out->base = 'A';
        out->diacritic = BitchatDiacriticTilde;
        out->is_upper = true;
        return true;
    case 0x00C7u:
        out->base = 'C';
        out->diacritic = BitchatDiacriticCedilla;
        out->is_upper = true;
        return true;
    case 0x00C8u:
        out->base = 'E';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = true;
        return true;
    case 0x00C9u:
        out->base = 'E';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = true;
        return true;
    case 0x00CAu:
        out->base = 'E';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = true;
        return true;
    case 0x00CBu:
        out->base = 'E';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = true;
        return true;
    case 0x00CCu:
        out->base = 'I';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = true;
        return true;
    case 0x00CDu:
        out->base = 'I';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = true;
        return true;
    case 0x00CEu:
        out->base = 'I';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = true;
        return true;
    case 0x00CFu:
        out->base = 'I';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = true;
        return true;
    case 0x00D1u:
        out->base = 'N';
        out->diacritic = BitchatDiacriticTilde;
        out->is_upper = true;
        return true;
    case 0x00D2u:
        out->base = 'O';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = true;
        return true;
    case 0x00D3u:
        out->base = 'O';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = true;
        return true;
    case 0x00D4u:
        out->base = 'O';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = true;
        return true;
    case 0x00D5u:
        out->base = 'O';
        out->diacritic = BitchatDiacriticTilde;
        out->is_upper = true;
        return true;
    case 0x00D9u:
        out->base = 'U';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = true;
        return true;
    case 0x00DAu:
        out->base = 'U';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = true;
        return true;
    case 0x00DBu:
        out->base = 'U';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = true;
        return true;
    case 0x00DCu:
        out->base = 'U';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = true;
        return true;
    case 0x00DDu:
        out->base = 'Y';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = true;
        return true;
    case 0x00DFu:
        out->multi = "ss";
        out->is_upper = false;
        return true;

    case 0x00E0u:
        out->base = 'a';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = false;
        return true;
    case 0x00E1u:
        out->base = 'a';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = false;
        return true;
    case 0x00E2u:
        out->base = 'a';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = false;
        return true;
    case 0x00E3u:
        out->base = 'a';
        out->diacritic = BitchatDiacriticTilde;
        out->is_upper = false;
        return true;
    case 0x00E7u:
        out->base = 'c';
        out->diacritic = BitchatDiacriticCedilla;
        out->is_upper = false;
        return true;
    case 0x00E8u:
        out->base = 'e';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = false;
        return true;
    case 0x00E9u:
        out->base = 'e';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = false;
        return true;
    case 0x00EAu:
        out->base = 'e';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = false;
        return true;
    case 0x00EBu:
        out->base = 'e';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = false;
        return true;
    case 0x00ECu:
        out->base = 'i';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = false;
        return true;
    case 0x00EDu:
        out->base = 'i';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = false;
        return true;
    case 0x00EEu:
        out->base = 'i';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = false;
        return true;
    case 0x00EFu:
        out->base = 'i';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = false;
        return true;
    case 0x00F1u:
        out->base = 'n';
        out->diacritic = BitchatDiacriticTilde;
        out->is_upper = false;
        return true;
    case 0x00F2u:
        out->base = 'o';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = false;
        return true;
    case 0x00F3u:
        out->base = 'o';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = false;
        return true;
    case 0x00F4u:
        out->base = 'o';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = false;
        return true;
    case 0x00F5u:
        out->base = 'o';
        out->diacritic = BitchatDiacriticTilde;
        out->is_upper = false;
        return true;
    case 0x00F9u:
        out->base = 'u';
        out->diacritic = BitchatDiacriticGrave;
        out->is_upper = false;
        return true;
    case 0x00FAu:
        out->base = 'u';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = false;
        return true;
    case 0x00FBu:
        out->base = 'u';
        out->diacritic = BitchatDiacriticCircumflex;
        out->is_upper = false;
        return true;
    case 0x00FCu:
        out->base = 'u';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = false;
        return true;
    case 0x00FDu:
        out->base = 'y';
        out->diacritic = BitchatDiacriticAcute;
        out->is_upper = false;
        return true;
    case 0x00FFu:
        out->base = 'y';
        out->diacritic = BitchatDiacriticUmlaut;
        out->is_upper = false;
        return true;

    /* Common phone smart punctuation & spaces */
    case 0x00A0u:
        out->base = ' ';
        return true; /* NBSP */
    case 0x00B0u:
        out->base = 'o';
        return true; /* degree sign */
    case 0x2013u:
        out->base = '-';
        return true; /* en dash */
    case 0x2014u:
        out->base = '-';
        return true; /* em dash */
    case 0x2018u:
        out->base = '\'';
        return true; /* left single quote */
    case 0x2019u:
        out->base = '\'';
        return true; /* right single quote */
    case 0x201Cu:
        out->base = '"';
        return true; /* left double quote */
    case 0x201Du:
        out->base = '"';
        return true; /* right double quote */
    case 0x2026u:
        out->multi = "...";
        return true; /* ellipsis */
    default:
        return false;
    }
}
