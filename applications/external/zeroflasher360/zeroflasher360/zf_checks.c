/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_checks.h"
#include "../app/nand_backup_name.h"
#include "../app/nand_page_buffer.h"
#include "../app/nand_sha256.h"
#include <stdio.h>
#include <string.h>

bool zf_meter_update(
    ZfMeter* m,
    bool restart,
    uint32_t now,
    uint32_t hz,
    uint32_t done,
    uint32_t total,
    unsigned unit) {
    if(!hz) return false;
    if(restart || done < m->last || m->total != total) {
        *m = (ZfMeter){.started = now, .updated = now, .total = total, .origin = done};
    } else if(now - m->updated < hz / 4 && (!total || done != total))
        return false;
    m->last = done;
    m->updated = now;
    uint32_t ticks = now - m->started;
    m->elapsed = ticks / hz;
    uint32_t measured = done - m->origin;
    m->rate = measured && ticks >= hz / 2 && ticks && unit;
    m->eta = m->rate && total && done <= total;
    if(m->rate) m->kib = (uint64_t)measured * unit * hz / ticks / 1024;
    if(m->eta) {
        uint64_t left = (uint64_t)(total - done) * ticks / measured;
        m->remaining = (left + hz - 1) / hz;
    }
    return true;
}

/* Only measured work contributes. Ignore dialog waits, source selection
 * and retries. The three publication passes copy and rehash both files. */
void zf_forecast_stage(ZfForecast* f, const char* old, const ZfMeter* m, const char* stage) {
    if(old && m->rate && m->total && m->elapsed) {
        uint32_t t = m->elapsed;
        if(!strcmp(old, "Save full backup"))
            f->save = t;
        else if(!strcmp(old, "Second backup read") || !strcmp(old, "Recheck backup"))
            f->read = t;
        else if(!strcmp(old, "Verify published file"))
            f->sd = t;
        else if(!strcmp(old, "Validate source"))
            f->validate = t;
        else if(!strcmp(old, "Compare blocks"))
            f->compare = t;
    }
    if(!strcmp(stage, "Save full backup")) f->publication = 0;
    if(!strcmp(stage, "Verify published file")) ++f->publication;
    if(f->writing && !strcmp(stage, "Validate source")) ++f->validation;
}

uint32_t zf_forecast_write(ZfForecast* f, uint32_t changed, uint32_t units) {
    if(!units || changed > units) return 0;
    f->validation = 0;
    f->writing = true;
    if(!f->read) f->read = f->save;
    if(!f->read) return 0;
    if(!f->sd) f->sd = f->validate;
    if(!f->validate) f->validate = f->sd;
    /* Before programming, model each changed unit as a write plus read.
     * Replace that approximation with observed program throughput in flight. */
    f->program = changed ? f->compare + ((uint64_t)2 * f->read * changed + units - 1) / units : 0;
    return 3 * f->validate + 2 * f->read + f->program + f->sd;
}

void zf_forecast_apply(const ZfForecast* f, const char* stage, ZfMeter* m) {
    if(!m->eta || m->last >= m->total) return;
    uint32_t extra = 0;
    uint32_t pass = m->elapsed + m->remaining;
    if(!strcmp(stage, "Save full backup"))
        extra = pass + 3 * (f->sd ? f->sd : f->validate ? f->validate : pass);
    else if(!strcmp(stage, "Second backup read"))
        extra = 3 * (f->sd ? f->sd : f->validate ? f->validate : pass);
    else if(!strcmp(stage, "Verify published file") && f->publication < 3)
        extra = (3 - f->publication) * pass;
    else if(f->writing) {
        uint32_t tail = f->validate + f->sd;
        if(!strcmp(stage, "Validate source")) {
            if(f->validation == 1)
                extra = 2 * f->read + f->program + f->validate + tail;
            else if(f->validation == 2)
                extra = f->program + f->read + tail;
            else
                extra = f->sd;
        } else if(!strcmp(stage, "Recheck backup"))
            extra = f->validate + f->program + pass + tail;
        else if(!strcmp(stage, "Program console image"))
            extra = f->read + tail;
        else if(!strcmp(stage, "Verify entire target"))
            extra = tail;
    }
    m->projected = extra != 0;
    m->remaining += extra;
}

uint64_t zf_space_needed(uint32_t pages, unsigned sector, bool pc_write) {
    /* The exclusive publication copy overlaps the stage. USB undo begins
     * after publication and can add 36 bytes per sector on eMMC. */
    uint64_t image = (uint64_t)pages * sector;
    return 2 * image + (1u << 20) + (pc_write ? 36ull * pages : 0);
}

