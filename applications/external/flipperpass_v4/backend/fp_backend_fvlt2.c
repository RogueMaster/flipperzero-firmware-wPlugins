#include "../core/fp_memory.h"
#include "../crypto/fp_crypto.h"
#include "../fp_config.h"
#include "../fvlt2/fp_codec.h"
#include "fp_backend.h"
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_usb_hid.h>
#include <mbedtls/sha256.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <storage/storage.h>
#include <string.h>

#define IDX_MAGIC           0x58445046u /* FPDX */
#define FP_INDEX_ENTRY_SIZE (16u + FP_SERVICE_MAX + 1u + FP_LOGIN_MAX + 1u)
#define REC_MAGIC           0x44525046u /* FPRD */
typedef struct {
    uint32_t id, offset, total, epoch;
    char service[FP_SERVICE_MAX + 1];
    char login[FP_LOGIN_MAX + 1];
} Idx;
struct FpBackend {
    Storage* st;
    bool unlocked;
    FpSecurityMode mode;
    FpVaultHeader h;
    FpKey32 root;
    Idx idx[FP_MAX_RECORDS];
    size_t count;
    uint32_t next_id;
    uint32_t auth_failed_at;
    bool auth_delayed;
    struct {
        bool active, connected, pressed;
        uint32_t id, tick;
        size_t position;
        FuriHalUsbInterface* previous;
        char password[FP_PASSWORD_MAX + 1];
    } hid;
};
static void p32(uint8_t* p, uint32_t v) {
    for(int i = 0; i < 4; i++)
        p[i] = v >> (8 * i);
}
static uint32_t g32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
static uint16_t g16(const uint8_t* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static void p16(uint8_t* p, uint16_t v) {
    p[0] = v;
    p[1] = v >> 8;
}
static FpStatus read_exact(File* f, void* p, size_t n) {
    return storage_file_read(f, p, n) == n ? FpStatusOk : FpStatusStorage;
}
static FpStatus write_exact(File* f, const void* p, size_t n) {
    return storage_file_write(f, p, n) == n ? FpStatusOk : FpStatusStorage;
}
enum {
    DigestSize = 32,
    CheckpointBodySize = 52,
    CheckpointSize = 84
};

static void encode_code(const uint8_t bytes[16], char out[FP_CODE_LEN + 1]) {
    static const char hex[] = "0123456789ABCDEF";
    for(size_t i = 0; i < 16; ++i) {
        out[2 * i] = hex[bytes[i] >> 4];
        out[2 * i + 1] = hex[bytes[i] & 15];
    }
    out[FP_CODE_LEN] = 0;
}

static FpStatus file_digest(Storage* storage, const char* path, uint8_t digest[DigestSize]) {
    File* file = storage_file_alloc(storage);
    bool open = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING);
    FpStatus status = FpStatusStorage;
    if(open) {
        uint8_t chunk[256];
        uint64_t length = storage_file_size(file);
        mbedtls_sha256_context sha;
        mbedtls_sha256_init(&sha);
        if(length <= 1024 * 1024 && !mbedtls_sha256_starts(&sha, 0)) {
            status = FpStatusOk;
            while(length && !status) {
                size_t size = length < sizeof(chunk) ? length : sizeof(chunk);
                status = read_exact(file, chunk, size);
                if(!status && mbedtls_sha256_update(&sha, chunk, size)) status = FpStatusCrypto;
                length -= size;
            }
            if(!status && mbedtls_sha256_finish(&sha, digest)) status = FpStatusCrypto;
        }
        mbedtls_sha256_free(&sha);
    }
    storage_file_close(file);
    storage_file_free(file);
    return status;
}

static const char* checkpoint_path(unsigned slot) {
    return slot ? FP_CHECKPOINT_B : FP_CHECKPOINT_A;
}

static FpStatus checkpoint_tag(const FpBackend* b, const uint8_t* body, FpKey32* tag) {
    const uint8_t label[] = "FlipperPass/FVLT2/checkpoint";
    return fp_hkdf(
        b->root.b,
        sizeof(b->root.b),
        body,
        CheckpointBodySize,
        label,
        sizeof(label) - 1,
        tag->b,
        sizeof(tag->b));
}

static FpStatus read_checkpoint(const FpBackend* b, unsigned slot, uint8_t out[CheckpointSize]) {
    File* file = storage_file_alloc(b->st);
    FpStatus status = FpStatusCorrupt;
    if(storage_file_open(file, checkpoint_path(slot), FSAM_READ, FSOM_OPEN_EXISTING)) {
        if(storage_file_size(file) == CheckpointSize) {
            status = read_exact(file, out, CheckpointSize);
            if(!status) {
                FpKey32 tag;
                status = checkpoint_tag(b, out, &tag);
                if(!status &&
                   (!fp_ct_equal(tag.b, out + CheckpointBodySize, sizeof(tag.b)) ||
                    memcmp(out, b->h.vault_id.b, sizeof(b->h.vault_id.b)) != 0 || !g32(out + 16)))
                    status = FpStatusCorrupt;
                fp_secure_zero(&tag, sizeof(tag));
            }
        }
    } else {
        status = storage_file_get_error(file) == FSE_NOT_EXIST ? FpStatusNotFound :
                                                                 FpStatusStorage;
    }
    storage_file_close(file);
    storage_file_free(file);
    return status;
}

static FpStatus check_checkpoint(FpBackend* b, const char* path, bool pending) {
    uint8_t digest[DigestSize];
    FpStatus status = file_digest(b->st, path, digest);
    if(status) return status;
    uint32_t highest = 0;
    unsigned matching = 0;
    bool staged_slot_matches = false;
    bool present = false;
    for(unsigned i = 0; i < 2; ++i) {
        uint8_t entry[CheckpointSize];
        status = read_checkpoint(b, i, entry);
        if(status == FpStatusStorage || status == FpStatusCrypto) return status;
        if(status != FpStatusNotFound) present = true;
        if(status) continue;
        uint32_t version = g32(entry + 16);
        if(version >= highest) {
            if(version > highest) matching = 0;
            highest = version;
            bool same_digest = fp_ct_equal(digest, entry + 20, sizeof(digest));
            matching += same_digest;
            if(i == (b->h.vault_version & 1) && version == b->h.vault_version)
                staged_slot_matches = same_digest;
        }
    }
    if(!present && !b->h.format_revision) return FpStatusOk;
    if(b->h.format_revision >= 2 && pending && !staged_slot_matches) return FpStatusRollback;
    unsigned required = b->h.format_revision >= 2 && !pending ? 2 : 1;
    return matching >= required && highest == b->h.vault_version ? FpStatusOk : FpStatusRollback;
}

static FpStatus validate_checkpoint(FpBackend* b, const char* path) {
    return check_checkpoint(b, path, false);
}

