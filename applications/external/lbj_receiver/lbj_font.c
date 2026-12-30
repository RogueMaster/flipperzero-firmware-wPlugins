#include "lbj_font.h"

#include <furi.h>

#define TAG "LbjFont"

#define FONT_PATH               APP_ASSETS_PATH("gb2312_12.bin")
#define FONT_MAGIC              "LBJF"
#define FONT_VERSION            1
#define FONT_TRAIL_FIRST        0xA1
/* Full width forms of ASCII are row 0xA3 of GB2312, in ASCII order */
#define FONT_ASCII_LEAD         0xA3
#define FONT_ASCII_TRAIL_OFFSET 0x80

typedef struct {
    char magic[4];
    uint8_t version;
    uint8_t glyph_width;
    uint8_t glyph_height;
    uint8_t glyph_bytes;
    uint8_t first_lead;
    uint8_t rows;
    uint8_t columns;
    uint8_t reserved;
} FURI_PACKED LbjFontHeader;

struct LbjFont {
    File* file;
    bool loaded;
    LbjFontHeader header;
};

LbjFont* lbj_font_alloc(Storage* storage) {
    LbjFont* font = malloc(sizeof(LbjFont));
    font->file = storage_file_alloc(storage);
    font->loaded = false;

    if(storage_file_open(font->file, FONT_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        const LbjFontHeader* header = &font->header;
        size_t got = storage_file_read(font->file, &font->header, sizeof(LbjFontHeader));
        font->loaded = got == sizeof(LbjFontHeader) &&
                       memcmp(header->magic, FONT_MAGIC, sizeof(header->magic)) == 0 &&
                       header->version == FONT_VERSION && header->glyph_width == LBJ_GLYPH_SIZE &&
                       header->glyph_height == LBJ_GLYPH_SIZE &&
                       header->glyph_bytes == LBJ_GLYPH_BYTES && header->rows > 0 &&
                       header->columns > 0;
    }
    if(!font->loaded) {
        FURI_LOG_W(TAG, "No font at %s: route names will not be shown", FONT_PATH);
        storage_file_close(font->file);
    }

    return font;
}

void lbj_font_free(LbjFont* font) {
    furi_check(font);
    if(font->loaded) storage_file_close(font->file);
    storage_file_free(font->file);
    free(font);
}

bool lbj_font_is_loaded(LbjFont* font) {
    furi_check(font);
    return font->loaded;
}

/* Position of a character in the tables of the file, -1 if it is outside them */
static int32_t lbj_font_index(const LbjFont* font, uint8_t lead, uint8_t trail) {
    const LbjFontHeader* header = &font->header;
    if(lead < header->first_lead || lead >= header->first_lead + header->rows) return -1;
    if(trail < FONT_TRAIL_FIRST || trail >= FONT_TRAIL_FIRST + header->columns) return -1;
    return (lead - header->first_lead) * header->columns + (trail - FONT_TRAIL_FIRST);
}

static uint16_t lbj_font_unicode(LbjFont* font, uint8_t lead, uint8_t trail) {
    int32_t index = lbj_font_index(font, lead, trail);
    if(!font->loaded || index < 0) return 0;

    uint8_t value[2];
    uint32_t offset = sizeof(LbjFontHeader) + (uint32_t)index * 2;
    if(!storage_file_seek(font->file, offset, true)) return 0;
    if(storage_file_read(font->file, value, sizeof(value)) != sizeof(value)) return 0;
    return (uint16_t)(value[0] | (value[1] << 8));
}

static bool lbj_font_glyph(LbjFont* font, uint8_t lead, uint8_t trail, uint8_t* glyph) {
    int32_t index = lbj_font_index(font, lead, trail);
    if(!font->loaded || index < 0) return false;

    const LbjFontHeader* header = &font->header;
    uint32_t offset = sizeof(LbjFontHeader) + (uint32_t)header->rows * header->columns * 2 +
                      (uint32_t)index * LBJ_GLYPH_BYTES;
    if(!storage_file_seek(font->file, offset, true)) return false;
    return storage_file_read(font->file, glyph, LBJ_GLYPH_BYTES) == LBJ_GLYPH_BYTES;
}

/* A box for a character that has no glyph */
static void lbj_font_missing_glyph(uint8_t* glyph) {
    memset(glyph, 0, LBJ_GLYPH_BYTES);
    for(uint8_t row = 2; row <= 10; row++) {
        uint16_t line = (row == 2 || row == 10) ? 0x03FE : 0x0202;
        glyph[row * 2] = line & 0xFF;
        glyph[row * 2 + 1] = line >> 8;
    }
}

/* Without the spaces or zeros it is padded with */
static uint8_t lbj_font_text_length(const uint8_t* text, uint8_t length) {
    while(length > 0 && (text[length - 1] == ' ' || text[length - 1] == 0x00))
        length--;
    return length;
}

/* One cell per character: never more cells than bytes of text */
static uint8_t lbj_font_render(
    LbjFont* font,
    const uint8_t* text,
    uint8_t length,
    uint8_t (*glyphs)[LBJ_GLYPH_BYTES],
    uint8_t max_cells) {
    furi_check(font);
    if(!font->loaded) return 0;

    length = lbj_font_text_length(text, length);
    uint8_t cells = 0;
    for(uint8_t i = 0; i < length && cells < max_cells; cells++) {
        uint8_t* glyph = glyphs[cells];
        bool found;
        if(text[i] < 0x80) {
            if(text[i] <= ' ') {
                memset(glyph, 0, LBJ_GLYPH_BYTES);
                found = true;
            } else {
                found = lbj_font_glyph(
                    font, FONT_ASCII_LEAD, text[i] + FONT_ASCII_TRAIL_OFFSET, glyph);
            }
            i += 1;
        } else {
            found = (i + 1 < length) && lbj_font_glyph(font, text[i], text[i + 1], glyph);
            i += 2;
        }
        if(!found) lbj_font_missing_glyph(glyph);
    }

    return cells;
}

uint8_t lbj_font_render_route(
    LbjFont* font,
    const uint8_t* route,
    uint8_t glyphs[LBJ_ROUTE_CELLS][LBJ_GLYPH_BYTES]) {
    return lbj_font_render(font, route, LBJ_ROUTE_BYTES, glyphs, LBJ_ROUTE_CELLS);
}

uint8_t lbj_font_render_station(
    LbjFont* font,
    const uint8_t* station,
    uint8_t glyphs[LBJ_STATION_CELLS][LBJ_GLYPH_BYTES]) {
    return lbj_font_render(font, station, LBJ_STATION_BYTES, glyphs, LBJ_STATION_CELLS);
}

void lbj_font_route_utf8(LbjFont* font, const uint8_t* route, FuriString* text) {
    furi_check(font);
    furi_string_reset(text);

    uint8_t length = lbj_font_text_length(route, LBJ_ROUTE_BYTES);
    for(uint8_t i = 0; i < length;) {
        if(route[i] < 0x80) {
            furi_string_push_back(text, (route[i] < ' ') ? ' ' : (char)route[i]);
            i += 1;
        } else {
            uint16_t unicode = (i + 1 < length) ? lbj_font_unicode(font, route[i], route[i + 1]) :
                                                  0;
            if(unicode) {
                furi_string_utf8_push(text, unicode);
            } else {
                furi_string_push_back(text, '?');
            }
            i += 2;
        }
    }
}
