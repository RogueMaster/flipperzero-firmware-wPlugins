#include "protocol.h"
#include <stdio.h>
#include <string.h>

void fw_hil_health(char text[FW_HIL_BODY_SIZE + 1], const char* revision, const char* state,
                   uint32_t tick, size_t heap) {
    size_t length = strlen(revision);
    if(length >= 12 && length <= 40 && strspn(revision, "0123456789abcdef") == length &&
       (!strcmp(state, "clean") || !strcmp(state, "dirty")) && heap <= 999999) {
        int written =
            snprintf(text, FW_HIL_BODY_SIZE + 1, "HIL git=%.12s src=%s tick=%010lu heap=%06lu",
                     revision, state, (unsigned long)tick, (unsigned long)heap);
        if(written == FW_HIL_BODY_SIZE)
            return;
    }
    /* Archive builds can have unknown metadata. Fail explicitly in one packet. */
    snprintf(text, FW_HIL_BODY_SIZE + 1, "%-*s", FW_HIL_BODY_SIZE, "error: HIL health unavailable");
}

bool fw_number(const char* text, uint32_t max, uint32_t* value) {
    uint32_t n = 0;
    if(!text || !*text)
        return false;
    for(; *text; ++text) {
        if(*text < '0' || *text > '9')
            return false;
        uint32_t digit = (uint32_t)(*text - '0');
        if(digit > max || n > (max - digit) / 10)
            return false;
        n = n * 10 + digit;
    }
    *value = n;
    return true;
}

