#include <string.h>

#include <minmea.h>
#include "gps_uart.h"

const uint32_t gps_baudrates[GPS_BAUDRATE_COUNT] = {4800, 9600, 19200, 38400, 57600, 115200};
#define GPS_BAUDRATE_DEFAULT 1

// Modules send every second
#define GPS_SILENCE_MS    5000
// Fewer stray bytes may be noise on a loose wire
#define GPS_GARBAGE_BYTES 32

typedef enum {
    WorkerEvtStop = (1 << 0),
    WorkerEvtRxDone = (1 << 1),
} WorkerEvtFlags;

#define WORKER_ALL_RX_EVENTS (WorkerEvtStop | WorkerEvtRxDone)

static void
    gps_uart_on_irq_cb(FuriHalSerialHandle* handle, FuriHalSerialRxEvent ev, void* context) {
    GpsUart* gps_uart = (GpsUart*)context;

    if(ev == FuriHalSerialRxEventData) {
        uint8_t data = furi_hal_serial_async_rx(handle);
        // Not NMEA: a line held low reads as zeros, and one inside a line would end the text there
        if(!data) return;
        gps_uart->last_byte = furi_get_tick();
        gps_uart->bytes_since_sentence++;
        furi_stream_buffer_send(gps_uart->rx_stream, &data, 1, 0);
        furi_thread_flags_set(furi_thread_get_id(gps_uart->thread), WorkerEvtRxDone);
    }
}

static void gps_uart_serial_init(GpsUart* gps_uart) {
    furi_assert(!gps_uart->serial_handle);

    gps_uart->serial_handle = furi_hal_serial_control_acquire(UART_CH);
    furi_check(gps_uart->serial_handle);
    furi_hal_serial_init(gps_uart->serial_handle, gps_baudrates[gps_uart->baudrate_index]);
    furi_hal_serial_async_rx_start(gps_uart->serial_handle, gps_uart_on_irq_cb, gps_uart, false);

    furi_hal_serial_tx(
        gps_uart->serial_handle, (uint8_t*)"wakey wakey\r\n", strlen("wakey wakey\r\n"));
}

static void gps_uart_serial_deinit(GpsUart* gps_uart) {
    furi_assert(gps_uart->serial_handle);
    furi_hal_serial_async_rx_stop(gps_uart->serial_handle);
    furi_hal_serial_deinit(gps_uart->serial_handle);
    furi_hal_serial_control_release(gps_uart->serial_handle);
    gps_uart->serial_handle = NULL;
}

static void gps_uart_parse_nmea(GpsUart* gps_uart, char* line) {
    const enum minmea_sentence_id id = minmea_sentence_id(line, false);
    if(id == MINMEA_INVALID) return;

    // Any valid sentence proves the baud rate, even a type the app ignores
    furi_mutex_acquire(gps_uart->mutex, FuriWaitForever);
    gps_uart->sentence_seen = true;
    gps_uart->last_sentence = furi_get_tick();
    gps_uart->bytes_since_sentence = 0;
    furi_mutex_release(gps_uart->mutex);

    switch(id) {
    case MINMEA_SENTENCE_RMC: {
        struct minmea_sentence_rmc frame;
        if(minmea_parse_rmc(&frame, line)) {
            furi_mutex_acquire(gps_uart->mutex, FuriWaitForever);
            gps_uart->status.valid = frame.valid;
            gps_uart->status.latitude = minmea_tocoord(&frame.latitude);
            gps_uart->status.longitude = minmea_tocoord(&frame.longitude);
            gps_uart->status.speed = minmea_tofloat(&frame.speed);
            gps_uart->status.course = minmea_tofloat(&frame.course);
            gps_uart->status.time_hours = frame.time.hours;
            gps_uart->status.time_minutes = frame.time.minutes;
            gps_uart->status.time_seconds = frame.time.seconds;
            furi_mutex_release(gps_uart->mutex);

            notification_message_block(gps_uart->notifications, &sequence_blink_green_10);
        }
    } break;

    case MINMEA_SENTENCE_GGA: {
        struct minmea_sentence_gga frame;
        if(minmea_parse_gga(&frame, line)) {
            furi_mutex_acquire(gps_uart->mutex, FuriWaitForever);
            gps_uart->status.latitude = minmea_tocoord(&frame.latitude);
            gps_uart->status.longitude = minmea_tocoord(&frame.longitude);
            gps_uart->status.altitude = minmea_tofloat(&frame.altitude);
            gps_uart->status.altitude_units = frame.altitude_units;
            gps_uart->status.fix_quality = frame.fix_quality;
            gps_uart->status.satellites_tracked = frame.satellites_tracked;
            gps_uart->status.time_hours = frame.time.hours;
            gps_uart->status.time_minutes = frame.time.minutes;
            gps_uart->status.time_seconds = frame.time.seconds;
            furi_mutex_release(gps_uart->mutex);

            notification_message_block(gps_uart->notifications, &sequence_blink_magenta_10);
        }
    } break;

    case MINMEA_SENTENCE_GLL: {
        struct minmea_sentence_gll frame;
        if(minmea_parse_gll(&frame, line)) {
            furi_mutex_acquire(gps_uart->mutex, FuriWaitForever);
            gps_uart->status.latitude = minmea_tocoord(&frame.latitude);
            gps_uart->status.longitude = minmea_tocoord(&frame.longitude);
            gps_uart->status.time_hours = frame.time.hours;
            gps_uart->status.time_minutes = frame.time.minutes;
            gps_uart->status.time_seconds = frame.time.seconds;
            gps_uart->status.valid = frame.status == MINMEA_GLL_STATUS_DATA_VALID;
            furi_mutex_release(gps_uart->mutex);

            notification_message_block(gps_uart->notifications, &sequence_blink_red_10);
        }
    } break;

    default:
        break;
    }
}

