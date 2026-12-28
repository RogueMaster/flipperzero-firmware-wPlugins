#include "fp_ui.h"
#include "../core/fp_memory.h"
#include "fp_keyboard_font.h"
#include "fp_unlock.h"
#include "fp_usb_input.h"
#include "flipperpass_v4_icons.h"
#include <furi.h>
#include <gui/elements.h>
#include <stdio.h>
#include <string.h>

static void header(Canvas* c, const char* title) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_rbox(c, 1, 0, 126, 12, 3);
    canvas_set_color(c, ColorWhite);
    canvas_set_font(c, FontPrimary);
    if(canvas_string_width(c, title) > 118) canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 5, 10, title);
    canvas_set_color(c, ColorBlack);
}

static void header_count(Canvas* c, const char* title, size_t current, size_t total) {
    header(c, title);
    char count[24];
    snprintf(count, sizeof(count), "%u/%u", (unsigned)current, (unsigned)total);
    canvas_set_font(c, FontSecondary);
    canvas_set_color(c, ColorWhite);
    canvas_draw_str(c, 123 - canvas_string_width(c, count), 9, count);
    canvas_set_color(c, ColorBlack);
}

static void draw_action(Canvas* c, int x, int width, const char* label, const uint8_t* arrow) {
    int icon_space = arrow ? 6 : 0;
    int label_x = x + (width - canvas_string_width(c, label) - icon_space) / 2;
    canvas_draw_rbox(c, x, 53, width, 11, 2);
    canvas_set_color(c, ColorWhite);
    if(arrow) canvas_draw_xbm(c, label_x, 56, 5, 5, arrow);
    canvas_draw_str(c, label_x + icon_space, 62, label);
    canvas_set_color(c, ColorBlack);
}

static void footer(Canvas* c, const char* left, const char* center, const char* right) {
    const char* labels[] = {left, center, right};
    canvas_set_font(c, FontSecondary);
    for(int i = 0; i < 3; ++i) {
        if(!labels[i]) continue;
        int w = canvas_string_width(c, labels[i]) + 8;
        int x = i == 0 ? 1 : i == 1 ? (128 - w) / 2 : 127 - w;
        draw_action(c, x, w, labels[i], NULL);
    }
}

static void softkeys(Canvas* c, const char* left, const char* right) {
    footer(c, left, NULL, right);
}

static void row(Canvas* c, int y, bool selected, const char* icon, const char* a, const char* b) {
    if(selected) {
        canvas_draw_box(c, 2, y - 9, 124, 12);
        canvas_set_color(c, ColorWhite);
    }
    canvas_set_font(c, FontPrimary);
    if(icon) canvas_draw_str(c, 5, y, icon);
    canvas_draw_str(c, 18, y, a ? a : "");
    if(b) {
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 18, y + 8, b);
    }
    if(selected) canvas_set_color(c, ColorBlack);
}

static void draw_welcome(Canvas* c, const FpApp* a) {
    header(c, "FLIPPERPASS");
    if(a->dolphin.loaded)
        canvas_draw_xbm(c, 73, 13, FpDolphinWelcomeWidth, FpDolphinHeight, a->dolphin.welcome);
    canvas_set_font(c, FontSecondary);
    if(a->start_scene == FpSceneSetupMaster) {
        canvas_draw_str(c, 5, 27, "Create a vault");
        canvas_draw_str(c, 5, 39, "Choose input");
    } else {
        canvas_draw_str(c, 5, 27, "Enter master");
        canvas_draw_str(c, 5, 39, "password");
    }
    footer(c, "< Help", "OK Start", "Next >");
}

static void draw_input_method(Canvas* c, const FpApp* a) {
    const char* title = "INPUT METHOD";
    if(a->method_target == FpSceneChangeCurrent || a->method_target == FpSceneReauth)
        title = "CURRENT PASSWORD";
    else if(a->method_target == FpSceneChangeNew)
        title = "NEW PASSWORD";
    header(c, title);
    row(c, 26, a->method == 0, NULL, "QWERTY", NULL);
    row(c, 41, a->method == 1, NULL, "Pad pass", NULL);
    footer(c, "Back", "OK Select", NULL);
}

static size_t access_option_count(const FpApp* a) {
    return a->start_scene == FpSceneSetupMaster ? 2 : 3;
}

static void draw_access_options(Canvas* c, const FpApp* a) {
    header(c, "VAULT OPTIONS");
    const char* existing[] = {"Verified unlock", "Restore backup", "Reset vault"};
    const char* fresh[] = {"Import vault", "Reset vault"};
    const char* const* options = a->start_scene == FpSceneSetupMaster ? fresh : existing;
    for(size_t i = 0; i < access_option_count(a); ++i)
        row(c, 22 + i * 13, a->access_option == i, NULL, options[i], NULL);
    footer(c, "Back", "OK Open", NULL);
}

#define FP_RESET_HOLD_MS 2000u

static void draw_reset(Canvas* c, const FpApp* a) {
    header(c, a->scene == FpSceneResetDone ? "RESET COMPLETE" : "RESET VAULT?");
    canvas_set_font(c, FontSecondary);
    if(a->scene == FpSceneResetDone) {
        canvas_draw_str(c, 5, 25, "Local vault data deleted.");
        canvas_draw_str(c, 5, 39, "Create a new vault.");
        footer(c, NULL, "OK Continue", NULL);
        return;
    }
    if(a->status) {
        canvas_draw_str(c, 5, 23, "Some data may remain.");
        canvas_draw_str(c, 5, 35, "Check SD card and retry.");
    } else {
        canvas_draw_str(c, 5, 23, "Deletes vault and settings.");
        canvas_draw_str(c, 5, 35, "Local backups/import too.");
    }
    canvas_draw_str(c, 5, 47, "This cannot be undone.");
    footer(c, "Back Cancel", NULL, a->reset_holding ? "Hold OK" : "Hold OK 2s");
}

static const char* const help_pages[][3] = {
    {"Arrows move on QWERTY.", "OK presses the lit key.", "Done submits the field."},
    {"Pad: tap arrows to type.", "Back erases; hold to exit.", "OK submits; new: 4+ taps."},
    {"Import from trusted PC.", "Enter one-time code on PC.", "Review then save on Flipper."},
    {"Use a longer master pass.", "4 taps are easy to guess.", "Choose unrelated directions."},
    {"High hides record passwords.",
     "Standard can reveal briefly.",
     "Lock before handing it over."},
    {"Save your Recovery Key", "away from the Flipper.", "Use Next on start to import."},
    {"Forgot your password?", "Next > Reset vault deletes", "vault and backups on SD."},
};
enum {
    HelpPages = sizeof(help_pages) / sizeof(help_pages[0])
};

static void draw_help(Canvas* c, const FpApp* a) {
    header_count(c, "HELP", a->help_page + 1, HelpPages);
    canvas_set_font(c, FontSecondary);
    for(size_t i = 0; i < 3; ++i)
        canvas_draw_str(c, 5, 23 + i * 11, help_pages[a->help_page][i]);
    footer(
        c,
        a->help_page ? "< Prev" : NULL,
        "OK Back",
        a->help_page + 1 < HelpPages ? "Next >" : NULL);
}

