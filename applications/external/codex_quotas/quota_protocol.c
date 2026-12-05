#include "quota_protocol.h"

#include <string.h>

int quota_remaining_percent(int used_percent) {
    if(used_percent < 0) return -1;
    if(used_percent >= 100) return 0;
    return 100 - used_percent;
}

static bool read_field(const char** position, int32_t maximum, int32_t* value) {
    const char* field = *position;
    if(*field++ != ' ') return false;

    if(field[0] == '-' && field[1] == '1') {
        *value = -1;
        *position = field + 2;
        return true;
    }

    if(*field < '0' || *field > '9') return false;
    int32_t number = 0;
    do {
        number = number * 10 + (*field++ - '0');
        if(number > maximum) return false;
    } while(*field >= '0' && *field <= '9');

    *value = number;
    *position = field;
    return true;
}

static QuotaMessage parse_line(const char* line, QuotaWindow windows[2]) {
    if(strcmp(line, "CQ1?") == 0) return QuotaMessageProbe;
    if(strcmp(line, "CQ1 E") == 0) return QuotaMessageError;
    if(strncmp(line, "CQ1 ", 4) != 0 || (line[4] != 'R' && line[4] != 'D')) {
        return QuotaMessageInvalid;
    }

    const char* position = line + 5;
    QuotaWindow parsed[2];
    for(size_t i = 0; i < 2; i++) {
        int32_t percent;
        int32_t reset;
        if(!read_field(&position, 999, &percent) ||
           !read_field(&position, QUOTA_MAX_RESET_SECONDS, &reset) ||
           (percent < 0 && reset >= 0)) {
            return QuotaMessageInvalid;
        }
        parsed[i] = (QuotaWindow){.used_percent = percent, .reset_seconds = reset};
    }

    if(*position != '\0') return QuotaMessageInvalid;
    memcpy(windows, parsed, sizeof(parsed));
    return line[4] == 'D' ? QuotaMessageDemo : QuotaMessageRead;
}

QuotaMessage quota_parse_byte(QuotaParser* parser, uint8_t byte, QuotaWindow windows[2]) {
    if(byte == '\n') {
        parser->line[parser->len] = '\0';
        const QuotaMessage message = parser->overflow ? QuotaMessageInvalid :
                                                        parse_line(parser->line, windows);
        parser->len = 0;
        parser->overflow = false;
        return message;
    }

    if(parser->len == sizeof(parser->line) - 1 || byte < ' ' || byte > '~') {
        parser->overflow = true;
    }
    if(!parser->overflow) parser->line[parser->len++] = byte;
    return QuotaMessageInvalid;
}
