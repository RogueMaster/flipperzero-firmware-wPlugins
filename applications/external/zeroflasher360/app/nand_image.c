/* SPDX-License-Identifier: GPL-2.0-only
 * 2026-12-14 — RaggedBlade adapted the ECC calculation from J-Runner
 * Nand/Nand.cs calcecc (0x1066 bits, 0x6954559) for ZeroFlasher360.
 * See ../docs/JRunner-LICENSE.txt for the original MIT notice.
 * Geometry: J-Runner Classes/PicoFlasher.cs and PicoFlasher tools/cmd/picorw.
 */
#include "nand_image.h"
#include <string.h>

#define MIB (UINT64_C(1024) * 1024)

static uint32_t ecc_stored(const uint8_t* page) {
    return (uint32_t)(page[524] >> 6) | ((uint32_t)page[525] << 2) | ((uint32_t)page[526] << 10) |
           ((uint32_t)page[527] << 18);
}
static void ecc_store(uint8_t* page, uint32_t ecc) {
    page[524] = (uint8_t)((page[524] & 0x3f) | (ecc << 6));
    page[525] = (uint8_t)(ecc >> 2);
    page[526] = (uint8_t)(ecc >> 10);
    page[527] = (uint8_t)(ecc >> 18);
}

size_t nand_pages_strip_spare(uint8_t* data, size_t bytes) {
    if(!data || !bytes || bytes % NAND_RAW_PAGE_SIZE) return 0;
    size_t pages = bytes / NAND_RAW_PAGE_SIZE;
    for(size_t i = 1; i < pages; ++i)
        memmove(
            data + i * NAND_DATA_PAGE_SIZE, data + i * NAND_RAW_PAGE_SIZE, NAND_DATA_PAGE_SIZE);
    return pages * NAND_DATA_PAGE_SIZE;
}

bool nand_pages_process(
    uint8_t* data,
    size_t bytes,
    NandImageFormat format,
    uint32_t first_page,
    NandPageOperation operation,
    uint32_t edit_offset,
    uint8_t value,
    uint32_t* mismatches) {
    if(!data || !mismatches || (format != NandImageRaw && format != NandImageDataOnly) ||
       (operation != NandPagesEdit && operation != NandPagesCheckEcc &&
        operation != NandPagesRebuildEcc) ||
       (format != NandImageRaw && operation != NandPagesEdit))
        return false;
    size_t stride = format == NandImageRaw ? 528 : 512;
    size_t count = bytes / stride;
    if(!bytes || bytes % stride || count > UINT32_MAX / 512u ||
       first_page > UINT32_MAX / 512u - count)
        return false;
    uint32_t invalid = 0;
    if(operation == NandPagesEdit) {
        uint32_t target = edit_offset / 512;
        if(target >= first_page && target - first_page < count) {
            uint8_t* page = data + (target - first_page) * stride;
            page[edit_offset % 512] = value;
            if(format == NandImageRaw) nand_ecc_update(page);
        }
    } else {
        for(size_t i = 0; i < count; ++i) {
            uint8_t* page = data + i * stride;
            bool blank = true;
            for(size_t j = 0; j < stride; ++j) {
                if(page[j] != 255) {
                    blank = false;
                    break;
                }
            }
            if(blank) continue;
            uint32_t ecc = nand_ecc_compute(page);
            if(ecc_stored(page) != ecc) ++invalid;
            if(operation == NandPagesRebuildEcc) ecc_store(page, ecc);
        }
    }
    *mismatches = invalid;
    return true;
}

bool nand_image_detect(uint64_t size, NandImageInfo* info) {
    static const unsigned capacities[] = {16, 64, 256, 512};
    if(!info) return false;
    memset(info, 0, sizeof(*info));
    info->file_bytes = size;
    for(size_t i = 0; i < sizeof(capacities) / sizeof(capacities[0]); ++i) {
        uint64_t data = capacities[i] * MIB;
        if(size == data / NAND_DATA_PAGE_SIZE * NAND_RAW_PAGE_SIZE) {
            info->format = NandImageRaw;
            info->data_bytes = data;
            info->pages = (uint32_t)(data / NAND_DATA_PAGE_SIZE);
            info->label = "Raw NAND (512+16)";
            return true;
        }
    }
    for(size_t i = 0; i <= sizeof(capacities) / sizeof(capacities[0]); ++i) {
        uint64_t data = (i == 4 ? 48 : capacities[i]) * MIB;
        if(size == data) {
            info->format = NandImageDataOnly;
            info->data_bytes = data;
            info->pages = (uint32_t)(data / NAND_DATA_PAGE_SIZE);
            info->label = i == 4 ? "48 MiB data (eMMC-sized)" : "Data only (no spare)";
            return true;
        }
    }
    info->label = "Unknown image size";
    return false;
}

