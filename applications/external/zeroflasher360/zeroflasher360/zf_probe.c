/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_probe.h"
#include <string.h>

typedef struct {
    ZfProbeRead read;
    void* context;
    ZfProbe* probe;
    bool io_error;
} Reader;

static bool fetch(Reader* r, uint32_t off, void* data, size_t bytes) {
    if(!r->io_error && r->read(r->context, off, data, bytes)) return true;
    r->io_error = true;
    return false;
}

/* Score both small-block spare layouts on the same reads. At 64 MiB
 * a raw image could also cover the system area of a big-block NAND. */
static void sample_layout(Reader* r) {
    ZfProbe* p = r->probe;
    if(p->image.format == NandImageDataOnly) {
        p->layout = 3;
        p->have_layout = true;
        return;
    }
    unsigned scores[3] = {0};
    for(unsigned big = 0; big <= 1; ++big) {
        if(big ? p->image.data_bytes == (16u << 20) : p->image.data_bytes > (64u << 20)) continue;
        for(unsigned block = 1; block <= 31; ++block) {
            uint8_t raw[528];
            uint32_t off = block * (big ? 256 : 32) * sizeof(raw);
            if(!fetch(r, off, raw, sizeof(raw))) return;
            if(!nand_ecc_valid(raw)) {
                p->ecc_error = true;
                continue;
            }
            for(unsigned layout = big ? 2 : 0; layout <= (big ? 2u : 1u); ++layout) {
                if(nand_page_bad_marker(raw, layout)) continue;
                unsigned i = layout ? 513 : 512;
                unsigned id = raw[i] | ((raw[i + 1] & 15u) << 8);
                if(id == block) ++scores[layout];
            }
        }
    }
    unsigned matches = 0;
    for(unsigned i = 0; i < 3; ++i) {
        if(scores[i] < 2) continue;
        p->layout = i;
        ++matches;
    }
    p->have_layout = matches == 1;
}

/* Offsets in the flash header count 512-byte payloads, excluding spare bytes.
 * Read only intact metadata pages. Never guess where a bad block was moved. */
ZF_IMAGE_CODE static bool logical(Reader* r, uint32_t off, uint8_t* out, size_t bytes) {
    ZfProbe* p = r->probe;
    if((uint64_t)off + bytes > p->image.data_bytes) return false;
    if(p->image.format == NandImageDataOnly) return fetch(r, off, out, bytes);
    while(bytes) {
        uint8_t raw[528];
        uint32_t page = off / 512;
        if(!fetch(r, page * sizeof(raw), raw, sizeof(raw))) return false;
        if(!nand_ecc_valid(raw)) {
            p->ecc_error = true;
            return false;
        }
        if(p->have_layout && (p->layout != 2 || page % 256 < 2) &&
           nand_page_bad_marker(raw, p->layout))
            return false;
        size_t n = 512 - off % 512;
        if(n > bytes) n = bytes;
        memcpy(out, raw + off % 512, n);
        out += n;
        off += n;
        bytes -= n;
    }
    return true;
}

static uint32_t read_be32(const uint8_t* p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* _BLDR_FLASH describes logical update slots. CF must fit its slot. Only
 * the CG header must fit there, as the update payload can span other blocks.
 * Like J-Runner's NAND Info, report the builds without guessing which booted. */
static void updates(Reader* r, const uint8_t* header) {
    ZfProbe* p = r->probe;
    uint32_t base = read_be32(header + 0x64);
    unsigned count = ((unsigned)header[0x68] << 8) | header[0x69];
    uint32_t stride = read_be32(header + 0x70);
    if(!stride) stride = 0x10000;
    /* Retail update areas start at or beyond 0x70000 on block boundaries. */
    if(!count || count > 2 || base < 0x70000 || ((base | stride) & 0x3fffu) ||
       base + (uint64_t)count * stride > p->image.data_bytes)
        return;

    for(unsigned i = 0; i < count; ++i) {
        uint32_t off = base + i * stride, end = off + stride;
        uint8_t data[16];
        NandBootloader b;
        if(!logical(r, off, data, sizeof(data)) || memcmp(data, "CF", 2) ||
           !nand_bootloader_parse(data, sizeof(data), off, end, &b) || b.size < 0x340 ||
           !b.build || b.build == UINT16_MAX)
            continue;
        p->cf[i] = b.build;
        off += b.aligned_size;
        if(end - off >= sizeof(data) && logical(r, off, data, sizeof(data)) &&
           !memcmp(data, "CG", 2) &&
           nand_bootloader_parse(data, sizeof(data), off, p->image.data_bytes, &b) &&
           b.build != UINT16_MAX)
            p->cg[i] = b.build;
    }
}

ZF_IMAGE_CODE static void identify_smc(Reader* r) {
    ZfProbe* p = r->probe;
    uint8_t data[0x103];
    const NandHeader* h = &p->header;
    if(h->smc_offset >= 128 && h->smc_size >= sizeof(data) && h->smc_size <= 0x4000 &&
       (uint64_t)h->smc_offset + h->smc_size <= p->image.data_bytes &&
       logical(r, h->smc_offset, data, sizeof(data))) {
        /* A blank page can decode to a plausible SMC family by accident. */
        for(size_t i = 1; i < sizeof(data); ++i) {
            if(data[i] == data[0]) continue;
            p->have_smc = nand_smc_identify(data, sizeof(data), &p->smc);
            break;
        }
    }
}

const char* zf_probe_board(ZfProbeRead read, void* context, uint32_t pages, uint8_t layout) {
    if(!read || !pages || layout > 3) return NULL;
    ZfProbe p = {.have_layout = true, .layout = layout};
    p.image.format = layout == 3 ? NandImageDataOnly : NandImageRaw;
    p.image.data_bytes = (uint64_t)pages * 512;
    p.image.file_bytes = (uint64_t)pages * (layout == 3 ? 512 : 528);
    Reader r = {.read = read, .context = context, .probe = &p};
    uint8_t header[128];
    if(!logical(&r, 0, header, sizeof(header)) ||
       !nand_header_parse(header, sizeof(header), &p.header))
        return NULL;
    identify_smc(&r);
    return p.have_smc ? p.smc.family_name : NULL;
}

static void metadata(Reader* r) {
    ZfProbe* p = r->probe;
    uint8_t data[128];
    if(!logical(r, 0, data, 128) || !nand_header_parse(data, 128, &p->header)) return;
    p->have_header = true;
    updates(r, data);
    identify_smc(r);
    const NandHeader* h = &p->header;
    uint32_t offset = h->entry;
    if(offset < 128) return;
    while(p->boot_count < sizeof(p->boot) / sizeof(p->boot[0])) {
        NandBootloader b;
        if(!logical(r, offset, data, 16) ||
           !nand_bootloader_parse(data, 16, offset, p->image.data_bytes, &b))
            break;
        p->boot[p->boot_count++] = b;
        offset += b.aligned_size;
    }
}

bool zf_probe(ZfProbeRead read, void* context, uint64_t bytes, ZfProbe* out) {
    if(!out) return false;
    memset(out, 0, sizeof(*out));
    ZfProbe probe = {0};
    if(!read || !nand_image_detect(bytes, &probe.image)) return false;
    Reader r = {.read = read, .context = context, .probe = &probe};
    sample_layout(&r);
    metadata(&r);
    if(r.io_error) return false;
    *out = probe;
    return true;
}