static FpStatus write_checkpoint(const FpBackend* b, const char* staged, unsigned slot) {
    uint8_t entry[CheckpointSize];
    memcpy(entry, b->h.vault_id.b, sizeof(b->h.vault_id.b));
    p32(entry + 16, b->h.vault_version);
    FpStatus status = file_digest(b->st, staged, entry + 20);
    FpKey32 tag;
    if(!status) status = checkpoint_tag(b, entry, &tag);
    if(status) return status;
    memcpy(entry + CheckpointBodySize, tag.b, sizeof(tag.b));
    fp_secure_zero(&tag, sizeof(tag));
    File* file = storage_file_alloc(b->st);
    if(storage_file_open(file, checkpoint_path(slot), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        status = write_exact(file, entry, sizeof(entry));
        if(!status && !storage_file_sync(file)) status = FpStatusStorage;
    } else {
        status = FpStatusStorage;
    }
    if(!storage_file_close(file)) status = FpStatusStorage;
    storage_file_free(file);
    uint8_t check[CheckpointSize];
    if(!status) status = read_checkpoint(b, slot, check);
    if(!status && !fp_ct_equal(entry, check, sizeof(entry))) status = FpStatusCorrupt;
    return status;
}

static void aad_root(const FpVaultHeader* h, uint8_t* out, size_t* len) {
    size_t n = 0;
    memcpy(out + n, "FVLT2", 5);
    n += 5;
    memcpy(out + n, h->vault_id.b, 16);
    n += 16;
    out[n++] = 2;
    out[n++] = 0;
    out[n++] = h->kdf_id;
    out[n++] = h->kdf_version;
    p32(out + n, h->kdf_p1);
    n += 4;
    memcpy(out + n, h->kdf_salt, 32);
    n += 32;
    out[n++] = h->binding.algorithm;
    out[n++] = h->binding.version;
    out[n++] = h->binding.slot;
    memcpy(out + n, h->binding.iv, 16);
    n += 16;
    memcpy(out + n, h->binding.ciphertext, 32);
    n += 32;
    out[n++] = 1;
    out[n++] = 1;
    *len = n;
}
static FpStatus aad_index(const FpVaultHeader* h, uint32_t ctlen, uint8_t* out, size_t* len) {
    memcpy(out, "FVLT2INDEX", 10);
    memcpy(out + 10, h->vault_id.b, 16);
    p32(out + 26, (uint32_t)h->vault_version);
    p32(out + 30, ctlen);
    *len = 34;
    if(h->format_revision) {
        uint8_t serialized[FP_FVLT2_HEADER_SIZE];
        FpStatus status = fp_header_encode(h, serialized);
        if(status) return status;
        if(mbedtls_sha256(serialized, sizeof(serialized), out + *len, 0)) return FpStatusCrypto;
        *len += DigestSize;
    }
    return FpStatusOk;
}
static void aad_rec(
    const FpVaultHeader* h,
    uint32_t id,
    uint32_t epoch,
    uint32_t ctlen,
    uint8_t* out,
    size_t* len) {
    size_t n = 0;
    memcpy(out + n, "FVLT2RECORD", 11);
    n += 11;
    memcpy(out + n, h->vault_id.b, 16);
    n += 16;
    p32(out + n, id);
    n += 4;
    p32(out + n, epoch);
    n += 4;
    p32(out + n, ctlen);
    n += 4;
    *len = n;
}
/* The app serializes backend calls on its UI event thread. */
static FpStatus save_index(FpBackend* b, File* f, uint32_t* written) {
    static uint8_t pt[FP_INDEX_PT_MAX], ct[FP_INDEX_PT_MAX];
    uint8_t env[FP_INDEX_ENVELOPE_SIZE], aad[80], nonce[12], tag[16];
    size_t pos = 0;
    memset(pt, 0, sizeof(pt));
    p32(pt + pos, IDX_MAGIC);
    pos += 4;
    p16(pt + pos, (uint16_t)b->count);
    pos += 2;
    p16(pt + pos, (uint16_t)b->mode);
    pos += 2;
    for(size_t i = 0; i < b->count; i++) {
        Idx* x = &b->idx[i];
        if(pos + FP_INDEX_ENTRY_SIZE > sizeof(pt)) return FpStatusInvalid;
        p32(pt + pos, x->id);
        pos += 4;
        p32(pt + pos, x->offset);
        pos += 4;
        p32(pt + pos, x->total);
        pos += 4;
        p32(pt + pos, x->epoch);
        pos += 4;
        memcpy(pt + pos, x->service, FP_SERVICE_MAX + 1);
        pos += FP_SERVICE_MAX + 1;
        memcpy(pt + pos, x->login, FP_LOGIN_MAX + 1);
        pos += FP_LOGIN_MAX + 1;
    }
    FpKey32 k;
    if(fp_derive_index_key(&b->h.vault_id, &b->root, &k) != FpStatusOk) {
        fp_secure_zero(pt, sizeof(pt));
        return FpStatusCrypto;
    }
    fp_rng(nonce, 12);
    size_t al;
    FpStatus r = aad_index(&b->h, (uint32_t)pos, aad, &al);
    if(!r) r = fp_aead_encrypt(&k, nonce, aad, al, pt, pos, ct, tag);
    fp_secure_zero(&k, sizeof(k));
    fp_secure_zero(pt, sizeof(pt));
    if(r) return r;
    memset(env, 0, sizeof(env));
    memcpy(env, "IDIR", 4);
    p16(env + 4, 1);
    p16(env + 6, FP_INDEX_ENVELOPE_SIZE);
    p32(env + 8, (uint32_t)pos);
    memcpy(env + 16, nonce, 12);
    memcpy(env + 28, tag, 16);
    r = write_exact(f, env, sizeof(env));
    if(!r) r = write_exact(f, ct, pos);
    fp_secure_zero(ct, sizeof(ct));
    if(written) *written = (uint32_t)(sizeof(env) + pos);
    return r;
}
static FpStatus load_index(FpBackend* b, File* f) {
    static uint8_t pt[FP_INDEX_PT_MAX], ct[FP_INDEX_PT_MAX];
    uint8_t env[FP_INDEX_ENVELOPE_SIZE], aad[80];
    if(!storage_file_seek(f, b->h.index_offset, true)) return FpStatusStorage;
    FpStatus r = read_exact(f, env, sizeof(env));
    if(r || memcmp(env, "IDIR", 4) || g16(env + 6) != FP_INDEX_ENVELOPE_SIZE)
        return FpStatusCorrupt;
    uint32_t n = g32(env + 8);
    if(n < 8 || n > FP_INDEX_PT_MAX || b->h.index_size != sizeof(env) + n) return FpStatusCorrupt;
    r = read_exact(f, ct, n);
    if(r) return r;
    FpKey32 k;
    if(fp_derive_index_key(&b->h.vault_id, &b->root, &k) != FpStatusOk) {
        fp_secure_zero(pt, sizeof(pt));
        return FpStatusCrypto;
    }
    size_t al;
    r = aad_index(&b->h, n, aad, &al);
    if(!r) r = fp_aead_decrypt(&k, env + 16, aad, al, ct, n, env + 28, pt);
    fp_secure_zero(&k, sizeof(k));
    fp_secure_zero(ct, sizeof(ct));
    if(r) {
        fp_secure_zero(pt, sizeof(pt));
        return r;
    }
    size_t pos = 0;
    if(n < 8 || g32(pt) != IDX_MAGIC) {
        fp_secure_zero(pt, sizeof(pt));
        return FpStatusCorrupt;
    }
    pos = 4;
    uint16_t cnt = g16(pt + pos);
    pos += 2;
    uint16_t mode = g16(pt + pos);
    pos += 2;
    if(cnt != b->h.record_count || cnt > FP_MAX_RECORDS || mode > 1 ||
       n != 8 + cnt * FP_INDEX_ENTRY_SIZE) {
        fp_secure_zero(pt, sizeof(pt));
        return FpStatusCorrupt;
    }
    b->count = cnt;
    b->mode = (FpSecurityMode)mode;
    b->next_id = 1;
    for(size_t i = 0; i < cnt; i++) {
        size_t need = 16 + FP_SERVICE_MAX + 1 + FP_LOGIN_MAX + 1;
        if(need > n - pos) {
            fp_secure_zero(pt, sizeof(pt));
            return FpStatusCorrupt;
        }
        Idx* x = &b->idx[i];
        x->id = g32(pt + pos);
        pos += 4;
        x->offset = g32(pt + pos);
        pos += 4;
        x->total = g32(pt + pos);
        pos += 4;
        x->epoch = g32(pt + pos);
        pos += 4;
        memcpy(x->service, pt + pos, FP_SERVICE_MAX + 1);
        pos += FP_SERVICE_MAX + 1;
        memcpy(x->login, pt + pos, FP_LOGIN_MAX + 1);
        pos += FP_LOGIN_MAX + 1;
        x->service[FP_SERVICE_MAX] = 0;
        x->login[FP_LOGIN_MAX] = 0;
        if(!x->id || x->id == UINT32_MAX || !x->epoch || x->offset < b->h.records_offset ||
           x->offset > b->h.file_size || x->total < FP_RECORD_ENVELOPE_SIZE ||
           x->total > b->h.file_size - x->offset) {
            fp_secure_zero(pt, sizeof(pt));
            return FpStatusCorrupt;
        }
        for(size_t j = 0; j < i; j++) {
            const Idx* y = &b->idx[j];
            if(y->id == x->id ||
               (y->offset < x->offset + x->total && x->offset < y->offset + y->total)) {
                fp_secure_zero(pt, sizeof(pt));
                return FpStatusCorrupt;
            }
        }
        if(x->id >= b->next_id) b->next_id = x->id + 1;
    }
    fp_secure_zero(pt, sizeof(pt));
    return FpStatusOk;
}
static FpStatus decrypt_record(FpBackend* b, const Idx* x, FpRecordView* out, const char* path) {
    uint8_t env[FP_RECORD_ENVELOPE_SIZE], ct[FP_RECORD_CT_MAX], pt[FP_RECORD_PT_MAX], aad[64];
    File* f = storage_file_alloc(b->st);
    if(!storage_file_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        storage_file_close(f);
        storage_file_free(f);
        return FpStatusStorage;
    }
    if(!storage_file_seek(f, x->offset, true)) {
        storage_file_close(f);
        storage_file_free(f);
        return FpStatusStorage;
    }
    FpStatus r = read_exact(f, env, sizeof(env));
    if(r || memcmp(env, "RECD", 4) || g32(env + 12) != x->id) {
        storage_file_close(f);
        storage_file_free(f);
        return FpStatusCorrupt;
    }
    uint32_t n = g32(env + 36);
    if(n > sizeof(ct) || x->total != sizeof(env) + n) {
        storage_file_close(f);
        storage_file_free(f);
        return FpStatusCorrupt;
    }
    r = read_exact(f, ct, n);
    storage_file_close(f);
    storage_file_free(f);
    if(r) return r;
    FpKey32 k;
    if(fp_derive_record_key(&b->h.vault_id, &b->root, x->id, x->epoch, &k) != FpStatusOk)
        return FpStatusCrypto;
    size_t al;
    aad_rec(&b->h, x->id, x->epoch, n, aad, &al);
    bool authenticated_flags = memcmp(env + 72, "FLAG", 4) == 0;
    if(authenticated_flags) {
        memcpy(aad + al, env + 72, 4);
        al += 4;
        aad[al++] = env[10];
    }
    r = fp_aead_decrypt(&k, env + 40, aad, al, ct, n, env + 52, pt);
    fp_secure_zero(&k, sizeof(k));
    fp_secure_zero(ct, sizeof(ct));
    if(r) {
        fp_secure_zero(pt, sizeof(pt));
        return r;
    }
    if(n < 12 || g32(pt) != REC_MAGIC) {
        fp_secure_zero(pt, sizeof(pt));
        return FpStatusCorrupt;
    }
    uint16_t sl = g16(pt + 4), ll = g16(pt + 6), pl = g16(pt + 8), dl = g16(pt + 10);
    size_t need = 12u + sl + ll + pl + dl;
    if(sl > FP_SERVICE_MAX || ll > FP_LOGIN_MAX || pl > FP_PASSWORD_MAX || dl > FP_DOMAIN_MAX ||
       need != n) {
        fp_secure_zero(pt, sizeof(pt));
        return FpStatusCorrupt;
    }
    memset(out, 0, sizeof(*out));
    out->id = x->id;
    size_t q = 12;
    memcpy(out->service, pt + q, sl);
    q += sl;
    memcpy(out->login, pt + q, ll);
    q += ll;
    memcpy(out->password, pt + q, pl);
    q += pl;
    memcpy(out->expected_domain, pt + q, dl);
    out->high_value = !authenticated_flags || (env[10] & 1) != 0;
    fp_secure_zero(pt, sizeof(pt));
    return FpStatusOk;
}
static FpStatus wrap_normal(FpBackend* b, const uint8_t* master, size_t length) {
    FpVaultHeader* h = &b->h;
    FpKey32 user, device, kek;
    h->kdf_id = h->kdf_version = 1;
    h->kdf_p1 = FP_PBKDF2_ITERATIONS;
    fp_rng(h->kdf_salt, sizeof(h->kdf_salt));
    FpStatus status = fp_kdf_user(master, length, h->kdf_salt, h->kdf_p1, &user);
    if(!status) status = fp_device_create(&h->vault_id, &h->binding, &device);
    if(!status) status = fp_derive_normal_kek(&h->vault_id, &user, &device, &kek);
    if(!status) {
        h->normal.type = h->normal.version = h->normal.aead = 1;
        fp_rng(h->normal.nonce, sizeof(h->normal.nonce));
        uint8_t aad[128];
        size_t n;
        aad_root(h, aad, &n);
        status = fp_aead_encrypt(
            &kek,
            h->normal.nonce,
            aad,
            n,
            b->root.b,
            sizeof(b->root.b),
            h->normal.ciphertext,
            h->normal.tag);
    }
    fp_secure_zero(&user, sizeof(user));
    fp_secure_zero(&device, sizeof(device));
    fp_secure_zero(&kek, sizeof(kek));
    return status;
}

static bool valid_code(const char* code) {
    if(!code) return false;
    for(size_t i = 0; i < FP_CODE_LEN; ++i)
        if(!code[i] || !strchr("0123456789ABCDEF", code[i])) return false;
    return !code[FP_CODE_LEN];
}

FpStatus fp_backend_make_recovery_code(char code[FP_CODE_LEN + 1]) {
    if(!code) return FpStatusInvalid;
    uint8_t bytes[16];
    FpStatus status = fp_rng(bytes, sizeof(bytes));
    if(!status) encode_code(bytes, code);
    fp_secure_zero(bytes, sizeof(bytes));
    return status;
}

static FpStatus recovery_wrapper(FpBackend* b, const char* code, bool seal) {
    if(!valid_code(code)) return FpStatusInvalid;
    FpRootWrapper* wrapper = &b->h.recovery;
    const uint8_t info[] = "FlipperPass/FVLT2/recovery";
    uint8_t aad[sizeof(info) - 1 + 16];
    memcpy(aad, info, sizeof(info) - 1);
    memcpy(aad + sizeof(info) - 1, b->h.vault_id.b, 16);
    if(!seal && (wrapper->type != 2 || wrapper->version != 1 || wrapper->aead != 1))
        return FpStatusUnavailable;
    FpKey32 key;
    FpStatus status = fp_hkdf(
        (const uint8_t*)code,
        FP_CODE_LEN,
        b->h.vault_id.b,
        16,
        info,
        sizeof(info) - 1,
        key.b,
        sizeof(key.b));
    if(!status && seal) {
        wrapper->type = 2;
        wrapper->version = wrapper->aead = 1;
        fp_rng(wrapper->nonce, sizeof(wrapper->nonce));
        status = fp_aead_encrypt(
            &key,
            wrapper->nonce,
            aad,
            sizeof(aad),
            b->root.b,
            sizeof(b->root.b),
            wrapper->ciphertext,
            wrapper->tag);
    } else if(!status) {
        status = fp_aead_decrypt(
            &key,
            wrapper->nonce,
            aad,
            sizeof(aad),
            wrapper->ciphertext,
            sizeof(wrapper->ciphertext),
            wrapper->tag,
            b->root.b);
    }
    fp_secure_zero(&key, sizeof(key));
    return status;
}

FpBackend* fp_backend_alloc(void) {
    FpBackend* b = calloc(1, sizeof(*b));
    if(!b) return NULL;
    b->st = furi_record_open(RECORD_STORAGE);
    b->mode = FpModeHigh;
    return b;
}
void fp_backend_free(FpBackend* b) {
    if(!b) return;
    fp_backend_lock(b);
    furi_record_close(RECORD_STORAGE);
    fp_secure_zero(b, sizeof(*b));
    free(b);
}
bool fp_backend_is_unlocked(const FpBackend* b) {
    return b && b->unlocked;
}
FpSecurityMode fp_backend_mode(const FpBackend* b) {
    return b ? b->mode : FpModeHigh;
}
static FpStatus copy_vault(Storage* storage, const char* source, const char* destination) {
    File* input = storage_file_alloc(storage);
    File* output = storage_file_alloc(storage);
    FpStatus status = FpStatusStorage;
    if(storage_file_open(input, source, FSAM_READ, FSOM_OPEN_EXISTING)) {
        bool opened = storage_file_open(output, destination, FSAM_WRITE, FSOM_CREATE_ALWAYS);
        if(opened) {
            uint8_t bytes[256];
            status = FpStatusOk;
            for(uint64_t left = storage_file_size(input); left && !status;) {
                size_t chunk = left < sizeof(bytes) ? left : sizeof(bytes);
                status = read_exact(input, bytes, chunk);
                if(!status) status = write_exact(output, bytes, chunk);
                left -= chunk;
            }
            if(!status && !storage_file_sync(output)) status = FpStatusStorage;
        }
        if(!storage_file_close(output)) status = FpStatusStorage;
    }
    storage_file_close(input);
    storage_file_free(output);
    storage_file_free(input);
    return status;
}

static FpStatus
    unwrap_normal(const FpVaultHeader* h, const uint8_t* master, size_t length, FpKey32* root) {
    FpKey32 user, device, kek;
    FpStatus status = fp_kdf_user(master, length, h->kdf_salt, h->kdf_p1, &user);
    if(!status) status = fp_device_unlock(&h->vault_id, &h->binding, &device);
    if(!status) status = fp_derive_normal_kek(&h->vault_id, &user, &device, &kek);
    if(!status) {
        uint8_t aad[128];
        size_t size;
        aad_root(h, aad, &size);
        status = fp_aead_decrypt(
            &kek,
            h->normal.nonce,
            aad,
            size,
            h->normal.ciphertext,
            sizeof(h->normal.ciphertext),
            h->normal.tag,
            root->b);
    }
    fp_secure_zero(&user, sizeof(user));
    fp_secure_zero(&device, sizeof(device));
    fp_secure_zero(&kek, sizeof(kek));
    return status;
}

static bool auth_ready(FpBackend* b) {
    return !b->auth_delayed ||
           furi_get_tick() - b->auth_failed_at >= furi_ms_to_ticks(FP_AUTH_DELAY_MS);
}

static FpStatus auth_result(FpBackend* b, FpStatus status) {
    if(status == FpStatusAuthFailed) {
        b->auth_failed_at = furi_get_tick();
        b->auth_delayed = true;
    }
    return status;
}

static FpStatus verify_master(FpBackend* b, const uint8_t* master, size_t length) {
    if(!master || !length || length > FP_MASTER_MAX) return FpStatusAuthFailed;
    if(!auth_ready(b)) return FpStatusRetryLater;
    FpStatus status = validate_checkpoint(b, FP_VAULT_PATH);
    FpKey32 root;
    if(!status) status = unwrap_normal(&b->h, master, length, &root);
    if(!status && !fp_ct_equal(root.b, b->root.b, sizeof(root.b))) status = FpStatusAuthFailed;
    fp_secure_zero(&root, sizeof(root));
    return auth_result(b, status);
}

static FpStatus load_vault(
    FpBackend* b,
    const char* path,
    const uint8_t* master,
    size_t length,
    const char* code,
    bool verify_local,
    bool pending) {
    fp_backend_lock(b);
    File* file = storage_file_alloc(b->st);
    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        FS_Error error = storage_file_get_error(file);
        storage_file_close(file);
        storage_file_free(file);
        return error == FSE_NOT_EXIST ? FpStatusNotFound : FpStatusStorage;
    }

    uint8_t header[FP_FVLT2_HEADER_SIZE];
    FpStatus status = FpStatusCorrupt;
    if(storage_file_size(file) >= sizeof(header)) {
        status = read_exact(file, header, sizeof(header));
        if(!status) status = fp_header_decode(header, &b->h);
    }
    const FpVaultHeader* h = &b->h;
    if(!status &&
       (h->file_size != storage_file_size(file) || h->index_offset != sizeof(header) ||
        h->index_size > FP_INDEX_ENVELOPE_SIZE + FP_INDEX_PT_MAX ||
        h->records_offset != sizeof(header) + h->index_size || h->records_offset > h->file_size))
        status = FpStatusCorrupt;

    if(!status) {
        status = code ? recovery_wrapper(b, code, false) :
                        unwrap_normal(h, master, length, &b->root);
    }
    if(!status) {
        status = load_index(b, file);
        if(status == FpStatusAuthFailed) status = FpStatusCorrupt;
    }
    storage_file_close(file);
    storage_file_free(file);
    if(!status && verify_local) status = check_checkpoint(b, path, pending);
    // A current authenticated checkpoint already covers every byte of the file.
    // Imports and legacy files lack that coverage and still validate each record here.
    for(size_t i = 0; (!verify_local || !h->format_revision) && i < b->count && !status; ++i) {
        FpRecordView record;
        status = decrypt_record(b, &b->idx[i], &record, path);
        if(status == FpStatusAuthFailed) status = FpStatusCorrupt;
        fp_backend_close_record(&record);
    }
    if(status) fp_backend_lock(b);
    return status;
}

