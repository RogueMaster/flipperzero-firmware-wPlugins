#include "screen.h"
#include <string.h>
const char* const driver_names[DRIVER_COUNT] =
    {"PCF8574 LCD", "MCP23008 LCD", "ST7032 LCD", "SSD1306 OLED", "SH1106 OLED"};
bool screen_oled(const Config* c) {
    return c->driver == SSD1306 || c->driver == SH1106;
}
void screen_defaults(Config* c, Driver d) {
    *c = (Config){
        .driver = d,
        .address = 0x27,
        .cols = 16,
        .rows = 2,
        .height = 64,
        .contrast = 127,
        .pin = {0, 1, 2, 3, 4, 5, 6, 7},
        .bl_active_high = true};
    if(d == MCP) {
        c->address = 0x20;
        uint8_t p[] = {1, 0, 2, 7, 3, 4, 5, 6};
        memcpy(c->pin, p, 8);
    }
    if(d == ST7032) {
        c->address = 0x3e;
        c->cols = 8;
        c->contrast = 40;
    }
    if(screen_oled(c)) c->address = 0x3c;
}
void screen_begin(Screen* s, const Config* c) {
    memset(s, 0, sizeof(*s));
    s->c = *c;
    s->ok = true;
    s->light = true;
    s->on = true;
}
static bool tx(Screen* s, const uint8_t* b, size_t n) {
    if(!s->ok) return false;
    bool ok = bus_tx(s->c.address, b, n);
    if(ok)
        s->tx_ok++;
    else {
        s->tx_err++;
        s->ok = false;
    }
    return ok;
}
static uint8_t bit(Screen* s, unsigned p) {
    return (uint8_t)(1u << s->c.pin[p]);
}
static uint8_t lightbit(Screen* s) {
    return s->light == s->c.bl_active_high ? bit(s, 3) : 0;
}
static void port(Screen* s, uint8_t v) {
    if(s->c.driver == MCP) {
        uint8_t b[] = {0x09, v};
        tx(s, b, 2);
    } else
        tx(s, &v, 1);
}
static void nibble(Screen* s, uint8_t n, bool rs) {
    uint8_t v = lightbit(s) | (rs ? bit(s, 0) : 0);
    for(unsigned i = 0; i < 4; i++)
        if(n & (1u << i)) v |= bit(s, 4 + i);
    if(s->c.driver == PCF) {
        uint8_t b[] = {v, (uint8_t)(v | bit(s, 2)), v};
        tx(s, b, 3);
    } else {
        port(s, v);
        port(s, v | bit(s, 2));
        port(s, v);
    }
}
static void lcd_byte(Screen* s, uint8_t b, bool rs) {
    if(s->c.driver == ST7032) {
        uint8_t a[] = {rs ? 0x40 : 0x00, b};
        tx(s, a, 2);
    } else {
        nibble(s, b >> 4, rs);
        nibble(s, b & 15, rs);
    }
    wait_us(50);
}
static void cmd(Screen* s, uint8_t b) {
    lcd_byte(s, b, false);
    if(b == 1 || b == 2) wait_ms(3);
}
static void oc(Screen* s, const uint8_t* b, size_t n) {
    uint8_t a[32];
    if(n > 31) {
        s->ok = false;
        return;
    }
    a[0] = 0;
    memcpy(a + 1, b, n);
    tx(s, a, n + 1);
}
static void o1(Screen* s, uint8_t a) {
    oc(s, &a, 1);
}
static void o2(Screen* s, uint8_t a, uint8_t b) {
    uint8_t v[] = {a, b};
    oc(s, v, 2);
}
static void flush(Screen* s) {
    for(unsigned p = 0; p < s->c.height / 8 && s->ok; p++) {
        uint8_t off = s->c.driver == SH1106 ? 2 : 0;
        uint8_t c[] = {0xb0 | p, off, 0x10};
        oc(s, c, 3);
        for(unsigned x = 0; x < 128 && s->ok; x += 16) {
            uint8_t b[17] = {0x40};
            memcpy(b + 1, s->fb + p * 128 + x, 16);
            tx(s, b, 17);
        }
    }
}
static void oled_init(Screen* s) {
    uint8_t h = s->c.height;
    uint8_t c[] = {0xae,  0xd5,          0x80, 0xa8,
                   h - 1, 0xd3,          0x00, 0x40,
                   0xa1,  0xc8,          0xda, h == 64 ? 0x12 : 0x02,
                   0x81,  s->c.contrast, 0xd9, s->c.driver == SH1106 ? 0x22 : 0xf1,
                   0xdb,  0x40,          0xa4, 0xa6};
    oc(s, c, sizeof(c));
    if(s->c.driver == SSD1306) {
        o2(s, 0x8d, 0x14);
        o2(s, 0x20, 0x02);
        o1(s, 0x2e);
    } else
        o2(s, 0xad, 0x8b);
    memset(s->fb, 0, sizeof(s->fb));
    flush(s);
    o1(s, 0xaf);
}
static void st_contrast(Screen* s, uint8_t v) {
    v &= 63;
    cmd(s, 0x39);
    cmd(s, 0x14);
    cmd(s, 0x70 | (v & 15));
    cmd(s, 0x54 | (v >> 4));
    cmd(s, 0x6c);
    wait_ms(200);
    cmd(s, 0x38);
}
void screen_init(Screen* s) {
    s->ok = true;
    s->light = true;
    s->on = true;
    s->invert = false;
    if(!bus_probe(s->c.address)) {
        s->ok = false;
        return;
    }
    if(screen_oled(&s->c)) {
        oled_init(s);
        return;
    }
    wait_ms(50);
    if(s->c.driver == ST7032) {
        cmd(s, 0x38);
        st_contrast(s, s->c.contrast);
    } else {
        if(s->c.driver == MCP) {
            uint8_t a[] = {0x0a, 0};
            tx(s, a, 2);
            uint8_t b[] = {0x00, 0};
            tx(s, b, 2);
        }
        port(s, lightbit(s));
        nibble(s, 3, false);
        wait_ms(5);
        nibble(s, 3, false);
        wait_ms(1);
        nibble(s, 3, false);
        wait_ms(1);
        nibble(s, 2, false);
        cmd(s, s->c.rows == 1 ? 0x20 : 0x28);
    }
    cmd(s, 0x08);
    cmd(s, 1);
    cmd(s, 6);
    cmd(s, 0x0c);
}
static void at(Screen* s, unsigned r) {
    uint8_t a[] = {0, 0x40, s->c.cols, 0x40 + s->c.cols};
    cmd(s, 0x80 | a[r]);
}
static void dot(Screen* s, unsigned x, unsigned y) {
    if(x < 128 && y < s->c.height) s->fb[(y / 8) * 128 + x] |= (uint8_t)(1u << (y % 8));
}
// Original compact 5x7 font: digits, capitals and common punctuation.
static const uint8_t font[][5] = {
    {0x3e, 0x51, 0x49, 0x45, 0x3e},
    {0, 0x42, 0x7f, 0x40, 0},
    {0x42, 0x61, 0x51, 0x49, 0x46},
    {0x21, 0x41, 0x45, 0x4b, 0x31},
    {0x18, 0x14, 0x12, 0x7f, 0x10},
    {0x27, 0x45, 0x45, 0x45, 0x39},
    {0x3c, 0x4a, 0x49, 0x49, 0x30},
    {1, 0x71, 9, 5, 3},
    {0x36, 0x49, 0x49, 0x49, 0x36},
    {6, 0x49, 0x49, 0x29, 0x1e},
    {0x7e, 9, 9, 9, 0x7e},
    {0x7f, 0x49, 0x49, 0x49, 0x36},
    {0x3e, 0x41, 0x41, 0x41, 0x22},
    {0x7f, 0x41, 0x41, 0x22, 0x1c},
    {0x7f, 0x49, 0x49, 0x49, 0x41},
    {0x7f, 9, 9, 9, 1},
    {0x3e, 0x41, 0x49, 0x49, 0x7a},
    {0x7f, 8, 8, 8, 0x7f},
    {0, 0x41, 0x7f, 0x41, 0},
    {0x20, 0x40, 0x41, 0x3f, 1},
    {0x7f, 8, 0x14, 0x22, 0x41},
    {0x7f, 0x40, 0x40, 0x40, 0x40},
    {0x7f, 2, 0x0c, 2, 0x7f},
    {0x7f, 4, 8, 0x10, 0x7f},
    {0x3e, 0x41, 0x41, 0x41, 0x3e},
    {0x7f, 9, 9, 9, 6},
    {0x3e, 0x41, 0x51, 0x21, 0x5e},
    {0x7f, 9, 0x19, 0x29, 0x46},
    {0x46, 0x49, 0x49, 0x49, 0x31},
    {1, 1, 0x7f, 1, 1},
    {0x3f, 0x40, 0x40, 0x40, 0x3f},
    {0x1f, 0x20, 0x40, 0x20, 0x1f},
    {0x3f, 0x40, 0x38, 0x40, 0x3f},
    {0x63, 0x14, 8, 0x14, 0x63},
    {7, 8, 0x70, 8, 7},
    {0x61, 0x51, 0x49, 0x45, 0x43}};
