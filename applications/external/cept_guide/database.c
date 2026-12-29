#include "database.h"

#include <string.h>

enum {
    HeaderSize = 32,
    IndexRowSize = CEPT_FIELDS * 4
};

static uint32_t read32(const uint8_t* value) {
    return (uint32_t)value[0] | (uint32_t)value[1] << 8 | (uint32_t)value[2] << 16 |
           (uint32_t)value[3] << 24;
}

static uint32_t crc_update(uint32_t crc, const uint8_t* bytes, size_t size) {
    static const uint32_t table[16] = {
        0x00000000,
        0x1db71064,
        0x3b6e20c8,
        0x26d930ac,
        0x76dc4190,
        0x6b6b51f4,
        0x4db26158,
        0x5005713c,
        0xedb88320,
        0xf00f9344,
        0xd6d6a3e8,
        0xcb61b38c,
        0x9b64c2b0,
        0x86d3d2d4,
        0xa00ae278,
        0xbdbdf21c,
    };
    for(size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        crc = (crc >> 4) ^ table[crc & 15u];
        crc = (crc >> 4) ^ table[crc & 15u];
    }
    return crc;
}

static bool
    read_index(CeptDatabase* db, CeptRead read, void* source, unsigned countries, uint32_t size) {
    unsigned fields = countries * CEPT_FIELDS;
    uint32_t body = HeaderSize + countries * IndexRowSize;
    db->offsets[fields] = size;
    for(unsigned country = 0; country < countries; ++country) {
        uint8_t row[IndexRowSize];
        if(!read(source, HeaderSize + country * IndexRowSize, row, sizeof(row))) return false;
        for(unsigned column = 0; column < CEPT_FIELDS; ++column) {
            unsigned field = country * CEPT_FIELDS + column;
            uint32_t offset = read32(row + column * 4);
            if(offset < body || offset >= size || (!field && offset != body) ||
               (field && offset <= db->offsets[field - 1]))
                return false;
            db->offsets[field] = offset;
        }
    }
    for(unsigned field = 0; field < fields; ++field) {
        uint32_t length = db->offsets[field + 1] - db->offsets[field];
        if(length > CEPT_MAX_TEXT || (field % CEPT_FIELDS < 2 && length == 1)) return false;
    }
    return true;
}

bool cept_open(CeptDatabase* db, CeptRead read, void* source, uint32_t size) {
    db->countries = 0;
    uint8_t header[HeaderSize];
    if(size < sizeof(header) || size > CEPT_MAX_FILE || !read(source, 0, header, sizeof(header)) ||
       memcmp(header, "CEPTDB1\0", 8) || read32(header + 8) != size || header[30] != 0)
        return false;
    unsigned countries = read32(header + 12);
    if(!countries || countries > CEPT_COUNTRIES || !read_index(db, read, source, countries, size))
        return false;

    uint32_t crc = UINT32_MAX;
    unsigned field = 0;
    uint8_t block[1024];
    for(uint32_t offset = 20; offset < size;) {
        size_t length = size - offset;
        if(length > sizeof(block)) length = sizeof(block);
        if(!read(source, offset, block, length)) return false;
        crc = crc_update(crc, block, length);
        uint32_t end = offset + length;
        uint32_t cursor = offset < db->offsets[0] ? db->offsets[0] : offset;
        while(cursor < end) {
            uint32_t terminator = db->offsets[field + 1] - 1;
            uint32_t stop = terminator < end ? terminator : end;
            if(memchr(block + (cursor - offset), 0, stop - cursor)) return false;
            cursor = stop;
            if(cursor < end && cursor == terminator) {
                if(block[cursor - offset] != 0) return false;
                ++field;
                ++cursor;
            }
        }
        offset = end;
    }
    if(~crc != read32(header + 16) || field != countries * CEPT_FIELDS) return false;
    db->read = read;
    db->source = source;
    db->countries = countries;
    memcpy(db->edition, header + 20, sizeof(db->edition));
    return true;
}

