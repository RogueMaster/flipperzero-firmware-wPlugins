#include "uhf_scan_store.h"

#include <limits.h>
#include <string.h>

#define NIL      255u
#define COUNT_AT 33u
#define LAST_AT  37u
#define MIN_AT   38u
#define MAX_AT   39u
#define PREV_AT  40u
#define NEXT_AT  41u

static uint32_t get32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void put32(uint8_t* p, uint32_t value) {
    for(unsigned i = 0; i < 4; i++)
        p[i] = (uint8_t)(value >> (i * 8));
}

uint16_t seader_uhf_scan_crc16(const uint8_t* data, size_t len) {
    static const uint16_t nibble[16] = {
        0x0000,
        0x1021,
        0x2042,
        0x3063,
        0x4084,
        0x50a5,
        0x60c6,
        0x70e7,
        0x8108,
        0x9129,
        0xa14a,
        0xb16b,
        0xc18c,
        0xd1ad,
        0xe1ce,
        0xf1ef};
    uint16_t crc = 0xffff;
    for(size_t i = 0; i < len; i++) {
        crc = (uint16_t)((crc << 4) ^ nibble[(crc >> 12) ^ (data[i] >> 4)]);
        crc = (uint16_t)((crc << 4) ^ nibble[(crc >> 12) ^ (data[i] & 15u)]);
    }
    return crc;
}

uint32_t seader_uhf_scan_crc32_update(uint32_t crc, const uint8_t* data, size_t len) {
    static const uint32_t nibble[16] = {
        0x00000000,
        0x1db71064,
        0x3b6e20c8,
        0x26d930ac,
        0x76dc4190,
        0x6b6b51f4,
        0x4db26158,
        0x5005713c,
        0xedb88320,
        0xf00f9344,
        0xd6d6a3e8,
        0xcb61b38c,
        0x9b64c2b0,
        0x86d3d2d4,
        0xa00ae278,
        0xbdbdf21c};
    for(size_t i = 0; i < len; i++) {
        crc ^= data[i];
        crc = (crc >> 4) ^ nibble[crc & 15u];
        crc = (crc >> 4) ^ nibble[crc & 15u];
    }
    return crc;
}

#define crc16        seader_uhf_scan_crc16
#define crc32_update seader_uhf_scan_crc32_update

static int epc_cmp(const uint8_t* a, size_t alen, const uint8_t* b, size_t blen) {
    size_t shared = alen < blen ? alen : blen;
    int result = memcmp(a, b, shared);
    return result ? result : (alen > blen) - (alen < blen);
}

static void touch(SeaderUhfScanTable* table, uint8_t index) {
    uint8_t* entry = table->entry[index];
    if(table->newest == index) return;
    uint8_t prev = entry[PREV_AT], next = entry[NEXT_AT];
    if(prev != NIL)
        table->entry[prev][NEXT_AT] = next;
    else
        table->oldest = next;
    if(next != NIL) table->entry[next][PREV_AT] = prev;
    entry[PREV_AT] = table->newest;
    entry[NEXT_AT] = NIL;
    if(table->newest != NIL) table->entry[table->newest][NEXT_AT] = index;
    table->newest = index;
}

static void hll_add(SeaderUhfScanTable* table, const uint8_t* epc, size_t len) {
    uint64_t hash = 14695981039346656037ull;
    for(size_t i = 0; i < len; i++)
        hash = (hash ^ epc[i]) * 1099511628211ull;
    hash ^= hash >> 33;
    hash *= 0xff51afd7ed558ccdull;
    hash ^= hash >> 33;
    hash *= 0xc4ceb9fe1a85ec53ull;
    hash ^= hash >> 33;
    unsigned bucket = (unsigned)(hash >> 55);
    uint64_t tail = hash & ((1ull << 55) - 1ull);
    uint8_t rank = 56;
    if(tail) {
        rank = 1;
        while((tail & (1ull << 54)) == 0) {
            tail <<= 1;
            rank++;
        }
    }
    if(rank > table->hll[bucket]) table->hll[bucket] = rank;
}

