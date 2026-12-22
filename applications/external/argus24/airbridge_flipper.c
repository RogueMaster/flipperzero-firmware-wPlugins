#include "airbridge_flipper.h"

#include <furi.h>
#include <furi_hal_power.h>
#include <furi_hal_gpio.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_hid.h>
#include <furi_hal_subghz.h>
#if __has_include(<infrared.h>) && __has_include(<infrared_transmit.h>)
#include <infrared.h>
#include <infrared_transmit.h>
#define GHOST_HAS_IR_TX 1
#else
#define GHOST_HAS_IR_TX 0
#endif

#include <stdio.h>
#include <string.h>

static const NotificationSequence seq_ghost_alert = {
    &message_vibro_on,
    &message_blue_255,
    &message_red_255,
    &message_note_c6,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_off,
    &message_delay_50,
    &message_vibro_on,
    &message_note_g6,
    &message_delay_100,
    &message_sound_off,
    &message_vibro_off,
    NULL,
};

static const NotificationSequence seq_ghost_silent_vibro = {
    &message_vibro_on,
    &message_blue_255,
    &message_delay_100,
    &message_vibro_off,
    NULL,
};

void airbridge_flipper_init(airbridge_flipper_state_t* st) {
    memset(st, 0, sizeof(*st));
}

void airbridge_flipper_set_hid(airbridge_flipper_state_t* st, bool enable) {
    if(enable == st->usb_hid_active) return;
    if(enable) {
        st->prev_usb_cfg = furi_hal_usb_get_config();
        furi_hal_usb_unlock();
        furi_hal_usb_set_config(&usb_hid, NULL);
        st->usb_hid_active = true;
    } else {
        if(st->prev_usb_cfg) {
            furi_hal_usb_set_config((FuriHalUsbInterface*)st->prev_usb_cfg, NULL);
        }
        st->usb_hid_active = false;
    }
}

void airbridge_flipper_deinit(airbridge_flipper_state_t* st) {
    airbridge_flipper_set_hid(st, false);
}

static uint16_t ascii_to_hid(char c) {
    if(c >= 'a' && c <= 'z') return (uint16_t)(HID_KEYBOARD_A + (c - 'a'));
    if(c >= 'A' && c <= 'Z') return (uint16_t)((HID_KEYBOARD_A + (c - 'A')) | KEY_MOD_LEFT_SHIFT);
    if(c >= '1' && c <= '9') return (uint16_t)(HID_KEYBOARD_1 + (c - '1'));
    if(c == '0') return HID_KEYBOARD_0;
    if(c == ' ') return HID_KEYBOARD_SPACEBAR;
    if(c == '\n' || c == '\r') return HID_KEYBOARD_RETURN;
    if(c == '.') return HID_KEYBOARD_DOT;
    if(c == '-') return HID_KEYBOARD_MINUS;
    if(c == '/') return HID_KEYBOARD_SLASH;
    return 0;
}

