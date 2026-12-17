#include "xmart_sws_s003.h"

#define TAG "WSProtocolXmartSWS"

/*
 * Xmart SWS-S003 outdoor sensor (Tuya weather station), 433.92 MHz OOK.
 *
 * Encoding:
 * - Frame begins with a 5000 us pulse
 * - A zero is encoded    -700 300
 * - A one is encoded     -300 700
 * - 64 bits, then a 3100 us gap; sent 3 times in a row
 *
 * Bytes are sent LSB first. After reversing the bits of each byte:
 *    MMMMMMMM IIIIIIII IIIIIIII TTTTTTTT 0PCCTTTT HHHHHHHH SSSSSSSS XXXXXXXX
 * - M: 0x5A, or 0xA5 in the pairing frame (long button press)
 * - I: 16 bit ID, fixed per sensor; the station assigns channels itself
 * - T: 12 bit temperature, (T / 16) - 45 C
 * - P: 1 when the frame was sent by a short button press
 * - C: copy number in the burst, 1..3
 * - H: humidity, %
 * - S: slot, 2..6 (77..81 around pairing), sets the pause to the next burst
 * - X: checksum, sum of the 7 bytes before it
 *
 * Btn: 0 - scheduled, 1 - button press, 2 - pairing.
 */

#define XMART_SWS_MAGIC      0x5A
#define XMART_SWS_MAGIC_PAIR 0xA5

static const SubGhzBlockConst ws_protocol_xmart_sws_s003_const = {
    .te_short = 300,
    .te_long = 700,
    .te_delta = 150,
    .min_count_bit_for_found = 64,
};

struct WSProtocolDecoderXmartSWS {
    SubGhzProtocolDecoderBase base;

    SubGhzBlockDecoder decoder;
    WSBlockGeneric generic;
};

struct WSProtocolEncoderXmartSWS {
    SubGhzProtocolEncoderBase base;

    SubGhzProtocolBlockEncoder encoder;
    WSBlockGeneric generic;
};

typedef enum {
    XmartSWSDecoderStepReset = 0,
    XmartSWSDecoderStepSaveDuration,
    XmartSWSDecoderStepCheckDuration,
} XmartSWSDecoderStep;

const SubGhzProtocolDecoder ws_protocol_xmart_sws_s003_decoder = {
    .alloc = ws_protocol_decoder_xmart_sws_s003_alloc,
    .free = ws_protocol_decoder_xmart_sws_s003_free,

    .feed = ws_protocol_decoder_xmart_sws_s003_feed,
    .reset = ws_protocol_decoder_xmart_sws_s003_reset,

    .get_hash_data = ws_protocol_decoder_xmart_sws_s003_get_hash_data,
    .serialize = ws_protocol_decoder_xmart_sws_s003_serialize,
    .deserialize = ws_protocol_decoder_xmart_sws_s003_deserialize,
    .get_string = ws_protocol_decoder_xmart_sws_s003_get_string,
};

const SubGhzProtocolEncoder ws_protocol_xmart_sws_s003_encoder = {
    .alloc = NULL,
    .free = NULL,

    .deserialize = NULL,
    .stop = NULL,
    .yield = NULL,
};

const SubGhzProtocol ws_protocol_xmart_sws_s003 = {
    .name = WS_PROTOCOL_XMART_SWS_S003_NAME,
    .type = SubGhzProtocolWeatherStation,
    .flag = SubGhzProtocolFlag_433 | SubGhzProtocolFlag_AM | SubGhzProtocolFlag_Decodable,

    .decoder = &ws_protocol_xmart_sws_s003_decoder,
    .encoder = &ws_protocol_xmart_sws_s003_encoder,
};

void* ws_protocol_decoder_xmart_sws_s003_alloc(SubGhzEnvironment* environment) {
    UNUSED(environment);
    WSProtocolDecoderXmartSWS* instance = malloc(sizeof(WSProtocolDecoderXmartSWS));
    instance->base.protocol = &ws_protocol_xmart_sws_s003;
    instance->generic.protocol_name = instance->base.protocol->name;
    return instance;
}

void ws_protocol_decoder_xmart_sws_s003_free(void* context) {
    furi_assert(context);
    WSProtocolDecoderXmartSWS* instance = context;
    free(instance);
}

void ws_protocol_decoder_xmart_sws_s003_reset(void* context) {
    furi_assert(context);
    WSProtocolDecoderXmartSWS* instance = context;
    instance->decoder.parser_step = XmartSWSDecoderStepReset;
}

/**
 * Get a byte with its bits in normal order
 * @param data 64 bits as received
 * @param index Byte index, 0 is the first byte on air
 * @return Byte
 */
static uint8_t ws_protocol_xmart_sws_s003_byte(uint64_t data, uint8_t index) {
    return subghz_protocol_blocks_reverse_key((data >> (56 - index * 8)) & 0xFF, 8);
}

static bool ws_protocol_xmart_sws_s003_check(WSProtocolDecoderXmartSWS* instance) {
    uint64_t data = instance->decoder.decode_data;
    uint8_t magic = ws_protocol_xmart_sws_s003_byte(data, 0);
    if((magic != XMART_SWS_MAGIC) && (magic != XMART_SWS_MAGIC_PAIR)) return false;

    uint8_t sum = 0;
    for(uint8_t i = 0; i < 7; i++) {
        sum += ws_protocol_xmart_sws_s003_byte(data, i);
    }
    return sum == ws_protocol_xmart_sws_s003_byte(data, 7);
}

/**
 * Analysis of received data
 * @param instance Pointer to a WSBlockGeneric* instance
 */
