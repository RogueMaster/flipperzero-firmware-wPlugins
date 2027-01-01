/* What several screens draw: text, icons and symbols. */
#include "app.h"

/*
 * ViewDispatcher/View passes the view *model* to draw callbacks (input
 * callbacks get view context instead).  The model is therefore a pointer slot
 * holding the App instance; reading the view context in a draw callback would
 * interpret one byte of heap as the whole app state.
 */
App* app_from_model(void* context) {
    return *(App**)context;
}

void refresh_view(View* view) {
    with_view_model(view, App * *model, { UNUSED(model); }, true);
}

void format_age(uint32_t ticks, char* out, size_t size) {
    uint32_t age_s = ticks / 1000;
    if(age_s < 60) {
        snprintf(out, size, "%lus", (unsigned long)age_s);
    } else if(age_s < 3600) {
        snprintf(out, size, "%lum", (unsigned long)(age_s / 60));
    } else {
        snprintf(out, size, "%luh", (unsigned long)(age_s / 3600));
    }
}

/* Without the unit */
void format_temp(char* out, size_t size, float celsius, bool fahrenheit) {
    snprintf(out, size, "%.1f", (double)(fahrenheit ? netatmo_fahrenheit(celsius) : celsius));
}

const char* wind_dir_cardinal(float deg) {
    static const char* const dirs[16] = {
        "N",
        "NNE",
        "NE",
        "ENE",
        "E",
        "ESE",
        "SE",
        "SSE",
        "S",
        "SSW",
        "SW",
        "WSW",
        "W",
        "WNW",
        "NW",
        "NNW",
    };
    int32_t d = ((int32_t)(deg + 0.5f)) % 360;
    if(d < 0) d += 360;
    return dirs[((d * 2 + 22) / 45) % 16];
}

/* Tom Thumb 4x6 (CC0 / U8g2) for compact labels. */
static const uint8_t u8g2_font_tom_thumb_4x6_tr[711] =
    "_\0\2\2\2\3\3\4\4\3\6\0\377\5\377\5\0\0\343\1\315\2\252 \5\340\315\0!\6\265\310"
    "\254\0\42\6\213\313$\25#\10\227\310\244\241\206\12$\10\227\310\215\70b\2%\10\227\310d\324F\1"
    "&\10\227\310(\65R\22'\5\251\313\10(\6\266\310\251\62)\10\226\310\304\224\24\0*\6\217\312\244"
    "\16+\7\217\311\245\225\0,\6\212\310)\0-\5\207\312\14.\5\245\310\4/\7\227\310Ve\4\60"
    "\7\227\310-k\1\61\6\226\310\255\6\62\7\227\310\350T\16\63\10\227\310\350\224\27\0\64\10\227\310$"
    "\65b\1\65\10\227\310\214\250\27\0\66\10\227\310\315\221F\0\67\10\227\310\314TF\0\70\10\227\310\214"
    "\64\324\10\71\10\227\310\214\64\342\2:\6\255\311\244\0;\6\222\310e\5<\7\227\310\246\272\0=\6"
    "\217\311\354\1>\7\227\310\344\252\4\77\10\227\310\314\224a\2@\7\227\310UC\13A\10\227\310UC"
    "\251\0B\10\227\310\250\264\322\2C\6\227\310\315ZD\10\227\310\250d-\0E\10\227\310\214\70\342\0"
    "F\10\227\310\214\70b\4G\10\227\310\315\221\222\0H\10\227\310$\65\224\12I\7\227\310\254X\15J"
    "\7\227\310\226\252\2K\10\227\310$\265\222\12L\7\227\310\304\346\0M\10\227\310\244\61\224\12N\10\227"
    "\310\244q\250\0O\7\227\310UV\5P\10\227\310\250\264b\4Q\10\227\310Uj$\1R\10\227\310"
    "\250\64V\1S\7\227\310\355\274\0T\7\227\310\254\330\2U\7\227\310$W\22V\10\227\310$\253L"
    "\0W\10\227\310$\65\206\12X\10\227\310$\325R\1Y\10\227\310$UV\0Z\7\227\310\314T\16"
    "[\7\227\310\214X\16\134\6\217\311\344\2]\7\227\310\314r\4^\5\213\313\65_\5\207\310\14`\6"
    "\212\313\304\0a\7\223\310\310\65\2b\10\227\310D\225\324\2c\6\223\310\315,d\10\227\310\246\245\222"
    "\0e\6\223\310\235\2f\10\227\310\246\264b\2g\10\227\307\35\61%\0h\10\227\310D\225\254\0i"
    "\6\265\310\244\1j\10\233\307f\30U\5k\10\227\310\304\264T\1l\7\227\310\310\326\0m\7\223\310"
    "<R\0n\7\223\310\250d\5o\7\223\310U\252\2p\10\227\307\250\244V\4q\10\227\307-\225d"
    "\0r\6\223\310\315\22s\10\223\310\215\70\22\0t\10\227\310\245\25\243\0u\7\223\310$+\11v\10"
    "\223\310$\65R\2w\7\223\310\244q\4x\7\223\310\244\62\25y\11\227\307$\225dJ\0z\7\223"
    "\310\254\221\6{\7\227\310\251:\12|\6\265\310(\1}\10\227\310\310\234\222\2~\6\213\313\215\4\0"
    "\0\0\4\377\377\0";

