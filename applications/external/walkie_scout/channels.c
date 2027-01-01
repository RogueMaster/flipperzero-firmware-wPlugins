#include "channels.h"

#include <string.h>

/* CH1-CH15: factory list of a 16-channel walkie-talkie (channel 16, 469.950 MHz,
 * is outside the CC1101's rated range, so it is left out).
 * S1-S4: channels this app may send on. */
static const Channel default_channels[] = {
    {"CH1", 462125000},  {"CH2", 462225000},  {"CH3", 462325000},  {"CH4", 462425000},
    {"CH5", 462525000},  {"CH6", 462625000},  {"CH7", 462725000},  {"CH8", 462825000},
    {"CH9", 462925000},  {"CH10", 463025000}, {"CH11", 463125000}, {"CH12", 463225000},
    {"CH13", 463525000}, {"CH14", 450225000}, {"CH15", 460325000}, {"S1", 434100000},
    {"S2", 434300000},   {"S3", 434500000},   {"S4", 434700000},
};

size_t channels_load_defaults(Channel* out, size_t max) {
    size_t count = sizeof(default_channels) / sizeof(default_channels[0]);
    if(count > max) count = max;
    memcpy(out, default_channels, count * sizeof(Channel));
    return count;
}

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool channel_parse_line(const char* line, Channel* out) {
    while(*line == ' ' || *line == '\t')
        line++;
    if(*line == '#' || *line == '\0' || *line == '\r' || *line == '\n') return false;

    size_t length = 0;
    char name[CHANNEL_NAME_SIZE];
    while(*line && *line != ',') {
        if(length < sizeof(name) - 1) name[length++] = *line;
        line++;
    }
    while(length && name[length - 1] == ' ')
        length--;
    if(*line != ',' || length == 0) return false;
    name[length] = '\0';
    line++;
    while(*line == ' ')
        line++;

    uint32_t mhz = 0;
    size_t digits = 0;
    while(is_digit(*line)) {
        mhz = mhz * 10 + (uint32_t)(*line++ - '0');
        if(++digits > 3) return false;
    }
    if(digits != 3) return false;

    uint32_t fraction = 0;
    uint32_t scale = 1000000;
    if(*line == '.') {
        line++;
        while(is_digit(*line)) {
            if(scale == 1) return false;
            scale /= 10;
            fraction += (uint32_t)(*line++ - '0') * scale;
        }
    }
    while(*line == ' ' || *line == '\r' || *line == '\n')
        line++;
    if(*line != '\0') return false;

    memcpy(out->name, name, sizeof(name));
    out->hz = mhz * 1000000 + fraction;
    return true;
}

bool channel_can_send(uint32_t hz) {
    return hz >= TX_BAND_START_HZ + TX_HALF_CHANNEL_HZ &&
           hz <= TX_BAND_END_HZ - TX_HALF_CHANNEL_HZ;
}
