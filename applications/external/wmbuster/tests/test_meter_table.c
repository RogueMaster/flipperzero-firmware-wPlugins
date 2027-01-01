/* Host tests for the meter table: insert, find, eviction, loading, clearing,
 * the telegrams of a row, and behaviour when the heap is short. The
 * module is included, so that its allocations can be counted. */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_live; /* blocks allocated and not freed; a row without
                         * telegrams is one block */
static int s_allocs; /* blocks allocated in total */
static size_t s_bytes; /* what the live blocks take from the Flipper's heap */

/* As the firmware's heap: 8 bytes per block on top, sizes in steps of 8. */
#define HEAP_COST(n) ((((n) + 7) & ~(size_t)7) + 8)

static void* counting_malloc(size_t n) {
    s_live++;
    s_allocs++;
    s_bytes += HEAP_COST(n);
    max_align_t* p = malloc(sizeof(max_align_t) + n);
    *(size_t*)p = n;
    memset(p + 1, 0xA5, n); /* the table must not rely on zeroed memory */
    return p + 1;
}

static void counting_free(void* p) {
    if(!p) return;
    max_align_t* block = (max_align_t*)p - 1;
    size_t n = *(size_t*)block;
    s_live--;
    s_bytes -= HEAP_COST(n);
    memset(p, 0x5A, n); /* a pointer kept to it reads garbage */
    free(block);
}

#define malloc counting_malloc
#define free   counting_free
#include "../src/protocol/wmbus_manuf.h"
#include "../src/app/meter_table.c"
#undef malloc
#undef free

static int failures = 0;

