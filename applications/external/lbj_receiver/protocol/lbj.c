#include "lbj.h"

#include <string.h>

/* Message nibbles as values: digits are 0..9, the rest follows the pager charset */
#define NIB_STAR  0xA /* '*' */
#define NIB_SPACE 0xC /* ' ' */
#define NIB_DASH  0xD /* '-' */

/* Where the fields sit in the 15 nibble info message: "TTTTT SSS KKKKK" */
#define INFO_TRAIN       0
#define INFO_TRAIN_LEN   5
#define INFO_TRAIN_EXTRA 5 /* a sixth digit when the number needs it, else a space */
#define INFO_SPEED       6
#define INFO_SPEED_LEN   3
#define INFO_GAP         9
#define INFO_KM          10
#define INFO_KM_LEN      5

/* ... and in the 50 nibble extended message */
#define INFO2_CLASS    0 /* 2 ASCII bytes */
#define INFO2_LOCO     4 /* 8 digits */
#define INFO2_LOCO_LEN 8
#define INFO2_LOCO_END 12 /* 1 ASCII byte */
#define INFO2_ROUTE    14 /* 8 bytes GB2312 */
#define INFO2_LON      30 /* 9 digits dddmm.mmmm */
#define INFO2_LON_LEN  9
#define INFO2_LAT      39 /* 8 digits ddmm.mmmm */
#define INFO2_LAT_LEN  8

static const char lbj_charset[] = "0123456789*U -)(";

char lbj_nibble_char(uint8_t nibble) {
    return (nibble < 16) ? lbj_charset[nibble] : '?';
}

static bool lbj_all_digits(const uint8_t* nibbles, uint8_t len) {
    for(uint8_t i = 0; i < len; i++) {
        if(nibbles[i] > 9) return false;
    }
    return true;
}

/* Number padded with spaces; a space inside counts as zero like on the cab display */
static bool lbj_parse_number(const uint8_t* nibbles, uint8_t len, uint32_t* value) {
    uint32_t result = 0;
    bool any_digit = false;
    for(uint8_t i = 0; i < len; i++) {
        if(nibbles[i] <= 9) {
            result = result * 10 + nibbles[i];
            any_digit = true;
        } else if(nibbles[i] == NIB_SPACE) {
            result *= 10;
        } else {
            return false;
        }
    }
    *value = result;
    return any_digit;
}

/* Two nibbles to a byte; false when one of them was not received */
static bool lbj_byte(const uint8_t* nibbles, uint8_t* byte) {
    if(nibbles[0] > 15 || nibbles[1] > 15) return false;
    *byte = (uint8_t)((nibbles[0] << 4) | nibbles[1]);
    return true;
}

static uint32_t lbj_digits_value(const char* digits, uint8_t len) {
    uint32_t value = 0;
    for(uint8_t i = 0; i < len; i++)
        value = value * 10 + (uint32_t)(digits[i] - '0');
    return value;
}

uint32_t lbj_position_e5(const char* text, uint8_t degree_digits) {
    uint32_t degrees = lbj_digits_value(text, degree_digits);
    /* minutes with four decimals; a sixth of that is degrees with five */
    uint32_t minutes = lbj_digits_value(text + degree_digits, 6);
    return degrees * 100000UL + (minutes + 3) / 6;
}

static void lbj_parse_train(const uint8_t* info, LbjFrame* frame) {
    char text[INFO_TRAIN_LEN + 2];
    uint8_t len = 0;
    bool ended = false;

    for(uint8_t i = 0; i < INFO_TRAIN_LEN + 1; i++) {
        uint8_t nibble = info[INFO_TRAIN + i];
        /* The usual space, not received, or damage: a shorter number needs no sixth digit */
        if(i == INFO_TRAIN_EXTRA && (nibble > 9 || len < INFO_TRAIN_LEN)) break;
        if(nibble <= 9) {
            if(ended) { /* digits, a gap, more digits: not a train number */
                frame->train_lost = true;
                return;
            }
            text[len++] = (char)('0' + nibble);
        } else if(nibble == NIB_SPACE) {
            if(len) ended = true;
        } else {
            /* "-----" when no number is set, anything else is damage */
            frame->train_lost = nibble != NIB_DASH || len;
            return;
        }
    }
    if(!len) return;

    text[len] = '\0';
    memcpy(frame->train, text, len + 1);
    frame->flags |= LbjHasTrain;
}

