/* Host-side tests for the SD log's write buffer (src/app/log_buf.c): what
 * reaches the card, in how many writes, what happens on an error, and how the
 * log goes on in part files. */

#include "../src/app/log_buf.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    if(!ok) failures++;
}

/* A card: takes `room` more bytes, then fails. */
typedef struct {
    char data[8192];
    size_t len;
    size_t room;
    int writes;
    bool no_memory; /* too little heap to open the file */
} Card;

static size_t card_write(void* ctx, const char* data, size_t len) {
    Card* c = ctx;
    c->writes++;
    if(c->no_memory) return LOG_BUF_NO_MEMORY;
    size_t n = len < c->room ? len : c->room;
    memcpy(c->data + c->len, data, n);
    c->len += n;
    c->room -= n;
    return n;
}

static Card s_card;
static LogBuf s_buf;
static char s_src[4096]; /* no newlines, no period that matches the buffer */

static void reset(size_t room) {
    memset(&s_card, 0, sizeof(s_card));
    s_card.room = room;
    log_buf_init(&s_buf, card_write, &s_card);
}

static void record(size_t from, size_t len, uint32_t now) {
    log_buf_begin(&s_buf);
    /* In uneven pieces, as the logger does. */
    for(size_t i = 0, n = 1; i < len; i += n, n = n % 61 + 7) {
        if(n > len - i) n = len - i;
        log_buf_put(&s_buf, s_src + from + i, n, now);
    }
}

static int card_is(size_t from, size_t len) {
    return s_card.len == len && memcmp(s_card.data, s_src + from, len) == 0;
}

static void test_chunks(void) {
    reset(8192);
    record(0, LOG_BUF_SIZE - 1, 0);
    check("a chunk that is not full stays in RAM", s_card.writes == 0);
    log_buf_begin(&s_buf);
    log_buf_put(&s_buf, s_src + LOG_BUF_SIZE - 1, 1, 0);
    check(
        "exact fill is written in one call",
        s_card.writes == 1 && card_is(0, LOG_BUF_SIZE) && s_buf.len == 0);
    log_buf_tick(&s_buf, 1000000);
    check("nothing left to write after an exact fill", s_card.writes == 1);

    reset(8192);
    record(0, 400, 0);
    record(400, 400, 0);
    check("overflow writes one full chunk", s_card.writes == 1 && card_is(0, LOG_BUF_SIZE));
    check("flush writes the rest", log_buf_flush(&s_buf, 0) && card_is(0, 800));

    reset(8192);
    record(0, 100, 0);
    record(100, 1500, 0);
    log_buf_flush(&s_buf, 0);
    check("a record longer than the buffer is whole", card_is(0, 1600) && s_card.writes == 4);
    log_buf_flush(&s_buf, 0);
    check("flush of an empty buffer writes nothing", s_card.writes == 4);

    reset(8192);
    log_buf_begin(&s_buf);
    log_buf_put(&s_buf, s_src, 2000, 0);
    log_buf_flush(&s_buf, 0);
    check("one piece longer than the buffer is whole", card_is(0, 2000));
}

static void test_timer(void) {
    uint32_t t = UINT32_MAX - 3000; /* the tick wraps on the way */
    reset(8192);
    log_buf_tick(&s_buf, t);
    check("tick on an empty buffer writes nothing", s_card.writes == 0);
    record(0, 50, t);
    record(50, 50, t + 6000);
    log_buf_tick(&s_buf, t + LOG_BUF_FLUSH_MS - 1);
    check("not written before 10 s", s_card.writes == 0);
    log_buf_tick(&s_buf, t + LOG_BUF_FLUSH_MS);
    check("written 10 s after the oldest record", s_card.writes == 1 && card_is(0, 100));
    record(100, 50, t + 30000);
    log_buf_tick(&s_buf, t + 30500);
    check("a new record waits its own 10 s", s_card.writes == 1);
}

