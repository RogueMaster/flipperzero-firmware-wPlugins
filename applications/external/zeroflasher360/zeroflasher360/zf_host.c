/* SPDX-License-Identifier: GPL-2.0-only */
#include "zf_host.h"
#include "../app/nand_paths.h"
#include "zf_protocol.h"
#include "zf_transport.h"
#include "../app/nand_sha256.h"
#include "../app/nand_optional_alloc.h"
#include <input/input.h>
#include <stdio.h>
#include <string.h>

#define UNDO_HEADER_SIZE       24u
#define UNDO_SEGMENT_LIMIT     (1024u * 1024u * 1024u)
#define UNDO_BATCH_PAGES       8u
#define UNDO_LARGE_BATCH_PAGES 32u
#define UNDO_LARGE_BYTES       (UNDO_LARGE_BATCH_PAGES * 528u)
#define UNDO_RECORD_BYTES      (4u + UNDO_LARGE_BYTES + 32u)
_Static_assert(
    UNDO_RECORD_BYTES <= UINT16_MAX && UNDO_RECORD_BYTES % sizeof(uint32_t) == 0,
    "Undo workspace must fit one storage request and whole wipe words");

typedef struct {
    uint8_t saved_blocks[4096];
    uint8_t journal_buffer[UNDO_BATCH_PAGES * 528];
} ZfUndo;

struct ZfHost {
    Storage* storage;
    FuriMessageQueue* keys;
    NandBus bus;
    ZfBusStream read_stream;
    enum {
        HostIdle,
        HostLive,
        HostImage
    } mode;
    File* image;
    uint32_t image_next;
    File* journal;
    File* checkpoint;
    uint8_t journal_chain[32];
    uint32_t checkpoint_serial;
    uint32_t journal_length;
    uint32_t witness_block;
    uint32_t header[6];
    uint32_t capacity;
    uint32_t block_pages;
    uint32_t sector;
    char path[64];
    const char* error;
    bool writable;
    bool emmc_initialized;
    bool workaround;
    bool raw_warning;
    bool cancelled;
    bool (*cancel_check)(void*);
    void* cancel_context;
    ZfUndo undo[]; /* One workspace for programming/recovery, none for reads or tuning. */
};

_Static_assert(sizeof(ZfHost) + sizeof(ZfUndo) + 32 <= 8704, "Update USB RAM preflight");
int32_t zf_smbus_transfer(uint32_t argument, uint8_t data[528]);
void zf_smbus_release(void);

ZfHost* zf_host_alloc(Storage* storage, FuriMessageQueue* keys, bool writable) {
    ZfHost* host = calloc(1, sizeof(ZfHost) + (writable ? sizeof(ZfUndo) : 0));
    host->storage = storage;
    host->keys = keys;
    host->writable = writable;
    host->workaround = true;
    if(writable) host->journal = storage_file_alloc(storage);
    return host;
}

bool zf_host_bind_image(ZfHost* host, File* file, uint32_t config, uint32_t pages, uint32_t sector) {
    if(!host || host->writable || host->mode != HostIdle) return false;
    host->mode = HostImage;
    if(!pages || (sector != 528 && sector != 512) || pages > UINT32_MAX / sector ||
       (file && (!storage_file_is_open(file) || storage_file_get_error(file) ||
                 storage_file_size(file) != pages * sector || storage_file_get_error(file))))
        return false;
    host->image = file;
    host->image_next = UINT32_MAX;
    host->bus.config = config;
    host->capacity = pages;
    host->sector = sector;
    return true;
}

void zf_host_free(ZfHost* host) {
    if(host->mode != HostImage) {
        zf_bus_stream_end(&host->bus, &host->read_stream);
        nand_bus_close(&host->bus);
        zf_bus_clock(0);
        zf_smbus_release();
    }
    if(host->checkpoint) {
        if(storage_file_is_open(host->checkpoint)) storage_file_close(host->checkpoint);
        storage_file_free(host->checkpoint);
    }
    if(host->journal) {
        if(storage_file_is_open(host->journal)) storage_file_close(host->journal);
        storage_file_free(host->journal);
    }
    free(host);
}

void zf_host_set_cancel_check(ZfHost* host, bool (*check)(void*), void* context) {
    host->cancel_check = check;
    host->cancel_context = context;
}

bool zf_host_cancelled(ZfHost* host) {
    if(host->cancel_check && host->cancel_check(host->cancel_context)) host->cancelled = true;
    InputKey key;
    while(furi_message_queue_get(host->keys, &key, 0) == FuriStatusOk) {
        if(key == InputKeyBack) host->cancelled = true;
    }
    return host->cancelled;
}

const char* zf_host_error(ZfHost* host) {
    return host->error       ? host->error :
           host->raw_warning ? "Raw reads had ECC/bad-block flags. Retain the original bytes." :
                               NULL;
}
const char* zf_host_journal(ZfHost* host) {
    return host->path;
}

