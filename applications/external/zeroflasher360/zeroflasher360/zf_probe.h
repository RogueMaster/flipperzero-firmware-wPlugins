/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include "../app/nand_image.h"

/* Keep file and metadata code in its own allocation on the Flipper. */
#if defined(__arm__) && defined(__ELF__)
#define ZF_IMAGE_CODE __attribute__((section(".zf_image")))
#else
#define ZF_IMAGE_CODE
#endif

typedef bool (*ZfProbeRead)(void* context, uint32_t offset, void* data, size_t bytes);

typedef struct {
    NandImageInfo image;
    NandHeader header;
    NandSmcInfo smc;
    NandBootloader boot[6];
    unsigned boot_count;
    uint16_t cf[2], cg[2]; /* Update builds by slot. Zero means unavailable. */
    bool have_header, have_smc, have_layout;
    uint8_t layout; /* Raw spare layout 0..2 or 3 for a data-only file. */
    bool ecc_error;
} ZfProbe;

/* Live detection knows the layout. Only sample the header and SMC. */
ZF_IMAGE_CODE const char*
    zf_probe_board(ZfProbeRead read, void* context, uint32_t pages, uint8_t layout);
/* A bounded physical sample, not a full ECC, remap or console identity check.
 * A recognized size can have missing metadata. I/O errors fail the probe. */
ZF_IMAGE_CODE bool zf_probe(ZfProbeRead read, void* context, uint64_t bytes, ZfProbe* out);
