#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

// Italy Codes: offline codice fiscale calculator and verifier for
// codice fiscale, partita IVA and IBAN. No data leaves the device.

typedef enum {
    ScreenMenu,
    ScreenInput,
    ScreenSex,
    ScreenResult,
    ScreenHow,
} Screen;

// What the current input field is collecting
typedef enum {
    FieldSurname,
    FieldName,
    FieldDate,
    FieldComune,
    FieldVerifyTax,
    FieldVerifyVat,
    FieldVerifyIban,
} Field;

#define TEXT_MAX 40

typedef struct {
    Gui* gui;
    ViewPort* view_port;
    FuriMessageQueue* queue;
    Screen screen;
    bool running;
    uint8_t menu_sel;
    // input state
    Field field;
    char text[TEXT_MAX];
    uint8_t text_len;
    uint8_t charset_idx;
    // calculate wizard data
    char surname[24];
    char name[24];
    char date[9]; // DDMMYYYY
    char sex; // 'M' or 'F'
    char comune[5];
    // result
    char result_title[24];
    char result_line[40];
    char result_verdict[16];
    uint8_t how_offset;
} App;

static const char* CHARSET_LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ ";
static const char* CHARSET_DIGITS = "0123456789";
static const char* CHARSET_ALNUM = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

static const char* field_charset(Field f) {
    switch(f) {
    case FieldSurname:
    case FieldName:
        return CHARSET_LETTERS;
    case FieldDate:
    case FieldVerifyVat:
        return CHARSET_DIGITS;
    default:
        return CHARSET_ALNUM;
    }
}

// exact length required, or 0 for variable length (hold OK to finish)
static uint8_t field_exact_len(Field f) {
    switch(f) {
    case FieldDate:
        return 8;
    case FieldComune:
        return 4;
    case FieldVerifyTax:
        return 16;
    case FieldVerifyVat:
        return 11;
    default:
        return 0;
    }
}

static uint8_t field_max_len(Field f) {
    switch(f) {
    case FieldSurname:
    case FieldName:
        return 20;
    case FieldVerifyIban:
        return 34;
    default:
        return field_exact_len(f);
    }
}

static const char* field_prompt(Field f) {
    switch(f) {
    case FieldSurname:
        return "Surname (1/5)";
    case FieldName:
        return "Name (2/5)";
    case FieldDate:
        return "Birth DDMMYYYY (3/5)";
    case FieldComune:
        return "Comune code (5/5)";
    case FieldVerifyTax:
        return "Tax code (16)";
    case FieldVerifyVat:
        return "VAT number (11)";
    case FieldVerifyIban:
        return "IBAN";
    }
    return "";
}

// ---------- codice fiscale algorithm ----------

static bool is_vowel(char c) {
    return c == 'A' || c == 'E' || c == 'I' || c == 'O' || c == 'U';
}

// collect consonants and vowels of a name (letters only)
static void split_letters(const char* s, char* cons, char* vows) {
    uint8_t ci = 0, vi = 0;
    for(size_t i = 0; s[i]; i++) {
        char c = s[i];
        if(c < 'A' || c > 'Z') continue;
        if(is_vowel(c))
            vows[vi++] = c;
        else
            cons[ci++] = c;
    }
    cons[ci] = '\0';
    vows[vi] = '\0';
}

static void surname_code(const char* s, char out[4]) {
    char cons[24], vows[24];
    split_letters(s, cons, vows);
    uint8_t n = 0;
    for(uint8_t i = 0; cons[i] && n < 3; i++)
        out[n++] = cons[i];
    for(uint8_t i = 0; vows[i] && n < 3; i++)
        out[n++] = vows[i];
    while(n < 3)
        out[n++] = 'X';
    out[3] = '\0';
}

static void name_code(const char* s, char out[4]) {
    char cons[24], vows[24];
    split_letters(s, cons, vows);
    if(strlen(cons) >= 4) {
        out[0] = cons[0];
        out[1] = cons[2];
        out[2] = cons[3];
        out[3] = '\0';
    } else {
        uint8_t n = 0;
        for(uint8_t i = 0; cons[i] && n < 3; i++)
            out[n++] = cons[i];
        for(uint8_t i = 0; vows[i] && n < 3; i++)
            out[n++] = vows[i];
        while(n < 3)
            out[n++] = 'X';
        out[3] = '\0';
    }
}

