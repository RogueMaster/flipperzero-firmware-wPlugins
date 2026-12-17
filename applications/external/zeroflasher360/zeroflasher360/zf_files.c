/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_files.h"
#include "zf_import.h"
#include "../app/nand_backup_name.h"
#include "../app/nand_session.h"
#include "../app/nand_write_record.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

_Static_assert(sizeof(ZfReceipt) == 40, "Backup receipt layout");
typedef enum {
    Missing,
    Present,
    Invalid
} ReceiptStatus;

/* A media error must never look like permission to use the import route. */
ZF_IMAGE_CODE static ReceiptStatus
    load_receipt(Storage* storage, const char* image, ZfReceipt* out) {
    FuriString* path = furi_string_alloc_printf("%s.verified", image);
    const char* name = furi_string_get_cstr(path);
    FS_Error status = storage_common_stat(storage, name, NULL);
    ReceiptStatus result = status == FSE_NOT_EXIST ? Missing : Invalid;
    File* file = status == FSE_OK ? storage_file_alloc(storage) : NULL;
    if(file) {
        bool ok = storage_file_open(file, name, FSAM_READ, FSOM_OPEN_EXISTING) &&
                  storage_file_get_error(file) == FSE_OK &&
                  storage_file_size(file) == sizeof(*out) &&
                  storage_file_get_error(file) == FSE_OK &&
                  storage_file_read(file, out, sizeof(*out)) == sizeof(*out) &&
                  storage_file_get_error(file) == FSE_OK;
        if(storage_file_close(file) && storage_file_get_error(file) == FSE_OK && ok)
            result = Present;
        storage_file_free(file);
    }
    furi_string_free(path);
    return result;
}

bool zf_save_receipt(Storage* storage, const char* image, const ZfReceipt* receipt) {
    File* file = storage_file_alloc(storage);
    if(!file) return false;
    FuriString* path = furi_string_alloc_printf("%s.verified", image);
    bool ok = storage_file_open(file, furi_string_get_cstr(path), FSAM_WRITE, FSOM_CREATE_NEW) &&
              storage_file_get_error(file) == FSE_OK &&
              storage_file_write(file, receipt, sizeof(*receipt)) == sizeof(*receipt) &&
              storage_file_get_error(file) == FSE_OK && storage_file_sync(file) &&
              storage_file_get_error(file) == FSE_OK;
    ok = storage_file_close(file) && storage_file_get_error(file) == FSE_OK && ok;
    storage_file_free(file);
    furi_string_free(path);
    ZfReceipt saved;
    return ok && load_receipt(storage, image, &saved) == Present &&
           !memcmp(receipt, &saved, sizeof(saved));
}

static bool reserved_name(const char* name) {
    return !strncasecmp(name, "prewrite_backup_", sizeof("prewrite_backup_") - 1);
}

bool zf_valid_stem(const char* stem) {
    if(!stem || !*stem || *stem == ' ' || reserved_name(stem)) return false;
    size_t i = 0;
    for(; stem[i]; ++i) {
        char c = stem[i];
        if(i >= ZfStemMax || !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                               (c >= '0' && c <= '9') || c == '_' || c == '-' || c == ' '))
            return false;
    }
    return stem[i - 1] != ' ';
}

bool zf_can_rename(const ZfFile* file) {
    if(!file || file->action != ZfRestore || !file->path ||
       strncmp(file->path, ZF_ROOT "/", sizeof(ZF_ROOT)))
        return false;
    const char* name = file->path + sizeof(ZF_ROOT);
    if(!strncmp(name, "Xbox-", 5) && strspn(name + 5, "0123456789abcdef") == 12 &&
       name[17] == '/') {
        name += 18;
        if(!strncasecmp(name, "Original.", 9)) return false;
    }
    const char* ext = strrchr(name, '.');
    return ext && ext > name && !strchr(name, '/') && !strchr(name, '\\') &&
           !reserved_name(name) && (!strcasecmp(ext, ".nand") || !strcasecmp(ext, ".emmc"));
}