void draw_tiny(Canvas* canvas, uint8_t x, uint8_t y, Align align, const char* text) {
    canvas_set_custom_u8g2_font(canvas, u8g2_font_tom_thumb_4x6_tr);
    canvas_draw_str_aligned(canvas, x, y, align, AlignBottom, text);
}

/* As much of the text as fits into the width */
void draw_fitted(Canvas* canvas, uint8_t x, uint8_t y, uint8_t width, const char* text) {
    char part[32];
    snprintf(part, sizeof(part), "%s", text);
    size_t length = strlen(part);
    while(length && canvas_string_width(canvas, part) > width)
        part[--length] = '\0';
    canvas_draw_str(canvas, x, y, part);
}

/* The bar at the top of a page: a title, and at the right a small text, with a clock before it
 * if the values are old.  The page has the rows from 10 on.  Leaves FontSecondary. */
void draw_bar(Canvas* canvas, const char* title, const char* text, bool old) {
    draw_tiny(canvas, 126, 7, AlignRight, text);
    uint8_t right = 126 - canvas_string_width(canvas, text);
    if(old) {
        right -= 8;
        draw_clock(canvas, right, 1);
    }
    canvas_set_font(canvas, FontSecondary);
    draw_fitted(canvas, 2, 7, right - 5, title);
    canvas_draw_line(canvas, 0, 8, 127, 8);
}

/* Up to five lines at the bottom to choose from */
void draw_options(Canvas* canvas, const char* const* options, uint8_t count, uint8_t selected) {
    const uint8_t rows = MIN(count, 5);
    const uint8_t first = selected < rows ? 0 : selected - rows + 1;
    for(uint8_t i = first; i < first + rows; ++i) {
        uint8_t y = (rows > 3 ? 72 - rows * 10 : 42) + (i - first) * 10;
        if(i == selected) {
            canvas_draw_rbox(canvas, 0, y - 8, 128, 10, 2);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, 6, y, options[i]);
        /* There are more above or below. */
        for(uint8_t n = 0; n < 3; ++n) {
            if(i == first && first > 0)
                canvas_draw_line(canvas, 121 - n, y - 5 + n, 121 + n, y - 5 + n);
            if(i == first + rows - 1 && i + 1 < count)
                canvas_draw_line(canvas, 121 - n, y - 2 - n, 121 + n, y - 2 - n);
        }
        canvas_set_color(canvas, ColorBlack);
    }
}

/* --- Icons: XBM, one or two bytes per row, leftmost pixel in the lowest bit --- */

/* 6x6: the value is old */
void draw_clock(Canvas* canvas, uint8_t x, uint8_t y) {
    static const uint8_t clock[] = {0x1e, 0x25, 0x25, 0x2d, 0x21, 0x1e};
    canvas_draw_xbm(canvas, x, y, 6, 6, clock);
}

/* 14x7: an outline with up to four bars */
void draw_battery(Canvas* canvas, uint8_t x, uint8_t y, uint8_t level) {
    canvas_draw_frame(canvas, x, y, 13, 7);
    canvas_draw_line(canvas, x + 13, y + 2, x + 13, y + 4);
    for(uint8_t i = 0; i < level; ++i) {
        canvas_draw_box(canvas, x + 1 + i * 3, y + 1, 2, 5);
    }
}

/* An XBM twice as large */
static void draw_double(
    Canvas* canvas,
    uint8_t x,
    uint8_t y,
    uint8_t width,
    uint8_t height,
    const uint8_t* icon) {
    const uint8_t row_size = (width + 7) / 8;
    for(uint8_t row = 0; row < height; ++row) {
        for(uint8_t col = 0; col < width; ++col) {
            if(!(icon[row * row_size + col / 8] & (1u << col % 8))) continue;
            canvas_draw_box(canvas, x + col * 2, y + row * 2, 2, 2);
        }
    }
}

/* An upright, nearly empty battery, 5x9, or twice as large */
void draw_low_battery(Canvas* canvas, uint8_t x, uint8_t y, bool large) {
    static const uint8_t icon[] = {0x0e, 0x1f, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1f, 0x1f};
    if(large) {
        draw_double(canvas, x, y, 5, 9, icon);
    } else {
        canvas_draw_xbm(canvas, x, y, 5, 9, icon);
    }
}