bool nand_geometry_from_config(uint32_t config, NandGeometry* g) {
    if(!g) return false;
    memset(g, 0, sizeof(*g));
    g->flash_config = config;
    unsigned mib;
    switch(config) {
    case 0x01198010:
        mib = 16;
        g->spare_layout = 0;
        g->label = "16 MiB small block";
        break;
    case 0x01198030:
        mib = 64;
        g->spare_layout = 0;
        g->label = "64 MiB small block";
        break;
    case 0x00023010:
    case 0x00043000:
        mib = 16;
        g->spare_layout = 1;
        g->label = "16 MiB small block";
        break;
    case 0x008A3020:
    case 0x008C3020:
        mib = 256;
        g->spare_layout = 2;
        g->label = "256 MiB big block";
        break;
    case 0x00AA3020:
    case 0x00AC3020:
        mib = 512;
        g->spare_layout = 2;
        g->label = "512 MiB big block";
        break;
    default:
        g->label = "Unknown / unsupported config";
        return false;
    }
    g->data_bytes = mib * MIB;
    g->pages = (uint32_t)(g->data_bytes / NAND_DATA_PAGE_SIZE);
    g->pages_per_block = mib >= 256 ? 256 : 32;
    return true;
}

/* The reflected byte transition is linear over XOR. Split its input into
 * low/high nibbles: T(x) = T(x & 15) ^ T(x & 240). This keeps one transition
 * per byte while reducing constant storage from 1024 to 128 bytes. No heap,
 * initialization or SD access; the final six metadata bits are unchanged.
 */
static const uint32_t nand_ecc_low_table[16] = {
    UINT32_C(0x0000000),
    UINT32_C(0x05b6b3a),
    UINT32_C(0x0b6d674),
    UINT32_C(0x0edbd4e),
    UINT32_C(0x16dace8),
    UINT32_C(0x136c7d2),
    UINT32_C(0x1db7a9c),
    UINT32_C(0x18011a6),
    UINT32_C(0x2db59d0),
    UINT32_C(0x28032ea),
    UINT32_C(0x26d8fa4),
    UINT32_C(0x236e49e),
    UINT32_C(0x3b6f538),
    UINT32_C(0x3ed9e02),
    UINT32_C(0x300234c),
    UINT32_C(0x35b4876),
};
static const uint32_t nand_ecc_high_table[16] = {
    UINT32_C(0x0000000),
    UINT32_C(0x323f6f9),
    UINT32_C(0x0d2a8ab),
    UINT32_C(0x3f15e52),
    UINT32_C(0x1a55156),
    UINT32_C(0x286a7af),
    UINT32_C(0x177f9fd),
    UINT32_C(0x2540f04),
    UINT32_C(0x34aa2ac),
    UINT32_C(0x0695455),
    UINT32_C(0x3980a07),
    UINT32_C(0x0bbfcfe),
    UINT32_C(0x2eff3fa),
    UINT32_C(0x1cc0503),
    UINT32_C(0x23d5b51),
    UINT32_C(0x11eada8),
};
uint32_t nand_ecc_compute(const uint8_t page[NAND_RAW_PAGE_SIZE]) {
    uint32_t value = 0;
    for(unsigned byte = 0; byte < 524; ++byte) {
        unsigned index = (value ^ page[byte] ^ 0xffu) & 0xffu;
        value = (value >> 8) ^ nand_ecc_low_table[index & 15u] ^ nand_ecc_high_table[index >> 4];
    }
    /* J-Runner's calcecc consumes 0x1066 bits, or 524 full bytes plus the low
     * six bits of byte 524. The last 26 bits of the page hold the ECC itself. */
    for(unsigned bit = 0; bit < 6; ++bit) {
        value ^= (((uint32_t)page[524] ^ 0xffu) >> bit) & 1u;
        if(value & 1u) value ^= UINT32_C(0x6954559);
        value >>= 1;
    }
    return (~value) & UINT32_C(0x3ffffff);
}

bool nand_page_bad_marker(const uint8_t page[NAND_RAW_PAGE_SIZE], uint8_t layout) {
    if(!page || layout > 2) return true;
    return page[layout == 2 ? 512 : 517] != 0xff;
}

bool nand_ecc_valid(const uint8_t page[NAND_RAW_PAGE_SIZE]) {
    return ecc_stored(page) == nand_ecc_compute(page);
}

void nand_ecc_update(uint8_t page[NAND_RAW_PAGE_SIZE]) {
    ecc_store(page, nand_ecc_compute(page));
}

