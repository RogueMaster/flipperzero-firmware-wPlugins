#include "sd_bench.h"

#include <furi.h>
#include <storage/storage.h>
#include <stdlib.h>
#include <string.h>

#define HE_SD_BENCH_PATH_SMALL "/ext/.seader_sd_bench_small.tmp"
#define HE_SD_BENCH_PATH_MERGE "/ext/.seader_sd_bench_merge.tmp"
#define HE_SD_BENCH_BYTES      (32U * 1024U * 1024U)
#define HE_SD_BENCH_CHUNK      4096U
#define HE_SD_BENCH_RESERVE    (8U * 1024U * 1024U)
#define HE_SD_BENCH_MAX_MS     (10U * 60U * 1000U)
#define HE_SD_BENCH_BINS       512U
#define HE_SD_BENCH_RESULT_LEN 49U

typedef struct {
    uint32_t bytes;
    uint32_t elapsed_ms;
    uint32_t p50_ms;
    uint32_t p99_ms;
    uint32_t max_ms;
} HeSdBenchStats;

static uint32_t he_ticks_ms(uint32_t ticks) {
    return (uint32_t)(((uint64_t)ticks * 1000U) / furi_kernel_get_tick_frequency());
}

static uint32_t
    he_percentile(const uint16_t* bins, uint32_t samples, uint32_t percent, uint32_t maximum) {
    if(!samples) return 0;
    uint32_t target = (samples * percent + 99U) / 100U;
    for(uint32_t i = 0; i < HE_SD_BENCH_BINS; i++) {
        if(target <= bins[i]) return i == HE_SD_BENCH_BINS - 1U ? maximum : (i + 1U) * 4U;
        target -= bins[i];
    }
    return maximum;
}

static void he_put32(uint8_t* out, uint32_t value) {
    for(uint32_t i = 0; i < 4U; i++)
        out[i] = (uint8_t)(value >> (8U * i));
}

static void he_put64(uint8_t* out, uint64_t value) {
    for(uint32_t i = 0; i < 8U; i++)
        out[i] = (uint8_t)(value >> (8U * i));
}

static void he_put_stats(uint8_t* out, const HeSdBenchStats* stats) {
    he_put32(out, stats->bytes);
    he_put32(out + 4U, stats->elapsed_ms);
    he_put32(out + 8U, stats->p50_ms);
    he_put32(out + 12U, stats->p99_ms);
    he_put32(out + 16U, stats->max_ms);
}

static HxStatus he_bench_phase(
    Storage* storage,
    const char* path,
    const char* source_path,
    uint8_t* buffer,
    uint32_t chunks_per_sync,
    HeSdBenchStats* stats) {
    storage_common_remove(storage, path);
    File* file = storage_file_alloc(storage);
    File* source = source_path ? storage_file_alloc(storage) : NULL;
    uint16_t* bins = calloc(HE_SD_BENCH_BINS, sizeof(uint16_t));
    if(!file || (source_path && !source) || !bins) {
        if(file) storage_file_free(file);
        if(source) storage_file_free(source);
        free(bins);
        return HxStatusIoError;
    }
    HxStatus status = HxStatusOk;
    if(!storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS) ||
       (source && !storage_file_open(source, source_path, FSAM_READ, FSOM_OPEN_EXISTING))) {
        status = HxStatusIoError;
    } else {
        uint32_t samples = 0;
        uint32_t phase_start = furi_get_tick();
        while(stats->bytes < HE_SD_BENCH_BYTES) {
            uint32_t op_start = furi_get_tick();
            for(uint32_t i = 0; i < chunks_per_sync; i++) {
                if(source &&
                   storage_file_read(source, buffer, HE_SD_BENCH_CHUNK) != HE_SD_BENCH_CHUNK) {
                    status = HxStatusIoError;
                    break;
                }
                if(storage_file_write(file, buffer, HE_SD_BENCH_CHUNK) != HE_SD_BENCH_CHUNK) {
                    status = HxStatusIoError;
                    break;
                }
                stats->bytes += HE_SD_BENCH_CHUNK;
            }
            if(status != HxStatusOk || !storage_file_sync(file)) {
                status = HxStatusIoError;
                break;
            }
            uint32_t latency = he_ticks_ms(furi_get_tick() - op_start);
            uint32_t bin = latency / 4U;
            if(bin >= HE_SD_BENCH_BINS) bin = HE_SD_BENCH_BINS - 1U;
            bins[bin]++;
            samples++;
            if(latency > stats->max_ms) stats->max_ms = latency;
            if(he_ticks_ms(furi_get_tick() - phase_start) >= HE_SD_BENCH_MAX_MS) {
                status = HxStatusTimeout;
                break;
            }
        }
        stats->elapsed_ms = he_ticks_ms(furi_get_tick() - phase_start);
        stats->p50_ms = he_percentile(bins, samples, 50U, stats->max_ms);
        stats->p99_ms = he_percentile(bins, samples, 99U, stats->max_ms);
    }
    if(storage_file_is_open(file) && !storage_file_close(file) && status == HxStatusOk)
        status = HxStatusIoError;
    if(source && storage_file_is_open(source) && !storage_file_close(source) &&
       status == HxStatusOk)
        status = HxStatusIoError;
    storage_file_free(file);
    if(source) storage_file_free(source);
    free(bins);
    return status;
}

HxStatus he_sd_benchmark(uint8_t* out, size_t out_cap, size_t* out_len) {
    if(!out || !out_len || out_cap < HE_SD_BENCH_RESULT_LEN) return HxStatusInvalidRequest;
    memset(out, 0, HE_SD_BENCH_RESULT_LEN);
    *out_len = HE_SD_BENCH_RESULT_LEN;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    uint64_t total = 0, free_bytes = 0;
    HxStatus status = HxStatusIoError;
    if(storage_common_fs_info(storage, "/ext", &total, &free_bytes) != FSE_OK) goto done;
    he_put64(out + 1U, free_bytes);
    if(free_bytes < 2U * (uint64_t)HE_SD_BENCH_BYTES + HE_SD_BENCH_RESERVE) goto done;
    uint8_t* buffer = malloc(HE_SD_BENCH_CHUNK);
    if(!buffer) goto done;
    for(uint32_t i = 0; i < HE_SD_BENCH_CHUNK; i++)
        buffer[i] = (uint8_t)i;
    HeSdBenchStats small = {0}, merge = {0};
    status = he_bench_phase(storage, HE_SD_BENCH_PATH_SMALL, NULL, buffer, 1U, &small);
    he_put_stats(out + 9U, &small);
    if(status == HxStatusOk) {
        out[0] |= 1U;
        status = he_bench_phase(
            storage, HE_SD_BENCH_PATH_MERGE, HE_SD_BENCH_PATH_SMALL, buffer, 32U, &merge);
        he_put_stats(out + 29U, &merge);
        if(status == HxStatusOk) out[0] |= 2U;
    }
    free(buffer);
done:
    storage_common_remove(storage, HE_SD_BENCH_PATH_SMALL);
    storage_common_remove(storage, HE_SD_BENCH_PATH_MERGE);
    furi_record_close(RECORD_STORAGE);
    return status;
}