// official odd-position values for digits and letters
static uint8_t odd_value(char c) {
    static const uint8_t digit_odd[10] = {1, 0, 5, 7, 9, 13, 15, 17, 19, 21};
    static const uint8_t letter_odd[26] = {1,  0,  5, 7, 9, 13, 15, 17, 19, 21, 2,  4,  18,
                                           20, 11, 3, 6, 8, 12, 14, 16, 10, 22, 25, 24, 23};
    if(c >= '0' && c <= '9') return digit_odd[c - '0'];
    return letter_odd[c - 'A'];
}

static char check_character(const char* code15) {
    uint16_t sum = 0;
    for(uint8_t i = 0; i < 15; i++) {
        char c = code15[i];
        if(i % 2 == 0) {
            sum += odd_value(c); // odd positions (1-based)
        } else {
            sum += (c >= '0' && c <= '9') ? (uint8_t)(c - '0') : (uint8_t)(c - 'A');
        }
    }
    return (char)('A' + (sum % 26));
}

static const char* MONTH_LETTERS = "ABCDEHLMPRST";

// build the 16-char code; date is DDMMYYYY, comune is 4 chars
static void build_tax_code(App* app, char out[17]) {
    char sc[4], nc[4];
    surname_code(app->surname, sc);
    name_code(app->name, nc);
    int day = (app->date[0] - '0') * 10 + (app->date[1] - '0');
    int month = (app->date[2] - '0') * 10 + (app->date[3] - '0');
    if(app->sex == 'F') day += 40;
    memcpy(out, sc, 3);
    memcpy(out + 3, nc, 3);
    out[6] = app->date[6];
    out[7] = app->date[7];
    out[8] = MONTH_LETTERS[month - 1];
    out[9] = (char)('0' + day / 10);
    out[10] = (char)('0' + day % 10);
    memcpy(out + 11, app->comune, 4);
    out[15] = check_character(out);
    out[16] = '\0';
}

static bool valid_date(const char* d) {
    int day = (d[0] - '0') * 10 + (d[1] - '0');
    int month = (d[2] - '0') * 10 + (d[3] - '0');
    int year = (d[4] - '0') * 1000 + (d[5] - '0') * 100 + (d[6] - '0') * 10 + (d[7] - '0');
    return day >= 1 && day <= 31 && month >= 1 && month <= 12 && year >= 1900 && year <= 2099;
}

static bool verify_tax_code(const char* code) {
    if(strlen(code) != 16) return false;
    for(uint8_t i = 0; i < 6; i++)
        if(code[i] < 'A' || code[i] > 'Z') return false;
    if(!strchr(MONTH_LETTERS, code[8])) return false;
    if(code[11] < 'A' || code[11] > 'Z') return false;
    if(code[15] < 'A' || code[15] > 'Z') return false;
    return check_character(code) == code[15];
}

static bool verify_vat(const char* p) {
    if(strlen(p) != 11) return false;
    uint16_t sum = 0;
    for(uint8_t i = 0; i < 10; i++) {
        if(p[i] < '0' || p[i] > '9') return false;
        uint8_t d = (uint8_t)(p[i] - '0');
        if(i % 2 == 1) {
            d = (uint8_t)(d * 2);
            if(d > 9) d = (uint8_t)(d - 9);
        }
        sum += d;
    }
    if(p[10] < '0' || p[10] > '9') return false;
    return ((10 - (sum % 10)) % 10) == (p[10] - '0');
}