static bool same_receipt(Storage* s, const char* path, const ZfReceipt* receipt) {
    ZfReceipt read;
    return load_receipt(s, path, &read) == Present && !memcmp(&read, receipt, sizeof(read));
}

bool zf_receipt_matches(Storage* s, const ZfFile* f, const uint8_t digest[32]) {
    return f->action == ZfRestore && same_receipt(s, f->path, &f->receipt) &&
           !memcmp(digest, f->receipt.evidence.sha256, 32);
}

static bool image_size(Storage* s, const char* path, uint32_t bytes) {
    FileInfo info;
    return storage_common_stat(s, path, &info) == FSE_OK && !(info.flags & FSF_DIRECTORY) &&
           info.size == bytes;
}

const char* zf_rename_backup(
    Storage* s,
    const ZfFile* file,
    const char* stem,
    NandPublishProgress progress,
    void* ctx) {
    if(!s || !zf_can_rename(file) || !zf_valid_stem(stem)) return "Invalid backup name.";
    const char* old = file->path;
    const ZfReceipt* receipt = &file->receipt;
    uint32_t bytes = receipt->evidence.bytes;
    if(storage_common_stat(s, NAND_WRITE_PENDING, NULL) != FSE_NOT_EXIST)
        return "Check pending write\nbefore renaming.";
    char sidecar[NAND_SESSION_PATH + sizeof(".write-verified")];
    static const char* const links[] = {".sha256", ".write-verified", ".write-reviewed"};
    for(unsigned i = 0; i < sizeof(links) / sizeof(*links); ++i) {
        snprintf(sidecar, sizeof(sidecar), "%s%s", old, links[i]);
        if(storage_common_stat(s, sidecar, NULL) != FSE_NOT_EXIST)
            return "Keep the name with\nits linked records.";
    }
    char dest[sizeof(ZF_ROOT "/Xbox-000000000000/.emmc") + ZfStemMax];
    int prefix = (int)(strrchr(old, '/') - old);
    snprintf(dest, sizeof(dest), "%.*s/%s", prefix, old, stem);
    FS_Error status = nand_backup_name_status(s, dest, NULL);
    if(status != FSE_NOT_EXIST)
        return status == FSE_OK ? "Name in use.\nChoose another." : "Check microSD.";
    snprintf(dest, sizeof(dest), "%.*s/%s%s", prefix, old, stem, strrchr(old, '.'));
    if(!image_size(s, old, bytes) || !same_receipt(s, old, receipt))
        return "Backup changed.\nReopen the file.";

#ifdef FW_ORIGIN_Official
    /* OFW rename can overwrite a destination. Copy exclusively, verify both
     * images, then verify both receipts before retiring the old pair. */
    uint64_t total, available;
    if(storage_common_fs_info(s, "/ext", &total, &available) != FSE_OK ||
       available < (uint64_t)bytes + (1u << 20))
        return "Need room for a\nsecond copy + 1 MiB.";
    if(!nand_publish_copy(s, old, dest, receipt->evidence.sha256, progress, ctx) ||
       !image_size(s, dest, bytes) || !zf_save_receipt(s, dest, receipt) ||
       !same_receipt(s, old, receipt) || !image_size(s, old, bytes))
        return "Copy stopped.\nKeep the original.\nCheck both names.";
    FS_Error moved = storage_common_remove(s, old);
#else
    (void)progress;
    (void)ctx;
    /* Momentum moves the file in place without overwriting a destination. */
    if(!zf_save_receipt(s, dest, receipt)) return "Receipt save failed.\nImage not moved.";
    FS_Error moved = storage_common_rename_safe(s, old, dest);
#endif
    if(moved != FSE_OK || storage_common_stat(s, old, NULL) != FSE_NOT_EXIST ||
       !image_size(s, dest, bytes) || !same_receipt(s, dest, receipt) ||
       !same_receipt(s, old, receipt))
        return "Check both names.\nKeep all files.";
    snprintf(sidecar, sizeof(sidecar), "%s.verified", old);
    if(storage_common_remove(s, sidecar) != FSE_OK ||
       storage_common_stat(s, sidecar, NULL) != FSE_NOT_EXIST)
        return "Image renamed.\nCheck old receipt.";
    return NULL;
}

