#include "display_text.h"

#include <stdio.h>
#include <string.h>

static uint32_t next_character(const char** cursor, const char* end) {
    uint32_t first = (uint8_t) * (*cursor)++;
    if(first < 0x80) return first;
    unsigned size;
    uint32_t value;
    if(first >= 0xc2 && first <= 0xdf) {
        size = 1;
        value = first & 0x1f;
    } else if(first >= 0xe0 && first <= 0xef) {
        size = 2;
        value = first & 0x0f;
    } else if(first >= 0xf0 && first <= 0xf4) {
        size = 3;
        value = first & 7;
    } else {
        return '?';
    }
    if((size_t)(end - *cursor) < size) return '?';
    for(unsigned i = 0; i < size; ++i) {
        uint8_t byte = (uint8_t)(*cursor)[i];
        if((byte & 0xc0) != 0x80) return '?';
        value = (value << 6) | (byte & 0x3f);
    }
    *cursor += size;
    return value;
}

static unsigned glyph(uint32_t value, char encoded[2], unsigned* cells) {
    if(value == 0x2264 || value == 0x2265) {
        encoded[0] = value == 0x2264 ? '<' : '>';
        encoded[1] = '=';
        *cells = 2;
        return 2;
    }
    /* The embedded font covers Latin-1. Preserve common symbols and fold the
       additional European letters used in the PDF for display only. */
    static const struct {
        uint16_t code;
        char display;
    } fallback[] = {
        {0x0101, 'a'}, {0x0103, 'a'}, {0x0105, 'a'}, {0x0107, 'c'}, {0x010b, 'c'}, {0x010c, 'C'},
        {0x010d, 'c'}, {0x0111, 'd'}, {0x0113, 'e'}, {0x0117, 'e'}, {0x0119, 'e'}, {0x011b, 'e'},
        {0x011f, 'g'}, {0x0127, 'h'}, {0x012b, 'i'}, {0x012e, 'I'}, {0x012f, 'i'}, {0x0130, 'I'},
        {0x0131, 'i'}, {0x013c, 'l'}, {0x0141, 'L'}, {0x0142, 'l'}, {0x0144, 'n'}, {0x0146, 'n'},
        {0x0151, 'o'}, {0x0159, 'r'}, {0x015a, 'S'}, {0x015b, 's'}, {0x015e, 'S'}, {0x015f, 's'},
        {0x0161, 's'}, {0x0163, 't'}, {0x0165, 't'}, {0x016b, 'u'}, {0x016d, 'u'}, {0x016f, 'u'},
        {0x0173, 'u'}, {0x017c, 'z'}, {0x017d, 'Z'}, {0x017e, 'z'}, {0x019f, 'O'}, {0x0218, 'S'},
        {0x0219, 's'}, {0x021b, 't'}, {0x0259, 'e'}, {0x201e, '"'}, {0xf020, ' '}, {0xf042, 'B'},
    };
    if(value == 0x03bc) value = 0xb5;
    if(value == 0x2116) value = '#';
    if(value == 0x00a0 || value == '\t') value = ' ';
    if(value > 0xff) {
        uint32_t original = value;
        value = '?';
        for(size_t i = 0; i < sizeof(fallback) / sizeof(*fallback); ++i) {
            if(fallback[i].code == original) {
                value = fallback[i].display;
                break;
            }
        }
    }
    *cells = 1;
    if(value >= 0xa1) {
        encoded[0] = (char)(0xc0 | (value >> 6));
        encoded[1] = (char)(0x80 | (value & 0x3f));
        return 2;
    }
    encoded[0] = value >= 0x20 && value <= 0x7e ? (char)value : '?';
    return 1;
}

void cept_display_line(CeptText* source, unsigned columns, char output[CEPT_LINE_BYTES]) {
    output[0] = '\0';
    if(!source->length || !columns) return;
    if(columns > CEPT_COLUMNS) columns = CEPT_COLUMNS;
    const char* cursor = source->text;
    const char* end = cursor + source->length;
    const char* word_break = NULL;
    size_t written = 0, break_at = 0;
    unsigned line_cells = 0;
    while(cursor < end && (*cursor == ' ' || *cursor == '\t' || *cursor == '\r'))
        ++cursor;
    while(cursor < end) {
        const char* before = cursor;
        uint32_t value = next_character(&cursor, end);
        if(value == '\n') break;
        if(value == '\r') continue;
        unsigned cells;
        char encoded[2];
        unsigned size = glyph(value, encoded, &cells);
        bool space = size == 1 && encoded[0] == ' ';
        if(space && written && output[written - 1] != ' ') {
            word_break = cursor;
            break_at = written;
        }
        if(line_cells + cells > columns) {
            cursor = before;
            if(word_break) {
                cursor = word_break;
                written = break_at;
            } else if(!written) {
                output[written++] = encoded[0];
                cursor = before;
                (void)next_character(&cursor, end);
            }
            break;
        }
        memcpy(output + written, encoded, size);
        written += size;
        line_cells += cells;
    }
    while(written && output[written - 1] == ' ')
        --written;
    output[written] = '\0';
    source->length -= (size_t)(cursor - source->text);
    source->text = cursor;
}

void cept_callsign(char output[CEPT_CALLSIGN_BYTES], const char* prefix, const char* callsign) {
    output[0] = '\0';
    if(*callsign) {
        snprintf(output, CEPT_CALLSIGN_BYTES, "%s/%s", *prefix ? prefix : "?", callsign);
    }
}

void cept_header(CeptHeader* header, const char* title, const char* prefix, const char* callsign) {
    *header = (CeptHeader){0};
    CeptText text = {title, strlen(title)};
    cept_display_line(&text, CEPT_COLUMNS, header->title);
    if(!*callsign) return;

    char call[CEPT_CALLSIGN_BYTES];
    cept_callsign(call, prefix, callsign);
    size_t cells = 0;
    for(const char* cursor = header->title; *cursor; ++cursor) {
        if(((uint8_t)*cursor & 0xc0) != 0x80) ++cells;
    }
    size_t call_length = strlen(call);
    if(call_length > CEPT_COLUMNS) {
        size_t first = call_length - strlen(callsign);
        memcpy(header->right, call, first);
        strcpy(header->second, callsign);
        header->second_right = true;
        call_length = first;
    } else {
        strcpy(header->right, call);
    }
    if(cells + call_length + 1 > CEPT_COLUMNS) {
        if(!header->second_right) {
            strcpy(header->second, header->title);
            header->title[0] = '\0';
        } else {
            text = (CeptText){title, strlen(title)};
            cept_display_line(&text, CEPT_COLUMNS - call_length - 1, header->title);
        }
    }
}

void cept_section_footer(
    char output[CEPT_LINE_BYTES],
    bool english,
    bool sections,
    bool bands,
    bool notes,
    bool prefixes) {
    const char* horizontal = sections ? "<>" : "";
    const char* vertical = bands ? "^v" : "";
    const char* note = "";
    if(notes) {
        note = sections && bands && prefixes ? "OK *" : english ? "OK Note" : "OK Anm.";
    }
    const char* prefix = prefixes ? (english ? "Hold OK Prefix" : "OK lang Präfix") : "";
    const char* after_navigation = (sections || bands) && (notes || prefixes) ? " " : "";
    const char* between_actions = notes && prefixes ? (sections || bands ? " " : "  ") : "";
    snprintf(
        output,
        CEPT_LINE_BYTES,
        "%s%s%s%s%s%s",
        horizontal,
        vertical,
        after_navigation,
        note,
        between_actions,
        prefix);
}
