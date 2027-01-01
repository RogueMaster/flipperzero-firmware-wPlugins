/* Host tests for replacing meters.csv (src/app/meters_swap.c): the card
 * disappears, or refuses, at every single step of a save, and the next
 * launch must find one complete list. The card is in memory and renames as
 * the firmware does: remove the target, copy, remove the source. */

#include "../src/app/meters_merge.h"
#include "../src/app/meters_swap.h"

#include <setjmp.h>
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

/* ---- The card ---- */

#define FILE_CAP 8192

typedef struct {
    const char* name;
    bool exists;
    bool writing; /* open for writing: a crash damages it */
    size_t len;
    char data[FILE_CAP];
} Disk;

static Disk s_disk[3] = {{.name = "csv"}, {.name = "tmp"}, {.name = "ok"}};
#define CSV (&s_disk[0])
#define TMP (&s_disk[1])
#define OK  (&s_disk[2])
static const MetersSwapPaths k_paths = {.csv = "csv", .tmp = "tmp", .ok = "ok"};

struct File {
    Disk* d;
    size_t pos;
};

/* What a file that was open for writing holds after a crash. */
typedef enum {
    DamageCut, /* what had been written */
    DamageEmpty, /* nothing: the directory entry was not updated */
    DamageZeroes, /* its size, but the data never got there */
    Damage_Count,
} Damage;

static int s_steps_left = -1; /* before the crash or the errors; -1 = never */
static bool s_errors; /* errors from then on, no crash */
static bool s_no_rename; /* renames fail, all else works */
static Damage s_damage;
static jmp_buf s_crash;

/* One change on the card. False: it is refused. */
static bool step(void) {
    if(s_steps_left < 0) return true;
    if(s_steps_left > 0) {
        s_steps_left--;
        return true;
    }
    if(s_errors) return false;
    for(size_t i = 0; i < 3; i++) {
        Disk* d = &s_disk[i];
        if(d->writing && s_damage == DamageEmpty) d->len = 0;
        if(d->writing && s_damage == DamageZeroes) memset(d->data, 0, d->len);
        d->writing = false;
    }
    longjmp(s_crash, 1);
}

static Disk* disk(const char* path) {
    for(size_t i = 0; i < 3; i++)
        if(!strcmp(s_disk[i].name, path)) return &s_disk[i];
    abort();
}

File* storage_file_alloc(Storage* storage) {
    (void)storage;
    return calloc(1, sizeof(File));
}

void storage_file_free(File* f) {
    free(f);
}

bool storage_file_open(File* f, const char* path, FS_AccessMode access, FS_OpenMode mode) {
    Disk* d = disk(path);
    if(access == FSAM_WRITE) {
        CHECK(mode == FSOM_CREATE_ALWAYS);
        if(!step()) return false;
        d->exists = d->writing = true;
        d->len = 0;
    } else if(!d->exists) {
        return false;
    }
    f->d = d;
    f->pos = 0;
    return true;
}

bool storage_file_close(File* f) {
    if(!f->d) return false; /* it was not open */
    bool ok = !f->d->writing || step();
    f->d->writing = false;
    f->d = NULL;
    return ok;
}

size_t storage_file_read(File* f, void* buf, size_t n) {
    if(!f->d) return 0;
    if(n > f->d->len - f->pos) n = f->d->len - f->pos;
    memcpy(buf, f->d->data + f->pos, n);
    f->pos += n;
    return n;
}

static size_t put(Disk* d, const void* buf, size_t n) {
    size_t half = n / 2; /* a write can stop in the middle of a line */
    if(d->len + n > FILE_CAP) abort();
    memcpy(d->data + d->len, buf, half);
    d->len += half;
    if(!step()) return half;
    memcpy(d->data + d->len, (const char*)buf + half, n - half);
    d->len += n - half;
    return n;
}

size_t storage_file_write(File* f, const void* buf, size_t n) {
    return put(f->d, buf, n);
}

uint64_t storage_file_size(File* f) {
    return f->d->len;
}

FS_Error storage_common_remove(Storage* storage, const char* path) {
    (void)storage;
    Disk* d = disk(path);
    if(!d->exists) return FSE_NOT_EXIST;
    if(!step()) return FSE_INTERNAL;
    d->exists = false;
    return FSE_OK;
}

FS_Error storage_common_rename(Storage* storage, const char* old_path, const char* new_path) {
    Disk *from = disk(old_path), *to = disk(new_path);
    if(!from->exists) return FSE_NOT_EXIST;
    if(s_no_rename) return FSE_INTERNAL;
    FS_Error e = storage_common_remove(storage, new_path);
    if(e != FSE_OK && e != FSE_NOT_EXIST) return e;
    if(!step()) return FSE_INTERNAL;
    to->exists = to->writing = true;
    to->len = 0;
    for(size_t i = 0; i < from->len; i += 100) {
        size_t n = from->len - i < 100 ? from->len - i : 100;
        if(put(to, from->data + i, n) != n) {
            to->writing = false;
            return FSE_INTERNAL;
        }
    }
    bool ok = step();
    to->writing = false;
    return ok ? storage_common_remove(storage, old_path) : FSE_INTERNAL;
}