static bool read_sample(void* context, uint32_t offset, void* data, size_t size) {
    File* file = context;
    return storage_file_seek(file, offset, true) && storage_file_get_error(file) == FSE_OK &&
           storage_file_read(file, data, size) == size && storage_file_get_error(file) == FSE_OK;
}

static const char* probe_image(Storage* storage, const char* path, ZfProbe* probe) {
    File* file = storage_file_alloc(storage);
    if(!file) return "Not enough memory.";
    bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_get_error(file) == FSE_OK;
    uint64_t bytes = ok ? storage_file_size(file) : 0;
    ok = ok && storage_file_get_error(file) == FSE_OK &&
         zf_probe(read_sample, file, bytes, probe) && storage_file_size(file) == bytes &&
         storage_file_get_error(file) == FSE_OK;
    ok = storage_file_close(file) && storage_file_get_error(file) == FSE_OK && ok;
    storage_file_free(file);
    return ok ? NULL : "Cannot read image or unsupported size. Use a complete dump.";
}

/* Probe the closed SD stage, never the console. The returned SMC family is
 * a constant from nand_smc_identify, never text supplied by a dump. */
const char* zf_backup_label(Storage* storage, const char* stage, uint64_t bytes) {
    ZfProbe p;
    if(probe_image(storage, stage, &p) || p.image.file_bytes != bytes || !p.have_smc ||
       p.ecc_error)
        return NULL;
    return p.smc.family_name;
}

static void line(ZfFile* f, const char* format, ...) {
    if(f->count >= sizeof(f->lines) / sizeof(f->lines[0])) return;
    va_list args;
    va_start(args, format);
    vsnprintf(f->lines[f->count++], sizeof(f->lines[0]), format, args);
    va_end(args);
}

/* Fast picker filter. Opening the selection still probes the image and receipt. */
bool zf_image_candidate(const char* name, uint64_t bytes) {
    const char* ext = name ? strrchr(name, '.') : NULL;
    NandImageInfo image;
    if(!ext || name[0] == '.' || !nand_image_detect(bytes, &image)) return false;
    if(!strcasecmp(ext, ".bin")) return true;
    return bytes == (48u << 20) ? !strcasecmp(ext, ".emmc") : !strcasecmp(ext, ".nand");
}

static bool physical_image(const char* ext, const NandImageInfo* image) {
    if(!ext) return false;
    bool bin = !strcasecmp(ext, ".bin");
    if(image->format == NandImageRaw) return bin || !strcasecmp(ext, ".nand");
    return image->format == NandImageDataOnly && image->file_bytes == (48u << 20) &&
           (bin || !strcasecmp(ext, ".emmc"));
}

uint32_t zf_file_usb_config(const ZfFile* f) {
    if(!f || !f->path) return 0;
    const ZfProbe* p = &f->probe;
    if(!physical_image(strrchr(f->path, '.'), &p->image)) return 0;
    uint32_t config;
    if(!f->invalid_receipt && f->receipt.config &&
       f->receipt.evidence.bytes == p->image.file_bytes) {
        config = f->receipt.config;
    } else if(p->image.format == NandImageDataOnly) {
        config = 0xc0462002;
    } else {
        /* J-Runner Classes/variables.cs flashconfigs and PicoFlasher.getFlashSize.
         * Select representative values only for the USB reader, never by filename. */
        if(!p->have_layout) return 0;
        bool late = p->have_smc && (p->smc.family == 6 || p->smc.family == 7);
        switch(p->image.data_bytes >> 20) {
        case 16:
            config = !p->layout ? 0x01198010 : late ? 0x00043000 : 0x00023010;
            break;
        case 64:
            config = 0x01198030;
            break;
        case 256:
            config = late ? 0x008c3020 : 0x008a3020;
            break;
        case 512:
            config = late ? 0x00ac3020 : 0x00aa3020;
            break;
        default:
            return 0;
        }
    }
    /* A 64 MiB big-block system dump must not appear as a full small-block chip. */
    NandProgramPlan plan;
    if(!nand_program_plan(config, p->image.file_bytes, 0, &plan) ||
       plan.total_pages != plan.pages || plan.pages != p->image.pages ||
       plan.pages * 512u != p->image.data_bytes ||
       plan.emmc != (p->image.format == NandImageDataOnly) ||
       (p->have_layout && plan.layout != p->layout))
        return 0;
    return config;
}