static int nibble(char c) {
    if(c >= '0' && c <= '9')
        return c - '0';
    if(c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if(c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

bool fw_mac(const char* text) {
    if(strlen(text) != 17)
        return false;
    unsigned any = 0;
    for(unsigned i = 0; i < 6; ++i) {
        int a = nibble(text[i * 3]), b = nibble(text[i * 3 + 1]);
        if(a < 0 || b < 0 || (i < 5 && text[i * 3 + 2] != ':'))
            return false;
        unsigned byte = (unsigned)(a * 16 + b);
        if(i == 0 && (byte & 1))
            return false;
        any |= byte;
    }
    return any != 0;
}

bool fw_field(const char* line, const char* key, char* value, size_t size) {
    const char* p = strchr(line, ' ');
    bool found = false;
    size_t key_size = strlen(key);
    while(p && *p) {
        ++p;
        const char* end = strchr(p, ' ');
        size_t length = end ? (size_t)(end - p) : strlen(p);
        if(length > key_size && !memcmp(p, key, key_size) && p[key_size] == '=') {
            size_t n = length - key_size - 1;
            if(found || !n || n >= size)
                return false;
            memcpy(value, p + key_size + 1, n);
            value[n] = 0;
            found = true;
        }
        p = end;
    }
    return found;
}

bool fw_uint_field(const char* line, const char* key, uint32_t* value) {
    char text[11];
    return fw_field(line, key, text, sizeof(text)) && fw_number(text, UINT32_MAX, value);
}

uint32_t fw_crc32(const uint8_t* bytes, size_t size) {
    uint32_t crc = UINT32_MAX;
    for(size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for(unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

bool fw_pair(const char* line, const char* word, uint32_t id, uint32_t seq) {
    char expected[48];
    snprintf(expected, sizeof(expected), "%s %lu %lu", word, (unsigned long)id, (unsigned long)seq);
    return !strcmp(line, expected);
}

/* Read one space-terminated decimal field without copying the UART line onto
 * the app's small stack. Like fw_number, accept leading zeroes and bound overflow. */
static bool chunk_number(const char** cursor, uint32_t max, uint32_t* value) {
    const char* p = *cursor;
    uint32_t n = 0;
    if(*p < '0' || *p > '9')
        return false;
    while(*p >= '0' && *p <= '9') {
        uint32_t digit = (uint32_t)(*p++ - '0');
        if(digit > max || n > (max - digit) / 10)
            return false;
        n = n * 10 + digit;
    }
    if(*p != ' ')
        return false;
    *cursor = p + 1;
    *value = n;
    return true;
}

bool fw_chunk(const char* line, uint32_t id, uint32_t seq, uint8_t* data, size_t* size) {
    size_t line_size = 0;
    while(line_size < FW_LINE_MAX && line[line_size])
        ++line_size;
    if(line_size == FW_LINE_MAX || strncmp(line, "DATA ", 5))
        return false;
    const char* p = line + 5;
    uint32_t got_id, got_seq, length;
    if(!chunk_number(&p, UINT32_MAX, &got_id) || !chunk_number(&p, UINT32_MAX, &got_seq) ||
       got_id != id || got_seq != seq || !chunk_number(&p, FW_CHUNK_MAX, &length) || !length ||
       (size_t)(line + line_size - p) != 9 + length * 2 || p[8] != ' ')
        return false;
    uint32_t crc = 0;
    for(unsigned i = 0; i < 8; ++i) {
        int n = nibble(p[i]);
        if(n < 0)
            return false;
        crc = (crc << 4) | (unsigned)n;
    }
    p += 9;
    for(uint32_t i = 0; i < length; ++i) {
        int a = nibble(p[i * 2]), b = nibble(p[i * 2 + 1]);
        if(a < 0 || b < 0)
            return false;
        data[i] = (uint8_t)(a * 16 + b);
    }
    if(fw_crc32(data, length) != crc)
        return false;
    *size = length;
    return true;
}

bool fw_filename(const char* name) {
    size_t n = strlen(name);
    size_t extension = n >= 8 && !strcmp(name + n - 7, ".pcapng") ? 7 : 5;
    if(n <= extension || n > FW_FILENAME_MAX || (extension == 5 && strcmp(name + n - 5, ".pcap")))
        return false;
    for(size_t i = 0; i < n - extension; ++i) {
        char c = name[i];
        if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
             c == '-' || c == '_'))
            return false;
    }
    return true;
}

bool fw_command(const char* text) {
    size_t n = strlen(text);
    if(n > FW_COMMAND_MAX)
        return false;
    for(size_t i = 0; i < n; ++i)
        if((unsigned char)text[i] < 32 || (unsigned char)text[i] > 126)
            return false;
    return true;
}

static uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool fw_pcap_feed(FwPcap* p, const uint8_t* data, size_t size) {
    static const uint8_t global[24] = {0xd4, 0xc3, 0xb2, 0xa1, 2,    0, 4, 0, 0,   0, 0, 0,
                                       0,    0,    0,    0,    0x0f, 9, 0, 0, 127, 0, 0, 0};
    if(size > FW_BYTE_LIMIT + 24u - p->bytes)
        return false;
    for(size_t i = 0; i < size; ++i) {
        uint8_t byte = data[i];
        ++p->bytes;
        if(p->phase == 3) {
            if(--p->remaining == 0) {
                ++p->records;
                p->phase = 1;
            }
            continue;
        }
        p->header[p->used++] = byte;
        if(p->phase == 0 && p->used == 24) {
            if(memcmp(p->header, global, 24))
                return false;
            p->phase = 1;
            p->used = 0;
        } else if(p->phase == 1 && p->used == 16) {
            uint32_t len = le32(p->header + 8);
            if(le32(p->header + 4) >= 1000000 || len < 15 || len > 2319 ||
               le32(p->header + 12) != len)
                return false;
            p->remaining = len;
            p->used = 0;
            p->phase = 2;
        } else if(p->phase == 2 && p->used == 15) {
            if(p->header[0] || p->header[1] || p->header[2] != 15 || p->header[3] ||
               le32(p->header + 4) != 0x2a || p->header[8] || p->header[9] ||
               p->header[12] != 0x80 || p->header[13])
                return false;
            unsigned freq = (unsigned)p->header[10] | ((unsigned)p->header[11] << 8);
            if(p->channel && freq != (p->channel == 14 ? 2484u : 2407u + p->channel * 5u))
                return false;
            p->remaining -= 15;
            p->used = 0;
            p->phase = p->remaining ? 3 : 1;
            if(!p->remaining)
                ++p->records;
        }
    }
    return true;
}

bool fw_pcap_complete(const FwPcap* p) { return p->bytes >= 24 && p->phase == 1 && p->used == 0; }