void seader_uhf_scan_table_init(SeaderUhfScanTable* table) {
    if(!table) return;
    memset(table, 0, sizeof(*table));
    table->oldest = table->newest = NIL;
}

SeaderUhfScanStatus seader_uhf_scan_observe(
    SeaderUhfScanTable* table,
    const uint8_t* epc,
    size_t epc_len,
    int8_t rssi,
    bool* new_in_window) {
    if(!table || !epc || !epc_len || epc_len > SEADER_UHF_SCAN_EPC_MAX)
        return SeaderUhfScanInvalid;
    uint8_t index = NIL;
    for(uint8_t i = 0; i < table->used; i++) {
        const uint8_t* e = table->entry[i];
        if(e[0] == epc_len && memcmp(e + 1, epc, epc_len) == 0) {
            index = i;
            break;
        }
    }
    if(table->reads == UINT64_MAX) return SeaderUhfScanCountOverflow;
    if(index == NIL) {
        if(table->used == SEADER_UHF_SCAN_TABLE_CAP) return SeaderUhfScanFull;
        index = table->used++;
        uint8_t* e = table->entry[index];
        memset(e, 0, SEADER_UHF_SCAN_ENTRY_BYTES);
        e[0] = (uint8_t)epc_len;
        memcpy(e + 1, epc, epc_len);
        put32(e + COUNT_AT, 1);
        e[LAST_AT] = e[MIN_AT] = e[MAX_AT] = (uint8_t)rssi;
        e[PREV_AT] = table->newest;
        e[NEXT_AT] = NIL;
        if(table->newest != NIL)
            table->entry[table->newest][NEXT_AT] = index;
        else
            table->oldest = index;
        table->newest = index;
    } else {
        uint8_t* e = table->entry[index];
        uint32_t count = get32(e + COUNT_AT);
        if(count == UINT32_MAX) return SeaderUhfScanCountOverflow;
        put32(e + COUNT_AT, count + 1);
        e[LAST_AT] = (uint8_t)rssi;
        if(rssi < (int8_t)e[MIN_AT]) e[MIN_AT] = (uint8_t)rssi;
        if(rssi > (int8_t)e[MAX_AT]) e[MAX_AT] = (uint8_t)rssi;
        touch(table, index);
    }
    table->reads++;
    hll_add(table, epc, epc_len);
    if(new_in_window)
        *new_in_window = index == table->used - 1 && get32(table->entry[index] + COUNT_AT) == 1;
    return SeaderUhfScanOk;
}

bool seader_uhf_scan_recent(const SeaderUhfScanTable* table, size_t rank, SeaderUhfScanRecord* out) {
    if(!table || !out || rank >= table->used) return false;
    uint8_t i = table->newest;
    while(rank--)
        i = table->entry[i][PREV_AT];
    const uint8_t* e = table->entry[i];
    memset(out, 0, sizeof(*out));
    out->epc_len = e[0];
    memcpy(out->epc, e + 1, e[0]);
    out->count = get32(e + COUNT_AT);
    out->last_rssi = (int8_t)e[LAST_AT];
    out->min_rssi = (int8_t)e[MIN_AT];
    out->max_rssi = (int8_t)e[MAX_AT];
    return true;
}

