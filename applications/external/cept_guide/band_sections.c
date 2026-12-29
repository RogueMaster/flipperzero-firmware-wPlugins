#include "band_sections.h"

#include <string.h>

CeptBand cept_take_band(CeptText* source) {
    CeptText body = cept_take(source, "\x1e");
    CeptText heading = cept_take(&body, "\n");
    return (CeptBand){heading, body, cept_band_index(heading)};
}

static bool equal(CeptText first, CeptText second) {
    return first.length == second.length &&
           (!first.length || !memcmp(first.text, second.text, first.length));
}

static void skip_space(CeptText* text) {
    while(text->length && (*text->text == ' ' || *text->text == '\t')) {
        ++text->text;
        --text->length;
    }
}

static bool digit(char ch) {
    return ch >= '0' && ch <= '9';
}

static void advance(CeptText* text, size_t count) {
    text->text += count;
    text->length -= count;
}

static bool take_number(CeptText* text, CeptText* number) {
    skip_space(text);
    size_t count = 0;
    while(count < text->length && digit(text->text[count]))
        ++count;
    if(!count) return false;
    if(count < text->length && text->text[count] == '.') {
        size_t first_decimal = ++count;
        while(count < text->length && digit(text->text[count]))
            ++count;
        if(first_decimal == count) return false;
    }
    *number = (CeptText){text->text, count};
    advance(text, count);
    return true;
}

static uint64_t take_scale(CeptText* text, CeptText* unit) {
    static const char* const names[] = {"Hz", "kHz", "MHz", "GHz", "THz"};
    skip_space(text);
    uint64_t scale = 1;
    for(size_t i = 0; i < sizeof(names) / sizeof(*names); ++i, scale *= 1000) {
        size_t length = strlen(names[i]);
        if(text->length >= length && !memcmp(text->text, names[i], length)) {
            *unit = (CeptText){text->text, length};
            advance(text, length);
            return scale;
        }
    }
    return 0;
}

static bool to_hz(CeptFrequency* frequency, uint64_t scale) {
    uint64_t whole = 0;
    uint64_t fraction = 0;
    uint64_t place = scale;
    bool decimal = false;
    for(size_t i = 0; i < frequency->number.length; ++i) {
        char ch = frequency->number.text[i];
        if(ch == '.') {
            decimal = true;
            continue;
        }
        unsigned value = ch - '0';
        if(decimal) {
            place /= 10;
            if(!place && value) return false;
            fraction += place * value;
        } else {
            if(whole > (UINT64_MAX - value) / 10) return false;
            whole = whole * 10 + value;
        }
    }
    if(whole > (UINT64_MAX - fraction) / scale) return false;
    frequency->hz = whole * scale + fraction;
    return true;
}

static bool read_range(CeptText line, CeptSection* section) {
    CeptFrequency* lower = &section->lower;
    CeptFrequency* upper = &section->upper;
    if(!take_number(&line, &lower->number)) return false;
    uint64_t lower_scale = take_scale(&line, &lower->unit);
    skip_space(&line);
    if(!line.length || *line.text != '-') return false;
    advance(&line, 1);
    if(!take_number(&line, &upper->number)) return false;
    uint64_t upper_scale = take_scale(&line, &upper->unit);
    if(!upper_scale) return false;
    if(!lower_scale) {
        lower_scale = upper_scale;
        lower->unit = upper->unit;
    }
    section->range_suffix = line;
    skip_space(&line);
    /* A range can carry numbered references; any other suffix is ambiguous. */
    while(line.length) {
        if(*line.text != '[') return false;
        advance(&line, 1);
        size_t digits = 0;
        while(digits < line.length && digit(line.text[digits]))
            ++digits;
        if(!digits || digits == line.length || line.text[digits] != ']') return false;
        advance(&line, digits + 1);
        skip_space(&line);
    }
    return to_hz(lower, lower_scale) && to_hz(upper, upper_scale) && lower->hz < upper->hz;
}

static bool unresolved_note(CeptText notes) {
    static const char* const unresolved[] = {"Footnote missing", "multiple notes"};
    for(size_t i = 0; i < sizeof(unresolved) / sizeof(*unresolved); ++i) {
        CeptText text = notes;
        if(cept_take(&text, unresolved[i]).length < notes.length) return true;
    }
    return false;
}

static bool next_raw(CeptSections* sections, CeptSection* section) {
    while(!sections->band.body.length && !sections->empty_section) {
        if(!sections->bands.length) return false;
        CeptBand band = cept_take_band(&sections->bands);
        if(sections->selected.known >= 0 ? band.known != sections->selected.known :
                                           band.heading.text != sections->selected.heading.text)
            continue;
        sections->band = band;
        sections->empty_section = !band.body.length;
    }
    sections->empty_section = false;
    CeptText raw = cept_take(&sections->band.body, "\n\n");
    *section = (CeptSection){.heading = sections->band.heading, .body = raw};
    CeptText lines = raw;
    while(lines.length) {
        CeptText line = cept_take(&lines, "\n");
        if(!cept_note(line)) continue;
        section->body.length = (size_t)(line.text - raw.text);
        section->notes = (CeptText){line.text, raw.length - section->body.length};
        break;
    }
    section->privileges = section->body;
    CeptText frequency = cept_take(&section->privileges, "\n");
    section->combinable = section->privileges.length && !unresolved_note(section->notes) &&
                          read_range(frequency, section);
    return true;
}

bool cept_next_section(CeptSections* sections, CeptSection* section) {
    if(!next_raw(sections, section)) return false;
    while(section->combinable) {
        CeptSections remaining = *sections;
        CeptSection next;
        if(!next_raw(&remaining, &next) || !next.combinable ||
           section->upper.hz != next.lower.hz || !equal(section->heading, next.heading) ||
           !equal(section->privileges, next.privileges) || !equal(section->notes, next.notes) ||
           !equal(section->range_suffix, next.range_suffix))
            break;
        section->upper = next.upper;
        section->combined = true;
        *sections = remaining;
    }
    return true;
}
