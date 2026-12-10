/* Eki Log drawn screens: icon menus, the card carousel and the info screens
   (splash, reading, read result, about, messages). By xBuneZ. */
#pragma once

#include <gui/view.h>
#include <storage/storage.h>
#include "eki_log_icons.h"

#define EKI_UI_MAX_ITEMS 8
#define EKI_UI_ROWS      4
#define EKI_UI_MAX_CARDS 32
#define EKI_UI_NAME_LEN  24

/* "1790" -> "1,790" */
static void eki_fmt_num(char* out, size_t len, uint32_t v) {
    char tmp[16];
    snprintf(tmp, sizeof(tmp), "%lu", (unsigned long)v);
    size_t n = strlen(tmp), o = 0;
    for(size_t i = 0; i < n && o + 1 < len; i++) {
        if(i && (n - i) % 3 == 0 && o + 2 < len) out[o++] = ',';
        out[o++] = tmp[i];
    }
    out[o] = '\0';
}

/* Draw str, cutting it with "..." so it fits in max_w pixels. */
static void eki_draw_fit(Canvas* c, int x, int y, const char* s, int max_w) {
    if(canvas_string_width(c, s) <= max_w) {
        canvas_draw_str(c, x, y, s);
        return;
    }
    char buf[40];
    size_t n = strlen(s);
    if(n > sizeof(buf) - 4) n = sizeof(buf) - 4;
    while(n > 0) {
        memcpy(buf, s, n);
        strcpy(buf + n, "...");
        if(canvas_string_width(c, buf) <= max_w) break;
        n--;
    }
    canvas_draw_str(c, x, y, buf);
}

/* Black title bar with the app icon, as on every Eki Log screen. */
static void eki_draw_title(Canvas* c, const char* title, const char* right) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, 0, 128, 13);
    canvas_set_color(c, ColorWhite);
    canvas_draw_icon(c, 2, 1, &I_eki_log_10px);
    canvas_set_font(c, FontPrimary);
    eki_draw_fit(c, 15, 10, title, right ? 84 : 110);
    if(right) canvas_draw_str_aligned(c, 125, 10, AlignRight, AlignBottom, right);
    canvas_set_color(c, ColorBlack);
}

/* ---- Japanese text (12 px glyph file) ------------------------------------ */

#define EKI_JA_MAX_W 112
#define EKI_JA_BYTES ((EKI_JA_MAX_W + 7) / 8)

typedef struct {
    uint8_t w; // 0 = nothing rendered: draw the English label instead
    uint8_t bmp[EKI_JA_BYTES * 12]; // XBM rows of ceil(w / 8) bytes
} EkiJaText;