#define CHECK(cond)                                                \
    do {                                                           \
        if(!(cond)) {                                              \
            printf("FAIL %s:%d: %s\n", __func__, __LINE__, #cond); \
            failures++;                                            \
        }                                                          \
    } while(0)

#define M      0x1234
#define PLENTY ((size_t)1 << 20) /* spare memory for any row */

/* Insert meter `id` as heard at `tick`. */
static WmbusMeter*
    hear(MeterTable* t, const WmbusFavourites* pins, size_t spare, uint32_t id, uint32_t tick) {
    WmbusMeter* r = meter_table_insert(t, pins, spare, WmbusTypeAll, true, M, id);
    if(r) r->last_seen_tick = tick;
    return r;
}

static void fill(MeterTable* t, const WmbusFavourites* pins) {
    for(uint32_t id = 0; id < WMBUS_MAX_METERS; id++)
        hear(t, pins, PLENTY, id, 100 + id);
}

static void test_insert_and_find(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    CHECK(!meter_table_find(&t, M, 1));
    WmbusMeter* r = meter_table_insert(&t, &pins, PLENTY, WmbusTypeAll, true, M, 1);
    CHECK(r && r->manuf == M && r->id == 1);
    CHECK(r->telegram_count == 0 && !r->restored);
    CHECK(meter_table_find(&t, M, 1) == r);
    CHECK(!meter_table_find(&t, M + 1, 1));
    CHECK(!meter_table_find(&t, M, 2));
    CHECK(t.count == 1 && s_live == 1);
    meter_table_clear(&t);
    CHECK(t.count == 0 && s_live == 0);
}

static void test_full_table_eviction(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    wmbus_favourites_toggle(&pins, M, 0); /* the two oldest are pinned */
    wmbus_favourites_toggle(&pins, M, 1);
    fill(&t, &pins);
    CHECK(t.count == WMBUS_MAX_METERS && s_live == WMBUS_MAX_METERS);

    WmbusMeter* slot2 = t.rows[2];
    int allocs = s_allocs;
    CHECK(hear(&t, &pins, PLENTY, 1000, 1000) == slot2);
    CHECK(!meter_table_find(&t, M, 2));
    CHECK(hear(&t, &pins, PLENTY, 1001, 1001) == t.rows[3]);
    CHECK(meter_table_find(&t, M, 0) && meter_table_find(&t, M, 1));
    CHECK(t.count == WMBUS_MAX_METERS && s_allocs == allocs);

    /* All pinned: the pinned one heard longest ago goes. */
    wmbus_favourites_clear(&pins);
    for(size_t i = 0; i < t.count; i++)
        wmbus_favourites_toggle(&pins, M, t.rows[i]->id);
    CHECK(hear(&t, &pins, PLENTY, 2000, 2000) == t.rows[0]);
    CHECK(!meter_table_find(&t, M, 0) && meter_table_find(&t, M, 1));

    meter_table_clear(&t);
    CHECK(s_live == 0);
}

static void test_low_heap(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    int allocs = s_allocs;
    CHECK(!meter_table_insert(&t, &pins, 0, WmbusTypeAll, true, M, 1)); /* nothing to reuse */
    CHECK(t.count == 0 && s_allocs == allocs);

    wmbus_favourites_toggle(&pins, M, 1);
    hear(&t, &pins, PLENTY, 1, 10);
    hear(&t, &pins, PLENTY, 2, 20);
    hear(&t, &pins, PLENTY, 3, 30);
    CHECK(hear(&t, &pins, 0, 4, 40) == t.rows[1]);
    CHECK(!meter_table_find(&t, M, 2) && meter_table_find(&t, M, 1));
    CHECK(t.count == 3 && s_live == 3);

    /* The heap recovers: rows are allocated again. */
    hear(&t, &pins, PLENTY, 5, 50);
    CHECK(t.count == 4 && s_live == 4);
    meter_table_clear(&t);

    /* The only row is reused, pinned or not. */
    hear(&t, &pins, PLENTY, 1, 10);
    CHECK(hear(&t, &pins, 0, 2, 20) == t.rows[0]);
    CHECK(t.count == 1 && s_live == 1 && !meter_table_find(&t, M, 1));
    meter_table_clear(&t);
    CHECK(s_live == 0);
}

static void test_clear_and_refill(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    meter_table_clear(&t); /* empty */
    for(int round = 0; round < 3; round++) {
        fill(&t, &pins);
        CHECK(t.count == WMBUS_MAX_METERS && s_live == WMBUS_MAX_METERS);
        meter_table_clear(&t);
        CHECK(t.count == 0 && s_live == 0);
        CHECK(!meter_table_find(&t, M, 0) && !t.rows[0]);
    }
}

static void
    load(MeterTable* t, const WmbusFavourites* pins, size_t spare, uint32_t id, uint32_t rtc) {
    WmbusMeter m = {0};
    m.manuf = M;
    m.id = id;
    m.last_rtc = rtc;
    m.restored = true;
    meter_table_load(t, pins, spare, WmbusTypeAll, &m);
}

static void test_load_more_than_fit(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    for(uint32_t id = 0; id < WMBUS_MAX_METERS + 8; id++)
        load(&t, &pins, PLENTY, id, id);
    CHECK(t.count == WMBUS_MAX_METERS && s_live == WMBUS_MAX_METERS);
    /* The first rows of the file stay, in file order. */
    for(size_t i = 0; i < t.count; i++)
        CHECK(t.rows[i]->id == i && t.rows[i]->restored);
    load(&t, &pins, 0, 99, 999);
    CHECK(!meter_table_find(&t, M, 99));
    meter_table_clear(&t);
    CHECK(s_live == 0);
}

static void test_load_low_heap(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    load(&t, &pins, 0, 1, 100);
    CHECK(t.count == 0 && s_live == 0);

    wmbus_favourites_toggle(&pins, M, 5);
    load(&t, &pins, PLENTY, 1, 300);
    load(&t, &pins, PLENTY, 2, 100);
    load(&t, &pins, 0, 3, 50); /* older than all loaded: dropped */
    CHECK(!meter_table_find(&t, M, 3));
    load(&t, &pins, 0, 4, 200); /* newer than meter 2 */
    CHECK(meter_table_find(&t, M, 4) && !meter_table_find(&t, M, 2));
    load(&t, &pins, 0, 5, 1); /* pinned: replaces the oldest */
    CHECK(meter_table_find(&t, M, 5) && !meter_table_find(&t, M, 4));
    load(&t, &pins, 0, 6, 1000); /* never takes a pinned row first */
    CHECK(meter_table_find(&t, M, 5) && meter_table_find(&t, M, 6));
    CHECK(!meter_table_find(&t, M, 1));
    CHECK(t.count == 2 && s_live == 2);
    meter_table_clear(&t);
    CHECK(s_live == 0);
}

static void test_heap_limits(void) {
    /* Room for one more row, and only with a block for what comes later. */
    const size_t need = METER_TABLE_HEAP_RESERVE + METER_ROW_MAX;
    CHECK(meter_table_spare(need, METER_TABLE_BLOCK_RESERVE, 0) >= METER_ROW_MAX);
    CHECK(meter_table_spare(need - 1, METER_TABLE_BLOCK_RESERVE, 0) < METER_ROW_MAX);
    CHECK(meter_table_spare(need, METER_TABLE_BLOCK_RESERVE - 1, 0) == 0);
    CHECK(meter_table_spare(METER_TABLE_HEAP_RESERVE - 1, METER_TABLE_BLOCK_RESERVE, 0) == 0);
    CHECK(meter_table_spare(0, 0, 0) == 0);
}

static void test_held(void) {
    CHECK(meter_table_held(50000, 48056) == 1944);
    CHECK(meter_table_held(50000, 50000) == 0);
    CHECK(meter_table_held(50000, 50008) == 0); /* another thread freed more */
    CHECK(meter_table_held(50000, 30000) == METER_TABLE_HELD_MAX); /* or took some */

    /* What is held counts towards the reserve, not towards the largest block. */
    const size_t need = METER_TABLE_HEAP_RESERVE + METER_ROW_MAX;
    const size_t block = METER_TABLE_BLOCK_RESERVE;
    CHECK(meter_table_spare(need - 1900, block, 1900) == METER_ROW_MAX);
    CHECK(meter_table_spare(need - 1901, block, 1900) == METER_ROW_MAX - 1);
    CHECK(meter_table_spare(METER_TABLE_HEAP_RESERVE - 1901, block, 1900) == 0);
    CHECK(meter_table_spare(need, block - 1, METER_TABLE_HELD_MAX) == 0);
    CHECK(meter_table_spare(0, 0, METER_TABLE_HELD_MAX) == 0);
}

/* A telegram of `len` bytes; two with different `tag` differ in each byte. */
static const uint8_t* tg(uint8_t tag, size_t len) {
    static uint8_t f[600];
    for(size_t i = 0; i < len; i++)
        f[i] = (uint8_t)(i * 3 + tag);
    return f;
}

static bool holds(const WmbusMeter* r, MeterKind kind, uint8_t tag, size_t len) {
    const MeterFrame* f = &r->frames[kind];
    return f->len == len && (len == 0 || memcmp(f->data, tg(tag, len), len) == 0);
}

#define C MeterKindClear
#define E MeterKindEncrypted

static void set(WmbusMeter* r, MeterKind kind, size_t spare, uint8_t tag, size_t len) {
    meter_table_set_frame(r, kind, spare, tg(tag, len), len);
}

static void test_data_takes_its_length(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    WmbusMeter* r = hear(&t, &pins, PLENTY, 1, 1);
    CHECK(s_live == 1 && holds(r, C, 0, 0) && holds(r, E, 0, 0));

    set(r, C, PLENTY, 1, 34);
    CHECK(s_live == 2 && holds(r, C, 1, 34) && holds(r, E, 0, 0));
    CHECK(s_bytes == HEAP_COST(sizeof(WmbusMeter)) + HEAP_COST(40));

    /* Shorter, then as long again: the block stays where it is. */
    int allocs = s_allocs;
    set(r, C, PLENTY, 2, 12);
    CHECK(holds(r, C, 2, 12));
    set(r, C, PLENTY, 3, 34);
    CHECK(s_allocs == allocs && holds(r, C, 3, 34));

    /* The kinds do not touch each other. */
    set(r, E, PLENTY, 4, 100);
    CHECK(s_live == 3 && holds(r, C, 3, 34) && holds(r, E, 4, 100));
    set(r, C, PLENTY, 5, 50);
    CHECK(s_live == 3 && holds(r, C, 5, 50) && holds(r, E, 4, 100));
    CHECK(meter_table_find(&t, M, 1) == r);
    meter_table_clear(&t);
    CHECK(s_live == 0 && s_bytes == 0);

    /* The longest first telegram: never more than METER_ROW_MAX for a row. */
    r = hear(&t, &pins, PLENTY, 1, 1);
    set(r, E, PLENTY, 6, WMBUS_FRAME_MAX);
    CHECK(holds(r, E, 6, WMBUS_FRAME_MAX) && s_bytes <= METER_ROW_MAX + 8);
    meter_table_clear(&t);
    CHECK(s_live == 0 && s_bytes == 0);
}

/* A telegram is kept whole or not at all. */
static void test_data_without_memory(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    WmbusMeter* r = hear(&t, &pins, PLENTY, 1, 1);
    set(r, C, 0, 1, 10);
    CHECK(s_live == 1 && holds(r, C, 0, 0));

    set(r, C, PLENTY, 1, 34); /* 40 bytes */
    int allocs = s_allocs;
    set(r, C, 0, 2, 40);
    CHECK(holds(r, C, 2, 40));
    /* The one before is not the latest any more: it goes too. */
    set(r, C, 0, 3, 41);
    CHECK(holds(r, C, 0, 0) && s_allocs == allocs);
    set(r, C, 0, 4, 20);
    CHECK(holds(r, C, 4, 20) && s_allocs == allocs);
    /* 48 bytes and the block header are needed: one byte short of that. */
    set(r, C, 55, 5, 48);
    CHECK(s_allocs == allocs && holds(r, C, 0, 0));
    set(r, C, 56, 5, 48);
    CHECK(s_allocs == allocs + 1 && holds(r, C, 5, 48));
    meter_table_clear(&t);
    CHECK(s_live == 0);
}

/* Eviction: the row stays where it is and shows nothing of the old meter. */
static void test_data_eviction(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    fill(&t, &pins);
    for(size_t i = 0; i < t.count; i++) {
        set(t.rows[i], C, PLENTY, 1, 200);
        set(t.rows[i], E, PLENTY, 2, 100);
    }
    CHECK(s_live == 3 * WMBUS_MAX_METERS);

    WmbusMeter* slot = t.rows[0];
    CHECK(hear(&t, &pins, PLENTY, 1000, 1000) == slot);
    CHECK(holds(slot, C, 0, 0) && holds(slot, E, 0, 0));
    CHECK(s_live == 3 * WMBUS_MAX_METERS - 2); /* given back */
    set(slot, C, PLENTY, 3, 14);
    CHECK(holds(slot, C, 3, 14) && slot->frames[C].cap == 16);

    /* Heap short: the blocks are the only ones to be had, so they are kept. */
    slot = t.rows[1];
    int allocs = s_allocs, live = s_live;
    CHECK(hear(&t, &pins, 0, 1001, 1001) == slot);
    CHECK(holds(slot, C, 0, 0) && holds(slot, E, 0, 0) && s_live == live);
    set(slot, C, 0, 4, 200);
    CHECK(holds(slot, C, 4, 200) && s_allocs == allocs);
    meter_table_clear(&t);
    CHECK(s_live == 0 && s_bytes == 0);
}

/* The export uses a copy after the lock is released, while the worker
 * rewrites, evicts or frees the row. */
static void test_copy_is_independent(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    WmbusMeter* r = hear(&t, &pins, PLENTY, 1, 1);
    r->telegram_count = 5;
    set(r, C, PLENTY, 1, 30);
    static WmbusMeterCopy a, b;
    memset(&a, 0xEE, sizeof(a)); /* on the stack: anything */
    wmbus_meter_copy_init(&a);
    wmbus_meter_assign(&a.m, r);
    CHECK(a.m.frames[C].data == a.data[C] && a.m.frames[E].data == a.data[E]);

    set(r, C, PLENTY, 2, 256); /* moves the block */
    CHECK(a.m.id == 1 && a.m.telegram_count == 5 && holds(&a.m, C, 1, 30));
    wmbus_meter_copy_init(&b);
    wmbus_meter_assign(&b.m, r);
    hear(&t, &pins, 0, 2, 2);
    wmbus_meter_assign(&a.m, r); /* over the longer one: nothing of it stays */
    meter_table_clear(&t);
    CHECK(b.m.id == 1 && holds(&b.m, C, 2, 256) && holds(&b.m, E, 0, 0));
    CHECK(a.m.id == 2 && holds(&a.m, C, 0, 0) && a.m.frames[C].cap == WMBUS_FRAME_MAX);
}

/* A loaded row is never cut: what does not fit stays in the file. */
static void test_load_data(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    WmbusMeterCopy m;
    wmbus_meter_copy_init(&m);
    m.m.manuf = M;
    m.m.id = 1;
    m.m.last_rtc = 100;
    set(&m.m, C, 0, 1, 40);
    set(&m.m, E, 0, 2, 30); /* 32 bytes */
    meter_table_load(&t, &pins, METER_ROW_MAX, WmbusTypeAll, &m.m);
    CHECK(t.count == 1 && holds(t.rows[0], C, 1, 40) && holds(t.rows[0], E, 2, 30));
    CHECK(t.rows[0]->frames[C].data != m.data[C] && s_live == 3);
    CHECK(s_bytes == HEAP_COST(sizeof(WmbusMeter)) + HEAP_COST(40) + HEAP_COST(32));

    /* Heard later, but longer than a block, and no memory for another. */
    m.m.id = 2;
    m.m.last_rtc = 200;
    set(&m.m, E, 0, 3, 50);
    meter_table_load(&t, &pins, 0, WmbusTypeAll, &m.m);
    CHECK(t.count == 1 && t.rows[0]->id == 1 && holds(t.rows[0], E, 2, 30));
    /* With memory for its data only, or short enough, it takes the row. */
    meter_table_load(&t, &pins, METER_ROW_MAX - 1, WmbusTypeAll, &m.m);
    CHECK(t.count == 1 && t.rows[0]->id == 2);
    CHECK(holds(t.rows[0], C, 1, 40) && holds(t.rows[0], E, 3, 50));
    m.m.id = 3;
    m.m.last_rtc = 300;
    set(&m.m, C, 0, 4, 1);
    set(&m.m, E, 0, 0, 0);
    meter_table_load(&t, &pins, 0, WmbusTypeAll, &m.m);
    CHECK(t.count == 1 && t.rows[0]->id == 3);
    CHECK(holds(t.rows[0], C, 4, 1) && holds(t.rows[0], E, 0, 0));
    meter_table_clear(&t);
    CHECK(s_live == 0);

    /* Two long telegrams take more than METER_ROW_MAX. */
    set(&m.m, C, 0, 5, 256);
    set(&m.m, E, 0, 6, 256);
    const size_t need = HEAP_COST(sizeof(WmbusMeter)) + 2 * HEAP_COST(256);
    meter_table_load(&t, &pins, need - 9, WmbusTypeAll, &m.m);
    CHECK(t.count == 0 && s_live == 0);
    meter_table_load(&t, &pins, need, WmbusTypeAll, &m.m);
    CHECK(t.count == 1 && s_bytes == need);
    CHECK(holds(t.rows[0], C, 5, 256) && holds(t.rows[0], E, 6, 256));
    meter_table_clear(&t);
    CHECK(s_live == 0);
}

/* Any mix of telegrams on a small heap: the reserve is never touched, and a
 * meter that got a row by allocation gets its first telegram. */
static void test_heap_budget(void) {
    WmbusFavourites pins = {0};
    uint32_t rnd = 12345;
    for(size_t budget = 0; budget < 16000; budget += 333) {
        MeterTable t = {0};
        for(uint32_t step = 0; step < 2000; step++) {
            rnd = rnd * 1103515245u + 12345u;
            uint32_t id = (rnd >> 16) % 48, len = 1 + (rnd >> 8) % 256;
            MeterKind kind = (rnd >> 20) % 3 ? C : E;
            size_t before = t.count;
            WmbusMeter* r = meter_table_find(&t, M, id);
            if(!r) r = hear(&t, &pins, budget - s_bytes, id, step);
            CHECK(s_bytes <= budget);
            if(!r) continue;
            r->last_seen_tick = step;
            set(r, kind, budget - s_bytes, (uint8_t)step, len);
            CHECK(s_bytes <= budget);
            CHECK(r->id == id && meter_table_find(&t, M, id) == r);
            if(t.count > before)
                CHECK(holds(r, kind, (uint8_t)step, len));
            else
                CHECK(holds(r, kind, (uint8_t)step, len) || holds(r, kind, 0, 0));
        }
        meter_table_clear(&t);
        CHECK(s_live == 0 && s_bytes == 0);
    }
}

/* Load 32 rows from a heap with `heap` bytes free, `held` of them taken by
 * the buffers meanwhile and `counted` of those known to the table. Returns
 * the rows; *low is the least that was free, *left what is free after. */
static size_t load_all(size_t heap, size_t held, size_t counted, size_t* low, size_t* left) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    WmbusMeterCopy m;
    *low = heap - held;
    for(uint32_t id = 0; id < WMBUS_MAX_METERS; id++) {
        wmbus_meter_copy_init(&m);
        m.m.manuf = M;
        m.m.id = id;
        m.m.last_rtc = 1000 + (id * 7) % 32; /* some rank above loaded ones */
        set(&m.m, C, 0, 1, 80 + (id * 37) % 140);
        if(id % 4 == 0) set(&m.m, E, 0, 2, 60 + id);
        size_t now = heap - held - s_bytes;
        meter_table_load(&t, &pins, meter_table_spare(now, now, counted), WmbusTypeAll, &m.m);
        CHECK(s_bytes <= heap - held);
        if(heap - held - s_bytes < *low) *low = heap - held - s_bytes;
    }
    size_t rows = t.count;
    *left = heap - s_bytes;
    meter_table_clear(&t);
    CHECK(s_live == 0 && s_bytes == 0);
    return rows;
}

