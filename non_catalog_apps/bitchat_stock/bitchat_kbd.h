#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BITCHAT_KBD_MAX_LEN 160

/* M5Stack CardKB I2C 7-bit address (0x5F -> 8-bit 0xBE for Flipper HAL) */
#define BITCHAT_CARDKB_I2C_ADDR_7BIT 0x5F
#define BITCHAT_CARDKB_I2C_ADDR_8BIT (BITCHAT_CARDKB_I2C_ADDR_7BIT << 1)

/* CardKB special navigation key codes */
#define BITCHAT_CARDKB_KEY_LEFT  0xB4
#define BITCHAT_CARDKB_KEY_UP    0xB5
#define BITCHAT_CARDKB_KEY_DOWN  0xB6
#define BITCHAT_CARDKB_KEY_RIGHT 0xB7

typedef enum {
    BitchatKbdEventNone = 0,
    BitchatKbdEventChanged,
    BitchatKbdEventSubmit,
    BitchatKbdEventCleared,
    BitchatKbdEventScrollUp,
    BitchatKbdEventScrollDown,
    BitchatKbdEventPresetPrev,
    BitchatKbdEventPresetNext,
} BitchatKbdEvent;

typedef enum {
    BitchatEscIdle = 0,
    BitchatEscSeen,
    BitchatEscBracket,
} BitchatEscState;

typedef struct {
    char buf[BITCHAT_KBD_MAX_LEN + 1];
    size_t len;
    BitchatEscState esc_state;
    uint8_t utf8_buf[4];
    uint8_t utf8_len;
    uint8_t utf8_expected;
} BitchatKbdState;

void bitchat_kbd_init(BitchatKbdState* st);
void bitchat_kbd_clear(BitchatKbdState* st);

/* Feed a single raw byte from I2C CardKB (0x5F).
 * If event == BitchatKbdEventSubmit, the submitted text is copied into out_submit (if non-NULL). */
BitchatKbdEvent bitchat_kbd_feed_cardkb(
    BitchatKbdState* st,
    uint8_t byte,
    char* out_submit,
    size_t out_submit_cap);

/* Feed a single raw byte from GPIO UART (115200 8N1 UTF-8 / VT100 arrows).
 * If event == BitchatKbdEventSubmit, the submitted text is copied into out_submit (if non-NULL). */
BitchatKbdEvent bitchat_kbd_feed_uart(
    BitchatKbdState* st,
    uint8_t byte,
    char* out_submit,
    size_t out_submit_cap);

/* Flush pending standalone ESC on UART if no '[' follows within timeout */
BitchatKbdEvent bitchat_kbd_uart_esc_timeout(BitchatKbdState* st);

#ifdef __cplusplus
}
#endif
