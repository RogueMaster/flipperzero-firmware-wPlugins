/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_import.h"
#include <string.h>

bool zf_import_candidate(const ZfProbe* p) {
    if(!p || !p->have_header || !p->header.valid_magic || !p->have_smc || !p->smc.family ||
       p->smc.family > 7 || !p->have_layout || p->ecc_error || !p->boot_count ||
       p->boot_count > sizeof(p->boot) / sizeof(p->boot[0]))
        return false;
    const char* name = p->boot[0].name;
    if((name[0] != 'C' && name[0] != 'S') || name[1] != 'B' || name[2]) return false;
    NandImageInfo image;
    if(!nand_image_detect(p->image.file_bytes, &image) || image.format != p->image.format ||
       image.pages != p->image.pages || image.data_bytes != p->image.data_bytes)
        return false;
    if(image.format != NandImageRaw) return p->layout == 3 && image.data_bytes == (48u << 20);
    /* A 64 MiB big-block system dump isn't a complete physical NAND. */
    return image.data_bytes <= (64u << 20) ? p->layout < 2 : p->layout == 2;
}

static bool raw_read(void* ctx, uint32_t offset, void* data, size_t bytes) {
    const NandProgramIo* io = *(const NandProgramIo**)ctx;
    return io->read(io->context, NandProgramSource, offset, data, bytes);
}

/* Only eMMC probes need a scratch page for unaligned metadata reads. */
static bool emmc_read(void* ctx, uint32_t offset, void* data, size_t bytes) {
    uint8_t page[512];
    uint8_t* out = data;
    while(bytes) {
        unsigned skip = offset % 512;
        if(!raw_read(ctx, offset - skip, page, 512)) return false;
        size_t n = 512 - skip;
        if(n > bytes) n = bytes;
        memcpy(out, page + skip, n);
        offset += n;
        out += n;
        bytes -= n;
    }
    return true;
}

static bool same_metadata(const ZfProbe* a, const ZfProbe* b) {
    const NandHeader* x = &a->header;
    const NandHeader* y = &b->header;
    if(a->layout != b->layout || a->boot_count != b->boot_count ||
       memcmp(a->cf, b->cf, sizeof(a->cf)) || memcmp(a->cg, b->cg, sizeof(a->cg)) ||
       a->smc.family != b->smc.family || a->smc.major != b->smc.major ||
       a->smc.minor != b->smc.minor || x->build != y->build || x->qfe != y->qfe ||
       x->flags != y->flags || x->entry != y->entry || x->header_size != y->header_size ||
       x->smc_config_offset != y->smc_config_offset || x->smc_offset != y->smc_offset ||
       x->smc_size != y->smc_size)
        return false;
    for(unsigned i = 0; i < a->boot_count; ++i) {
        const NandBootloader* u = &a->boot[i];
        const NandBootloader* v = &b->boot[i];
        if(memcmp(u->name, v->name, sizeof(u->name)) || u->build != v->build ||
           u->flags != v->flags || u->entry != v->entry || u->size != v->size)
            return false;
    }
    return true;
}

static bool standard_header(const uint8_t* page) {
    /* _BLDR_FLASH declares both size and logical offset as BE32. */
    static const uint8_t standard[] = {0, 0, 0x40, 0};
    NandHeader header;
    return nand_header_parse(page, 128, &header) && !memcmp(page + 0x60, standard, 4) &&
           !memcmp(page + 0x6c, standard, 4);
}

static bool read_page(
    const NandProgramIo* io,
    const NandProgramPlan* plan,
    NandProgramInput input,
    unsigned page,
    uint8_t* out) {
    if(!io->read(io->context, input, page * plan->sector, out, plan->sector)) return false;
    if(plan->emmc) return true;
    return nand_ecc_valid(out) && ((plan->layout == 2 && page % plan->block_pages >= 2) ||
                                   !nand_page_bad_marker(out, plan->layout));
}

/* Both images must contain the same nonblank opaque 16 KiB payload. Keep both
 * page buffers off the stack during the metadata probe. Spare bytes may differ. */
ZF_IMAGE_CODE __attribute__((noinline)) const char*
    zf_console_match(const NandProgramIo* io, const NandProgramPlan* plan) {
    uint8_t source[528], target[528];
    if(!read_page(io, plan, NandProgramSource, 0, source) ||
       !read_page(io, plan, NandProgramTarget, 0, target))
        return "Header read failed";
    if(!standard_header(source) || !standard_header(target)) return "Unexpected header";
    uint8_t difference = 0, ones = 0, zeros = 0;
    for(unsigned i = 0; i < 32; ++i) {
        if(io->progress && !io->progress(io->context, NandProgramValidate, i, 32))
            return "Cancelled";
        unsigned page = 32 + i;
        if(!read_page(io, plan, NandProgramSource, page, source) ||
           !read_page(io, plan, NandProgramTarget, page, target))
            return "Console check failed";
        for(unsigned j = 0; j < 512; ++j) {
            difference |= source[j] ^ target[j];
            ones |= source[j];
            zeros |= (uint8_t)~source[j];
        }
    }
    if(!ones || !zeros) return "Blank console data";
    return difference ? "Console mismatch" : NULL;
}

const char*
    zf_import_check(const ZfProbe* p, const NandProgramIo* io, uint32_t config, uint64_t bytes) {
    NandProgramPlan plan;
    if(!zf_import_candidate(p) || !io || !io->read || p->image.file_bytes != bytes ||
       !nand_program_plan(config, bytes, 0, &plan) || plan.pages != plan.total_pages ||
       plan.layout != p->layout)
        return "Flash size or layout";
    ZfProbe current;
    if(!zf_probe(plan.emmc ? emmc_read : raw_read, &io, bytes, &current)) return "SD read failed";
    if(!zf_import_candidate(&current) || !same_metadata(p, &current))
        return "Reopen changed image";
    return zf_console_match(io, &plan);
}