static void test_errors(void) {
    /* No card: one try, then only the tick tries again. */
    reset(0);
    record(0, 300, 0);
    record(300, 300, 0);
    check("a failed write is tried once", s_card.writes == 1);
    check("the record that did not fit is dropped whole", s_buf.len == 300);
    record(600, 100, 0);
    for(int i = 0; i < 50; i++)
        record(1000, 300, 0);
    check("no further tries and no growth while it fails", s_card.writes == 1 && s_buf.len == 400);
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS - 1);
    check("no retry before 10 s", s_card.writes == 1);
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS);
    check("one retry after 10 s", s_card.writes == 2 && s_buf.len == 400);
    s_card.room = 8192;
    log_buf_tick(&s_buf, 2 * LOG_BUF_FLUSH_MS);
    check(
        "the kept records are written once the card works",
        s_card.len == 400 && !memcmp(s_card.data, s_src, 300) &&
            !memcmp(s_card.data + 300, s_src + 600, 100));
    record(0, 600, 0);
    check("logging goes on after an error", s_card.len == 400 + LOG_BUF_SIZE);

    /* A long record alone in the buffer, no card. */
    reset(0);
    record(0, 1500, 0);
    check("a long record is dropped whole", s_buf.len == 0 && s_card.writes == 1);
    s_card.room = 8192;
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS);
    record(0, LOG_BUF_SIZE, LOG_BUF_FLUSH_MS);
    check("and the next one is logged", card_is(0, LOG_BUF_SIZE));

    /* The card fills up in the middle of a record. */
    reset(700);
    record(0, 1500, 0);
    s_card.room = 8192;
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS);
    record(2000, 10, LOG_BUF_FLUSH_MS);
    log_buf_flush(&s_buf, LOG_BUF_FLUSH_MS);
    size_t cut = s_card.len - 11;
    check(
        "a record partly on the card is cut and ends its line",
        cut >= 700 && cut < 1500 && !memcmp(s_card.data, s_src, cut) && s_card.data[cut] == '\n' &&
            !memcmp(s_card.data + cut + 1, s_src + 2000, 10));

    reset(0);
    record(0, 20, 0);
    check("flush on stop reports the loss", !log_buf_flush(&s_buf, 0) && s_card.writes == 1);
}

/* What the screens show about the log. */
static void test_problem(void) {
    check("off: no problem", log_buf_problem(false, NULL) == LogProblemNone);
    check("on, no memory for the buffer", log_buf_problem(true, NULL) == LogProblemMemory);

    reset(0);
    check(
        "on: no problem before the first write", log_buf_problem(true, &s_buf) == LogProblemNone);
    record(0, 300, 0);
    check("no problem while records only wait", log_buf_problem(true, &s_buf) == LogProblemNone);
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS);
    check("a refused write is a card problem", log_buf_problem(true, &s_buf) == LogProblemCard);
    s_card.room = 100;
    log_buf_tick(&s_buf, 2 * LOG_BUF_FLUSH_MS);
    check(
        "a card that takes only a part still is one",
        s_card.len == 100 && log_buf_problem(true, &s_buf) == LogProblemCard);
    s_card.room = 8192;
    log_buf_tick(&s_buf, 3 * LOG_BUF_FLUSH_MS);
    check(
        "gone once a write works",
        card_is(0, 300) && log_buf_problem(true, &s_buf) == LogProblemNone);

    /* Too little memory to open the file, then the card, then neither. */
    reset(8192);
    s_card.no_memory = true;
    record(0, 300, 0);
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS);
    check(
        "no memory for the file: nothing lost, its own problem",
        s_buf.len == 300 && s_card.len == 0 && log_buf_problem(true, &s_buf) == LogProblemMemory);
    s_card.no_memory = false;
    s_card.room = 0;
    log_buf_tick(&s_buf, 2 * LOG_BUF_FLUSH_MS);
    check("the last failure counts", log_buf_problem(true, &s_buf) == LogProblemCard);
    s_card.room = 8192;
    log_buf_tick(&s_buf, 3 * LOG_BUF_FLUSH_MS);
    check(
        "the records are written after both",
        card_is(0, 300) && log_buf_problem(true, &s_buf) == LogProblemNone);

    /* A record longer than the buffer is dropped whole, which leaves nothing to
     * try the card with: that is no proof that it works. */
    reset(0);
    for(uint32_t t = 0; t < 5; t++) {
        record(0, 700, t * LOG_BUF_FLUSH_MS);
        check("long records: marked", log_buf_problem(true, &s_buf) == LogProblemCard);
        log_buf_tick(&s_buf, (t + 1) * LOG_BUF_FLUSH_MS);
        check(
            "long records: the mark does not blink",
            log_buf_problem(true, &s_buf) == LogProblemCard);
    }
    s_card.room = 8192;
    record(0, 700, 6 * LOG_BUF_FLUSH_MS);
    check(
        "long records: gone with the first write",
        log_buf_problem(true, &s_buf) == LogProblemNone);
}