static void ws_protocol_xmart_sws_s003_remote_controller(WSBlockGeneric* instance) {
    uint8_t bytes[8];
    for(uint8_t i = 0; i < 8; i++) {
        bytes[i] = ws_protocol_xmart_sws_s003_byte(instance->data, i);
    }

    instance->id = (bytes[1] << 8) | bytes[2];
    instance->battery_low = WS_NO_BATT;
    instance->channel = WS_NO_CHANNEL;
    if(bytes[0] == XMART_SWS_MAGIC_PAIR) {
        instance->btn = 2;
    } else {
        instance->btn = (bytes[4] >> 6) & 1;
    }
    instance->temp = (float)(((bytes[4] & 0x0F) << 8) | bytes[3]) / 16.0f - 45.0f;
    instance->humidity = bytes[5];
}

void ws_protocol_decoder_xmart_sws_s003_feed(void* context, bool level, uint32_t duration) {
    furi_assert(context);
    WSProtocolDecoderXmartSWS* instance = context;

    switch(instance->decoder.parser_step) {
    case XmartSWSDecoderStepReset:
        if((level) && (DURATION_DIFF(duration, ws_protocol_xmart_sws_s003_const.te_short * 16) <
                       ws_protocol_xmart_sws_s003_const.te_delta * 4)) {
            //Found sync
            instance->decoder.parser_step = XmartSWSDecoderStepSaveDuration;
            instance->decoder.decode_data = 0;
            instance->decoder.decode_count_bit = 0;
        }
        break;

    case XmartSWSDecoderStepSaveDuration:
        if(!level) {
            instance->decoder.te_last = duration;
            instance->decoder.parser_step = XmartSWSDecoderStepCheckDuration;
        } else {
            instance->decoder.parser_step = XmartSWSDecoderStepReset;
        }
        break;

    case XmartSWSDecoderStepCheckDuration:
        if(level) {
            if((DURATION_DIFF(instance->decoder.te_last, ws_protocol_xmart_sws_s003_const.te_long) <
                ws_protocol_xmart_sws_s003_const.te_delta) &&
               (DURATION_DIFF(duration, ws_protocol_xmart_sws_s003_const.te_short) <
                ws_protocol_xmart_sws_s003_const.te_delta)) {
                subghz_protocol_blocks_add_bit(&instance->decoder, 0);
                instance->decoder.parser_step = XmartSWSDecoderStepSaveDuration;
            } else if(
                (DURATION_DIFF(
                     instance->decoder.te_last, ws_protocol_xmart_sws_s003_const.te_short) <
                 ws_protocol_xmart_sws_s003_const.te_delta) &&
                (DURATION_DIFF(duration, ws_protocol_xmart_sws_s003_const.te_long) <
                 ws_protocol_xmart_sws_s003_const.te_delta)) {
                subghz_protocol_blocks_add_bit(&instance->decoder, 1);
                instance->decoder.parser_step = XmartSWSDecoderStepSaveDuration;
            } else {
                instance->decoder.parser_step = XmartSWSDecoderStepReset;
            }

            if(instance->decoder.decode_count_bit ==
               ws_protocol_xmart_sws_s003_const.min_count_bit_for_found) {
                if(ws_protocol_xmart_sws_s003_check(instance)) {
                    instance->generic.data = instance->decoder.decode_data;
                    instance->generic.data_count_bit = instance->decoder.decode_count_bit;
                    ws_protocol_xmart_sws_s003_remote_controller(&instance->generic);
                    if(instance->base.callback)
                        instance->base.callback(&instance->base, instance->base.context);
                }
                instance->decoder.parser_step = XmartSWSDecoderStepReset;
            }
        } else {
            instance->decoder.parser_step = XmartSWSDecoderStepReset;
        }
        break;
    }
}

uint8_t ws_protocol_decoder_xmart_sws_s003_get_hash_data(void* context) {
    furi_assert(context);
    WSProtocolDecoderXmartSWS* instance = context;
    // Copies of one burst differ only in the copy number and the checksum
    uint64_t data = instance->decoder.decode_data & ~0x000000000C0000FFULL;
    uint8_t hash = 0;
    for(uint8_t i = 0; i < 8; i++) {
        hash ^= data >> (i * 8);
    }
    return hash;
}

SubGhzProtocolStatus ws_protocol_decoder_xmart_sws_s003_serialize(
    void* context,
    FlipperFormat* flipper_format,
    SubGhzRadioPreset* preset) {
    furi_assert(context);
    WSProtocolDecoderXmartSWS* instance = context;
    return ws_block_generic_serialize(&instance->generic, flipper_format, preset);
}

SubGhzProtocolStatus
    ws_protocol_decoder_xmart_sws_s003_deserialize(void* context, FlipperFormat* flipper_format) {
    furi_assert(context);
    WSProtocolDecoderXmartSWS* instance = context;
    return ws_block_generic_deserialize_check_count_bit(
        &instance->generic,
        flipper_format,
        ws_protocol_xmart_sws_s003_const.min_count_bit_for_found);
}

void ws_protocol_decoder_xmart_sws_s003_get_string(void* context, FuriString* output) {
    furi_assert(context);
    WSProtocolDecoderXmartSWS* instance = context;
    furi_string_printf(
        output,
        "%s %dbit\r\n"
        "Key:0x%lX%08lX\r\n"
        "Sn:0x%lX Btn:%d\r\n"
        "Temp:%3.1f C Hum:%d%%",
        instance->generic.protocol_name,
        instance->generic.data_count_bit,
        (uint32_t)(instance->generic.data >> 32),
        (uint32_t)(instance->generic.data),
        instance->generic.id,
        instance->generic.btn,
        (double)instance->generic.temp,
        instance->generic.humidity);
}
