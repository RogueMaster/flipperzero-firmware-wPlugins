#include "uhf_radio_profile.h"

#include <string.h>

bool seader_uhf_radio_configure(
    const SeaderUhfSettings* settings,
    SeaderUhfRadioExchange exchange,
    void* context) {
    if(!settings || !exchange) return false;
    const uint8_t power[] = {(uint8_t)(settings->power_cdbm >> 8U), (uint8_t)settings->power_cdbm};
    const uint8_t commands[] = {0x07U, 0x08U, 0xB6U, 0xB7U};
    const uint8_t requests[][2] = {{settings->region}, {0U}, {power[0], power[1]}, {0U}};
    const uint8_t request_lens[] = {1U, 0U, 2U, 0U};
    const uint8_t expected[][2] = {{0U}, {settings->region}, {0U}, {power[0], power[1]}};
    const uint8_t response_lens[] = {1U, 1U, 1U, 2U};
    uint8_t reply[2] = {0};
    for(size_t i = 0U; i < sizeof(commands); i++) {
        if(!exchange(
               context,
               commands[i],
               request_lens[i] ? requests[i] : NULL,
               request_lens[i],
               reply,
               sizeof(reply),
               response_lens[i]) ||
           memcmp(reply, expected[i], response_lens[i]) != 0)
            return false;
    }
    const uint8_t hop = settings->channel == SeaderUhfChannelAuto ? 0xFFU : 0U;
    if(!exchange(context, 0xADU, &hop, 1U, reply, sizeof(reply), 1U) || reply[0] != 0U)
        return false;
    if(settings->channel == SeaderUhfChannelAuto) return true;
    return exchange(context, 0xABU, &settings->channel, 1U, reply, sizeof(reply), 1U) &&
           reply[0] == 0U && exchange(context, 0xAAU, NULL, 0U, reply, sizeof(reply), 1U) &&
           reply[0] == settings->channel;
}
