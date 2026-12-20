#include "sam_codec.h"
#include "snmp_ber_view.h"
#include <string.h>

static bool take(SeaderBytesView* input, uint8_t expected, SeaderBytesView* value) {
    if(!input || !input->ptr || !input->len) return false;
    SeaderBerCursor cursor;
    SeaderBerTlvView tlv;
    seader_ber_cursor_init(&cursor, input->ptr, input->len);
    if(!seader_ber_next_tlv(&cursor, &tlv) || tlv.tag != expected) return false;
    input->ptr += cursor.offset;
    input->len -= cursor.offset;
    if(value) *value = tlv.value;
    return true;
}
static bool single(SeaderBytesView input, uint8_t tag, SeaderBytesView* value) {
    return take(&input, tag, value) && !input.len;
}
static bool optional(SeaderBytesView* input, uint8_t tag, SeaderBytesView* value, bool* found) {
    *found = input->len && input->ptr[0] == tag;
    return !*found || take(input, tag, value);
}
static OCTET_STRING_t borrowed(SeaderBytesView value) {
    OCTET_STRING_t string = {0};
    string.buf = (uint8_t*)value.ptr;
    string.size = value.len;
    return string;
}
static bool integer(SeaderBytesView value, uint32_t* out) {
    return seader_ber_parse_uint32(value, out);
}
bool seader_sam_decode_version(const uint8_t* bytes, size_t length, uint8_t version[2]) {
    if(!bytes || !version || length > 60U) return false;
    SeaderBytesView input = {bytes, length}, field;
    if(!take(&input, 0x80, &field) || field.len != 2U) return false;
    const uint8_t* parsed_version = field.ptr;
    if(!take(&input, 0x81, NULL) || !take(&input, 0x82, NULL)) return false;
    if(input.len) {
        if(!single(input, 0xA5, &input)) return false;
        for(uint8_t tag = 0x80; tag <= 0x83; ++tag)
            if(!take(&input, tag, NULL)) return false;
        if(input.len) return false;
    }
    memcpy(version, parsed_version, 2U);
    return true;
}

static bool signed_integer(SeaderBytesView value, long* out) {
    if(!value.ptr || !value.len || value.len > 5U || !out) return false;
    uint64_t parsed = 0;
    for(size_t i = 0; i < value.len; ++i)
        parsed = (parsed << 8U) | value.ptr[i];
    int64_t signed_value = (value.ptr[0] & 0x80U) ?
                               (int64_t)parsed - (INT64_C(1) << (value.len * 8U)) :
                               (int64_t)parsed;
    if(signed_value < INT32_MIN || signed_value > INT32_MAX) return false;
    *out = (long)signed_value;
    return true;
}

static bool decode_response(SeaderDecodedPayload* decoded, SeaderBytesView body) {
    Response_t* response = &decoded->payload.choice.response;
    if(body.ptr[0] == 0x8A) {
        SeaderBytesView value;
        if(!single(body, 0x8A, &value)) return false;
        response->present = Response_PR_samResponse;
        response->choice.samResponse = borrowed(value);
        return true;
    }
    if(body.ptr[0] != 0xB3 || !single(body, 0xB3, &body) || !single(body, 0xA0, &body))
        return false;
    response->present = Response_PR_samResponse2;
    SamResponse2_t* sam = &response->choice.samResponse2;
    sam->present = SamResponse2_PR_pacs;
    Pacs2_t* pacs = &sam->choice.pacs;
    SeaderBytesView field;
    bool found;
    if(!optional(&body, 0x80, &field, &found)) return false;
    if(found) {
        decoded->bits = borrowed(field);
        pacs->bits = &decoded->bits;
    }
    if(!optional(&body, 0x81, &field, &found)) return false;
    if(found) {
        decoded->oid = borrowed(field);
        pacs->oid = &decoded->oid;
    }
    if(!optional(&body, 0x82, &field, &found)) return false;
    if(found) {
        uint32_t media_type;
        if(!integer(field, &media_type)) return false;
        decoded->media_type = (SoMediaEdgeType_t)media_type;
        pacs->type = &decoded->media_type;
    }
    return !body.len;
}

static bool decode_nfc_command(SeaderDecodedPayload* decoded, SeaderBytesView body) {
    NFCCommand_t* command = &decoded->payload.choice.nfcCommand;
    if(body.ptr[0] == 0x82) {
        if(!single(body, 0x82, &body) || body.len) return false;
        command->present = NFCCommand_PR_nfcOff;
        return true;
    }
    if(!single(body, 0xA1, &body)) return false;
    command->present = NFCCommand_PR_nfcSend;
    NFCSend_t* send = &command->choice.nfcSend;
    SeaderBytesView field;
    bool found;
    if(!take(&body, 0x80, &field)) return false;
    send->data = borrowed(field);
    if(!take(&body, 0x81, &field)) return false;
    send->protocol = borrowed(field);
    if(!take(&body, 0x82, &field) || !signed_integer(field, &send->timeOut)) return false;
    if(!optional(&body, 0x85, &field, &found)) return false;
    if(found) {
        decoded->format = borrowed(field);
        send->format = &decoded->format;
    }
    return !body.len;
}

bool seader_sam_decode_payload(SeaderDecodedPayload* decoded, const uint8_t* bytes, size_t length) {
    if(!decoded || !bytes || !length) return false;
    memset(decoded, 0, sizeof(*decoded));
    SeaderBytesView body;
    SeaderBytesView input = {bytes, length};
    const uint8_t tag = bytes[0];
    if(!single(input, tag, &body) || !body.len) return false;
    switch(tag) {
    case 0xBD:
        decoded->payload.present = Payload_PR_response;
        return decode_response(decoded, body);
    case 0xA1:
        decoded->payload.present = Payload_PR_nfcCommand;
        return decode_nfc_command(decoded, body);
    case 0xBE: {
        decoded->payload.present = Payload_PR_errorResponse;
        ErrorResponse_t* error = &decoded->payload.choice.errorResponse;
        SeaderBytesView field;
        if(!take(&body, 0x80, &field) || !signed_integer(field, &error->errorCode) ||
           !single(body, 0x81, &field))
            return false;
        error->data = borrowed(field);
        return true;
    }
    default:
        return false;
    }
}
