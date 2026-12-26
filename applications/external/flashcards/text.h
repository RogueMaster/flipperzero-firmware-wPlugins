/* Textdarstellung: UTF-8, Umlaute und Akzente, Zusatzzeichen, Umbruch. */
#pragma once
#include <gui/canvas.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TEXT_SEPARATOR   '\x1f' /* Trennlinie zwischen Frage und Antwort */
#define TEXT_GLYPH_CACHE 128

/* Ein vom Konverter mitgeliefertes Zeichen, 16x16, Grundlinie unter Zeile 13. */
typedef struct {
    uint32_t cp;
    uint8_t width;
    bool big;
    uint8_t rows[32];
} ExtGlyph;

typedef struct {
    ExtGlyph* items;
    uint16_t count;
} GlyphCache;

typedef struct {
    bool ready;
    bool bold;
    uint8_t ascii[95];
    const GlyphCache* extra;
} TextStyle;

typedef struct {
    uint16_t start;
    uint16_t len;
    uint8_t height;
    bool separator;
} TextLine;

uint32_t text_next(const char** p, const char* end);
bool text_is_builtin(uint32_t cp);

/* Entfernt HTML-Tags und loest Entities auf, direkt im Puffer. */
void text_strip_html(char* s);
void text_trim(char* s);

/* Liest die Zeichenbreiten der Systemschrift aus, nur im Draw-Callback. */
void text_style_prepare(TextStyle* style, Canvas* canvas, bool bold);
uint16_t text_width(const TextStyle* style, const char* s, size_t len);
uint8_t text_line_height(const TextStyle* style);
size_t text_layout(
    const TextStyle* style,
    const char* s,
    uint8_t max_width,
    TextLine* lines,
    size_t max_lines);

/* y ist die Grundlinie. inverted = weisse Schrift auf schwarzem Grund. */
void text_draw(
    Canvas* canvas,
    const TextStyle* style,
    int32_t x,
    int32_t y,
    const char* s,
    size_t len,
    bool inverted);
