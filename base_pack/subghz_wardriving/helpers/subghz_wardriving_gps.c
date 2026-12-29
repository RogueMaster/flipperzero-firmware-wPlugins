#include "subghz_wardriving_gps.h"
#include "minmea.h"
#include "ubox.h"

typedef enum {
    WorkerEvtStop = (1 << 0),
    WorkerEvtRxDone = (1 << 1),
} WorkerEvtFlags;

// A message that can be read proves the baud rate, whatever it is about
static void subghz_gps_uart_message(SubGhzGpsFacts* facts) {
    facts->message_seen = true;
    facts->message_at = furi_get_tick();
    facts->bytes_unread = 0;
}

static void subghz_gps_uart_parse_nmea(SubGhzGPS* subghz_gps, const char* line) {
    const enum minmea_sentence_id id = minmea_sentence_id(line, false);
    if(id == MINMEA_INVALID) return;

    union {
        struct minmea_sentence_rmc rmc;
        struct minmea_sentence_gga gga;
        struct minmea_sentence_gll gll;
    } frame;
    const struct minmea_float* latitude = NULL;
    const struct minmea_float* longitude = NULL;
    const struct minmea_time* time = NULL;
    bool valid = false;
    int satellites = -1;

    // Each kind has its own way to say that there is no position
    if((id == MINMEA_SENTENCE_RMC) && minmea_parse_rmc(&frame.rmc, line)) {
        valid = frame.rmc.valid;
        latitude = &frame.rmc.latitude;
        longitude = &frame.rmc.longitude;
        time = &frame.rmc.time;
    } else if((id == MINMEA_SENTENCE_GGA) && minmea_parse_gga(&frame.gga, line)) {
        valid = frame.gga.fix_quality > 0;
        latitude = &frame.gga.latitude;
        longitude = &frame.gga.longitude;
        time = &frame.gga.time;
        satellites = frame.gga.satellites_tracked;
    } else if((id == MINMEA_SENTENCE_GLL) && minmea_parse_gll(&frame.gll, line)) {
        valid = frame.gll.status == MINMEA_GLL_STATUS_DATA_VALID;
        latitude = &frame.gll.latitude;
        longitude = &frame.gll.longitude;
        time = &frame.gll.time;
    }

    furi_mutex_acquire(subghz_gps->mutex, FuriWaitForever);
    subghz_gps_uart_message(&subghz_gps->facts);
    if(satellites >= 0) subghz_gps->facts.satellites = satellites;
    if(valid) {
        subghz_gps_facts_set_point(
            &subghz_gps->facts,
            (SubGhzGeoPoint){minmea_tocoord(latitude), minmea_tocoord(longitude)},
            (SubGhzGpsTime){time->hours, time->minutes, time->seconds});
    }
    furi_mutex_release(subghz_gps->mutex);
}

static void subghz_gps_uart_on_irq_cb(
    FuriHalSerialHandle* handle,
    FuriHalSerialRxEvent event,
    void* context) {
    SubGhzGPS* subghz_gps = (SubGhzGPS*)context;

    if(event == FuriHalSerialRxEventData) {
        uint8_t data = furi_hal_serial_async_rx(handle);
        if(data) {
            subghz_gps->facts.byte_at = furi_get_tick();
            subghz_gps->facts.bytes_unread++;
        } else if(subghz_gps->protocol != SubGhzGpsProtocolUbox) {
            // Not NMEA: a line held low reads as zeros, and one would end the text there
            return;
        }
        furi_stream_buffer_send(subghz_gps->rx_stream, &data, 1, 0);
        furi_thread_flags_set(furi_thread_get_id(subghz_gps->thread), WorkerEvtRxDone);
    }
}

