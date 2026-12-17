/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "nand_optional_alloc.h"
#include <stdlib.h>

/* Callers validate sector (512/528) and supply batch_pages. Large requests
 * align both page formats to SD sectors; retain the eight-page pressure tier.
 * Reserve the final read_page output's 528-byte extent even for eMMC.
 * At most 16,896 bytes, released before verified publication. */
static inline uint8_t*
    nand_page_buffer_alloc(uint32_t pages, uint32_t sector, uint32_t* batch_pages) {
    *batch_pages = 1;
    uint32_t count = pages < 32u ? pages : 32u;
    if(count <= 1u) return NULL;
    uint8_t* buffer = nand_optional_alloc((size_t)count * sector + 528u - sector, malloc);
    if(!buffer && count > 8u) {
        count = 8u;
        buffer = nand_optional_alloc((size_t)count * sector + 528u - sector, malloc);
    }
    if(buffer) *batch_pages = count;
    return buffer;
}
