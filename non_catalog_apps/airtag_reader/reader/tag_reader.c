#include "tag_reader.h"

#include "ndef.h"
#include "ndef_tag.h"

#include <furi.h>
#include <nfc/nfc.h>
#include <nfc/nfc_poller.h>
#include <nfc/nfc_scanner.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller.h>
#include <nfc/protocols/iso14443_4a/iso14443_4a_poller.h>

#define TAG_READER_BUFFER_SIZE  (256U)
#define TAG_READER_MAX_ATTEMPTS (5U)

#define TYPE_2_TAG_CMD_READ    (0x30U)
// 5 ms, the longest response time NFC Forum allows for READ, in carrier cycles (13.56 MHz)
#define TYPE_2_TAG_READ_FWT_FC (67800U)

struct TagReader {
    Nfc* nfc;
    NfcScanner* scanner; /**< Not NULL while looking for a tag. */
    NfcPoller* poller; /**< Not NULL while reading a tag. */

    NfcProtocol protocol;
    NfcGenericInstance* protocol_poller; /**< Only valid inside of the poller callback. */
    uint8_t attempts;
    bool detected;

    BitBuffer* tx_buffer;
    BitBuffer* rx_buffer;
    uint8_t message[NDEF_MESSAGE_MAX_SIZE];
    char url[NDEF_MESSAGE_MAX_SIZE];

    TagReaderCallback callback;
    void* context;
};

TagReader* tag_reader_alloc(void) {
    TagReader* instance = malloc(sizeof(TagReader));
    instance->nfc = nfc_alloc();
    instance->tx_buffer = bit_buffer_alloc(TAG_READER_BUFFER_SIZE);
    instance->rx_buffer = bit_buffer_alloc(TAG_READER_BUFFER_SIZE);
    return instance;
}

void tag_reader_free(TagReader* instance) {
    furi_check(instance);

    tag_reader_stop(instance);
    bit_buffer_free(instance->tx_buffer);
    bit_buffer_free(instance->rx_buffer);
    nfc_free(instance->nfc);
    free(instance);
}

void tag_reader_set_callback(TagReader* instance, TagReaderCallback callback, void* context) {
    furi_check(instance);

    instance->callback = callback;
    instance->context = context;
}

const char* tag_reader_get_url(const TagReader* instance) {
    furi_check(instance);
    return instance->url;
}

static void tag_reader_scanner_callback(NfcScannerEvent event, void* context) {
    TagReader* instance = context;

    // The scanner repeats the event until it is stopped
    if(event.type != NfcScannerEventTypeDetected || instance->detected) return;
    instance->detected = true;

    // The scanner reports the most specific protocol it can find. An AirTag may look like one of
    // the cards that build on ISO14443-4A, so check the parents as well.
    instance->protocol = NfcProtocolInvalid;
    for(size_t i = 0; i < event.data.protocol_num; i++) {
        const NfcProtocol protocol = event.data.protocols[i];
        if(protocol == NfcProtocolIso14443_4a ||
           nfc_protocol_has_parent(protocol, NfcProtocolIso14443_4a)) {
            instance->protocol = NfcProtocolIso14443_4a;
            break;
        } else if(
            protocol == NfcProtocolIso14443_3a ||
            nfc_protocol_has_parent(protocol, NfcProtocolIso14443_3a)) {
            instance->protocol = NfcProtocolIso14443_3a;
        }
    }

    const bool supported = instance->protocol != NfcProtocolInvalid;
    instance->callback(
        supported ? TagReaderEventDetected : TagReaderEventNoLink, instance->context);
}

static bool tag_reader_type_4_exchange(
    void* context,
    const uint8_t* tx,
    size_t tx_len,
    uint8_t* rx,
    size_t rx_size,
    size_t* rx_len) {
    TagReader* instance = context;

    bit_buffer_copy_bytes(instance->tx_buffer, tx, tx_len);
    bit_buffer_reset(instance->rx_buffer);
    const Iso14443_4aError error = iso14443_4a_poller_send_block(
        instance->protocol_poller, instance->tx_buffer, instance->rx_buffer);
    if(error != Iso14443_4aErrorNone) return false;

    *rx_len = bit_buffer_get_size_bytes(instance->rx_buffer);
    if(*rx_len > rx_size) return false;

    bit_buffer_write_bytes(instance->rx_buffer, rx, rx_size);
    return true;
}