static bool read_at(File* file, uint32_t offset, void* data, size_t n) {
    return storage_file_seek(file, offset, true) && storage_file_get_error(file) == FSE_OK &&
           storage_file_read(file, data, n) == n && storage_file_get_error(file) == FSE_OK;
}

static bool sample(void* ctx, uint32_t offset, void* data, size_t n) {
    return read_at(ctx, offset, data, n);
}

static bool sized(File* file, uint64_t bytes) {
    return storage_file_size(file) == bytes && storage_file_get_error(file) == FSE_OK;
}

/* J-Runner BadBlock.checkifremapped uses the first/last spare of the
 * system reserve. Only flag candidates with matching IDs and intact ECC. */
static void map_page(ZfMap* m, const ZfProbe* p, unsigned at, const uint8_t* raw, bool ecc) {
    unsigned id = at / m->block_pages, pos = at % m->block_pages;
    uint8_t* flags = &m->flags[id];
    if(!ecc) {
        *flags |= ZfEcc;
        ++m->ecc_pages;
    }
    if(m->logical) return;
    if((p->layout != 2 || pos < 2) && nand_page_bad_marker(raw, p->layout)) *flags |= ZfBad;
    unsigned end = p->layout == 2 ? 0x200 : 0x400;
    if(id < end - 32 || id >= end) return;
    unsigned offset = p->layout ? 513 : 512;
    unsigned from = raw[offset] | ((raw[offset + 1] & 15u) << 8);
    if(!pos) m->candidate = from;
    if(pos + 1 == m->block_pages && from == m->candidate && from < end - 32 &&
       (m->flags[from] & ZfBad) && !(*flags & (ZfBad | ZfEcc)))
        *flags |= ZfRemap;
}