/* Link between a module and its base: bars like those of a phone, or a cross;
 * 11x7, or twice as large.  state: see link_state() */
void draw_link(Canvas* canvas, uint8_t x, uint8_t y, uint8_t state, bool large) {
    static const uint8_t off[] = {
        0x8c, 0x01, 0xdc, 0x01, 0xf8, 0x00, 0x70, 0x00, 0xf8, 0x00, 0xdc, 0x01, 0x8c, 0x01};
    const uint8_t scale = large ? 2 : 1;
    if(state == LINK_OFF && large) {
        draw_double(canvas, x, y, 11, 7, off);
    } else if(state == LINK_OFF) {
        canvas_draw_xbm(canvas, x, y, 11, 7, off);
    } else {
        for(uint8_t bar = 0; bar < NETATMO_LINK_FULL; ++bar) {
            const uint8_t height = (3 + bar * 2) * scale;
            const uint8_t bar_x = x + bar * 4 * scale;
            const uint8_t bar_y = y + 7 * scale - height;
            if(bar < state) {
                canvas_draw_box(canvas, bar_x, bar_y, 3 * scale, height);
            } else {
                canvas_draw_frame(canvas, bar_x, bar_y, 3 * scale, height);
            }
        }
    }
}

/* 11x7 wireless symbol: what the Flipper itself receives */
void draw_wireless(Canvas* canvas, uint8_t x, uint8_t y) {
    static const uint8_t waves[] = {
        0xfc, 0x01, 0x02, 0x02, 0xf9, 0x04, 0x04, 0x01, 0x70, 0x00, 0x70, 0x00, 0x20, 0x00};
    canvas_draw_xbm(canvas, x, y, 11, 7, waves);
}

/* Seen from a module: down is what it receives from its base, up what it sends to it. */
void draw_direction(Canvas* canvas, uint8_t x, uint8_t text_y, bool to_base) {
    static const uint8_t down[] = {0x04, 0x04, 0x04, 0x04, 0x1f, 0x0e, 0x04};
    static const uint8_t up[] = {0x04, 0x0e, 0x1f, 0x04, 0x04, 0x04, 0x04};
    canvas_draw_xbm(canvas, x, text_y - 7, 5, 7, to_base ? up : down);
}

/* 13x7 and 7x9: the two kinds of systems */
static const uint8_t weather_icon[] =
    {0xe0, 0x00, 0x18, 0x01, 0x04, 0x06, 0x06, 0x08, 0x01, 0x10, 0x01, 0x10, 0xfe, 0x0f};
static const uint8_t fire_icon[] = {0x04, 0x0c, 0x1c, 0x1e, 0x3e, 0x7b, 0x71, 0x31, 0x1e};
/* 9x9: the types of modules */
static const uint8_t sun_icon[] = {
    0x10,
    0x00,
    0x82,
    0x00,
    0x38,
    0x00,
    0x44,
    0x00,
    0x45,
    0x01,
    0x44,
    0x00,
    0x38,
    0x00,
    0x82,
    0x00,
    0x10,
    0x00};
static const uint8_t house_icon[] = {
    0x10,
    0x00,
    0x28,
    0x00,
    0x44,
    0x00,
    0x82,
    0x00,
    0x01,
    0x01,
    0x82,
    0x00,
    0x82,
    0x00,
    0x82,
    0x00,
    0xfe,
    0x00};
static const uint8_t wind_icon[] = {
    0x30,
    0x00,
    0x40,
    0x00,
    0x3f,
    0x00,
    0x00,
    0x00,
    0xff,
    0x00,
    0x00,
    0x01,
    0x9f,
    0x00,
    0x20,
    0x00,
    0x18,
    0x00};
static const uint8_t rain_icon[] = {
    0x38,
    0x00,
    0x46,
    0x00,
    0x81,
    0x00,
    0x01,
    0x01,
    0xfe,
    0x00,
    0x00,
    0x00,
    0x24,
    0x01,
    0x92,
    0x00,
    0x00,
    0x00};
static const uint8_t radiator_icon[] = {
    0xff,
    0x01,
    0x55,
    0x01,
    0x55,
    0x01,
    0x55,
    0x01,
    0x55,
    0x01,
    0x55,
    0x01,
    0xff,
    0x01,
    0x82,
    0x00,
    0x82,
    0x00};
static const uint8_t thermometer_icon[] = {
    0x38,
    0x00,
    0x28,
    0x00,
    0x28,
    0x00,
    0x38,
    0x00,
    0x38,
    0x00,
    0x7c,
    0x00,
    0x7c,
    0x00,
    0x7c,
    0x00,
    0x38,
    0x00};
