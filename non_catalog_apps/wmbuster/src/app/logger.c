#include "logger.h"
#include "log_buf.h"
#include "wmbus_app_i.h"
#include "../protocol/wmbus_manuf.h"
#include <furi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* `lock` guards the rest. It is made when the log is first switched on and
 * stays until exit, so the worker can always take it to look at `buf`. */
static FuriMutex* s_lock;
static bool s_on;
static LogBuf* s_buf; /* NULL = log off, or no memory for it yet */
static Storage* s_storage;
static char s_path[80]; /* empty until the first telegram */
static bool s_dirs_ok;

/* The file is closed after each chunk: a crash loses only the buffer. */
static size_t write_chunk(void* ctx, const char* data, size_t len) {
    (void)ctx;
    /* Stays in the buffer and is tried again, as after a card error. */
    if(!wmbus_heap_has(WMBUS_OPEN_FILE_HEAP)) return 0;
    if(!s_dirs_ok) {
        s_dirs_ok = storage_simply_mkdir(s_storage, WMBUS_APP_DATA_DIR) &&
                    storage_simply_mkdir(s_storage, WMBUS_APP_LOG_DIR);
    }
    size_t n = 0;
    File* f = storage_file_alloc(s_storage);
    if(storage_file_open(f, s_path, FSAM_WRITE, FSOM_OPEN_APPEND))
        n = storage_file_write(f, data, len);
    /* A failed close may have lost the data: better twice than never. */
    if(!storage_file_close(f)) n = 0;
    storage_file_free(f);
    if(n < len) {
        s_dirs_ok = false; /* maybe another card next time */
        FURI_LOG_W("wmbuster", "SD log: wrote %u of %u bytes", (unsigned)n, (unsigned)len);
    }
    return n;
}

static void make_buf(void) {
    if(!wmbus_heap_has(sizeof(LogBuf))) return;
    s_buf = malloc(sizeof(LogBuf));
    log_buf_init(s_buf, write_chunk, NULL);
}

void wmbus_log_set(Storage* storage, bool on) {
    if(!s_lock) {
        if(!on) return;
        s_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    }
    furi_mutex_acquire(s_lock, FuriWaitForever);
    s_on = on;
    if(on && !s_buf) {
        s_storage = storage;
        make_buf();
    } else if(!on && s_buf) {
        log_buf_flush(s_buf, furi_get_tick());
        free(s_buf);
        s_buf = NULL;
    }
    furi_mutex_release(s_lock);
}

void wmbus_log_tick(void) {
    if(!s_lock || furi_mutex_acquire(s_lock, 0) != FuriStatusOk) return;
    if(s_on && !s_buf) make_buf();
    if(s_buf) log_buf_tick(s_buf, furi_get_tick());
    furi_mutex_release(s_lock);
}

void wmbus_log_free(void) {
    if(!s_lock) return;
    wmbus_log_set(NULL, false);
    furi_mutex_free(s_lock);
    s_lock = NULL;
}

/* One file per power-on session, named by the RTC date and time. */
static void make_path(const DateTime* dt, bool clock_ok) {
    if(clock_ok) {
        snprintf(
            s_path,
            sizeof(s_path),
            "%s/session_%04u-%02u-%02u_%02u-%02u-%02u.log",
            WMBUS_APP_LOG_DIR,
            dt->year,
            dt->month,
            dt->day,
            dt->hour,
            dt->minute,
            dt->second);
        /* Same second as an earlier session: add _001, _002, ... */
        size_t base = strlen(s_path) - 4; /* before ".log" */
        for(unsigned k = 1; k < 1000 && storage_common_exists(s_storage, s_path); k++) {
            snprintf(s_path + base, sizeof(s_path) - base, "_%03u.log", k);
        }
    } else {
        snprintf(
            s_path,
            sizeof(s_path),
            "%s/session_noclock_%lu.log",
            WMBUS_APP_LOG_DIR,
            (unsigned long)furi_get_tick());
    }
}

static void put_str(const char* s, uint32_t now) {
    log_buf_put(s_buf, s, strlen(s), now);
}

static void put_telegram(
    const uint8_t* frame,
    size_t len,
    int8_t rssi,
    const WmbusLinkFrame* link,
    const char* parsed_text) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    bool clock_ok = datetime_validate_datetime(&dt);
    if(!s_path[0]) make_path(&dt, clock_ok);

    char stamp[48] = "";
    if(clock_ok) {
        snprintf(
            stamp,
            sizeof(stamp),
            "%04u-%02u-%02uT%02u:%02u:%02u",
            dt.year,
            dt.month,
            dt.day,
            dt.hour,
            dt.minute,
            dt.second);
    }

    uint32_t now = furi_get_tick();
    log_buf_begin(s_buf);

    /* Line 1: raw hex */
    char hdr[64];
    snprintf(hdr, sizeof(hdr), "RAW %lu %d ", (unsigned long)now, (int)rssi);
    put_str(hdr, now);
    char hx[3];
    for(size_t i = 0; i < len; i++) {
        snprintf(hx, sizeof(hx), "%02X", frame[i]);
        log_buf_put(s_buf, hx, 2, now);
    }
    put_str("\n", now);

    /* Line 2: JSON header */
    char m[4];
    wmbus_manuf_decode(link->M, m);
    char json[224];
    int n = snprintf(
        json,
        sizeof(json),
        "JSON {\"manuf\":\"%s\",\"id\":\"%08lX\",\"ver\":%u,\"med\":%u,"
        "\"c\":%u,\"ci\":%u,\"enc\":%u,\"rssi\":%d,\"device_time\":\"%s\"}\n",
        m,
        (unsigned long)link->id,
        link->version,
        link->medium,
        link->C,
        link->ci,
        link->enc_mode,
        (int)rssi,
        stamp);
    if(n < 0) n = 0;
    if(n >= (int)sizeof(json)) n = sizeof(json) - 1; /* truncated */
    log_buf_put(s_buf, json, (size_t)n, now);

    /* Line 3+: human readable */
    if(parsed_text && *parsed_text) {
        put_str("TXT ", now);
        put_str(parsed_text, now);
        if(parsed_text[strlen(parsed_text) - 1] != '\n') put_str("\n", now);
    }
}

void wmbus_log_telegram(
    const uint8_t* frame,
    size_t len,
    int8_t rssi,
    const WmbusLinkFrame* link,
    const char* parsed_text) {
    if(!s_lock) return;
    furi_mutex_acquire(s_lock, FuriWaitForever);
    if(s_buf) put_telegram(frame, len, rssi, link, parsed_text);
    furi_mutex_release(s_lock);
}