static uint32_t host_fail(ZfHost* host, const char* error) {
    if(!host->error) host->error = error;
    return ZfProtocolError;
}

static uint32_t host_emmc_init(ZfHost* host, uint8_t data[528]) {
    host->capacity = 0;
    host->emmc_initialized = false;
    if(!host->bus.active || (!host->bus.config && !zf_bus_command(&host->bus, 0x01, 0, data)) ||
       !host->bus.emmc)
        return ZfProtocolError;
    uint32_t status = zf_bus_command(&host->bus, 0x51, 0, data);
    host->emmc_initialized = !status;
    return status;
}

static bool host_identify(ZfHost* host, uint8_t data[528]) {
    host->capacity = 0;
    if(!host->bus.active) return false;
    if(host->bus.emmc) {
        host->sector = 512;
        host->block_pages = 1;
        if(zf_bus_command(&host->bus, 0x54, 0, data)) return false;
        uint32_t sectors = (uint32_t)data[212] | (uint32_t)data[213] << 8 |
                           (uint32_t)data[214] << 16 | (uint32_t)data[215] << 24;
        /* The southbridge protocol uses 32-bit byte addresses, even for sector reads. */
        host->capacity = sectors && sectors < 0x800000u ? sectors : 0x800000u;
    } else {
        /* Pinned J-Runner PicoFlasher.getFlashSize, with checked 64-bit arithmetic. */
        unsigned major = (host->bus.config >> 17) & 3;
        unsigned minor = (host->bus.config >> 4) & 3;
        uint32_t mib = 0;
        if(!major)
            mib = 8u << minor;
        else if(minor == 0)
            mib = major == 1 ? 0 : 16;
        else if(minor == 1)
            mib = major == 1 ? 16 : 64;
        else {
            unsigned shift = ((host->bus.config >> 19) & 3) + ((host->bus.config >> 21) & 15);
            if(shift > 9) return false; /* Beyond the protocol's 32-bit byte address. */
            mib = 8u << shift;
        }
        if(!mib) return false;
        host->sector = 528;
        host->block_pages = major && minor == 2 ? 256 : major && minor == 3 ? 512 : 32;
        host->capacity = (uint32_t)((uint64_t)mib * 1024 * 1024 / 512);
        if(host->capacity / host->block_pages > sizeof(host->undo->saved_blocks) * 8) {
            host->capacity = 0;
            return false;
        }
    }
    return true;
}

static bool host_ready(ZfHost* host, uint8_t data[528]) {
    if(!host->bus.active) return false;
    if(!host->bus.config && !zf_bus_command(&host->bus, 0x01, 0, data)) return false;
    if(host->bus.emmc && !host->emmc_initialized && host_emmc_init(host, data)) return false;
    return host_identify(host, data);
}

static bool host_read(ZfHost* host, uint32_t page, uint8_t data[528]) {
    uint32_t status = zf_bus_command(&host->bus, host->bus.emmc ? 0x55 : 0x02, page, data);
    if(!host->bus.emmc && (host->bus.status & 0x7c)) host->raw_warning = true;
    return !status;
}

static uint32_t record_size(ZfHost* host) {
    return 4 + host->block_pages * host->sector + 32;
}

#include "zf_checkpoint.inc"

bool zf_host_latest_undo(Storage* storage, char path[64]) {
    if(!storage || !path) return false;
    ZfHost lookup = {.storage = storage};
    unsigned next = 0;
    if(!journal_sequence(&lookup, &next, false) || next <= 1) return false;
    snprintf(path, 64, ZF_DATA_DIR "/mini_usb_%04u.undo", next - 1);
    File* file = storage_file_alloc(storage);
    if(!file) return false;
    bool ok = storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) &&
              !storage_file_get_error(file);
    if(!storage_file_close(file) || storage_file_get_error(file)) ok = false;
    storage_file_free(file);
    return ok;
}

static bool journal_header(ZfHost* host) {
    uint32_t header[] = {
        0x494e494d,
        0x31425355,
        host->bus.config & ~8u,
        host->sector,
        host->block_pages,
        host->capacity};
    if(storage_file_is_open(host->journal)) {
        return !memcmp(host->header, header, sizeof(header));
    }
    memcpy(host->header, header, sizeof(header));
    char candidate[sizeof(host->path)];
    unsigned first;
    if(!journal_sequence(host, &first, false)) return false;
    for(unsigned i = first; i <= 9999; ++i) {
        snprintf(candidate, sizeof(candidate), ZF_DATA_DIR "/mini_usb_%04u.undo", i);
        if(storage_file_open(host->journal, candidate, FSAM_READ_WRITE, FSOM_CREATE_NEW)) {
            if(storage_file_write(host->journal, header, sizeof(header)) != sizeof(header) ||
               !storage_file_sync(host->journal) || !journal_sequence(host, &i, true))
                return false;
            /* A colliding or refused name must never identify another session's undo file. */
            strcpy(host->path, candidate);
            return true;
        }
        /* Momentum registers failed opens too; close before reusing the handle. */
        bool exists = storage_file_get_error(host->journal) == FSE_EXIST;
        storage_file_close(host->journal);
        if(!exists) break;
    }
    return false;
}