size_t cept_field_size(const CeptDatabase* db, unsigned country, unsigned column) {
    if(country >= db->countries || column >= CEPT_FIELDS) return 0;
    unsigned index = country * CEPT_FIELDS + column;
    return db->offsets[index + 1] - db->offsets[index];
}

bool cept_field(
    const CeptDatabase* db,
    unsigned country,
    unsigned column,
    char* text,
    size_t capacity) {
    size_t size = cept_field_size(db, country, column);
    return size && size <= capacity &&
           db->read(db->source, db->offsets[country * CEPT_FIELDS + column], text, size) &&
           text[size - 1] == '\0';
}

/* Preserve the Kode Dot band's mask ordering. */
const char* const cept_band_names[CEPT_BAND_COUNT] = {
    "2200 m", "630 m",  "160 m", "80 m",   "75 m", "60 m",     "40 m", "30 m",   "20 m",
    "17 m",   "15 m",   "12 m",  "10 m",   "8 m",  "6 m",      "4 m",  "2 m",    "1.25 m",
    "70 cm",  "33 cm",  "23 cm", "13 cm",  "9 cm", "6 cm",     "3 cm", "1.2 cm", "6 mm",
    "4 mm",   "2.5 mm", "2 mm",  "1.2 mm", "1 mm", "< 1.2 mm",
};

CeptText cept_take(CeptText* source, const char* separator) {
    size_t width = strlen(separator);
    const char* text = source->text;
    size_t length = source->length;
    size_t pos = 0;
    while(pos < length && (length - pos < width || memcmp(text + pos, separator, width)))
        ++pos;
    size_t consumed = pos < length ? pos + width : length;
    if(consumed) source->text += consumed;
    source->length -= consumed;
    return (CeptText){text, pos};
}

bool cept_note(CeptText line) {
    if(line.length < 3 || line.text[0] != '[') return false;
    size_t end = 1;
    while(end < line.length && line.text[end] >= '0' && line.text[end] <= '9')
        ++end;
    return end > 1 && end < line.length && line.text[end] == ']';
}

int cept_band_index(CeptText heading) {
    const char* note = memchr(heading.text, '[', heading.length);
    size_t length = note ? (size_t)(note - heading.text) : heading.length;
    while(length && heading.text[length - 1] == ' ')
        --length;
    for(int i = 0; i < CEPT_BAND_COUNT; ++i) {
        if(strlen(cept_band_names[i]) == length &&
           !memcmp(heading.text, cept_band_names[i], length)) {
            return i;
        }
    }
    return -1;
}

/* Prefix parsing shared with the Kode Dot CEPT Guide. */
enum {
    CEPT_PREFIX_SHORT,
    CEPT_PREFIX_LONG,
    CEPT_PREFIX_GENERAL,
    CEPT_PREFIX_COUNT
};

typedef unsigned CeptPrefix;
CeptText cept_prefix_sections(const char* details, unsigned kind) {
    static const char* const headings[] = {
        "Short-term call sign prefix", "Long-term call sign prefix", "Call sign prefix"};
    if(!details || (unsigned)kind >= CEPT_PREFIX_COUNT) return (CeptText){0};
    const char* heading = headings[kind];
    size_t width = strlen(heading);
    while(*details) {
        const char* end = strstr(details, "\n\n");
        size_t length = end ? (size_t)(end - details) : strlen(details);
        const char* line = memchr(details, '\n', length);
        bool first_matches = details[0] == heading[0] || details[0] == heading[0] + ('a' - 'A');
        if(line && (size_t)(line - details) >= width && line + 1 < details + length &&
           first_matches && strncmp(details + 1, heading + 1, width - 1) == 0 &&
           (details[width] == '\n' || details[width] == '[')) {
            return (CeptText){.text = details, .length = length};
        }
        if(!end) break;
        details = end + 2;
    }
    return (CeptText){0};
}

