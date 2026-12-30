/* Host tests for the water history: days and bars (water_history.c), its files
 * (water_history_file.c) on a card in memory that can fail or be cut off, and
 * what waits to be written (history_queue.c). Readings and telegrams are made up. */

#include "../src/app/history_queue.h"
#include "../src/app/water_history.h"
#include "../src/app/water_history_file.h"
#include "../src/protocol/wmbus_manuf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

/* 2026-12-29 */
#define TODAY   20816u
#define TS(day) ((uint32_t)(day) * 86400u + 3600u)

/* ---- Days ---- */

static bool
    span_is(const WaterHistory* h, unsigned ago, unsigned first, unsigned last, uint32_t litres) {
    WaterSpan s;
    return water_history_span(h, ago, &s) && s.first == first && s.last == last && !s.fell &&
           s.litres == litres;
}

static void test_days(void) {
    WaterHistory h;
    WaterSpan s;
    char t[24];
    CHECK(WATER_HISTORY_DAY(1735689600u) == WATER_HISTORY_FIRST_DAY);
    water_history_init(&h, TODAY);
    CHECK(water_history_step(&h, 0, true) == 0);
    water_history_put(&h, TODAY - 1, 816);
    CHECK(water_history_step(&h, 0, true) == 0); /* one reading is no consumption */
    water_history_put(&h, TODAY, 1000);
    CHECK(span_is(&h, 1, 1, 1, 184));
    CHECK(
        !water_history_span(&h, 0, &s) && !water_history_span(&h, 2, &s) &&
        !water_history_span(&h, 31, &s));

    /* The first of a day stays; days the page does not show are not taken. */
    CHECK(!water_history_needs(&h, TODAY));
    water_history_put(&h, TODAY, 5000);
    CHECK(h.litres[0] == 1000);
    CHECK(
        !water_history_needs(&h, TODAY + 1) && !water_history_needs(&h, TODAY - 31) &&
        water_history_needs(&h, TODAY - 30) && !water_history_needs(&h, 0));

    /* Three days without a reading between them. */
    water_history_init(&h, TODAY);
    water_history_put(&h, TODAY - 5, 199);
    water_history_put(&h, TODAY - 2, 720);
    water_history_put(&h, TODAY - 1, 816);
    water_history_put(&h, TODAY, 1000);
    for(unsigned ago = 3; ago <= 5; ago++)
        CHECK(span_is(&h, ago, 5, 3, 521));
    water_history_span(&h, 4, &s);
    water_history_dates(&h, &s, t, sizeof(t));
    CHECK(!strcmp(t, "24-26 Dec"));
    water_history_amount(&s, t, sizeof(t));
    CHECK(!strcmp(t, "521 L"));

    /* A step goes over a span in one, both ways, and stops at the ends. */
    CHECK(water_history_step(&h, 0, true) == 1);
    CHECK(water_history_step(&h, 1, true) == 2);
    CHECK(water_history_step(&h, 2, true) == 3);
    CHECK(water_history_step(&h, 3, true) == 0);
    CHECK(water_history_step(&h, 3, false) == 2);
    CHECK(water_history_step(&h, 1, false) == 0);

    /* Heights by the average of a day: 184, 96 and 174. */
    water_history_span(&h, 1, &s);
    CHECK(water_history_height(&h, &s, 23) == 23);
    water_history_span(&h, 3, &s);
    CHECK(water_history_height(&h, &s, 23) == 22);

    /* The oldest day, no consumption, and a very small one beside a large one. */
    water_history_init(&h, TODAY);
    water_history_put(&h, TODAY - 30, 10);
    water_history_put(&h, TODAY - 29, 10);
    water_history_put(&h, TODAY - 28, 11);
    water_history_put(&h, TODAY - 27, 4000000011u);
    CHECK(span_is(&h, 30, 30, 30, 0));
    water_history_span(&h, 30, &s);
    CHECK(water_history_height(&h, &s, 23) == 0);
    water_history_span(&h, 29, &s);
    CHECK(water_history_height(&h, &s, 23) == 1);
    water_history_span(&h, 28, &s);
    CHECK(water_history_height(&h, &s, 23) == 23);
}