FpStatus fp_backend_setup_status(FpBackend* b) {
    const char* paths[] = {FP_VAULT_PATH, FP_VAULT_BAK_PATH, FP_CHECKPOINT_A, FP_CHECKPOINT_B};
    for(size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        File* file = storage_file_alloc(b->st);
        bool found = storage_file_open(file, paths[i], FSAM_READ, FSOM_OPEN_EXISTING);
        FS_Error error = storage_file_get_error(file);
        storage_file_close(file);
        storage_file_free(file);
        if(found) return FpStatusOk;
        if(error != FSE_NOT_EXIST) return FpStatusStorage;
    }
    return FpStatusNeedsSetup;
}

FpStatus fp_backend_reset_vault(FpBackend* b) {
    if(!b) return FpStatusInvalid;
    if(b->unlocked) return FpStatusDenied;
    if(storage_sd_status(b->st) != FSE_OK) return FpStatusStorage;

    FS_Error error = storage_common_stat(b->st, FP_RESTORE_ARCHIVE, NULL);
    if(error == FSE_OK) {
        if(!storage_simply_remove_recursive(b->st, FP_RESTORE_ARCHIVE)) return FpStatusStorage;
    } else if(error != FSE_NOT_EXIST) {
        return FpStatusStorage;
    }

    // Remove recovery copies first; leave the current checkpoints until the vault is gone.
    const char* const paths[] = {
        FP_TRANSFER_PATH,
        FP_VAULT_TMP_PATH,
        FP_VAULT_BAK_PATH,
        FP_VAULT_PATH,
        FP_CHECKPOINT_A,
        FP_CHECKPOINT_B};
    for(size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        error = storage_common_remove(b->st, paths[i]);
        if(error != FSE_OK && error != FSE_NOT_EXIST) return FpStatusStorage;
    }

    if(storage_sd_status(b->st) != FSE_OK) return FpStatusStorage;
    Storage* storage = b->st;
    fp_secure_zero(b, sizeof(*b));
    b->st = storage;
    b->mode = FpModeHigh;
    return FpStatusOk;
}