/* Parts: a card with several files. */
#define FILES 16
typedef struct {
    char name[80];
    char data[4096];
    size_t len;
} Part;
typedef struct {
    Part file[FILES];
    int files;
    Part* open;
    size_t room; /* takes this many more bytes, then is full */
    bool gone; /* nothing opens */
    bool bad_close; /* the data lands, the close fails */
    bool no_memory;
} Disk;

static Disk s_disk;
static LogFile s_file;

static Part* disk_find(const char* name) {
    for(int i = 0; i < s_disk.files; i++)
        if(!strcmp(s_disk.file[i].name, name)) return &s_disk.file[i];
    return NULL;
}

static Part* disk_add(const char* name) {
    Part* p = &s_disk.file[s_disk.files++];
    snprintf(p->name, sizeof(p->name), "%s", name);
    p->len = 0;
    return p;
}

static bool disk_open(void* ctx, const char* path) {
    (void)ctx;
    if(s_disk.gone) return false;
    s_disk.open = disk_find(path);
    if(!s_disk.open) s_disk.open = disk_add(path);
    return true;
}

static uint32_t disk_size(void* ctx) {
    (void)ctx;
    return (uint32_t)s_disk.open->len;
}

static size_t disk_put(void* ctx, const char* data, size_t len) {
    (void)ctx;
    size_t n = len < s_disk.room ? len : s_disk.room;
    memcpy(s_disk.open->data + s_disk.open->len, data, n);
    s_disk.open->len += n;
    s_disk.room -= n;
    return n;
}

static bool disk_close(void* ctx) {
    (void)ctx;
    s_disk.open = NULL;
    return !s_disk.bad_close;
}

static const LogCard s_disk_ops = {disk_open, disk_size, disk_put, disk_close};

/* As logger.c's write_chunk. */
static size_t disk_write(void* ctx, const char* data, size_t len) {
    (void)ctx;
    if(s_disk.no_memory) return LOG_BUF_NO_MEMORY;
    return log_file_write(&s_file, &s_disk_ops, NULL, data, len);
}

static void buf_on(void) {
    log_buf_init(&s_buf, disk_write, NULL);
    s_buf.file = &s_file;
}

static void parts_reset(uint32_t limit) {
    memset(&s_disk, 0, sizeof(s_disk));
    s_disk.room = SIZE_MAX;
    snprintf(s_file.path, sizeof(s_file.path), "log/s.log");
    log_file_start(&s_file, limit);
    buf_on();
}

/* File `name` holds exactly s_src[from, from + len). */
static int part_is(const char* name, size_t from, size_t len) {
    const Part* p = disk_find(name);
    return p && p->len == len && !memcmp(p->data, s_src + from, len);
}

static void flush(void) {
    log_buf_flush(&s_buf, 0);
}