/* ---- Lists ---- */

static MeterTable s_table;
static const WmbusFavourites k_pins = {0};

/* Meters 0..n-1, each with `packets`. */
static void fill_table(uint32_t n, uint32_t packets) {
    meter_table_clear(&s_table);
    for(uint32_t id = 0; id < n; id++) {
        WmbusMeter* r =
            meter_table_insert(&s_table, &k_pins, 1 << 20, WmbusTypeAll, true, 0x0443, id);
        r->telegram_count = packets;
        uint8_t frame[30] = {29, 0x44, 0x43, 0x04, (uint8_t)id};
        meter_table_set_frame(r, MeterKindClear, 1 << 20, frame, sizeof(frame));
    }
}

typedef struct {
    char* buf;
    size_t len;
} Text;

static bool text_write(void* ctx, const void* buf, size_t n) {
    Text* t = ctx;
    memcpy(t->buf + t->len, buf, n);
    t->len += n;
    return true;
}

/* The whole file for the table as it is now. */
static size_t table_text(char* buf) {
    Text t = {.buf = buf};
    CHECK(wmbus_meters_merge(NULL, &s_table, &k_pins, text_write, &t));
    return t.len;
}

static bool is(const Disk* d, const char* text, size_t len) {
    return d->exists && d->len == len && memcmp(d->data, text, len) == 0;
}

static void set(Disk* d, const char* text, size_t len) {
    d->exists = true;
    d->writing = false;
    d->len = len;
    memcpy(d->data, text, len);
}

static void format_card(void) {
    for(size_t i = 0; i < 3; i++)
        s_disk[i].exists = s_disk[i].writing = false;
    s_steps_left = -1;
    s_errors = s_no_rename = false;
}

/* As wmbus_meters_save does, for a table that holds every meter. */
static bool save(void) {
    MetersSwap s;
    if(!meters_swap_begin(&s, NULL, &k_paths)) return false;
    return meters_swap_end(&s, wmbus_meters_merge(NULL, &s_table, &k_pins, meters_swap_write, &s));
}

static const Disk* settle(void) {
    return disk(meters_swap_settle(NULL, &k_paths));
}

static char s_a[FILE_CAP], s_b[FILE_CAP];
static size_t s_a_len, s_b_len;

/* ---- Tests ---- */

static void test_plain_save(void) {
    format_card();
    CHECK(settle() == CSV && !CSV->exists); /* first launch */
    CHECK(save());
    CHECK(is(CSV, s_b, s_b_len) && !TMP->exists && !OK->exists);
    set(CSV, s_a, s_a_len);
    CHECK(save()); /* over an old one */
    CHECK(settle() == CSV && is(CSV, s_b, s_b_len) && !TMP->exists && !OK->exists);
}

/* The save crashes at step k, for every k; then the launch after it crashes
 * at step j, for every j. */
static void test_crash_everywhere(bool have_old, Damage damage) {
    int cut_csv = 0, cut_tmp = 0;
    bool saved = false;
    for(volatile int k = 0; !saved; k++) {
        bool settled = false;
        for(volatile int j = 0; !settled; j++) {
            format_card();
            if(have_old) set(CSV, s_a, s_a_len);
            s_damage = damage;
            s_steps_left = k;
            if(setjmp(s_crash) == 0) {
                CHECK(save());
                saved = true;
            }
            bool csv_whole = !CSV->exists ? !have_old :
                                            is(CSV, s_a, s_a_len) || is(CSV, s_b, s_b_len);
            if(j == 0 && !csv_whole) cut_csv++;
            if(j == 0 && TMP->exists && !is(TMP, s_b, s_b_len)) cut_tmp++;

            s_steps_left = j;
            if(setjmp(s_crash) == 0) {
                settle();
                settled = true;
            }
            s_steps_left = -1;
            const Disk* list = settle();
            CHECK(list == CSV);
            CHECK(is(list, s_b, s_b_len) || (have_old ? is(list, s_a, s_a_len) : !list->exists));
            if(!csv_whole) CHECK(is(list, s_b, s_b_len));
            if(saved) CHECK(is(list, s_b, s_b_len));

            /* What the crash left does not get in the way. */
            CHECK(save());
            CHECK(settle() == CSV && is(CSV, s_b, s_b_len) && !TMP->exists && !OK->exists);
        }
    }
    /* Both kinds of crash did happen. */
    CHECK(cut_csv > 5 && cut_tmp > 5);
}

/* The card refuses every change from step k on, then works again. */
static void test_errors_everywhere(void) {
    bool saved = false;
    for(int k = 0; !saved; k++) {
        format_card();
        set(CSV, s_a, s_a_len);
        s_errors = true;
        s_steps_left = k;
        saved = save();
        /* While it refuses, the list is still there to be read... */
        const Disk* list = settle();
        CHECK(is(list, s_a, s_a_len) || is(list, s_b, s_b_len));
        if(saved) CHECK(is(list, s_b, s_b_len));
        /* ...and a second save does not write over the only complete one. */
        bool again = save();
        list = settle();
        CHECK(is(list, s_a, s_a_len) || is(list, s_b, s_b_len));
        CHECK(!again || is(list, s_b, s_b_len));
        s_steps_left = -1;
        list = settle();
        CHECK(list == CSV && (is(list, s_a, s_a_len) || is(list, s_b, s_b_len)));
        CHECK(save() && is(CSV, s_b, s_b_len) && !TMP->exists && !OK->exists);
    }
}

