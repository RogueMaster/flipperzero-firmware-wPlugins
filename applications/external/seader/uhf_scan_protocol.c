#include "uhf_scan_protocol.h"

#include "uhf_frame.h"

#include <string.h>

void seader_uhf_scan_parser_reset(SeaderUhfScanParser* parser) {
    if(parser) memset(parser, 0, sizeof(*parser));
}

static void seader_uhf_scan_parser_resync(SeaderUhfScanParser* parser) {
    for(size_t start = 1U; start < parser->used; start++) {
        if(parser->frame[start] == 0xBBU) {
            parser->used -= start;
            memmove(parser->frame, parser->frame + start, parser->used);
            return;
        }
    }
    parser->used = 0U;
}

SeaderUhfScanEventType seader_uhf_scan_parser_feed(
    SeaderUhfScanParser* parser,
    uint8_t byte,
    SeaderUhfScanEvent* event) {
    if(!parser || !event) return SeaderUhfScanEventNone;
    memset(event, 0, sizeof(*event));
    if(parser->used == 0U && byte != 0xBBU) return SeaderUhfScanEventNone;
    if(parser->used == sizeof(parser->frame)) {
        parser->invalid_frames++;
        seader_uhf_scan_parser_resync(parser);
        if(parser->used == sizeof(parser->frame)) parser->used = 0U;
    }
    parser->frame[parser->used++] = byte;

    while(parser->used >= 5U) {
        const size_t payload_len = ((size_t)parser->frame[3U] << 8U) | parser->frame[4U];
        const size_t frame_len = payload_len + 7U;
        if(frame_len > sizeof(parser->frame)) {
            parser->invalid_frames++;
            seader_uhf_scan_parser_resync(parser);
            continue;
        }
        if(parser->used < frame_len) return SeaderUhfScanEventNone;

        if(parser->frame[frame_len - 1U] != 0x7EU ||
           seader_uhf_frame_checksum(parser->frame + 1U, frame_len - 3U) !=
               parser->frame[frame_len - 2U]) {
            parser->invalid_frames++;
            seader_uhf_scan_parser_resync(parser);
            continue;
        }

        const uint8_t type = parser->frame[1U];
        const uint8_t command = parser->frame[2U];
        if(type == 0x02U && command == 0x22U) {
            if(payload_len <= 5U || payload_len - 5U > SEADER_UHF_SCAN_EPC_MAX ||
               (((uint16_t)parser->frame[6U] << 8U | parser->frame[7U]) >> 11U & 0x1FU) * 2U !=
                   payload_len - 5U) {
                parser->invalid_frames++;
                seader_uhf_scan_parser_resync(parser);
                continue;
            }
            event->type = SeaderUhfScanEventTag;
            event->rssi = (int8_t)parser->frame[5U];
            event->epc = parser->frame + 8U;
            event->epc_len = (uint8_t)(payload_len - 5U);
        } else if(type == 0x01U && command == 0x28U && payload_len == 1U) {
            event->type = parser->frame[5U] == 0U ? SeaderUhfScanEventStop :
                                                    SeaderUhfScanEventError;
            event->error_code = parser->frame[5U];
        } else if(type == 0x01U && command == 0xFFU && payload_len >= 1U) {
            // M100 reports 0x15 when a poll finds no tag or fails tag CRC.
            // Neither case is an accepted sighting or a lost host report.
            if(parser->frame[5U] != 0x15U) {
                event->type = SeaderUhfScanEventError;
                event->error_code = parser->frame[5U];
            }
        }

        parser->used = 0U;
        return event->type;
    }
    return SeaderUhfScanEventNone;
}
