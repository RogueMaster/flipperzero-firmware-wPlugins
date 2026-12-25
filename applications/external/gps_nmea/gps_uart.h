#pragma once

#include <furi_hal.h>
#include <notification/notification_messages.h>

#include <cfw/cfw.h>

#define UART_CH (cfw_settings.uart_nmea_channel)

#define RX_BUF_SIZE 1024

#define GPS_BAUDRATE_COUNT 6
extern const uint32_t gps_baudrates[GPS_BAUDRATE_COUNT];

typedef struct {
    bool valid; // RMC and GLL say so; GGA has fix_quality instead
    float latitude; // these five are NAN until the module sends them
    float longitude;
    float speed; // knots
    float course;
    float altitude;
    char altitude_units;
    int fix_quality;
    int satellites_tracked; // -1 until GGA, the only sentence with it
    int time_hours; // -1 while the module has no time
    int time_minutes;
    int time_seconds;
} GpsStatus;

typedef enum {
    GpsLinkWaiting, // just started, or the baud rate or deep sleep just changed
    GpsLinkSilent, // nothing arrives
    GpsLinkGarbled, // bytes arrive, but no NMEA sentence
    GpsLinkAsleep, // deep sleep is on and the module stopped sending
    GpsLinkOk,
} GpsLink;

typedef struct {
    FuriMutex* mutex; // guards status, sentence_seen, link_start and last_sentence
    FuriThread* thread;
    FuriStreamBuffer* rx_stream;
    uint8_t rx_buf[RX_BUF_SIZE];

    NotificationApp* notifications;
    uint8_t baudrate_index;
    bool deep_sleep_enabled;

    FuriHalSerialHandle* serial_handle;

    GpsStatus status;
    bool sentence_seen; // since link_start
    uint32_t link_start;
    uint32_t last_sentence;
    // Written in the UART interrupt
    volatile uint32_t last_byte;
    volatile uint32_t bytes_since_sentence;
} GpsUart;

GpsUart* gps_uart_enable(void);

void gps_uart_disable(GpsUart* gps_uart);

/** Restarts the UART at gps_baudrates[index] and forgets what was received. Wakes the module, so
 *  deep sleep is off after it. */
void gps_uart_set_baudrate(GpsUart* gps_uart, uint8_t index);

/** Tested on Telit SE868-A and SL871L-S. A module that doesn't know the command keeps sending. */
void gps_uart_set_deep_sleep(GpsUart* gps_uart, bool enabled);

/** Copies the last values and says how the module is doing. */
GpsLink gps_uart_get(GpsUart* gps_uart, GpsStatus* status);
