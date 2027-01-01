#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CHANNEL_NAME_SIZE 9
#define CHANNELS_MAX      48

/* Sending is only ever allowed inside this band. A channel must also leave
 * half of a 25 kHz channel free on each side of its centre frequency. */
#define TX_BAND_START_HZ   434040000UL
#define TX_BAND_END_HZ     434790000UL
#define TX_HALF_CHANNEL_HZ 12500UL

typedef struct {
    char name[CHANNEL_NAME_SIZE];
    uint32_t hz;
} Channel;

/* Fills `out` with the built-in channels and returns how many there are. */
size_t channels_load_defaults(Channel* out, size_t max);

/* Parses "NAME,462.5625". Returns false for blank, comment or malformed lines. */
bool channel_parse_line(const char* line, Channel* out);

/* True only if the whole 25 kHz channel lies inside the send band. */
bool channel_can_send(uint32_t hz);
