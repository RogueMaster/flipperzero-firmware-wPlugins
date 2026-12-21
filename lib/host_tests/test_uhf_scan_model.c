#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE 1
#endif

/* Compares the scan store with a plain reference model. Each workload is run once to the end,
   then again with the card cut off at every change in turn. After a cut, recovery must give
   exactly the sightings up to the last committed flush, or up to the flush that was in
   flight: never fewer, never a blend. The cut model keeps every change made before the cut
   and none after it; it does not tear a write in half. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "uhf_scan_file.h"

typedef struct {
    uint8_t epc[SEADER_UHF_SCAN_EPC_MAX];
    uint8_t epc_len;
    int8_t rssi;
} Sighting;

typedef struct {
    uint8_t epc[SEADER_UHF_SCAN_EPC_MAX];
    uint8_t epc_len;
    uint32_t count;
    int8_t last, min, max;
} ModelTag;

#define MODEL_SLOTS 16384u
static ModelTag model[MODEL_SLOTS];
static uint32_t model_tags;
static uint64_t model_reads;

static uint32_t next_random(uint32_t* state) {
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

static ModelTag* model_slot(const uint8_t* epc, uint8_t len) {
    uint32_t hash = 2166136261u;
    for(uint8_t i = 0; i < len; i++)
        hash = (hash ^ epc[i]) * 16777619u;
    for(uint32_t probe = hash % MODEL_SLOTS;; probe = (probe + 1u) % MODEL_SLOTS) {
        ModelTag* tag = &model[probe];
        if(!tag->count || (tag->epc_len == len && memcmp(tag->epc, epc, len) == 0)) return tag;
    }
}

static void model_build(const Sighting* sightings, size_t count) {
    memset(model, 0, sizeof(model));
    model_tags = 0;
    model_reads = count;
    for(size_t i = 0; i < count; i++) {
        ModelTag* tag = model_slot(sightings[i].epc, sightings[i].epc_len);
        if(!tag->count) {
            memcpy(tag->epc, sightings[i].epc, sightings[i].epc_len);
            tag->epc_len = sightings[i].epc_len;
            tag->min = tag->max = sightings[i].rssi;
            model_tags++;
        }
        tag->count++;
        tag->last = sightings[i].rssi;
        if(sightings[i].rssi < tag->min) tag->min = sightings[i].rssi;
        if(sightings[i].rssi > tag->max) tag->max = sightings[i].rssi;
    }
}

/* True when the finished list on the card is exactly the model: same tags, in order, with
   the same count and signal figures. */
static bool list_matches_model(SeaderUhfScanFile* file) {
    uint64_t reads = 0;
    uint32_t unique = 0;
    bool complete = false;
    seader_uhf_scan_file_totals(file, &reads, &unique, NULL, &complete, NULL);
    if(!complete || reads != model_reads || unique != model_tags) return false;
    SeaderUhfScanRecord previous = {0}, row;
    for(uint32_t i = 0; i < unique; i++) {
        if(seader_uhf_scan_file_get_row(file, i, &row) != SeaderUhfScanOk) return false;
        const ModelTag* tag = model_slot(row.epc, row.epc_len);
        if(tag->count != row.count || tag->last != row.last_rssi || tag->min != row.min_rssi ||
           tag->max != row.max_rssi)
            return false;
        if(i) {
            size_t shared = previous.epc_len < row.epc_len ? previous.epc_len : row.epc_len;
            int order = memcmp(previous.epc, row.epc, shared);
            if(order > 0 || (order == 0 && previous.epc_len >= row.epc_len)) return false;
        }
        previous = row;
    }
    return true;
}

typedef enum { MixHouse, MixBox, MixRoll, MixCount } Mix;

/* House: 40 tags seen over and over. Box: 800 tags at random. Roll: a long run of tags each
   seen a few times in passing. One tag in seven has a short EPC. */
static size_t make_sightings(Mix mix, Sighting* out, size_t count) {
    uint32_t random = 12345u + (uint32_t)mix;
    for(size_t i = 0; i < count; i++) {
        uint32_t id = mix == MixHouse ? next_random(&random) % 40u :
                      mix == MixBox   ? next_random(&random) % 800u :
                                        (uint32_t)(i / 3u + next_random(&random) % 5u);
        Sighting* sighting = &out[i];
        memset(sighting, 0, sizeof(*sighting));
        if(id % 7u == 0) {
            sighting->epc_len = 4;
            sighting->epc[0] = 0x30;
        } else {
            sighting->epc_len = 12;
            sighting->epc[0] = 0xE2;
        }
        sighting->epc[sighting->epc_len - 3] = (uint8_t)(id >> 16);
        sighting->epc[sighting->epc_len - 2] = (uint8_t)(id >> 8);
        sighting->epc[sighting->epc_len - 1] = (uint8_t)id;
        sighting->rssi = (int8_t)(-80 + (int)(next_random(&random) % 50u));
    }
    return count;
}

static void clear_files(const char* base) {
    static const char* const suffixes[] = {".0", ".1", ".idx", ".tid", ".manifest"};
    for(size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); i++) {
        char path[160];
        snprintf(path, sizeof(path), "%s%s", base, suffixes[i]);
        remove(path);
    }
}

