#include "subghz_wardriving_gps.h"

const uint32_t subghz_gps_baudrates[SUBGHZ_GPS_BAUDRATE_COUNT] =
    {4800, 9600, 19200, 38400, 57600, 115200};

// Modules send every second, and the phone app repeats its last position every two
#define GPS_SILENCE_MS    5000
// Fewer stray bytes may be noise on a loose wire
#define GPS_GARBAGE_BYTES 32

void subghz_gps_facts_reset(SubGhzGpsFacts* facts, uint32_t now) {
    *facts = (SubGhzGpsFacts){
        .started = now,
        .point = SUBGHZ_GEO_NONE,
        .time.hour = -1,
        .satellites = -1,
        .phone_status = GpsStatusOk,
    };
}

SubGhzGpsState
    subghz_gps_facts_state(const SubGhzGpsFacts* facts, SubGhzGpsProtocol protocol, uint32_t now) {
    const uint32_t silence = furi_ms_to_ticks(GPS_SILENCE_MS);
    if(protocol == SubGhzGpsProtocolOff) return SubGhzGpsStateOff;

    // A module that loses its position for a second or two keeps the last one
    if(facts->point_seen && (now - facts->point_at < silence)) return SubGhzGpsStateReady;

    if(protocol == SubGhzGpsProtocolRpc) {
        if(!facts->phone_linked) return SubGhzGpsStateNoPhone;
        switch(facts->phone_status) {
        case GpsStatusNoPermission:
            return SubGhzGpsStatePhoneDenied;
        case GpsStatusDisabled:
            return SubGhzGpsStatePhoneDisabled;
        case GpsStatusNotSupported:
        case GpsStatusUnknown:
            return SubGhzGpsStatePhoneUnsupported;
        default:
            return SubGhzGpsStatePhoneQuiet;
        }
    }

    if(facts->message_seen && (now - facts->message_at < silence)) {
        return SubGhzGpsStateSearching;
    }
    if(!facts->message_seen && (now - facts->started < silence)) return SubGhzGpsStateWaiting;
    if((facts->bytes_unread >= GPS_GARBAGE_BYTES) && (now - facts->byte_at < silence)) {
        return SubGhzGpsStateUnreadable;
    }
    return SubGhzGpsStateNoData;
}

SubGhzGpsReport subghz_gps_report(SubGhzGPS* subghz_gps, SubGhzGpsProtocol protocol) {
    SubGhzGpsReport report = {
        .state = (protocol == SubGhzGpsProtocolOff) ? SubGhzGpsStateOff : SubGhzGpsStateFailed,
        .here = SUBGHZ_GEO_NONE,
        .time.hour = -1,
        .satellites = -1,
    };
    if(!subghz_gps) return report;

    furi_mutex_acquire(subghz_gps->mutex, FuriWaitForever);
    // Copied first: a byte that comes in after now was read would look ages old
    const SubGhzGpsFacts facts = subghz_gps->facts;
    furi_mutex_release(subghz_gps->mutex);

    report.state = subghz_gps_facts_state(&facts, subghz_gps->protocol, furi_get_tick());
    report.satellites = facts.satellites;
    if(report.state == SubGhzGpsStateReady) {
        report.here = facts.point;
        report.time = facts.time;
    }
    return report;
}