/* A meter that was replaced: no consumption that day, right again after it. */
static void test_fell(void) {
    WaterHistory h;
    WaterSpan s;
    char t[24];
    water_history_init(&h, TODAY);
    water_history_put(&h, TODAY - 3, 90000);
    water_history_put(&h, TODAY - 2, 90100);
    water_history_put(&h, TODAY - 1, 5);
    water_history_put(&h, TODAY, 65);
    CHECK(span_is(&h, 1, 1, 1, 60) && span_is(&h, 3, 3, 3, 100));
    CHECK(water_history_span(&h, 2, &s) && s.fell && s.litres == 0);
    water_history_amount(&s, t, sizeof(t));
    CHECK(!strcmp(t, "reading fell"));
    water_history_span(&h, 3, &s);
    CHECK(water_history_height(&h, &s, 20) == 20);
}

/* 100 L a day, in the order written. On TODAY - 5 the clock said TODAY - 1 once:
 * that reading goes when the days before it come, and the real one counts. */
static void test_clock_ahead(void) {
    WaterHistory h;
    water_history_init(&h, TODAY);
    water_history_put(&h, TODAY - 7, 800);
    water_history_put(&h, TODAY - 6, 900);
    water_history_put(&h, TODAY - 1, 1000);
    for(unsigned ago = 4; ago <= 4; ago--)
        water_history_put(&h, TODAY - ago, 1500 - 100 * ago);
    CHECK(span_is(&h, 5, 6, 5, 200) && span_is(&h, 6, 6, 5, 200));
    for(unsigned ago = 1; ago <= 4; ago++)
        CHECK(span_is(&h, ago, ago, ago, 100));
    /* A line of a day that is known changes nothing. */
    water_history_put(&h, TODAY - 6, 7);
    CHECK(span_is(&h, 1, 1, 1, 100) && h.litres[6] == 900);
}

static void test_queue(void) {
    HistoryQueue q = {0};
    CHECK(history_queue_take(&q, 0) == -1);
    history_queue_mark(&q, 3, TS(TODAY));
    history_queue_mark(&q, 31, TS(TODAY));
    CHECK(history_queue_take(&q, 0) == 3);
    history_queue_done(&q, 3, TS(TODAY), true, 0);
    CHECK(history_queue_take(&q, 0) == 31 && history_queue_take(&q, 0) == -1);
    /* Once a day; never with a clock that was not set. */
    history_queue_mark(&q, 3, TS(TODAY) + 60);
    history_queue_mark(&q, 4, 1000);
    CHECK(history_queue_take(&q, 0) == -1 && !q.marks);
    history_queue_mark(&q, 3, TS(TODAY + 1));
    CHECK(history_queue_take(&q, 0) == 3);

    /* The card refuses pin 3: it waits a minute with the time it was heard at,
     * and the others go on. The clock of the retry runs over. */
    const uint32_t now = UINT32_MAX - 1000;
    history_queue_done(&q, 3, TS(TODAY + 1), false, now);
    history_queue_mark(&q, 5, TS(TODAY + 1));
    CHECK(history_queue_take(&q, now + 1) == 5);
    history_queue_done(&q, 5, TS(TODAY + 1), true, now + 1);
    CHECK(history_queue_take(&q, now + HISTORY_RETRY_MS - 1) == -1 && q.marks);
    CHECK(history_queue_take(&q, now + HISTORY_RETRY_MS) == 3 && q.at[3] == TS(TODAY + 1));
}