static bool verify_iban(const char* iban) {
    size_t len = strlen(iban);
    if(len < 15 || len > 34) return false;
    if(iban[0] == 'I' && iban[1] == 'T' && len != 27) return false;
    if(iban[0] < 'A' || iban[0] > 'Z' || iban[1] < 'A' || iban[1] > 'Z') return false;
    // mod-97 over the rearranged IBAN, computed incrementally
    uint16_t rem = 0;
    for(size_t k = 0; k < len; k++) {
        char c = iban[(k + 4) % len];
        if(c >= '0' && c <= '9') {
            rem = (uint16_t)((rem * 10 + (c - '0')) % 97);
        } else if(c >= 'A' && c <= 'Z') {
            uint8_t v = (uint8_t)(c - 'A' + 10);
            rem = (uint16_t)((rem * 10 + v / 10) % 97);
            rem = (uint16_t)((rem * 10 + v % 10) % 97);
        } else {
            return false;
        }
    }
    return rem == 1;
}

// ---------- drawing ----------

static void draw_header(Canvas* canvas, const char* title) {
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(canvas, 64, 2, AlignCenter, AlignTop, title);
    canvas_draw_line(canvas, 0, 13, 127, 13);
}

// trim a string copy to fit max_width pixels in the current font
static void trim_to_width(Canvas* canvas, char* s, uint8_t max_width) {
    while(s[0] && canvas_string_width(canvas, s) > max_width) {
        s[strlen(s) - 1] = '\0';
    }
}

static const char* HOW_LINES[] = {
    "Calculate: surname, name,",
    "birth date, sex and the",
    "4-char Belfiore code of",
    "the birth comune (e.g.",
    "Roma H501, Milano F205).",
    "You can find the code on",
    "any tax code card or ID.",
    "",
    "Note: if two people get",
    "the same code (omocodia),",
    "the tax office changes",
    "some digits into letters,",
    "so the official code may",
    "differ from the calculated",
    "one. This app computes",
    "the standard code only.",
    "",
    "Verify checks the format",
    "and the check character",
    "(tax code), the checksum",
    "(VAT) or mod-97 (IBAN).",
    "Everything runs offline.",
};
#define HOW_COUNT (sizeof(HOW_LINES) / sizeof(HOW_LINES[0]))

static void draw_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    canvas_clear(canvas);
    char buf[64];
    switch(app->screen) {
    case ScreenMenu: {
        draw_header(canvas, "ITALY CODES");
        static const char* items[] = {
            "Calculate tax code",
            "Verify tax code",
            "Verify VAT (P.IVA)",
            "Verify IBAN",
            "How it works",
        };
        canvas_set_font(canvas, FontSecondary);
        for(uint8_t i = 0; i < 5; i++) {
            uint8_t y = (uint8_t)(24 + i * 9);
            if(i == app->menu_sel) {
                canvas_draw_box(canvas, 2, y - 8, 124, 9);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 8, y, items[i]);
            canvas_set_color(canvas, ColorBlack);
        }
        break;
    }
    case ScreenInput: {
        draw_header(canvas, field_prompt(app->field));
        // entered text, showing the tail if it is long, plus cursor char
        const char* charset = field_charset(app->field);
        char cur = charset[app->charset_idx];
        const char* shown = app->text;
        if(app->text_len > 18) shown = app->text + (app->text_len - 18);
        snprintf(buf, sizeof(buf), "%s[%c]", shown, cur == ' ' ? '_' : cur);
        canvas_set_font(canvas, FontSecondary);
        trim_to_width(canvas, buf, 120);
        canvas_draw_str(canvas, 4, 23, buf);
        // current character, big (FontKeyboard has letters and digits)
        char cur_str[2] = {cur == ' ' ? '_' : cur, '\0'};
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str_aligned(canvas, 64, 27, AlignCenter, AlignTop, cur_str);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 26, AlignCenter, AlignBottom, "^");
        canvas_draw_str_aligned(canvas, 64, 47, AlignCenter, AlignTop, "v");
        // length counter in its own line, above the footer
        uint8_t exact = field_exact_len(app->field);
        if(exact) {
            snprintf(buf, sizeof(buf), "%u/%u", app->text_len, exact);
            canvas_draw_str_aligned(canvas, 126, 53, AlignRight, AlignBottom, buf);
        }
        canvas_draw_str_aligned(
            canvas,
            64,
            63,
            AlignCenter,
            AlignBottom,
            exact ? "Up/Dn char  OK add  Left del" : "OK add  hold OK done  Left del");
        break;
    }
    case ScreenSex: {
        draw_header(canvas, "Sex (4/5)");
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str_aligned(canvas, 40, 24, AlignCenter, AlignTop, "M");
        canvas_draw_str_aligned(canvas, 88, 24, AlignCenter, AlignTop, "F");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, app->sex == 'M' ? 40 : 88, 44, AlignCenter, AlignTop, "^^^");
        canvas_draw_str_aligned(
            canvas, 64, 63, AlignCenter, AlignBottom, "< > choose  OK confirm");
        break;
    }
    case ScreenResult: {
        draw_header(canvas, app->result_title);
        canvas_set_font(canvas, FontPrimary);
        snprintf(buf, sizeof(buf), "%s", app->result_line);
        trim_to_width(canvas, buf, 120);
        canvas_draw_str_aligned(canvas, 64, 22, AlignCenter, AlignTop, buf);
        if(app->result_verdict[0]) {
            canvas_set_font(canvas, FontKeyboard);
            canvas_draw_str_aligned(canvas, 64, 36, AlignCenter, AlignTop, app->result_verdict);
        }
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 63, AlignCenter, AlignBottom, "Back: menu");
        break;
    }
    case ScreenHow: {
        draw_header(canvas, "How it works");
        canvas_set_font(canvas, FontSecondary);
        for(uint8_t row = 0; row < 4; row++) {
            uint8_t idx = (uint8_t)(app->how_offset + row);
            if(idx >= HOW_COUNT) break;
            canvas_draw_str(canvas, 4, (uint8_t)(24 + row * 9), HOW_LINES[idx]);
        }
        snprintf(buf, sizeof(buf), "%u/%u", app->how_offset + 1, (unsigned)HOW_COUNT);
        canvas_draw_str_aligned(canvas, 126, 63, AlignRight, AlignBottom, buf);
        canvas_draw_str(canvas, 4, 63, "Up/Dn scroll");
        break;
    }
    }
}