uint32_t seader_uhf_scan_unique_estimate(const SeaderUhfScanTable* table) {
    if(!table) return 0;
    if(!table->spilled) return table->used;
    unsigned empty = 0;
    float harmonic = 0;
    for(unsigned i = 0; i < SEADER_UHF_SCAN_HLL_REGISTERS; i++) {
        uint8_t rank = table->hll[i];
        if(!rank) empty++;
        if(rank < 63) {
            /* 2^-rank, built from its bits: converting a 64-bit integer to float would
               pull the library's whole soft-float add and convert unit into the plugin. */
            union {
                uint32_t bits;
                float value;
            } power = {.bits = (uint32_t)(127U - rank) << 23U};
            harmonic += power.value;
        }
    }
    float estimate = (0.7213f / (1.0f + 1.079f / 512.0f)) * 512.0f * 512.0f / harmonic;
    if(estimate <= 1280.0f && empty) {
        float t = (512.0f - empty) / (512.0f + empty);
        float power = t, sum = 0;
        for(unsigned denominator = 1; denominator <= 39; denominator += 2) {
            sum += power / denominator;
            power *= t * t;
        }
        estimate = 1024.0f * sum;
    }
    if(estimate < table->exact_before_spill) estimate = table->exact_before_spill;
    if(estimate >= 4294967296.0f) return UINT32_MAX;
    return (uint32_t)(estimate + 0.5f);
}

static size_t record_encode(const uint8_t* e, uint8_t* out) {
    size_t len = e[0];
    out[0] = (uint8_t)len;
    memcpy(out + 1, e + 1, len);
    memcpy(out + 1 + len, e + COUNT_AT, 4);
    memcpy(out + 5 + len, e + LAST_AT, 3);
    uint16_t crc = crc16(out, 8 + len);
    out[8 + len] = (uint8_t)crc;
    out[9 + len] = (uint8_t)(crc >> 8);
    return 10 + len;
}

static void header_encode(uint8_t* h, uint32_t count, uint32_t bytes, uint32_t crc) {
    memcpy(h, "SRN1", 4);
    put32(h + 4, count);
    put32(h + 8, bytes);
    put32(h + 12, crc);
}

static void drop_oldest(SeaderUhfScanTable* table) {
    uint8_t index = table->oldest;
    uint8_t next = table->entry[index][NEXT_AT];
    table->oldest = next;
    if(next != NIL)
        table->entry[next][PREV_AT] = NIL;
    else
        table->newest = NIL;
    uint8_t last = --table->used;
    if(index != last) {
        memcpy(table->entry[index], table->entry[last], SEADER_UHF_SCAN_ENTRY_BYTES);
        uint8_t prev = table->entry[index][PREV_AT];
        uint8_t succ = table->entry[index][NEXT_AT];
        if(prev != NIL)
            table->entry[prev][NEXT_AT] = index;
        else
            table->oldest = index;
        if(succ != NIL)
            table->entry[succ][PREV_AT] = index;
        else
            table->newest = index;
    }
}

void seader_uhf_scan_commit_flush(SeaderUhfScanTable* table, uint8_t count) {
    if(!table || count > table->used) return;
    if(!table->spilled) table->exact_before_spill = table->used;
    table->spilled = true;
    for(uint8_t j = 0; j < count; j++)
        drop_oldest(table);
}

static SeaderUhfScanStatus scan_flush_impl(
    SeaderUhfScanTable* table,
    uint8_t keep_recent,
    const SeaderUhfScanIo* io,
    uint32_t output_offset,
    SeaderUhfScanRun* run,
    bool commit_table) {
    if(!table || !io || !io->append || !io->sync || !run || keep_recent >= table->used)
        return SeaderUhfScanInvalid;
    uint8_t n = table->used - keep_recent;
    uint8_t order[SEADER_UHF_SCAN_TABLE_CAP];
    uint8_t cursor = table->oldest;
    for(uint8_t j = 0; j < n; j++) {
        order[j] = cursor;
        cursor = table->entry[cursor][NEXT_AT];
    }
    for(uint8_t j = 1; j < n; j++) {
        uint8_t item = order[j], k = j;
        while(k && epc_cmp(
                       table->entry[item] + 1,
                       table->entry[item][0],
                       table->entry[order[k - 1]] + 1,
                       table->entry[order[k - 1]][0]) < 0) {
            order[k] = order[k - 1];
            k--;
        }
        order[k] = item;
    }
    uint8_t record[SEADER_UHF_SCAN_RECORD_MAX];
    uint32_t crc = 0xffffffffu, bytes = 0;
    uint64_t reads = 0;
    for(uint8_t j = 0; j < n; j++) {
        const uint8_t* e = table->entry[order[j]];
        size_t len = record_encode(e, record);
        bytes += len;
        reads += get32(e + COUNT_AT);
        crc = crc32_update(crc, record, len);
    }
    uint8_t header[SEADER_UHF_SCAN_RUN_HEADER_BYTES];
    header_encode(header, n, bytes, ~crc);
    if(!io->append(io->context, header, sizeof(header))) return SeaderUhfScanIoError;
    for(uint8_t j = 0; j < n; j++) {
        size_t len = record_encode(table->entry[order[j]], record);
        if(!io->append(io->context, record, len)) return SeaderUhfScanIoError;
    }
    if(!io->sync(io->context)) return SeaderUhfScanIoError;
    *run = (SeaderUhfScanRun){
        .offset = output_offset,
        .count = n,
        .payload_bytes = bytes,
        .payload_crc = ~crc,
        .next_offset = output_offset + 16 + bytes,
        .reads = reads};
    if(commit_table) seader_uhf_scan_commit_flush(table, n);
    return SeaderUhfScanOk;
}

