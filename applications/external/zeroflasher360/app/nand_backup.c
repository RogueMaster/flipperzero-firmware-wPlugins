/* SPDX-License-Identifier: GPL-2.0-only */
#include "nand_backup.h"
#include "nand_backup_name.h"
#include "nand_sha256.h"
#include "nand_publish.h"
#include "nand_page_buffer.h"
#include <furi.h>
#include <string.h>
#include <stdlib.h>
#include "nand_paths.h"
#define ROOT ZF_DATA_DIR
static bool valid_backup_stem(const char* stem) {
    if(!stem || !*stem) return false;
    for(unsigned i = 0; stem[i]; ++i) {
        char c = stem[i];
        if(i >= 13 || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return false;
    }
    return true;
}
static bool labeled_destination(
    Storage* storage,
    const char* stage,
    const char* stem,
    bool emmc,
    FuriString* final) {
    for(unsigned i = 1; i < 10000; ++i) {
        furi_string_printf(final, ROOT "/%s_%04u", stem, i);
        FS_Error status = nand_backup_name_status(storage, furi_string_get_cstr(final), stage);
        if(status == FSE_OK) continue;
        if(status != FSE_NOT_EXIST) return false;
        furi_string_cat_str(final, emmc ? ".emmc" : ".nand");
        return true;
    }
    return false;
}
/* Bind a stage to this geometry and a nonblank console-specific sample.
 * The name is only a lookup hint. Recheck every saved byte before appending. */
static bool
    read_identity(NandBus* bus, uint32_t pages, uint32_t sector, uint8_t id[32], bool* usable) {
    NandSha256 hash;
    nand_sha256_init(&hash);
    uint32_t config = bus->config & ~8u;
    nand_sha256_update(&hash, &config, sizeof config);
    nand_sha256_update(&hash, &pages, sizeof pages);
    nand_sha256_update(&hash, &sector, sizeof sector);
    uint8_t raw[528], ones = 0, zeros = 0;
    for(unsigned i = 32; i < 64; ++i) {
        if(!nand_bus_read_page(bus, i, raw)) return false;
        nand_sha256_update(&hash, raw, sector);
        for(unsigned j = 0; j < 512; ++j) {
            ones |= raw[j];
            zeros |= (uint8_t)~raw[j];
        }
    }
    nand_sha256_final(&hash, id);
    *usable = ones && zeros;
    return true;
}

bool nand_read_prepare(
    Storage* storage,
    NandBus* bus,
    uint32_t pages,
    uint32_t sector,
    NandReadJob* job) {
    *job = (NandReadJob){.state = NandReadStorage};
    if(!bus->active || pages < 64 || sector != (bus->emmc ? 512u : 528u) ||
       pages > UINT32_MAX / sector)
        return false;
    uint8_t id[32], check[32];
    bool usable;
    if(!read_identity(bus, pages, sector, id, &usable) ||
       !read_identity(bus, pages, sector, check, &usable) || memcmp(id, check, sizeof id)) {
        job->state = NandReadBus;
        return false;
    }
    if(!usable) return true; /* Unidentified media can still start a fresh backup. */
    strcpy(job->stage, ROOT "/read-");
    char* p = job->stage + strlen(job->stage);
    const char hex[] = "0123456789abcdef";
    for(unsigned i = 0; i < 16; ++i) {
        *p++ = hex[id[i] >> 4];
        *p++ = hex[id[i] & 15];
    }
    strcpy(p, ".part");
    storage_simply_mkdir(storage, ROOT);
    FS_Error status = storage_common_stat(storage, job->stage, NULL);
    if(status == FSE_NOT_EXIST) return true;
    if(status != FSE_OK) return false;
    File* file = storage_file_alloc(storage);
    if(!file) return false;
    bool ok = storage_file_open(file, job->stage, FSAM_READ, FSOM_OPEN_EXISTING);
    if(ok) {
        ok = storage_file_get_error(file) == FSE_OK;
        uint64_t bytes = storage_file_size(file);
        ok = ok && storage_file_get_error(file) == FSE_OK && bytes <= (uint64_t)pages * sector;
        if(!storage_file_close(file) || storage_file_get_error(file) != FSE_OK) ok = false;
        if(ok) {
            job->retained = (uint32_t)bytes;
            job->resume = true;
        }
    }
    storage_file_free(file);
    return ok;
}

static bool backup_core(
    Storage* storage,
    NandBus* bus,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress callback,
    void* context,
    NandBackupEvidence* evidence,
    NandBackupLabel label,
    NandDestination destination,
    NandReadJob* job) {
    if(evidence) memset(evidence, 0, sizeof *evidence);
    if(!storage || !bus || !bus->active || !prefix ||
       ((label || destination) && !valid_backup_stem(prefix)) || !saved || !pages ||
       (sector != 512 && sector != 528) || pages > UINT32_MAX / sector)
        return false;
    uint64_t total, available, bytes = (uint64_t)pages * sector;
    uint32_t retained = job && job->resume ? job->retained : 0;
    if(retained > bytes) return false;
    if(storage_common_fs_info(storage, "/ext", &total, &available) != FSE_OK ||
       available < 2u * bytes + 1048576u - retained)
        return false;
    storage_simply_mkdir(storage, ROOT);
    FuriString* final = furi_string_alloc();
    FuriString* other = furi_string_alloc();
    File* file = storage_file_alloc(storage);
    bool found = false, ok = false;
    if(!file) goto done;
    if(job) job->state = NandReadStorage;
    if(job && job->stage[0]) {
        furi_string_printf(saved, "%s", job->stage);
        found = true;
    }
    for(unsigned i = 1; !found && i < 10000; ++i) {
        furi_string_printf(saved, ROOT "/%s_%04u.part", prefix, i);
        if(label || destination) {
            FS_Error status = storage_common_stat(storage, furi_string_get_cstr(saved), NULL);
            if(status == FSE_NOT_EXIST) {
                found = true;
                break;
            }
            if(status != FSE_OK) goto done;
            continue;
        }
        furi_string_printf(final, ROOT "/%s_%04u.%s", prefix, i, bus->emmc ? "emmc" : "nand");
        furi_string_printf(other, ROOT "/%s_%04u", prefix, i);
        FS_Error status = nand_backup_name_status(storage, furi_string_get_cstr(other), NULL);
        if(status == FSE_NOT_EXIST) {
            found = true;
            break;
        }
        if(status != FSE_OK) goto done;
    }
    if(!found || !storage_file_open(
                     file,
                     furi_string_get_cstr(saved),
                     FSAM_READ_WRITE,
                     job && job->resume ? FSOM_OPEN_EXISTING : FSOM_CREATE_NEW))
        goto done;
    if(storage_file_get_error(file) != FSE_OK) {
        storage_file_close(file);
        goto done;
    }
    uint8_t raw[528], stored[528], first[32], second[32];
    NandSha256 hash;
    nand_sha256_init(&hash);
    ok = true;
    /* Bounded SD requests amortize storage-service overhead. Keep the original
     * one-page path when the temporary buffer cannot be allocated. */
    uint32_t batch_pages;
    uint8_t* buffer = nand_page_buffer_alloc(pages, sector, &batch_pages);
    uint8_t* batch = buffer ? buffer : stored;
    /* Rebuild SHA from the checked prefix. Replace only an incomplete tail page. */
    uint32_t prefix_pages = retained / sector;
    if(job && job->resume) {
        ok = storage_file_size(file) == retained && storage_file_get_error(file) == FSE_OK;
        for(uint32_t page = 0; ok && page < prefix_pages; page += batch_pages) {
            if(!(page % 32) && callback &&
               !callback(context, "Check saved pages", page, prefix_pages)) {
                ok = false;
                break;
            }
            uint32_t count = prefix_pages - page < batch_pages ? prefix_pages - page : batch_pages,
                     size = count * sector;
            ok = storage_file_read(file, batch, size) == size &&
                 storage_file_get_error(file) == FSE_OK;
            for(uint32_t i = 0; ok && i < count; ++i) {
                if(!nand_bus_read_page(bus, page + i, raw)) {
                    job->state = NandReadBus;
                    ok = false;
                } else if(memcmp(raw, batch + i * sector, sector)) {
                    job->state = NandReadChanged;
                    ok = false;
                }
            }
            if(ok) nand_sha256_update(&hash, batch, size);
        }
        if(ok)
            ok = storage_file_seek(file, prefix_pages * sector, true) &&
                 storage_file_get_error(file) == FSE_OK;
    }
    for(uint32_t page = prefix_pages; page < pages && ok; page += batch_pages) {
        if(!((page - prefix_pages) % 32) && callback &&
           !callback(context, "Save full backup", page, pages)) {
            ok = false;
            break;
        }
        uint32_t count = pages - page < batch_pages ? pages - page : batch_pages,
                 size = count * sector;
        for(uint32_t i = 0; i < count && ok; ++i)
            ok = nand_bus_read_page(bus, page + i, batch + i * sector);
        if(!ok && job) job->state = NandReadBus;
        if(ok)
            ok = storage_file_write(file, batch, size) == size &&
                 storage_file_get_error(file) == FSE_OK;
        if(ok && job && (page - prefix_pages + count) % 256 == 0)
            ok = storage_file_sync(file) && storage_file_get_error(file) == FSE_OK;
        if(ok) nand_sha256_update(&hash, batch, size);
    }
    if(ok) nand_sha256_final(&hash, first);
    if(ok)
        ok = storage_file_size(file) == bytes && storage_file_get_error(file) == FSE_OK &&
             storage_file_sync(file) && storage_file_get_error(file) == FSE_OK &&
             storage_file_seek(file, 0, true) && storage_file_get_error(file) == FSE_OK;
    nand_sha256_init(&hash);
    for(uint32_t page = 0; page < pages && ok; page += batch_pages) {
        if(!(page % 32) && callback && !callback(context, "Second backup read", page, pages)) {
            ok = false;
            break;
        }
        uint32_t count = pages - page < batch_pages ? pages - page : batch_pages,
                 size = count * sector;
        ok = storage_file_read(file, batch, size) == size &&
             storage_file_get_error(file) == FSE_OK;
        for(uint32_t i = 0; i < count && ok; ++i) {
            if(!nand_bus_read_page(bus, page + i, raw)) {
                if(job) job->state = NandReadBus;
                ok = false;
            } else if(memcmp(raw, batch + i * sector, sector)) {
                if(job) job->state = NandReadMismatch;
                ok = false;
            }
        }
        if(ok) nand_sha256_update(&hash, batch, size);
    }
    if(ok) {
        nand_sha256_final(&hash, second);
        ok = !memcmp(first, second, 32);
    }
    if(ok) ok = storage_file_size(file) == bytes && storage_file_get_error(file) == FSE_OK;
    if(!storage_file_close(file) || storage_file_get_error(file) != FSE_OK) {
        ok = false;
        if(job) job->state = NandReadStorage;
    }
    free(buffer); /* Publication has its own buffer; do not overlap their peaks. */
    if(ok && destination)
        ok = destination(storage, furi_string_get_cstr(saved), bytes, bus->emmc, final);
    if(ok && label) {
        const char* stage = furi_string_get_cstr(saved);
        const char* stem = label(storage, stage, bytes);
        ok = labeled_destination(
            storage, stage, valid_backup_stem(stem) ? stem : prefix, bus->emmc, final);
    }
    if(ok) {
        /* The exclusive verified copy never overwrites final and retains stage
         * on failure. Report final only after complete copy verification. */
        NandPublishStatus publishing = {callback, context};
        if(job && destination) {
            /* The UI retires this stage only after its receipt is committed. */
            if(strlen(furi_string_get_cstr(saved)) >= sizeof(job->stage))
                ok = false;
            else {
                strcpy(job->stage, furi_string_get_cstr(saved));
                ok = nand_publish_copy(
                    storage,
                    furi_string_get_cstr(saved),
                    furi_string_get_cstr(final),
                    second,
                    nand_publish_status,
                    &publishing);
            }
        } else
            ok = nand_publish_file(
                storage,
                furi_string_get_cstr(saved),
                furi_string_get_cstr(final),
                second,
                nand_publish_status,
                &publishing);
        if(ok) furi_string_set(saved, final);
    }
    if(ok) {
        /* Evidence describes the committed image even when late cancellation
         * stops the caller from proceeding to a write. */
        if(job) job->state = NandReadComplete;
        if(evidence) {
            evidence->bytes = (uint32_t)bytes;
            memcpy(evidence->sha256, second, 32);
        }
        if(callback) ok = callback(context, "Backup complete", pages, pages);
    }
done:
    if(file) storage_file_free(file);
    furi_string_free(final);
    furi_string_free(other);
    return ok;
}

bool nand_backup_create_labeled(
    Storage* storage,
    NandBus* bus,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress callback,
    void* context,
    NandBackupEvidence* evidence,
    NandBackupLabel label) {
    return backup_core(
        storage, bus, pages, sector, prefix, saved, callback, context, evidence, label, NULL, NULL);
}

bool nand_backup_grouped(
    Storage* storage,
    NandBus* bus,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress callback,
    void* context,
    NandBackupEvidence* evidence,
    NandDestination destination) {
    return destination && backup_core(
                              storage,
                              bus,
                              pages,
                              sector,
                              prefix,
                              saved,
                              callback,
                              context,
                              evidence,
                              NULL,
                              destination,
                              NULL);
}

bool nand_backup_grouped_status(
    Storage* storage,
    NandBus* bus,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress callback,
    void* context,
    NandBackupEvidence* evidence,
    NandDestination destination,
    NandReadJob* result) {
    if(result) memset(result, 0, sizeof(*result));
    return destination && backup_core(
                              storage,
                              bus,
                              pages,
                              sector,
                              prefix,
                              saved,
                              callback,
                              context,
                              evidence,
                              NULL,
                              destination,
                              result);
}

bool nand_read_continue(
    Storage* storage,
    NandBus* bus,
    uint32_t pages,
    uint32_t sector,
    FuriString* saved,
    NandBackupProgress callback,
    void* context,
    NandBackupEvidence* evidence,
    NandDestination destination,
    NandReadJob* job) {
    if(evidence) memset(evidence, 0, sizeof *evidence);
    if(!job || !destination || !job->stage[0]) return false;
    if(job->resume) {
        /* The user may have changed cards or consoles while the prompt was open. */
        NandReadJob current;
        if(!nand_read_prepare(storage, bus, pages, sector, &current)) {
            job->state = current.state;
            return false;
        }
        if(!current.resume || current.retained != job->retained ||
           strcmp(current.stage, job->stage)) {
            job->state = NandReadChanged;
            return false;
        }
    }
    return backup_core(
        storage,
        bus,
        pages,
        sector,
        "read",
        saved,
        callback,
        context,
        evidence,
        NULL,
        destination,
        job);
}

bool nand_backup_create_evidence(
    Storage* storage,
    NandBus* bus,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress callback,
    void* context,
    NandBackupEvidence* evidence) {
    return nand_backup_create_labeled(
        storage, bus, pages, sector, prefix, saved, callback, context, evidence, NULL);
}

bool nand_backup_create(
    Storage* storage,
    NandBus* bus,
    uint32_t pages,
    uint32_t sector,
    const char* prefix,
    FuriString* saved,
    NandBackupProgress callback,
    void* context) {
    return nand_backup_create_evidence(
        storage, bus, pages, sector, prefix, saved, callback, context, NULL);
}
