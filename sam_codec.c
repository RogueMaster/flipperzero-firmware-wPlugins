#include "sam_codec.h"
#include <string.h>

static bool encode_card(SeaderDerWriter* w, const CardDetails_t* card) {
    size_t end = w->offset;
    if(card->sak && !seader_der_bytes(w, 0x83, card->sak->buf, card->sak->size)) return false;
    if(card->atsOrAtqbOrAtr &&
       !seader_der_bytes(w, 0x82, card->atsOrAtqbOrAtr->buf, card->atsOrAtqbOrAtr->size))
        return false;
    return seader_der_bytes(w, 0x81, card->csn.buf, card->csn.size) &&
           seader_der_bytes(w, 0x80, card->protocol.buf, card->protocol.size) &&
           seader_der_wrap(w, 0xA0, end);
}

static bool encode_command(SeaderDerWriter* w, const SamCommand_t* command) {
    size_t end = w->offset;
    switch(command->present) {
    case SamCommand_PR_version:
        if(!seader_der_bytes(w, 0x82, NULL, 0)) return false;
        break;
    case SamCommand_PR_serialNumber:
        if(!seader_der_bytes(w, 0x96, NULL, 0)) return false;
        break;
    case SamCommand_PR_processConfigCard:
        if(!seader_der_bytes(w, 0x9A, NULL, 0)) return false;
        break;
    case SamCommand_PR_processSNMPMessage:
        if(!seader_der_bytes(
               w,
               0x94,
               command->choice.processSNMPMessage.buf,
               command->choice.processSNMPMessage.size))
            return false;
        break;
    case SamCommand_PR_cardDetected: {
        size_t card_end = w->offset;
        if(!encode_card(w, &command->choice.cardDetected.detectedCardDetails) ||
           !seader_der_wrap(w, 0xAD, card_end))
            return false;
        break;
    }
    case SamCommand_PR_requestPacs2: {
        const RequestPacs_t* request = &command->choice.requestPacs2;
        size_t pacs_end = w->offset;
        if(request->oid && !seader_der_bytes(w, 0x84, request->oid->buf, request->oid->size))
            return false;
        const uint8_t value = (uint8_t)request->contentElementTag;
        if(!seader_der_bytes(w, 0x80, &value, 1) || !seader_der_wrap(w, 0xBE, pacs_end))
            return false;
        break;
    }
    default:
        return false;
    }
    return seader_der_wrap(w, 0xA0, end);
}

static bool encode_nfc_response(SeaderDerWriter* w, const NFCResponse_t* response) {
    size_t end = w->offset;
    if(response->present == NFCResponse_PR_nfcAck) {
        if(!seader_der_bytes(w, 0x82, NULL, 0)) return false;
    } else if(response->present == NFCResponse_PR_nfcRx) {
        const NFCRx_t* rx = &response->choice.nfcRx;
        size_t rx_end = w->offset;
        if(!seader_der_bytes(w, 0x81, rx->rfStatus.buf, rx->rfStatus.size) ||
           (rx->data && !seader_der_bytes(w, 0x80, rx->data->buf, rx->data->size)) ||
           !seader_der_wrap(w, 0xA0, rx_end))
            return false;
    } else {
        return false;
    }
    return seader_der_wrap(w, 0xA0, end);
}

bool seader_sam_encode_payload(
    const Payload_t* payload,
    uint8_t* buffer,
    size_t capacity,
    size_t* offset,
    size_t* length) {
    if(!payload || !buffer || !offset || !length) return false;
    SeaderDerWriter writer = seader_der_writer(buffer, capacity);
    if(payload->present == Payload_PR_samCommand) {
        if(!encode_command(&writer, &payload->choice.samCommand)) return false;
    } else if(payload->present == Payload_PR_response) {
        const Response_t* response = &payload->choice.response;
        size_t end = writer.offset;
        if(response->present == Response_PR_nfcResponse) {
            if(!encode_nfc_response(&writer, &response->choice.nfcResponse)) return false;
        } else {
            return false;
        }
        if(!seader_der_wrap(&writer, 0xBD, end)) return false;
    } else {
        return false;
    }
    *offset = writer.offset;
    *length = capacity - writer.offset;
    return *length <= UINT8_MAX;
}
