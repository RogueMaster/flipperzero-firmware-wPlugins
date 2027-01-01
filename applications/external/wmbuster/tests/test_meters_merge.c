/* Host tests for saving meters.csv when the table holds only part of it:
 * rows that got no memory at launch must still be in the file afterwards.
 * Files are real (tmpfile), rows synthetic. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/app/meters_merge.h"

static int failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

#define M      0x0443 /* "ABC" */
#define PLENTY ((size_t)1 << 20) /* spare memory for any row */

static size_t f_read(void* ctx, void* buf, size_t n) {
    return fread(buf, 1, n, ctx);
}
/* As small as an SD read may get. */
static size_t f_read_short(void* ctx, void* buf, size_t n) {
    return fread(buf, 1, n < 7 ? n : 7, ctx);
}
static bool f_rewind(void* ctx) {
    return fseek(ctx, 0, SEEK_SET) == 0;
}
static bool f_write(void* ctx, const void* buf, size_t n) {
    return fwrite(buf, 1, n, ctx) == n;
}

static void meter(WmbusMeterCopy* c, uint32_t id, uint32_t rtc, uint32_t packets) {
    wmbus_meter_copy_init(c);
    WmbusMeter* m = &c->m;
    m->manuf = M;
    m->id = id;
    m->version = 0x01;
    m->medium = 0x07;
    m->rssi = -70;
    m->telegram_count = packets;
    m->last_rtc = rtc;
    m->interval_s[MeterKindClear] = 60;
    const uint8_t frame[12] = {11, 0x44, 0x43, 0x04, (uint8_t)id};
    wmbus_meter_frame_put(&m->frames[MeterKindClear], frame, sizeof(frame));
}

/* meters.csv with meters 0..n-1; the higher the ID, the later heard. */
static FILE* file_of(uint32_t n) {
    FILE* f = tmpfile();
    char line[WMBUS_METER_LINE_MAX];
    fputs(WMBUS_METERS_HEADER, f);
    for(uint32_t id = 0; id < n; id++) {
        WmbusMeterCopy m;
        meter(&m, id, 1000 + id, 5);
        CHECK(wmbus_meter_format(&m.m, line, sizeof(line)) > 0);
        fputs(line, f);
    }
    rewind(f);
    return f;
}

/* As wmbus_meters_load does; memory for the first `rows_fit` rows only. */
static void load(FILE* f, MeterTable* t, const WmbusFavourites* pins, size_t rows_fit) {
    WmbusMetersReader r;
    WmbusMeterCopy m;
    rewind(f);
    wmbus_meters_reader_init(&r, f_read, f);
    while(t->count < WMBUS_MAX_METERS && wmbus_meters_reader_next(&r, &m))
        meter_table_load(t, pins, t->count < rows_fit ? PLENTY : 0, WmbusTypeAll, &m.m);
}

/* Save `t` over `old` (closed); returns the new file. */
static FILE* save(FILE* old, const MeterTable* t, const WmbusFavourites* pins) {
    FILE* f = tmpfile();
    if(old) rewind(old);
    const WmbusMetersOld o = {.read = f_read, .rewind = f_rewind, .ctx = old};
    CHECK(wmbus_meters_merge(old ? &o : NULL, t, pins, f_write, f));
    if(old) fclose(old);
    rewind(f);
    return f;
}

static size_t left_out(FILE* f, const MeterTable* t, const WmbusFavourites* pins) {
    rewind(f);
    const WmbusMetersOld o = {.read = f_read, .rewind = f_rewind, .ctx = f};
    return wmbus_meters_left_out(&o, t, pins);
}

static size_t slurp(FILE* f, char* buf, size_t cap) {
    rewind(f);
    size_t n = fread(buf, 1, cap - 1, f);
    buf[n] = 0;
    return n;
}

/* Rows of meter `id` in the file; the last one into *out. */
static int rows_of(FILE* f, uint32_t id, WmbusMeterCopy* out) {
    WmbusMetersReader r;
    WmbusMeterCopy m;
    int n = 0;
    rewind(f);
    wmbus_meters_reader_init(&r, f_read_short, f);
    while(wmbus_meters_reader_next(&r, &m))
        if(m.m.id == id && m.m.manuf == M) {
            n++;
            if(!out) continue;
            wmbus_meter_copy_init(out);
            wmbus_meter_assign(&out->m, &m.m);
        }
    return n;
}