/* The buffers cost no rows, and neither the reserve after the load nor what
 * is really free during it is given up for that. */
static void test_load_beside_buffers(void) {
    const size_t held = METER_TABLE_HELD_MAX - 104;
    size_t low, left, gained = 0;
    for(size_t heap = 4096; heap < 24000; heap += 40) {
        size_t alone = load_all(heap, 0, 0, &low, &left);
        size_t uncounted = load_all(heap, held, 0, &low, &left);
        size_t rows = load_all(heap, held, held, &low, &left);
        CHECK(rows == alone && rows >= uncounted);
        if(rows) CHECK(left >= METER_TABLE_HEAP_RESERVE);
        if(rows) CHECK(low >= METER_TABLE_HEAP_RESERVE - METER_TABLE_HELD_MAX);
        if(rows - uncounted > gained) gained = rows - uncounted;
    }
    CHECK(gained >= 5);
}

/* ---- Type filter ---- */

#define WATER 0x07
#define HEAT  0x04

/* A telegram of meter `id` of type `medium` while Water is chosen. */
static WmbusMeter* hear_type(
    MeterTable* t,
    const WmbusFavourites* pins,
    size_t spare,
    uint8_t medium,
    uint32_t id,
    uint32_t tick) {
    WmbusMeter* r = meter_table_insert(
        t, pins, spare, WmbusTypeWater, meter_type_of(M, 1, medium) == WmbusTypeWater, M, id);
    if(!r) return NULL;
    r->version = 1;
    r->medium = medium;
    r->last_seen_tick = tick;
    return r;
}