static bool
    tag_reader_type_2_read(void* context, uint8_t page, uint8_t data[TYPE_2_TAG_READ_SIZE]) {
    TagReader* instance = context;

    const uint8_t command[] = {TYPE_2_TAG_CMD_READ, page};
    bit_buffer_copy_bytes(instance->tx_buffer, command, sizeof(command));
    bit_buffer_reset(instance->rx_buffer);
    const Iso14443_3aError error = iso14443_3a_poller_send_standard_frame(
        instance->protocol_poller,
        instance->tx_buffer,
        instance->rx_buffer,
        TYPE_2_TAG_READ_FWT_FC);
    if(error != Iso14443_3aErrorNone) return false;
    if(bit_buffer_get_size_bytes(instance->rx_buffer) != TYPE_2_TAG_READ_SIZE) return false;

    bit_buffer_write_bytes(instance->rx_buffer, data, TYPE_2_TAG_READ_SIZE);
    return true;
}

static NfcCommand tag_reader_poller_callback(NfcGenericEvent event, void* context) {
    TagReader* instance = context;
    instance->protocol_poller = event.instance;

    bool activated = false;
    NdefTagError error = NdefTagErrorLink;
    size_t message_len = 0;

    if(event.protocol == NfcProtocolIso14443_4a) {
        const Iso14443_4aPollerEvent* poller_event = event.event_data;
        activated = poller_event->type == Iso14443_4aPollerEventTypeReady;
        if(activated) {
            error = type_4_tag_read_ndef(
                tag_reader_type_4_exchange, instance, instance->message, &message_len);
            // Without this the poller would skip the activation on the next attempt
            if(error == NdefTagErrorLink) iso14443_4a_poller_halt(event.instance);
        }
    } else {
        const Iso14443_3aPollerEvent* poller_event = event.event_data;
        activated = poller_event->type == Iso14443_3aPollerEventTypeReady;
        if(activated) {
            error = type_2_tag_read_ndef(
                tag_reader_type_2_read, instance, instance->message, &message_len);
        }
    }

    if(error == NdefTagErrorLink && ++instance->attempts < TAG_READER_MAX_ATTEMPTS) {
        return NfcCommandReset;
    }

    TagReaderEvent result = TagReaderEventNoLink;
    if(error == NdefTagErrorNone) {
        if(ndef_get_uri(instance->message, message_len, instance->url, sizeof(instance->url))) {
            result = TagReaderEventSuccess;
        }
    } else if(!activated) {
        result = TagReaderEventLost;
    }

    instance->callback(result, instance->context);
    return NfcCommandStop;
}

void tag_reader_start(TagReader* instance) {
    furi_check(instance);
    furi_check(instance->callback);

    tag_reader_stop(instance);
    instance->detected = false;
    instance->scanner = nfc_scanner_alloc(instance->nfc);
    nfc_scanner_start(instance->scanner, tag_reader_scanner_callback, instance);
}

void tag_reader_read(TagReader* instance) {
    furi_check(instance);

    tag_reader_stop(instance);
    if(!instance->detected) return;

    instance->attempts = 0;
    instance->poller = nfc_poller_alloc(instance->nfc, instance->protocol);
    nfc_poller_start(instance->poller, tag_reader_poller_callback, instance);
}

void tag_reader_stop(TagReader* instance) {
    furi_check(instance);

    if(instance->scanner) {
        nfc_scanner_stop(instance->scanner);
        nfc_scanner_free(instance->scanner);
        instance->scanner = NULL;
    }

    if(instance->poller) {
        nfc_poller_stop(instance->poller);
        nfc_poller_free(instance->poller);
        instance->poller = NULL;
    }
}