/* Verify synced SD bytes; optionally compare a fresh console pass in the same
   read. No record authorizes mutation until BOTH the hash and witness finish. */
static bool journal_check_record(
    ZfHost* host,
    uint32_t offset,
    uint32_t* page,
    bool witness,
    uint8_t* buffer,
    uint32_t buffer_bytes,
    uint8_t (*batches)[32]) {
    uint32_t record_bytes = record_size(host);
    uint32_t batch_pages = buffer_bytes / 528u;
    bool buffered = record_bytes <= buffer_bytes;
    uint32_t first_bytes = buffered ? record_bytes : 4u;
    void* first = buffered ? (void*)buffer : page;
    if(!storage_file_seek(host->journal, offset, true) ||
       storage_file_read(host->journal, first, first_bytes) != first_bytes)
        return false;
    if(buffered) memcpy(page, buffer, 4);
    if(*page >= host->capacity || *page % host->block_pages ||
       host->block_pages > host->capacity - *page)
        return false;
    NandSha256 hash;
    nand_sha256_init(&hash);
    nand_sha256_update(&hash, host->header, sizeof(host->header));
    nand_sha256_update(&hash, page, 4);
    uint8_t check[528];
    for(uint32_t i = 0; i < host->block_pages;) {
        uint32_t pages = host->block_pages - i;
        if(pages > batch_pages) pages = batch_pages;
        uint32_t bytes = pages * host->sector;
        if(zf_host_cancelled(host) ||
           (!buffered && storage_file_read(host->journal, buffer, bytes) != bytes))
            return false;
        const uint8_t* stored = buffer + (buffered ? 4u + i * host->sector : 0u);
        nand_sha256_update(&hash, stored, bytes);
        if(batches) {
            NandSha256 batch_hash;
            nand_sha256_init(&batch_hash);
            nand_sha256_update(&batch_hash, stored, bytes);
            nand_sha256_final(&batch_hash, batches[i / batch_pages]);
        }
        if(witness)
            for(uint32_t j = 0; j < pages; ++j) {
                if(zf_host_cancelled(host) || !host_read(host, *page + i + j, check) ||
                   memcmp(stored + j * host->sector, check, host->sector))
                    return false;
            }
        i += pages;
    }
    uint8_t expected[32], actual[32];
    nand_sha256_final(&hash, actual);
    if(buffered)
        memcpy(expected, buffer + record_bytes - sizeof(expected), sizeof(expected));
    else if(storage_file_read(host->journal, expected, sizeof(expected)) != sizeof(expected))
        return false;
    if(memcmp(expected, actual, sizeof(expected))) return false;
    return !zf_host_cancelled(host);
}

/* Recovery checks every record's hash before performing any recovery writes. */
static bool journal_check(ZfHost* host, uint32_t offset, uint32_t* page) {
    return journal_check_record(
        host,
        offset,
        page,
        false,
        host->undo->journal_buffer,
        sizeof(host->undo->journal_buffer),
        NULL);
}

static bool journal_save_record(
    ZfHost* host,
    uint32_t page,
    uint32_t offset,
    uint8_t* buffer,
    uint32_t buffer_bytes) {
    if(!storage_file_seek(host->journal, offset, true)) return false;
    uint32_t record_bytes = record_size(host);
    bool complete = record_bytes <= buffer_bytes;
    uint32_t buffered = complete ? 4u : 0u;
    if(complete)
        memcpy(buffer, &page, 4);
    else if(storage_file_write(host->journal, &page, 4) != 4)
        return false;
    NandSha256 hash;
    nand_sha256_init(&hash);
    nand_sha256_update(&hash, host->header, sizeof(host->header));
    nand_sha256_update(&hash, &page, 4);
    for(uint32_t i = 0; i < host->block_pages; ++i) {
        uint8_t* data = buffer + buffered;
        if(zf_host_cancelled(host) || !host_read(host, page + i, data)) return false;
        nand_sha256_update(&hash, data, host->sector);
        buffered += host->sector;
        if(!complete && (buffered + host->sector > buffer_bytes || i + 1 == host->block_pages)) {
            if(storage_file_write(host->journal, buffer, buffered) != buffered) return false;
            buffered = 0;
        }
    }
    uint8_t digest[32];
    nand_sha256_final(&hash, digest);
    if(complete) {
        memcpy(buffer + buffered, digest, sizeof(digest));
        if(storage_file_write(host->journal, buffer, record_bytes) != record_bytes) return false;
    } else if(storage_file_write(host->journal, digest, sizeof(digest)) != sizeof(digest))
        return false;
    if(!storage_file_sync(host->journal)) return false;
    /* The first append rewrites the header's sector; verify it after that sync. */
    if(offset == UNDO_HEADER_SIZE &&
       (!storage_file_seek(host->journal, 0, true) ||
        storage_file_read(host->journal, buffer, sizeof(host->header)) != sizeof(host->header) ||
        memcmp(buffer, host->header, sizeof(host->header))))
        return false;
    uint32_t saved_page;
    return journal_check_record(host, offset, &saved_page, true, buffer, buffer_bytes, NULL) &&
           saved_page == page;
}