static void test_type_groups(void) {
    static const struct {
        uint8_t medium;
        WmbusTypeFilter type;
    } k[] = {
        {0x06, WmbusTypeWater},       {0x07, WmbusTypeWater}, {0x15, WmbusTypeWater},
        {0x16, WmbusTypeWater},       {0x17, WmbusTypeWater}, {0x62, WmbusTypeWater},
        {0x72, WmbusTypeWater},       {0x04, WmbusTypeHeat},  {0x05, WmbusTypeHeat},
        {0x0A, WmbusTypeHeat},        {0x0B, WmbusTypeHeat},  {0x0C, WmbusTypeHeat},
        {0x0D, WmbusTypeHeat},        {0x43, WmbusTypeHeat},  {0xC3, WmbusTypeHeat},
        {0x08, WmbusTypeHca},         {0x80, WmbusTypeHca},   {0x02, WmbusTypeElectricity},
        {0x20, WmbusTypeElectricity}, {0x03, WmbusTypeGas},   {0x00, WmbusTypeOther},
        {0x0F, WmbusTypeOther},       {0x1A, WmbusTypeOther}, {0x1C, WmbusTypeOther},
        {0x28, WmbusTypeOther},       {0x37, WmbusTypeOther}, {0xFF, WmbusTypeOther},
    };
    for(size_t i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        CHECK(meter_type_of(M, 1, k[i].medium) == k[i].type);
        WmbusMeter m = {.manuf = M, .version = 1, .medium = k[i].medium};
        for(int f = 0; f < WmbusType_Count; f++)
            CHECK(
                meter_type_shows((WmbusTypeFilter)f, &m) ==
                (f == WmbusTypeAll || f == (int)k[i].type));
    }
    /* Water meters that send another type. */
    uint16_t apt = 0;
    CHECK(wmbus_manuf_encode("APT", &apt));
    CHECK(meter_type_of(apt, 0x03, 0x03) == WmbusTypeWater);
    /* wmbusmeters: emerlin868, qheatv2, iometer, xeeny send 0x37. */
    static const struct {
        const char* code;
        uint8_t version;
        WmbusTypeFilter type;
    } k37[] = {
        {"ELR", 0x11, WmbusTypeWater},
        {"ELR", 0x12, WmbusTypeWater},
        {"QDS", 0x33, WmbusTypeWater},
        {"QDS", 0x47, WmbusTypeHeat},
        {"QDS", 0x3E, WmbusTypeHeat},
        {"QDS", 0x48, WmbusTypeHeat},
        {"IOM", 0x01, WmbusTypeElectricity},
        {"XEE", 0x02, WmbusTypeElectricity},
        {"ELR", 0x13, WmbusTypeOther},
    };
    for(size_t i = 0; i < sizeof(k37) / sizeof(k37[0]); i++) {
        uint16_t mf = 0;
        CHECK(wmbus_manuf_encode(k37[i].code, &mf));
        CHECK(meter_type_of(mf, k37[i].version, 0x37) == k37[i].type);
    }
    /* A radio module counts as the meter it names. */
    WmbusMeter m = {.manuf = M, .version = 1, .medium = 0x37, .inner_medium = HEAT};
    CHECK(meter_type_shows(WmbusTypeHeat, &m) && !meter_type_shows(WmbusTypeOther, &m));
}