static void glyph_oled(Screen* s, unsigned x, unsigned y, unsigned char ch) {
    if(ch >= 'a' && ch <= 'z') ch -= 32;
    const uint8_t* f = NULL;
    uint8_t other[5] = {0};
    if(ch >= '0' && ch <= '9')
        f = font[ch - '0'];
    else if(ch >= 'A' && ch <= 'Z')
        f = font[10 + ch - 'A'];
    else {
        if(ch == '!')
            other[2] = 0x5f;
        else if(ch == '-')
            memset(other, 8, 5);
        else if(ch == '.')
            other[2] = 0x40;
        else if(ch == ':')
            other[2] = 0x24;
        else if(ch == '/') {
            other[0] = 0x60;
            other[1] = 0x10;
            other[2] = 8;
            other[3] = 4;
            other[4] = 3;
        } else if(ch != ' ') {
            other[0] = 2;
            other[1] = 1;
            other[2] = 0x51;
            other[3] = 9;
            other[4] = 6;
        }
        f = other;
    }
    for(unsigned i = 0; i < 5; i++)
        for(unsigned j = 0; j < 7; j++)
            if(f[i] & (1u << j)) dot(s, x + i, y + j);
}
void screen_clear(Screen* s) {
    if(screen_oled(&s->c)) {
        memset(s->fb, 0, sizeof(s->fb));
        flush(s);
    } else
        cmd(s, 1);
}
void screen_text(Screen* s, const char* text) {
    if(screen_oled(&s->c)) {
        memset(s->fb, 0, sizeof(s->fb));
        unsigned x = 0, y = 0;
        while(*text && y < s->c.height) {
            if(*text == '\n') {
                x = 0;
                y += 8;
                text++;
                continue;
            }
            if(x > 122) {
                x = 0;
                y += 8;
                if(y >= s->c.height) break;
            }
            glyph_oled(s, x, y, *text++);
            x += 6;
        }
        flush(s);
    } else {
        cmd(s, 1);
        for(unsigned r = 0; r < s->c.rows; r++) {
            at(s, r);
            unsigned i = 0;
            while(i < s->c.cols && *text && *text != '\n') {
                lcd_byte(s, *text++, true);
                i++;
            }
            while(i++ < s->c.cols)
                lcd_byte(s, ' ', true);
            if(*text == '\n') text++;
        }
    }
}
void screen_glyph(Screen* s, const uint8_t glyph[8], uint8_t slot) {
    if(screen_oled(&s->c)) {
        memset(s->fb, 0, sizeof(s->fb));
        for(unsigned y = 0; y < s->c.height; y++)
            for(unsigned x = 0; x < 128; x++)
                if(glyph[y % 8] & (1u << (4 - x % 5))) dot(s, x, y);
        flush(s);
    } else {
        cmd(s, 1);
        cmd(s, 0x40 | ((slot & 7) << 3));
        for(unsigned r = 0; r < 8; r++)
            lcd_byte(s, glyph[r] & 31, true);
        cmd(s, 0x80);
        for(unsigned r = 0; r < s->c.rows; r++) {
            at(s, r);
            for(unsigned x = 0; x < s->c.cols; x++)
                lcd_byte(s, slot & 7, true);
        }
    }
}
void screen_pattern(Screen* s, unsigned p) {
    if(screen_oled(&s->c)) {
        memset(s->fb, 0, sizeof(s->fb));
        for(unsigned y = 0; y < s->c.height; y++)
            for(unsigned x = 0; x < 128; x++) {
                bool v = p == 0 || (p == 1 && (x + y) % 2 == 0) || (p == 2 && x % 2 == 0) ||
                         (p == 3 && y % 2 == 0) ||
                         (p == 4 && (x == 0 || x == 127 || y == 0 ||
                                     y == (unsigned)s->c.height - 1u || x == y || x == 127 - y));
                if(v) dot(s, x, y);
            }
        flush(s);
    } else {
        uint8_t g[8];
        for(unsigned y = 0; y < 8; y++)
            g[y] = p == 0 ? 31 :
                   p == 1 ? (y % 2 ? 10 : 21) :
                   p == 2 ? 21 :
                   p == 3 ? (y % 2 ? 0 : 31) :
                            (y == 0 || y == 7 ? 31 : 17);
        screen_glyph(s, g, 0);
    }
}
void screen_map(Screen* s, unsigned page) {
    if(screen_oled(&s->c)) {
        const char chars[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ !-.:/";
        char b[43];
        unsigned n = sizeof(chars) - 1;
        for(unsigned i = 0; i < n; i++)
            b[i] = chars[(page * 21 + i) % n];
        b[n] = 0;
        screen_text(s, b);
    } else {
        cmd(s, 1);
        unsigned n = s->c.cols * s->c.rows;
        for(unsigned r = 0; r < s->c.rows; r++) {
            at(s, r);
            for(unsigned x = 0; x < s->c.cols; x++)
                lcd_byte(s, (uint8_t)(page * n + r * s->c.cols + x), true);
        }
    }
}
void screen_light(Screen* s, bool on) {
    s->light = on;
    if(s->c.driver == PCF || s->c.driver == MCP)
        port(s, lightbit(s));
    else if(screen_oled(&s->c))
        screen_power(s, on);
}
void screen_power(Screen* s, bool on) {
    s->on = on;
    if(screen_oled(&s->c))
        o1(s, on ? 0xaf : 0xae);
    else
        cmd(s, on ? 0x0c : 0x08);
}
void screen_cursor(Screen* s, unsigned mode) {
    if(!screen_oled(&s->c)) {
        cmd(s, 0x80);
        cmd(s, 0x0c | (mode == 1 ? 2 : mode == 2 ? 3 : 0));
        s->on = true;
    }
}
void screen_contrast(Screen* s, uint8_t v) {
    s->c.contrast = v;
    if(screen_oled(&s->c))
        o2(s, 0x81, v);
    else if(s->c.driver == ST7032)
        st_contrast(s, v);
}
void screen_invert(Screen* s, bool v) {
    s->invert = v;
    if(screen_oled(&s->c)) o1(s, v ? 0xa7 : 0xa6);
}
void screen_scroll(Screen* s, bool right) {
    if(!screen_oled(&s->c))
        cmd(s, right ? 0x1c : 0x18);
    else {
        for(unsigned p = 0; p < s->c.height / 8; p++) {
            uint8_t* a = s->fb + p * 128;
            if(right) {
                uint8_t v = a[127];
                memmove(a + 1, a, 127);
                a[0] = v;
            } else {
                uint8_t v = a[0];
                memmove(a, a + 1, 127);
                a[127] = v;
            }
        }
        flush(s);
    }
}
bool screen_diagnostic_write(Screen* s) {
    uint8_t b[] = {0, 0xe3};
    if(screen_oled(&s->c)) return bus_tx(s->c.address, b, 2);
    if(s->c.driver == ST7032) {
        b[1] = 6;
        return bus_tx(s->c.address, b, 2);
    }
    if(s->c.driver == MCP) {
        b[0] = 9;
        b[1] = lightbit(s);
        return bus_tx(s->c.address, b, 2);
    }
    b[0] = lightbit(s);
    return bus_tx(s->c.address, b, 1);
}