static void test_parts_limit(void) {
    static const size_t first[] = {999, 1000, 1001};
    for(int i = 0; i < 3; i++) {
        for(int flushed = 0; flushed < 2; flushed++) {
            parts_reset(1000);
            record(0, first[i], 0);
            if(flushed) flush();
            record(first[i], 100, 0);
            flush();
            if(first[i] < 1000)
                check(
                    "one under the limit: same part",
                    s_disk.files == 1 && part_is("log/s.log", 0, first[i] + 100));
            else
                check(
                    "at and over the limit: next part",
                    s_disk.files == 2 && part_is("log/s.log", 0, first[i]) &&
                        part_is("log/s_p2.log", first[i], 100));
        }
    }

    parts_reset(100);
    for(size_t i = 0; i < 4; i++)
        record(i * 100, 100, 0);
    flush();
    check(
        "a backlog of records: one switch at a time, all kept in order",
        part_is("log/s.log", 0, 100) && part_is("log/s_p2.log", 100, 300));

    parts_reset(600);
    for(size_t i = 0; i < 9; i++)
        record(i * 300, 300, 0);
    flush();
    check(
        "several switches in a row",
        s_disk.files == 5 && part_is("log/s.log", 0, 600) && part_is("log/s_p2.log", 600, 600) &&
            part_is("log/s_p3.log", 1200, 600) && part_is("log/s_p4.log", 1800, 600) &&
            part_is("log/s_p5.log", 2400, 300));

    parts_reset(100);
    record(0, 100, 0);
    flush();
    log_buf_begin(&s_buf);
    flush();
    log_buf_tick(&s_buf, 1000000);
    check("no part without a record for it", s_disk.files == 1 && s_file.number == 1);

    /* The old bytes go out before the new record has any. */
    parts_reset(100);
    record(0, 100, 0);
    log_buf_begin(&s_buf);
    flush();
    check("no new number before there are bytes for it", s_file.number == 1);
}

static void test_parts_long(void) {
    parts_reset(1000);
    record(0, 900, 0);
    record(900, 1500, 0);
    record(2400, 50, 0);
    flush();
    check(
        "a long record that crosses the limit is whole in one part",
        s_disk.files == 2 && part_is("log/s.log", 0, 2400) && part_is("log/s_p2.log", 2400, 50));

    parts_reset(1000);
    record(0, 1000, 0);
    record(1000, 1500, 0);
    flush();
    check(
        "a long record after a full part is whole in the next",
        s_disk.files == 2 && part_is("log/s.log", 0, 1000) && part_is("log/s_p2.log", 1000, 1500));
}

/* Records of 300 bytes, limit 600, with the card failing from the `at`-th on
 * after `room` more bytes; then it recovers. Whatever is kept must be in
 * order, in parts without a gap in the numbers and none of them empty. */
static int run_fault(int at, size_t room, int kind) {
    static char all[FILES * 4096];
    parts_reset(600);
    uint32_t t = 0;
    for(int i = 0; i < 8; i++, t += 100) {
        if(i == at) {
            if(kind == 0) s_disk.room = room;
            if(kind == 1) s_disk.gone = true;
            if(kind == 2) s_disk.no_memory = true;
        }
        record((size_t)i * 300, 300, t);
        flush();
    }
    s_disk.room = SIZE_MAX;
    s_disk.gone = s_disk.no_memory = false;
    log_buf_tick(&s_buf, t + LOG_BUF_FLUSH_MS);
    record(2400, 300, t + LOG_BUF_FLUSH_MS);
    flush();
    if(s_buf.len || log_buf_problem(true, &s_buf) != LogProblemNone) return 0;

    size_t n = 0;
    for(int k = 1; k <= s_disk.files; k++) {
        char name[32];
        if(k == 1)
            snprintf(name, sizeof(name), "log/s.log");
        else
            snprintf(name, sizeof(name), "log/s_p%d.log", k);
        const Part* p = disk_find(name);
        if(!p || !p->len) return 0;
        /* A part starts with a record, so at a multiple of 300. */
        if((unsigned char)p->data[0] == '\n') return 0;
        memcpy(all + n, p->data, p->len);
        n += p->len;
    }
    /* Each record is whole, or cut and ended with a newline, or absent; the
     * ones before the fault and the last one are there. */
    size_t pos = 0;
    for(int i = 0; i < 9; i++) {
        const char* r = s_src + i * 300;
        size_t m = 0;
        while(m < 300 && pos + m < n && all[pos + m] == r[m])
            m++;
        if(m == 300)
            pos += 300;
        else if(m && pos + m < n && all[pos + m] == '\n')
            pos += m + 1;
        else if(i < at || i == 8)
            return 0;
    }
    return pos == n;
}