SeaderUhfScanStatus seader_uhf_scan_flush(
    SeaderUhfScanTable* table,
    uint8_t keep_recent,
    const SeaderUhfScanIo* io,
    uint32_t output_offset,
    SeaderUhfScanRun* run) {
    return scan_flush_impl(table, keep_recent, io, output_offset, run, true);
}

SeaderUhfScanStatus seader_uhf_scan_stage_flush(
    SeaderUhfScanTable* table,
    uint8_t keep_recent,
    const SeaderUhfScanIo* io,
    uint32_t output_offset,
    SeaderUhfScanRun* run) {
    return scan_flush_impl(table, keep_recent, io, output_offset, run, false);
}

static SeaderUhfScanStatus read_record(
    const SeaderUhfScanIo* io,
    uint32_t* offset,
    SeaderUhfScanRecord* record,
    uint8_t* encoded,
    size_t* encoded_len) {
    if(!io->read_at(io->context, *offset, encoded, 1)) return SeaderUhfScanIoError;
    uint8_t len = encoded[0];
    if(!len || len > SEADER_UHF_SCAN_EPC_MAX) return SeaderUhfScanCorrupt;
    if(!io->read_at(io->context, *offset + 1, encoded + 1, len + 9)) return SeaderUhfScanIoError;
    uint16_t stored = (uint16_t)encoded[8 + len] | ((uint16_t)encoded[9 + len] << 8);
    if(crc16(encoded, len + 8) != stored) return SeaderUhfScanCorrupt;
    memset(record, 0, sizeof(*record));
    record->epc_len = len;
    memcpy(record->epc, encoded + 1, len);
    record->count = get32(encoded + len + 1);
    record->last_rssi = (int8_t)encoded[len + 5];
    record->min_rssi = (int8_t)encoded[len + 6];
    record->max_rssi = (int8_t)encoded[len + 7];
    if(!record->count) return SeaderUhfScanCorrupt;
    *encoded_len = len + 10;
    *offset += *encoded_len;
    return SeaderUhfScanOk;
}

SeaderUhfScanStatus seader_uhf_scan_record_at(
    const SeaderUhfScanIo* io,
    uint32_t offset,
    SeaderUhfScanRecord* record,
    uint32_t* next_offset) {
    if(!io || !io->read_at || !record || !next_offset) return SeaderUhfScanInvalid;
    uint8_t encoded[SEADER_UHF_SCAN_RECORD_MAX];
    size_t encoded_len;
    SeaderUhfScanStatus status = read_record(io, &offset, record, encoded, &encoded_len);
    if(status == SeaderUhfScanOk) *next_offset = offset;
    return status;
}

typedef struct {
    const SeaderUhfScanIo* source;
    uint8_t page[512];
    uint32_t base;
    uint32_t end;
    uint16_t valid;
} ScanCache;

