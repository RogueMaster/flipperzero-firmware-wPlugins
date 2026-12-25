#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BitchatDiacriticNone = 0,
    BitchatDiacriticRing,       /* degree/ring above: A-ring, a-ring */
    BitchatDiacriticUmlaut,     /* diaeresis/umlaut above: A/O/U/E/I/Y */
    BitchatDiacriticAcute,      /* acute accent above */
    BitchatDiacriticGrave,      /* grave accent above */
    BitchatDiacriticCircumflex, /* circumflex above */
    BitchatDiacriticTilde,      /* tilde above */
    BitchatDiacriticSlash,      /* diagonal stroke: O-slash, o-slash */
    BitchatDiacriticCedilla,    /* cedilla below: C-cedilla, c-cedilla */
} BitchatDiacritic;

typedef struct {
    char base;                  /* Single ASCII base glyph, or '\0' if multi is set */
    const char* multi;          /* Multi-char ASCII expansion (e.g. "AE", "ae", "ss"), or NULL */
    BitchatDiacritic diacritic; /* Diacritic overlay drawn relative to base glyph */
    bool is_upper;              /* True if base glyph is uppercase/tall (7px in FontSecondary) */
} BitchatGlyphDecomp;

/* Decode one UTF-8 codepoint starting at s.
 * Returns byte length consumed (0 if s is NULL or at NUL terminator, 1..4 otherwise).
 * Invalid or truncated sequences yield U+FFFD and consume 1 byte. */
size_t bitchat_utf8_decode(const char* s, uint32_t* out_cp);

/* Return byte length (1..4) of the last UTF-8 codepoint in buf[0..len-1], or 0 if len == 0.
 * If the trailing bytes do not form a valid UTF-8 sequence, returns 1. */
size_t bitchat_utf8_prev_char_len(const char* buf, size_t len);

/* Copy up to max_bytes from src into dst (NUL-terminated, bounded by dst_cap),
 * never splitting a multi-byte UTF-8 sequence. Returns bytes written (excluding NUL). */
size_t bitchat_utf8_truncate_bytes(const char* src, size_t max_bytes, char* dst, size_t dst_cap);

/* Replace ASCII control characters (< 0x20, 0x7F) with spaces in-place while preserving UTF-8. */
void bitchat_utf8_sanitize_inplace(char* s);

/* Decompose a Unicode codepoint into an ASCII base glyph + diacritic (or multi-char ASCII)
 * suitable for rendering with Flipper's ASCII-only FontSecondary.
 * Returns true if the codepoint has a known mapping; false for unknown non-ASCII (caller draws '?'). */
bool bitchat_utf8_decompose(uint32_t cp, BitchatGlyphDecomp* out);

#ifdef __cplusplus
}
#endif
