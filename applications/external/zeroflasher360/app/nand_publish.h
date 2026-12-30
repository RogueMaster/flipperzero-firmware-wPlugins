/* SPDX-License-Identifier: GPL-2.0-only */
#pragma once
#include <storage/storage.h>

/* Some official builds omit FW_ORIGIN_Official. Momentum and RM provide this
 * no-overwrite move. The standard rename can delete an existing destination. */
#if defined(FW_ORIGIN_Momentum) || defined(FW_ORIGIN_RM)
#define NAND_PUB_HAS_EXCLUSIVE_RENAME 1
static inline bool nand_pub_rename_exclusive(Storage* s, const char* from, const char* to) {
    return storage_common_stat(s, to, NULL) == FSE_NOT_EXIST &&
           storage_common_rename_safe(s, from, to) == FSE_OK &&
           storage_common_stat(s, from, NULL) == FSE_NOT_EXIST &&
           storage_common_stat(s, to, NULL) == FSE_OK;
}
#else
#define NAND_PUB_HAS_EXCLUSIVE_RENAME 0
#endif

/* Checked storage operations: consume status before another SDK call clears it. */
bool nand_pub_open(File*, const char*, int, int);
bool nand_pub_close(File*);
size_t nand_pub_read(File*, void*, size_t);
size_t nand_pub_write(File*, const void*, size_t);
bool nand_pub_sync(File*);
bool nand_pub_seek(File*, uint32_t, bool);
uint64_t nand_pub_size(File*);
/* Exclusive final creation and complete reopened SHA-256/size/close checks.
 * Single owner of all paths required. Never overwrite or delete final copies.
 * Errors retain uncertain files; no automatic retry/promotion or atomicity /
 * physical-durability claim. Files must fit uint32_t and be regular files.
 * Stage paths must end in .part. File publication rechecks the immutable stage before removing ONLY that stage.
 * Bytes publication leaves legacy .part collision policy to the caller.
 * Progress is cancellable during every pass and after final close. */
typedef bool (*NandPublishProgress)(void*, uint32_t, uint32_t);
bool nand_publish_file(
    Storage*,
    const char* stage,
    const char* final,
    const uint8_t expected[32],
    NandPublishProgress,
    void*);
/* Verified copy of a named image. A digest is mandatory. Never removes the source. */
bool nand_publish_copy(
    Storage*,
    const char* source,
    const char* final,
    const uint8_t expected[32],
    NandPublishProgress,
    void*);
bool nand_publish_bytes(
    Storage*,
    const char* final,
    const void*,
    size_t,
    NandPublishProgress,
    void*);
/* Full read-only hash; clears digest/size on any error or cancellation. */
bool nand_publish_hash(Storage*, const char*, uint8_t[32], uint32_t*, NandPublishProgress, void*);
typedef struct {
    bool (*callback)(void*, const char*, uint32_t, uint32_t);
    void* context;
} NandPublishStatus;
bool nand_publish_status(void*, uint32_t, uint32_t);
