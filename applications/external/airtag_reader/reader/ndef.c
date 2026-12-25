#include "ndef.h"

#include <string.h>

#define NDEF_FLAG_CHUNKED      (1U << 5)
#define NDEF_FLAG_SHORT_RECORD (1U << 4)
#define NDEF_FLAG_ID_LENGTH    (1U << 3)
#define NDEF_TNF_MASK          (0x07U)
#define NDEF_TNF_WELL_KNOWN    (0x01U)

// URI identifier codes, NFC Forum URI Record Type Definition, table 3
static const char* const ndef_uri_prefixes[] = {
    "",
    "http://www.",
    "https://www.",
    "http://",
    "https://",
    "tel:",
    "mailto:",
    "ftp://anonymous:anonymous@",
    "ftp://ftp.",
    "ftps://",
    "sftp://",
    "smb://",
    "nfs://",
    "ftp://",
    "dav://",
    "news:",
    "telnet://",
    "imap:",
    "rtsp://",
    "urn:",
    "pop:",
    "sip:",
    "sips:",
    "tftp:",
    "btspp://",
    "btl2cap://",
    "btgoep://",
    "tcpobex://",
    "irdaobex://",
    "file://",
    "urn:epc:id:",
    "urn:epc:tag:",
    "urn:epc:pat:",
    "urn:epc:raw:",
    "urn:epc:",
    "urn:nfc:",
};

static bool
    ndef_expand_uri(const uint8_t* payload, size_t payload_len, char* uri, size_t uri_size) {
    if(payload_len < 1) return false;

    // Reserved identifier codes must be treated as "no prefix"
    const uint8_t code = payload[0];
    const char* prefix = "";
    if(code < sizeof(ndef_uri_prefixes) / sizeof(ndef_uri_prefixes[0])) {
        prefix = ndef_uri_prefixes[code];
    }

    const size_t prefix_len = strlen(prefix);
    const size_t rest_len = payload_len - 1;
    if(prefix_len + rest_len + 1 > uri_size) return false;

    memcpy(uri, prefix, prefix_len);
    for(size_t i = 0; i < rest_len; i++) {
        const uint8_t byte = payload[i + 1];
        uri[prefix_len + i] = (byte > 0x20 && byte < 0x7F) ? (char)byte : '?';
    }
    uri[prefix_len + rest_len] = '\0';

    return true;
}

bool ndef_get_uri(const uint8_t* message, size_t message_len, char* uri, size_t uri_size) {
    size_t pos = 0;

    while(message_len - pos >= 3) {
        const uint8_t flags = message[pos++];
        const uint8_t type_len = message[pos++];

        // Chunked records are not used for URIs this short
        if(flags & NDEF_FLAG_CHUNKED) return false;

        uint32_t payload_len = 0;
        const size_t payload_len_size = (flags & NDEF_FLAG_SHORT_RECORD) ? 1 : 4;
        if(message_len - pos < payload_len_size) return false;
        for(size_t i = 0; i < payload_len_size; i++) {
            payload_len = (payload_len << 8) | message[pos++];
        }

        uint8_t id_len = 0;
        if(flags & NDEF_FLAG_ID_LENGTH) {
            if(message_len - pos < 1) return false;
            id_len = message[pos++];
        }

        if(message_len - pos < (size_t)type_len + id_len) return false;
        const uint8_t* type = &message[pos];
        pos += (size_t)type_len + id_len;

        if(message_len - pos < payload_len) return false;

        if((flags & NDEF_TNF_MASK) == NDEF_TNF_WELL_KNOWN && type_len == 1 && type[0] == 'U') {
            return ndef_expand_uri(&message[pos], payload_len, uri, uri_size);
        }

        pos += payload_len;
    }

    return false;
}
