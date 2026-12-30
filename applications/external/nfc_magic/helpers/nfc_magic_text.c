#include "nfc_magic_text.h"

#include <furi.h>

static void
    nfc_magic_text_hex(char* out, size_t size, const uint8_t* data, size_t length, size_t group) {
    furi_assert(size > 0);
    out[0] = '\0';
    size_t used = 0;
    for(size_t i = 0; i < length && used + 4 <= size; i++) {
        const char* separator = (i && (i % group == 0)) ? " " : "";
        used += snprintf(out + used, size - used, "%s%02X", separator, data[i]);
    }
}

void nfc_magic_text_uid(char* out, size_t size, const uint8_t* uid, size_t uid_len) {
    nfc_magic_text_hex(out, size, uid, uid_len, (uid_len > 7) ? 4 : 1);
}

void nfc_magic_text_uid_short(char* out, size_t size, const uint8_t* uid, size_t uid_len) {
    nfc_magic_text_hex(out, size, uid, uid_len, (uid_len == 7) ? 7 : (uid_len > 7) ? 4 : 1);
}

void nfc_magic_text_uid_end(char* out, size_t size, const uint8_t* uid, size_t uid_len) {
    if(uid_len <= 4) {
        nfc_magic_text_uid_short(out, size, uid, uid_len);
        return;
    }
    strlcpy(out, "..", size);
    nfc_magic_text_hex(out + 2, size - 2, uid + uid_len - 4, 4, 4);
}

const char* nfc_magic_text_unit(bool is_pages, uint16_t count) {
    if(is_pages) return (count == 1) ? "page" : "pages";
    return (count == 1) ? "block" : "blocks";
}

const char* nfc_magic_text_shadow_mode(Gen4ShadowMode mode) {
    switch(mode) {
    case Gen4ShadowModePreWrite:
        return "Pre-write";
    case Gen4ShadowModeRestore:
        return "Restore";
    case Gen4ShadowModeDisabled:
        return "Off";
    case Gen4ShadowModeHighSpeedDisabled:
        return "Off, fast";
    case Gen4ShadowModeSplit:
        return "Split";
    default:
        return "Unknown";
    }
}

const char* nfc_magic_text_direct_write(Gen4DirectWriteBlock0Mode mode) {
    switch(mode) {
    case Gen4DirectWriteBlock0ModeEnabled:
        return "On";
    case Gen4DirectWriteBlock0ModeDisabled:
        return "Off";
    case Gen4DirectWriteBlock0ModeDefault:
        return "Default";
    default:
        return "Unknown";
    }
}
