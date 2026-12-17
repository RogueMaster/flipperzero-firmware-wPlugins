/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NAND_DATA_PAGE_SIZE 512u
#define NAND_RAW_PAGE_SIZE  528u

typedef enum {
    NandImageUnknown = 0,
    NandImageRaw,
    NandImageDataOnly
} NandImageFormat;
typedef struct {
    NandImageFormat format;
    uint64_t data_bytes;
    uint64_t file_bytes;
    uint32_t pages;
    const char* label;
} NandImageInfo;

typedef struct {
    uint32_t flash_config;
    uint64_t data_bytes;
    uint32_t pages;
    uint32_t pages_per_block;
    uint8_t spare_layout;
    const char* label;
} NandGeometry;

typedef struct {
    bool valid_magic;
    uint16_t build, qfe, flags;
    uint32_t entry, header_size;
    uint32_t smc_config_offset, smc_size, smc_offset;
} NandHeader;

/* Size classification only: this does not identify a console or validate content. */
bool nand_image_detect(uint64_t file_bytes, NandImageInfo* info);
/* Unknown configs, including the eMMC sentinel C0462002, are rejected. */
bool nand_geometry_from_config(uint32_t config, NandGeometry* geometry);
/* Marker offsets per J-Runner BadBlock.cs; invalid layout fails closed. */
bool nand_page_bad_marker(const uint8_t page[NAND_RAW_PAGE_SIZE], uint8_t spare_layout);
/* 26 ECC bits cover data and the first 102 spare bits. Never correct data errors. */
uint32_t nand_ecc_compute(const uint8_t page[NAND_RAW_PAGE_SIZE]);
bool nand_ecc_valid(const uint8_t page[NAND_RAW_PAGE_SIZE]);
void nand_ecc_update(uint8_t page[NAND_RAW_PAGE_SIZE]);
typedef enum {
    NandPagesEdit,
    NandPagesCheckEcc,
    NandPagesRebuildEcc
} NandPageOperation;
/* Process a contiguous batch in place. Editing touches just the selected byte
 * and its raw page ECC; it does not scan unrelated pages. Check/rebuild count
 * pre-existing parity mismatches and preserve all-FF pages. Invalid arguments
 * leave the buffer and mismatch output unchanged. */
bool nand_pages_process(
    uint8_t* data,
    size_t bytes,
    NandImageFormat format,
    uint32_t first_page,
    NandPageOperation operation,
    uint32_t edit_offset,
    uint8_t value,
    uint32_t* mismatches);
/* Compact complete 512+16 raw pages in place. No ECC check, correction or remap.
 * Returns payload byte count, or zero without mutation for invalid input. */
size_t nand_pages_strip_spare(uint8_t* data, size_t bytes);
/* Bounds checked; expected points to bytes that must match before the edit. */
bool nand_page_patch(
    uint8_t page[NAND_RAW_PAGE_SIZE],
    size_t data_offset,
    const uint8_t* expected,
    const uint8_t* replacement,
    size_t length);
/* Reads only the first 128 contiguous data bytes; BE fields per BLDR_FLASH. */
bool nand_header_parse(const uint8_t* data, size_t length, NandHeader* header);

typedef struct {
    char name[3];
    uint16_t build, flags;
    uint32_t entry, size, aligned_size;
} NandBootloader;
/* Parse a retail/dev bootloader header and bound its aligned extent to the image. */
bool nand_bootloader_parse(
    const uint8_t* data,
    size_t length,
    uint64_t offset,
    uint64_t data_bytes,
    NandBootloader* bootloader);

typedef struct {
    uint8_t family, major, minor;
    const char* family_name;
} NandSmcInfo;
/* SMC metadata only. Fixed-key decode is not authentication of the image. */
bool nand_smc_identify(const uint8_t* encrypted, size_t length, NandSmcInfo* info);

#define NAND_SMC_CONFIG_RECORD_BYTES 1024u
typedef struct {
    uint16_t checksum;
    uint8_t structure, config, clock, cpu_fan, gpu_fan;
    uint8_t thermal[6], game_region, video_region, dvd_region;
    uint8_t version[4], reset[4], flags[4];
} NandSmcConfig;
/* One exact, active logical record, after mapped/ECC-checked extraction.
 * Known phat families 1..4 require structure 4; Trinity/Corona 5..6 require 5.
 * Checks the LE complement checksum over [0x10,0x10c), following upstream
 * J-Runner calcConfigSum + editConfigValues' byte reversal. Fields are raw
 * decoded bytes, without thermal/calibration interpretation. The checksum
 * does not authenticate the source or cover all extended fields. No editing,
 * RSA verification, original-console identity or calibration claim. Output is
 * cleared on refusal; input remains immutable. No allocation or I/O. */
bool nand_smc_config_decode(
    const uint8_t* record,
    size_t bytes,
    uint8_t smc_family,
    NandSmcConfig* config);