/* Render n UTF-8 strings with the app's glyph file (one file open). */
static void eki_ja_render(Storage* st, const char* const* str, EkiJaText* out, uint8_t n) {
    for(uint8_t i = 0; i < n; i++)
        out[i].w = 0;
    File* f = storage_file_alloc(st);
    uint16_t* index = NULL;
    uint16_t count = 0;
    uint8_t hdr[6];
    if(storage_file_open(f, APP_ASSETS_PATH("jp12.bin"), FSAM_READ, FSOM_OPEN_EXISTING) &&
       storage_file_read(f, hdr, 6) == 6 && memcmp(hdr, "JP12", 4) == 0) {
        count = hdr[4] | (hdr[5] << 8);
        index = malloc(count * sizeof(uint16_t));
        if(storage_file_read(f, index, count * 2) != count * 2u) count = 0;
    }
    for(uint8_t i = 0; i < n && count; i++) {
        EkiJaText* t = &out[i];
        memset(t->bmp, 0, sizeof(t->bmp));
        uint8_t x = 0, glyph[24];
        const uint8_t* p = (const uint8_t*)str[i];
        while(p && *p) {
            uint32_t cp;
            if(p[0] < 0x80) {
                cp = *p++;
            } else if((p[0] & 0xE0) == 0xC0 && p[1]) {
                cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
                p += 2;
            } else if((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) {
                cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
                p += 3;
            } else {
                p++;
                continue;
            }
            uint8_t w = (cp < 0x100 || (cp >= 0xFF61 && cp <= 0xFF9F)) ? 6 : 12;
            if(cp == ' ') w = 4;
            if(x + w > EKI_JA_MAX_W) break;
            int32_t lo = 0, hi = (int32_t)count - 1, found = -1;
            while(lo <= hi) {
                int32_t mid = (lo + hi) / 2;
                if(index[mid] == cp) {
                    found = mid;
                    break;
                }
                if(index[mid] < cp)
                    lo = mid + 1;
                else
                    hi = mid - 1;
            }
            if(found >= 0 && storage_file_seek(f, 6 + count * 2 + found * 24, true) &&
               storage_file_read(f, glyph, 24) == 24) {
                for(uint8_t y = 0; y < 12; y++) {
                    uint16_t row = glyph[y * 2] | (glyph[y * 2 + 1] << 8);
                    for(uint8_t gx = 0; gx < w; gx++)
                        if(row & (1 << gx))
                            t->bmp[y * EKI_JA_BYTES + (x + gx) / 8] |= 1 << ((x + gx) % 8);
                }
            }
            x += w;
        }
        uint8_t stride = (x + 7) / 8;
        for(uint8_t y = 1; y < 12; y++)
            memmove(t->bmp + y * stride, t->bmp + y * EKI_JA_BYTES, stride);
        t->w = x;
    }
    free(index);
    storage_file_close(f);
    storage_file_free(f);
}

/* Draw a rendered string with its top at y; false if there is none. */
static bool eki_ja_draw(Canvas* c, int x, int y, const EkiJaText* t) {
    if(!t || !t->w) return false;
    canvas_draw_xbm(c, x, y, t->w, 12, t->bmp);
    return true;
}

/* ---- Icon menu ---------------------------------------------------------- */

typedef void (*EkiMenuCallback)(void* ctx, uint32_t index);

typedef struct {
    char title[EKI_UI_NAME_LEN];
    const char* label[EKI_UI_MAX_ITEMS];
    const Icon* icon[EKI_UI_MAX_ITEMS];
    uint32_t id[EKI_UI_MAX_ITEMS];
    uint8_t count;
    uint8_t sel;
    const EkiJaText* ja[EKI_UI_MAX_ITEMS]; // Japanese labels, NULL = English
    const EkiJaText* ja_title;
} EkiMenuModel;

typedef struct {
    View* view;
    EkiMenuCallback cb;
    void* ctx;
} EkiMenu;

static void eki_menu_draw(Canvas* c, void* model) {
    EkiMenuModel* m = model;
    canvas_clear(c);
    eki_draw_title(c, m->title, NULL);
    if(m->ja_title && m->ja_title->w) {
        canvas_draw_box(c, 14, 0, 100, 13);
        canvas_set_color(c, ColorWhite);
        eki_ja_draw(c, 15, 1, m->ja_title);
        canvas_set_color(c, ColorBlack);
    }
    uint8_t first = m->sel >= EKI_UI_ROWS ? m->sel - EKI_UI_ROWS + 1 : 0;
    bool bar = m->count > EKI_UI_ROWS;
    for(uint8_t i = 0; i < EKI_UI_ROWS && first + i < m->count; i++) {
        uint8_t k = first + i;
        int y = 14 + i * 12;
        if(k == m->sel) {
            canvas_draw_rbox(c, 0, y, bar ? 122 : 128, 12, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_draw_icon(c, 3, y + 1, m->icon[k]);
        canvas_set_font(c, FontSecondary);
        if(!eki_ja_draw(c, 17, y, m->ja[k])) canvas_draw_str(c, 17, y + 10, m->label[k]);
        canvas_set_color(c, ColorBlack);
    }
    if(bar) {
        canvas_draw_line(c, 125, 14, 125, 63);
        int h = 50 * EKI_UI_ROWS / m->count;
        canvas_draw_box(c, 124, 14 + (50 - h) * m->sel / (m->count - 1), 3, h);
    }
}

static bool eki_menu_input(InputEvent* e, void* ctx) {
    EkiMenu* menu = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    bool consumed = true;
    uint32_t chosen = UINT32_MAX;
    with_view_model(
        menu->view,
        EkiMenuModel * m,
        {
            if(e->key == InputKeyUp)
                m->sel = m->sel ? m->sel - 1 : m->count - 1;
            else if(e->key == InputKeyDown)
                m->sel = (m->sel + 1) % m->count;
            else if(e->key == InputKeyOk && e->type == InputTypeShort)
                chosen = m->id[m->sel];
            else
                consumed = false;
        },
        true);
    if(chosen != UINT32_MAX && menu->cb) menu->cb(menu->ctx, chosen);
    return consumed;
}

static EkiMenu* eki_menu_alloc(EkiMenuCallback cb, void* ctx) {
    EkiMenu* menu = malloc(sizeof(EkiMenu));
    menu->cb = cb;
    menu->ctx = ctx;
    menu->view = view_alloc();
    view_allocate_model(menu->view, ViewModelTypeLocking, sizeof(EkiMenuModel));
    view_set_context(menu->view, menu);
    view_set_draw_callback(menu->view, eki_menu_draw);
    view_set_input_callback(menu->view, eki_menu_input);
    with_view_model(menu->view, EkiMenuModel * m, { memset(m, 0, sizeof(*m)); }, false);
    return menu;
}

static void eki_menu_free(EkiMenu* menu) {
    view_free(menu->view);
    free(menu);
}

static void eki_menu_reset(EkiMenu* menu, const char* title) {
    with_view_model(
        menu->view,
        EkiMenuModel * m,
        {
            m->count = 0;
            m->sel = 0;
            strlcpy(m->title, title, sizeof(m->title));
        },
        true);
}

static void eki_menu_add(EkiMenu* menu, const char* label, const Icon* icon, uint32_t id) {
    with_view_model(
        menu->view,
        EkiMenuModel * m,
        {
            if(m->count < EKI_UI_MAX_ITEMS) {
                m->label[m->count] = label;
                m->icon[m->count] = icon;
                m->id[m->count] = id;
                m->count++;
            }
        },
        true);
}

/* ---- Card carousel ("My cards") ---------------------------------------- */

typedef struct {
    char name[EKI_UI_NAME_LEN];
    uint16_t entries;
    uint16_t balance;
    uint8_t year, month, day; // newest entry
    uint8_t index; // into the app's card list
} EkiCardInfo;

typedef struct {
    EkiCardInfo card[EKI_UI_MAX_CARDS];
    uint8_t count;
    uint8_t sel;
} EkiCardsModel;

typedef struct {
    View* view;
    EkiMenuCallback cb; // OK on a card: cb(ctx, card index)
    void* ctx;
} EkiCards;

static void eki_cards_draw(Canvas* c, void* model) {
    EkiCardsModel* m = model;
    canvas_clear(c);
    if(m->count == 0) return;
    const EkiCardInfo* k = &m->card[m->sel];
    char buf[24];
    // the card itself, with the IC chip
    canvas_draw_rframe(c, 4, 1, 120, 53, 5);
    canvas_draw_rframe(c, 5, 2, 118, 51, 4);
    canvas_draw_rbox(c, 10, 8, 13, 10, 2);
    canvas_set_color(c, ColorWhite);
    canvas_draw_line(c, 16, 8, 16, 17);
    canvas_draw_line(c, 10, 12, 22, 12);
    canvas_set_color(c, ColorBlack);
    canvas_set_font(c, FontPrimary);
    eki_draw_fit(c, 28, 16, k->name, 90);
    // balance, big
    eki_fmt_num(buf, sizeof(buf), k->balance);
    canvas_set_font(c, FontBigNumbers);
    canvas_draw_str(c, 10, 37, buf);
    int w = canvas_string_width(c, buf);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 13 + w, 37, "yen");
    canvas_set_font(c, FontSecondary);
    snprintf(buf, sizeof(buf), "%u entries", k->entries);
    canvas_draw_str(c, 10, 48, buf);
    if(k->month) {
        snprintf(buf, sizeof(buf), "last %02u-%02u", k->month, k->day);
        canvas_draw_str_aligned(c, 118, 48, AlignRight, AlignBottom, buf);
    }
    // where we are in the list
    if(m->count <= 12) {
        int x = 64 - (m->count * 6) / 2;
        for(uint8_t i = 0; i < m->count; i++) {
            if(i == m->sel)
                canvas_draw_disc(c, x + i * 6 + 2, 60, 2);
            else
                canvas_draw_circle(c, x + i * 6 + 2, 60, 1);
        }
    } else {
        snprintf(buf, sizeof(buf), "%u/%u", m->sel + 1, m->count);
        canvas_draw_str_aligned(c, 64, 63, AlignCenter, AlignBottom, buf);
    }
    if(m->count > 1) {
        if(m->sel > 0) canvas_draw_str(c, 1, 63, "<");
        if(m->sel + 1 < m->count)
            canvas_draw_str_aligned(c, 127, 63, AlignRight, AlignBottom, ">");
    }
}

static bool eki_cards_input(InputEvent* e, void* ctx) {
    EkiCards* cards = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    bool consumed = true;
    int chosen = -1;
    with_view_model(
        cards->view,
        EkiCardsModel * m,
        {
            if(e->key == InputKeyLeft || e->key == InputKeyUp) {
                if(m->sel > 0) m->sel--;
            } else if(e->key == InputKeyRight || e->key == InputKeyDown) {
                if(m->sel + 1 < m->count) m->sel++;
            } else if(e->key == InputKeyOk && e->type == InputTypeShort && m->count) {
                chosen = m->card[m->sel].index;
            } else {
                consumed = false;
            }
        },
        true);
    if(chosen >= 0 && cards->cb) cards->cb(cards->ctx, (uint32_t)chosen);
    return consumed;
}

static EkiCards* eki_cards_alloc(EkiMenuCallback cb, void* ctx) {
    EkiCards* cards = malloc(sizeof(EkiCards));
    cards->cb = cb;
    cards->ctx = ctx;
    cards->view = view_alloc();
    view_allocate_model(cards->view, ViewModelTypeLocking, sizeof(EkiCardsModel));
    view_set_context(cards->view, cards);
    view_set_draw_callback(cards->view, eki_cards_draw);
    view_set_input_callback(cards->view, eki_cards_input);
    with_view_model(cards->view, EkiCardsModel * m, { memset(m, 0, sizeof(*m)); }, false);
    return cards;
}

static void eki_cards_free(EkiCards* cards) {
    view_free(cards->view);
    free(cards);
}

/* ---- Settings ----------------------------------------------------------- */

#define EKI_SET_ROWS 4

typedef struct {
    const char* label[EKI_SET_ROWS];
    char value[EKI_SET_ROWS][16];
    const EkiJaText* ja_label[EKI_SET_ROWS];
    const EkiJaText* ja_value[EKI_SET_ROWS];
    const EkiJaText* ja_title;
    uint8_t sel;
} EkiSettingsModel;

typedef void (*EkiSettingsCallback)(void* ctx, uint8_t row, int8_t dir);

typedef struct {
    View* view;
    EkiSettingsCallback cb;
    void* ctx;
} EkiSettings;

static void eki_settings_draw(Canvas* c, void* model) {
    EkiSettingsModel* m = model;
    canvas_clear(c);
    eki_draw_title(c, "Settings", NULL);
    if(m->ja_title && m->ja_title->w) {
        canvas_draw_box(c, 14, 0, 100, 13);
        canvas_set_color(c, ColorWhite);
        eki_ja_draw(c, 15, 1, m->ja_title);
        canvas_set_color(c, ColorBlack);
    }
    for(uint8_t i = 0; i < EKI_SET_ROWS; i++) {
        int y = 14 + i * 12;
        bool on = i == m->sel;
        if(on) {
            canvas_draw_rbox(c, 0, y, 128, 12, 2);
            canvas_set_color(c, ColorWhite);
        }
        canvas_set_font(c, FontSecondary);
        if(!eki_ja_draw(c, 3, y, m->ja_label[i])) canvas_draw_str(c, 3, y + 10, m->label[i]);
        // value, right aligned, with arrows on the selected row
        const EkiJaText* jv = m->ja_value[i];
        int vw = (jv && jv->w) ? jv->w : canvas_string_width(c, m->value[i]);
        int vx = 117 - vw;
        if(jv && jv->w)
            eki_ja_draw(c, vx, y, jv);
        else
            canvas_draw_str(c, vx, y + 10, m->value[i]);
        if(on) {
            canvas_draw_str(c, vx - 7, y + 10, "<");
            canvas_draw_str(c, 122, y + 10, ">");
        }
        canvas_set_color(c, ColorBlack);
    }
}

static bool eki_settings_input(InputEvent* e, void* ctx) {
    EkiSettings* set = ctx;
    if(e->type != InputTypeShort && e->type != InputTypeRepeat) return false;
    int8_t dir = 0;
    uint8_t row = 0;
    bool consumed = true;
    with_view_model(
        set->view,
        EkiSettingsModel * m,
        {
            if(e->key == InputKeyUp)
                m->sel = m->sel ? m->sel - 1 : EKI_SET_ROWS - 1;
            else if(e->key == InputKeyDown)
                m->sel = (m->sel + 1) % EKI_SET_ROWS;
            else if(e->key == InputKeyLeft)
                dir = -1;
            else if(e->key == InputKeyRight || e->key == InputKeyOk)
                dir = 1;
            else
                consumed = false;
            row = m->sel;
        },
        true);
    if(dir && set->cb) set->cb(set->ctx, row, dir);
    return consumed;
}

static EkiSettings* eki_settings_alloc(EkiSettingsCallback cb, void* ctx) {
    EkiSettings* set = malloc(sizeof(EkiSettings));
    set->cb = cb;
    set->ctx = ctx;
    set->view = view_alloc();
    view_allocate_model(set->view, ViewModelTypeLocking, sizeof(EkiSettingsModel));
    view_set_context(set->view, set);
    view_set_draw_callback(set->view, eki_settings_draw);
    view_set_input_callback(set->view, eki_settings_input);
    with_view_model(set->view, EkiSettingsModel * m, { memset(m, 0, sizeof(*m)); }, false);
    return set;
}

static void eki_settings_free(EkiSettings* set) {
    view_free(set->view);
    free(set);
}

/* ---- Info screens ------------------------------------------------------- */

typedef enum {
    EkiScreenSplash,
    EkiScreenReading,
    EkiScreenResult,
    EkiScreenAbout,
    EkiScreenMessage,
} EkiScreenMode;

typedef struct {
    EkiScreenMode mode;
    uint16_t tick;
    // result
    char name[EKI_UI_NAME_LEN];
    bool is_new, saved, low;
    uint16_t added, total, balance;
    // message
    char title[24];
    char text[80];
} EkiScreenModel;

static void eki_screen_draw(Canvas* c, void* model) {
    EkiScreenModel* m = model;
    char buf[32];
    canvas_clear(c);
    switch(m->mode) {
    case EkiScreenSplash:
        canvas_draw_icon(c, 32, 2, &I_Shinkansen_64x22);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 36, AlignCenter, AlignBottom, "Eki Log");
        canvas_draw_icon(c, 46, 38, &I_EkiLogJa_36x12);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 62, AlignCenter, AlignBottom, "by xBuneZ");
        break;
    case EkiScreenReading: {
        // radio waves grow one by one next to the card
        uint8_t waves = m->tick % 4;
        for(uint8_t r = 0; r < waves; r++)
            canvas_draw_circle(c, 52, 27, 5 + r * 5);
        canvas_set_color(c, ColorWhite);
        canvas_draw_box(c, 0, 0, 53, 50);
        canvas_draw_box(c, 69, 0, 59, 50);
        canvas_set_color(c, ColorBlack);
        canvas_draw_rframe(c, 8, 14, 40, 26, 3);
        canvas_draw_box(c, 13, 20, 9, 7);
        canvas_draw_line(c, 13, 33, 40, 33);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 72, 22, "Reading");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 72, 33, "Hold card");
        canvas_draw_str(c, 72, 42, "on the back");
        // busy bar: a block sliding back and forth
        canvas_draw_rframe(c, 8, 52, 112, 8, 2);
        uint8_t pos = m->tick % 16;
        if(pos > 8) pos = 16 - pos;
        canvas_draw_box(c, 10 + pos * 10, 54, 28, 4);
        break;
    }
    case EkiScreenResult:
        if(m->saved) {
            canvas_draw_icon(c, 4, 4, &I_Check_15x15);
        } else {
            canvas_draw_line(c, 6, 5, 16, 15);
            canvas_draw_line(c, 7, 5, 17, 15);
            canvas_draw_line(c, 16, 5, 6, 15);
            canvas_draw_line(c, 17, 5, 7, 15);
        }
        canvas_set_font(c, FontPrimary);
        eki_draw_fit(c, 23, 14, m->saved ? m->name : "Could not save!", 102);
        canvas_set_font(c, FontSecondary);
        if(m->low) {
            char num[12];
            eki_fmt_num(num, sizeof(num), m->balance);
            snprintf(buf, sizeof(buf), "Low balance: %s", num);
            canvas_draw_rbox(c, 21, 16, 106, 11, 2);
            canvas_set_color(c, ColorWhite);
            canvas_draw_str(c, 24, 25, buf);
            canvas_set_color(c, ColorBlack);
        } else {
            canvas_draw_str(c, 23, 24, m->is_new ? "New card" : "Known card");
        }
        snprintf(buf, sizeof(buf), "+%u", m->added);
        canvas_set_font(c, FontBigNumbers);
        canvas_draw_str(c, 4, 46, buf);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 50, 35, m->added == 1 ? "new entry" : "new entries");
        snprintf(buf, sizeof(buf), "%u kept in total", m->total);
        canvas_draw_str(c, 50, 45, buf);
        canvas_draw_rbox(c, 34, 51, 60, 13, 3);
        canvas_set_color(c, ColorWhite);
        canvas_draw_str_aligned(c, 64, 61, AlignCenter, AlignBottom, "OK: History");
        canvas_set_color(c, ColorBlack);
        break;
    case EkiScreenAbout:
        canvas_draw_icon(c, 2, 3, &I_Shinkansen_64x22);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 72, 12, "Eki Log");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 72, 22, "v" EKI_VERSION);
        canvas_draw_line(c, 0, 28, 127, 28);
        canvas_draw_str(c, 2, 38, "History: hold OK = CSV");
        canvas_draw_str(c, 2, 48, "hold Down = filter");
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 63, AlignCenter, AlignBottom, "by xBuneZ");
        break;
    case EkiScreenMessage: {
        eki_draw_title(c, m->title, NULL);
        canvas_set_font(c, FontSecondary);
        // up to 4 lines split on '\n'
        const char* p = m->text;
        for(int y = 27; *p && y < 64; y += 11) {
            const char* nl = strchr(p, '\n');
            size_t n = nl ? (size_t)(nl - p) : strlen(p);
            if(n >= sizeof(buf)) n = sizeof(buf) - 1;
            memcpy(buf, p, n);
            buf[n] = '\0';
            canvas_draw_str_aligned(c, 64, y, AlignCenter, AlignBottom, buf);
            p += n + (nl ? 1 : 0);
        }
        break;
    }
    }
}
