#include "fp_codec.h"
#include <string.h>
static const uint8_t MAGIC[8] = {'F', 'V', 'L', 'T', '2', 0, 0, 0};
void fp_w_init(FpWriter* w, uint8_t* p, size_t c) {
    w->p = p;
    w->cap = c;
    w->pos = 0;
    w->ok = true;
}
static bool wc(FpWriter* w, size_t n) {
    if(!w->ok || n > w->cap - w->pos) {
        w->ok = false;
        return false;
    }
    return true;
}
void fp_w_u8(FpWriter* w, uint8_t v) {
    if(wc(w, 1)) w->p[w->pos++] = v;
}
void fp_w_u16(FpWriter* w, uint16_t v) {
    fp_w_u8(w, v);
    fp_w_u8(w, v >> 8);
}
void fp_w_u32(FpWriter* w, uint32_t v) {
    for(int i = 0; i < 4; i++)
        fp_w_u8(w, v >> (8 * i));
}
void fp_w_u64(FpWriter* w, uint64_t v) {
    for(int i = 0; i < 8; i++)
        fp_w_u8(w, v >> (8 * i));
}
void fp_w_bytes(FpWriter* w, const void* p, size_t n) {
    if(wc(w, n)) {
        memcpy(w->p + w->pos, p, n);
        w->pos += n;
    }
}
void fp_r_init(FpReader* r, const uint8_t* p, size_t n) {
    r->p = p;
    r->len = n;
    r->pos = 0;
    r->ok = true;
}
static bool rc(FpReader* r, size_t n) {
    if(!r->ok || n > r->len - r->pos) {
        r->ok = false;
        return false;
    }
    return true;
}
uint8_t fp_r_u8(FpReader* r) {
    return rc(r, 1) ? r->p[r->pos++] : 0;
}
uint16_t fp_r_u16(FpReader* r) {
    uint16_t v = fp_r_u8(r);
    v |= (uint16_t)fp_r_u8(r) << 8;
    return v;
}
uint32_t fp_r_u32(FpReader* r) {
    uint32_t v = 0;
    for(int i = 0; i < 4; i++)
        v |= (uint32_t)fp_r_u8(r) << (8 * i);
    return v;
}
uint64_t fp_r_u64(FpReader* r) {
    uint64_t v = 0;
    for(int i = 0; i < 8; i++)
        v |= (uint64_t)fp_r_u8(r) << (8 * i);
    return v;
}
void fp_r_bytes(FpReader* r, void* p, size_t n) {
    if(rc(r, n)) {
        memcpy(p, r->p + r->pos, n);
        r->pos += n;
    }
}
FpStatus fp_header_encode(const FpVaultHeader* h, uint8_t out[512]) {
    if(!h || !out) return FpStatusInvalid;
    memset(out, 0, 512);
    FpWriter w;
    fp_w_init(&w, out, 512);
    fp_w_bytes(&w, MAGIC, 8);
    fp_w_u16(&w, 512);
    fp_w_u8(&w, 2);
    fp_w_u8(&w, h->format_revision);
    fp_w_u32(&w, 5);
    fp_w_bytes(&w, h->vault_id.b, 16);
    fp_w_u64(&w, h->vault_version);
    fp_w_u64(&w, 0);
    fp_w_u64(&w, 0);
    fp_w_u32(&w, h->record_count);
    fp_w_u32(&w, h->index_offset);
    fp_w_u32(&w, h->index_size);
    fp_w_u32(&w, 0);
    fp_w_u32(&w, h->records_offset);
    fp_w_u32(&w, h->file_size);
    fp_w_u8(&w, h->kdf_id);
    fp_w_u8(&w, h->kdf_version);
    fp_w_u16(&w, 12);
    fp_w_bytes(&w, h->kdf_salt, 32);
    fp_w_u32(&w, h->kdf_p1);
    fp_w_u32(&w, h->kdf_p2);
    fp_w_u32(&w, h->kdf_p3);
    while(w.pos < 0x80)
        fp_w_u8(&w, 0);
    fp_w_u8(&w, h->binding.algorithm);
    fp_w_u8(&w, h->binding.version);
    fp_w_u8(&w, h->binding.slot);
    fp_w_u8(&w, 0);
    fp_w_bytes(&w, h->binding.iv, 16);
    fp_w_bytes(&w, h->binding.ciphertext, 32);
    while(w.pos < 0xC0)
        fp_w_u8(&w, 0);
    FpRootWrapper* wr = (FpRootWrapper*)&h->normal;
    fp_w_u8(&w, wr->type);
    fp_w_u8(&w, wr->version);
    fp_w_u8(&w, wr->aead);
    fp_w_u8(&w, 0);
    fp_w_bytes(&w, wr->nonce, 12);
    fp_w_bytes(&w, wr->ciphertext, 32);
    fp_w_bytes(&w, wr->tag, 16);
    while(w.pos < 0x110)
        fp_w_u8(&w, 0);
    wr = (FpRootWrapper*)&h->recovery;
    fp_w_u8(&w, wr->type);
    fp_w_u8(&w, wr->version);
    fp_w_u8(&w, wr->aead);
    fp_w_u8(&w, 0);
    fp_w_bytes(&w, wr->nonce, 12);
    fp_w_bytes(&w, wr->ciphertext, 32);
    fp_w_bytes(&w, wr->tag, 16);
    return w.ok ? FpStatusOk : FpStatusInvalid;
}
FpStatus fp_header_decode(const uint8_t in[512], FpVaultHeader* h) {
    if(!in || !h) return FpStatusInvalid;
    FpReader r;
    fp_r_init(&r, in, 512);
    uint8_t m[8];
    fp_r_bytes(&r, m, 8);
    if(memcmp(m, MAGIC, 8) || fp_r_u16(&r) != 512 || fp_r_u8(&r) != 2) return FpStatusCorrupt;
    uint8_t revision = fp_r_u8(&r);
    if(revision > 2) return FpStatusCorrupt;
    uint32_t flags = fp_r_u32(&r);
    if(flags & ~7u) return FpStatusCorrupt;
    memset(h, 0, sizeof(*h));
    h->format_revision = revision;
    fp_r_bytes(&r, h->vault_id.b, 16);
    h->vault_version = fp_r_u64(&r);
    (void)fp_r_u64(&r);
    (void)fp_r_u64(&r);
    h->record_count = fp_r_u32(&r);
    h->index_offset = fp_r_u32(&r);
    h->index_size = fp_r_u32(&r);
    (void)fp_r_u32(&r);
    h->records_offset = fp_r_u32(&r);
    h->file_size = fp_r_u32(&r);
    h->kdf_id = fp_r_u8(&r);
    h->kdf_version = fp_r_u8(&r);
    (void)fp_r_u16(&r);
    fp_r_bytes(&r, h->kdf_salt, 32);
    h->kdf_p1 = fp_r_u32(&r);
    h->kdf_p2 = fp_r_u32(&r);
    h->kdf_p3 = fp_r_u32(&r);
    r.pos = 0x80;
    h->binding.algorithm = fp_r_u8(&r);
    h->binding.version = fp_r_u8(&r);
    h->binding.slot = fp_r_u8(&r);
    (void)fp_r_u8(&r);
    fp_r_bytes(&r, h->binding.iv, 16);
    fp_r_bytes(&r, h->binding.ciphertext, 32);
    r.pos = 0xC0;
    FpRootWrapper* wr = &h->normal;
    wr->type = fp_r_u8(&r);
    wr->version = fp_r_u8(&r);
    wr->aead = fp_r_u8(&r);
    (void)fp_r_u8(&r);
    fp_r_bytes(&r, wr->nonce, 12);
    fp_r_bytes(&r, wr->ciphertext, 32);
    fp_r_bytes(&r, wr->tag, 16);
    r.pos = 0x110;
    wr = &h->recovery;
    wr->type = fp_r_u8(&r);
    wr->version = fp_r_u8(&r);
    wr->aead = fp_r_u8(&r);
    (void)fp_r_u8(&r);
    fp_r_bytes(&r, wr->nonce, 12);
    fp_r_bytes(&r, wr->ciphertext, 32);
    fp_r_bytes(&r, wr->tag, 16);
    if(!r.ok || !h->vault_version || h->vault_version > UINT32_MAX ||
       h->record_count > FP_MAX_RECORDS || h->file_size > 1024 * 1024 || h->kdf_id != 1 ||
       h->kdf_p1 < FP_PBKDF2_MIN || h->kdf_p1 > FP_PBKDF2_MAX)
        return FpStatusCorrupt;
    return FpStatusOk;
}