static bool scan_cache_read(void* context, uint32_t offset, uint8_t* out, size_t len) {
    ScanCache* cache = context;
    while(len) {
        uint32_t base = offset & ~511u;
        if(cache->base != base) {
            uint32_t valid = cache->end - base;
            if(valid > 512) valid = 512;
            if(!valid || !cache->source->read_at(cache->source->context, base, cache->page, valid))
                return false;
            cache->base = base;
            cache->valid = valid;
        }
        uint32_t within = offset - base;
        if(within >= cache->valid) return false;
        size_t n = cache->valid - within;
        if(n > len) n = len;
        memcpy(out, cache->page + within, n);
        out += n;
        offset += n;
        len -= n;
    }
    return true;
}

SeaderUhfScanStatus
    seader_uhf_scan_run_header(const SeaderUhfScanIo* io, uint32_t offset, SeaderUhfScanRun* run) {
    if(!io || !io->read_at || !run) return SeaderUhfScanInvalid;
    uint8_t h[16];
    if(!io->read_at(io->context, offset, h, 16)) return SeaderUhfScanIoError;
    if(memcmp(h, "SRN1", 4)) return SeaderUhfScanCorrupt;
    uint32_t count = get32(h + 4), bytes = get32(h + 8);
    if(!count || count > 1000000 || bytes < count * 11u || bytes > count * 42u ||
       offset > UINT32_MAX - 16u - bytes)
        return SeaderUhfScanCorrupt;
    *run = (SeaderUhfScanRun){
        .offset = offset,
        .count = count,
        .payload_bytes = bytes,
        .payload_crc = get32(h + 12),
        .next_offset = offset + 16u + bytes};
    return SeaderUhfScanOk;
}

SeaderUhfScanStatus
    seader_uhf_scan_run_scan(const SeaderUhfScanIo* io, uint32_t offset, SeaderUhfScanRun* run) {
    return seader_uhf_scan_run_visit(io, offset, run, NULL, NULL);
}

SeaderUhfScanStatus seader_uhf_scan_run_visit(
    const SeaderUhfScanIo* io,
    uint32_t offset,
    SeaderUhfScanRun* run,
    SeaderUhfScanRowVisit visit,
    void* context) {
    SeaderUhfScanStatus header = seader_uhf_scan_run_header(io, offset, run);
    if(header != SeaderUhfScanOk) return header;
    uint32_t count = run->count, bytes = run->payload_bytes, expected = run->payload_crc;
    ScanCache cache = {.source = io, .base = UINT32_MAX, .end = offset + 16u + bytes};
    SeaderUhfScanIo cached_io = {.context = &cache, .read_at = scan_cache_read};
    uint32_t cursor = offset + 16u, crc = 0xffffffffu;
    uint64_t reads = 0;
    uint8_t buf[SEADER_UHF_SCAN_RECORD_MAX];
    SeaderUhfScanRecord previous = {0}, current;
    for(uint32_t i = 0; i < count; i++) {
        size_t len = 0;
        if(visit && !visit(context, i, cursor)) return SeaderUhfScanIoError;
        SeaderUhfScanStatus status = read_record(&cached_io, &cursor, &current, buf, &len);
        if(status != SeaderUhfScanOk) return status;
        if(i && epc_cmp(previous.epc, previous.epc_len, current.epc, current.epc_len) >= 0)
            return SeaderUhfScanCorrupt;
        previous = current;
        reads += current.count;
        crc = crc32_update(crc, buf, len);
    }
    if(cursor != offset + 16u + bytes || ~crc != expected) return SeaderUhfScanCorrupt;
    *run = (SeaderUhfScanRun){
        .offset = offset,
        .count = count,
        .payload_bytes = bytes,
        .payload_crc = expected,
        .next_offset = cursor,
        .reads = reads};
    return SeaderUhfScanOk;
}

typedef SeaderUhfScanMergeCursor MergeCursor;