static size_t rows(FILE* f) {
    WmbusMetersReader r;
    WmbusMeterCopy m;
    size_t n = 0;
    rewind(f);
    wmbus_meters_reader_init(&r, f_read, f);
    while(wmbus_meters_reader_next(&r, &m))
        n++;
    return n;
}

static void hear(MeterTable* t, const WmbusFavourites* pins, bool may_alloc, uint32_t id) {
    WmbusMeter* r = meter_table_find(t, M, id);
    if(!r) r = meter_table_insert(t, pins, may_alloc ? PLENTY : 0, WmbusTypeAll, true, M, id);
    CHECK(r);
    if(!r) return;
    WmbusMeterCopy m;
    meter(&m, id, 5000 + id, 77);
    /* As a telegram does, with memory for it. */
    const MeterFrame* f = &m.m.frames[MeterKindClear];
    meter_table_set_frame(r, MeterKindClear, PLENTY, f->data, f->len);
    wmbus_meter_assign(r, &m.m);
}

/* No memory for any row: the file must come out byte for byte the same,
 * launch after launch. */
static void test_nothing_fits(uint32_t n) {
    static char before[32 * 1024], after[32 * 1024];
    WmbusFavourites pins = {0};
    FILE* f = file_of(n);
    size_t len = slurp(f, before, sizeof(before));
    for(int launch = 0; launch < 3; launch++) {
        MeterTable t = {0};
        load(f, &t, &pins, 0);
        CHECK(t.count == 0);
        CHECK(left_out(f, &t, &pins) == n);
        f = save(f, &t, &pins);
        CHECK(slurp(f, after, sizeof(after)) == len && memcmp(before, after, len) == 0);
        CHECK(rows(f) == n);
    }
    fclose(f);
}

static void test_part_fits(void) {
    WmbusFavourites pins = {0};
    MeterTable t = {0};
    FILE* f = file_of(16);
    load(f, &t, &pins, 5);
    CHECK(t.count == 5 && left_out(f, &t, &pins) == 11);
    f = save(f, &t, &pins);
    CHECK(rows(f) == 16);
    for(uint32_t id = 0; id < 16; id++)
        CHECK(rows_of(f, id, NULL) == 1);
    meter_table_clear(&t);

    /* With memory again, the whole list comes back. */
    load(f, &t, &pins, WMBUS_MAX_METERS);
    CHECK(t.count == 16 && left_out(f, &t, &pins) == 0);
    f = save(f, &t, &pins);
    CHECK(rows(f) == 16);
    meter_table_clear(&t);
    fclose(f);
}

static void test_new_and_updated(void) {
    WmbusFavourites pins = {0};
    MeterTable t = {0};
    WmbusMeterCopy m;
    FILE* f = file_of(16);
    load(f, &t, &pins, 0);
    hear(&t, &pins, true, 3); /* in the file, not in the table */
    hear(&t, &pins, true, 100); /* new */
    f = save(f, &t, &pins);
    CHECK(rows(f) == 17);
    CHECK(rows_of(f, 3, &m) == 1 && m.m.telegram_count == 77 && m.m.last_rtc == 5003);
    CHECK(rows_of(f, 100, &m) == 1 && m.m.telegram_count == 77);
    CHECK(rows_of(f, 4, &m) == 1 && m.m.telegram_count == 5 && m.m.last_rtc == 1004);
    CHECK(m.m.frames[MeterKindClear].len == 12 && m.m.frames[MeterKindClear].data[4] == 4);
    meter_table_clear(&t);
    fclose(f);
}

/* A row evicted for lack of memory goes back to what the file has. */
static void test_evicted_row_stays(void) {
    WmbusFavourites pins = {0};
    MeterTable t = {0};
    FILE* f = file_of(16);
    load(f, &t, &pins, 2);
    hear(&t, &pins, false, 100);
    CHECK(t.count == 2);
    f = save(f, &t, &pins);
    CHECK(rows(f) == 17);
    for(uint32_t id = 0; id < 16; id++)
        CHECK(rows_of(f, id, NULL) == 1);
    CHECK(rows_of(f, 100, NULL) == 1);
    meter_table_clear(&t);
    fclose(f);
}