static bool prefix_code(
    const char* start,
    const char* end,
    bool allow_bare,
    char code[CEPT_PREFIX_MAX + 1]) {
    const char* cursor = start;
    unsigned length = 0;
    bool letter = false, number = false;
    while(cursor < end && length < CEPT_PREFIX_MAX) {
        unsigned char ch = (unsigned char)*cursor;
        if(ch >= 'A' && ch <= 'Z')
            letter = true;
        else if(ch == 0xc3 && end - cursor >= 2 && (unsigned char)cursor[1] == 0x98) {
            ch = '0'; /* The PDF uses a slashed zero in some callsigns. */
            number = true;
            ++cursor;
        } else if(ch < '0' || ch > '9')
            break;
        else
            number = true;
        code[length++] = (char)ch;
        ++cursor;
    }
    if(!letter || !length) return false;
    bool slash = cursor < end && *cursor == '/';
    if(slash) ++cursor;
    if(cursor < end && *cursor == '[') {
        const char* note = cursor + 1;
        while(note < end && *note >= '0' && *note <= '9')
            ++note;
        if(note > cursor + 1 && note < end && *note == ']') cursor = note + 1;
    }
    if(cursor != end || (!slash && (!allow_bare || (!number && length > 3)))) return false;
    code[length] = '\0';
    return true;
}

static size_t read_prefix_choices(
    CeptText section,
    CeptPrefix kind,
    CeptPrefixChoice* choices,
    size_t capacity) {
    if(!section.length) return 0;
    const char* end = section.text + section.length;
    const char* line = memchr(section.text, '\n', section.length);
    size_t count = 0;
    if(!line) return count;
    ++line;
    while(line < end) {
        const char* next = memchr(line, '\n', (size_t)(end - line));
        if(!next) next = end;
        bool bare_list = kind != CEPT_PREFIX_LONG;
        const char* word = line;
        while(word < next) {
            while(word < next && *word == ' ')
                ++word;
            if(word == next) break;
            const char* stop = word;
            while(stop < next && *stop != ' ' && *stop != ',' && *stop != ';')
                ++stop;
            bool separated = stop < next && (*stop == ',' || *stop == ';');
            char code[CEPT_PREFIX_MAX + 1];
            bool candidate = prefix_code(word, stop, bare_list, code);
            bare_list = bare_list && candidate && separated;
            if(candidate) {
                size_t index = 0;
                while(index < count && strcmp(choices[index].code, code) != 0)
                    ++index;
                if(index == count && count < capacity) {
                    strcpy(choices[count].code, code);
                    choices[count].paragraph = (CeptText){line, (size_t)(next - line)};
                    ++count;
                }
            }
            word = stop + (stop < next && separated);
        }
        line = next < end ? next + 1 : end;
    }
    return count;
}

size_t cept_prefix_choices(const char* details, CeptPrefixChoice* choices, size_t capacity) {
    static const CeptPrefix priority[] = {
        CEPT_PREFIX_SHORT, CEPT_PREFIX_GENERAL, CEPT_PREFIX_LONG};
    for(size_t i = 0; i < sizeof(priority) / sizeof(*priority); ++i) {
        CeptPrefix kind = priority[i];
        size_t count =
            read_prefix_choices(cept_prefix_sections(details, kind), kind, choices, capacity);
        if(count) return count;
    }
    return 0;
}

CeptText cept_prefix_annotation(const CeptPrefixChoice* choices, size_t count, size_t index) {
    if(index >= count) return (CeptText){0};
    CeptText paragraph = choices[index].paragraph;
    for(size_t i = 0; i < count; ++i) {
        if(i != index && choices[i].paragraph.text == paragraph.text) return (CeptText){0};
    }

    const char* start = paragraph.text;
    const char* end = start + paragraph.length;
    while(start < end && *start == ' ')
        ++start;
    const char* token = start;
    while(token < end && *token != ' ' && *token != ',' && *token != ';')
        ++token;
    char code[CEPT_PREFIX_MAX + 1];
    if(!prefix_code(start, token, true, code) || strcmp(code, choices[index].code)) {
        return (CeptText){0};
    }
    while(token < end && *token == ' ')
        ++token;
    return (CeptText){token, (size_t)(end - token)};
}
