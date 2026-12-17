// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define NAND_BUS_PAGE_SIZE      528u
#define NAND_BUS_ERROR_INACTIVE 0x80000000u
#define NAND_BUS_ERROR_TIMEOUT  0x40000000u
#define NAND_BUS_ERROR_CONFIG   0x20000000u
#define NAND_BUS_ERROR_ADDRESS  0x10000000u

typedef struct {
    bool active;
    bool emmc;
    uint32_t status;
    uint32_t config;
} NandBus;

bool nand_bus_open(NandBus* bus, uint32_t* config);
void nand_bus_close(NandBus* bus);
bool nand_bus_read_page(NandBus* bus, uint32_t page, uint8_t data[528]);
// eMMC uses only the first 512 bytes; reads fill the remaining 16 with FF.
// This backend deliberately restricts eMMC access to the 48 MiB system region.
bool nand_bus_erase_block(NandBus* bus, uint32_t page);
// Does not erase: caller must erase the containing block and restore all pages.
bool nand_bus_write_page(NandBus* bus, uint32_t page, const uint8_t data[528]);