static bool journal_save(ZfHost* host, uint32_t page) {
    uint32_t block = page / host->block_pages;
    if(!journal_header(host)) return false;
    uint64_t length = storage_file_size(host->journal);
    if(storage_file_get_error(host->journal) ||
       length != (host->checkpoint_serial ? host->journal_length : UNDO_HEADER_SIZE))
        return false;
    if(!host->bus.emmc && (host->undo->saved_blocks[block / 8] & (1u << (block % 8)))) {
        /* A later snapshot may have sampled this block. Keep its original
         * undo record, but exclude it from the witness before changing it. */
        return host->witness_block == block || checkpoint_revisit(host, block);
    }
    if(length + record_size(host) > UNDO_SEGMENT_LIMIT) {
        /* Segment logs to fit FAT32 and retain full eMMC coverage. Recover newest first. */
        if(!storage_file_close(host->journal)) return false;
        if(host->checkpoint) {
            storage_file_close(host->checkpoint);
            storage_file_free(host->checkpoint);
            host->checkpoint = NULL;
        }
        host->checkpoint_serial = 0;
        memset(host->journal_chain, 0, sizeof(host->journal_chain));
        if(!journal_header(host)) return false;
        length = UNDO_HEADER_SIZE;
    }
    /* Temporary only: return this memory before erase/program or any later USB
     * pool/worker allocation. Refusal keeps the existing embedded fallback. */
    uint8_t* workspace = NULL;
    uint32_t workspace_bytes = UNDO_LARGE_BYTES;
    if(!host->bus.emmc) {
        if(host->block_pages == UNDO_LARGE_BATCH_PAGES) {
            workspace_bytes = UNDO_RECORD_BYTES;
            workspace = nand_optional_alloc(workspace_bytes, malloc);
        }
        if(!workspace) {
            workspace_bytes = UNDO_LARGE_BYTES;
            workspace = nand_optional_alloc(workspace_bytes, malloc);
        }
    }
    bool ok = journal_save_record(
        host,
        block * host->block_pages,
        length,
        workspace ? workspace : host->undo->journal_buffer,
        workspace ? workspace_bytes : sizeof(host->undo->journal_buffer));
    if(workspace) {
        volatile uint32_t* words = (volatile uint32_t*)workspace;
        for(size_t i = 0; i < workspace_bytes / sizeof(*words); ++i)
            words[i] = 0;
        free(workspace);
    }
    if(ok) ok = checkpoint_commit(host, block * host->block_pages, length + record_size(host));
    if(ok && !host->bus.emmc) host->undo->saved_blocks[block / 8] |= 1u << (block % 8);
    return ok;
}

static bool host_verify(ZfHost* host, uint32_t page, const uint8_t* data) {
    uint8_t check[528];
    return host_read(host, page, check) && !memcmp(check, data, host->sector);
}

static bool host_erase(ZfHost* host, uint32_t page) {
    page -= page % host->block_pages;
    if(zf_bus_command(&host->bus, 0x05, page, NULL)) return false;
    uint8_t data[528];
    for(uint32_t i = 0; i < host->block_pages; ++i) {
        if(zf_host_cancelled(host) || !host_read(host, page + i, data)) return false;
        for(unsigned b = 0; b < host->sector; ++b)
            if(data[b] != 0xff) return false;
    }
    return true;
}

static uint32_t image_fetch(ZfHost* host, uint32_t page, unsigned count, uint8_t* data) {
    File* file = host->image;
    size_t bytes = count * host->sector;
    if((page != host->image_next &&
        (!storage_file_seek(file, page * host->sector, true) || storage_file_get_error(file))) ||
       storage_file_read(file, data, bytes) != bytes || storage_file_get_error(file))
        return host_fail(host, "SD read failed. Reopen the image.");
    host->image_next = page + count;
    return zf_host_cancelled(host) ? ZfProtocolError : 0;
}

uint32_t zf_host_image_frames(ZfHost* host, uint8_t* frames, size_t space, unsigned count) {
    if(!host || host->mode != HostImage || !host->image || host->error || !frames || !count ||
       count > ZfImageBatchMax || count > host->read_stream.remaining ||
       space < count * (host->sector + 4) || zf_host_cancelled(host))
        return ZfProtocolError;
    ZfBusStream* stream = &host->read_stream;
    uint32_t status = image_fetch(host, stream->next, count, frames);
    if(status) return status;
    /* Expand backwards in the USB-owned slot. No second image buffer,
       no short USB transfer between the status and its payload. */
    for(unsigned i = count; i-- > 0;) {
        uint8_t* frame = frames + i * (host->sector + 4);
        memmove(frame + 4, frames + i * host->sector, host->sector);
        memset(frame, 0, 4);
    }
    stream->next += count;
    stream->remaining -= count;
    return 0;
}