/* The file never outgrows the list: the oldest unpinned rows go first. */
static void test_limit(void) {
    WmbusFavourites pins = {0};
    wmbus_favourites_toggle(&pins, M, 0);
    MeterTable t = {0};
    FILE* f = file_of(WMBUS_MAX_METERS);
    load(f, &t, &pins, 0);
    hear(&t, &pins, true, 100);
    hear(&t, &pins, true, 101);
    CHECK(left_out(f, &t, &pins) == WMBUS_MAX_METERS - 2);
    f = save(f, &t, &pins);
    CHECK(rows(f) == WMBUS_MAX_METERS);
    CHECK(rows_of(f, 0, NULL) == 1); /* pinned */
    CHECK(rows_of(f, 1, NULL) == 0 && rows_of(f, 2, NULL) == 0);
    CHECK(rows_of(f, 3, NULL) == 1 && rows_of(f, 100, NULL) == 1 && rows_of(f, 101, NULL) == 1);
    meter_table_clear(&t);

    /* A full table: the meter it evicted does not come back. */
    load(f, &t, &pins, WMBUS_MAX_METERS);
    for(size_t i = 0; i < t.count; i++)
        t.rows[i]->last_seen_tick = 10 + (uint32_t)i;
    WmbusMeter* old = meter_table_find(&t, M, 7);
    CHECK(old);
    if(old) old->last_seen_tick = 1;
    hear(&t, &pins, true, 200);
    CHECK(t.count == WMBUS_MAX_METERS && left_out(f, &t, &pins) == 0);
    f = save(f, &t, &pins);
    CHECK(rows(f) == WMBUS_MAX_METERS);
    CHECK(rows_of(f, 7, NULL) == 0 && rows_of(f, 200, NULL) == 1);
    meter_table_clear(&t);
    fclose(f);
}

/* Clear removes the file: later saves have nothing to keep. */
static void test_after_clear(void) {
    static char buf[1024];
    WmbusFavourites pins = {0};
    MeterTable t = {0};
    FILE* f = save(NULL, &t, &pins);
    CHECK(slurp(f, buf, sizeof(buf)) == strlen(WMBUS_METERS_HEADER));
    fclose(f);
    hear(&t, &pins, true, 1);
    f = save(NULL, &t, &pins);
    CHECK(rows(f) == 1 && rows_of(f, 1, NULL) == 1);
    meter_table_clear(&t);
    fclose(f);
}

/* Kept rows of a version 1 file are written in the current one; broken and
 * overlong lines are dropped, as on load. */
static void test_old_version_and_junk(void) {
    WmbusFavourites pins = {0};
    MeterTable t = {0};
    WmbusMeterCopy m;
    FILE* f = tmpfile();
    fputs("# wM-Buster meters\nABC,1,0,7,-60,9,0,0,,,\nnot a meter\n", f);
    for(int i = 0; i < 3 * WMBUS_METER_LINE_MAX; i++)
        fputc('x', f);
    fputs("\nABC,2,0,7,-60,8,0,0,,,", f); /* no newline at the end */
    CHECK(rows(f) == 2);
    f = save(f, &t, &pins);
    CHECK(rows(f) == 2);
    CHECK(rows_of(f, 1, &m) == 1 && m.m.telegram_count == 9 && m.m.rssi == -60);
    CHECK(rows_of(f, 2, &m) == 1 && m.m.telegram_count == 8);
    fclose(f);
}

static int s_writes_left;
static bool failing_write(void* ctx, const void* buf, size_t n) {
    (void)ctx;
    (void)buf;
    (void)n;
    return s_writes_left-- > 0;
}

/* The caller keeps the old file when this says false. */
static void test_write_error(void) {
    WmbusFavourites pins = {0};
    MeterTable t = {0};
    FILE* f = file_of(4);
    const WmbusMetersOld o = {.read = f_read, .rewind = f_rewind, .ctx = f};
    hear(&t, &pins, true, 100);
    for(s_writes_left = 0; s_writes_left < 6;) { /* header, 4 kept, 1 of the table */
        int allowed = s_writes_left;
        rewind(f);
        CHECK(!wmbus_meters_merge(&o, &t, &pins, failing_write, NULL));
        s_writes_left = allowed + 1;
    }
    rewind(f);
    CHECK(wmbus_meters_merge(&o, &t, &pins, failing_write, NULL));
    meter_table_clear(&t);
    fclose(f);
}

int main(void) {
    test_nothing_fits(16);
    test_nothing_fits(WMBUS_MAX_METERS);
    test_part_fits();
    test_new_and_updated();
    test_evicted_row_stays();
    test_limit();
    test_after_clear();
    test_old_version_and_junk();
    test_write_error();
    if(failures) {
        printf("meters_merge: %d failures\n", failures);
        return 1;
    }
    printf("meters_merge: all tests passed\n");
    return 0;
}