const char* zf_file_block_reason(const ZfFile* f) {
    if(!f || !f->path) return "Open an SD image.";
    if(f->verification_failed) return "Image not verified.\nCheck hash or\nincomplete capture.";
    if(f->action == ZfRestore || f->action == ZfImport) return NULL;
    if(f->action == ZfInspect) {
        if(f->probe.image.format == NandImageDataOnly && f->probe.image.data_bytes != (48u << 20))
            return "Missing spare bytes.\nUse a raw NAND dump.";
        return "Wrong file type.\nCheck the format\nand extension.";
    }
    if(f->invalid_receipt) return "Invalid .verified\nCheck the image and\nmatching receipt.";
    if(f->probe.have_layout && f->probe.layout == 2 && f->probe.image.data_bytes == (64u << 20))
        return "Partial NAND dump.\nUse the full dump.";
    const char* ext = strrchr(f->path, '.');
    if(ext && !strcasecmp(ext, ".bin"))
        return "BIN checks failed.\nUse a complete dump\nfor this console.";
    return "Missing .verified\nKeep the receipt\nnext to the backup.";
}

ZF_IMAGE_CODE static void describe(ZfFile* f) {
    const ZfProbe* p = &f->probe;
    const bool raw = p->image.format == NandImageRaw;
    const unsigned mib = p->image.data_bytes >> 20;
    const char* name = strrchr(f->path, '/') + 1;
    if(strlen(name) <= 21)
        line(f, "%s", name);
    else
        line(f, "...%s", name + strlen(name) - 18);
    if(f->action == ZfRestore)
        line(f, "Verified at backup");
    else if(f->action == ZfImport)
        line(f, "BIN: verify to write");
    else if(f->invalid_receipt)
        line(f, "View only: bad receipt");
    else if(
        f->action == ZfCompare && !strcasecmp(strrchr(name, '.'), ".nand") &&
        !(p->have_layout && p->layout == 2 && mib == 64))
        line(f, "View only: no receipt");
    else
        line(f, "View only");
    if(p->have_smc) {
        line(f, "Board  %s", p->smc.family_name);
    } else
        line(f, "Board / SMC unknown");
    if(!p->cf[0] && !p->cf[1]) line(f, "Kernel unknown");
    for(unsigned i = 0; i < 2; ++i) {
        if(!p->cf[i]) continue;
        if(p->cf[i] == p->cg[i]) {
            line(f, "Slot %u kernel %u", i + 1, p->cf[i]);
        } else {
            line(f, "Slot %u  CF %u", i + 1, p->cf[i]);
            if(p->cg[i])
                line(f, "Slot %u  CG %u", i + 1, p->cg[i]);
            else
                line(f, "Slot %u  CG unknown", i + 1);
        }
    }
    if(p->cf[0] || p->cf[1]) line(f, "Active slot unknown");
    if(p->have_smc) line(f, "SMC  %u.%02u", p->smc.major, p->smc.minor);
    line(f, "%u MiB  %s", mib, raw ? "raw NAND" : mib == 48 ? "eMMC size" : "data only");
    if(p->ecc_error) line(f, "Sample ECC error");
    if(p->have_header)
        line(f, "Header  %u.%u", p->header.build, p->header.qfe);
    else
        line(f, "No readable header");
    for(unsigned i = 0; i < p->boot_count; ++i) {
        const NandBootloader* b = &p->boot[i];
        line(f, "%s  %u", b->name, b->build);
    }
    if(!p->boot_count) line(f, "No boot headers");
    line(f, "%lu x %u bytes", (unsigned long)p->image.pages, raw ? 528 : 512);
    if(raw) {
        if(p->have_layout)
            line(f, "Spare layout  %u", p->layout);
        else
            line(f, "Spare layout unknown");
    }
    if(f->action == ZfRestore) {
        line(f, "Config  %08lX", (unsigned long)f->receipt.config);
        line(f, "Receipt on file");
        line(f, "Recheck on restore");
    } else if(f->action == ZfImport) {
        line(f, "No receipt needed");
        line(f, "Check before writing");
    } else {
        const char* reason = zf_file_block_reason(f);
        const char* end = strchr(reason, '\n');
        line(f, "%.*s", end ? (int)(end - reason) : 20, reason);
        line(f, f->action == ZfInspect ? "View only" : "Write unavailable");
    }
    line(f, "Metadata sample only");
    if(strlen(name) > 21) {
        line(f, "Full filename");
        for(; *name; name += 20) {
            line(f, "%.20s", name);
            if(strlen(name) <= 20) break;
        }
    }
}