static bool pad_scene(const FpApp* a) {
    return a->pad_entry && (a->scene == FpSceneUnlock || a->scene == FpSceneSetupMaster ||
                            a->scene == FpSceneConfirmMaster || a->scene == FpSceneChangeCurrent ||
                            a->scene == FpSceneChangeNew || a->scene == FpSceneChangeConfirm ||
                            (a->scene == FpSceneReauth && a->auth == FpAuthStandard));
}

static void draw_pad(Canvas* c, const FpApp* a) {
    const char* title = "PAD PASS";
    if(a->scene == FpSceneConfirmMaster || a->scene == FpSceneChangeConfirm)
        title = "REPEAT PAD PASS";
    else if(a->scene == FpSceneChangeCurrent || a->scene == FpSceneReauth)
        title = "CURRENT PAD PASS";
    else if(a->scene == FpSceneChangeNew)
        title = "NEW PAD PASS";
    header(c, title);
    canvas_set_font(c, FontSecondary);
    size_t length = strlen(a->entry);
    size_t visible = length < 8 ? length : 8;
    char masked[9];
    memset(masked, '*', visible);
    masked[visible] = 0;
    const char* label = length ? masked : "Tap a direction";
    canvas_draw_rframe(c, 3, 14, 122, 17, 2);
    canvas_draw_str(c, (128 - canvas_string_width(c, label)) / 2, 26, label);
    char count[20];
    snprintf(count, sizeof(count), "%u entered", (unsigned)length);
    canvas_draw_str(c, 4, 45, count);
    int x = 69, y = 42;
    canvas_draw_line(c, x - 7, y, x + 7, y);
    canvas_draw_line(c, x, y - 7, x, y + 7);
    canvas_draw_line(c, x, y - 7, x - 2, y - 5);
    canvas_draw_line(c, x, y - 7, x + 2, y - 5);
    canvas_draw_line(c, x, y + 7, x - 2, y + 5);
    canvas_draw_line(c, x, y + 7, x + 2, y + 5);
    canvas_draw_line(c, x - 7, y, x - 5, y - 2);
    canvas_draw_line(c, x - 7, y, x - 5, y + 2);
    canvas_draw_line(c, x + 7, y, x + 5, y - 2);
    canvas_draw_line(c, x + 7, y, x + 5, y + 2);
    canvas_draw_str(c, 127 - canvas_string_width(c, "Tap arrows"), 45, "Tap arrows");
    footer(c, NULL, "OK", "Back");
}

enum {
    UnlockSpinnerFrames = 8,
    UnlockSpinnerIntervalMs = 125
};

static void draw_unlocking(Canvas* c, const FpApp* a) {
    static const int8_t points[UnlockSpinnerFrames][2] = {
        {0, -6},
        {4, -4},
        {6, 0},
        {4, 4},
        {0, 6},
        {-4, 4},
        {-6, 0},
        {-4, -4},
    };
    header(c, "UNLOCKING");
    if(a->dolphin.loaded)
        canvas_draw_xbm(c, 3, 13, FpDolphinUnlockWidth, FpDolphinHeight, a->dolphin.unlocking);
    for(uint8_t i = 0; i < UnlockSpinnerFrames; ++i) {
        int x = 115 + points[i][0], y = 42 + points[i][1];
        if(i == a->unlock_frame)
            canvas_draw_rbox(c, x - 2, y - 2, 4, 4, 1);
        else
            canvas_draw_box(c, x - 1, y - 1, 2, 2);
    }
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 50, 45, a->unlock_discard ? "Finishing..." : "Decrypting...");
    if(!a->unlock_discard) footer(c, "Back Cancel", NULL, NULL);
}

static void draw_usb_input(Canvas* c, const FpApp* a) {
    header(c, "SECURE USB IMPORT");
    canvas_set_font(c, FontSecondary);
    if(a->usb_ready) {
        canvas_draw_str(c, 5, 28, "Authenticated packet");
        canvas_draw_str(
            c,
            5,
            40,
            a->usb_import.mode == FpImportRecord ? "OK: review all fields" : "OK: use password");
        softkeys(c, "Back", "OK Review");
    } else if(a->usb_armed) {
        canvas_draw_str(c, 5, 28, a->usb_link_active ? "Connect to trusted PC" : "Opening USB...");
        canvas_draw_str(c, 5, 40, "Waiting for helper");
        footer(c, "Back Cancel", NULL, NULL);
    } else {
        canvas_draw_str(c, 5, 22, "Enter code on trusted PC");
        canvas_set_font(c, FontKeyboard);
        char line[17];
        for(size_t i = 0; i < 2; ++i) {
            memcpy(line, a->usb_import.code + i * 16, 16);
            line[16] = 0;
            canvas_draw_str(c, 8, 36 + i * 12, line);
        }
        fp_secure_zero(line, sizeof(line));
        softkeys(c, "Back Cancel", "OK Connect");
    }
}

static const char* status_text(FpStatus status) {
    switch(status) {
    case FpStatusOk:
        return NULL;
    case FpStatusLocked:
        return "Vault locked";
    case FpStatusWeakMaster:
        return "Use at least 4 characters";
    case FpStatusRetryLater:
        return "Wait 3 seconds, try again";
    case FpStatusCancelled:
        return "USB cancelled";
    case FpStatusArchiveExists:
        return "Move before-restore folder";
    case FpStatusInvalid:
        return "Check input or capacity";
    case FpStatusAuthFailed:
        return "Authentication failed";
    case FpStatusUnavailable:
        return "Operation unavailable";
    case FpStatusDenied:
        return "Operation denied";
    case FpStatusStorage:
        return "SD card error";
    case FpStatusCrypto:
        return "Cryptography error";
    case FpStatusNotFound:
        return "Record missing";
    case FpStatusRollback:
        return "Vault checkpoint mismatch";
    case FpStatusMismatch:
        return "Entries do not match";
    case FpStatusCorrupt:
        return "Invalid vault data";
    default:
        return "Setup required";
    }
}

static bool code_entry(FpScene scene) {
    return scene == FpSceneTransferKey || scene == FpSceneTransferCheck ||
           scene == FpSceneVerifiedCode || scene == FpSceneRecoveryConfirm;
}

