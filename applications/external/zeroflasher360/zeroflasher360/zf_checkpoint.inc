/* SPDX-License-Identifier: GPL-2.0-only */
/* Included after ZfHost and host_read. Live writes mirror the same committed
 * length in both slots. Replay alternates slots without changing that length. */
typedef struct {
    uint32_t magic, version, length, serial;
    uint32_t pages[4];
    uint8_t witness[32], chain[32], digest[32];
} JournalCheckpoint;
_Static_assert(sizeof(JournalCheckpoint) == 128, "Checkpoint disk format");
enum { CheckpointMirrored = 3 };

static void checkpoint_digest(JournalCheckpoint* c, uint8_t digest[32]) {
    NandSha256 hash;
    nand_sha256_init(&hash);
    nand_sha256_update(&hash, c, offsetof(JournalCheckpoint, digest));
    nand_sha256_final(&hash, digest);
}

static bool checkpoint_witness(ZfHost* host, JournalCheckpoint* c, bool choose, uint32_t changing) {
    NandSha256 hash;
    nand_sha256_init(&hash);
    uint8_t data[528] = {0};
    if(host->bus.emmc) {
        if(zf_bus_command(&host->bus,0x52,0,data))return false;
        nand_sha256_update(&hash,data,16); /* Physical eMMC CID, stable across writes. */
    }
    /* eMMC has a physical CID. NAND needs content witnesses instead. */
    for(unsigned i = 0; i < (host->bus.emmc ? 0u : 4u); ++i) {
        if(choose) {
            uint32_t page = (uint64_t)(host->capacity - 1) * i / 3;
            if(page / host->block_pages == changing / host->block_pages)
                page = changing >= host->block_pages ? 0 : host->capacity - 1;
            c->pages[i] = page;
        }
        if(c->pages[i] >= host->capacity || !host_read(host, c->pages[i], data)) return false;
        nand_sha256_update(&hash, &c->pages[i], sizeof(c->pages[i]));
        nand_sha256_update(&hash, data, host->sector);
    }
    uint8_t digest[32];
    nand_sha256_final(&hash, digest);
    if(!choose) return !memcmp(digest, c->witness, 32);
    memcpy(c->witness, digest, 32);
    return true;
}

static bool checkpoint_read_kind(File* file, unsigned slot, JournalCheckpoint* c, uint32_t magic) {
    uint8_t digest[32];
    if(!storage_file_seek(file, slot * sizeof(*c), true) ||
       storage_file_read(file, c, sizeof(*c)) != sizeof(*c) || storage_file_get_error(file)) return false;
    checkpoint_digest(c, digest);
    uint32_t format = c->version & 0xffu;
    return c->magic == magic && (format == 2 || format == CheckpointMirrored) &&
           c->serial && !memcmp(digest, c->digest, 32);
}

static bool checkpoint_read(File* file, unsigned slot, JournalCheckpoint* c) {
    return checkpoint_read_kind(file,slot,c,0x3253465a);
}

/* A shorter previous commitment must never become authoritative if the
 * newest slot is damaged. Sync and read back both copies before mutation.
 * The journal scratch buffer is idle until the next snapshot. */
static bool checkpoint_mirror(ZfHost* host, JournalCheckpoint* c, uint32_t block) {
    if(!c->serial || !host->checkpoint) return false;
    checkpoint_digest(c, c->digest);
    uint8_t* pair = host->undo->journal_buffer;
    const size_t bytes = 2 * sizeof(*c);
    _Static_assert(2 * sizeof(*c) <= sizeof(host->undo->journal_buffer), "Checkpoint pair fits");
    memcpy(pair, c, sizeof(*c));
    memcpy(pair + sizeof(*c), c, sizeof(*c));
    File* file = host->checkpoint;
    if(!storage_file_seek(file, 0, true) || storage_file_get_error(file) ||
       storage_file_write(file, pair, bytes) != bytes || storage_file_get_error(file) ||
       !storage_file_sync(file) || storage_file_get_error(file) ||
       !storage_file_seek(file, 0, true) || storage_file_get_error(file) ||
       storage_file_read(file, pair, bytes) != bytes || storage_file_get_error(file) ||
       memcmp(pair, c, sizeof(*c)) || memcmp(pair + sizeof(*c), c, sizeof(*c))) return false;
    memcpy(host->journal_chain, c->chain, sizeof(c->chain));
    host->checkpoint_serial = c->serial;
    host->journal_length = c->length;
    host->witness_block = block;
    return true;
}

/* A repeat write changes the identity samples and advances the slot serial.
 * Preserve the length and hash chain of the original undo data. */
static bool checkpoint_revisit(ZfHost* host, uint32_t block) {
    JournalCheckpoint c = {.magic = 0x3253465a, .version = CheckpointMirrored,
                           .length = host->journal_length, .serial = host->checkpoint_serial + 1};
    memcpy(c.chain, host->journal_chain, sizeof(c.chain));
    return checkpoint_witness(host, &c, true, block * host->block_pages) &&
           checkpoint_mirror(host, &c, block);
}

static bool checkpoint_store(ZfHost* host, JournalCheckpoint* c) {
    checkpoint_digest(c, c->digest);
    unsigned slot = (c->serial - 1) % 2;
    if(!storage_file_seek(host->checkpoint, slot * sizeof(*c), true) ||
       storage_file_write(host->checkpoint, c, sizeof(*c)) != sizeof(*c) ||
       !storage_file_sync(host->checkpoint) || storage_file_get_error(host->checkpoint)) return false;
    JournalCheckpoint check;
    if(!checkpoint_read(host->checkpoint, slot, &check) || memcmp(c, &check, sizeof(*c))) return false;
    memcpy(host->journal_chain, c->chain, 32);
    host->checkpoint_serial = c->serial;
    return true;
}