static void subghz_gps_uart_ubox_byte(SubGhzGPS* subghz_gps, uint8_t byte) {
    UboxPvt pvt;
    const UboxRxResult result = ubox_rx_byte(&subghz_gps->ubox, byte, &pvt);
    if(result == UboxRxResultNone) return;

    furi_mutex_acquire(subghz_gps->mutex, FuriWaitForever);
    subghz_gps_uart_message(&subghz_gps->facts);
    if(result == UboxRxResultPvt) {
        subghz_gps->facts.satellites = pvt.sats;
        if(pvt.valid) {
            subghz_gps_facts_set_point(
                &subghz_gps->facts,
                (SubGhzGeoPoint){pvt.lat * 1e-7f, pvt.lon * 1e-7f},
                (SubGhzGpsTime){pvt.time_valid ? pvt.hour : -1, pvt.min, pvt.sec});
        }
    }
    furi_mutex_release(subghz_gps->mutex);
}

static void subghz_gps_uart_nmea_byte(SubGhzGPS* subghz_gps, char byte) {
    // Whatever was there before a sentence is garbage
    if(byte == '$') subghz_gps->line_length = 0;
    if(byte == '\n') {
        subghz_gps->line[subghz_gps->line_length] = '\0';
        subghz_gps->line_length = 0;
        subghz_gps_uart_parse_nmea(subghz_gps, subghz_gps->line);
    } else if(subghz_gps->line_length < sizeof(subghz_gps->line) - 1) {
        subghz_gps->line[subghz_gps->line_length++] = byte;
    }
}

static int32_t subghz_gps_uart_worker(void* context) {
    SubGhzGPS* subghz_gps = (SubGhzGPS*)context;

    while(1) {
        uint32_t events = furi_thread_flags_wait(
            WorkerEvtStop | WorkerEvtRxDone, FuriFlagWaitAny, FuriWaitForever);
        furi_check((events & FuriFlagError) == 0);
        if(events & WorkerEvtStop) break;

        uint8_t data[32];
        size_t length;
        while((length = furi_stream_buffer_receive(subghz_gps->rx_stream, data, sizeof(data), 0)) >
              0) {
            for(size_t i = 0; i < length; i++) {
                if(subghz_gps->protocol == SubGhzGpsProtocolUbox) {
                    subghz_gps_uart_ubox_byte(subghz_gps, data[i]);
                } else {
                    subghz_gps_uart_nmea_byte(subghz_gps, data[i]);
                }
            }
        }
    }

    return 0;
}

static void subghz_gps_deinit(SubGhzGPS* subghz_gps) {
    furi_assert(subghz_gps);

    // The interrupt goes first: it wakes the thread
    furi_hal_serial_async_rx_stop(subghz_gps->serial_handle);
    furi_hal_serial_deinit(subghz_gps->serial_handle);
    furi_hal_serial_control_release(subghz_gps->serial_handle);

    furi_thread_flags_set(furi_thread_get_id(subghz_gps->thread), WorkerEvtStop);
    furi_thread_join(subghz_gps->thread);
    furi_thread_free(subghz_gps->thread);

    furi_stream_buffer_free(subghz_gps->rx_stream);
}

static void subghz_gps_init(SubGhzGPS* subghz_gps) {
    ubox_rx_init(&subghz_gps->ubox);

    subghz_gps->rx_stream = furi_stream_buffer_alloc(SUBGHZ_GPS_STREAM_SIZE, 1);

    subghz_gps->thread =
        furi_thread_alloc_ex("SubGhzGPSWorker", 1024, subghz_gps_uart_worker, subghz_gps);
    furi_thread_start(subghz_gps->thread);

    subghz_gps->serial_handle = furi_hal_serial_control_acquire(
        subghz_gps->pins == SubGhzGpsPinsLpuart ? FuriHalSerialIdLpuart : FuriHalSerialIdUsart);
    furi_check(subghz_gps->serial_handle);
    furi_hal_serial_init(subghz_gps->serial_handle, subghz_gps->baudrate);

    furi_hal_serial_async_rx_start(
        subghz_gps->serial_handle, subghz_gps_uart_on_irq_cb, subghz_gps, false);

    subghz_gps->deinit = &subghz_gps_deinit;
}

static const FlipperAppPluginDescriptor plugin_descriptor = {
    .appid = "subghz_plugin_gps",
    .ep_api_version = SUBGHZ_GPS_PLUGIN_VERSION,
    .entry_point = &subghz_gps_init,
};

const FlipperAppPluginDescriptor* subghz_gps_plugin_ep(void) {
    return &plugin_descriptor;
}