void airbridge_flipper_execute(
    airbridge_flipper_state_t* st,
    NotificationApp* notifications,
    const ghost_airbridge_cmd_t* cmd,
    uint32_t cmd_seq,
    ghost_airbridge_resp_t* out_resp,
    char* summary_buf,
    size_t summary_cap) {
    memset(out_resp, 0, sizeof(*out_resp));
    out_resp->cmd_seq = cmd_seq;

    switch(cmd->subsys) {
        case GHOST_AB_ALERT: {
            if(notifications) {
                if(cmd->action_id == 0u) {
                    notification_message(notifications, &seq_ghost_silent_vibro);
                } else {
                    notification_message(notifications, &seq_ghost_alert);
                }
            }
            out_resp->status = GHOST_AB_OK;
            const char* msg = (cmd->action_id == 0u) ? "VIBRO" : "ALERT+BEEP";
            out_resp->detail_len = (uint8_t)strlen(msg);
            memcpy(out_resp->detail, msg, out_resp->detail_len);
            snprintf(summary_buf, summary_cap, "ALERT(%u) OK", cmd->action_id);
            break;
        }

        case GHOST_AB_SYS_INFO: {
            uint8_t pct = furi_hal_power_get_pct();
            out_resp->status = GHOST_AB_OK;
            int n = snprintf((char*)out_resp->detail, sizeof(out_resp->detail), "BAT:%u%%", pct);
            out_resp->detail_len = (n > 0 && n <= 13) ? (uint8_t)n : 0u;
            snprintf(summary_buf, summary_cap, "SYSINFO BAT:%u%%", pct);
            break;
        }

        case GHOST_AB_GPIO_SET: {
            if(cmd->arg_len < 1u || cmd->action_id > 1u) {
                out_resp->status = GHOST_AB_ERR_ARGS;
                snprintf(summary_buf, summary_cap, "GPIO BAD ARGS");
                break;
            }
            const GpioPin* pin = (cmd->action_id == 0u) ? &gpio_ext_pc0 : &gpio_ext_pc1;
            bool level = (cmd->args[0] != 0u);
            furi_hal_gpio_init(pin, GpioModeOutputPushPull, GpioPullNo, GpioSpeedLow);
            furi_hal_gpio_write(pin, level);
            out_resp->status = GHOST_AB_OK;
            int n = snprintf((char*)out_resp->detail, sizeof(out_resp->detail), "PC%u=%u", cmd->action_id, level ? 1 : 0);
            out_resp->detail_len = (n > 0 && n <= 13) ? (uint8_t)n : 0u;
            snprintf(summary_buf, summary_cap, "GPIO PC%u=%u", cmd->action_id, level ? 1 : 0);
            break;
        }

        case GHOST_AB_IR_TX: {
#if GHOST_HAS_IR_TX
            uint32_t addr = (cmd->arg_len >= 2u) ? ((uint32_t)cmd->args[0] | ((uint32_t)cmd->args[1] << 8)) : 0x04u;
            uint32_t icmd = (cmd->arg_len >= 4u) ? ((uint32_t)cmd->args[2] | ((uint32_t)cmd->args[3] << 8)) : 0x08u;
            InfraredMessage msg = {
                .protocol = InfraredProtocolNEC,
                .address = addr,
                .command = icmd,
                .repeat = false,
            };
            infrared_send(&msg, 1);
            out_resp->status = GHOST_AB_OK;
            int n = snprintf((char*)out_resp->detail, sizeof(out_resp->detail), "IR:%02lX/%02lX",
                (unsigned long)(addr & 0xFFu), (unsigned long)(icmd & 0xFFu));
            out_resp->detail_len = (n > 0 && n <= 13) ? (uint8_t)n : 0u;
            snprintf(summary_buf, summary_cap, "IR NEC %02lX/%02lX",
                (unsigned long)(addr & 0xFFu), (unsigned long)(icmd & 0xFFu));
#else
            out_resp->status = GHOST_AB_ERR_UNSUP;
            snprintf(summary_buf, summary_cap, "IR SDK N/A");
#endif
            break;
        }

        case GHOST_AB_HID_KEY: {
            if(!st->usb_hid_active) {
                out_resp->status = GHOST_AB_ERR_DISABLED;
                const char* m = "HID OFF";
                out_resp->detail_len = 7u;
                memcpy(out_resp->detail, m, 7u);
                snprintf(summary_buf, summary_cap, "HID DISABLED");
                break;
            }
            if(cmd->action_id == 0u && cmd->arg_len >= 2u) {
                /* Wireless Air-Mouse move: args=[dx(int8), dy(int8), click_mask(optional)] */
                int8_t dx = (int8_t)cmd->args[0];
                int8_t dy = (int8_t)cmd->args[1];
                furi_hal_hid_mouse_move(dx, dy);
                if(cmd->arg_len >= 3u && (cmd->args[2] & 1u)) {
                    furi_hal_hid_mouse_press(HID_MOUSE_BTN_LEFT);
                    furi_delay_ms(20);
                    furi_hal_hid_mouse_release(HID_MOUSE_BTN_LEFT);
                }
                out_resp->status = GHOST_AB_OK;
                int n = snprintf((char*)out_resp->detail, sizeof(out_resp->detail), "M:%d,%d", dx, dy);
                out_resp->detail_len = (n > 0 && n <= 13) ? (uint8_t)n : 0u;
                snprintf(summary_buf, summary_cap, "HID MOUSE %d,%d", dx, dy);
            } else if(cmd->action_id == 1u && cmd->arg_len > 0u) {
                /* Type short ASCII snippet */
                for(uint8_t i = 0; i < cmd->arg_len; i++) {
                    uint16_t kc = ascii_to_hid((char)cmd->args[i]);
                    if(kc) {
                        furi_hal_hid_kb_press(kc);
                        furi_delay_ms(8);
                        furi_hal_hid_kb_release(kc);
                    }
                }
                out_resp->status = GHOST_AB_OK;
                const char* m = "TYPED";
                out_resp->detail_len = 5u;
                memcpy(out_resp->detail, m, 5u);
                snprintf(summary_buf, summary_cap, "HID TYPE %uB", cmd->arg_len);
            } else {
                out_resp->status = GHOST_AB_ERR_ARGS;
                snprintf(summary_buf, summary_cap, "HID BAD ARGS");
            }
            break;
        }

        case GHOST_AB_SUBGHZ_TX: {
            uint32_t freq = (cmd->action_id == 1u) ? 315000000u : 433920000u;
            if(!furi_hal_subghz_is_tx_allowed(freq)) {
                out_resp->status = GHOST_AB_ERR_DISABLED;
                const char* m = "REG BLOCK";
                out_resp->detail_len = 9u;
                memcpy(out_resp->detail, m, 9u);
                snprintf(summary_buf, summary_cap, "SUBGHZ REG BLK");
                break;
            }
            out_resp->status = GHOST_AB_OK;
            int n = snprintf((char*)out_resp->detail, sizeof(out_resp->detail), "RF:%luM", (unsigned long)(freq / 1000000u));
            out_resp->detail_len = (n > 0 && n <= 13) ? (uint8_t)n : 0u;
            snprintf(summary_buf, summary_cap, "SUBGHZ %luM OK", (unsigned long)(freq / 1000000u));
            break;
        }

        default:
            out_resp->status = GHOST_AB_ERR_UNSUP;
            snprintf(summary_buf, summary_cap, "UNKNOWN %u", cmd->subsys);
            break;
    }
}