static const uint8_t unknown_icon[] = {
    0x3c,
    0x00,
    0x66,
    0x00,
    0x60,
    0x00,
    0x30,
    0x00,
    0x18,
    0x00,
    0x18,
    0x00,
    0x00,
    0x00,
    0x18,
    0x00,
    0x18,
    0x00};
/* The type of a module: 9x9, or twice as large */
void draw_kind(Canvas* canvas, uint8_t x, uint8_t y, NetatmoKind kind, bool large) {
    static const uint8_t* const icons[NETATMO_KIND_COUNT] = {
        [NetatmoKindOutdoor] = sun_icon,
        [NetatmoKindIndoor] = house_icon,
        [NetatmoKindWind] = wind_icon,
        [NetatmoKindRain] = rain_icon,
        [NetatmoKindValve] = radiator_icon,
        [NetatmoKindThermostat] = thermometer_icon,
    };
    const uint8_t* icon = icons[kind];
    if(!icon) icon = unknown_icon; /* not received yet, or undocumented */
    if(large) {
        draw_double(canvas, x, y, 9, 9, icon);
    } else {
        canvas_draw_xbm(canvas, x, y, 9, 9, icon);
    }
}

/* 11x14, for heating */
void draw_flame(Canvas* canvas, uint8_t x, uint8_t y) {
    static const uint8_t flame[] = {0x10, 0x00, 0x30, 0x00, 0x70, 0x00, 0x78, 0x00, 0x7c, 0x01,
                                    0x7e, 0x03, 0xfe, 0x03, 0xff, 0x07, 0xdf, 0x07, 0x8f, 0x07,
                                    0x07, 0x07, 0x07, 0x07, 0x8e, 0x03, 0xf8, 0x00};
    canvas_draw_xbm(canvas, x, y, 11, 14, flame);
}

/* The kind of system: 13x9, or large 26x14 */
void draw_system(Canvas* canvas, uint8_t x, uint8_t y, NetatmoSystem system, bool large) {
    if(system == NetatmoSystemHeating && large) {
        draw_flame(canvas, x, y);
    } else if(system == NetatmoSystemHeating) {
        canvas_draw_xbm(canvas, x, y, 7, 9, fire_icon);
    } else if(system == NetatmoSystemWeather && large) {
        draw_double(canvas, x, y, 13, 7, weather_icon);
    } else if(system == NetatmoSystemWeather) {
        canvas_draw_xbm(canvas, x, y + 1, 13, 7, weather_icon);
    }
}

static int32_t sin_deg_q8(int32_t deg) {
    static const uint8_t qsin[91] = {
        0,   4,   9,   13,  18,  22,  27,  31,  35,  40,  44,  49,  53,  57,  62,  66,
        70,  75,  79,  83,  87,  91,  96,  100, 104, 108, 112, 116, 120, 124, 127, 131,
        135, 139, 143, 146, 150, 153, 157, 160, 164, 167, 171, 174, 177, 180, 183, 186,
        190, 192, 195, 198, 201, 204, 206, 209, 211, 214, 216, 219, 221, 223, 225, 227,
        229, 231, 233, 235, 236, 238, 240, 241, 243, 244, 245, 246, 247, 248, 249, 250,
        251, 252, 253, 253, 254, 254, 254, 255, 255, 255, 255,
    };
    deg %= 360;
    if(deg < 0) deg += 360;
    if(deg <= 90) return qsin[deg];
    if(deg <= 180) return qsin[180 - deg];
    if(deg <= 270) return -(int32_t)qsin[deg - 180];
    return -(int32_t)qsin[360 - deg];
}

static int32_t cos_deg_q8(int32_t deg) {
    return sin_deg_q8(deg + 90);
}

static int32_t round_q8(int32_t val) {
    return (val + (val >= 0 ? 127 : -127)) / 255;
}

void draw_wind_rose(Canvas* canvas, int32_t cx, int32_t cy, int32_t r, int32_t deg) {
    canvas_draw_circle(canvas, cx, cy, r);

    int32_t s = sin_deg_q8(deg);
    int32_t c = cos_deg_q8(deg);

    int32_t tip_r = r - 3;
    int32_t tail_r = r - 4;
    int32_t tx = cx + round_q8(s * tip_r);
    int32_t ty = cy - round_q8(c * tip_r);
    int32_t bx = cx - round_q8(s * tail_r);
    int32_t by = cy + round_q8(c * tail_r);

    canvas_draw_line(canvas, bx, by, tx, ty);

    for(int32_t side = -1; side <= 1; side += 2) {
        int32_t bdeg = deg + 180 + side * 35;
        int32_t hx = tx + round_q8(sin_deg_q8(bdeg) * 4);
        int32_t hy = ty - round_q8(cos_deg_q8(bdeg) * 4);
        canvas_draw_line(canvas, tx, ty, hx, hy);
    }
}
