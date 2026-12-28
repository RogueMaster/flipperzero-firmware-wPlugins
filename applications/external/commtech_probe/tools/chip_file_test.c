/* Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only */
/* PC test for app/chip_file.c. Takes any file as the chip's bits (random data will do; at most its first
 * 2,028 bytes are used), makes a saved chip of it with and without an ID, and checks that it reads back the
 * same and that any damage is noticed. From the repository's folder:
 *   cc -Iapp tools/chip_file_test.c app/chip_file.c app/d6.c -o chip_file_test
 *   ./chip_file_test README.md */
#include <stdio.h>
#include <string.h>
#include "chip_file.h"
#include "d6.h"

static uint8_t bits[4096], file[4096];
#define CHECK(c)                                  \
    do {                                          \
        if(!(c)) {                                \
            printf("FAIL %s: %s\n", argv[1], #c); \
            return 1;                             \
        }                                         \
    } while(0)

static bool valid(const uint8_t* f, uint32_t size, ChipFileInfo* i) {
    return chip_file_parse(f, size, i) &&
           chip_file_crc(
               chip_file_crc(0, f, 8), f + CHIP_FILE_CRC_FROM, size - CHIP_FILE_CRC_FROM) ==
               i->crc;
}

int main(int argc, char** argv) {
    if(argc < 2) return 2;
    FILE* f = fopen(argv[1], "rb");
    if(!f) return 2;
    const uint32_t bytes = (uint32_t)fread(bits, 1, chip_file_bytes(CHIP_FILE_MAX_BITS), f);
    fclose(f);
    uint32_t nbits = bytes * 8;
    if(nbits > CHIP_FILE_MAX_BITS) nbits = CHIP_FILE_MAX_BITS;
    CHECK(chip_file_crc(0, (const uint8_t*)"123456789", 9) == 0xCBF43926);
    static const uint8_t id[CHIP_ID_BYTES] = {
        0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD} /* invented */;
    ChipFileInfo i;
    D6Phrase a[D6_MAX_PHRASES], c[D6_MAX_PHRASES];
    uint32_t na = 0, size = 0;
    for(int with_id = 1; with_id >= 0; with_id--) { /* CTC2, then CTC1 */
        const uint32_t head = chip_file_header(file, bits, nbits, 1000, with_id ? id : NULL);
        CHECK(head == (with_id ? 24 : 16) && memcmp(file, with_id ? "CTC2" : "CTC1", 4) == 0);
        memcpy(file + head, bits, bytes);
        size = head + bytes;
        CHECK(valid(file, size, &i) && i.nbits == nbits && i.quality == 1000 && i.header == head);
        CHECK(i.has_id == (with_id == 1) && (!with_id || memcmp(i.id, id, sizeof(id)) == 0));
        CHECK(!valid(file, size - 1, &i)); /* cut short */
        CHECK(!valid(file, 5, &i));
        for(uint32_t b = 0; b < size * 8; b += 7) { /* any flipped bit (bar the reserved bytes) */
            if(b / 8 >= 12 && b / 8 < 16) continue;
            file[b / 8] ^= 1 << (b % 8);
            CHECK(!valid(file, size, &i));
            file[b / 8] ^= 1 << (b % 8);
        }
        CHECK(valid(file, size, &i));
        na = d6_find_phrases(bits, nbits, a, D6_MAX_PHRASES);
        const uint32_t nc = d6_find_phrases(file + i.header, i.nbits, c, D6_MAX_PHRASES);
        CHECK(na == nc);
        for(uint32_t k = 0; k < na; k++)
            CHECK(a[k].start == c[k].start && a[k].end == c[k].end);
    }
    printf("ok %u bits %u phrases\n", nbits, na);
    return 0;
}