static void test_type_eviction(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    wmbus_favourites_toggle(&pins, M, 0); /* heat, pinned, the oldest */
    /* Free rows take any type. Then: water 1..29, heat 30 and 31. */
    for(uint32_t id = 0; id < WMBUS_MAX_METERS; id++)
        CHECK(hear_type(&t, &pins, PLENTY, id == 0 || id >= 30 ? HEAT : WATER, id, 100 + id));

    /* Heat takes the place of heat, not of the older water. */
    CHECK(hear_type(&t, &pins, PLENTY, HEAT, 100, 1000));
    CHECK(!meter_table_find(&t, M, 30) && meter_table_find(&t, M, 1));
    /* So does water, as long as there is some. */
    CHECK(hear_type(&t, &pins, PLENTY, WATER, 101, 1001));
    CHECK(!meter_table_find(&t, M, 31));
    CHECK(hear_type(&t, &pins, 0, WATER, 102, 1002)); /* short heap: the same */
    CHECK(!meter_table_find(&t, M, 100) && meter_table_find(&t, M, 1));

    /* Only water and the pin are left: heat gets no row, and nothing changes. */
    CHECK(!hear_type(&t, &pins, PLENTY, HEAT, 103, 1003));
    CHECK(!hear_type(&t, &pins, 0, HEAT, 103, 1003));
    CHECK(t.count == WMBUS_MAX_METERS && meter_table_find(&t, M, 0) && meter_table_find(&t, M, 1));
    /* Water takes that of the oldest water. */
    CHECK(hear_type(&t, &pins, PLENTY, WATER, 104, 1004));
    CHECK(!meter_table_find(&t, M, 1) && meter_table_find(&t, M, 0));
    /* A pinned meter gets a row whatever its type. */
    wmbus_favourites_toggle(&pins, M, 105);
    CHECK(hear_type(&t, &pins, PLENTY, HEAT, 105, 1005));
    CHECK(!meter_table_find(&t, M, 2) && meter_table_find(&t, M, 0));
    meter_table_clear(&t);
    CHECK(s_live == 0);
}