static bool cache_read(
    const SeaderUhfScanIo* input,
    MergeCursor* cursor,
    SeaderUhfScanMergeWorkspace* workspace,
    size_t slot,
    uint32_t offset,
    uint8_t* out,
    size_t len) {
    while(len) {
        uint32_t base = offset & ~(SEADER_UHF_SCAN_MERGE_PAGE - 1u);
        if(workspace->input_page_start[slot] != base) {
            uint32_t valid = cursor->end - base;
            if(valid > SEADER_UHF_SCAN_MERGE_PAGE) valid = SEADER_UHF_SCAN_MERGE_PAGE;
            if(!valid || !input->read_at(input->context, base, workspace->input_page[slot], valid))
                return false;
            workspace->input_page_start[slot] = base;
            workspace->input_page_valid[slot] = valid;
        }
        uint32_t within = offset - base;
        if(within >= workspace->input_page_valid[slot]) return false;
        size_t n = workspace->input_page_valid[slot] - within;
        if(n > len) n = len;
        memcpy(out, workspace->input_page[slot] + within, n);
        out += n;
        offset += n;
        len -= n;
    }
    return true;
}

static SeaderUhfScanStatus merge_advance(
    const SeaderUhfScanIo* input,
    MergeCursor* c,
    SeaderUhfScanMergeWorkspace* workspace,
    size_t slot) {
    if(!c->remaining) {
        c->active = false;
        return SeaderUhfScanOk;
    }
    uint8_t buf[SEADER_UHF_SCAN_RECORD_MAX];
    if(!cache_read(input, c, workspace, slot, c->cursor, buf, 1)) return SeaderUhfScanIoError;
    uint8_t len = buf[0];
    if(!len || len > SEADER_UHF_SCAN_EPC_MAX || c->cursor > c->end ||
       10u + len > c->end - c->cursor)
        return SeaderUhfScanCorrupt;
    if(!cache_read(input, c, workspace, slot, c->cursor + 1, buf + 1, len + 9))
        return SeaderUhfScanIoError;
    uint16_t stored = (uint16_t)buf[8 + len] | ((uint16_t)buf[9 + len] << 8);
    if(crc16(buf, len + 8) != stored) return SeaderUhfScanCorrupt;
    memset(&c->current, 0, sizeof(c->current));
    c->current.epc_len = len;
    memcpy(c->current.epc, buf + 1, len);
    c->current.count = get32(buf + len + 1);
    c->current.last_rssi = (int8_t)buf[len + 5];
    c->current.min_rssi = (int8_t)buf[len + 6];
    c->current.max_rssi = (int8_t)buf[len + 7];
    if(!c->current.count) return SeaderUhfScanCorrupt;
    c->cursor += 10u + len;
    c->remaining--;
    c->active = true;
    return SeaderUhfScanOk;
}

static bool buffered_append(
    const SeaderUhfScanIo* output,
    SeaderUhfScanMergeWorkspace* workspace,
    const uint8_t* data,
    size_t len) {
    while(len) {
        size_t n = 512u - workspace->output_used;
        if(n > len) n = len;
        memcpy(workspace->output_page + workspace->output_used, data, n);
        workspace->output_used += n;
        data += n;
        len -= n;
        if(workspace->output_used == 512) {
            if(!output->append(output->context, workspace->output_page, 512)) return false;
            workspace->output_used = 0;
        }
    }
    return true;
}

