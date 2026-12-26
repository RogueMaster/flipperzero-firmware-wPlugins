#include "text.h"
#include <stdlib.h>
#include <string.h>

/* ---------- UTF-8 ---------- */

uint32_t text_next(const char** p, const char* end) {
    const uint8_t* s = (const uint8_t*)*p;
    const size_t left = (size_t)(end - *p);
    uint32_t cp = s[0];
    size_t n = 1;
    if(cp >= 0xF0) {
        n = 4;
        cp &= 0x07;
    } else if(cp >= 0xE0) {
        n = 3;
        cp &= 0x0F;
    } else if(cp >= 0xC0) {
        n = 2;
        cp &= 0x1F;
    } else if(cp >= 0x80) {
        *p += 1;
        return 0xFFFD;
    }
    if(n > left) {
        *p = end;
        return 0xFFFD;
    }
    for(size_t i = 1; i < n; i++) {
        if((s[i] & 0xC0) != 0x80) {
            *p += i;
            return 0xFFFD;
        }
        cp = (cp << 6) | (s[i] & 0x3F);
    }
    *p += n;
    return cp;
}

static size_t put_utf8(char* out, uint32_t cp) {
    if(cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if(cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if(cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

/* ---------- HTML ---------- */

static bool tag_is(const char* tag, const char* name) {
    if(*tag == '/') tag++;
    while(*name) {
        char c = *tag++;
        if(c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if(c != *name++) return false;
    }
    return *tag == '>' || *tag == ' ' || *tag == '/' || *tag == '\0';
}

static bool tag_breaks_line(const char* tag) {
    static const char* const names[] = {"br", "div", "p", "li", "tr", "hr", "ul", "ol"};
    for(size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if(tag_is(tag, names[i])) return true;
    }
    return false;
}

static const struct {
    const char* name;
    uint16_t cp;
} entities[] = {
    {"nbsp;", ' '},     {"lt;", '<'},        {"gt;", '>'},      {"amp;", '&'},
    {"quot;", '"'},     {"apos;", '\''},     {"auml;", 0xE4},   {"ouml;", 0xF6},
    {"uuml;", 0xFC},    {"Auml;", 0xC4},     {"Ouml;", 0xD6},   {"Uuml;", 0xDC},
    {"szlig;", 0xDF},   {"rarr;", 0x2192},   {"larr;", 0x2190}, {"ndash;", 0x2013},
    {"mdash;", 0x2014}, {"hellip;", 0x2026}, {"deg;", 0xB0},    {"times;", 0xD7},
};

static const char* parse_entity(const char* s, uint32_t* cp) {
    if(s[0] == '#') {
        const bool hex = s[1] == 'x' || s[1] == 'X';
        char* end;
        const unsigned long v = strtoul(s + (hex ? 2 : 1), &end, hex ? 16 : 10);
        if(*end != ';' || v == 0 || v > 0x10FFFF) return NULL;
        *cp = v == 0xA0 ? ' ' : (uint32_t)v;
        return end + 1;
    }
    for(size_t i = 0; i < sizeof(entities) / sizeof(entities[0]); i++) {
        const size_t n = strlen(entities[i].name);
        if(strncmp(s, entities[i].name, n) == 0) {
            *cp = entities[i].cp;
            return s + n;
        }
    }
    return NULL;
}

void text_strip_html(char* s) {
    char* out = s;
    const char* in = s;
    while(*in) {
        if(*in == '<' && (in[1] == '/' || in[1] == '!' || (in[1] | 32) >= 'a') &&
           (in[1] | 32) <= 'z') {
            const char* end = strchr(in, '>');
            if(!end) break; /* abgeschnittenes Tag am Pufferende */
            const char* tag = in + 1;
            if(tag_is(tag, "style") && *tag != '/') {
                const char* close = strstr(end, "</style>");
                in = close ? close + 8 : end + 1;
                continue;
            }
            if(tag_breaks_line(tag)) {
                if(out > s && out[-1] != '\n') *out++ = '\n';
            } else if(tag_is(tag, "img") && end - in >= 6) {
                memcpy(out, "[Bild]", 6);
                out += 6;
            }
            in = end + 1;
        } else if(strncmp(in, "[sound:", 7) == 0 && strchr(in, ']')) {
            in = strchr(in, ']') + 1;
        } else if(*in == '&') {
            uint32_t cp;
            const char* next = parse_entity(in + 1, &cp);
            if(next) {
                out += put_utf8(out, cp);
                in = next;
            } else {
                *out++ = *in++;
            }
        } else {
            *out++ = *in++;
        }
    }
    *out = '\0';
}

static bool is_space(char c) {
    return c == ' ' || c == '\n' || c == '\r' || c == '\t';
}

void text_trim(char* s) {
    size_t n = strlen(s);
    while(n && is_space(s[n - 1]))
        n--;
    size_t skip = 0;
    while(skip < n && is_space(s[skip]))
        skip++;
    memmove(s, s + skip, n - skip);
    s[n - skip] = '\0';
}

/* ---------- Eingebaute Zeichen ausserhalb von ASCII ---------- */

/* Akzentzeichen setzen sich aus Grundbuchstabe und Akzent zusammen:
   g Gravis, a Akut, c Zirkumflex, t Tilde, u Trema, r Ring, m Makron,
   b Breve, d Punkt, v Hatschek, " Doppelakut, ',' Cedille, o Ogonek,
   s Querstrich, / Schraegstrich, '.' ohne Akzent, x nicht zusammengesetzt */
static const char latin1_base[] = "AAAAAA?CEEEEIIII?NOOOOO?OUUUUY??"
                                  "aaaaaa?ceeeeiiii?nooooo?ouuuuy?y";
static const char latin1_mark[] = "gacturx,gacugacuxtgactux/gacuaxx"
                                  "gacturx,gacugacuxtgactux/gacuaxu";
static const char latina_base[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGg"
                                  "GgGgHhHhIiIiIiIiI???JjKk?LlLlLlL"
                                  "lLlNnNnNn???OoOoOo??RrRrRrSsSsSs"
                                  "SsTtTtTtUuUuUuUuUuUuWwYyYZzZzZz?";
static const char latina_mark[] = "mmbbooaaccddvvvvssmmbbddoovvccbb"
                                  "dd,,ccssttmmbboodxxxcc,,xaa,,vv."
                                  ".//aa,,vvxxxmmbb\"\"xxaa,,vvaacc,,"
                                  "vv,,vvssttmmbbrr\"\"ooccccuaaddvvx";

static char compose(uint32_t cp, char* mark) {
    char base = '?';
    if(cp >= 0xC0 && cp <= 0xFF) {
        base = latin1_base[cp - 0xC0];
        *mark = latin1_mark[cp - 0xC0];
    } else if(cp >= 0x100 && cp <= 0x17F) {
        base = latina_base[cp - 0x100];
        *mark = latina_mark[cp - 0x100];
    } else if(cp >= 0x218 && cp <= 0x21B) {
        base = "SsTt"[cp - 0x218];
        *mark = ',';
    }
    return base == '?' ? 0 : base;
}

/* Kleine Bitmaps, 9 Zeilen: 7 ueber der Grundlinie, 2 darunter. Bit 0 = links. */
typedef struct {
    uint16_t cp;
    uint8_t width;
    uint8_t rows[9];
} MiniGlyph;

static const MiniGlyph mini[] = {
    {0x00A1, 1, {1, 0, 1, 1, 1, 1, 1, 0, 0}}, /* umgedrehtes ! */
    {0x00A7, 4, {6, 1, 6, 9, 6, 8, 6, 0, 0}}, /* Paragraf */
    {0x00AB, 5, {0, 0, 20, 10, 5, 10, 20, 0, 0}},
    {0x00B0, 3, {2, 5, 2, 0, 0, 0, 0, 0, 0}}, /* Grad */
    {0x00B1, 5, {0, 4, 4, 31, 4, 4, 31, 0, 0}},
    {0x00B2, 3, {3, 4, 2, 1, 7, 0, 0, 0, 0}},
    {0x00B3, 3, {3, 4, 2, 4, 3, 0, 0, 0, 0}},
    {0x00B5, 4, {0, 0, 9, 9, 9, 9, 7, 1, 1}}, /* Mikro */
    {0x00B7, 2, {0, 0, 0, 3, 3, 0, 0, 0, 0}},
    {0x00B9, 3, {2, 3, 2, 2, 2, 0, 0, 0, 0}},
    {0x00BB, 5, {0, 0, 5, 10, 20, 10, 5, 0, 0}},
    {0x00BF, 5, {4, 0, 4, 2, 1, 17, 14, 0, 0}}, /* umgedrehtes ? */
    {0x00C6, 7, {124, 10, 10, 63, 9, 9, 121, 0, 0}}, /* AE */
    {0x00D0, 6, {30, 34, 34, 39, 34, 34, 30, 0, 0}},
    {0x00D7, 3, {0, 0, 5, 2, 5, 0, 0, 0, 0}}, /* mal */
    {0x00DE, 4, {1, 7, 9, 9, 7, 1, 1, 0, 0}},
    {0x00DF, 4, {6, 9, 9, 5, 9, 9, 5, 0, 0}}, /* sz */
    {0x00E6, 7, {0, 0, 54, 72, 126, 9, 118, 0, 0}}, /* ae */
    {0x00F0, 4, {10, 4, 10, 14, 9, 9, 6, 0, 0}},
    {0x00F7, 5, {0, 4, 0, 31, 0, 4, 0, 0, 0}},
    {0x00FE, 4, {1, 1, 7, 9, 9, 9, 7, 1, 1}},
    {0x0131, 1, {0, 0, 1, 1, 1, 1, 1, 0, 0}}, /* i ohne Punkt */
    {0x014A, 5, {17, 19, 21, 21, 25, 17, 17, 16, 12}},
    {0x014B, 4, {0, 0, 7, 9, 9, 9, 9, 8, 6}},
    {0x0152, 7, {126, 9, 9, 57, 9, 9, 126, 0, 0}}, /* OE */
    {0x0153, 7, {0, 0, 54, 73, 121, 9, 118, 0, 0}}, /* oe */
    {0x1E9E, 5, {14, 17, 9, 13, 17, 17, 13, 0, 0}}, /* grosses sz */
    {0x2013, 4, {0, 0, 0, 0, 15, 0, 0, 0, 0}}, /* Halbgeviertstrich */
    {0x2014, 7, {0, 0, 0, 0, 127, 0, 0, 0, 0}},
    {0x201E, 4, {0, 0, 0, 0, 0, 0, 10, 10, 5}}, /* Anfuehrungszeichen unten */
    {0x2022, 3, {0, 0, 2, 7, 2, 0, 0, 0, 0}},
    {0x2026, 5, {0, 0, 0, 0, 0, 0, 21, 0, 0}},
    {0x20AC, 5, {28, 2, 15, 2, 15, 2, 28, 0, 0}}, /* Euro */
    {0x2190, 5, {0, 4, 2, 31, 2, 4, 0, 0, 0}},
    {0x2191, 5, {4, 14, 21, 4, 4, 4, 4, 0, 0}},
    {0x2192, 5, {0, 4, 8, 31, 8, 4, 0, 0, 0}},
    {0x2193, 5, {4, 4, 4, 4, 21, 14, 4, 0, 0}},
};

static const MiniGlyph* find_mini(uint32_t cp) {
    for(size_t i = 0; i < sizeof(mini) / sizeof(mini[0]); i++) {
        if(mini[i].cp == cp) return &mini[i];
    }
    return NULL;
}

/* Typografische Zeichen auf ASCII abbilden, 0 = unsichtbar. */
static uint32_t fold(uint32_t cp) {
    if(cp < 0x80) return cp;
    if(cp >= 0x0300 && cp <= 0x036F) return 0;
    switch(cp) {
    case 0x00A0:
    case 0x2002:
    case 0x2003:
    case 0x2009:
    case 0x202F:
        return ' ';
    case 0x00AD:
    case 0x200B:
    case 0x200C:
    case 0x200D:
    case 0x200E:
    case 0x200F:
    case 0x2060:
    case 0xFE0F:
    case 0xFEFF:
        return 0;
    case 0x00B4:
    case 0x2018:
    case 0x2019:
    case 0x2032:
        return '\'';
    case 0x201A:
        return ',';
    case 0x201C:
    case 0x201D:
    case 0x201F:
    case 0x2033:
        return '"';
    case 0x2010:
    case 0x2011:
    case 0x2212:
        return '-';
    default:
        return cp;
    }
}

bool text_is_builtin(uint32_t cp) {
    char mark;
    cp = fold(cp);
    return cp < 0x80 || compose(cp, &mark) || find_mini(cp);
}

/* ---------- Masse ---------- */

static const ExtGlyph* find_extra(const TextStyle* style, uint32_t cp) {
    if(!style->extra) return NULL;
    for(uint16_t i = 0; i < style->extra->count; i++) {
        if(style->extra->items[i].cp == cp) return &style->extra->items[i];
    }
    return NULL;
}

void text_style_prepare(TextStyle* style, Canvas* canvas, bool bold) {
    canvas_set_font(canvas, bold ? FontPrimary : FontSecondary);
    if(style->ready && style->bold == bold) return;
    for(uint8_t i = 0; i < sizeof(style->ascii); i++) {
        style->ascii[i] = (uint8_t)canvas_glyph_width(canvas, (uint16_t)(' ' + i));
    }
    style->bold = bold;
    style->ready = true;
}

uint8_t text_line_height(const TextStyle* style) {
    return style->bold ? 12 : 11;
}

static uint8_t cp_width(const TextStyle* style, uint32_t cp, bool* big) {
    char mark;
    cp = fold(cp);
    if(cp < ' ') return 0;
    if(cp < 0x7F) return style->ascii[cp - ' '];
    const char base = compose(cp, &mark);
    if(base) return style->ascii[base - ' '];
    const MiniGlyph* m = find_mini(cp);
    if(m) return (uint8_t)(m->width + 1 + (style->bold ? 1 : 0));
    const ExtGlyph* e = find_extra(style, cp);
    if(e) {
        if(big && e->big) *big = true;
        return e->width;
    }
    return 6;
}

uint16_t text_width(const TextStyle* style, const char* s, size_t len) {
    const char* end = s + len;
    uint16_t w = 0;
    while(s < end)
        w = (uint16_t)(w + cp_width(style, text_next(&s, end), NULL));
    return w;
}

/* Chinesisch, Japanisch und Koreanisch duerfen nach jedem Zeichen umbrechen. */
static bool breaks_anywhere(uint32_t cp) {
    return (cp >= 0x2E80 && cp <= 0x9FFF) || (cp >= 0xAC00 && cp <= 0xD7FF) ||
           (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFF00 && cp <= 0xFFEF) || cp >= 0x20000;
}

size_t text_layout(
    const TextStyle* style,
    const char* s,
    uint8_t max_width,
    TextLine* lines,
    size_t max_lines) {
    const char* const text = s;
    const char* const end = s + strlen(s);
    const uint8_t normal = text_line_height(style);
    size_t count = 0;

    while(s < end && count < max_lines) {
        TextLine* line = &lines[count++];
        const char* start = s;
        line->start = (uint16_t)(start - text);
        line->separator = false;
        line->height = normal;

        if(*s == TEXT_SEPARATOR) {
            line->separator = true;
            line->len = 0;
            line->height = 5;
            s++;
            if(s < end && *s == '\n') s++;
            continue;
        }

        uint16_t width = 0;
        bool big = false; /* Zeile braucht mehr Hoehe */
        bool big_at_break = false;
        const char* break_end = NULL; /* Zeilenende beim letzten Umbruchpunkt */
        const char* break_next = NULL;
        const char* line_end = NULL;

        while(true) {
            if(s >= end || *s == '\n') {
                line_end = s;
                if(s < end) s++;
                break;
            }
            const char* before = s;
            const uint32_t cp = text_next(&s, end);
            bool cp_big = false;
            const uint8_t w = cp_width(style, cp, &cp_big);
            if(cp == ' ') {
                break_end = before;
                break_next = s;
                big_at_break = big;
            } else if(breaks_anywhere(cp) && before > start) {
                break_end = before;
                break_next = before;
                big_at_break = big;
            }
            if(width + w > max_width && cp != ' ' && before > start) {
                if(break_end && break_end > start) {
                    line_end = break_end;
                    s = break_next;
                    big = big_at_break;
                } else {
                    line_end = before;
                    s = before;
                }
                break;
            }
            width = (uint16_t)(width + w);
            big = big || cp_big;
        }
        line->len = (uint16_t)(line_end - start);
        if(big) line->height = 17;
    }
    return count;
}

/* ---------- Zeichnen ---------- */

static void draw_pattern(Canvas* canvas, int32_t x, int32_t y, uint8_t top, uint8_t bottom) {
    for(uint8_t i = 0; i < 5; i++) {
        if(top & (1 << i)) canvas_draw_dot(canvas, x + i, y);
        if(bottom & (1 << i)) canvas_draw_dot(canvas, x + i, y + 1);
    }
}

static void
    draw_mark(Canvas* canvas, char mark, char base, int32_t x, int32_t y, bool bold, uint8_t w) {
    const bool tall = (base >= 'A' && base <= 'Z') || strchr("bdfhklt", base);
    const int32_t height = (bold ? 6 : 5) + (tall ? 2 : 0);
    const int32_t top = y - height - 3; /* obere der beiden Akzentzeilen */
    const int32_t left = x + ((int32_t)w - 3) / 2 - (w < 3 ? 1 : 0);

    switch(mark) {
    case 'u': {
        const int32_t span = (w % 2) ? 3 : 4;
        const int32_t first = x + ((int32_t)w - span) / 2;
        canvas_draw_dot(canvas, first, top + 1);
        canvas_draw_dot(canvas, first + span - 1, top + 1);
        break;
    }
    case 'g':
        draw_pattern(canvas, left, top, 1, 2);
        break;
    case 'a':
        draw_pattern(canvas, left, top, 4, 2);
        break;
    case 'c':
        draw_pattern(canvas, left, top, 2, 5);
        break;
    case 'v':
        draw_pattern(canvas, left, top, 5, 2);
        break;
    case 't':
        draw_pattern(canvas, left, top, 10, 5);
        break;
    case '"':
        draw_pattern(canvas, left, top, 10, 5);
        break;
    case 'm':
        draw_pattern(canvas, left, top, 0, 7);
        break;
    case 'b':
        draw_pattern(canvas, left, top, 9, 6);
        break;
    case 'd':
        draw_pattern(canvas, left, top, 0, 2);
        break;
    case 'r':
        draw_pattern(canvas, left, top, 2, 5);
        canvas_draw_dot(canvas, left + 1, top + 2);
        break;
    case ',':
        draw_pattern(canvas, left, y, 2, 1);
        break;
    case 'o':
        draw_pattern(canvas, left + 1, y, 2, 4);
        break;
    case 's': {
        const int32_t bar = tall ? y - height + 1 : y - 3;
        const int32_t from = base == 'd' ? x + w - 3 : x - 1;
        canvas_draw_line(canvas, from, bar, from + 3, bar);
        break;
    }
    case '/':
        if(base == 'l' || base == 'L') {
            canvas_draw_line(canvas, x - 1, y - 3, x + 1, y - 5);
        } else {
            canvas_draw_line(canvas, x, y - 1, x + w - 1, y - height);
        }
        break;
    default:
        break;
    }
}

static void draw_mini(Canvas* canvas, const MiniGlyph* m, int32_t x, int32_t y, bool bold) {
    for(uint8_t row = 0; row < 9; row++) {
        for(uint8_t col = 0; col < m->width; col++) {
            if(!(m->rows[row] & (1 << col))) continue;
            canvas_draw_dot(canvas, x + col, y - 7 + row);
            if(bold) canvas_draw_dot(canvas, x + col + 1, y - 7 + row);
        }
    }
}

static void draw_extra(Canvas* canvas, const ExtGlyph* e, int32_t x, int32_t y) {
    for(uint8_t row = 0; row < 16; row++) {
        const uint16_t bits = (uint16_t)((e->rows[row * 2] << 8) | e->rows[row * 2 + 1]);
        for(uint8_t col = 0; col < 16; col++) {
            if(bits & (0x8000 >> col)) canvas_draw_dot(canvas, x + col, y - 13 + row);
        }
    }
}

void text_draw(
    Canvas* canvas,
    const TextStyle* style,
    int32_t x,
    int32_t y,
    const char* s,
    size_t len,
    bool inverted) {
    const Color ink = inverted ? ColorWhite : ColorBlack;
    const Color paper = inverted ? ColorBlack : ColorWhite;
    const char* end = s + len;
    canvas_set_color(canvas, ink);
    while(s < end) {
        const uint32_t cp = fold(text_next(&s, end));
        const uint8_t advance = cp_width(style, cp, NULL);
        char mark = 0;
        const char base = compose(cp, &mark);
        if(cp < ' ') continue;
        if(cp < 0x7F) {
            canvas_draw_glyph(canvas, x, y, (uint16_t)cp);
        } else if(base) {
            const uint8_t w = advance ? (uint8_t)(advance - 1) : 0;
            canvas_draw_glyph(canvas, x, y, (uint16_t)base);
            if((base == 'i' || base == 'j') && !strchr(",o", mark)) {
                /* i-Punkt entfernen, bevor der Akzent dorthin kommt */
                canvas_set_color(canvas, paper);
                canvas_draw_box(canvas, x, y - (style->bold ? 8 : 7), w, 2);
                canvas_set_color(canvas, ink);
            }
            draw_mark(canvas, mark, base, x, y, style->bold, w);
        } else {
            const MiniGlyph* m = find_mini(cp);
            const ExtGlyph* e = m ? NULL : find_extra(style, cp);
            if(m) {
                draw_mini(canvas, m, x, y, style->bold);
            } else if(e) {
                draw_extra(canvas, e, x, y);
            } else {
                canvas_draw_frame(canvas, x, y - 7, 5, 7);
            }
        }
        x += advance;
    }
}