static void test_parts_errors(void) {
    int ok[3] = {1, 1, 1};
    for(int at = 0; at < 8; at++) {
        /* Before, at and after the switches; no byte, some, a whole part. */
        for(size_t room = 0; room <= 900; room += 50)
            ok[0] &= run_fault(at, room, 0);
        ok[1] &= run_fault(at, 0, 1);
        ok[2] &= run_fault(at, 0, 2);
    }
    check("card full around a switch: order kept, no gap, no empty part", ok[0]);
    check("card gone around a switch: the same", ok[1]);
    check("no memory around a switch: the same", ok[2]);

    /* Byte for byte: the card fills up 100 bytes into part 2. */
    parts_reset(600);
    s_disk.room = 700;
    record(0, 300, 0);
    record(300, 300, 0);
    record(600, 300, 0);
    check("part 1 and nothing of part 2 yet", s_disk.files == 1 && s_buf.len == 388);
    flush();
    check(
        "card full in the first chunk of a part",
        s_buf.len == 200 && part_is("log/s.log", 0, 600) && part_is("log/s_p2.log", 600, 100) &&
            log_buf_problem(true, &s_buf) == LogProblemCard);
    s_disk.room = SIZE_MAX;
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS);
    check(
        "the retry goes to the same part",
        s_disk.files == 2 && part_is("log/s_p2.log", 600, 300) &&
            log_buf_problem(true, &s_buf) == LogProblemNone);

    /* The card takes nothing: the new file is left empty, then filled. */
    parts_reset(600);
    record(0, 600, 0);
    flush();
    s_disk.room = 0;
    record(600, 300, 0);
    flush();
    flush();
    check("a full card: one empty file, not one a try", s_disk.files == 2 && s_file.number == 2);
    s_disk.room = SIZE_MAX;
    flush();
    check("and it is filled", s_disk.files == 2 && part_is("log/s_p2.log", 600, 300));

    /* A long record dropped right at a switch. */
    parts_reset(600);
    record(0, 600, 0);
    flush();
    s_disk.gone = true;
    record(600, 700, 0);
    s_disk.gone = false;
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS);
    record(1300, 100, LOG_BUF_FLUSH_MS);
    flush();
    check(
        "after a long record lost at a switch, part 2 is next",
        s_disk.files == 2 && part_is("log/s_p2.log", 1300, 100));

    /* A close that fails after the data has landed. */
    parts_reset(600);
    record(0, 300, 0);
    s_disk.bad_close = true;
    flush();
    check("a failed close keeps the bytes", s_buf.len == 300 && s_file.size == 0);
    s_disk.bad_close = false;
    flush();
    check("the card's size counts them twice", s_file.size == 600);
    record(300, 100, 0);
    flush();
    check("so the part is full", part_is("log/s_p2.log", 300, 100));
}

static void test_parts_no_memory(void) {
    parts_reset(600);
    record(0, 600, 0);
    flush();
    s_disk.no_memory = true;
    record(600, 300, 0);
    flush();
    check(
        "no memory at a switch: kept, marked, no file yet",
        s_buf.len == 300 && s_disk.files == 1 &&
            log_buf_problem(true, &s_buf) == LogProblemMemory);
    record(900, 100, 0);
    s_disk.no_memory = false;
    log_buf_tick(&s_buf, LOG_BUF_FLUSH_MS);
    check(
        "then both records in part 2",
        s_disk.files == 2 && part_is("log/s_p2.log", 600, 400) &&
            log_buf_problem(true, &s_buf) == LogProblemNone);
}