static void load_type(
    MeterTable* t,
    const WmbusFavourites* pins,
    size_t spare,
    uint8_t medium,
    uint32_t id,
    uint32_t rtc) {
    WmbusMeter m = {.manuf = M, .id = id, .version = 1, .medium = medium, .last_rtc = rtc};
    meter_table_load(t, pins, spare, WmbusTypeWater, &m);
}

static void test_type_load_low_heap(void) {
    MeterTable t = {0};
    WmbusFavourites pins = {0};
    load_type(&t, &pins, PLENTY, WATER, 1, 100);
    load_type(&t, &pins, PLENTY, HEAT, 2, 300);
    load_type(&t, &pins, 0, HEAT, 3, 200); /* older than the other heat */
    CHECK(!meter_table_find(&t, M, 3));
    load_type(&t, &pins, 0, WATER, 4, 50); /* older, but shown */
    CHECK(meter_table_find(&t, M, 4) && !meter_table_find(&t, M, 2));
    load_type(&t, &pins, 0, HEAT, 5, 900);
    CHECK(!meter_table_find(&t, M, 5) && meter_table_find(&t, M, 1));
    meter_table_clear(&t);
    CHECK(s_live == 0);
}

int main(void) {
    test_insert_and_find();
    test_full_table_eviction();
    test_low_heap();
    test_clear_and_refill();
    test_load_more_than_fit();
    test_load_low_heap();
    test_heap_limits();
    test_held();
    test_data_takes_its_length();
    test_data_without_memory();
    test_data_eviction();
    test_copy_is_independent();
    test_load_data();
    test_heap_budget();
    test_load_beside_buffers();
    test_type_groups();
    test_type_eviction();
    test_type_load_low_heap();
    if(failures) {
        printf("meter_table: %d failures\n", failures);
        return 1;
    }
    printf("meter_table: all tests passed\n");
    return 0;
}