/* The list can't be moved out of .tmp: it is read there, and a save does not
 * write over it. */
static void test_move_refused(void) {
    format_card();
    s_no_rename = true;
    CHECK(!save());
    set(CSV, s_a, s_a_len / 2); /* cut short by an earlier try */
    CHECK(settle() == TMP && is(TMP, s_b, s_b_len));
    fill_table(5, 7);
    CHECK(!save());
    CHECK(settle() == TMP && is(TMP, s_b, s_b_len));
    s_no_rename = false;
    CHECK(settle() == CSV && is(CSV, s_b, s_b_len) && !TMP->exists && !OK->exists);
    CHECK(save() && is(CSV, s_a, s_a_len));
    fill_table(8, 9);
}

/* A merge that fails (a row of the old file can't be read) keeps it. */
static void test_dropped_save(void) {
    format_card();
    set(CSV, s_a, s_a_len);
    MetersSwap s;
    CHECK(meters_swap_begin(&s, NULL, &k_paths));
    CHECK(meters_swap_write(&s, "# half", 6));
    CHECK(!meters_swap_end(&s, false));
    CHECK(settle() == CSV && is(CSV, s_a, s_a_len) && !TMP->exists && !OK->exists);
}

/* A .tmp is believed only with an .ok that matches it. */
static void test_unvouched_tmp(void) {
    /* What a finished save of list B puts into .ok: size and CRC. */
    MetersSwap w;
    format_card();
    CHECK(meters_swap_begin(&w, NULL, &k_paths) && meters_swap_write(&w, s_b, s_b_len));
    struct {
        uint32_t size, crc;
    } stamp = {w.size, w.crc};
    meters_swap_end(&w, false);

    /* No .ok: nobody finished writing it. */
    format_card();
    set(TMP, s_b, s_b_len);
    CHECK(settle() == CSV && !CSV->exists);
    set(CSV, s_a, s_a_len);
    CHECK(settle() == CSV && is(CSV, s_a, s_a_len));
    /* No .tmp; cut short; one bit wrong; .ok cut short or all zeroes. */
    format_card();
    set(CSV, s_a, s_a_len);
    set(OK, (char*)&stamp, sizeof(stamp));
    CHECK(settle() == CSV && is(CSV, s_a, s_a_len));
    for(size_t len = 0; len < s_b_len; len += 7) {
        set(TMP, s_b, len);
        CHECK(settle() == CSV && is(CSV, s_a, s_a_len));
    }
    set(TMP, s_b, s_b_len);
    TMP->data[s_b_len / 2] ^= 1;
    CHECK(settle() == CSV && is(CSV, s_a, s_a_len));
    set(OK, (char*)&stamp, 4);
    set(TMP, s_b, s_b_len);
    CHECK(settle() == CSV && is(CSV, s_a, s_a_len));
    set(OK, "\0\0\0\0\0\0\0\0", 8);
    set(TMP, "", 0);
    CHECK(settle() == CSV && is(CSV, s_a, s_a_len));
    /* And the one that does match. */
    set(OK, (char*)&stamp, sizeof(stamp));
    set(TMP, s_b, s_b_len);
    CHECK(settle() == CSV && is(CSV, s_b, s_b_len) && !TMP->exists && !OK->exists);
}

/* Clear meters: a crash may keep the list, never bring back another one. */
static void test_clear(void) {
    bool cleared = false;
    for(volatile int k = 0; !cleared; k++) {
        format_card();
        CHECK(save());
        set(TMP, s_a, s_a_len); /* left by an earlier crash */
        set(OK, "12345678", 8);
        s_steps_left = k;
        if(setjmp(s_crash) == 0) {
            CHECK(meters_swap_clear(NULL, &k_paths));
            cleared = true;
        }
        s_steps_left = -1;
        CHECK(settle() == CSV && (!CSV->exists || is(CSV, s_b, s_b_len)));
        if(cleared) CHECK(!CSV->exists && !TMP->exists && !OK->exists);
    }
    CHECK(meters_swap_clear(NULL, &k_paths)); /* nothing there */
}

int main(void) {
    fill_table(5, 7);
    s_a_len = table_text(s_a);
    fill_table(8, 9);
    s_b_len = table_text(s_b);

    test_plain_save();
    for(int d = 0; d < Damage_Count; d++) {
        test_crash_everywhere(true, (Damage)d);
        test_crash_everywhere(false, (Damage)d);
    }
    test_errors_everywhere();
    test_move_refused();
    test_dropped_save();
    test_unvouched_tmp();
    test_clear();
    meter_table_clear(&s_table);
    if(failures) {
        printf("meters_swap: %d failures\n", failures);
        return 1;
    }
    printf("meters_swap: all tests passed\n");
    return 0;
}