static void test_texts(void) {
    WaterHistory h;
    char t[24];
    /* 2028-03-01: a leap year; 29 February is the day before. */
    water_history_init(&h, 21244);
    water_history_dates(&h, &(WaterSpan){.first = 1, .last = 1}, t, sizeof(t));
    CHECK(!strcmp(t, "29 Feb"));
    water_history_dates(&h, &(WaterSpan){.first = 2, .last = 0}, t, sizeof(t));
    CHECK(!strcmp(t, "28 Feb-1 Mar"));
    /* 2027-01-01 */
    water_history_init(&h, 20819);
    water_history_dates(&h, &(WaterSpan){.first = 1, .last = 1}, t, sizeof(t));
    CHECK(!strcmp(t, "31 Dec"));
    water_history_dates(&h, &(WaterSpan){.first = 30, .last = 1}, t, sizeof(t));
    CHECK(!strcmp(t, "2-31 Dec"));
    water_history_amount(&(WaterSpan){.litres = 9999}, t, sizeof(t));
    CHECK(!strcmp(t, "9999 L"));
    water_history_amount(&(WaterSpan){.litres = 12345}, t, sizeof(t));
    CHECK(!strcmp(t, "12.3 m3"));
    water_history_amount(&(WaterSpan){.litres = UINT32_MAX}, t, sizeof(t));
    CHECK(!strcmp(t, "4294967.2 m3"));
}

static bool water(const char* code, uint8_t version, uint8_t medium) {
    uint16_t m;
    return wmbus_manuf_encode(code, &m) && water_history_is_water(m, version, medium);
}

static void test_is_water(void) {
    CHECK(water("ABC", 1, 0x07) && water("ABC", 1, 0x06) && water("ABC", 1, 0x16));
    CHECK(water("TCH", 0x74, 0x62) && water("TCH", 0x95, 0x37));
    CHECK(water("APT", 0x03, 0x03) && !water("APT", 0x04, 0x03) && !water("ABC", 0x03, 0x03));
    CHECK(
        !water("ABC", 1, 0x04) && !water("ABC", 1, 0x08) && !water("ABC", 1, 0x02) &&
        !water("ABC", 1, 0x37) && !water("QDS", 0x23, 0x37));
}

/* ---- The card ---- */

#define DISK_CAP (WATER_HISTORY_FILE_MAX + 2048)
typedef struct {
    char name[64];
    bool exists;
    size_t len;
    char data[DISK_CAP];
} Disk;
static Disk s_disk[2]; /* .csv, .old */
#define CSV (&s_disk[0])
#define OLD (&s_disk[1])

struct File {
    Disk* d;
    size_t pos;
};

static bool s_no_card, s_no_rename;
static size_t s_write_max = (size_t)-1; /* a write stops after so many bytes */
static int s_open;

static Disk* disk(const char* path) {
    const char* ext = strrchr(path, '.');
    return ext && !strcmp(ext, ".old") ? OLD : CSV;
}
File* storage_file_alloc(Storage* s) {
    (void)s;
    s_open++;
    return calloc(1, sizeof(File));
}
void storage_file_free(File* f) {
    s_open--;
    free(f);
}
bool storage_file_open(File* f, const char* path, FS_AccessMode a, FS_OpenMode m) {
    (void)a;
    Disk* d = disk(path);
    if(s_no_card || (!d->exists && m == FSOM_OPEN_EXISTING)) return false;
    if(!d->exists) d->len = 0;
    d->exists = true;
    snprintf(d->name, sizeof(d->name), "%s", path);
    f->d = d;
    f->pos = 0;
    return true;
}
bool storage_file_close(File* f) {
    bool ok = f->d != NULL;
    f->d = NULL;
    return ok;
}
size_t storage_file_read(File* f, void* buf, size_t n) {
    if(n > f->d->len - f->pos) n = f->d->len - f->pos;
    memcpy(buf, f->d->data + f->pos, n);
    f->pos += n;
    return n;
}
size_t storage_file_write(File* f, const void* buf, size_t n) {
    if(n > s_write_max) n = s_write_max;
    memcpy(f->d->data + f->pos, buf, n);
    f->pos += n;
    if(f->pos > f->d->len) f->d->len = f->pos;
    return n;
}
bool storage_file_seek(File* f, uint32_t at, bool from_start) {
    (void)from_start;
    f->pos = at;
    return at <= f->d->len;
}
uint64_t storage_file_size(File* f) {
    return f->d->len;
}
FS_Error storage_common_remove(Storage* s, const char* path) {
    (void)s;
    Disk* d = disk(path);
    if(!d->exists) return FSE_NOT_EXIST;
    d->exists = false;
    return FSE_OK;
}
FS_Error storage_common_rename(Storage* s, const char* from, const char* to) {
    (void)s;
    if(s_no_rename) return FSE_INTERNAL;
    Disk *a = disk(from), *b = disk(to);
    *b = *a;
    a->exists = false;
    return FSE_OK;
}