// ---------- input handling ----------

static void start_field(App* app, Field f) {
    app->field = f;
    app->text[0] = '\0';
    app->text_len = 0;
    app->charset_idx = 0;
    app->screen = ScreenInput;
}

static void show_result(App* app, const char* title, const char* line, const char* verdict) {
    snprintf(app->result_title, sizeof(app->result_title), "%s", title);
    snprintf(app->result_line, sizeof(app->result_line), "%s", line);
    snprintf(app->result_verdict, sizeof(app->result_verdict), "%s", verdict);
    app->screen = ScreenResult;
}

// the current field is complete: move the wizard / verifier forward
static void field_done(App* app) {
    switch(app->field) {
    case FieldSurname:
        strlcpy(app->surname, app->text, sizeof(app->surname));
        start_field(app, FieldName);
        break;
    case FieldName:
        strlcpy(app->name, app->text, sizeof(app->name));
        start_field(app, FieldDate);
        break;
    case FieldDate:
        if(!valid_date(app->text)) {
            show_result(app, "Birth date", app->text, "INVALID");
            break;
        }
        strlcpy(app->date, app->text, sizeof(app->date));
        app->sex = 'M';
        app->screen = ScreenSex;
        break;
    case FieldComune: {
        strlcpy(app->comune, app->text, sizeof(app->comune));
        char code[17];
        build_tax_code(app, code);
        show_result(app, "Your tax code", code, "");
        break;
    }
    case FieldVerifyTax:
        show_result(app, "Tax code", app->text, verify_tax_code(app->text) ? "VALID" : "INVALID");
        break;
    case FieldVerifyVat:
        show_result(app, "VAT number", app->text, verify_vat(app->text) ? "VALID" : "INVALID");
        break;
    case FieldVerifyIban:
        show_result(app, "IBAN", app->text, verify_iban(app->text) ? "VALID" : "INVALID");
        break;
    }
}

