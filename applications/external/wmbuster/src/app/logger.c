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
static LogFile s_file; /* path empty until the first telegram */
static bool s_dirs_ok;

/* A copy for the screens, which must not wait for `lock`: the worker holds it
 * while it writes to the card. */
static volatile LogProblem s_problem;

static void unlock(void) {
    s_problem = log_buf_problem(s_on, s_buf);
    furi_mutex_release(s_lock);
}

static bool card_open(void* file, const char* path) {
    return storage_file_open(file, path, FSAM_WRITE, FSOM_OPEN_APPEND);
}

static uint32_t card_size(void* file) {
    return (uint32_t)storage_file_size(file);
}

static size_t card_put(void* file, const char* data, size_t len) {
    return storage_file_write(file, data, len);
}

static bool card_close(void* file) {
    return storage_file_close(file);
}

static const LogCard s_card = {card_open, card_size, card_put, card_close};

/* The file is closed after each chunk: a crash loses only the buffer. */
static size_t write_chunk(void* ctx, const char* data, size_t len) {
    (void)ctx;
    /* Stays in the buffer and is tried again, as after a card error. */
    if(!wmbus_heap_has(WMBUS_OPEN_FILE_HEAP)) return LOG_BUF_NO_MEMORY;
    if(!s_dirs_ok) {
        s_dirs_ok = storage_simply_mkdir(s_storage, WMBUS_APP_DATA_DIR) &&
                    storage_simply_mkdir(s_storage, WMBUS_APP_LOG_DIR);
    }
    File* f = storage_file_alloc(s_storage);
    size_t n = log_file_write(&s_file, &s_card, f, data, len);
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
    s_buf->file = &s_file;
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
    unlock();
}

void wmbus_log_tick(void) {
    if(!s_lock || furi_mutex_acquire(s_lock, 0) != FuriStatusOk) return;
    if(s_on && !s_buf) make_buf();
    if(s_buf) log_buf_tick(s_buf, furi_get_tick());
    unlock();
}

const char* wmbus_log_problem(void) {
    switch(s_problem) {
    case LogProblemCard:
        return "SD error";
    case LogProblemMemory:
        return "No RAM";
    default:
        return NULL;
    }
}

void wmbus_log_free(void) {
    if(!s_lock) return;
    wmbus_log_set(NULL, false);
    furi_mutex_free(s_lock);
    s_lock = NULL;
}

/* One file per power-on session, named by the RTC date and time; long
 * sessions go on in parts (log_buf.h). */
static void make_path(const DateTime* dt, bool clock_ok) {
    char* path = s_file.path;
    const size_t cap = sizeof(s_file.path);
    if(clock_ok) {
        snprintf(
            path,
            cap,
            "%s/session_%04u-%02u-%02u_%02u-%02u-%02u.log",
            WMBUS_APP_LOG_DIR,
            dt->year,
            dt->month,
            dt->day,
            dt->hour,
            dt->minute,
            dt->second);
    } else {
        snprintf(
            path,
            cap,
            "%s/session_noclock_%lu.log",
            WMBUS_APP_LOG_DIR,
            (unsigned long)furi_get_tick());
    }
    /* Same name as an earlier session: add _001, _002, ... */
    size_t base = strlen(path) - 4; /* before ".log" */
    for(unsigned k = 1; k < 1000 && storage_common_exists(s_storage, path); k++) {
        snprintf(path + base, cap - base, "_%03u.log", k);
    }
    log_file_start(&s_file, LOG_PART_SIZE);
}

static void put_str(const char* s, uint32_t now) {
    log_buf_put(s_buf, s, strlen(s), now);
}

static void
    put_telegram(const uint8_t* frame, size_t len, int8_t rssi, const WmbusLinkFrame* link) {
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    bool clock_ok = datetime_validate_datetime(&dt);
    if(!s_file.path[0]) make_path(&dt, clock_ok);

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
}

void wmbus_log_telegram(const uint8_t* frame, size_t len, int8_t rssi, const WmbusLinkFrame* link) {
    if(!s_lock) return;
    furi_mutex_acquire(s_lock, FuriWaitForever);
    if(s_buf) put_telegram(frame, len, rssi, link);
    unlock();
}