const char* zf_file_open(Storage* storage, const char* path, ZfFile* f) {
    memset(f, 0, sizeof(*f));
    if(!nand_session_source_valid(path) || strchr(path, '\\')) return "Choose a file on microSD.";
    const char* ext = strrchr(strrchr(path, '/') + 1, '.');
    if(!ext || (strcasecmp(ext, ".nand") && strcasecmp(ext, ".emmc") && strcasecmp(ext, ".bin")))
        return "Choose a .nand, .emmc or .bin image.";
    const char* error = probe_image(storage, path, &f->probe);
    if(error) return error;
    uint64_t bytes = f->probe.image.file_bytes;
    f->path = path;
    FuriString* marker = furi_string_alloc_printf("%s.part", path);
    f->verification_failed = storage_common_stat(storage, furi_string_get_cstr(marker), NULL) !=
                             FSE_NOT_EXIST;
    furi_string_free(marker);
    ReceiptStatus status = load_receipt(storage, path, &f->receipt);
    NandProgramPlan plan;
    bool receipt = status == Present && f->receipt.evidence.bytes == bytes &&
                   nand_program_plan(f->receipt.config, bytes, 0, &plan) &&
                   plan.pages == plan.total_pages;
    f->invalid_receipt = status != Missing && !receipt;
    if(physical_image(ext, &f->probe.image)) {
        f->action = ZfCompare;
        if(receipt)
            f->action = ZfRestore;
        else if(status == Missing && !strcasecmp(ext, ".bin") && zf_import_candidate(&f->probe))
            f->action = ZfImport;
    }
    describe(f);
    return NULL;
}

void zf_scroll(ZfFile* file, int delta) {
    int top = (int)file->first + delta;
    int last = (int)file->count - ZfVisibleRows;
    if(top > last) top = last;
    file->first = top > 0 ? (unsigned)top : 0;
}

const char* zf_file_check(
    Storage* storage,
    const ZfFile* f,
    const NandProgramIo* io,
    uint32_t config,
    uint64_t bytes,
    const uint8_t digest[32]) {
    if(!f || !f->path || f->probe.image.file_bytes != bytes) return "Reopen the selected image.";
    if(f->verification_failed) return "Image verification failed. No write performed.";
    ZfReceipt current;
    ReceiptStatus status = load_receipt(storage, f->path, &current);
    if(f->action == ZfImport && status == Missing)
        return zf_import_check(&f->probe, io, config, bytes);
    if(f->action != ZfRestore || status != Present ||
       memcmp(&current, &f->receipt, sizeof(current)) || current.config != config ||
       current.evidence.bytes != bytes ||
       memcmp(digest, current.evidence.sha256, sizeof(current.evidence.sha256)))
        return "Check backup receipt, image and console. No write performed.";
    return NULL;
}
