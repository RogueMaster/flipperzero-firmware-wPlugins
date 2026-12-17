/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_compare.h"
#include "../app/nand_page_buffer.h"
#include <stdlib.h>
#include <string.h>

static ZfCompareResult check_size(File* file, uint64_t bytes) {
    uint64_t size = storage_file_size(file);
    if(storage_file_get_error(file) != FSE_OK) return ZfCompareSd;
    return size == bytes ? ZfCompareMatch : ZfCompareSize;
}

ZfCompareResult zf_compare_detail(
    File* file,
    NandBus* bus,
    uint32_t pages,
    NandBackupProgress progress,
    void* context,
    uint32_t* failed) {
    if(failed) *failed = UINT32_MAX;
    if(!bus || !bus->active) return ZfCompareBus;
    if(!file || !storage_file_is_open(file)) return ZfCompareSd;
    if(!pages) return ZfCompareSize;
    uint32_t sector = bus->emmc ? 512u : 528u;
    uint64_t bytes = (uint64_t)pages * sector;
    ZfCompareResult result = check_size(file, bytes);
    if(result != ZfCompareMatch) return result;
    uint8_t raw[528], saved[528];
    uint32_t batch_pages;
    uint8_t* buffer = nand_page_buffer_alloc(pages, sector, &batch_pages);
    uint8_t* batch = buffer ? buffer : saved;
    for(uint32_t page = 0; result == ZfCompareMatch && page < pages;) {
        if(!(page % 32) && progress && !progress(context, "Compare flash bytes", page, pages)) {
            result = ZfCompareCancelled;
            break;
        }
        uint32_t count = pages - page < batch_pages ? pages - page : batch_pages;
        uint32_t size = count * sector;
        if(storage_file_read(file, batch, size) != size ||
           storage_file_get_error(file) != FSE_OK) {
            if(failed) *failed = page;
            result = ZfCompareSd;
            break;
        }
        for(uint32_t i = 0; i < count; ++i) {
            if(!nand_bus_read_page(bus, page + i, raw))
                result = ZfCompareBus;
            else if(memcmp(raw, batch + i * sector, sector))
                result = ZfCompareMismatch;
            else
                continue;
            if(failed) *failed = page + i;
            break;
        }
        page += count;
    }
    if(result == ZfCompareMatch) result = check_size(file, bytes);
    free(buffer);
    return result;
}

bool zf_compare_pages(
    File* file,
    NandBus* bus,
    uint32_t pages,
    NandBackupProgress progress,
    void* context) {
    return zf_compare_detail(file, bus, pages, progress, context, NULL) == ZfCompareMatch;
}