bool nand_page_patch(
    uint8_t page[NAND_RAW_PAGE_SIZE],
    size_t offset,
    const uint8_t* expected,
    const uint8_t* replacement,
    size_t length) {
    if(!page || !expected || !replacement || !length || offset >= NAND_DATA_PAGE_SIZE ||
       length > NAND_DATA_PAGE_SIZE - offset)
        return false;
    if(memcmp(page + offset, expected, length) != 0) return false;
    memcpy(page + offset, replacement, length);
    nand_ecc_update(page);
    return true;
}

static uint16_t be16(const uint8_t* p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}
static uint32_t be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
bool nand_header_parse(const uint8_t* data, size_t length, NandHeader* h) {
    if(!h) return false;
    memset(h, 0, sizeof(*h));
    if(!data || length < 0x80) return false;
    h->valid_magic = data[0] == 0xff && data[1] == 0x4f;
    if(!h->valid_magic) return false;
    h->build = be16(data + 2);
    h->qfe = be16(data + 4);
    h->flags = be16(data + 6);
    h->entry = be32(data + 8);
    h->header_size = be32(data + 12);
    h->smc_config_offset = be32(data + 0x74);
    h->smc_size = be32(data + 0x78);
    h->smc_offset = be32(data + 0x7c);
    return true;
}

bool nand_bootloader_parse(
    const uint8_t* data,
    size_t length,
    uint64_t offset,
    uint64_t data_bytes,
    NandBootloader* b) {
    if(!b) return false;
    memset(b, 0, sizeof(*b));
    if(!data || length < 16 || offset > data_bytes || data_bytes - offset < 16) return false;
    if((data[0] != 'C' && data[0] != 'S') || data[1] < 'B' || data[1] > 'G') return false;
    uint32_t size = be32(data + 12);
    if(size < 16 || size > UINT32_MAX - 15) return false;
    uint32_t aligned = (size + 15u) & ~15u;
    if(aligned > data_bytes - offset) return false;
    b->name[0] = (char)data[0];
    b->name[1] = (char)data[1];
    b->build = be16(data + 2);
    b->flags = be16(data + 6);
    b->entry = be32(data + 8);
    b->size = size;
    b->aligned_size = aligned;
    return true;
}

bool nand_smc_identify(const uint8_t* encrypted, size_t length, NandSmcInfo* info) {
    if(!info) return false;
    memset(info, 0, sizeof(*info));
    info->family_name = "Unknown";
    if(!encrypted || length < 0x103) return false;
    uint32_t keys[4] = {0x42, 0x75, 0x4e, 0x79};
    uint8_t metadata[3] = {0};
    for(size_t i = 0; i < 0x103; i++) {
        uint8_t decoded = encrypted[i] ^ (uint8_t)keys[i & 3];
        if(i >= 0x100) metadata[i - 0x100] = decoded;
        uint32_t mod = (uint32_t)encrypted[i] * 0xfb;
        keys[(i + 1) & 3] += mod;
        keys[(i + 2) & 3] += mod >> 8;
    }
    static const char* names[] = {
        "Unknown", "Xenon", "Zephyr", "Falcon", "Jasper", "Trinity", "Corona", "Winchester"};
    info->family = metadata[0] >> 4;
    info->major = metadata[1];
    info->minor = metadata[2];
    if(info->family == 0 || info->family >= sizeof(names) / sizeof(names[0])) return false;
    info->family_name = names[info->family];
    return true;
}

bool nand_smc_config_decode(
    const uint8_t* record,
    size_t bytes,
    uint8_t smc_family,
    NandSmcConfig* config) {
    if(!config) return false;
    memset(config, 0, sizeof(*config));
    if(!record || bytes != NAND_SMC_CONFIG_RECORD_BYTES || !smc_family || smc_family > 6)
        return false;
    if(record[0x0e] != (smc_family <= 4 ? 4 : 5)) return false;
    uint32_t sum = 0;
    for(unsigned i = 0x10; i < 0x10c; ++i)
        sum += record[i];
    uint16_t checksum = (uint16_t)((uint16_t)record[0] | (uint16_t)record[1] << 8);
    if(checksum != (uint16_t)~sum) return false;
    config->checksum = checksum;
    config->structure = record[0x0e];
    config->config = record[0x0f];
    config->clock = record[0x10];
    config->cpu_fan = record[0x11];
    config->gpu_fan = record[0x12];
    memcpy(config->thermal, record + 0x29, sizeof(config->thermal));
    config->game_region = record[0x22c];
    config->video_region = record[0x22d];
    config->dvd_region = record[0x237];
    memcpy(config->version, record + 0x204, sizeof(config->version));
    memcpy(config->reset, record + 0x238, sizeof(config->reset));
    memcpy(config->flags, record + 0x23c, sizeof(config->flags));
    return true;
}