static int32_t gps_uart_worker(void* context) {
    GpsUart* gps_uart = (GpsUart*)context;

    size_t rx_offset = 0;

    while(1) {
        uint32_t events =
            furi_thread_flags_wait(WORKER_ALL_RX_EVENTS, FuriFlagWaitAny, FuriWaitForever);
        furi_check((events & FuriFlagError) == 0);

        if(events & WorkerEvtStop) {
            break;
        }

        if(events & WorkerEvtRxDone) {
            size_t len = 0;
            do {
                // receive serial bytes into rx_buf, starting at rx_offset from the start of the buffer
                // the maximum we can receive is RX_BUF_SIZE - 1 - rx_offset
                len = furi_stream_buffer_receive(
                    gps_uart->rx_stream,
                    gps_uart->rx_buf + rx_offset,
                    RX_BUF_SIZE - 1 - rx_offset,
                    0);
                if(len > 0) {
                    // increase rx_offset by the number of bytes received, and null-terminate rx_buf
                    rx_offset += len;
                    gps_uart->rx_buf[rx_offset] = '\0';

                    // look for strings ending in newlines, starting at the start of rx_buf
                    char* line_current = (char*)gps_uart->rx_buf;
                    while(1) {
                        // skip null characters
                        while(*line_current == '\0' &&
                              line_current < (char*)gps_uart->rx_buf + rx_offset - 1) {
                            line_current++;
                        }

                        // find the next newline
                        char* newline = strchr(line_current, '\n');
                        if(newline) // newline found
                        {
                            // put a null terminator in place of the newline, to delimit the line string
                            *newline = '\0';

                            // attempt to parse the line as a NMEA sentence
                            gps_uart_parse_nmea(gps_uart, line_current);

                            // move the cursor to the character after the newline
                            line_current = newline + 1;
                        } else // no more newlines found
                        {
                            if(line_current >
                               (char*)gps_uart->rx_buf) // at least one line was found
                            {
                                // clear parsed lines, and move any leftover bytes to the start of rx_buf
                                rx_offset = 0;
                                while(
                                    *line_current) // stop when the original rx_offset terminator is reached
                                {
                                    gps_uart->rx_buf[rx_offset++] = *(line_current++);
                                }
                            }
                            // No sentence is this long: without this a full buffer of garbage
                            // would leave no room to receive, for good
                            if(rx_offset >= RX_BUF_SIZE - 1) rx_offset = 0;
                            break; // go back to receiving bytes from the serial stream
                        }
                    }
                }
            } while(len > 0);
        }
    }

    gps_uart_serial_deinit(gps_uart);
    furi_stream_buffer_free(gps_uart->rx_stream);

    return 0;
}