static void lbj_parse_info(const uint8_t* info, LbjFrame* frame) {
    uint32_t value;

    lbj_parse_train(info, frame);

    if(lbj_parse_number(&info[INFO_SPEED], INFO_SPEED_LEN, &value) && value <= 500) {
        frame->speed = (uint16_t)value;
        frame->flags |= LbjHasSpeed;
    }
    if(lbj_parse_number(&info[INFO_KM], INFO_KM_LEN, &value)) {
        frame->km_x10 = value;
        frame->flags |= LbjHasKm;
    }
}

/* "-HHMM" (some transmitters send '*' first) */
static bool lbj_parse_time(const uint8_t* nibbles, LbjFrame* frame) {
    if(nibbles[0] != NIB_DASH && nibbles[0] != NIB_STAR) return false;
    if(!lbj_all_digits(&nibbles[1], 4)) return false;

    uint8_t hour = (uint8_t)(nibbles[1] * 10 + nibbles[2]);
    uint8_t minute = (uint8_t)(nibbles[3] * 10 + nibbles[4]);
    if(hour > 23 || minute > 59) return false;

    frame->hour = hour;
    frame->minute = minute;
    frame->flags |= LbjHasTime;
    return true;
}

static bool lbj_class_char_valid(uint8_t c) {
    return c == ' ' || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

/* Returns false when the two class bytes are damaged (not merely blank) */
static bool lbj_parse_class(const uint8_t* info2, LbjFrame* frame) {
    uint8_t a, b;
    if(!lbj_byte(&info2[INFO2_CLASS], &a) || !lbj_byte(&info2[INFO2_CLASS + 2], &b)) return false;
    if(!lbj_class_char_valid(a) || !lbj_class_char_valid(b)) return false;

    /* " K", "0K" and "K " are all plain K */
    uint8_t len = 0;
    if(a != ' ' && !(a == '0' && b != ' ')) frame->train_class[len++] = (char)a;
    if(b != ' ') frame->train_class[len++] = (char)b;
    frame->train_class[len] = '\0';
    if(len) frame->flags |= LbjHasClass;
    return true;
}

static void lbj_parse_route(const uint8_t* info2, LbjFrame* frame) {
    uint8_t route[LBJ_ROUTE_BYTES];
    bool blank = true;

    for(uint8_t i = 0; i < LBJ_ROUTE_BYTES; i++) {
        if(!lbj_byte(&info2[INFO2_ROUTE + i * 2], &route[i])) return;
        if(route[i] == 0x00) route[i] = ' ';
        if(route[i] != ' ') blank = false;
    }
    if(blank) return;

    /* Must read as GBK text: printable ASCII or lead + trail byte pairs */
    for(uint8_t i = 0; i < LBJ_ROUTE_BYTES;) {
        if(route[i] >= 0x20 && route[i] <= 0x7E) {
            i++;
        } else if(
            route[i] >= 0x81 && route[i] <= 0xFE && i + 1 < LBJ_ROUTE_BYTES &&
            route[i + 1] >= 0x40 && route[i + 1] <= 0xFE && route[i + 1] != 0x7F) {
            i += 2;
        } else {
            return;
        }
    }

    /* Some transmitters pad the name on the left: keep it left aligned */
    uint8_t lead = 0;
    while(route[lead] == ' ')
        lead++;
    memset(frame->route, ' ', LBJ_ROUTE_BYTES);
    memcpy(frame->route, route + lead, LBJ_ROUTE_BYTES - lead);
    frame->flags |= LbjHasRoute;
}

static void lbj_parse_position(const uint8_t* info2, LbjFrame* frame) {
    char lon[INFO2_LON_LEN + 1];
    char lat[INFO2_LAT_LEN + 1];

    if(!lbj_all_digits(&info2[INFO2_LON], INFO2_LON_LEN)) return;
    if(!lbj_all_digits(&info2[INFO2_LAT], INFO2_LAT_LEN)) return;
    for(uint8_t i = 0; i < INFO2_LON_LEN; i++)
        lon[i] = (char)('0' + info2[INFO2_LON + i]);
    for(uint8_t i = 0; i < INFO2_LAT_LEN; i++)
        lat[i] = (char)('0' + info2[INFO2_LAT + i]);
    lon[INFO2_LON_LEN] = '\0';
    lat[INFO2_LAT_LEN] = '\0';

    /* No fix is sent as zeros; anything far outside China is damage */
    uint32_t lon_deg = lbj_digits_value(lon, 3);
    uint32_t lon_min = lbj_digits_value(lon + 3, 2);
    uint32_t lat_deg = lbj_digits_value(lat, 2);
    uint32_t lat_min = lbj_digits_value(lat + 2, 2);
    if(lon_deg < 70 || lon_deg > 140 || lon_min > 59) return;
    if(lat_deg < 3 || lat_deg > 56 || lat_min > 59) return;

    memcpy(frame->longitude, lon, sizeof(lon));
    memcpy(frame->latitude, lat, sizeof(lat));
    frame->flags |= LbjHasPosition;
}

/* Returns true when the block looks like a real extended message */
static bool lbj_parse_info2(const uint8_t* info2, LbjFrame* frame) {
    bool class_ok = lbj_parse_class(info2, frame);

    if(lbj_all_digits(&info2[INFO2_LOCO], INFO2_LOCO_LEN)) {
        for(uint8_t i = 0; i < INFO2_LOCO_LEN; i++)
            frame->loco[i] = (char)('0' + info2[INFO2_LOCO + i]);
        frame->loco[INFO2_LOCO_LEN] = '\0';
        frame->flags |= LbjHasLoco;

        uint8_t end;
        if(lbj_byte(&info2[INFO2_LOCO_END], &end) && end >= '1' && end <= '9') {
            frame->loco_end = (uint8_t)(end - '0');
        }
    }

    lbj_parse_route(info2, frame);
    lbj_parse_position(info2, frame);

    return class_ok && (frame->flags & LbjHasLoco);
}

static void lbj_raw_text(char* text, const uint8_t* nibbles, uint8_t len) {
    for(uint8_t i = 0; i < len; i++)
        text[i] = lbj_nibble_char(nibbles[i]);
    text[len] = '\0';
}

static void lbj_decoder_clear(LbjDecoder* decoder) {
    decoder->section = LbjSectionNone;
    decoder->cw0_missing = false;
    decoder->info_implied = false;
    decoder->info2_implied = false;
    decoder->have_function = false;
    decoder->function = 0;
    decoder->info_len = 0;
    decoder->info2_len = 0;
    decoder->time_len = 0;
    memset(decoder->info_errors, 0, sizeof(decoder->info_errors));
    decoder->info_seen = false;
    decoder->info2_seen = false;
    decoder->time_seen = false;
    decoder->fixed_bits = 0;
    decoder->bad_codewords = 0;
}

/* Turn what was collected from this transmission into a frame */
static void lbj_decoder_flush(LbjDecoder* decoder) {
    if(!decoder->info_seen && !decoder->info2_seen && !decoder->time_seen) {
        lbj_decoder_clear(decoder);
        return;
    }

    LbjFrame frame;
    memset(&frame, 0, sizeof(frame));
    frame.fixed_bits = decoder->fixed_bits;
    frame.bad_codewords = decoder->bad_codewords;

    if(decoder->time_seen && decoder->time_len == LBJ_TIME_NIBBLES) {
        lbj_parse_time(decoder->time, &frame);
    }

    if(decoder->info_seen && decoder->info_len) {
        /* Some transmitters send the time on the info address with function 0 */
        bool is_time = false;
        if(decoder->info_len == LBJ_TIME_NIBBLES &&
           (!decoder->have_function || decoder->function == 0)) {
            is_time = lbj_parse_time(decoder->info, &frame);
        }

        if(!is_time) {
            uint8_t info[LBJ_INFO_NIBBLES];
            memset(info, LBJ_NIBBLE_UNKNOWN, sizeof(info));
            memcpy(info, decoder->info, decoder->info_len);

            LbjFrame parsed = frame;
            lbj_parse_info(info, &parsed);

            /* Without the address codeword the text has to be complete and well
             * formed before it is taken for a train */
            const uint16_t all = LbjHasTrain | LbjHasSpeed | LbjHasKm;
            bool accept = true;
            if(decoder->info_implied) {
                accept = decoder->info_len == LBJ_INFO_NIBBLES && (parsed.flags & all) == all &&
                         info[INFO_GAP] == NIB_SPACE;
            }
            if(accept) {
                frame = parsed;
                if(frame.flags & LbjHasTrain) {
                    /* The sixth digit of a long number sits in the second codeword */
                    frame.train_fixed = decoder->info_errors[0];
                    if(frame.train[INFO_TRAIN_LEN] && decoder->info_errors[1] > frame.train_fixed)
                        frame.train_fixed = decoder->info_errors[1];
                }
                lbj_raw_text(frame.raw_info, decoder->info, decoder->info_len);
                if(decoder->have_function) {
                    frame.function = decoder->function;
                    frame.flags |= LbjHasDirection;
                }
            }
        }
    }

    if(decoder->info2_seen && decoder->info2_len) {
        uint8_t info2[LBJ_INFO2_NIBBLES];
        memset(info2, LBJ_NIBBLE_UNKNOWN, sizeof(info2));
        memcpy(info2, decoder->info2, decoder->info2_len);

        LbjFrame parsed = frame;
        bool solid = lbj_parse_info2(info2, &parsed);
        if(solid || !decoder->info2_implied) {
            frame = parsed;
            frame.flags |= LbjHasInfo2;
            lbj_raw_text(frame.raw_info2, decoder->info2, decoder->info2_len);
            if(!(frame.flags & LbjHasDirection) && decoder->have_function) {
                frame.function = decoder->function;
                frame.flags |= LbjHasDirection;
            }
        }
    }

    /* A frame is only of use if it says which train it is, or what time it is */
    if(frame.flags & (LbjHasTrain | LbjHasLoco | LbjHasTime)) {
        decoder->stat_frames++;
        if(decoder->callback) decoder->callback(&frame, decoder->context);
    } else {
        decoder->stat_dropped++;
    }

    lbj_decoder_clear(decoder);
}

static void lbj_decoder_append(LbjDecoder* decoder, const uint8_t* nibbles) {
    uint8_t* buffer;
    uint8_t* len;
    uint8_t capacity;

    switch(decoder->section) {
    case LbjSectionInfo:
        buffer = decoder->info;
        len = &decoder->info_len;
        capacity = LBJ_INFO_NIBBLES;
        break;
    case LbjSectionInfo2:
        buffer = decoder->info2;
        len = &decoder->info2_len;
        capacity = LBJ_INFO2_NIBBLES;
        break;
    case LbjSectionTime:
        buffer = decoder->time;
        len = &decoder->time_len;
        capacity = LBJ_TIME_NIBBLES;
        break;
    default:
        return;
    }

    for(uint8_t i = 0; i < 5 && *len < capacity; i++)
        buffer[(*len)++] = nibbles[i];
    /* The messages have a fixed length */
    if(*len >= capacity) decoder->section = LbjSectionNone;
}

static void lbj_decoder_codeword(LbjDecoder* decoder, const PocsagEvent* event) {
    uint8_t nibbles[5];

    if(event->errors == POCSAG_CW_BAD) {
        if(event->index == 0) {
            decoder->cw0_missing = true;
        } else if(
            event->index == 4 && decoder->section == LbjSectionNone &&
            decoder->info_len == LBJ_INFO_NIBBLES && !decoder->info2_seen) {
            /* The extended message follows the info message in codeword 4.
             * Its address is damaged; collect what follows and judge it by content. */
            decoder->section = LbjSectionInfo2;
            decoder->info2_seen = true;
            decoder->info2_implied = true;
            decoder->info2_len = 0;
            decoder->bad_codewords++;
        } else if(decoder->section != LbjSectionNone) {
            memset(nibbles, LBJ_NIBBLE_UNKNOWN, sizeof(nibbles));
            lbj_decoder_append(decoder, nibbles);
            decoder->bad_codewords++;
        }
        return;
    }

    uint32_t codeword = event->codeword;

    if(codeword == POCSAG_IDLE_WORD) {
        decoder->section = LbjSectionNone;
        /* Nothing more can follow once the extended message slot has passed */
        if(event->index >= 4) lbj_decoder_flush(decoder);
        return;
    }

    if(!pocsag_codeword_is_message(codeword)) {
        uint32_t ric = (codeword >> 13) * 8 + event->index / 2;
        uint8_t function = (codeword >> 11) & 3;

        decoder->section = LbjSectionNone;
        if(ric == LBJ_RIC_INFO && !decoder->info_seen) {
            decoder->section = LbjSectionInfo;
            decoder->info_seen = true;
            decoder->info_len = 0;
            decoder->have_function = true;
            decoder->function = function;
        } else if(ric == LBJ_RIC_INFO2 && !decoder->info2_seen) {
            decoder->section = LbjSectionInfo2;
            decoder->info2_seen = true;
            decoder->info2_len = 0;
            if(!decoder->have_function) {
                decoder->have_function = true;
                decoder->function = function;
            }
        } else if(ric == LBJ_RIC_TIME && !decoder->time_seen) {
            decoder->section = LbjSectionTime;
            decoder->time_seen = true;
            decoder->time_len = 0;
        } else {
            return;
        }
        decoder->fixed_bits += event->errors;
        return;
    }

    if(decoder->section == LbjSectionNone) {
        if(event->index == 1 && decoder->cw0_missing && !decoder->info_seen) {
            /* Message right behind an unreadable codeword 0: most likely ours */
            decoder->section = LbjSectionInfo;
            decoder->info_seen = true;
            decoder->info_implied = true;
            decoder->info_len = 0;
            decoder->bad_codewords++;
        } else {
            return;
        }
    }

    uint32_t data = (codeword >> 11) & 0xFFFFFUL;
    for(uint8_t i = 0; i < 5; i++) {
        uint8_t v = (data >> (16 - 4 * i)) & 0xF;
        /* Each digit is sent least significant bit first */
        nibbles[i] = (uint8_t)(((v & 1) << 3) | ((v & 2) << 1) | ((v & 4) >> 1) | ((v & 8) >> 3));
    }
    decoder->fixed_bits += event->errors;
    if(decoder->section == LbjSectionInfo && decoder->info_len < LBJ_INFO_NIBBLES)
        decoder->info_errors[decoder->info_len / 5] = event->errors;
    lbj_decoder_append(decoder, nibbles);
}

void lbj_decoder_init(LbjDecoder* decoder, LbjFrameCallback callback, void* context) {
    memset(decoder, 0, sizeof(*decoder));
    decoder->callback = callback;
    decoder->context = context;
}

void lbj_decoder_on_pocsag_event(const PocsagEvent* event, void* context) {
    LbjDecoder* decoder = context;

    switch(event->type) {
    case PocsagEventSync:
    case PocsagEventLost:
        lbj_decoder_flush(decoder);
        break;
    case PocsagEventCodeword:
        lbj_decoder_codeword(decoder, event);
        break;
    }
}
