// Copyright (C) 2026 HedgDifuse
// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * flipper-doom: the WAD read straight from the SD card's sectors.
 *
 * Every page the engine pages in was a file API read: a message to the
 * storage thread, FatFs seeking in the file, then the HAL. The HAL's own
 * single sector read would be quicker but goes through a sector cache shared
 * with the storage thread without any locking, so a read here could hand
 * FatFs a torn sector. Instead this sends CMD17 itself on the SD card's bus
 * (held for the whole command, so the firmware's commands never interleave)
 * and reads one 512-byte block, cache-free.
 *
 * Where the file lies is found once: the partition (MBR or none), FAT32 or
 * exFAT, the directories down to the file, its cluster chain as a few runs of
 * sectors. Then some sectors are read both ways and compared; any difference
 * and the file API stays in charge. Nothing is ever written.
 */

#include "rawsd.h"

#include <furi.h>
#include <furi_hal.h>
#include <string.h>

#define SECTOR                  512
#define CMD17_READ_SINGLE_BLOCK 17

static RawMap raw;
#if defined RAWSD_FIND || !defined FZ_RAM_BUILD
static uint8_t sector_buf[SECTOR]; // for reads that do not cover a whole sector
#endif

// ---- the card ---------------------------------------------------------------

static uint8_t spi_byte(const FuriHalSpiBusHandle* h, uint8_t out) {
    uint8_t in = 0xff;
    furi_hal_spi_bus_trx(h, &out, &in, 1, 10);
    return in;
}

static bool card_read(uint32_t lba, uint8_t* buf) {
    const FuriHalSpiBusHandle* h = &furi_hal_spi_bus_handle_sd_fast;
    const uint32_t arg = raw.high_capacity ? lba : lba * SECTOR;
    const uint8_t cmd[6] = {
        0x40 | CMD17_READ_SINGLE_BLOCK, arg >> 24, arg >> 16, arg >> 8, arg, 0xff};
    bool ok = false;

    furi_hal_spi_acquire(h); // selects the card (CS low)
    // as the firmware does: deselected, a dummy byte, selected with a guard time
    furi_hal_gpio_write(h->cs, true);
    spi_byte(h, 0xff);
    furi_hal_gpio_write(h->cs, false);
    furi_delay_us(10);
    // a card still busy (programming what the storage thread just wrote)
    // holds its output low; wait for it to be ready, up to 100 ms
    const uint32_t ready_from = furi_get_tick();
    while(spi_byte(h, 0xff) != 0xff)
        if(furi_get_tick() - ready_from > furi_ms_to_ticks(100)) goto done;

    furi_hal_spi_bus_tx(h, cmd, sizeof(cmd), 10);
    uint8_t r1 = 0xff;
    for(int i = 0; i < 8 && r1 == 0xff; i++)
        r1 = spi_byte(h, 0xff);
    if(r1 == 0x00) {
        // the data token, within 100 ms
        const uint32_t start = furi_get_tick();
        uint8_t token = 0xff;
        while(token == 0xff && furi_get_tick() - start < furi_ms_to_ticks(100))
            token = spi_byte(h, 0xff);
        if(token == 0xfe) {
            furi_hal_spi_bus_trx(h, NULL, buf, SECTOR, 50); // sends 0xff
            spi_byte(h, 0xff); // the CRC, not checked (the firmware does not either)
            spi_byte(h, 0xff);
            ok = true;
        }
    }

done:
    furi_hal_gpio_write(h->cs, true);
    spi_byte(h, 0xff); // clocks after deselecting, as the card wants
    furi_hal_spi_release(h);
    return ok;
}

static uint32_t file_lba(uint32_t sector) {
    for(int i = 0; i < raw.run_count; i++)
        if(sector >= raw.runs[i].first && sector < raw.runs[i].first + raw.runs[i].count)
            return raw.runs[i].lba + sector - raw.runs[i].first;
    return UINT32_MAX;
}

#if defined RAWSD_FIND
// ---- the file system ----------------------------------------------------------

typedef struct {
    bool exfat;
    uint32_t fat_lba;
    uint32_t data_lba; // cluster 2
    uint8_t spc_shift; // sectors per cluster, as a power of two
    uint32_t root_cluster;
} Fs;

static uint16_t le16(const uint8_t* p) {
    return p[0] | p[1] << 8;
}

static uint32_t le32(const uint8_t* p) {
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t cluster_lba(const Fs* fs, uint32_t cluster) {
    return fs->data_lba + ((cluster - 2) << fs->spc_shift);
}

// the next cluster of a chain, 0 at its end or on an error
static uint32_t fat_next(const Fs* fs, uint8_t* buf, uint32_t cluster) {
    if(!card_read(fs->fat_lba + cluster * 4 / SECTOR, buf)) return 0;
    const uint32_t next = le32(buf + cluster * 4 % SECTOR) & (fs->exfat ? 0xffffffff : 0x0fffffff);
    if(next < 2 || next >= (fs->exfat ? 0xfffffff7 : 0x0ffffff7)) return 0;
    return next;
}

static int lower(int c) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static bool name_equal(const char* a, const uint16_t* b, size_t b_len) {
    if(strlen(a) != b_len) return false;
    for(size_t i = 0; i < b_len; i++)
        if(b[i] > 127 || lower(a[i]) != lower(b[i])) return false;
    return true;
}

typedef struct {
    uint32_t cluster;
    uint32_t size;
    bool contiguous; // exFAT NoFatChain: no FAT chain, the clusters follow on
    bool directory;
} Entry;

// walks the directory at `dir` (its clusters, by the FAT unless contiguous
// with `dir_size` bytes) for `name`
static bool find(const Fs* fs, uint8_t* buf, const Entry* dir, const char* name, Entry* found) {
    uint16_t lfn[256];
    size_t lfn_len = 0;
    bool lfn_ok = false;
    Entry pending = {0}; // exFAT: the file entry before its name entries
    int exfat_names = 0;
    size_t exfat_len = 0;

    uint32_t cluster = dir->cluster;
    uint32_t left = dir->contiguous ? (dir->size + SECTOR - 1) / SECTOR : UINT32_MAX;
    for(int clusters = 0; cluster && clusters < 4096; clusters++) {
        for(uint32_t s = 0; s < (1u << fs->spc_shift) && left; s++, left--) {
            if(!card_read(cluster_lba(fs, cluster) + s, buf)) return false;
            for(int e = 0; e < SECTOR; e += 32) {
                const uint8_t* d = buf + e;
                if(!fs->exfat) {
                    if(d[0] == 0) return false; // the end of the directory
                    if(d[0] == 0xe5) {
                        lfn_ok = false;
                        continue;
                    }
                    if(d[11] == 0x0f) { // a long name piece, last one first
                        const int seq = d[0] & 0x1f;
                        if(d[0] & 0x40) {
                            lfn_len = 0;
                            lfn_ok = true;
                        }
                        static const uint8_t at[13] = {
                            1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
                        for(int k = 0; k < 13 && seq > 0 && (seq - 1) * 13 + k < 255; k++) {
                            const uint16_t ch = le16(d + at[k]);
                            if(ch == 0 || ch == 0xffff) continue;
                            lfn[(seq - 1) * 13 + k] = ch;
                            if((size_t)((seq - 1) * 13 + k + 1) > lfn_len)
                                lfn_len = (seq - 1) * 13 + k + 1;
                        }
                        continue;
                    }
                    // a short entry: its long name, if any, or the 8.3 one
                    uint16_t short_name[13];
                    size_t n = 0;
                    for(int k = 0; k < 8 && d[k] != ' '; k++)
                        short_name[n++] = d[k];
                    if(d[8] != ' ') {
                        short_name[n++] = '.';
                        for(int k = 8; k < 11 && d[k] != ' '; k++)
                            short_name[n++] = d[k];
                    }
                    const bool match = (lfn_ok && name_equal(name, lfn, lfn_len)) ||
                                       name_equal(name, short_name, n);
                    lfn_ok = false;
                    if(match && !(d[11] & 0x08)) {
                        found->cluster = (uint32_t)le16(d + 20) << 16 | le16(d + 26);
                        found->size = le32(d + 28);
                        found->contiguous = false;
                        found->directory = d[11] & 0x10;
                        return true;
                    }
                } else {
                    const uint8_t type = d[0];
                    if(type == 0) return false;
                    if(type == 0x85) { // a file: stream and name entries follow
                        pending.directory = le16(d + 4) & 0x10;
                        exfat_names = -1;
                    } else if(type == 0xc0 && exfat_names == -1) {
                        pending.contiguous = d[1] & 0x02;
                        exfat_len = d[3];
                        pending.cluster = le32(d + 20);
                        pending.size = le32(d + 24); // the WAD is far below 4 GB
                        if(le32(d + 28)) pending.size = UINT32_MAX;
                        lfn_len = 0;
                        exfat_names = 0;
                    } else if(type == 0xc1 && exfat_names >= 0) {
                        for(int k = 0; k < 15 && lfn_len < exfat_len && lfn_len < 255; k++)
                            lfn[lfn_len++] = le16(d + 2 + 2 * k);
                        if(lfn_len == exfat_len) {
                            exfat_names = -2;
                            if(name_equal(name, lfn, lfn_len)) {
                                *found = pending;
                                return true;
                            }
                        }
                    } else
                        exfat_names = -2;
                }
            }
        }
        if(!left) return false;
        cluster = dir->contiguous ? cluster + 1 : fat_next(fs, buf, cluster);
    }
    return false;
}

static bool mount(Fs* fs, uint8_t* buf, char* why, size_t why_size) {
    uint32_t part = 0;
    if(!card_read(0, buf) || le16(buf + 510) != 0xaa55) {
        snprintf(why, why_size, "no boot sector");
        return false;
    }
    const bool is_exfat = memcmp(buf + 3, "EXFAT   ", 8) == 0,
               is_fat32 = memcmp(buf + 82, "FAT32   ", 8) == 0;
    if(!is_exfat && !is_fat32) { // a partition table: the first partition
        part = le32(buf + 0x1be + 8);
        if(!part || !card_read(part, buf) || le16(buf + 510) != 0xaa55) {
            snprintf(why, why_size, "no partition");
            return false;
        }
    }
    if(memcmp(buf + 3, "EXFAT   ", 8) == 0) {
        if(buf[108] != 9) {
            snprintf(why, why_size, "exFAT sector size %d", 1 << buf[108]);
            return false;
        }
        fs->exfat = true;
        fs->fat_lba = part + le32(buf + 80);
        fs->data_lba = part + le32(buf + 88);
        fs->spc_shift = buf[109];
        fs->root_cluster = le32(buf + 96);
        return true;
    }
    if(memcmp(buf + 82, "FAT32   ", 8) == 0) {
        const uint8_t spc = buf[13];
        if(le16(buf + 11) != SECTOR || !spc || (spc & (spc - 1))) {
            snprintf(why, why_size, "FAT32 geometry");
            return false;
        }
        fs->exfat = false;
        fs->fat_lba = part + le16(buf + 14);
        fs->data_lba = fs->fat_lba + buf[16] * le32(buf + 36);
        fs->spc_shift = __builtin_ctz(spc);
        fs->root_cluster = le32(buf + 44);
        return true;
    }
    snprintf(why, why_size, "not FAT32 or exFAT");
    return false;
}

// the cluster chain as runs of consecutive sectors
static bool map_file(const Fs* fs, uint8_t* buf, const Entry* file, char* why, size_t why_size) {
    const uint32_t sectors = (file->size + SECTOR - 1) / SECTOR;
    const uint32_t per_cluster = 1u << fs->spc_shift;
    raw.run_count = 0;
    uint32_t cluster = file->cluster, done = 0;
    while(done < sectors) {
        if(cluster < 2) {
            snprintf(why, why_size, "chain ends at %lu of %lu", done, sectors);
            return false;
        }
        const uint32_t lba = cluster_lba(fs, cluster);
        const uint32_t n = sectors - done < per_cluster ? sectors - done : per_cluster;
        typeof(raw.runs[0])* last = raw.run_count ? &raw.runs[raw.run_count - 1] : NULL;
        if(last && last->lba + last->count == lba)
            last->count += n;
        else if(raw.run_count < RAWSD_RUNS)
            raw.runs[raw.run_count++] =
                (typeof(raw.runs[0])){.first = done, .lba = lba, .count = n};
        else {
            snprintf(why, why_size, "more than %d fragments", RAWSD_RUNS);
            return false;
        }
        done += n;
        if(done < sectors) cluster = file->contiguous ? cluster + 1 : fat_next(fs, buf, cluster);
    }
    return true;
}

static bool find_file(const char* path, File* file, char* why, size_t why_size) {
    memset(&raw, 0, sizeof(raw));
    FuriHalSdInfo info;
    if(furi_hal_sd_info(&info) != FuriStatusOk) {
        snprintf(why, why_size, "no card info");
        return false;
    }
    // cards above 2 GB are SDHC/SDXC: addressed by block
    raw.high_capacity = info.capacity > 2ULL * 1024 * 1024 * 1024;

    uint8_t* buf = sector_buf;
    Fs fs;
    if(!mount(&fs, buf, why, why_size)) return false;

    Entry entry = {.cluster = fs.root_cluster, .directory = true};
    char name[64];
    for(const char* p = path; *p;) {
        while(*p == '/')
            p++;
        const char* end = strchr(p, '/');
        const size_t len = end ? (size_t)(end - p) : strlen(p);
        if(!len) break;
        if(len >= sizeof(name) || !entry.directory) {
            snprintf(why, why_size, "bad path");
            return false;
        }
        memcpy(name, p, len);
        name[len] = 0;
        Entry next;
        if(!find(&fs, buf, &entry, name, &next)) {
            snprintf(why, why_size, "%s not found", name);
            return false;
        }
        entry = next;
        p += len;
    }
    if(entry.directory || entry.size != storage_file_size(file)) {
        snprintf(
            why,
            why_size,
            "size %lu, file API says %lu",
            entry.size,
            (uint32_t)storage_file_size(file));
        return false;
    }
    raw.size = entry.size;
    if(!map_file(&fs, buf, &entry, why, why_size)) return false;

    // a few sectors both ways: any difference and this is not used
    uint8_t check[SECTOR];
    const uint32_t sectors = (raw.size + SECTOR - 1) / SECTOR;
    const uint32_t probes[] = {0, 1, sectors / 3, sectors / 2, sectors * 2 / 3, sectors - 1};
    for(size_t i = 0; i < COUNT_OF(probes); i++) {
        const uint32_t pos = probes[i] * SECTOR;
        const uint16_t len = raw.size - pos < SECTOR ? raw.size - pos : SECTOR;
        if(!storage_file_seek(file, pos, true) || storage_file_read(file, check, len) != len ||
           !card_read(file_lba(probes[i]), buf) || memcmp(check, buf, len) != 0) {
            snprintf(why, why_size, "sector %lu differs", probes[i]);
            return false;
        }
    }
    snprintf(
        why,
        why_size,
        "%s, %s, %u runs",
        fs.exfat ? "exFAT" : "FAT32",
        raw.high_capacity ? "SDHC" : "SDSC",
        raw.run_count);
    return true;
}

bool rawsd_find(const char* path, File* file, RawMap* map, char* why, size_t why_size) {
    const bool ok = find_file(path, file, why, why_size);
    if(ok)
        *map = raw;
    else
        map->size = 0;
    return ok;
}
#else
void rawsd_use(const RawMap* map) {
    if(map)
        raw = *map;
    else
        raw.size = 0;
}

bool rawsd_read(uint32_t pos, void* dest, uint16_t length) {
    if(pos + length > raw.size) return false;
    uint8_t* d = dest;
    while(length) {
        const uint32_t sector = pos / SECTOR, within = pos % SECTOR;
        const uint16_t n = SECTOR - within < length ? SECTOR - within : length;
        const uint32_t lba = file_lba(sector);
        if(lba == UINT32_MAX) return false;
        if(n == SECTOR) {
            if(!card_read(lba, d)) return false;
        } else {
#if defined FZ_RAM_BUILD
            return false;
#else
            if(!card_read(lba, sector_buf)) return false;
            memcpy(d, sector_buf + within, n);
#endif
        }
        d += n;
        pos += n;
        length -= n;
    }
    return true;
}
#endif