SeaderUhfScanStatus seader_uhf_scan_merge_group(
    const SeaderUhfScanIo* input,
    const SeaderUhfScanRun* runs,
    size_t run_count,
    const SeaderUhfScanIo* output,
    uint32_t output_offset,
    SeaderUhfScanMergeWorkspace* workspace,
    SeaderUhfScanRun* merged) {
    if(!input || !input->read_at || !runs || !run_count ||
       run_count > SEADER_UHF_SCAN_MERGE_FANIN || !output || !output->append ||
       !output->write_at || !output->sync || !workspace || !merged)
        return SeaderUhfScanInvalid;
    memset(workspace, 0, sizeof(*workspace));
    for(size_t i = 0; i < SEADER_UHF_SCAN_MERGE_FANIN; i++)
        workspace->input_page_start[i] = UINT32_MAX;
    MergeCursor* cursors = workspace->cursors;
    for(size_t i = 0; i < run_count; i++) {
        cursors[i].cursor = runs[i].offset + 16;
        cursors[i].end = runs[i].next_offset;
        cursors[i].remaining = runs[i].count;
        SeaderUhfScanStatus status = merge_advance(input, &cursors[i], workspace, i);
        if(status != SeaderUhfScanOk) return status;
    }
    uint8_t provisional[16] = {0};
    if(!buffered_append(output, workspace, provisional, 16)) return SeaderUhfScanIoError;
    uint32_t bytes = 0, count = 0, crc = 0xffffffffu;
    uint64_t reads = 0;
    while(true) {
        size_t min = run_count;
        for(size_t i = 0; i < run_count; i++) {
            if(cursors[i].active && (min == run_count || epc_cmp(
                                                             cursors[i].current.epc,
                                                             cursors[i].current.epc_len,
                                                             cursors[min].current.epc,
                                                             cursors[min].current.epc_len) < 0))
                min = i;
        }
        if(min == run_count) break;
        SeaderUhfScanRecord aggregate = cursors[min].current;
        for(size_t i = 0; i < run_count; i++) {
            while(cursors[i].active && epc_cmp(
                                           cursors[i].current.epc,
                                           cursors[i].current.epc_len,
                                           aggregate.epc,
                                           aggregate.epc_len) == 0) {
                if(i != min) {
                    if(UINT32_MAX - aggregate.count < cursors[i].current.count)
                        return SeaderUhfScanCountOverflow;
                    aggregate.count += cursors[i].current.count;
                    if(cursors[i].current.min_rssi < aggregate.min_rssi)
                        aggregate.min_rssi = cursors[i].current.min_rssi;
                    if(cursors[i].current.max_rssi > aggregate.max_rssi)
                        aggregate.max_rssi = cursors[i].current.max_rssi;
                    aggregate.last_rssi = cursors[i].current.last_rssi;
                }
                SeaderUhfScanStatus status = merge_advance(input, &cursors[i], workspace, i);
                if(status != SeaderUhfScanOk) return status;
            }
        }
        uint8_t entry[SEADER_UHF_SCAN_ENTRY_BYTES] = {0}, encoded[SEADER_UHF_SCAN_RECORD_MAX];
        entry[0] = aggregate.epc_len;
        memcpy(entry + 1, aggregate.epc, aggregate.epc_len);
        put32(entry + COUNT_AT, aggregate.count);
        entry[LAST_AT] = (uint8_t)aggregate.last_rssi;
        entry[MIN_AT] = (uint8_t)aggregate.min_rssi;
        entry[MAX_AT] = (uint8_t)aggregate.max_rssi;
        size_t len = record_encode(entry, encoded);
        if(!buffered_append(output, workspace, encoded, len)) return SeaderUhfScanIoError;
        crc = crc32_update(crc, encoded, len);
        bytes += len;
        count++;
        reads += aggregate.count;
    }
    if(workspace->output_used &&
       !output->append(output->context, workspace->output_page, workspace->output_used))
        return SeaderUhfScanIoError;
    workspace->output_used = 0;
    uint8_t header[16];
    header_encode(header, count, bytes, ~crc);
    if(!output->write_at(output->context, output_offset, header, 16) ||
       !output->sync(output->context))
        return SeaderUhfScanIoError;
    *merged = (SeaderUhfScanRun){
        .offset = output_offset,
        .count = count,
        .payload_bytes = bytes,
        .payload_crc = ~crc,
        .next_offset = output_offset + 16 + bytes,
        .reads = reads};
    return SeaderUhfScanOk;
}