static WaterHistoryFile s_file;
static WaterHistoryFile* file(void) {
    memset(&s_file, 0xA5, sizeof(s_file)); /* nothing may stay from the last use */
    water_history_file_init(&s_file, "history", 0x0443, 0x12345678);
    return &s_file;
}

/* The telegram of a day: `len` bytes that follow from it. */
static size_t make(uint32_t ts, size_t len, uint8_t* out) {
    for(size_t i = 0; i < len; i++)
        out[i] = (uint8_t)(ts / 86400u + 31 * i);
    out[0] = (uint8_t)(len - 1);
    return len;
}
static bool add(uint32_t ts, size_t len) {
    uint8_t fr[256];
    return water_history_file_add(file(), NULL, ts, fr, make(ts, len, fr));
}

typedef struct {
    uint32_t ts[4096];
    size_t n;
    bool damaged;
} Seen;
static bool want_all(void* c, uint32_t ts) {
    (void)c;
    return ts != 0;
}
static void seen_cb(void* c, uint32_t ts, const uint8_t* fr, size_t len) {
    Seen* s = c;
    uint8_t want[256];
    if(len > 256 || make(ts, len, want) != len || memcmp(want, fr, len)) s->damaged = true;
    s->ts[s->n++] = ts;
}
static Seen s_seen;
static bool read_all(void) {
    memset(&s_seen, 0, sizeof(s_seen));
    const WaterHistorySink sink = {want_all, seen_cb, &s_seen};
    bool any = water_history_file_read(file(), NULL, &sink);
    CHECK(!s_seen.damaged && s_open == 0);
    return any;
}

static void reset(void) {
    memset(s_disk, 0, sizeof(s_disk));
    s_no_card = s_no_rename = false;
    s_write_max = (size_t)-1;
}

static void test_file(void) {
    reset();
    CHECK(!read_all());
    CHECK(add(TS(TODAY - 1), 40));
    CHECK(!strncmp(CSV->data, "1798419600,40,27", 16) && CSV->data[CSV->len - 1] == '\n');
    CHECK(!strcmp(CSV->name, "history/ABC_12345678.csv"));
    const size_t len = CSV->len;
    CHECK(add(TS(TODAY - 1) + 7000, 40) && CSV->len == len); /* same day: once */
    CHECK(add(TS(TODAY), 256)); /* the longest */
    CHECK(CSV->len - len < WATER_HISTORY_LINE_MAX);
    CHECK(add(TS(TODAY), 256) && read_all() && s_seen.n == 2);
    CHECK(s_seen.ts[0] == TS(TODAY - 1) && s_seen.ts[1] == TS(TODAY));

    s_no_card = true;
    CHECK(!add(TS(TODAY + 1), 40) && !read_all() && s_open == 0);

    /* A maker code that is no letters stays inside the folder. */
    WaterHistoryFile f;
    water_history_file_init(&f, "h", 0x7000, 1);
    CHECK(!strcmp(f.path, "h/____00000001.csv"));
}

/* The power goes after any number of bytes of a line: the days before it stay,
 * and the same day is written again whole. */
static void test_torn(void) {
    uint8_t fr[256];
    for(size_t cut = 0; cut < 100; cut++) {
        reset();
        add(TS(TODAY - 2), 40);
        const size_t before = CSV->len;
        s_write_max = cut;
        const bool ok = add(TS(TODAY - 1), 40);
        s_write_max = (size_t)-1;
        CHECK(ok == (cut >= before));
        CHECK(add(TS(TODAY - 1), 40) && add(TS(TODAY), 40));
        CHECK(read_all());
        /* Only the newline was missing: the day is there twice, which the page
         * takes once. */
        const size_t twice = cut == before - 1;
        CHECK(
            s_seen.n == 3 + twice && s_seen.ts[1] == TS(TODAY - 1) &&
            s_seen.ts[1 + twice] == TS(TODAY - 1) && s_seen.ts[2 + twice] == TS(TODAY));
    }
    /* Zeroes, as from lost clusters, then a line that has no end. */
    reset();
    add(TS(TODAY - 2), 40);
    memset(CSV->data + CSV->len, 0, 1500);
    CSV->len += 1500;
    CHECK(add(TS(TODAY), 40) && read_all() && s_seen.n == 2);
    /* Lines that are no telegrams. */
    reset();
    static const char bad[] =
        "\n,,\n1,2\n5,1,GG\n5,2,AA\n99999999999,1,AA\n5,0,\n5,300,AA\n-1,1,AA\n";
    CSV->exists = true;
    memcpy(CSV->data, bad, CSV->len = sizeof(bad) - 1);
    CHECK(read_all() && s_seen.n == 0);
    CHECK(water_history_file_add(file(), NULL, TS(TODAY), fr, make(TS(TODAY), 40, fr)));
    CHECK(read_all() && s_seen.n == 1);
}