static FpStatus check_external_code(FpBackend* b, const char* path, const char* code) {
    if(!code) return FpStatusOk;
    uint8_t digest[DigestSize];
    char expected[FP_CODE_LEN + 1];
    FpStatus status = file_digest(b->st, path, digest);
    if(!status) {
        encode_code(digest, expected);
        if(!fp_ct_equal(expected, code, FP_CODE_LEN)) status = FpStatusRollback;
    }
    return status;
}

static FpStatus configure_vault(FpBackend* b, FpSecurityMode mode);

FpStatus fp_backend_unlock_checked(
    FpBackend* b,
    const uint8_t* master,
    size_t length,
    const char* code) {
    if(!b || !master || !length || length > FP_MASTER_MAX) return FpStatusInvalid;
    if(code && !valid_code(code)) return FpStatusInvalid;
    if(!auth_ready(b)) return FpStatusRetryLater;
    FpStatus status = load_vault(b, FP_VAULT_PATH, master, length, NULL, true, false);
    if(!status) status = check_external_code(b, FP_VAULT_PATH, code);
    if(status == FpStatusNotFound || status == FpStatusCorrupt || status == FpStatusRollback ||
       status == FpStatusAuthFailed) {
        FpStatus pending = load_vault(b, FP_VAULT_TMP_PATH, master, length, NULL, true, true);
        // An unanchored legacy temporary file never authorizes a repair.
        if(!pending && !b->h.format_revision) pending = FpStatusRollback;
        if(!pending) pending = check_external_code(b, FP_VAULT_TMP_PATH, code);
        if(!pending) {
            status = copy_vault(b->st, FP_VAULT_TMP_PATH, FP_VAULT_PATH);
            if(!status && b->h.format_revision >= 2) {
                unsigned slot = (b->h.vault_version & 1) ^ 1;
                status = write_checkpoint(b, FP_VAULT_TMP_PATH, slot);
            }
            if(!status) status = validate_checkpoint(b, FP_VAULT_PATH);
            if(!status) storage_common_remove(b->st, FP_VAULT_TMP_PATH);
        } else if(pending == FpStatusRollback) {
            status = FpStatusRollback;
        }
    }
    if(!status) {
        b->unlocked = true;
        if(b->h.format_revision < 2) status = configure_vault(b, b->mode);
    }
    if(status) fp_backend_lock(b);
    return auth_result(b, status);
}