typedef struct {
    bool finished; /* ran to the end with no cut */
    size_t committed; /* sightings covered by the last flush known to be committed */
    size_t in_flight; /* sightings covered by the flush that was under way at the cut */
    unsigned compactions;
} Outcome;

/* Runs the scan the way the plugin does: flush at 64 tags, compact when a merge group fills. */
static Outcome run_scan(
    Storage* storage,
    const char* base,
    const Sighting* sightings,
    size_t count,
    unsigned cut_at) {
    Outcome outcome = {0};
    clear_files(base);
    memset(storage, 0, sizeof(*storage));
    storage->free_bytes = 1u << 30;
    storage->skip_fsync = true;
    storage->changes_before_cut = cut_at;
    SeaderUhfScanFile* file = seader_uhf_scan_file_begin(storage, base);
    if(!file) {
        assert(storage->cut);
        return outcome;
    }
    SeaderUhfScanTable* table = malloc(sizeof(*table));
    assert(table);
    seader_uhf_scan_table_init(table);
    bool failed = false;
    for(size_t i = 0; i < count && !failed; i++) {
        assert(
            seader_uhf_scan_observe(
                table, sightings[i].epc, sightings[i].epc_len, sightings[i].rssi, NULL) ==
            SeaderUhfScanOk);
        if(table->used < 64u) continue;
        outcome.in_flight = i + 1u;
        if(seader_uhf_scan_file_append_table(file, table, 0) != SeaderUhfScanOk) {
            failed = true;
        } else {
            outcome.committed = i + 1u;
            if(seader_uhf_scan_file_needs_compaction(file)) {
                if(seader_uhf_scan_file_compact(file, table, NULL, NULL) != SeaderUhfScanOk)
                    failed = true;
                else
                    outcome.compactions++;
            }
        }
    }
    if(!failed) {
        outcome.in_flight = count;
        if(seader_uhf_scan_file_finish(file, table, NULL, NULL) == SeaderUhfScanOk) {
            outcome.committed = count;
            outcome.finished = !storage->cut;
            if(outcome.finished) {
                model_build(sightings, count);
                assert(list_matches_model(file));
            }
        }
    }
    assert(outcome.finished || storage->cut);
    seader_uhf_scan_file_close(file);
    free(table);
    return outcome;
}

static void check_recovery(
    Storage* storage,
    const char* base,
    const Sighting* sightings,
    Outcome outcome,
    unsigned cut_at) {
    memset(storage, 0, sizeof(*storage));
    storage->free_bytes = 1u << 30;
    storage->skip_fsync = true;
    SeaderUhfScanFile* file = seader_uhf_scan_file_recover(storage, base);
    if(!file) {
        /* Only a cut before the first manifest was written may leave nothing to recover. */
        if(outcome.committed || outcome.in_flight) {
            fprintf(stderr, "cut %u: nothing recovered after %zu\n", cut_at, outcome.committed);
            abort();
        }
        return;
    }
    SeaderUhfScanTable* table = malloc(sizeof(*table));
    assert(table);
    seader_uhf_scan_table_init(table);
    assert(seader_uhf_scan_file_finish(file, table, NULL, NULL) == SeaderUhfScanOk);
    model_build(sightings, outcome.committed);
    bool matches = list_matches_model(file);
    if(!matches) {
        model_build(sightings, outcome.in_flight);
        matches = list_matches_model(file);
    }
    if(!matches) {
        uint64_t reads = 0;
        seader_uhf_scan_file_totals(file, &reads, NULL, NULL, NULL, NULL);
        fprintf(
            stderr,
            "cut %u: recovered %llu reads; expected %zu or %zu\n",
            cut_at,
            (unsigned long long)reads,
            outcome.committed,
            outcome.in_flight);
        abort();
    }
    seader_uhf_scan_file_close(file);
    free(table);
}

int main(void) {
    char base[128];
    snprintf(base, sizeof(base), "/tmp/seader-scan-model-%ld", (long)getpid());
    static Sighting sightings[9000];
    Storage storage;
    unsigned cuts = 0;
    for(int mix = 0; mix < MixCount; mix++) {
        size_t count = make_sightings((Mix)mix, sightings, mix == MixRoll ? 9000u : 6000u);
        Outcome whole = run_scan(&storage, base, sightings, count, 0);
        assert(whole.finished && whole.committed == count);
        assert(mix == MixHouse || whole.compactions >= 2u);
        unsigned total_changes = storage.changes;
        /* Every change early on, where begin, the first flushes and the first compaction
           happen; then a stride that still lands inside each later flush and compaction. */
        for(unsigned cut_at = 1; cut_at <= total_changes; cut_at += cut_at < 400u ? 1u : 5u) {
            Outcome outcome = run_scan(&storage, base, sightings, count, cut_at);
            assert(!outcome.finished);
            check_recovery(&storage, base, sightings, outcome, cut_at);
            cuts++;
        }
    }
    clear_files(base);
    assert(cuts > 1000u);
    printf("UHF scan store matches the model across %u power cuts\n", cuts);
    return 0;
}