// What is known so far no longer counts: wait for the module again
static void gps_uart_restart_link(GpsUart* gps_uart) {
    furi_mutex_acquire(gps_uart->mutex, FuriWaitForever);
    gps_uart->sentence_seen = false;
    gps_uart->link_start = furi_get_tick();
    gps_uart->last_byte = gps_uart->link_start;
    gps_uart->bytes_since_sentence = 0;
    gps_uart->status = (GpsStatus){
        .latitude = NAN,
        .longitude = NAN,
        .speed = NAN,
        .course = NAN,
        .altitude = NAN,
        .altitude_units = 'M',
        .satellites_tracked = -1,
        .time_hours = -1,
    };
    furi_mutex_release(gps_uart->mutex);
}

static void gps_uart_init_thread(GpsUart* gps_uart) {
    gps_uart_restart_link(gps_uart);

    gps_uart->rx_stream = furi_stream_buffer_alloc(RX_BUF_SIZE * 5, 1);

    gps_uart->thread = furi_thread_alloc();
    furi_thread_set_name(gps_uart->thread, "GpsUartWorker");
    furi_thread_set_stack_size(gps_uart->thread, 1024);
    furi_thread_set_context(gps_uart->thread, gps_uart);
    furi_thread_set_callback(gps_uart->thread, gps_uart_worker);

    furi_thread_start(gps_uart->thread);

    gps_uart_serial_init(gps_uart);
}

static void gps_uart_deinit_thread(GpsUart* gps_uart) {
    furi_thread_flags_set(furi_thread_get_id(gps_uart->thread), WorkerEvtStop);
    furi_thread_join(gps_uart->thread);
    furi_thread_free(gps_uart->thread);
}

GpsUart* gps_uart_enable(void) {
    GpsUart* gps_uart = malloc(sizeof(GpsUart));

    gps_uart->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    gps_uart->notifications = furi_record_open(RECORD_NOTIFICATION);
    gps_uart->baudrate_index = GPS_BAUDRATE_DEFAULT;

    gps_uart_init_thread(gps_uart);

    return gps_uart;
}

void gps_uart_disable(GpsUart* gps_uart) {
    furi_assert(gps_uart);
    gps_uart_deinit_thread(gps_uart);
    furi_record_close(RECORD_NOTIFICATION);
    furi_mutex_free(gps_uart->mutex);

    free(gps_uart);
}

void gps_uart_set_baudrate(GpsUart* gps_uart, uint8_t index) {
    furi_assert(gps_uart);
    furi_check(index < GPS_BAUDRATE_COUNT);
    gps_uart_deinit_thread(gps_uart);
    gps_uart->baudrate_index = index;
    gps_uart->deep_sleep_enabled = false; // the greeting sent on start wakes the module
    gps_uart_init_thread(gps_uart);
}

void gps_uart_set_deep_sleep(GpsUart* gps_uart, bool enabled) {
    furi_assert(gps_uart);
    // The same command both ways: anything sent to a sleeping module wakes it
    static const char command[] = "$PMTK161,0*28\r\n";
    furi_hal_serial_tx(gps_uart->serial_handle, (const uint8_t*)command, strlen(command));
    gps_uart->deep_sleep_enabled = enabled;
    gps_uart_restart_link(gps_uart);
}

GpsLink gps_uart_get(GpsUart* gps_uart, GpsStatus* status) {
    furi_assert(gps_uart);
    const uint32_t silence = furi_ms_to_ticks(GPS_SILENCE_MS);
    furi_mutex_acquire(gps_uart->mutex, FuriWaitForever);
    // Read now last: a later sentence, kept out by the lock, or byte, read above it, would look
    // ages old
    const uint32_t last_byte = gps_uart->last_byte;
    const uint32_t now = furi_get_tick();
    *status = gps_uart->status;

    GpsLink link = GpsLinkSilent;
    if(gps_uart->sentence_seen && now - gps_uart->last_sentence < silence) {
        link = GpsLinkOk;
    } else if(!gps_uart->sentence_seen && now - gps_uart->link_start < silence) {
        link = GpsLinkWaiting;
    } else if(now - last_byte < silence && gps_uart->bytes_since_sentence >= GPS_GARBAGE_BYTES) {
        link = GpsLinkGarbled;
    }
    if(gps_uart->deep_sleep_enabled && (link == GpsLinkSilent || link == GpsLinkWaiting)) {
        link = GpsLinkAsleep;
    }
    furi_mutex_release(gps_uart->mutex);
    return link;
}