/* Refresh witnesses outside the next erase block before recovery changes it.
 * Retain the next record number so a retry skips already restored blocks. */
static bool checkpoint_replay(ZfHost* host, JournalCheckpoint* state, uint32_t page, uint32_t remaining) {
    JournalCheckpoint c = *state;
    /* The low byte identifies the format. The upper 24 bits hold remaining + 1
     * so a completed replay (1) is distinct from a write with no replay state (0).
     * Neither this field nor the slot serial may wrap back to zero. */
    if(remaining >= 0xffffffu || state->serial == UINT32_MAX) return false;
    c.version = CheckpointMirrored | ((remaining + 1u) << 8);
    c.serial = state->serial + 1;
    if(!checkpoint_witness(host, &c, true, page) || !checkpoint_store(host, &c)) return false;
    *state = c;
    return true;
}

/* An independent monotonically increasing counter survives removal of an
 * older undo image. A failed reservation cannot authorize flash mutation. */
static bool journal_sequence(ZfHost* host, unsigned* sequence, bool commit) {
    const char* path = ZF_DATA_DIR "/.usb-sequence";
    File* file = storage_file_alloc(host->storage);
    if(!file)return false;
    bool opened = storage_file_open(file,path,FSAM_READ_WRITE,FSOM_OPEN_EXISTING);
    unsigned prior = 0, next_slot = 0;
    bool ok = opened && !storage_file_get_error(file);
    if(opened) {
        JournalCheckpoint a,b;
        bool av=checkpoint_read_kind(file,0,&a,0x3251465a) && a.version==2 && a.length==a.serial;
        bool bv=checkpoint_read_kind(file,1,&b,0x3251465a) && b.version==2 && b.length==b.serial;
        ok=av || bv;
        if(ok) {
            bool use_a=!bv || (av && a.serial>b.serial);
            prior=use_a?a.serial:b.serial;
            next_slot=use_a?1:0;
        }
    } else {
        bool missing=storage_file_get_error(file)==FSE_NOT_EXIST;
        storage_file_close(file);
        if(missing && commit)opened=storage_file_open(file,path,FSAM_READ_WRITE,FSOM_CREATE_NEW);
        ok=missing && (!commit || (opened && !storage_file_get_error(file)));
    }
    if(ok && !commit) {
        ok=prior<=9999;
        if(ok)*sequence=prior+1;
    }
    if(ok && commit) {
        JournalCheckpoint c={.magic=0x3251465a,.version=2,.serial=*sequence,.length=*sequence};
        ok=*sequence>prior;
        checkpoint_digest(&c,c.digest);
        unsigned slot=next_slot; /* Always preserve the last valid counter slot. */
        JournalCheckpoint check;
        ok=ok && storage_file_seek(file,slot*sizeof(c),true) &&
            storage_file_write(file,&c,sizeof(c))==sizeof(c) && storage_file_sync(file) &&
            !storage_file_get_error(file) && checkpoint_read_kind(file,slot,&check,0x3251465a) &&
            !memcmp(&c,&check,sizeof(c));
    }
    if(opened && (!storage_file_close(file) || storage_file_get_error(file)))ok=false;
    storage_file_free(file);
    return ok;
}

static bool journal_newer_complete(ZfHost* host,const char* path) {
    unsigned id=0,next=0;int used=0;
    if(sscanf(path,ZF_DATA_DIR "/mini_usb_%4u.undo%n",&id,&used)!=1 ||
       used!=(int)strlen(path) || !id || !journal_sequence(host,&next,false) || id>=next)return false;
    File* file=storage_file_alloc(host->storage);if(!file)return false;
    bool ok=true;
    for(unsigned i=id+1;ok && i<next;++i) {
        char state_path[80];snprintf(state_path,sizeof state_path,ZF_DATA_DIR "/mini_usb_%04u.undo.state",i);
        bool opened=storage_file_open(file,state_path,FSAM_READ,FSOM_OPEN_EXISTING);
        JournalCheckpoint a,b;
        bool av=opened && checkpoint_read(file,0,&a),bv=opened && checkpoint_read(file,1,&b);
        JournalCheckpoint* latest=!bv || (av && a.serial>b.serial)?&a:&b;
        ok=(av || bv) && (latest->version>>8)==1;
        if(!storage_file_close(file) || storage_file_get_error(file))ok=false;
    }
    storage_file_free(file);return ok;
}

static bool checkpoint_commit(ZfHost* host, uint32_t page, uint32_t length) {
    JournalCheckpoint c = {.magic = 0x3253465a, .version = CheckpointMirrored,
                           .length = length, .serial = host->checkpoint_serial + 1};
    if(!host->checkpoint) {
        char path[sizeof(host->path) + 8];
        snprintf(path, sizeof(path), "%s.state", host->path);
        host->checkpoint = storage_file_alloc(host->storage);
        if(!host->checkpoint ||
           !storage_file_open(host->checkpoint, path, FSAM_READ_WRITE, FSOM_CREATE_NEW)) return false;
    }
    uint8_t record_digest[32];
    if(!storage_file_seek(host->journal, length - 32, true) ||
       storage_file_read(host->journal, record_digest, 32) != 32 || storage_file_get_error(host->journal) ||
       !checkpoint_witness(host, &c, true, page)) return false;
    NandSha256 hash;
    nand_sha256_init(&hash);
    nand_sha256_update(&hash, host->journal_chain, 32);
    nand_sha256_update(&hash, record_digest, 32);
    nand_sha256_final(&hash, c.chain);
    return checkpoint_mirror(host, &c, page / host->block_pages);
}