/* logger.c keeps the LogFile and makes a new buffer. */
static void test_parts_off_on(void) {
    parts_reset(600);
    record(0, 300, 0);
    flush();
    buf_on();
    record(300, 300, 0);
    flush();
    check(
        "off and on goes on in the same file", s_disk.files == 1 && part_is("log/s.log", 0, 600));
    buf_on();
    record(600, 300, 0);
    flush();
    check("and the size still counts", part_is("log/s_p2.log", 600, 300));

    s_disk.files = 0; /* another card */
    buf_on();
    record(900, 200, 0);
    flush();
    check("another card: the same name", s_disk.files == 1 && part_is("log/s_p2.log", 900, 200));
    check("its size is the card's", s_file.size == 200);

    s_disk.files = 0; /* deleted while logging */
    record(1100, 100, 0);
    flush();
    record(1200, 100, 0);
    flush();
    check(
        "a deleted file is made again and counted from zero",
        part_is("log/s_p2.log", 1100, 200) && s_file.size == 200);
}

static void test_parts_names(void) {
    static const char* stems[] = {
        "log/session_2026-12-29_10-00-00",
        "log/session_2026-12-29_10-00-00_001",
        "log/session_noclock_4294967295"};
    for(int i = 0; i < 3; i++) {
        parts_reset(100);
        snprintf(s_file.path, sizeof(s_file.path), "%s.log", stems[i]);
        log_file_start(&s_file, 100);
        for(int k = 0; k < 10; k++) {
            record((size_t)k * 100, 100, 0);
            flush();
        }
        char a[80], b[80], c[80];
        snprintf(a, sizeof(a), "%s.log", stems[i]);
        snprintf(b, sizeof(b), "%s_p2.log", stems[i]);
        snprintf(c, sizeof(c), "%s_p10.log", stems[i]);
        check(
            "names: plain, _p2, _p10",
            s_disk.files == 10 && part_is(a, 0, 100) && part_is(b, 100, 100) &&
                part_is(c, 900, 100));
    }

    /* The longest name the logger can make fits. */
    parts_reset(100);
    snprintf(
        s_file.path,
        sizeof(s_file.path),
        "/ext/apps_data/wmbuster/log/session_2026-12-29_23-59-59_999.log");
    log_file_start(&s_file, 100);
    s_file.number = LOG_PART_MAX - 1;
    record(0, 100, 0);
    flush();
    record(100, 100, 0);
    flush();
    check(
        "the longest name is not cut",
        part_is("/ext/apps_data/wmbuster/log/session_2026-12-29_23-59-59_999_p999.log", 100, 100));

    parts_reset(100);
    disk_add("log/s_p2.log")->len = 7;
    disk_add("log/s_p3.log")->len = 7;
    disk_add("log/s_p4.log"); /* empty */
    record(0, 100, 0);
    record(100, 50, 0);
    flush();
    check(
        "taken names are passed over, an empty file is used",
        disk_find("log/s_p2.log")->len == 7 && disk_find("log/s_p3.log")->len == 7 &&
            part_is("log/s_p4.log", 100, 50) && s_disk.files == 4);

    /* Part 1 has the name the caller chose: it is appended to. */
    parts_reset(1000);
    record(0, 100, 0);
    flush();
    buf_on();
    log_file_start(&s_file, 1000);
    record(100, 100, 0);
    flush();
    check("part 1 is appended to", part_is("log/s.log", 0, 200));

    parts_reset(100);
    record(0, 100, 0);
    flush();
    s_file.number = LOG_PART_MAX - 1;
    disk_add("log/s_p999.log")->len = 7;
    record(100, 100, 0);
    flush();
    check(
        "no free number: nothing is appended to another file",
        disk_find("log/s_p999.log")->len == 7 && s_buf.len == 100 &&
            log_buf_problem(true, &s_buf) == LogProblemCard);
}

int main(void) {
    for(size_t i = 0; i < sizeof(s_src); i++)
        s_src[i] = (char)('0' + (i * 7 + i / 75) % 75);
    test_chunks();
    test_timer();
    test_errors();
    test_problem();
    test_parts_limit();
    test_parts_long();
    test_parts_errors();
    test_parts_no_memory();
    test_parts_off_on();
    test_parts_names();
    if(failures) {
        printf("%d test(s) failed\n", failures);
        return 1;
    }
    printf("all log buffer tests passed\n");
    return 0;
}