static void handle_input(App* app, InputEvent* e) {
    if(e->type != InputTypeShort && e->type != InputTypeRepeat && e->type != InputTypeLong) return;
    switch(app->screen) {
    case ScreenMenu:
        if(e->type == InputTypeLong) break;
        if(e->key == InputKeyUp && app->menu_sel > 0) app->menu_sel--;
        if(e->key == InputKeyDown && app->menu_sel < 4) app->menu_sel++;
        if(e->key == InputKeyBack) app->running = false;
        if(e->key == InputKeyOk) {
            switch(app->menu_sel) {
            case 0:
                start_field(app, FieldSurname);
                break;
            case 1:
                start_field(app, FieldVerifyTax);
                break;
            case 2:
                start_field(app, FieldVerifyVat);
                break;
            case 3:
                start_field(app, FieldVerifyIban);
                break;
            default:
                app->how_offset = 0;
                app->screen = ScreenHow;
                break;
            }
        }
        break;
    case ScreenInput: {
        const char* charset = field_charset(app->field);
        uint8_t cs_len = (uint8_t)strlen(charset);
        if(e->key == InputKeyUp && e->type != InputTypeLong) {
            app->charset_idx = (uint8_t)((app->charset_idx + 1) % cs_len);
        } else if(e->key == InputKeyDown && e->type != InputTypeLong) {
            app->charset_idx = (uint8_t)((app->charset_idx + cs_len - 1) % cs_len);
        } else if(e->key == InputKeyLeft && e->type == InputTypeShort) {
            if(app->text_len > 0) app->text[--app->text_len] = '\0';
        } else if((e->key == InputKeyOk || e->key == InputKeyRight) && e->type == InputTypeShort) {
            if(app->text_len < field_max_len(app->field)) {
                app->text[app->text_len++] = charset[app->charset_idx];
                app->text[app->text_len] = '\0';
            }
            uint8_t exact = field_exact_len(app->field);
            if(exact && app->text_len >= exact) field_done(app);
        } else if(e->key == InputKeyOk && e->type == InputTypeLong) {
            // finish a variable-length field (names need 1+ chars,
            // IBAN needs 15+; shorter input just stays in the field)
            uint8_t min_len = (app->field == FieldVerifyIban) ? 15 : 1;
            if(!field_exact_len(app->field) && app->text_len >= min_len) field_done(app);
        } else if(e->key == InputKeyBack && e->type == InputTypeShort) {
            app->screen = ScreenMenu;
        }
        break;
    }
    case ScreenSex:
        if(e->type == InputTypeLong) break;
        if(e->key == InputKeyLeft || e->key == InputKeyRight)
            app->sex = (app->sex == 'M') ? 'F' : 'M';
        if(e->key == InputKeyOk) start_field(app, FieldComune);
        if(e->key == InputKeyBack) app->screen = ScreenMenu;
        break;
    case ScreenResult:
        if(e->type == InputTypeShort && (e->key == InputKeyBack || e->key == InputKeyOk))
            app->screen = ScreenMenu;
        break;
    case ScreenHow:
        if(e->type == InputTypeLong) break;
        if(e->key == InputKeyDown && app->how_offset + 4 < (int)HOW_COUNT) app->how_offset++;
        if(e->key == InputKeyUp && app->how_offset > 0) app->how_offset--;
        if(e->key == InputKeyBack || e->key == InputKeyOk) app->screen = ScreenMenu;
        break;
    }
}

static void input_callback(InputEvent* event, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->queue, event, FuriWaitForever);
}

int32_t italy_codes_app(void* p) {
    UNUSED(p);
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->screen = ScreenMenu;
    app->running = true;
    app->sex = 'M';
    app->queue = furi_message_queue_alloc(8, sizeof(InputEvent));
    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, draw_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    app->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    InputEvent event;
    while(app->running) {
        if(furi_message_queue_get(app->queue, &event, 100) == FuriStatusOk) {
            handle_input(app, &event);
            view_port_update(app->view_port);
        }
    }

    gui_remove_view_port(app->gui, app->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(app->view_port);
    furi_message_queue_free(app->queue);
    free(app);
    return 0;
}