FpStatus fp_backend_unlock(FpBackend* b, const uint8_t* master, size_t length) {
    return fp_backend_unlock_checked(b, master, length, NULL);
}

void fp_backend_lock(FpBackend* b) {
    if(!b) return;
    fp_backend_hid_cancel(b);
    b->unlocked = false;
    fp_secure_zero(&b->root, sizeof(b->root));
    fp_secure_zero(b->idx, sizeof(b->idx));
    b->count = 0;
}
size_t fp_backend_record_count(FpBackend* b) {
    return b && b->unlocked ? b->count : 0;
}
FpStatus fp_backend_get_summary(FpBackend* b, size_t i, FpRecordSummary* out) {
    if(!b || !b->unlocked) return FpStatusLocked;
    if(!out || i >= b->count) return FpStatusInvalid;
    memset(out, 0, sizeof(*out));
    out->id = b->idx[i].id;
    memcpy(out->service, b->idx[i].service, sizeof(out->service));
    memcpy(out->login, b->idx[i].login, sizeof(out->login));
    return FpStatusOk;
}
FpStatus fp_backend_open_record(FpBackend* b, uint32_t id, FpRecordView* out) {
    if(!out) return FpStatusInvalid;
    fp_backend_close_record(out);
    if(!b || !b->unlocked) return FpStatusLocked;
    FpStatus status = validate_checkpoint(b, FP_VAULT_PATH);
    if(!status) {
        for(size_t i = 0; i < b->count; ++i) {
            if(b->idx[i].id != id) continue;
            status = decrypt_record(b, &b->idx[i], out, FP_VAULT_PATH);
            if(status) fp_backend_lock(b);
            return status;
        }
        return FpStatusNotFound;
    }
    fp_backend_lock(b);
    return status;
}

FpStatus fp_backend_record_details(FpBackend* b, uint32_t id, FpRecordDetails* details) {
    if(!details) return FpStatusInvalid;
    memset(details, 0, sizeof(*details));
    FpRecordView record;
    FpStatus status = fp_backend_open_record(b, id, &record);
    if(!status) {
        details->id = record.id;
        details->high_value = record.high_value;
        memcpy(details->service, record.service, sizeof(details->service));
        memcpy(details->login, record.login, sizeof(details->login));
        memcpy(details->expected_domain, record.expected_domain, sizeof(details->expected_domain));
    }
    fp_backend_close_record(&record);
    return status;
}

FpStatus fp_backend_reveal(FpBackend* b, uint32_t id, char output[FP_PASSWORD_MAX + 1]) {
    if(!output) return FpStatusInvalid;
    fp_secure_zero(output, FP_PASSWORD_MAX + 1);
    if(!b || !b->unlocked) return FpStatusLocked;
    if(b->mode != FpModeStandard) return FpStatusDenied;
    FpRecordView record;
    FpStatus status = fp_backend_open_record(b, id, &record);
    if(!status) memcpy(output, record.password, sizeof(record.password));
    fp_backend_close_record(&record);
    return status;
}

void fp_backend_close_record(FpRecordView* v) {
    if(v) fp_secure_zero(v, sizeof(*v));
}
static FpStatus write_record(FpBackend* b, File* file, Idx* entry, const FpRecordView* record) {
    const char* fields[] = {
        record->service, record->login, record->password, record->expected_domain};
    const size_t limits[] = {FP_SERVICE_MAX, FP_LOGIN_MAX, FP_PASSWORD_MAX, FP_DOMAIN_MAX};
    uint8_t pt[FP_RECORD_PT_MAX], ct[FP_RECORD_CT_MAX], env[FP_RECORD_ENVELOPE_SIZE] = {0};
    uint8_t aad[64];
    size_t lengths[4], size = 12, aad_len;
    for(size_t i = 0; i < 4; ++i) {
        const char* end = memchr(fields[i], 0, limits[i] + 1);
        if(!end) return FpStatusInvalid;
        lengths[i] = end - fields[i];
    }
    if(!lengths[0] || !lengths[2]) return FpStatusInvalid;
    p32(pt, REC_MAGIC);
    for(size_t i = 0; i < 4; ++i) {
        p16(pt + 4 + 2 * i, lengths[i]);
        memcpy(pt + size, fields[i], lengths[i]);
        size += lengths[i];
    }
    memcpy(env, "RECD", 4);
    memcpy(env + 72, "FLAG", 4);
    env[10] = record->high_value;
    p32(env + 12, entry->id);
    p32(env + 36, size);
    fp_rng(env + 40, 12);
    aad_rec(&b->h, entry->id, entry->epoch, size, aad, &aad_len);
    memcpy(aad + aad_len, env + 72, 4);
    aad_len += 4;
    aad[aad_len++] = env[10];
    FpKey32 key;
    FpStatus status =
        fp_derive_record_key(&b->h.vault_id, &b->root, entry->id, entry->epoch, &key);
    if(!status) status = fp_aead_encrypt(&key, env + 40, aad, aad_len, pt, size, ct, env + 52);
    fp_secure_zero(&key, sizeof(key));
    fp_secure_zero(pt, sizeof(pt));
    if(!status) status = write_exact(file, env, sizeof(env));
    if(!status) status = write_exact(file, ct, size);
    entry->total = sizeof(env) + size;
    return status;
}

