#include "quota_protocol.h"

#include <string.h>

static bool read_field(const char** position, int32_t minimum, int32_t maximum, int32_t* value) {
    const char* field = *position;
    if(*field++ != ' ') return false;

    if(minimum < 0 && field[0] == '-' && field[1] == '1') {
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

    if(number < minimum) return false;
    *value = number;
    *position = field;
    return true;
}

static bool read_window(const char** position, QuotaWindow* window) {
    int32_t used;
    int32_t reset;
    if(!read_field(position, -1, QUOTA_MAX_PERCENT, &used) ||
       !read_field(position, -1, QUOTA_MAX_RESET_SECONDS, &reset) || (used < 0 && reset >= 0)) {
        return false;
    }
    *window = (QuotaWindow){.used_percent = used, .reset_seconds = reset};
    return true;
}

static bool parse_model(QuotaParser* parser) {
    const char* position = parser->line + strlen("CL1 M");
    QuotaModel model = {0};
    if(parser->model_count == QUOTA_MAX_MODELS || !read_window(&position, &model.window) ||
       position[0] != ' ' || position[1] == ' ') {
        return false;
    }
    const char* name = position + 1;
    const size_t length = strlen(name);
    if(length == 0 || length >= sizeof(model.name)) return false;
    memcpy(model.name, name, length);
    parser->models[parser->model_count++] = model;
    return true;
}

static QuotaMessage parse_reading(QuotaParser* parser, bool demo) {
    const char* position = parser->line + strlen("CL1 R");
    QuotaReading reading = {.demo = demo};

    for(size_t i = 0; i < 2; i++) {
        if(!read_window(&position, &reading.windows[i])) return QuotaMessageNone;
    }
    if(!read_field(&position, 0, QUOTA_MAX_AGE_SECONDS, &reading.age_seconds) ||
       *position != '\0') {
        return QuotaMessageNone;
    }

    memcpy(reading.models, parser->models, sizeof(reading.models));
    reading.model_count = parser->model_count;
    parser->reading = reading;
    return QuotaMessageReading;
}

static QuotaMessage parse_line(QuotaParser* parser) {
    const char* line = parser->line;
    if(strcmp(line, "CL1?") == 0) return QuotaMessageProbe;
    if(strcmp(line, "CL1 W") == 0) return QuotaMessageWait;
    if(strncmp(line, "CL1 R ", 6) == 0) return parse_reading(parser, false);
    if(strncmp(line, "CL1 D ", 6) == 0) return parse_reading(parser, true);
    if(strncmp(line, "CL1 E ", 6) == 0) {
        const char* position = line + strlen("CL1 E");
        int32_t code;
        if(!read_field(&position, 1, UINT8_MAX, &code) || *position != '\0') {
            return QuotaMessageNone;
        }
        parser->error = code;
        return QuotaMessageError;
    }
    return QuotaMessageNone;
}

QuotaMessage quota_parser_feed(QuotaParser* parser, uint8_t byte) {
    if(byte == '\n') {
        parser->line[parser->length] = '\0';
        if(!parser->overflow && strncmp(parser->line, "CL1 M ", 6) == 0 && parse_model(parser)) {
            parser->length = 0;
            return QuotaMessageNone;
        }
        const QuotaMessage message = parser->overflow ? QuotaMessageNone : parse_line(parser);
        quota_parser_reset(parser);
        return message;
    }

    if(parser->length == sizeof(parser->line) - 1 || byte < ' ' || byte > '~') {
        parser->overflow = true;
    }
    if(!parser->overflow) parser->line[parser->length++] = byte;
    return QuotaMessageNone;
}

void quota_parser_reset(QuotaParser* parser) {
    parser->length = 0;
    parser->overflow = false;
    parser->model_count = 0;
    memset(parser->models, 0, sizeof(parser->models));
}