/* File commands never fall through to physical bus operations. No eMMC card
 * or registers exist here, so INIT and register requests fail independently
 * of the saved sector reads. */
static uint32_t image_command(ZfHost* host, unsigned command, uint32_t argument, uint8_t* data) {
    ZfBusStream* stream = &host->read_stream;
    if(command != ZfReadNext) stream->remaining = 0;
    if(command == ZfReadEnd) return 0;
    if(host->error || zf_host_cancelled(host))
        return command == 0x01 || command == 0x50 ? 0 : ZfProtocolError;
    if(command == 0xfe) {
        host->cancelled = true;
        return 0;
    }
    if(command == 0x102 || (command >= 0x20 && command <= 0x23) || command == 0x27) return 0;
    bool emmc = host->sector == 512;
    if(command == 0x01) return host->bus.config;
    if(command == 0x50) return emmc;
    if(!host->image) return ZfProtocolError; /* Capture advertises geometry only. */
    if(command == (emmc ? ZfCheckEmmcRange : ZfCheckNandRange))
        return argument <= host->capacity ? 0 : ZfProtocolError;
    if(command == (emmc ? ZfReadEmmcBegin : ZfReadNandBegin)) {
        if(argument > host->capacity) return ZfProtocolError;
        stream->next = 0;
        stream->remaining = argument;
        return 0;
    }
    if(command == ZfReadNext) {
        if(!stream->remaining) return ZfProtocolError;
        --stream->remaining;
        argument = stream->next++;
    } else if(command != (emmc ? 0x55u : 0x02u))
        return ZfProtocolError;
    if(!data || argument >= host->capacity) return ZfProtocolError;
    return image_fetch(host, argument, 1, data);
}

uint32_t zf_host_command(void* context, unsigned command, uint32_t argument, uint8_t data[528]) {
    ZfHost* host = context;
    if(host->mode == HostImage) return image_command(host, command, argument, data);
    host->mode = HostLive;
    /* Cleanup must run even when cancellation has already latched. */
    if(command == ZfReadEnd) {
        return zf_bus_stream_end(&host->bus, &host->read_stream) ?
                   0 :
                   host_fail(host, "Read stream cleanup failed. Restart the programmer.");
    }
    if(host->read_stream.active && command != ZfReadNext &&
       !zf_bus_stream_end(&host->bus, &host->read_stream))
        return host_fail(host, "Read stream cleanup failed. Restart the programmer.");
    if(zf_host_cancelled(host)) return ZfProtocolError;
    if(command == 0xfe) {
        host->cancelled = true;
        return 0;
    }
    if(command == 0x102) {
        if(!host->workaround || !host->bus.active) return 0;
        command = 0x22;
    }
    if(command == 0x20) {
        host->workaround = argument & 1;
        return 0;
    }
    if(command == 0x27) return zf_bus_clock(argument);
    if(command == 0x21 || command == 0x22) {
        host->capacity = 0;
        host->emmc_initialized = false;
        return zf_bus_command(&host->bus, command, argument, data);
    }
    if(command == 0x01 || command == 0x50) {
        /* Only GET_FLASH_CONFIG carries Pico's legacy auto-stop workaround. */
        if(!host->bus.active &&
           (command == 0x50 || !host->workaround || zf_host_command(host, 0x21, 0, data)))
            return 0;
        uint32_t previous = host->bus.config;
        uint32_t config = zf_bus_command(&host->bus, 0x01, 0, data);
        if(!config || config != previous) {
            host->capacity = 0;
            host->emmc_initialized = false;
        }
        return command == 0x50 ? (config && host->bus.emmc) : config;
    }
    if(command == 0x51) return host_emmc_init(host, data);
    if(command >= 0x52 && command <= 0x54) {
        if(!host->emmc_initialized && host_emmc_init(host, data)) return ZfProtocolError;
        if(command == 0x54) return host_identify(host, data) ? 0 : ZfProtocolError;
        return zf_bus_command(&host->bus, command, argument, data);
    }
    if(command == 0x26) {
        if(host->error || (!host->writable && ((argument >> 8) & 0xff))) return (uint32_t)-1;
        return zf_smbus_transfer(argument, data);
    }
    if((command == 0x02 || command == 0x03 || command == 0x05 || command == 0x55 ||
        command == 0x57 || command == ZfCheckNandRange || command == ZfCheckEmmcRange ||
        command == ZfReadNandBegin || command == ZfReadEmmcBegin) &&
       !host->capacity) {
        uint8_t identity[528];
        if(!host_ready(host, identity)) return ZfProtocolError;
    }
    if(command == 0x25 &&
       (!host->bus.active || (!host->bus.config && !zf_bus_command(&host->bus, 0x01, 0, data))))
        return ZfProtocolError;
    bool writing = command == 0x03 || command == 0x05 || command == 0x57 || command == 0x25;
    if(writing &&
       (!host->writable || host->error || !zf_transport_write_allowed(host->bus.config)))
        return ZfProtocolError;
    if(command == ZfReadNandBegin || command == ZfReadEmmcBegin) {
        if(!host->bus.active || !host->capacity || argument > host->capacity ||
           host->bus.emmc != (command == ZfReadEmmcBegin))
            return ZfProtocolError;
        return zf_bus_stream_begin(&host->bus, &host->read_stream, 0, argument) ?
                   0 :
                   host_fail(host, "Read stream could not start.");
    }
    if(command == ZfReadNext) {
        bool ok = zf_bus_stream_next(&host->bus, &host->read_stream, data);
        if(!host->bus.emmc && (host->bus.status & 0x7c)) host->raw_warning = true;
        if(!ok) {
            host_fail(host, "Read stream failed. Restart the programmer.");
            return host->bus.status ? host->bus.status : ZfProtocolError;
        }
        return 0;
    }
    if(command == ZfCheckNandRange || command == ZfCheckEmmcRange) {
        return host->bus.active && host->capacity && argument <= host->capacity &&
                       host->bus.emmc == (command == ZfCheckEmmcRange) ?
                   0 :
                   ZfProtocolError;
    }
    if(command == 0x02 || command == 0x03 || command == 0x05 || command == 0x55 ||
       command == 0x57) {
        bool emmc = command == 0x55 || command == 0x57;
        if(!host->bus.active || !host->capacity || argument >= host->capacity ||
           host->bus.emmc != emmc)
            return ZfProtocolError;
        if(writing) {
            if(!journal_save(host, argument))
                return host_fail(host, "Undo save failed. No further writes allowed.");
            if(zf_host_cancelled(host))
                return host_fail(host, "Write cancelled. Keep the undo journal.");
            if(!emmc && (command == 0x05 || argument % host->block_pages == 0)) {
                if(!host_erase(host, argument))
                    return host_fail(host, "Erase verification failed. Keep the undo journal.");
            }
            if(zf_host_cancelled(host))
                return host_fail(host, "Write cancelled. Keep the undo journal.");
            if(command == 0x05) return 0;
            if(zf_bus_command(&host->bus, command, argument, data) ||
               !host_verify(host, argument, data))
                return host_fail(host, "Write verification failed. Keep the undo journal.");
            if(zf_host_cancelled(host))
                return host_fail(host, "Write cancelled. Keep the undo journal.");
            return 0;
        }
    }
    uint32_t status = zf_bus_command(&host->bus, command, argument, data);
    if(command == 0x02 && (host->bus.status & 0x7c)) host->raw_warning = true;
    if(writing && status)
        host_fail(host, "Register write refused or failed. Use journalled flash commands.");
    return status;
}