/* Years of telegrams of any length: two files of bounded size, and always the
 * last 31 days. */
static void test_limit(void) {
    static const size_t lengths[] = {12, 60, 256};
    for(size_t k = 0; k < 3; k++) {
        reset();
        for(unsigned day = TODAY - 1500; day <= TODAY; day++) {
            CHECK(add(TS(day), lengths[k]));
            CHECK(CSV->len < WATER_HISTORY_FILE_MAX + WATER_HISTORY_LINE_MAX);
            if(day % 7 && day != TODAY) continue;
            CHECK(read_all());
            const size_t due = day - (TODAY - 1500) + 1;
            CHECK(s_seen.n >= (due < 31 ? due : 31));
            for(size_t i = 0; i < s_seen.n; i++)
                CHECK(s_seen.ts[i] == TS(day - (s_seen.n - 1 - i)));
        }
        CHECK(OLD->exists && OLD->len >= WATER_HISTORY_FILE_MAX);
    }
    /* The move is refused: nothing is lost, and it goes on once it works. */
    reset();
    unsigned day = TODAY - 1500;
    while(CSV->len < WATER_HISTORY_FILE_MAX)
        add(TS(day++), 60);
    const size_t len = CSV->len;
    s_no_rename = true;
    CHECK(!add(TS(day), 60) && CSV->len == len && read_all() && s_seen.n > 31);
    s_no_rename = false;
    CHECK(add(TS(day), 60) && CSV->len < 200 && OLD->len == len);
}

static uint32_t s_want;
static bool s_got;
static void got_cb(void* c, uint32_t ts, const uint8_t* fr, size_t len) {
    (void)c;
    uint8_t w[256];
    if(ts == s_want && len <= 256 && make(ts, len, w) == len && !memcmp(w, fr, len)) s_got = true;
}

/* Random bytes and random lines in both files: the new line is always read back. */
static void test_fuzz(void) {
    static const char set[] = "0123456789ABCDEFabcg,,,,\n\n\r -";
    srand(1);
    for(int it = 0; it < 6000; it++) {
        reset();
        for(int k = 0; k < 2; k++) {
            Disk* d = &s_disk[k];
            d->exists = rand() % 4;
            d->len = (size_t)rand() % (rand() % 3 ? 4000 : WATER_HISTORY_FILE_MAX + 600);
            const int mode = rand() % 3;
            for(size_t i = 0; i < d->len; i++) {
                d->data[i] = mode == 0 ? (char)rand() : set[(size_t)rand() % (sizeof(set) - 1)];
                if(mode == 2 && rand() % 600 == 0) d->data[i] = '\n';
            }
        }
        s_want = TS(TODAY) + (uint32_t)(rand() % 5);
        CHECK(add(s_want, 12 + (size_t)(rand() % 245)) && s_open == 0);
        s_got = false;
        const WaterHistorySink sink = {want_all, got_cb, NULL};
        water_history_file_read(file(), NULL, &sink);
        CHECK(s_got);
    }
}

int main(void) {
    test_clock_ahead();
    test_queue();
    test_fuzz();
    test_days();
    test_fell();
    test_texts();
    test_is_water();
    test_file();
    test_torn();
    test_limit();
    printf(failures ? "%d FAILED\n" : "all ok\n", failures);
    return failures != 0;
}
