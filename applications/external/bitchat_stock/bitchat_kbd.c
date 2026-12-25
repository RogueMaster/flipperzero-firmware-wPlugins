#include "bitchat_kbd.h"
#include "bitchat_utf8.h"

#include <string.h>

static void reset_utf8(BitchatKbdState* st) {
    st->utf8_len = 0;
    st->utf8_expected = 0;
}

void bitchat_kbd_init(BitchatKbdState* st) {
    if(!st) return;
    memset(st, 0, sizeof(*st));
}

void bitchat_kbd_clear(BitchatKbdState* st) {
    if(!st) return;
    st->len = 0;
    st->buf[0] = '\0';
    st->esc_state = BitchatEscIdle;
    reset_utf8(st);
}

static BitchatKbdEvent handle_common_byte(
    BitchatKbdState* st,
    uint8_t byte,
    char* out_submit,
    size_t out_submit_cap) {
    /* Continue an in-progress multi-byte UTF-8 sequence */
    if(st->utf8_expected > 0) {
        if((byte & 0xC0u) == 0x80u) {
            st->utf8_buf[st->utf8_len++] = byte;
            if(st->utf8_len == st->utf8_expected) {
                char tmp[5];
                memcpy(tmp, st->utf8_buf, st->utf8_len);
                tmp[st->utf8_len] = '\0';
                uint32_t cp = 0;
                size_t dec = bitchat_utf8_decode(tmp, &cp);
                uint8_t seq_len = st->utf8_len;
                reset_utf8(st);
                if(dec == seq_len && cp != 0xFFFDu && st->len + seq_len <= BITCHAT_KBD_MAX_LEN) {
                    memcpy(st->buf + st->len, tmp, seq_len);
                    st->len += seq_len;
                    st->buf[st->len] = '\0';
                    return BitchatKbdEventChanged;
                }
            }
            return BitchatKbdEventNone;
        }
        /* Unexpected byte aborts partial UTF-8 and falls through to normal handling */
        reset_utf8(st);
    }

    if(byte == 0x08 || byte == 0x7F) {
        if(st->len > 0) {
            size_t del = bitchat_utf8_prev_char_len(st->buf, st->len);
            if(del > st->len) del = st->len;
            st->len -= del;
            st->buf[st->len] = '\0';
            return BitchatKbdEventChanged;
        }
        return BitchatKbdEventNone;
    }

    if(byte == '\r' || byte == '\n') {
        if(st->len == 0) return BitchatKbdEventNone;
        if(out_submit && out_submit_cap > 0) {
            bitchat_utf8_truncate_bytes(st->buf, st->len, out_submit, out_submit_cap);
        }
        st->len = 0;
        st->buf[0] = '\0';
        return BitchatKbdEventSubmit;
    }

    if(byte >= 0x20 && byte <= 0x7E) {
        if(st->len < BITCHAT_KBD_MAX_LEN) {
            st->buf[st->len++] = (char)byte;
            st->buf[st->len] = '\0';
            return BitchatKbdEventChanged;
        }
        return BitchatKbdEventNone;
    }

    /* Leading byte of a multi-byte UTF-8 sequence */
    if(byte >= 0xC2u && byte <= 0xDFu) {
        st->utf8_buf[0] = byte;
        st->utf8_len = 1;
        st->utf8_expected = 2;
        return BitchatKbdEventNone;
    }
    if(byte >= 0xE0u && byte <= 0xEFu) {
        st->utf8_buf[0] = byte;
        st->utf8_len = 1;
        st->utf8_expected = 3;
        return BitchatKbdEventNone;
    }
    if(byte >= 0xF0u && byte <= 0xF4u) {
        st->utf8_buf[0] = byte;
        st->utf8_len = 1;
        st->utf8_expected = 4;
        return BitchatKbdEventNone;
    }

    return BitchatKbdEventNone;
}

BitchatKbdEvent bitchat_kbd_feed_cardkb(
    BitchatKbdState* st,
    uint8_t byte,
    char* out_submit,
    size_t out_submit_cap) {
    if(!st || byte == 0x00) return BitchatKbdEventNone;

    if(byte == 0x1B) {
        bool had = (st->len > 0);
        bitchat_kbd_clear(st);
        return had ? BitchatKbdEventCleared : BitchatKbdEventNone;
    }
    if(st->utf8_expected == 0) {
        if(byte == BITCHAT_CARDKB_KEY_UP) return BitchatKbdEventScrollUp;
        if(byte == BITCHAT_CARDKB_KEY_DOWN) return BitchatKbdEventScrollDown;
        if(byte == BITCHAT_CARDKB_KEY_LEFT) return BitchatKbdEventPresetPrev;
        if(byte == BITCHAT_CARDKB_KEY_RIGHT) return BitchatKbdEventPresetNext;
    }

    return handle_common_byte(st, byte, out_submit, out_submit_cap);
}

BitchatKbdEvent bitchat_kbd_feed_uart(
    BitchatKbdState* st,
    uint8_t byte,
    char* out_submit,
    size_t out_submit_cap) {
    if(!st) return BitchatKbdEventNone;

    if(st->esc_state == BitchatEscSeen) {
        if(byte == '[') {
            st->esc_state = BitchatEscBracket;
            return BitchatKbdEventNone;
        }
        /* Standalone ESC followed by another key: clear first, then process byte if not ESC */
        st->esc_state = BitchatEscIdle;
        bool had = (st->len > 0);
        bitchat_kbd_clear(st);
        if(byte == 0x1B) {
            return had ? BitchatKbdEventCleared : BitchatKbdEventNone;
        }
        return handle_common_byte(st, byte, out_submit, out_submit_cap);
    }

    if(st->esc_state == BitchatEscBracket) {
        st->esc_state = BitchatEscIdle;
        if(byte == 'A') return BitchatKbdEventScrollUp;
        if(byte == 'B') return BitchatKbdEventScrollDown;
        if(byte == 'D') return BitchatKbdEventPresetPrev;
        if(byte == 'C') return BitchatKbdEventPresetNext;
        return BitchatKbdEventNone;
    }

    if(byte == 0x1B) {
        reset_utf8(st);
        st->esc_state = BitchatEscSeen;
        return BitchatKbdEventNone;
    }

    return handle_common_byte(st, byte, out_submit, out_submit_cap);
}

BitchatKbdEvent bitchat_kbd_uart_esc_timeout(BitchatKbdState* st) {
    if(!st) return BitchatKbdEventNone;
    if(st->esc_state == BitchatEscSeen) {
        st->esc_state = BitchatEscIdle;
        bool had = (st->len > 0);
        bitchat_kbd_clear(st);
        return had ? BitchatKbdEventCleared : BitchatKbdEventNone;
    }
    return BitchatKbdEventNone;
}