static bool tune_digest(ZfHost* host, uint8_t digest[32]) {
    NandSha256 hash;
    nand_sha256_init(&hash);
    uint8_t data[528];
    if(zf_bus_command(&host->bus, 0x24, 0, data)) return false;
    nand_sha256_update(&hash, data, 4); /* A nonuniform config guards erased/zero-page samples. */
    for(unsigned i = 0; i < 8; ++i) {
        uint32_t page = (uint64_t)(host->capacity - 1) * i / 7;
        if(zf_host_cancelled(host) || !host_read(host, page, data)) return false;
        nand_sha256_update(&hash, &page, sizeof(page));
        nand_sha256_update(&hash, data, host->sector);
    }
    nand_sha256_final(&hash, digest);
    return true;
}

static uint32_t tune_elapsed(uint32_t start) {
    uint32_t ms = (uint64_t)(furi_get_tick() - start) * 1000 / furi_ms_to_ticks(1000);
    return ms ? ms : 1;
}

bool zf_host_tune(ZfHost* host, ZfTransportProfile selected, ZfTuneResult* result) {
    return zf_host_tune_below(host, selected, result, 0, 0);
}

bool zf_host_tune_below(
    ZfHost* host,
    ZfTransportProfile selected,
    ZfTuneResult* result,
    uint32_t ceiling,
    uint32_t expected_config) {
    *result = (ZfTuneResult){.diagnosis = "Link busy. End USB\nand retry."};
    if((ceiling && ceiling <= 250000) || host->mode == HostImage || host->writable ||
       host->bus.active || !zf_transport_select(selected))
        return false;
    host->mode = HostLive;
    zf_transport_reference(true);
    uint8_t data[528], baseline[32], check[32];
    bool ok = !zf_bus_command(&host->bus, 0x21, 0, data) && host_ready(host, data);
    result->config = host->bus.config;
    uint32_t status = host->bus.status;
    if(!ok) {
        if(host->bus.config)
            result->diagnosis = host->bus.emmc ?
                                    "eMMC init failed.\nCheck standby and\nreset wiring." :
                                    "Unknown flash size.\nCheck board and\nwiring selection.";
        else if(status == NAND_BUS_ERROR_CONFIG)
            result->diagnosis = "Config varies.\nShorten leads and\ncheck ground.";
        else if(status == NAND_BUS_ERROR_TIMEOUT)
            result->diagnosis = "SPI timeout.\nCheck clock and\nchip select.";
        else if(status == UINT32_MAX)
            result->diagnosis = "All ones. Check\nMISO, chip select\nand standby power.";
        else
            result->diagnosis = "No flash response.\nCheck power, ground\nand selected pins.";
    } else if(expected_config && (expected_config & ~8u) != (host->bus.config & ~8u)) {
        result->diagnosis = "Flash changed.\nReconnect the same\nconsole and retest.";
        ok = false;
    }
    uint32_t start = furi_get_tick();
    if(ok && (!tune_digest(host, baseline) || !tune_digest(host, check))) {
        result->diagnosis = "Sample read failed.\nCheck standby and\nclock wiring.";
        ok = false;
    } else if(ok && memcmp(baseline, check, 32)) {
        result->diagnosis = "Reads disagree.\nShorten leads and\ncheck ground.";
        ok = false;
    }
    uint32_t elapsed = tune_elapsed(start);
    if(!ok) {
        nand_bus_close(&host->bus);
        zf_transport_reference(false);
        return false;
    }
    uint32_t config = host->bus.config;
    result->emmc = host->bus.emmc;
    uint32_t bytes = 16 * host->sector;
    result->baseline_bytes_per_second = (uint64_t)bytes * 1000 / elapsed;
    uint32_t best = 0, best_elapsed = elapsed, previous = 0;
    zf_transport_reference(false);
    static const uint32_t rates[] = {250, 500, 1000, 2000, 4000, 8000, 16000, 32000};
    for(unsigned i = 0; i < COUNT_OF(rates); ++i) {
        if(ceiling && rates[i] * 1000 >= ceiling) break;
        if(selected == ZfTransportSafe && rates[i] > 250) break;
        if(selected == ZfTransportFastGpio && rates[i] > 4000) break;
        uint32_t hz = zf_transport_clock(rates[i]);
        if(ceiling && hz >= ceiling) break;
        if(hz == previous) continue; /* Several requests may map to one SPI divider. */
        previous = hz;
        start = furi_get_tick();
        if(!tune_digest(host, check) || memcmp(baseline, check, 32) || !tune_digest(host, check) ||
           memcmp(baseline, check, 32))
            break;
        /* Compare identical payloads, including command and controller latency.
           A higher clock alone does not guarantee better throughput. */
        uint32_t candidate = tune_elapsed(start);
        if(candidate <= best_elapsed) {
            best = hz;
            best_elapsed = candidate;
        }
    }
    nand_bus_close(&host->bus);
    if(zf_host_cancelled(host)) return false;
    result->diagnosis = NULL;
    result->fallback = best == 0;
    result->clock_hz = best ? best : 250000;
    result->elapsed_ms = best_elapsed;
    result->bytes_per_second = (uint64_t)bytes * 1000 / best_elapsed;
    zf_transport_accept(result->clock_hz, config, result->fallback);
    return true;
}