static bool open_sample(File* in, const char* path, uint64_t size, ZfProbe* p) {
    return storage_file_open(in, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
           storage_file_get_error(in) == FSE_OK && sized(in, size) &&
           zf_probe(sample, in, size, p) && storage_file_seek(in, 0, true) &&
           storage_file_get_error(in) == FSE_OK;
}

/* Compare paired CF/CG builds by slot. Never infer the active kernel. */
static const char* kernel_slots(const ZfProbe* a, const ZfProbe* b) {
    bool pair = false;
    for(unsigned i = 0; i < 2; ++i) {
        if(!a->cf[i] && !a->cg[i] && !b->cf[i] && !b->cg[i]) continue;
        if(!a->cf[i] || !b->cf[i] || a->cf[i] != a->cg[i] || b->cf[i] != b->cg[i])
            return "unknown";
        if(a->cf[i] != b->cf[i]) return "different";
        pair = true;
    }
    return pair ? "match" : "unknown";
}

static ZF_CHECK_CODE const char* analyze(
    Storage* storage,
    const ZfFile* file,
    ZfScan* result,
    NandBackupProgress progress,
    void* context,
    ZfMap* map,
    const char* other) {
    *result = (ZfScan){0};
    File* in = storage_file_alloc(storage);
    if(!in) return "Low RAM. Restart app.";
    uint64_t size = file->probe.image.file_bytes;
    ZfProbe probe, peer;
    const char* error = "Incomplete SD read.\nReopen the image.";
    bool ok = open_sample(in, file->path, size, &probe);
    File* second = NULL;
    if(ok && other) {
        second = storage_file_alloc(storage);
        ok = second && open_sample(second, other, size, &peer);
        if(!ok)
            error = second && storage_file_is_open(second) && storage_file_size(second) != size &&
                            storage_file_get_error(second) == FSE_OK ?
                        "File sizes differ.\nPick equal sizes." :
                        "Reopen second file.\nCheck the SD card.";
        else if(probe.have_layout && peer.have_layout && probe.layout != peer.layout) {
            ok = false;
            error = "Different layouts.";
        } else {
            map->kernel = kernel_slots(&probe, &peer);
            map->board = !probe.have_smc || !peer.have_smc   ? "unknown" :
                         probe.smc.family == peer.smc.family ? "match" :
                                                               "different";
        }
    }
    ZfScan scan = {0};
    NandSha256 hash;
    nand_sha256_init(&hash);
    uint8_t single[528], pair[528];
    uint32_t pages = ok ? probe.image.pages : 0, batch = 1;
    scan.raw = ok && probe.image.format == NandImageRaw;
    scan.layout_known = ok && probe.have_layout;
    scan.metadata = ok && probe.have_header && probe.have_smc && probe.boot_count;
    unsigned sector = scan.raw ? 528 : 512;
    unsigned block = (ok && probe.layout == 2) || pages > 4096u * 32 ? 256 : 32;
    if(ok && map) {
        map->layout = probe.layout;
        map->logical = !scan.raw || !scan.layout_known;
        map->block_pages = block;
        map->blocks = pages / block;
        map->flags = nand_optional_alloc_reserved(map->blocks, malloc, 3072);
        if(map->flags)
            memset(map->flags, 0, map->blocks);
        else {
            ok = false;
            error = "Low RAM. Close USB\nscreen sharing.";
        }
    }
    uint8_t ones[2] = {0}, zeros[2] = {0};
    bool same = true, readable = true;
    NandSha256 identity;
    nand_sha256_init(&identity);
    uint8_t* buffer = ok && pages ? nand_page_buffer_alloc(pages, sector, &batch) : NULL;
    if(buffer && second) batch /= 2;
    uint8_t* bytes = buffer ? buffer : single;
    uint8_t* right = buffer ? buffer + batch * sector : pair;
    const char* stage = other ? "Compare SD images" : map ? "Map SD image" : "Verify SD image";
    uint32_t last_bad = UINT32_MAX;
    bool cancelled = false;
    for(uint32_t page = 0; ok && page < pages; page += batch) {
        if(!(page % 32) && progress && !progress(context, stage, page, pages)) {
            cancelled = true;
            break;
        }
        uint32_t count = pages - page < batch ? pages - page : batch;
        uint32_t n = sector * count;
        ok = storage_file_read(in, bytes, n) == n && storage_file_get_error(in) == FSE_OK;
        if(ok && second)
            ok = storage_file_read(second, right, n) == n &&
                 storage_file_get_error(second) == FSE_OK;
        if(!ok) break;
        if(!map) nand_sha256_update(&hash, bytes, n);
        if(!scan.raw && !second) continue;
        for(unsigned i = 0; i < count; i++) {
            uint8_t* raw = bytes + i * sector;
            uint32_t at = page + i, id = at / block;
            bool valid = !scan.raw || nand_ecc_valid(raw);
            if(map && at >= 32 && at < 64) {
                if(!valid) readable = false;
                nand_sha256_update(&identity, raw, 512);
                for(unsigned j = 0; j < 512; ++j) {
                    ones[0] |= raw[j];
                    zeros[0] |= (uint8_t)~raw[j];
                }
            }
            if(second) {
                uint8_t* b = right + i * sector;
                if(memcmp(raw, b, sector)) {
                    if(!map->different_bytes) map->first_page = at;
                    map->flags[id] |= ZfChanged;
                    for(unsigned j = 0; j < sector; ++j) {
                        if(raw[j] == b[j]) continue;
                        ++map->different_bytes;
                        if(j >= 512) ++map->spare_bytes;
                    }
                }
                if(at >= 32 && at < 64) {
                    if(!valid || (scan.raw && !nand_ecc_valid(b))) readable = false;
                    if(memcmp(raw, b, 512)) same = false;
                    for(unsigned j = 0; j < 512; ++j) {
                        ones[1] |= b[j];
                        zeros[1] |= (uint8_t)~b[j];
                    }
                }
            }
            if(!scan.raw) continue;
            if(map) {
                map_page(map, &probe, at, raw, valid);
                continue;
            }
            if(!valid) ++scan.ecc_errors;
            if(scan.layout_known && id != last_bad && (block == 32 || at % block < 2) &&
               nand_page_bad_marker(raw, probe.layout)) {
                if(!scan.bad_blocks++) scan.first_bad = id;
                last_bad = id;
            }
        }
    }
    free(buffer);
    if(second) {
        ok = ok && sized(second, size);
        if(!storage_file_close(second) || storage_file_get_error(second) != FSE_OK) ok = false;
        storage_file_free(second);
    }
    ok = ok && sized(in, size);
    if(!storage_file_close(in) || storage_file_get_error(in) != FSE_OK) ok = false;
    storage_file_free(in);
    if(cancelled || (ok && progress && !progress(context, stage, pages, pages)))
        return "Scan cancelled.";
    if(!ok) return error;
    if(map) {
        nand_sha256_final(&identity, map->fingerprint);
        map->identified = readable && ones[0] && zeros[0];
        map->identity = !readable || !ones[0] || !zeros[0] || !ones[1] || !zeros[1] ? "unknown" :
                        same                                                        ? "match" :
                                                                                      "different";
        for(unsigned i = 0; i < map->blocks; ++i) {
            unsigned flags = map->flags[i];
            if(flags & ZfChanged) ++map->changed;
            if(flags & ZfRemap) ++map->remaps;
            if(flags & ZfBad) ++map->bad;
            if(flags & ZfEcc) ++map->errors;
        }
        return NULL;
    }
    nand_sha256_final(&hash, scan.digest);
    scan.receipt = file->action == ZfRestore;
    if(scan.receipt) scan.hash_match = zf_receipt_matches(storage, file, scan.digest);
    *result = scan;
    return NULL;
}

/* Two independent reads per page. Do not keep issuing commands after a
 * controller error. The caller owns flags on success, as for zf_map. */
const char* zf_live_health(
    ZfProbeRead read,
    void* ctx,
    uint32_t pages,
    uint8_t layout,
    ZfMap* map,
    NandBackupProgress progress,
    void* user) {
    unsigned sector = layout == 3 ? 512 : 528, block = layout == 2 ? 256 : 32;
    *map = (ZfMap){
        .logical = layout == 3, .blocks = pages / block, .layout = layout, .block_pages = block};
    if(layout > 3 || !pages || pages % block || pages > 1048576u) return "Unknown layout.";
    map->flags = nand_optional_alloc_reserved(map->blocks, malloc, 3072);
    if(!map->flags) return "Low RAM. Close USB.";
    memset(map->flags, 0, map->blocks);
    ZfProbe probe = {.layout = layout};
    const char* error = NULL;
    uint8_t a[528], b[528];
    for(uint32_t i = 0; i < pages; ++i) {
        if(!(i % 32) && progress && !progress(user, "Read twice", i, pages)) {
            error = "Check cancelled.";
            break;
        }
        if(!read(ctx, i * sector, a, sector) || !read(ctx, i * sector, b, sector)) {
            error = "Read failed.\nCheck standby, pins\nand wire length.";
            break;
        }
        if(memcmp(a, b, sector)) {
            if(!map->unstable++) map->first_unstable = i;
        }
        if(layout != 3) map_page(map, &probe, i, a, nand_ecc_valid(a) && nand_ecc_valid(b));
    }
    if(!error && progress && !progress(user, "Read twice", pages, pages))
        error = "Check cancelled.";
    if(error) {
        free(map->flags);
        *map = (ZfMap){0};
        return error;
    }
    for(unsigned i = 0; i < map->blocks; ++i) {
        if(map->flags[i] & ZfBad) ++map->bad;
        if(map->flags[i] & ZfRemap) ++map->remaps;
    }
    return NULL;
}

const char* zf_scan(
    Storage* storage,
    const ZfFile* file,
    ZfScan* result,
    NandBackupProgress progress,
    void* context) {
    return analyze(storage, file, result, progress, context, NULL, NULL);
}

const char* zf_map(
    Storage* storage,
    const ZfFile* file,
    const char* other,
    ZfMap* map,
    NandBackupProgress progress,
    void* context) {
    *map = (ZfMap){0};
    if(other && !strcmp(other, file->path)) return "Pick a second file.";
    ZfScan unused;
    const char* error = analyze(storage, file, &unused, progress, context, map, other);
    if(error) {
        free(map->flags);
        *map = (ZfMap){0};
    }
    return error;
}

#define GROUP ZF_ROOT "/Xbox-"
enum {
    GroupLength = ZfFolderSize - 1
};
bool zf_folder_path(const char* path) {
    return path && !strncmp(path, GROUP, sizeof(GROUP) - 1) && strlen(path) == GroupLength &&
           strspn(path + sizeof(GROUP) - 1, "0123456789abcdef") == 12;
}

ZF_CHECK_CODE static void identity_path(const uint8_t digest[32], char* folder);

ZF_CHECK_CODE static bool
    identity_read(ZfProbeRead read, void* ctx, unsigned sector, uint8_t digest[32]) {
    NandSha256 sha;
    nand_sha256_init(&sha);
    uint8_t data[528], ones = 0, zeros = 0;
    if(sector != 512 && sector != 528) return false;
    for(unsigned i = 32; i < 64; i++) {
        if(!read(ctx, i * sector, data, sector) || (sector == 528 && !nand_ecc_valid(data)))
            return false;
        nand_sha256_update(&sha, data, 512);
        for(unsigned j = 0; j < 512; j++) {
            ones |= data[j];
            zeros |= (uint8_t)~data[j];
        }
    }
    if(!ones || !zeros) return false;
    nand_sha256_final(&sha, digest);
    return true;
}

/* Hash only for grouping, never permission to restore. A missing or blank
 * region gets an independent flat backup rather than a shared identity. */
static bool
    folder_id(Storage* s, const char* stage, uint64_t size, unsigned sector, char* folder) {
    File* in = storage_file_alloc(s);
    if(!in) return false;
    bool ok = storage_file_open(in, stage, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_get_error(in) == FSE_OK && sized(in, size);
    uint8_t digest[32];
    ok = ok && identity_read(sample, in, sector, digest);
    if(!storage_file_close(in) || storage_file_get_error(in) != FSE_OK) ok = false;
    storage_file_free(in);
    if(!ok) return false;
    identity_path(digest, folder);
    return true;
}

ZF_CHECK_CODE static void identity_path(const uint8_t digest[32], char* folder) {
    strcpy(folder, GROUP);
    for(unsigned i = 0; i < 6; i++)
        snprintf(folder + sizeof(GROUP) - 1 + 2 * i, 3, "%02x", digest[i]);
}

bool zf_known_folder(
    Storage* s,
    ZfProbeRead read,
    void* ctx,
    unsigned sector,
    char folder[ZfFolderSize]) {
    uint8_t a[32], b[32];
    folder[0] = 0;
    if(!identity_read(read, ctx, sector, a) || !identity_read(read, ctx, sector, b) ||
       memcmp(a, b, sizeof(a)))
        return false;
    identity_path(a, folder);
    if(storage_dir_exists(s, folder)) return true;
    folder[0] = 0;
    return false;
}

bool zf_destination(Storage* s, const char* stage, uint64_t bytes, bool emmc, FuriString* final) {
    char dir[GroupLength + 1];
    bool grouped = folder_id(s, stage, bytes, emmc ? 512 : 528, dir);
    if(grouped) {
        storage_simply_mkdir(s, dir);
        if(!storage_dir_exists(s, dir)) return false;
    }
    for(unsigned i = 1; i <= 9999; i++) {
        if(!grouped)
            furi_string_printf(final, ZF_ROOT "/Unsorted-%04u", i);
        else if(i == 1)
            furi_string_printf(final, "%s/Original", dir);
        else
            furi_string_printf(final, "%s/Backup-%04u", dir, i);
        FS_Error status = nand_backup_name_status(s, furi_string_get_cstr(final), stage);
        if(status == FSE_OK) continue;
        if(status != FSE_NOT_EXIST) return false;
        furi_string_cat_str(final, emmc ? ".emmc" : ".nand");
        return true;
    }
    return false;
}

bool zf_folder_name(Storage* s, const char* folder, char* name, bool save) {
    if(!zf_folder_path(folder) || (save && !zf_valid_stem(name))) return false;
    char path[GroupLength + sizeof("/.zf-name")];
    snprintf(path, sizeof(path), "%s/.zf-name", folder);
    File* f = storage_file_alloc(s);
    if(!f) return false;
    bool ok = storage_file_open(
                  f,
                  path,
                  save ? FSAM_WRITE : FSAM_READ,
                  save ? FSOM_CREATE_ALWAYS : FSOM_OPEN_EXISTING) &&
              storage_file_get_error(f) == FSE_OK;
    if(ok && save) {
        size_t n = strlen(name);
        ok = storage_file_write(f, name, n) == n && storage_file_get_error(f) == FSE_OK &&
             storage_file_sync(f) && storage_file_get_error(f) == FSE_OK && sized(f, n);
    } else if(ok) {
        uint64_t n = storage_file_size(f);
        ok = storage_file_get_error(f) == FSE_OK && n && n <= ZfStemMax && read_at(f, 0, name, n);
        if(ok) {
            name[n] = 0;
            ok = strlen(name) == n && zf_valid_stem(name);
        }
    }
    if(!storage_file_close(f) || storage_file_get_error(f) != FSE_OK) ok = false;
    storage_file_free(f);
    return ok;
}

typedef struct {
    const NandProgramIo* io;
    unsigned sector;
} Target;
static bool target_read(void* ctx, uint32_t off, void* data, size_t bytes) {
    Target* t = ctx;
    uint8_t raw[528];
    while(bytes) {
        unsigned skip = off % t->sector;
        if(!t->io->read(t->io->context, NandProgramTarget, off - skip, raw, t->sector))
            return false;
        size_t n = t->sector - skip;
        if(n > bytes) n = bytes;
        memcpy(data, raw + skip, n);
        data = (uint8_t*)data + n;
        bytes -= n;
        off += n;
    }
    return true;
}

bool zf_target_info(const NandProgramIo* io, const NandProgramPlan* plan, ZfProbe* probe) {
    Target t = {io, plan->sector};
    return zf_probe(target_read, &t, (uint64_t)plan->total_pages * plan->sector, probe);
}
