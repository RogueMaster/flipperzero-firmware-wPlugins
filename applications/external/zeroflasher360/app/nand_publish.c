/* SPDX-License-Identifier: GPL-2.0-only */
#include "nand_publish.h"
#include "nand_sha256.h"
#include <string.h>
/* ZeroFlasher360 opts into larger storage requests without enlarging its app stack.
 * Other consumers retain the original 512-byte implementation. */
#ifdef NAND_PUBLISH_BUFFER_BYTES
#include "nand_optional_alloc.h"
#include <stdlib.h>
#if NAND_PUBLISH_BUFFER_BYTES < 512 || NAND_PUBLISH_BUFFER_BYTES > 65535
#error "Publication buffer must fit one storage request"
#endif
#define PUB_BUFFER_SETUP                                                                 \
    uint8_t fallback[512];                                                               \
    size_t capacity = size < NAND_PUBLISH_BUFFER_BYTES ? (size_t)size :                  \
                                                         NAND_PUBLISH_BUFFER_BYTES;      \
    uint8_t* allocated =                                                                 \
        size > 512 && size <= UINT32_MAX ? nand_optional_alloc(capacity, malloc) : NULL; \
    if(!allocated && size <= UINT32_MAX && capacity > 4096u) {                           \
        capacity = 4096u;                                                                \
        allocated = nand_optional_alloc(capacity, malloc);                               \
    }                                                                                    \
    uint8_t* buf = allocated ? allocated : fallback;                                     \
    if(!allocated) capacity = sizeof fallback
#define PUB_BUFFER_SIZE capacity
#define PUB_BUFFER_RELEASE() \
    do {                     \
        wipe(buf, capacity); \
        free(allocated);     \
    } while(0)