bool zf_host_recover(ZfHost* host, const char* path) {
    if(!host->writable || !path) return false;
    // Validate the directory and ordering before opening any checkpoint for update.
    if(!journal_newer_complete(host, path)) {
        host->error = "Recover newer undo\nfiles first. Keep\nall state files.";
        return false;
    }
    if(!storage_file_open(host->journal, path, FSAM_READ, FSOM_OPEN_EXISTING) ||
       storage_file_read(host->journal, host->header, sizeof(host->header)) !=
           sizeof(host->header))
        return false;
    uint32_t saved_header[6];
    memcpy(saved_header, host->header, sizeof(saved_header));
    uint8_t data[528];
    if(zf_bus_command(&host->bus, 0x21, 0, data) || !host_ready(host, data)) return false;
    if(saved_header[0] != 0x494e494d || saved_header[1] != 0x31425355 ||
       saved_header[2] != (host->bus.config & ~8u) || saved_header[3] != host->sector ||
       saved_header[4] != host->block_pages || saved_header[5] != host->capacity)
        return false;
    uint64_t length = storage_file_size(host->journal);
    if(length > UNDO_SEGMENT_LIMIT || length < UNDO_HEADER_SIZE + record_size(host)) return false;
    char state_path[80];
    snprintf(state_path, sizeof(state_path), "%s.state", path);
    host->checkpoint = storage_file_alloc(host->storage);
    if(!host->checkpoint ||
       !storage_file_open(host->checkpoint, state_path, FSAM_READ_WRITE, FSOM_OPEN_EXISTING)) {
        host->error = "Legacy or missing state.\nKeep all undo files.\nRecovery unverified.";
        return false;
    }
    JournalCheckpoint a, b;
    bool have_a = checkpoint_read(host->checkpoint, 0, &a);
    bool have_b = checkpoint_read(host->checkpoint, 1, &b);
    if(!have_a && !have_b) return false;
    JournalCheckpoint* state = !have_b || (have_a && a.serial > b.serial) ? &a : &b;
    /* Pre-mirror development logs may have a valid but shorter previous
     * commitment. A single such slot cannot prove the accepted length. */
    if(state->version == 2 && (!have_a || !have_b)) return false;
    if(state->length != length || (length - UNDO_HEADER_SIZE) % record_size(host) ||
       !checkpoint_witness(host, state, false, 0)) {
        host->error = "Undo incomplete or\nconsole differs.\nNo recovery started.";
        return false;
    }
    uint32_t count = (length - UNDO_HEADER_SIZE) / record_size(host);
    uint32_t remaining = state->version >> 8;
    remaining = remaining ? remaining - 1 : count;
    if(remaining > count) return false;
    if(!remaining) {
        host->error = "Undo already completed.\nCompare the console\nto its original backup.";
        return false;
    }
    uint32_t page;
    uint8_t chain[32] = {0};
    for(uint32_t i = 0; i < count; ++i) {
        uint32_t offset = UNDO_HEADER_SIZE + i * record_size(host);
        if(!journal_check(host, offset, &page)) return false;
        uint8_t digest[32];
        if(!storage_file_seek(host->journal, offset + record_size(host) - 32, true) ||
           storage_file_read(host->journal, digest, 32) != 32)
            return false;
        NandSha256 hash;
        nand_sha256_init(&hash);
        nand_sha256_update(&hash, chain, 32);
        nand_sha256_update(&hash, digest, 32);
        nand_sha256_final(&hash, chain);
    }
    if(memcmp(chain, state->chain, 32)) return false;
    /* Reverse order also restores sectors written more than once in an eMMC session. */
    for(uint32_t i = remaining; i > 0; --i) {
        uint32_t offset = UNDO_HEADER_SIZE + (i - 1) * record_size(host);
        uint8_t batches[64][32]; /* At most 512 NAND pages, eight per batch. */
        if(host->block_pages > 512 || !journal_check_record(
                                          host,
                                          offset,
                                          &page,
                                          false,
                                          host->undo->journal_buffer,
                                          sizeof(host->undo->journal_buffer),
                                          batches))
            return false;
        uint8_t record_digest[32];
        if(!storage_file_seek(host->journal, offset + record_size(host) - 32, true) ||
           storage_file_read(host->journal, record_digest, 32) != 32)
            return false;
        /* Count this record as pending until its readback succeeds. If power fails
         * after the erase, the next recovery attempt must repeat this record. */
        if(!checkpoint_replay(host, state, page, i)) return false;
        if(!host->bus.emmc && !host_erase(host, page)) return false;
        NandSha256 restored;
        nand_sha256_init(&restored);
        nand_sha256_update(&restored, host->header, sizeof(host->header));
        nand_sha256_update(&restored, &page, sizeof(page));
        /* Fitting eMMC records already contain the payload just authenticated.
         * Reuse those bytes rather than rereading them after their hash check. */
        bool buffered = host->bus.emmc && record_size(host) <= sizeof(host->undo->journal_buffer);
        if(!buffered && !storage_file_seek(host->journal, offset + 4, true)) return false;
        for(uint32_t p = 0; p < host->block_pages; ++p) {
            if(zf_host_cancelled(host)) return false;
            uint8_t* stored;
            if(buffered)
                stored = host->undo->journal_buffer + 4u + p * host->sector;
            else {
                uint32_t in_batch = p % UNDO_BATCH_PAGES;
                if(!in_batch) {
                    uint32_t pages = host->block_pages - p;
                    if(pages > UNDO_BATCH_PAGES) pages = UNDO_BATCH_PAGES;
                    uint32_t bytes = pages * host->sector;
                    if(storage_file_read(host->journal, host->undo->journal_buffer, bytes) !=
                           bytes ||
                       zf_host_cancelled(host))
                        return false;
                    NandSha256 batch_hash;
                    uint8_t actual[32];
                    nand_sha256_init(&batch_hash);
                    nand_sha256_update(&batch_hash, host->undo->journal_buffer, bytes);
                    nand_sha256_final(&batch_hash, actual);
                    if(memcmp(actual, batches[p / UNDO_BATCH_PAGES], 32)) return false;
                }
                stored = host->undo->journal_buffer + in_batch * host->sector;
            }
            /* Writes consume the input synchronously without changing it;
             * verification finishes before the next SD read reuses the buffer. */
            if(zf_bus_command(&host->bus, host->bus.emmc ? 0x57 : 0x03, page + p, stored) ||
               !host_verify(host, page + p, stored))
                return false;
            nand_sha256_update(&restored, stored, host->sector);
        }
        uint8_t actual[32];
        nand_sha256_final(&restored, actual);
        if(memcmp(actual, record_digest, 32)) return false;
    }
    return checkpoint_replay(host, state, 0, 0);
}