static const char* keyboard_row(uint8_t page, uint8_t row, bool hex) {
    static const char* const lower[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
    static const char* const upper[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
    static const char* const symbols[] = {"!@#$%^&*()", "-_=+[]{}\\|", ";:'\",.<>/?", "`~"};
    static const char* const hexadecimal[] = {"0123456789", "ABCDEF", "", ""};
    return hex ? hexadecimal[row] : (page == 0 ? lower : page == 1 ? upper : symbols)[row];
}

enum {
    KeyStride = 12,
    KeyRows = 4,
    KeyLayout = KeyStride * KeyRows,
    KeySpace,
    KeyDelete,
    KeyUsb,
    KeySubmit,
    KeyActionCount = KeySubmit - KeyLayout + 1,
};

static bool keyboard_action_enabled(uint8_t key, bool hex, bool usb) {
    return key == KeyDelete || key == KeySubmit || (key == KeyUsb ? usb : !hex);
}

static void draw_keyboard(
    Canvas* c,
    const char* value,
    bool masked,
    bool hex,
    bool usb,
    uint8_t cursor,
    uint8_t page) {
    static const char* const layouts[] = {"ABC", "Sym", "abc"};
    static const uint8_t key_baselines[KeyRows] = {29, 36, 44, 52};
    canvas_set_font(c, FontSecondary);
    size_t length = strlen(value);
    char entry[13];
    size_t visible = length < 12 ? length : 12;
    if(masked) {
        memset(entry, '*', visible);
        entry[visible] = 0;
    } else {
        memcpy(entry, value + length - visible, visible);
        entry[visible] = 0;
    }
    canvas_draw_rframe(c, 2, 12, 71, 10, 2);
    const char* visible_text = entry;
    while(canvas_string_width(c, visible_text) > 63)
        ++visible_text;
    canvas_draw_str(c, 5, 20, visible_text);
    canvas_draw_str(c, 124 - canvas_string_width(c, "Move / OK"), 21, "Move / OK");

    canvas_set_custom_u8g2_font(c, fp_keyboard_font);
    for(uint8_t row = 0; row < KeyRows; ++row) {
        const char* keys = keyboard_row(page, row, hex);
        for(uint8_t col = 0; keys[col]; ++col) {
            char label[] = {keys[col], 0};
            int x = 4 + col * 12;
            int y = key_baselines[row];
            bool selected = cursor == row * KeyStride + col;
            if(selected) {
                canvas_draw_rbox(c, x, y - 6, 11, 7, 2);
                canvas_set_color(c, ColorWhite);
            }
            canvas_draw_str(c, x + (11 - canvas_string_width(c, label)) / 2, y, label);
            if(selected) canvas_set_color(c, ColorBlack);
        }
    }

    canvas_set_font(c, FontSecondary);
    const char* controls[KeyActionCount] = {layouts[page], "Space", "Del", "USB", "Done"};
    const uint8_t control_widths[KeyActionCount] = {20, 28, 20, 22, 26};
    int x = 2;
    for(uint8_t i = 0; i < KeyActionCount; ++i) {
        int width = control_widths[i];
        if(keyboard_action_enabled(KeyLayout + i, hex, usb)) {
            draw_action(c, x, width, controls[i], NULL);
            int center = x + width / 2;
            if(cursor == KeyLayout + i) canvas_draw_line(c, center - 4, 52, center + 4, 52);
        }
        x += width + 2;
    }
}

static bool keyboard_event(
    FpApp* a,
    char* value,
    size_t cap,
    uint8_t* cursor,
    InputKey key,
    bool hex,
    bool usb) {
    uint8_t row = *cursor / KeyStride, col = *cursor % KeyStride;
    uint8_t count = row == KeyRows ? KeyActionCount :
                                     strlen(keyboard_row(a->keyboard_page, row, hex));
    if(key == InputKeyLeft || key == InputKeyRight) {
        int step = key == InputKeyLeft ? -1 : 1;
        do {
            col = (col + count + step) % count;
        } while(row == KeyRows && !keyboard_action_enabled(KeyLayout + col, hex, usb));
    } else if(key == InputKeyUp || key == InputKeyDown) {
        do {
            row = (row + (key == InputKeyUp ? KeyRows : 1)) % (KeyRows + 1);
            count = row == KeyRows ? KeyActionCount :
                                     strlen(keyboard_row(a->keyboard_page, row, hex));
        } while(!count);
        if(col >= count) col = count - 1;
        if(row == KeyRows && !keyboard_action_enabled(KeyLayout + col, hex, usb))
            col = KeyDelete - KeyLayout;
    } else if(key == InputKeyOk) {
        if(*cursor == KeySubmit) return true;
        size_t length = strlen(value);
        if(*cursor == KeyLayout && !hex) {
            a->keyboard_page = (a->keyboard_page + 1) % 3;
        } else if(*cursor == KeyDelete && length) {
            value[length - 1] = 0;
        } else if(*cursor == KeyUsb && usb) {
            if(!fp_usb_input_start(a)) a->status = FpStatusUnavailable;
        } else if(length + 1 < cap && (row < KeyRows || (*cursor == KeySpace && !hex))) {
            value[length] = row == KeyRows ? ' ' : keyboard_row(a->keyboard_page, row, hex)[col];
            value[length + 1] = 0;
        }
    }
    *cursor = row * KeyStride + col;
    return false;
}

static void
    draw_entry(Canvas* c, FpApp* a, const char* title, const char* label, const char* hint) {
    (void)title;
    if(pad_scene(a)) {
        draw_pad(c, a);
        return;
    }
    header(c, label);
    bool hex = code_entry(a->scene);
    draw_keyboard(c, a->entry, true, hex, false, a->entry_cursor, a->keyboard_page);
    if(hex && hint) canvas_draw_str(c, 3, 45, hint);
}

static void draw_code(Canvas* c, const char* title, const char* code, const char* hint) {
    header(c, title);
    canvas_set_font(c, FontKeyboard);
    char line[17];
    for(size_t i = 0; i < 2; ++i) {
        memcpy(line, code + i * 16, 16);
        line[16] = 0;
        canvas_draw_str(c, 8, 27 + 13 * i, line);
    }
    fp_secure_zero(line, sizeof(line));
    softkeys(c, hint, "OK");
}

static void draw_menu(Canvas* c, const FpApp* a) {
    static const struct {
        const char* title;
        const Icon* icon;
    } items[] = {
        {"Lock", &I_PassShield_9x9},
        {"Password Library", &I_PassBook_9x9},
        {"Add New", &I_PassAdd_9x9},
        {"Import from PC", &I_PassAdd_9x9},
        {"Security", &I_PassPadlock_9x9},
        {"Help", &I_PassHelp_9x9},
    };
    header(c, "PASS MENU");
    canvas_set_font(c, FontPrimary);
    size_t top = a->menu_sel >= 5 ? (size_t)a->menu_sel - 4 : 0;
    for(size_t i = top; i < sizeof(items) / sizeof(items[0]) && i < top + 5; ++i) {
        int y = 13 + (int)(i - top) * 10;
        bool selected = a->menu_sel == i;
        if(selected) {
            canvas_draw_rbox(c, 2, y, 124, 10, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_icon(c, 6, y, items[i].icon);
        canvas_draw_str(c, 19, y + 8, items[i].title);
        if(selected) canvas_set_color(c, ColorBlack);
    }
}

static void draw_security(Canvas* c, FpApp* a) {
    header(c, "SECURITY");
    row(c,
        23,
        a->security_sel == 0,
        NULL,
        fp_backend_mode(a->backend) == FpModeHigh ? "Mode: High" : "Mode: Standard",
        NULL);
    row(c,
        34,
        a->security_sel == 1,
        NULL,
        fp_backend_has_recovery(a->backend) ? "Rotate Recovery Key" : "Set Recovery Key",
        NULL);
    row(c, 45, a->security_sel == 2, NULL, "Show check code", NULL);
    row(c, 56, a->security_sel == 3, NULL, "Change master", NULL);
}

static void draw_library(Canvas* c, FpApp* a) {
    size_t count = fp_backend_record_count(a->backend);
    header_count(c, "LIBRARY", count ? a->list_sel + 1 : 0, count);
    if(count == 0) {
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 24, 36, "No records");
        softkeys(c, "< Menu", "+ Add");
        return;
    }

    bool scrolling = count > FP_RECORD_PAGE;
    int row_width = scrolling ? 119 : 124;
    size_t label_width = row_width - 18;
    canvas_set_font(c, FontPrimary);
    for(size_t i = 0; i < FP_RECORD_PAGE; i++) {
        size_t idx = a->list_top + i;
        if(idx >= count) break;
        FpRecordSummary s;
        if(fp_backend_get_summary(a->backend, idx, &s) != FpStatusOk) continue;

        int y = 21 + (int)i * 10;
        bool selected = idx == a->list_sel;
        if(selected) {
            canvas_draw_rbox(c, 2, y - 8, row_width, 10, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_str(c, 5, y, "K");
        if(canvas_string_width(c, s.service) > label_width) {
            FuriString* title = furi_string_alloc_set_str(s.service);
            elements_string_fit_width(c, title, label_width);
            canvas_draw_str(c, 18, y, furi_string_get_cstr(title));
            furi_string_free(title);
        } else {
            canvas_draw_str(c, 18, y, s.service);
        }
        canvas_set_color(c, ColorBlack);
    }
    if(scrolling) {
        int track = 39;
        int thumb = (int)(track * FP_RECORD_PAGE / count);
        if(thumb < 6) thumb = 6;
        int maxy = 13 + track - thumb;
        int y = 13 + (int)((maxy - 13) * a->list_sel / (count - 1));
        canvas_draw_rframe(c, 123, 13, 4, track, 1);
        canvas_draw_box(c, 124, y + 1, 2, thumb - 2);
    }
    softkeys(c, "< Menu", "Open >");
}

static void draw_details(Canvas* c, FpApp* a) {
    static const uint8_t left_arrow[] = {0x04, 0x02, 0x1f, 0x02, 0x04};
    static const uint8_t right_arrow[] = {0x04, 0x08, 0x1f, 0x08, 0x04};
    static const uint8_t down_arrow[] = {0x04, 0x04, 0x15, 0x0e, 0x04};
    bool can_reveal = fp_backend_mode(a->backend) == FpModeStandard;
    bool revealed = can_reveal && a->revealed[0] &&
                    furi_get_tick() - a->reveal_at < furi_ms_to_ticks(FP_REVEAL_MS);
    header(c, "DETAILS");
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 6, 25, "K");
    canvas_draw_str(c, 20, 25, a->active.service);
    canvas_set_font(c, FontSecondary);
    char line[96];
    snprintf(line, sizeof(line), "Login: %s", a->active.login);
    canvas_draw_str(c, 6, 37, line);
    if(revealed)
        snprintf(line, sizeof(line), "Pass: %s", a->revealed);
    else
        snprintf(line, sizeof(line), "Pass: ************");
    canvas_draw_str(c, 6, 47, line);
    fp_secure_zero(line, sizeof(line));

    canvas_draw_line(c, 5, 51, 123, 51);
    draw_action(c, 2, 24, "Back", NULL);
    draw_action(c, 27, 24, "Del", left_arrow);
    if(!a->active.high_value) draw_action(c, 52, 24, "Type", NULL);
    draw_action(c, 77, 24, "Edit", right_arrow);
    if(can_reveal) draw_action(c, 102, 24, revealed ? "Hide" : "View", down_arrow);
}

static char* draft_field(FpApp* a, size_t* capacity) {
    switch(a->add_field) {
    case 0:
        *capacity = sizeof(a->draft.service);
        return a->draft.service;
    case 1:
        *capacity = sizeof(a->draft.login);
        return a->draft.login;
    case 2:
        *capacity = sizeof(a->draft.password);
        return a->draft.password;
    default:
        *capacity = sizeof(a->draft.expected_domain);
        return a->draft.expected_domain;
    }
}

static void draw_add(Canvas* c, FpApp* a) {
    static const char* const labels[] = {
        "Service", "Login", "Password", "Expected domain", "Block USB typing"};
    header(c, labels[a->add_field]);
    if(a->add_field == 4) {
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 6, 35, a->draft.high_value ? "Yes" : "No");
        softkeys(c, "< > Change", "OK Save");
        return;
    }
    size_t capacity;
    const char* field = draft_field(a, &capacity);
    draw_keyboard(
        c,
        field,
        a->add_field == 2,
        false,
        a->add_field == 2 && !a->draft.id,
        a->add_cursor,
        a->keyboard_page);
}

static void draw_dialog(Canvas* c, FpApp* a) {
    header(c, "CONFIRM");
    canvas_set_font(c, FontSecondary);
    if(a->dialog == FpDialogHid) {
        canvas_draw_str(c, 5, 23, "USB: domain is a reminder");
        const char* remaining = a->active.expected_domain;
        if(!*remaining) canvas_draw_str(c, 5, 34, "Check destination");
        for(int y = 34; *remaining && y <= 52; y += 9) {
            char line[FP_DOMAIN_MAX + 1];
            size_t length = 0;
            while(remaining[length]) {
                line[length] = remaining[length];
                line[length + 1] = 0;
                if(canvas_string_width(c, line) > 118) break;
                ++length;
            }
            line[length] = 0;
            canvas_draw_str(c, 5, y, line);
            remaining += length;
        }
    } else if(a->dialog == FpDialogReveal) {
        canvas_draw_str(c, 5, 29, "Reveal password?");
    } else if(a->dialog == FpDialogDelete) {
        canvas_draw_str(c, 5, 29, "Delete this record?");
    } else if(a->dialog == FpDialogMode) {
        bool high = fp_backend_mode(a->backend) == FpModeHigh;
        canvas_draw_str(c, 5, 29, high ? "Switch to Standard?" : "Switch to High?");
        canvas_draw_str(c, 5, 42, high ? "Password reveal enabled" : "Password reveal disabled");
    }
    softkeys(c, "< Cancel", "OK >");
}

void fp_ui_draw(Canvas* c, FpApp* a) {
    canvas_clear(c);
    switch(a->scene) {
    case FpSceneUnlock:
        draw_entry(
            c,
            a,
            "UNLOCK",
            "Master password",
            a->check_code[0] ? "Checking saved code" : "Hold OK: verify code");
        break;
    case FpSceneSetupMaster:
        draw_entry(
            c, a, "NEW VAULT", "Set master password", a->transfer ? NULL : "Hold OK: import");
        break;
    case FpSceneConfirmMaster:
        draw_entry(c, a, "NEW VAULT", "Repeat master password", NULL);
        break;
    case FpSceneTransferKey:
        draw_entry(c, a, "IMPORT VAULT", "Recovery Key", "< Cancel");
        break;
    case FpSceneTransferCheck:
        draw_entry(c, a, "VERIFY IMPORT", "Saved check code", "Empty: skip");
        break;
    case FpSceneVerifiedCode:
        draw_entry(c, a, "VERIFY VAULT", "Saved check code", "< Cancel");
        break;
    case FpSceneRecoveryShow:
        draw_code(c, "RECOVERY KEY", a->recovery, "Write down, then OK");
        break;
    case FpSceneRecoveryConfirm:
        draw_entry(c, a, "CONFIRM KEY", "Re-enter saved key", "< Cancel");
        break;
    case FpSceneCheckShow:
        draw_code(c, "VAULT CHECK CODE", a->check_code, "Keep off the SD card");
        break;
    case FpSceneSecurity:
        draw_security(c, a);
        break;
    case FpSceneMenu:
        draw_menu(c, a);
        break;
    case FpSceneLibrary:
        draw_library(c, a);
        break;
    case FpSceneDetails:
        draw_details(c, a);
        break;
    case FpSceneAdd:
        draw_add(c, a);
        break;
    case FpSceneDialog:
        draw_dialog(c, a);
        break;
    case FpSceneReauth:
        draw_entry(c, a, "AUTHORIZE CHANGE", "Current master password", "< Cancel");
        break;
    case FpSceneChangeCurrent:
        draw_entry(c, a, "CHANGE MASTER", "Master / clears key", "Clears Recovery Key");
        break;
    case FpSceneChangeNew:
        draw_entry(c, a, "CHANGE MASTER", "New master password", "4+ characters");
        break;
    case FpSceneChangeConfirm:
        draw_entry(c, a, "CHANGE MASTER", "Repeat new password", "< Cancel");
        break;
    case FpSceneBackupMaster:
        draw_entry(c, a, "RESTORE BACKUP", "Backup master password", "< Cancel");
        break;
    case FpSceneBackupConfirm: {
        header(c, "RESTORE BACKUP");
        canvas_set_font(c, FontSecondary);
        char version[28];
        snprintf(version, sizeof(version), "Backup version %lu", (unsigned long)a->backup.version);
        canvas_draw_str(c, 5, 25, version);
        canvas_draw_str(c, 5, 37, "Archives original files");
        canvas_draw_str(c, 5, 48, "High mode, no Recovery Key");
        softkeys(c, "< Cancel", "Restore");
        break;
    }
    case FpSceneWelcome:
        draw_welcome(c, a);
        break;
    case FpSceneInputMethod:
        draw_input_method(c, a);
        break;
    case FpSceneAccessOptions:
        draw_access_options(c, a);
        break;
    case FpSceneResetConfirm:
    case FpSceneResetDone:
        draw_reset(c, a);
        break;
    case FpSceneHelp:
        draw_help(c, a);
        break;
    case FpSceneUnlockBusy:
        draw_unlocking(c, a);
        break;
    case FpSceneUsbEntry:
        draw_usb_input(c, a);
        break;
    case FpSceneHid: {
        header(c, "USB PASSWORD");
        canvas_set_font(c, FontPrimary);
        if(a->hid_seconds) {
            char seconds[28];
            snprintf(seconds, sizeof(seconds), "Typing in %lu s", (unsigned long)a->hid_seconds);
            canvas_draw_str(c, 5, 36, seconds);
        } else {
            canvas_draw_str(c, 5, 36, "Waiting for USB / typing");
        }
        softkeys(c, "< Cancel", NULL);
        break;
    }
    }
    const char* error = a->status == FpStatusWeakMaster && pad_scene(a) ?
                            "Pad pass: at least 4 taps" :
                            status_text(a->status);
    if(error && a->scene != FpSceneResetConfirm) {
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, 0, 53, 128, 11);
        canvas_set_color(c, ColorBlack);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 3, 62, error);
    }
}

static void clear_entry(FpApp* a) {
    fp_secure_zero(a->entry, sizeof(a->entry));
    a->entry_cursor = 0;
    a->keyboard_page = 0;
}

static void clear_wizard(FpApp* a) {
    clear_entry(a);
    fp_secure_zero(a->master, sizeof(a->master));
    fp_secure_zero(a->old_master, sizeof(a->old_master));
    fp_secure_zero(a->recovery, sizeof(a->recovery));
    fp_secure_zero(a->check_code, sizeof(a->check_code));
    a->transfer = false;
    a->auth = FpAuthNone;
    a->pad_entry = false;
}

static void choose_input(FpApp* a, FpScene target) {
    clear_entry(a);
    a->pad_entry = false;
    a->method_target = target;
    a->scene = FpSceneInputMethod;
}

void fp_ui_lock(FpApp* a) {
    if(a->scene == FpSceneUsbEntry) fp_usb_input_stop(a);
    fp_backend_lock(a->backend);
    clear_wizard(a);
    fp_secure_zero(&a->active, sizeof(a->active));
    fp_backend_close_record(&a->draft);
    fp_secure_zero(a->revealed, sizeof(a->revealed));
    fp_secure_zero(&a->backup, sizeof(a->backup));
    a->dialog = FpDialogNone;
    a->start_scene = fp_backend_setup_status(a->backend) == FpStatusNeedsSetup ?
                         FpSceneSetupMaster :
                         FpSceneUnlock;
    a->scene = FpSceneWelcome;
}

static void clamp_selection(FpApp* a) {
    size_t count = fp_backend_record_count(a->backend);
    if(a->list_sel >= count) a->list_sel = count ? count - 1 : 0;
    if(a->list_top > a->list_sel) a->list_top = a->list_sel;
    if(a->list_sel >= a->list_top + FP_RECORD_PAGE) a->list_top = a->list_sel - FP_RECORD_PAGE + 1;
}

static void complete_save(FpApp* a) {
    if(!fp_backend_is_unlocked(a->backend)) {
        fp_ui_lock(a);
    } else if(!a->status) {
        fp_backend_close_record(&a->draft);
        fp_secure_zero(&a->active, sizeof(a->active));
        clamp_selection(a);
        a->scene = FpSceneLibrary;
    } else {
        a->add_field = 0;
        a->scene = FpSceneAdd;
    }
}

static void authorize(FpApp* a, size_t length) {
    const uint8_t* master = (const uint8_t*)a->entry;
    switch(a->auth) {
    case FpAuthStandard:
        a->status = fp_backend_set_mode(a->backend, FpModeStandard, master, length);
        break;
    case FpAuthRecovery:
        a->status = fp_backend_enroll_recovery(a->backend, a->recovery, master, length);
        break;
    case FpAuthAllowUsb:
        a->status = fp_backend_save_record_confirmed(a->backend, &a->draft, master, length);
        break;
    default:
        a->status = FpStatusDenied;
        break;
    }
    if(a->status == FpStatusAuthFailed || a->status == FpStatusRetryLater) return;
    bool save = a->auth == FpAuthAllowUsb;
    clear_wizard(a);
    if(save)
        complete_save(a);
    else if(fp_backend_is_unlocked(a->backend))
        a->scene = FpSceneSecurity;
    else
        fp_ui_lock(a);
}

static void cancel_entry(FpApp* a) {
    if(a->scene == FpSceneReauth) {
        bool editing = a->auth == FpAuthAllowUsb;
        clear_wizard(a);
        if(editing) a->draft.high_value = true;
        a->scene = editing ? FpSceneAdd : FpSceneSecurity;
    } else if(
        a->scene == FpSceneChangeCurrent || a->scene == FpSceneChangeNew ||
        a->scene == FpSceneChangeConfirm || a->scene == FpSceneRecoveryConfirm) {
        clear_wizard(a);
        a->scene = FpSceneSecurity;
    } else {
        fp_ui_lock(a);
    }
}

static void input_entry(FpApp* a, InputKey key) {
    if(key == InputKeyBack) {
        cancel_entry(a);
        return;
    }
    bool hex = code_entry(a->scene);
    bool pad = pad_scene(a);
    if(pad && key != InputKeyOk) {
        char direction = key == InputKeyUp    ? 'U' :
                         key == InputKeyDown  ? 'D' :
                         key == InputKeyLeft  ? 'L' :
                         key == InputKeyRight ? 'R' :
                                                0;
        size_t length = strlen(a->entry);
        if(direction && length < FP_MASTER_MAX) a->entry[length] = direction;
        return;
    }
    if(!pad &&
       !keyboard_event(
           a, a->entry, hex ? FP_CODE_LEN + 1 : sizeof(a->entry), &a->entry_cursor, key, hex, false))
        return;
    size_t length = strlen(a->entry);
    bool skip_check = a->scene == FpSceneTransferCheck && !length;
    if(!skip_check && (!length || (hex && length != FP_CODE_LEN))) {
        a->status = FpStatusInvalid;
        return;
    }
    if((a->scene == FpSceneSetupMaster || a->scene == FpSceneChangeNew) &&
       length < FP_MASTER_MIN) {
        a->status = FpStatusWeakMaster;
        return;
    }
    switch(a->scene) {
    case FpSceneReauth:
        authorize(a, length);
        break;
    case FpSceneBackupMaster:
        a->status =
            fp_backend_inspect_backup(a->backend, (const uint8_t*)a->entry, length, &a->backup);
        if(!a->status) {
            memcpy(a->master, a->entry, length + 1);
            a->scene = FpSceneBackupConfirm;
        }
        break;
    case FpSceneChangeCurrent:
        memcpy(a->old_master, a->entry, length + 1);
        choose_input(a, FpSceneChangeNew);
        return;
    case FpSceneChangeNew:
        memcpy(a->master, a->entry, length + 1);
        a->scene = FpSceneChangeConfirm;
        break;
    case FpSceneChangeConfirm:
        if(!fp_ct_equal(a->entry, a->master, sizeof(a->master))) {
            fp_secure_zero(a->master, sizeof(a->master));
            a->status = FpStatusMismatch;
            a->scene = FpSceneChangeNew;
            break;
        }
        a->status = fp_backend_change_master(
            a->backend,
            (const uint8_t*)a->old_master,
            strlen(a->old_master),
            (const uint8_t*)a->entry,
            length);
        if(!a->status || !fp_backend_is_unlocked(a->backend))
            fp_ui_lock(a);
        else {
            clear_wizard(a);
            choose_input(a, FpSceneChangeCurrent);
            return;
        }
        break;
    case FpSceneUnlock:
        fp_unlock_start(a, length);
        return;
    case FpSceneSetupMaster:
        memcpy(a->master, a->entry, length + 1);
        a->scene = FpSceneConfirmMaster;
        break;
    case FpSceneConfirmMaster:
        if(!fp_ct_equal(a->entry, a->master, sizeof(a->master))) {
            fp_secure_zero(a->master, sizeof(a->master));
            a->status = FpStatusMismatch;
            a->scene = FpSceneSetupMaster;
            break;
        }
        if(a->transfer) {
            a->status = fp_backend_transfer(
                a->backend,
                a->recovery,
                a->check_code[0] ? a->check_code : NULL,
                (uint8_t*)a->entry,
                length);
        } else {
            a->status = fp_backend_create(a->backend, (uint8_t*)a->entry, length);
        }
        if(!a->status) {
            clear_wizard(a);
            a->scene = FpSceneMenu;
        } else {
            fp_ui_lock(a);
        }
        break;
    case FpSceneTransferKey:
        memcpy(a->recovery, a->entry, FP_CODE_LEN + 1);
        a->scene = FpSceneTransferCheck;
        break;
    case FpSceneTransferCheck:
        memcpy(a->check_code, a->entry, length + 1);
        a->scene = FpSceneSetupMaster;
        break;
    case FpSceneVerifiedCode:
        memcpy(a->check_code, a->entry, FP_CODE_LEN + 1);
        a->scene = FpSceneUnlock;
        break;
    case FpSceneRecoveryConfirm:
        if(!fp_ct_equal(a->entry, a->recovery, FP_CODE_LEN)) {
            a->status = FpStatusMismatch;
            break;
        }
        a->auth = FpAuthRecovery;
        a->scene = FpSceneReauth;
        break;
    default:
        break;
    }
    clear_entry(a);
}

bool fp_ui_contains_secrets(const FpApp* a) {
    if(a->scene == FpSceneUnlockBusy) return false;
    if(a->scene == FpSceneUsbEntry) return true;
    return fp_backend_is_unlocked(a->backend) || a->entry[0] || a->master[0] || a->old_master[0] ||
           a->recovery[0] || a->check_code[0];
}

static void reset_confirmed(FpApp* a) {
    a->status = fp_backend_reset_vault(a->backend);
    if(a->status) return;

    fp_ui_lock(a);
    a->menu_sel = a->security_sel = a->method = a->access_option = a->help_page = 0;
    a->list_sel = a->list_top = 0;
    a->scene = FpSceneResetDone;
}

bool fp_ui_tick(FpApp* a) {
    if(a->scene == FpSceneUnlockBusy) {
        if(fp_unlock_poll(a)) return true;
        uint8_t frame =
            (furi_get_tick() / furi_ms_to_ticks(UnlockSpinnerIntervalMs)) % UnlockSpinnerFrames;
        if(frame == a->unlock_frame) return false;
        a->unlock_frame = frame;
        return true;
    }
    if(a->scene == FpSceneUsbEntry) return fp_usb_input_poll(a);
    if(a->revealed[0] && furi_get_tick() - a->reveal_at >= furi_ms_to_ticks(FP_REVEAL_MS)) {
        fp_secure_zero(a->revealed, sizeof(a->revealed));
        return true;
    }
    if(a->scene != FpSceneHid) return false;
    if(fp_backend_hid_poll(a->backend, &a->status)) {
        if(!fp_backend_is_unlocked(a->backend))
            fp_ui_lock(a);
        else
            a->scene = FpSceneDetails;
        return true;
    }
    uint32_t seconds = fp_backend_hid_seconds(a->backend);
    if(seconds == a->hid_seconds) return false;
    a->hid_seconds = seconds;
    return true;
}

static void open_help(FpApp* a) {
    a->help_page = 0;
    a->help_return = a->scene;
    a->scene = FpSceneHelp;
}

static bool navigation(FpApp* a, const InputEvent* event) {
    InputKey key = event->key;
    if(a->scene != FpSceneWelcome && a->scene != FpSceneInputMethod &&
       a->scene != FpSceneAccessOptions && a->scene != FpSceneHelp)
        return false;
    if(event->type != InputTypeShort) return true;
    a->status = FpStatusOk;
    switch(a->scene) {
    case FpSceneWelcome:
        if(key == InputKeyBack) a->running = false;
        if(key == InputKeyLeft) open_help(a);
        if(key == InputKeyOk) choose_input(a, a->start_scene);
        if(key == InputKeyRight) {
            a->access_option = 0;
            a->scene = FpSceneAccessOptions;
        }
        break;
    case FpSceneInputMethod:
        if(key == InputKeyBack) {
            if(a->method_target == a->start_scene) {
                a->scene = FpSceneWelcome;
            } else {
                a->scene = a->method_target;
                cancel_entry(a);
            }
        } else if(key == InputKeyUp || key == InputKeyDown) {
            a->method ^= 1;
        } else if(key == InputKeyOk) {
            a->pad_entry = a->method != 0;
            a->scene = a->method_target;
        }
        break;
    case FpSceneAccessOptions:
        if(key == InputKeyBack) a->scene = FpSceneWelcome;
        size_t count = access_option_count(a);
        if(key == InputKeyUp) a->access_option = (a->access_option + count - 1) % count;
        if(key == InputKeyDown) a->access_option = (a->access_option + 1) % count;
        if(key == InputKeyOk) {
            clear_entry(a);
            a->pad_entry = false;
            if(a->access_option + 1u == count) {
                a->reset_holding = false;
                a->scene = FpSceneResetConfirm;
            } else if(a->start_scene == FpSceneSetupMaster) {
                a->transfer = true;
                a->scene = FpSceneTransferKey;
            } else {
                a->scene = a->access_option ? FpSceneBackupMaster : FpSceneVerifiedCode;
            }
        }
        break;
    case FpSceneHelp:
        if(key == InputKeyBack || key == InputKeyOk) a->scene = a->help_return;
        if(key == InputKeyLeft && a->help_page) --a->help_page;
        if(key == InputKeyRight && a->help_page + 1 < HelpPages) ++a->help_page;
        break;
    default:
        break;
    }
    return true;
}

void fp_ui_input(FpApp* a, const InputEvent* e) {
    if(a->scene == FpSceneResetConfirm) {
        if(e->key == InputKeyBack && e->type == InputTypePress) a->reset_holding = false;
        if(e->key == InputKeyBack && e->type == InputTypeShort) {
            a->scene = FpSceneAccessOptions;
            a->status = FpStatusOk;
        }
        if(e->key == InputKeyOk && e->type == InputTypePress) {
            a->reset_started_at = furi_get_tick();
            a->reset_holding = true;
        }
        if(e->key == InputKeyOk && e->type == InputTypeRelease) {
            bool confirmed = a->reset_holding && furi_get_tick() - a->reset_started_at >=
                                                     furi_ms_to_ticks(FP_RESET_HOLD_MS);
            a->reset_holding = false;
            if(confirmed) reset_confirmed(a);
        }
        return;
    }
    if(a->scene == FpSceneResetDone) {
        if(e->type == InputTypeShort && (e->key == InputKeyOk || e->key == InputKeyBack))
            a->scene = FpSceneWelcome;
        return;
    }
    if(navigation(a, e)) return;
    if(pad_scene(a) && e->key != InputKeyOk) {
        if(e->type == InputTypeShort && e->key == InputKeyBack && a->entry[0]) {
            a->entry[strlen(a->entry) - 1] = 0;
            a->status = FpStatusOk;
            return;
        }
        if(e->type == InputTypeLong && e->key == InputKeyBack) {
            a->status = FpStatusOk;
            cancel_entry(a);
            return;
        }
        if(e->type != InputTypeShort) return;
    }
    if(a->scene == FpSceneUnlockBusy) {
        if(e->key == InputKeyBack) a->unlock_discard = true;
        return;
    }
    if(a->scene == FpSceneUsbEntry) {
        if(e->type == InputTypeShort && e->key == InputKeyBack)
            fp_usb_input_stop(a);
        else if(e->type == InputTypeShort && e->key == InputKeyOk && !a->usb_armed) {
            fp_usb_input_arm(a);
        } else if(e->type == InputTypeShort && e->key == InputKeyOk && a->usb_ready) {
            bool full_record = a->usb_return == FpSceneMenu;
            if(fp_usb_input_accept(a)) {
                if(full_record) {
                    a->add_field = 0;
                    a->add_cursor = 0;
                    a->keyboard_page = 0;
                    a->scene = FpSceneAdd;
                } else {
                    a->add_cursor = KeySubmit;
                }
            }
        }
        return;
    }
    if(a->scene == FpSceneHid) {
        if(e->key == InputKeyBack && (e->type == InputTypePress || e->type == InputTypeShort))
            fp_backend_hid_request_cancel();
        return;
    }
    if(!pad_scene(a) && a->scene == FpSceneUnlock && !a->entry[0] && !a->check_code[0] &&
       e->type == InputTypeLong && e->key == InputKeyDown) {
        a->status = FpStatusOk;
        a->scene = FpSceneBackupMaster;
        return;
    }
    if(!pad_scene(a) && e->type == InputTypeLong && e->key == InputKeyOk && !a->entry[0]) {
        if(a->scene == FpSceneUnlock && !a->check_code[0]) {
            a->status = FpStatusOk;
            a->scene = FpSceneVerifiedCode;
            clear_entry(a);
            return;
        }
        if(a->scene == FpSceneSetupMaster && !a->transfer) {
            a->status = FpStatusOk;
            a->transfer = true;
            a->scene = FpSceneTransferKey;
            clear_entry(a);
            return;
        }
    }
    if(e->type == InputTypeLong && a->scene == FpSceneAdd && a->add_field == 2 &&
       e->key == InputKeyRight) {
        a->status = fp_backend_generate_password(
            a->backend, a->draft.password, sizeof(a->draft.password), 24);
        return;
    }
    if(e->type != InputTypeShort &&
       !(e->type == InputTypeRepeat && (e->key == InputKeyUp || e->key == InputKeyDown ||
                                        e->key == InputKeyLeft || e->key == InputKeyRight)))
        return;
    a->status = FpStatusOk;
    if(a->scene == FpSceneUnlock || a->scene == FpSceneSetupMaster ||
       a->scene == FpSceneConfirmMaster || a->scene == FpSceneReauth ||
       a->scene == FpSceneChangeCurrent || a->scene == FpSceneChangeNew ||
       a->scene == FpSceneChangeConfirm || a->scene == FpSceneBackupMaster ||
       code_entry(a->scene)) {
        input_entry(a, e->key);
    } else if(a->scene == FpSceneBackupConfirm) {
        if(e->key == InputKeyOk) {
            a->status = fp_backend_restore_backup(
                a->backend, (const uint8_t*)a->master, strlen(a->master), &a->backup);
            fp_ui_lock(a);
        } else if(e->key == InputKeyBack) {
            fp_ui_lock(a);
        }
    } else if(a->scene == FpSceneRecoveryShow || a->scene == FpSceneCheckShow) {
        if(a->scene == FpSceneRecoveryShow && e->key == InputKeyOk) {
            a->scene = FpSceneRecoveryConfirm;
            clear_entry(a);
        } else if(e->key == InputKeyBack || e->key == InputKeyOk) {
            clear_wizard(a);
            a->scene = FpSceneSecurity;
        }
    } else if(a->scene == FpSceneSecurity) {
        if(e->key == InputKeyBack)
            a->scene = FpSceneMenu;
        else if(e->key == InputKeyUp)
            a->security_sel = (a->security_sel + 3) % 4;
        else if(e->key == InputKeyDown)
            a->security_sel = (a->security_sel + 1) % 4;
        else if(e->key == InputKeyOk) {
            if(a->security_sel == 0) {
                a->dialog = FpDialogMode;
                a->return_scene = FpSceneSecurity;
                a->scene = FpSceneDialog;
            } else if(a->security_sel == 1) {
                a->status = fp_backend_make_recovery_code(a->recovery);
                if(!a->status) a->scene = FpSceneRecoveryShow;
            } else if(a->security_sel == 3) {
                clear_wizard(a);
                choose_input(a, FpSceneChangeCurrent);
            } else {
                a->status = fp_backend_check_code(a->backend, a->check_code);
                if(!a->status) a->scene = FpSceneCheckShow;
            }
        }
    } else if(a->scene == FpSceneMenu) {
        if(e->key == InputKeyBack) {
            fp_ui_lock(a);
        } else if(e->key == InputKeyUp)
            a->menu_sel = (a->menu_sel + 5) % 6;
        else if(e->key == InputKeyDown)
            a->menu_sel = (a->menu_sel + 1) % 6;
        else if(e->key == InputKeyOk) {
            if(a->menu_sel == 0) {
                fp_ui_lock(a);
            } else if(a->menu_sel == 1)
                a->scene = FpSceneLibrary;
            else if(a->menu_sel == 2) {
                memset(&a->draft, 0, sizeof(a->draft));
                a->add_field = 0;
                a->add_cursor = 0;
                a->keyboard_page = 0;
                a->scene = FpSceneAdd;
            } else if(a->menu_sel == 3) {
                if(!fp_usb_input_start(a)) a->status = FpStatusUnavailable;
            } else if(a->menu_sel == 4) {
                a->scene = FpSceneSecurity;
            } else {
                open_help(a);
            }
        }
    } else if(a->scene == FpSceneLibrary) {
        size_t n = fp_backend_record_count(a->backend);
        if(e->key == InputKeyBack)
            a->scene = FpSceneMenu;
        else if(e->key == InputKeyUp && a->list_sel)
            a->list_sel--;
        else if(e->key == InputKeyDown && a->list_sel + 1 < n)
            a->list_sel++;
        else if(e->key == InputKeyRight) {
            memset(&a->draft, 0, sizeof(a->draft));
            a->add_field = 0;
            a->add_cursor = 0;
            a->keyboard_page = 0;
            a->scene = FpSceneAdd;
        } else if(e->key == InputKeyOk && n) {
            FpRecordSummary summary;
            a->status = fp_backend_get_summary(a->backend, a->list_sel, &summary);
            if(!a->status)
                a->status = fp_backend_record_details(a->backend, summary.id, &a->active);
            if(!fp_backend_is_unlocked(a->backend)) {
                fp_ui_lock(a);
                return;
            }
            if(!a->status) {
                fp_secure_zero(a->revealed, sizeof(a->revealed));
                a->scene = FpSceneDetails;
            }
        }
        clamp_selection(a);
    } else if(a->scene == FpSceneDetails) {
        if(e->key == InputKeyBack) {
            fp_secure_zero(&a->active, sizeof(a->active));
            fp_secure_zero(a->revealed, sizeof(a->revealed));
            a->scene = FpSceneLibrary;
        } else if(e->key == InputKeyDown) {
            if(a->revealed[0]) {
                fp_secure_zero(a->revealed, sizeof(a->revealed));
                return;
            }
            if(fp_backend_mode(a->backend) == FpModeStandard) {
                a->dialog = FpDialogReveal;
                a->return_scene = FpSceneDetails;
                a->scene = FpSceneDialog;
            }
        } else if(e->key == InputKeyOk && !a->active.high_value) {
            fp_secure_zero(a->revealed, sizeof(a->revealed));
            a->dialog = FpDialogHid;
            a->return_scene = FpSceneDetails;
            a->scene = FpSceneDialog;
        } else if(e->key == InputKeyRight) {
            fp_secure_zero(a->revealed, sizeof(a->revealed));
            a->status = fp_backend_open_record(a->backend, a->active.id, &a->draft);
            if(a->status) {
                if(!fp_backend_is_unlocked(a->backend)) fp_ui_lock(a);
                return;
            }
            a->add_field = 0;
            a->add_cursor = 0;
            a->keyboard_page = 0;
            a->scene = FpSceneAdd;
        } else if(e->key == InputKeyLeft) {
            fp_secure_zero(a->revealed, sizeof(a->revealed));
            a->dialog = FpDialogDelete;
            a->return_scene = FpSceneDetails;
            a->scene = FpSceneDialog;
        }
    } else if(a->scene == FpSceneAdd) {
        if(e->key == InputKeyBack) {
            fp_backend_close_record(&a->draft);
            fp_secure_zero(&a->active, sizeof(a->active));
            a->scene = FpSceneLibrary;
        } else if(a->add_field < 4) {
            size_t capacity;
            char* field = draft_field(a, &capacity);
            if(keyboard_event(
                   a,
                   field,
                   capacity,
                   &a->add_cursor,
                   e->key,
                   false,
                   a->add_field == 2 && !a->draft.id)) {
                ++a->add_field;
                a->add_cursor = 0;
                a->keyboard_page = 0;
            }
        } else if(e->key == InputKeyLeft || e->key == InputKeyRight) {
            a->draft.high_value = !a->draft.high_value;
        } else if(e->key == InputKeyOk) {
            if(a->draft.id && a->active.high_value && !a->draft.high_value) {
                a->auth = FpAuthAllowUsb;
                a->scene = FpSceneReauth;
                clear_entry(a);
                return;
            }
            a->status = a->draft.id ? fp_backend_save_record(a->backend, &a->draft) :
                                      fp_backend_add_record(a->backend, &a->draft);
            complete_save(a);
        }
    } else if(a->scene == FpSceneDialog) {
        if(e->key == InputKeyBack) {
            a->dialog = FpDialogNone;
            a->scene = a->return_scene;
        } else if(e->key == InputKeyOk) {
            if(a->dialog == FpDialogMode) {
                if(fp_backend_mode(a->backend) == FpModeHigh) {
                    a->dialog = FpDialogNone;
                    clear_wizard(a);
                    a->auth = FpAuthStandard;
                    choose_input(a, FpSceneReauth);
                    return;
                }
                a->status = fp_backend_set_mode(a->backend, FpModeHigh, NULL, 0);
                fp_secure_zero(a->revealed, sizeof(a->revealed));
            } else if(a->dialog == FpDialogReveal) {
                fp_secure_zero(a->revealed, sizeof(a->revealed));
                a->status = fp_backend_reveal(a->backend, a->active.id, a->revealed);
                a->reveal_at = furi_get_tick();
            } else if(a->dialog == FpDialogDelete) {
                uint32_t id = a->active.id;
                fp_secure_zero(&a->active, sizeof(a->active));
                a->status = fp_backend_delete_record(a->backend, id);
                clamp_selection(a);
                a->return_scene = FpSceneLibrary;
            } else if(a->dialog == FpDialogHid) {
                fp_secure_zero(a->revealed, sizeof(a->revealed));
                a->status = fp_backend_hid_start(a->backend, a->active.id);
                if(!a->status) {
                    a->dialog = FpDialogNone;
                    a->hid_seconds = 0;
                    a->scene = FpSceneHid;
                    return;
                }
            }
            a->dialog = FpDialogNone;
            a->scene = a->return_scene;
            if(!fp_backend_is_unlocked(a->backend)) fp_ui_lock(a);
        }
    }
}