static FpStatus commit_vault(
    FpBackend* b,
    FpBackend* next,
    const char* source_path,
    size_t position,
    const FpRecordView* record,
    bool deleted,
    bool keep_backup) {
    FpVaultHeader* h = &next->h;
    h->format_revision = 2;
    h->index_offset = FP_FVLT2_HEADER_SIZE;
    h->record_count = next->count;
    h->index_size = FP_INDEX_ENVELOPE_SIZE + 8 + next->count * FP_INDEX_ENTRY_SIZE;
    h->records_offset = h->index_offset + h->index_size;
    File* file = storage_file_alloc(b->st);
    bool opened = storage_file_open(file, FP_VAULT_TMP_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    FpStatus status = opened ? FpStatusOk : FpStatusStorage;
    uint8_t zeros[64] = {0};
    for(uint32_t remaining = h->records_offset; remaining && !status;) {
        size_t chunk = remaining < sizeof(zeros) ? remaining : sizeof(zeros);
        status = write_exact(file, zeros, chunk);
        remaining -= chunk;
    }

    h->file_size = h->records_offset;
    FpRecordView old;
    for(size_t i = 0; i < next->count && !status; ++i) {
        Idx* entry = &next->idx[i];
        const FpRecordView* value = record;
        if(!record || i != position) {
            size_t source = i + (deleted && i >= position);
            status = decrypt_record(b, &b->idx[source], &old, source_path);
            value = &old;
        }
        if(!status) {
            entry->offset = h->file_size;
            status = write_record(next, file, entry, value);
            if(!status) {
                memset(entry->service, 0, sizeof(entry->service));
                memset(entry->login, 0, sizeof(entry->login));
                memcpy(entry->service, value->service, strlen(value->service));
                memcpy(entry->login, value->login, strlen(value->login));
                h->file_size += entry->total;
            }
        }
        fp_backend_close_record(&old);
    }

    uint8_t header[FP_FVLT2_HEADER_SIZE];
    if(!status) status = fp_header_encode(h, header);
    if(!status && !storage_file_seek(file, 0, true)) status = FpStatusStorage;
    if(!status) status = write_exact(file, header, sizeof(header));
    if(!status) status = save_index(next, file, NULL);
    if(!status && !storage_file_sync(file)) status = FpStatusStorage;
    if(!storage_file_close(file)) status = FpStatusStorage;
    if(!status) {
        uint8_t check[FP_FVLT2_HEADER_SIZE];
        if(!storage_file_open(file, FP_VAULT_TMP_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
            storage_file_close(file);
            status = FpStatusStorage;
        } else {
            status = read_exact(file, check, sizeof(check));
            if(!status &&
               (memcmp(check, header, sizeof(check)) || storage_file_size(file) != h->file_size))
                status = FpStatusCorrupt;
            if(!status) status = load_index(next, file);
            storage_file_close(file);
        }
    }
    storage_file_free(file);
    for(size_t i = 0; i < next->count && !status; ++i) {
        status = decrypt_record(next, &next->idx[i], &old, FP_VAULT_TMP_PATH);
        fp_backend_close_record(&old);
    }

    if(status) {
        storage_common_remove(b->st, FP_VAULT_TMP_PATH);
        return status;
    }

    if(keep_backup) status = copy_vault(b->st, FP_VAULT_PATH, FP_VAULT_BAK_PATH);
    unsigned slot = h->vault_version & 1;
    if(!status) status = write_checkpoint(next, FP_VAULT_TMP_PATH, slot);
    if(!status) status = copy_vault(b->st, FP_VAULT_TMP_PATH, FP_VAULT_PATH);
    if(!status) status = write_checkpoint(next, FP_VAULT_TMP_PATH, slot ^ 1);
    if(!status) status = validate_checkpoint(next, FP_VAULT_PATH);
    if(status) {
        /* The checkpoint may have advanced. Keep the staged vault for unlock. */
        fp_backend_lock(b);
    } else {
        *b = *next;
        b->unlocked = true;
        storage_common_remove(b->st, FP_VAULT_TMP_PATH);
    }
    return status;
}

static FpStatus rewrite_vault(FpBackend* b, uint32_t id, const FpRecordView* record) {
    if(!b || !b->unlocked) return FpStatusLocked;
    FpStatus status = validate_checkpoint(b, FP_VAULT_PATH);
    if(status) return status;
    size_t position = 0;
    while(position < b->count && b->idx[position].id != id)
        ++position;
    if(id && position == b->count) return FpStatusNotFound;
    if(!id && (!record || b->count == FP_MAX_RECORDS || b->next_id == UINT32_MAX))
        return FpStatusInvalid;
    if(id && record && b->idx[position].epoch == UINT32_MAX) return FpStatusInvalid;
    if(b->h.vault_version >= UINT32_MAX) return FpStatusDenied;

    FpBackend* next = malloc(sizeof(*next));
    if(!next) return FpStatusUnavailable;
    *next = *b;
    ++next->h.vault_version;
    if(!id) {
        position = next->count++;
        next->idx[position] = (Idx){.id = next->next_id++, .epoch = 1};
    } else if(record) {
        ++next->idx[position].epoch;
    } else {
        --next->count;
        memmove(
            &next->idx[position],
            &next->idx[position + 1],
            (next->count - position) * sizeof(Idx));
    }

    status = commit_vault(b, next, FP_VAULT_PATH, position, record, id && !record, true);
    fp_secure_zero(next, sizeof(*next));
    free(next);
    return status;
}

static FpStatus configure_vault(FpBackend* b, FpSecurityMode mode) {
    if(!b || !b->unlocked) return FpStatusLocked;
    if(b->h.vault_version >= UINT32_MAX) return FpStatusDenied;
    FpStatus status = validate_checkpoint(b, FP_VAULT_PATH);
    if(status) return status;
    FpBackend* next = malloc(sizeof(*next));
    if(!next) return FpStatusUnavailable;
    *next = *b;
    ++next->h.vault_version;
    next->mode = mode;
    status = commit_vault(b, next, FP_VAULT_PATH, 0, NULL, false, true);
    fp_secure_zero(next, sizeof(*next));
    free(next);
    return status;
}

FpStatus
    fp_backend_set_mode(FpBackend* b, FpSecurityMode mode, const uint8_t* master, size_t length) {
    if(!b || !b->unlocked) return FpStatusLocked;
    if(mode != FpModeHigh && mode != FpModeStandard) return FpStatusInvalid;
    if(mode == b->mode) return FpStatusOk;
    if(mode == FpModeStandard) {
        FpStatus status = verify_master(b, master, length);
        if(status) return status;
    }
    return configure_vault(b, mode);
}

static FpStatus rekey_vault(
    FpBackend* b,
    const uint8_t* master,
    size_t length,
    const char* recovery,
    const char* source,
    bool restore) {
    if(!restore && b->h.vault_version >= UINT32_MAX) return FpStatusDenied;
    FpBackend* next = malloc(sizeof(*next));
    if(!next) return FpStatusUnavailable;
    *next = *b;
    next->h.vault_version = restore ? 1 : b->h.vault_version + 1;
    if(restore) {
        fp_rng(next->h.vault_id.b, sizeof(next->h.vault_id.b));
        next->mode = FpModeHigh;
    }
    fp_rng(next->root.b, sizeof(next->root.b));
    memset(&next->h.recovery, 0, sizeof(next->h.recovery));
    FpStatus status = wrap_normal(next, master, length);
    if(!status && recovery) status = recovery_wrapper(next, recovery, true);
    if(!status) status = commit_vault(b, next, source, 0, NULL, false, !restore);
    fp_secure_zero(next, sizeof(*next));
    free(next);
    return status;
}

FpStatus fp_backend_enroll_recovery(
    FpBackend* b,
    const char* code,
    const uint8_t* master,
    size_t length) {
    if(!b || !b->unlocked) return FpStatusLocked;
    if(!valid_code(code)) return FpStatusInvalid;
    FpStatus status = verify_master(b, master, length);
    if(!status) status = rekey_vault(b, master, length, code, FP_VAULT_PATH, false);
    return status;
}

FpStatus fp_backend_change_master(
    FpBackend* b,
    const uint8_t* old_master,
    size_t old_length,
    const uint8_t* new_master,
    size_t new_length) {
    if(!b || !b->unlocked) return FpStatusLocked;
    if(!new_master || new_length > FP_MASTER_MAX) return FpStatusInvalid;
    if(new_length < FP_MASTER_MIN) return FpStatusWeakMaster;
    FpStatus status = verify_master(b, old_master, old_length);
    if(!status) status = rekey_vault(b, new_master, new_length, NULL, FP_VAULT_PATH, false);
    return status;
}

FpStatus fp_backend_inspect_backup(
    FpBackend* b,
    const uint8_t* master,
    size_t length,
    FpBackupView* backup) {
    if(!b || !master || !length || length > FP_MASTER_MAX || !backup) return FpStatusInvalid;
    if(b->unlocked) return FpStatusDenied;
    if(!auth_ready(b)) return FpStatusRetryLater;
    FpStatus status = load_vault(b, FP_VAULT_BAK_PATH, master, length, NULL, false, false);
    if(!status) {
        backup->version = b->h.vault_version;
        status = file_digest(b->st, FP_VAULT_BAK_PATH, backup->digest);
    }
    fp_backend_lock(b);
    return auth_result(b, status);
}

static FpStatus archive_restore_files(FpBackend* b) {
    FS_Error result = storage_common_mkdir(b->st, FP_RESTORE_ARCHIVE);
    if(result == FSE_EXIST) return FpStatusArchiveExists;
    if(result != FSE_OK) return FpStatusStorage;
    const char* const source[] = {
        FP_VAULT_PATH, FP_VAULT_BAK_PATH, FP_VAULT_TMP_PATH, FP_CHECKPOINT_A, FP_CHECKPOINT_B};
    const char* const archive[] = {
        FP_RESTORE_ARCHIVE "/vault.db",
        FP_RESTORE_ARCHIVE "/vault.db.bak",
        FP_RESTORE_ARCHIVE "/vault.tmp",
        FP_RESTORE_ARCHIVE "/checkpoint.a",
        FP_RESTORE_ARCHIVE "/checkpoint.b"};
    for(size_t i = 0; i < sizeof(source) / sizeof(source[0]); ++i) {
        result = storage_common_stat(b->st, source[i], NULL);
        if(result == FSE_NOT_EXIST) continue;
        if(result != FSE_OK) return FpStatusStorage;
        FpStatus status = copy_vault(b->st, source[i], archive[i]);
        if(status) return status;
        uint8_t original[DigestSize], copied[DigestSize];
        status = file_digest(b->st, source[i], original);
        if(!status) status = file_digest(b->st, archive[i], copied);
        if(status || !fp_ct_equal(original, copied, sizeof(original))) return FpStatusStorage;
    }
    return FpStatusOk;
}

FpStatus fp_backend_restore_backup(
    FpBackend* b,
    const uint8_t* master,
    size_t length,
    const FpBackupView* expected) {
    if(!b || b->unlocked || !master || !length || length > FP_MASTER_MAX || !expected)
        return FpStatusInvalid;
    if(!auth_ready(b)) return FpStatusRetryLater;
    FpStatus status = load_vault(b, FP_VAULT_BAK_PATH, master, length, NULL, false, false);
    uint8_t digest[DigestSize];
    if(!status) status = file_digest(b->st, FP_VAULT_BAK_PATH, digest);
    if(!status && (expected->version != b->h.vault_version ||
                   !fp_ct_equal(expected->digest, digest, sizeof(digest))))
        status = FpStatusMismatch;
    if(!status) status = archive_restore_files(b);
    if(!status) status = rekey_vault(b, master, length, NULL, FP_VAULT_BAK_PATH, true);
    fp_backend_lock(b);
    return auth_result(b, status);
}

static FpStatus provision(
    FpBackend* b,
    const char* code,
    const char* check,
    const uint8_t* master,
    size_t length) {
    if(!b || !master || length > FP_MASTER_MAX) return FpStatusInvalid;
    if(length < FP_MASTER_MIN) return FpStatusWeakMaster;
    if(!auth_ready(b)) return FpStatusRetryLater;
    FpStatus status = fp_backend_setup_status(b);
    if(status != FpStatusNeedsSetup) return status ? status : FpStatusDenied;
    FpBackend* next = calloc(1, sizeof(*next));
    if(!next) return FpStatusUnavailable;
    if(code) {
        status = load_vault(b, FP_TRANSFER_PATH, NULL, 0, code, false, false);
        if(!status) status = check_external_code(b, FP_TRANSFER_PATH, check);
    } else {
        fp_backend_lock(b);
        status = FpStatusOk;
    }
    if(!status) {
        next->st = b->st;
        next->count = b->count;
        memcpy(next->idx, b->idx, b->count * sizeof(Idx));
        next->h.vault_version = 1;
        next->mode = FpModeHigh;
        fp_rng(next->h.vault_id.b, 16);
        fp_rng(next->root.b, sizeof(next->root.b));
        status = wrap_normal(next, master, length);
        if(!status && code) status = recovery_wrapper(next, code, true);
        if(!status) {
            storage_common_mkdir(b->st, FP_DATA_DIR);
            status = commit_vault(b, next, FP_TRANSFER_PATH, 0, NULL, false, false);
        }
    }
    fp_secure_zero(next, sizeof(*next));
    free(next);
    if(status) fp_backend_lock(b);
    return auth_result(b, status);
}

FpStatus fp_backend_create(FpBackend* b, const uint8_t* master, size_t length) {
    return provision(b, NULL, NULL, master, length);
}

FpStatus fp_backend_transfer(
    FpBackend* b,
    const char* recovery,
    const char* check,
    const uint8_t* master,
    size_t length) {
    if(!valid_code(recovery) || (check && !valid_code(check))) return FpStatusInvalid;
    return provision(b, recovery, check, master, length);
}

bool fp_backend_has_recovery(const FpBackend* b) {
    return b && b->unlocked && b->h.recovery.type == 2;
}

FpStatus fp_backend_check_code(FpBackend* b, char code[FP_CODE_LEN + 1]) {
    if(!b || !b->unlocked) return FpStatusLocked;
    uint8_t digest[DigestSize];
    FpStatus status = validate_checkpoint(b, FP_VAULT_PATH);
    if(!status) status = file_digest(b->st, FP_VAULT_PATH, digest);
    if(!status) encode_code(digest, code);
    return status;
}

FpStatus fp_backend_save_record_confirmed(
    FpBackend* b,
    const FpRecordView* record,
    const uint8_t* master,
    size_t length) {
    if(!record || !record->id) return FpStatusInvalid;
    if(!record->high_value) {
        FpRecordView previous;
        FpStatus status = fp_backend_open_record(b, record->id, &previous);
        bool relaxing = !status && previous.high_value;
        fp_backend_close_record(&previous);
        if(status) return status;
        if(relaxing) {
            status = verify_master(b, master, length);
            if(status) return status;
        }
    }
    return rewrite_vault(b, record->id, record);
}

FpStatus fp_backend_save_record(FpBackend* b, const FpRecordView* record) {
    return fp_backend_save_record_confirmed(b, record, NULL, 0);
}

FpStatus fp_backend_delete_record(FpBackend* b, uint32_t id) {
    if(!id) return FpStatusInvalid;
    return rewrite_vault(b, id, NULL);
}

FpStatus fp_backend_add_record(FpBackend* b, const FpRecordView* record) {
    return rewrite_vault(b, 0, record);
}

FpStatus fp_backend_generate_password(FpBackend* b, char* out, size_t cap, size_t len) {
    if(!b || !b->unlocked) return FpStatusLocked;
    if(!out || len < 16 || len > FP_PASSWORD_MAX || cap <= len) return FpStatusInvalid;
    static const char alphabet[] =
        "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%&*+-_";
    const size_t alphabet_size = sizeof(alphabet) - 1;
    const size_t limit = 256 / alphabet_size * alphabet_size;
    uint8_t sample[FP_PASSWORD_MAX];
    size_t written = 0;
    while(written < len) {
        fp_rng(sample, sizeof(sample));
        for(size_t i = 0; i < sizeof(sample) && written < len; ++i) {
            if(sample[i] < limit) out[written++] = alphabet[sample[i] % alphabet_size];
        }
    }
    out[len] = 0;
    fp_secure_zero(sample, sizeof(sample));
    return FpStatusOk;
}

enum {
    UsbWaiting,
    UsbConnected,
    UsbLost
};
static atomic_uint hid_link;
static atomic_bool hid_cancel_requested;

void fp_backend_hid_request_cancel(void) {
    atomic_store(&hid_cancel_requested, true);
}

static void hid_link_changed(bool connected, void* context) {
    (void)context;
    unsigned expected = connected ? UsbWaiting : UsbConnected;
    unsigned next = connected ? UsbConnected : UsbLost;
    atomic_compare_exchange_strong(&hid_link, &expected, next);
}

static FpStatus hid_cleanup(FpBackend* b, FpStatus status) {
    if(!b->hid.active) return status;
    furi_hal_hid_set_state_callback(NULL, NULL);
    furi_hal_hid_kb_release_all();
    if(b->hid.previous != &usb_hid && !furi_hal_usb_set_config(b->hid.previous, NULL))
        status = FpStatusUnavailable;
    fp_secure_zero(&b->hid, sizeof(b->hid));
    return status;
}

void fp_backend_hid_cancel(FpBackend* b) {
    if(b && b->hid.active) hid_cleanup(b, FpStatusCancelled);
}

FpStatus fp_backend_hid_start(FpBackend* b, uint32_t id) {
    if(!b || !b->unlocked) return FpStatusLocked;
    if(b->hid.active) return FpStatusDenied;
    FpRecordDetails details;
    FpStatus status = fp_backend_record_details(b, id, &details);
    if(status) return status;
    if(details.high_value) return FpStatusDenied;

    atomic_store(&hid_cancel_requested, false);
    b->hid.previous = furi_hal_usb_get_config();
    if(b->hid.previous != &usb_hid && !furi_hal_usb_set_config(&usb_hid, NULL))
        return FpStatusUnavailable;
    b->hid.active = true;
    b->hid.id = id;
    b->hid.tick = furi_get_tick();
    atomic_store(&hid_link, UsbWaiting);
    furi_hal_hid_set_state_callback(hid_link_changed, NULL);
    return FpStatusOk;
}

uint32_t fp_backend_hid_seconds(const FpBackend* b) {
    if(!b->hid.active || !b->hid.connected || b->hid.password[0]) return 0;
    uint32_t second = furi_ms_to_ticks(1000);
    uint32_t remaining = furi_ms_to_ticks(FP_HID_COUNTDOWN_MS);
    uint32_t elapsed = furi_get_tick() - b->hid.tick;
    return elapsed < remaining ? (remaining - elapsed + second - 1) / second : 0;
}

static bool hid_finish(FpBackend* b, FpStatus outcome, FpStatus* status) {
    *status = hid_cleanup(b, outcome);
    if(b->mode == FpModeHigh) fp_backend_lock(b);
    return true;
}

bool fp_backend_hid_poll(FpBackend* b, FpStatus* status) {
    if(!b->hid.active) return false;
    if(atomic_load(&hid_cancel_requested)) return hid_finish(b, FpStatusCancelled, status);
    uint32_t now = furi_get_tick();
    uint32_t elapsed = now - b->hid.tick;
    unsigned link = atomic_load(&hid_link);
    if(link == UsbLost || (link == UsbConnected && !furi_hal_hid_is_connected()))
        return hid_finish(b, FpStatusUnavailable, status);
    if(!b->hid.connected) {
        if(link != UsbConnected) {
            if(elapsed >= furi_ms_to_ticks(FP_HID_CONNECT_MS))
                return hid_finish(b, FpStatusUnavailable, status);
            return false;
        }
        if(!furi_hal_hid_kb_release_all()) return hid_finish(b, FpStatusUnavailable, status);
        b->hid.connected = true;
        b->hid.tick = now;
        return false;
    }
    if(!b->hid.password[0]) {
        if(elapsed < furi_ms_to_ticks(FP_HID_COUNTDOWN_MS)) return false;
        FpRecordView view;
        FpStatus result = fp_backend_open_record(b, b->hid.id, &view);
        if(!result && view.high_value) result = FpStatusDenied;
        if(!result && !view.password[0]) result = FpStatusInvalid;
        if(!result) {
            for(size_t i = 0; view.password[i]; ++i) {
                unsigned char ch = view.password[i];
                if(ch < 32 || ch > 126 || HID_ASCII_TO_KEY(ch) == HID_KEYBOARD_NONE) {
                    result = FpStatusInvalid;
                    break;
                }
            }
        }
        if(!result) memcpy(b->hid.password, view.password, sizeof(view.password));
        fp_backend_close_record(&view);
        if(result) return hid_finish(b, result, status);
    } else if(elapsed < furi_ms_to_ticks(18)) {
        return false;
    }

    if(atomic_load(&hid_cancel_requested)) return hid_finish(b, FpStatusCancelled, status);
    if(atomic_load(&hid_link) != UsbConnected || !furi_hal_hid_is_connected())
        return hid_finish(b, FpStatusUnavailable, status);
    uint16_t key = HID_ASCII_TO_KEY(b->hid.password[b->hid.position]);
    if(b->hid.pressed) {
        if(!furi_hal_hid_kb_release(key)) return hid_finish(b, FpStatusUnavailable, status);
        b->hid.pressed = false;
        if(!b->hid.password[++b->hid.position]) return hid_finish(b, FpStatusOk, status);
    } else {
        if(!furi_hal_hid_kb_press(key)) return hid_finish(b, FpStatusUnavailable, status);
        b->hid.pressed = true;
    }
    b->hid.tick = furi_get_tick();
    return false;
}
