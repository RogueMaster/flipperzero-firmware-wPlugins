#pragma once

#include <furi_hal.h>
#include <flipper_application/plugins/plugin_manager.h>
#include <gps/gps.h>
#include "subghz_wardriving_geo.h"
#include "ubox.h"

// Bytes on their way to the worker, and the line it puts together. NMEA lines have up to 82
#define SUBGHZ_GPS_STREAM_SIZE 1024
#define SUBGHZ_GPS_LINE_SIZE   128

// The app and the plugin share the structs below: raise it whenever one of them changes
#define SUBGHZ_GPS_PLUGIN_VERSION 6

// Stored in the settings file, same order as source_text
typedef enum {
    SubGhzGpsProtocolOff,
    SubGhzGpsProtocolRpc,
    SubGhzGpsProtocolNmea,
    SubGhzGpsProtocolUbox,
    SubGhzGpsProtocolCount,
} SubGhzGpsProtocol;

/** Is it a module on the pins? */
static inline bool subghz_gps_is_wired(SubGhzGpsProtocol protocol) {
    return (protocol == SubGhzGpsProtocolNmea) || (protocol == SubGhzGpsProtocolUbox);
}

// UART pins the GPS module is wired to. Stored in the settings file, same order as pins_text
typedef enum {
    SubGhzGpsPinsUsart, // 13/14 (TX/RX)
    SubGhzGpsPinsLpuart, // 15/16 (TX/RX), e.g. boards with an ESP32 on 13/14
    SubGhzGpsPinsCount,
} SubGhzGpsPins;

#define SUBGHZ_GPS_BAUDRATE_COUNT   6
#define SUBGHZ_GPS_BAUDRATE_DEFAULT 9600
extern const uint32_t subghz_gps_baudrates[SUBGHZ_GPS_BAUDRATE_COUNT];

/** Everything GPS can be. All screens show one of these, see subghz_gps_report() */
typedef enum {
    SubGhzGpsStateOff,
    SubGhzGpsStateFailed, // the plugin did not load
    SubGhzGpsStateWaiting, // the module was just started
    SubGhzGpsStateNoData, // nothing comes from the module
    SubGhzGpsStateUnreadable, // bytes come, but no message
    SubGhzGpsStateSearching, // the module talks, but has no position
    SubGhzGpsStateNoPhone,
    SubGhzGpsStatePhoneQuiet, // connected, but no position came
    SubGhzGpsStatePhoneDenied,
    SubGhzGpsStatePhoneDisabled,
    SubGhzGpsStatePhoneUnsupported,
    SubGhzGpsStateReady,
    SubGhzGpsStateCount,
} SubGhzGpsState;

// UTC from a module, the Flipper's own clock for a phone. hour is -1 while not known
typedef struct {
    int8_t hour;
    int8_t minute;
    int8_t second;
} SubGhzGpsTime;

/** What the source has told so far. Only the source writes it, times are in ticks */
typedef struct {
    uint32_t started;

    SubGhzGeoPoint point; // the last one that was valid
    SubGhzGpsTime time; // of that point
    uint32_t point_at;
    bool point_seen;

    int16_t satellites; // -1 until told

    uint32_t message_at;

    // A module
    bool message_seen;
    volatile uint32_t byte_at; // these two are written in the UART interrupt
    volatile uint32_t bytes_unread; // since the last message

    // A phone
    bool phone_linked;
    GpsStatus phone_status;
} SubGhzGpsFacts;

typedef struct {
    SubGhzGpsState state;
    SubGhzGeoPoint here; // known only when Ready
    SubGhzGpsTime time;
    int16_t satellites;
} SubGhzGpsReport;

typedef struct SubGhzGPS SubGhzGPS;

struct SubGhzGPS {
    PluginManager* plugin; // NULL for a phone
    FuriThread* thread;
    FuriStreamBuffer* rx_stream;
    char line[SUBGHZ_GPS_LINE_SIZE];
    size_t line_length;
    FuriHalSerialHandle* serial_handle;
    SubGhzGpsProtocol protocol;
    uint32_t baudrate;
    SubGhzGpsPins pins;
    UboxRx ubox;

    // inline RPC transport (RECORD_GPS), unused by the UART plugin
    Gps* rpc;
    FuriTimer* rpc_timer;

    FuriMutex* mutex; // guards the facts, except the two that the interrupt writes
    SubGhzGpsFacts facts;

    void (*deinit)(SubGhzGPS* subghz_gps); // ends what the source has started
};

/** The entry point of the plugin. protocol, baudrate and pins are set */
typedef void (*SubGhzGpsInit)(SubGhzGPS* subghz_gps);

/** The one answer to "how is GPS doing", for a source started from @p protocol.
 *
 * @param subghz_gps  the source, NULL if off or failed
 */
SubGhzGpsReport subghz_gps_report(SubGhzGPS* subghz_gps, SubGhzGpsProtocol protocol);

/** The same without the source, at tick @p now */
SubGhzGpsState
    subghz_gps_facts_state(const SubGhzGpsFacts* facts, SubGhzGpsProtocol protocol, uint32_t now);

/** A source that has told nothing yet */
void subghz_gps_facts_reset(SubGhzGpsFacts* facts, uint32_t now);

/** Inline: the plugin cannot call the app */
static inline void
    subghz_gps_facts_set_point(SubGhzGpsFacts* facts, SubGhzGeoPoint point, SubGhzGpsTime time) {
    if(!subghz_geo_is_known(point)) return;
    facts->point = point;
    facts->time = time;
    facts->point_at = furi_get_tick();
    facts->point_seen = true;
}

/** Take positions from a phone, over USB or BLE */
SubGhzGPS* subghz_gps_rpc_start(void);

/** Stop and free the source, whichever it is. NULL is fine */
void subghz_gps_stop(SubGhzGPS* subghz_gps);

/** Make the source match the settings. Does nothing if it does already, so it is cheap to call
 * before every Read. Use subghz_gps_reload(), which keeps the radio thread away from it meanwhile
 *
 * @param current  the running source or NULL. It is freed if it does not match
 * @return the one that matches, NULL if GPS is off or did not start
 */
SubGhzGPS* subghz_gps_apply(
    SubGhzGPS* current,
    SubGhzGpsProtocol protocol,
    uint32_t baudrate,
    SubGhzGpsPins pins);