#else
#define PUB_BUFFER_SETUP     uint8_t buf[512]
#define PUB_BUFFER_SIZE      sizeof buf
#define PUB_BUFFER_RELEASE() wipe(buf, sizeof buf)
#endif
bool nand_pub_open(File* f, const char* p, int a, int m) {
    if(!f || !storage_file_open(f, p, a, m)) return false;
    if(storage_file_get_error(f) == FSE_OK) return true;
    storage_file_close(f);
    return false;
}
bool nand_pub_close(File* f) {
    return f && storage_file_close(f) && storage_file_get_error(f) == FSE_OK;
}
size_t nand_pub_read(File* f, void* p, size_t n) {
    if(!f) return 0;
    size_t r = storage_file_read(f, p, n);
    return storage_file_get_error(f) == FSE_OK ? r : 0;
}
size_t nand_pub_write(File* f, const void* p, size_t n) {
    if(!f) return 0;
    size_t r = storage_file_write(f, p, n);
    return storage_file_get_error(f) == FSE_OK ? r : 0;
}
bool nand_pub_sync(File* f) {
    return f && storage_file_sync(f) && storage_file_get_error(f) == FSE_OK;
}
bool nand_pub_seek(File* f, uint32_t p, bool a) {
    return f && storage_file_seek(f, p, a) && storage_file_get_error(f) == FSE_OK;
}
uint64_t nand_pub_size(File* f) {
    if(!f) return UINT64_MAX;
    uint64_t n = storage_file_size(f);
    return storage_file_get_error(f) == FSE_OK ? n : UINT64_MAX;
}
static void wipe(uint8_t* p, size_t n) {
    volatile uint8_t* v = p;
    while(n--)
        *v++ = 0;
}
static bool poll(NandPublishProgress cb, void* ctx, uint32_t off, uint32_t n) {
    return !cb || cb(ctx, off, n);
}
bool nand_publish_hash(
    Storage* s,
    const char* path,
    uint8_t digest[32],
    uint32_t* bytes,
    NandPublishProgress cb,
    void* ctx) {
    if(digest) memset(digest, 0, 32);
    if(bytes) *bytes = 0;
    if(!s || !path || !*path || !digest || !bytes) return false;
    File* f = storage_file_alloc(s);
    if(!f) return false;
    bool opened = nand_pub_open(f, path, FSAM_READ, FSOM_OPEN_EXISTING);
    uint64_t size = opened ? nand_pub_size(f) : UINT64_MAX;
    bool ok = size <= UINT32_MAX;
    PUB_BUFFER_SETUP;
    NandSha256 hash;
    nand_sha256_init(&hash);
    for(uint32_t off = 0; ok && off < size;) {
        size_t n = (size_t)size - off;
        if(n > PUB_BUFFER_SIZE) n = PUB_BUFFER_SIZE;
        ok = poll(cb, ctx, off, (uint32_t)size) && nand_pub_read(f, buf, n) == n;
        if(ok) nand_sha256_update(&hash, buf, n);
        off += (uint32_t)n;
    }
    if(ok) ok = nand_pub_size(f) == size;
    if(opened && !nand_pub_close(f)) ok = false;
    storage_file_free(f);
    PUB_BUFFER_RELEASE();
    if(ok) ok = poll(cb, ctx, (uint32_t)size, (uint32_t)size);
    if(ok) {
        nand_sha256_final(&hash, digest);
        *bytes = (uint32_t)size;
    }
    wipe((uint8_t*)&hash, sizeof hash);
    return ok;
}
static bool verify(
    Storage* s,
    const char* path,
    uint32_t bytes,
    const uint8_t expected[32],
    NandPublishProgress cb,
    void* ctx) {
    uint8_t digest[32];
    uint32_t size;
    return nand_publish_hash(s, path, digest, &size, cb, ctx) && size == bytes &&
           !memcmp(digest, expected, 32);
}
static bool publish(
    Storage* s,
    const char* stage,
    const char* final,
    const uint8_t* data,
    size_t size,
    const uint8_t* expected,
    NandPublishProgress cb,
    void* ctx) {
    if(!s || !final || !*final || (stage && (!*stage || !strcmp(stage, final))) ||
       (!stage && !data) || size > UINT32_MAX ||
       storage_common_stat(s, final, NULL) != FSE_NOT_EXIST)
        return false;
    File* input = NULL;
    bool input_open = false, output_open = false, ok = false;
    File* output = storage_file_alloc(s);
    if(!output) return false;
    if(stage) {
        input = storage_file_alloc(s);
        if(!input) goto done;
        input_open = nand_pub_open(input, stage, FSAM_READ, FSOM_OPEN_EXISTING);
        if(!input_open) goto done;
        uint64_t n = nand_pub_size(input);
        if(n > UINT32_MAX) goto done;
        size = (size_t)n;
        uint64_t total, available;
        if(storage_common_fs_info(s, "/ext", &total, &available) != FSE_OK ||
           available < n + 1048576u)
            goto done;
    }
    if(!poll(cb, ctx, 0, (uint32_t)size)) goto done;
    output_open = nand_pub_open(output, final, FSAM_WRITE, FSOM_CREATE_NEW);
    if(!output_open) goto done;
    PUB_BUFFER_SETUP;
    uint8_t digest[32];
    NandSha256 hash;
    nand_sha256_init(&hash);
    ok = true;
    for(uint32_t off = 0; ok && off < size;) {
        size_t n = size - off;
        if(n > PUB_BUFFER_SIZE) n = PUB_BUFFER_SIZE;
        ok = poll(cb, ctx, off, (uint32_t)size);
        if(ok) {
            if(stage)
                ok = nand_pub_read(input, buf, n) == n;
            else
                memcpy(buf, data + off, n);
        }
        if(ok) {
            nand_sha256_update(&hash, buf, n);
            ok = nand_pub_write(output, buf, n) == n;
        }
        off += (uint32_t)n;
    }
    if(ok)
        ok = nand_pub_sync(output) && nand_pub_size(output) == size &&
             (!stage || nand_pub_size(input) == size);
    if(!nand_pub_close(output)) ok = false;
    output_open = false;
    if(input_open) {
        if(!nand_pub_close(input)) ok = false;
        input_open = false;
    }
#ifdef NAND_PUBLISH_BUFFER_BYTES
    /* Verification allocates separately; never retain two large buffers. */
    PUB_BUFFER_RELEASE();
#endif
    if(ok) {
        nand_sha256_final(&hash, digest);
        ok = (!expected || !memcmp(digest, expected, 32)) &&
             verify(s, final, (uint32_t)size, digest, cb, ctx) &&
             (!stage || verify(s, stage, (uint32_t)size, digest, cb, ctx));
    }
#ifndef NAND_PUBLISH_BUFFER_BYTES
    PUB_BUFFER_RELEASE();
#endif
    wipe((uint8_t*)&hash, sizeof hash);
done:
    if(output_open && !nand_pub_close(output)) ok = false;
    if(input_open && !nand_pub_close(input)) ok = false;
    if(input) storage_file_free(input);
    storage_file_free(output);
    return ok;
}
bool nand_publish_copy(
    Storage* s,
    const char* from,
    const char* to,
    const uint8_t expected[32],
    NandPublishProgress cb,
    void* ctx) {
    return from && expected && publish(s, from, to, NULL, 0, expected, cb, ctx);
}
bool nand_publish_file(
    Storage* s,
    const char* from,
    const char* to,
    const uint8_t expected[32],
    NandPublishProgress cb,
    void* ctx) {
    /* Only disposable .part files may be retired automatically. */
    if(!from || strlen(from) < 5 || strcmp(from + strlen(from) - 5, ".part")) return false;
    return publish(s, from, to, NULL, 0, expected, cb, ctx) &&
           storage_common_remove(s, from) == FSE_OK &&
           storage_common_stat(s, from, NULL) == FSE_NOT_EXIST;
}
bool nand_publish_bytes(
    Storage* s,
    const char* to,
    const void* data,
    size_t n,
    NandPublishProgress cb,
    void* ctx) {
    return publish(s, NULL, to, data, n, NULL, cb, ctx);
}
#undef PUB_BUFFER_SETUP
#undef PUB_BUFFER_SIZE
#undef PUB_BUFFER_RELEASE
bool nand_publish_status(void* ctx, uint32_t done, uint32_t total) {
    NandPublishStatus* p = ctx;
    return !p->callback || p->callback(p->context, "Verify published file", done, total);
}
